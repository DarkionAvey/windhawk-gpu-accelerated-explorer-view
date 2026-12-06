// ==WindhawkMod==
// @id              explorer-stall-profiler
// @name            Explorer stall profiler
// @description     Diagnostic: which Explorer functions run while its window thread stalls
// @version         0.4
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lpsapi
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Diagnostic, alongside any other mod. Enable debug logging, reproduce the slow
operation, save the [StallProfiler] lines and disable this mod.

Every message dispatched on an Explorer window thread is timed. Once one runs
longer than the threshold, an independent thread samples that thread's call
stack until the message returns. Each stall is logged with:
- self: the function that was executing in each sample;
- inclusive: every function on the stack, by the share of samples it was in
  (innermost first among equal shares), which shows the expensive step;
- stack: one whole sampled stack.

Functions of Windows modules are named from Microsoft's public symbols
(cached by Windhawk) for the modules on Explorer's navigation path only,
loaded when the mod starts; a "ready" line follows. Nothing is downloaded
while stalls are sampled. Other modules show as module+offset, and their
timestamp and size are logged once for an offline lookup.

The sampled thread is suspended only to copy its registers and stack; all
unwinding, symbol lookup and logging run on the copy after it resumes.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- thresholdMs: 25
  $name: Stall threshold (ms)
  $description: A dispatched message running longer than this is sampled
- sampleMs: 5
  $name: Sample spacing (ms)
- inclusiveLines: 40
  $name: Functions listed per stall
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cwchar>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

std::atomic<DWORD> thresholdMs{25}, sampleMs{5}, inclusiveLines{40};

// The dispatch being watched (one thread at a time).
std::atomic<DWORD> watchThread{0};
std::atomic<unsigned long long> watchSequence{0}; // Odd while it runs.
std::atomic<UINT> watchMessage{0};
std::atomic<HWND> watchHwnd{nullptr};
std::atomic<ULONGLONG> watchStarted{0};
thread_local unsigned dispatchDepth = 0;

std::atomic<bool> stopping{false};
HANDLE samplerThread = nullptr, beginEvent = nullptr, endEvent = nullptr;

using NtQueryInformationThread_t = LONG(NTAPI*)(HANDLE, int, PVOID, ULONG, PULONG);
ULONG64 StackBase(HANDLE thread) {
    static const auto query = reinterpret_cast<NtQueryInformationThread_t>(
        GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
    struct { LONG exitStatus; PVOID teb; PVOID process, thread; KAFFINITY affinity; LONG priority, basePriority; } basic{};
    if (!query || query(thread, 0 /* ThreadBasicInformation */, &basic, sizeof(basic), nullptr) < 0 || !basic.teb) return 0;
    return reinterpret_cast<ULONG64>(static_cast<NT_TIB*>(basic.teb)->StackBase);
}

// Return addresses of the suspended thread, innermost first.
size_t Sample(HANDLE thread, ULONG64 stackBase, std::vector<unsigned char>& copy, std::array<ULONG64, 128>& frames) {
    CONTEXT context{};
    context.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
    if (SuspendThread(thread) == static_cast<DWORD>(-1)) return 0;
    size_t size = 0;
    if (GetThreadContext(thread, &context) && context.Rsp && context.Rsp < stackBase) {
        size = static_cast<size_t>(std::min<ULONG64>(stackBase - context.Rsp, copy.size()));
        memcpy(copy.data(), reinterpret_cast<const void*>(context.Rsp), size); // No allocation, no lock.
    }
    ResumeThread(thread);
    if (!size) return 0;
    // Addresses inside the copied range move with it (saved frame pointers too).
    const ULONG64 low = context.Rsp, high = low + size, base = reinterpret_cast<ULONG64>(copy.data());
    for (size_t offset = 0; offset + sizeof(ULONG64) <= size; offset += sizeof(ULONG64)) {
        ULONG64 word; memcpy(&word, copy.data() + offset, sizeof(word));
        if (word >= low && word < high) { word = word - low + base; memcpy(copy.data() + offset, &word, sizeof(word)); }
    }
    for (DWORD64* r : {&context.Rax, &context.Rbx, &context.Rcx, &context.Rdx, &context.Rsi, &context.Rdi,
                       &context.Rsp, &context.Rbp, &context.R8, &context.R9, &context.R10, &context.R11,
                       &context.R12, &context.R13, &context.R14, &context.R15})
        if (*r >= low && *r < high) *r = *r - low + base;
    size_t count = 0;
    while (count < frames.size() && context.Rip) {
        frames[count++] = context.Rip;
        if (context.Rsp < base || context.Rsp + sizeof(ULONG64) > base + size) break;
        DWORD64 image = 0;
        if (auto* function = RtlLookupFunctionEntry(context.Rip, &image, nullptr)) {
            PVOID handler = nullptr; DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, context.Rip, function, &context, &handler, &establisher, nullptr);
        } else { // Leaf: the return address is on top.
            memcpy(&context.Rip, reinterpret_cast<const void*>(context.Rsp), sizeof(DWORD64));
            context.Rsp += sizeof(DWORD64);
        }
    }
    return count;
}

// Symbols, per module (sampler thread only).
struct SymbolTable {
    std::wstring module;
    std::vector<std::pair<ULONG64, std::wstring>> symbols; // By address.
};
std::unordered_map<ULONG64, SymbolTable> tables;
std::unordered_map<ULONG64, std::wstring> names; // Address -> description.
wchar_t windowsDirectory[MAX_PATH]{};

// Loads only before sampling starts (load = true). A module loaded later is
// shown as module+offset: no download ever runs while stalls are sampled.
const SymbolTable* TableFor(HMODULE module, bool load) {
    const auto base = reinterpret_cast<ULONG64>(module);
    if (auto it = tables.find(base); it != tables.end()) return &it->second;
    SymbolTable table;
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(module, path, ARRAYSIZE(path));
    const wchar_t* file = wcsrchr(path, L'\\');
    table.module = file ? file + 1 : path;
    const size_t windows = wcslen(windowsDirectory);
    if (load && windows && !_wcsnicmp(path, windowsDirectory, windows)) { // Microsoft's public symbols.
        WH_FIND_SYMBOL found{};
        if (HANDLE search = Wh_FindFirstSymbol(module, nullptr, &found)) {
            do {
                if (found.symbol && found.address)
                    table.symbols.emplace_back(reinterpret_cast<ULONG64>(found.address), found.symbol);
            } while (!stopping.load(std::memory_order_acquire) && Wh_FindNextSymbol(search, &found));
            Wh_FindCloseSymbol(search);
        }
        std::sort(table.symbols.begin(), table.symbols.end());
        Wh_Log(L"[StallProfiler] symbols %s: %zu", table.module.c_str(), table.symbols.size());
    }
    if (table.symbols.empty()) { // Identity for an offline symbol lookup.
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const BYTE*>(module) + dos->e_lfanew);
        Wh_Log(L"[StallProfiler] module %s timestamp=%08lX size=%08lX", table.module.c_str(),
            nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
    }
    return &tables.emplace(base, std::move(table)).first->second;
}

// "module!function" (with the offset only when no symbol covers it).
const std::wstring& Describe(ULONG64 address) {
    if (auto it = names.find(address); it != names.end()) return it->second;
    HMODULE module = nullptr;
    wchar_t text[256];
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(address), &module) || !module) {
        swprintf_s(text, L"0x%llX", static_cast<unsigned long long>(address));
    } else {
        const auto* table = TableFor(module, false);
        const ULONG64 rva = address - reinterpret_cast<ULONG64>(module);
        auto it = std::upper_bound(table->symbols.begin(), table->symbols.end(), address,
            [](ULONG64 value, const auto& entry) { return value < entry.first; });
        if (it != table->symbols.begin()) {
            --it;
            swprintf_s(text, L"%.40s!%.180s", table->module.c_str(), it->second.c_str());
        } else swprintf_s(text, L"%.40s+0x%llX", table->module.c_str(), static_cast<unsigned long long>(rva));
    }
    return names.emplace(address, text).first->second;
}

void Report(DWORD tid, HWND hwnd, UINT message, ULONGLONG elapsed, const std::vector<std::vector<ULONG64>>& samples) {
    std::map<std::wstring, unsigned> self;
    struct Inclusive { unsigned count = 0; size_t depth = 0; };
    std::map<std::wstring, Inclusive> inclusive;
    for (const auto& sample : samples) {
        std::set<std::wstring> seen;
        for (size_t i = 0; i < sample.size(); ++i) {
            const auto& name = Describe(sample[i]);
            if (!i) ++self[name];
            if (seen.insert(name).second) { auto& entry = inclusive[name]; ++entry.count; entry.depth += i; }
        }
    }
    wchar_t cls[64]{}; GetClassNameW(hwnd, cls, ARRAYSIZE(cls));
    Wh_Log(L"[StallProfiler] STALL thread=%lu class=%s message=0x%X elapsed=%llu ms samples=%zu",
        tid, cls, message, elapsed, samples.size());
    std::vector<std::pair<unsigned, std::wstring>> leaf;
    for (const auto& [name, count] : self) leaf.emplace_back(count, name);
    std::sort(leaf.begin(), leaf.end(), std::greater<>());
    for (size_t i = 0; i < leaf.size() && i < 8; ++i)
        Wh_Log(L"[StallProfiler]   self %3u%% %s", leaf[i].first * 100 / unsigned(samples.size()), leaf[i].second.c_str());
    std::vector<std::tuple<unsigned, double, std::wstring>> ranked;
    for (const auto& [name, entry] : inclusive)
        ranked.emplace_back(entry.count, double(entry.depth) / entry.count, name);
    // Most samples first; among equals, the innermost (the most specific step).
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        return std::get<0>(a) != std::get<0>(b) ? std::get<0>(a) > std::get<0>(b) : std::get<1>(a) < std::get<1>(b);
    });
    const size_t lines = inclusiveLines.load(std::memory_order_relaxed);
    for (size_t i = 0; i < ranked.size() && i < lines; ++i)
        Wh_Log(L"[StallProfiler]   incl %3u%% depth=%5.1f %s", std::get<0>(ranked[i]) * 100 / unsigned(samples.size()),
            std::get<1>(ranked[i]), std::get<2>(ranked[i]).c_str());
    const auto& middle = samples[samples.size() / 2];
    for (size_t i = 0; i < middle.size(); ++i)
        Wh_Log(L"[StallProfiler]   stack[%zu] %s", i, Describe(middle[i]).c_str());
}

DWORD WINAPI SamplerProc(LPVOID) {
    GetWindowsDirectoryW(windowsDirectory, ARRAYSIZE(windowsDirectory));
    // Names come only from the modules on Explorer's navigation path, whose
    // symbols Windhawk has already cached; they load before sampling starts
    // and nothing else is ever downloaded. Every other module is logged as
    // module+offset, with its timestamp and size (below) for offline lookup.
    for (const wchar_t* name : {L"ExplorerFrame.dll", L"shell32.dll", L"windows.storage.dll", L"dui70.dll",
            L"DUser.dll", L"user32.dll", L"win32u.dll", L"shcore.dll", L"combase.dll", L"ntdll.dll",
            L"KernelBase.dll", L"kernel32.dll", L"comctl32.dll", L"gdi32full.dll", L"gdi32.dll", L"imm32.dll",
            L"msctf.dll", L"atlthunk.dll", L"rpcrt4.dll"}) {
        if (stopping.load(std::memory_order_acquire)) return 0;
        if (const HMODULE module = GetModuleHandleW(name)) TableFor(module, true);
    }
    Wh_Log(L"[StallProfiler] ready");
    // Stalls that began while symbols loaded are not reported.
    ResetEvent(beginEvent);
    std::vector<unsigned char> copy(1024 * 1024);
    std::vector<std::vector<ULONG64>> samples;
    std::array<ULONG64, 128> frames{};
    while (WaitForSingleObject(beginEvent, INFINITE) == WAIT_OBJECT_0 && !stopping.load(std::memory_order_acquire)) {
        const auto sequence = watchSequence.load(std::memory_order_acquire);
        const DWORD tid = watchThread.load(std::memory_order_acquire);
        if (!(sequence & 1) || !tid) continue;
        const ULONGLONG started = watchStarted.load(std::memory_order_relaxed);
        const UINT message = watchMessage.load(std::memory_order_relaxed);
        const HWND hwnd = watchHwnd.load(std::memory_order_relaxed);
        const ULONGLONG threshold = thresholdMs.load(std::memory_order_relaxed);
        HANDLE thread = nullptr;
        ULONG64 stackBase = 0;
        samples.clear();
        // A message that returns before the threshold costs this one wait.
        DWORD wait = static_cast<DWORD>(threshold);
        while (!stopping.load(std::memory_order_acquire) && watchSequence.load(std::memory_order_acquire) == sequence) {
            WaitForSingleObject(endEvent, wait);
            if (watchSequence.load(std::memory_order_acquire) != sequence) break;
            const ULONGLONG age = GetTickCount64() - started;
            if (age < threshold) { wait = static_cast<DWORD>(threshold - age); continue; }
            wait = sampleMs.load(std::memory_order_relaxed);
            if (!thread) {
                thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid);
                if (!thread || !(stackBase = StackBase(thread))) break;
            }
            const size_t count = Sample(thread, stackBase, copy, frames);
            // A sample taken as the message returned belongs to later work.
            if (count && watchSequence.load(std::memory_order_acquire) == sequence)
                samples.emplace_back(frames.begin(), frames.begin() + count);
        }
        if (thread) CloseHandle(thread);
        if (!samples.empty() && !stopping.load(std::memory_order_acquire))
            Report(tid, hwnd, message, GetTickCount64() - started, samples);
    }
    return 0;
}

using DispatchMessageW_t = decltype(&DispatchMessageW);
DispatchMessageW_t DispatchMessageWOriginal;
LRESULT WINAPI DispatchMessageWHook(const MSG* msg) {
    bool watching = false;
    if (!dispatchDepth++ && !stopping.load(std::memory_order_acquire)) {
        DWORD idle = 0;
        if (watchThread.compare_exchange_strong(idle, GetCurrentThreadId(), std::memory_order_acq_rel)) {
            watching = true;
            watchMessage.store(msg ? msg->message : 0, std::memory_order_relaxed);
            watchHwnd.store(msg ? msg->hwnd : nullptr, std::memory_order_relaxed);
            watchStarted.store(GetTickCount64(), std::memory_order_relaxed);
            watchSequence.fetch_add(1, std::memory_order_acq_rel);
            SetEvent(beginEvent);
        }
    }
    const LRESULT result = DispatchMessageWOriginal(msg);
    --dispatchDepth;
    if (watching) {
        watchSequence.fetch_add(1, std::memory_order_acq_rel);
        watchThread.store(0, std::memory_order_release);
        SetEvent(endEvent);
    }
    return result;
}

void LoadSettings() {
    thresholdMs = static_cast<DWORD>(std::max(5, Wh_GetIntSetting(L"thresholdMs")));
    sampleMs = static_cast<DWORD>(std::max(1, Wh_GetIntSetting(L"sampleMs")));
    inclusiveLines = static_cast<DWORD>(std::max(5, Wh_GetIntSetting(L"inclusiveLines")));
}

} // namespace

BOOL Wh_ModInit() {
    LoadSettings();
    beginEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    endEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!beginEvent || !endEvent) return FALSE;
    samplerThread = CreateThread(nullptr, 0, SamplerProc, nullptr, 0, nullptr);
    if (!samplerThread) return FALSE;
    return Wh_SetFunctionHook(reinterpret_cast<void*>(DispatchMessageW),
        reinterpret_cast<void*>(DispatchMessageWHook), reinterpret_cast<void**>(&DispatchMessageWOriginal));
}

void Wh_ModSettingsChanged() { LoadSettings(); }

void Wh_ModUninit() {
    // Hooks are already removed. The events stay open: a dispatch that began
    // before removal may still signal them as it returns.
    stopping.store(true, std::memory_order_release);
    SetEvent(beginEvent);
    if (samplerThread) { WaitForSingleObject(samplerThread, INFINITE); CloseHandle(samplerThread); }
}
