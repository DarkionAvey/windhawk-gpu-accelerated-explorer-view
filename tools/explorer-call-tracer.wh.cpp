// ==WindhawkMod==
// @id              explorer-call-tracer
// @name            Explorer call tracer
// @description     Diagnostic: which Explorer functions build the empty-space menu and update the status bar
// @version         0.8
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lpropsys -lole32
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Findings and usage: docs/probes/explorer/empty-space-menu-sort-group-status-count.md in the mod's repository.

Diagnostic, alongside any other mod. Enable debug logging, reproduce, save
the [CallTracer] lines and disable this mod.

Every function of the listed Windows modules whose public-symbol name
contains one of the patterns is hooked with a generic pass-through stub that
logs the function, its caller and its `this` (first argument), then runs the
original unchanged.

- Menu patterns are logged in call order only while Explorer's window thread
  dispatches a right-click, the context-menu key, Shift+F10 or a menu
  command (the whole menu build, the menu loop and the chosen command).
  Each such dispatch is logged as a "begin"/"end" pair.
- Status patterns are logged at any time; identical consecutive calls are
  collapsed into a repeat count.

Symbols come from Windhawk's symbol cache when the mod starts (the first run
may download them once). Nothing is resolved while tracing.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- modules: shell32.dll,ExplorerFrame.dll,windows.storage.dll
  $name: Modules
- menuPatterns: CDefView::,ContextMenu,CDefFolderMenu,BackgroundMenu,ArrangeBy,SortColumns,GroupBy,CreateViewObject,GetItemObject,InvokeCommand,QueryContextMenu,_OnSort,_DoSort,_OnGroup
  $name: Menu patterns
  $description: Comma-separated, case-sensitive substrings of symbol names
- statusPatterns: InvokeContextMenuWithTipTest,ShouldShowMiniMenu,_OnContextMenu,_DoContextMenu,_GetShellItemArrayView,InvokeCommand,SetSortColumns,SetGroupBy,_OnArrange,_OnGroup,_OnSort,_OnCommand,OnCommand,ArrangeBy,_DoSort,SetGroupSubsetCount
  $name: Always-logged patterns
  $description: Logged at any time (the modern menu invokes its command after the right-click has returned)
- maxHooks: 1500
  $name: Hook limit
- maxLinesPerAction: 3000
  $name: Menu lines per action
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>
#include <windows.h>
#include <propsys.h>
#include <propkey.h>
#include <shobjidl.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

struct Candidate { void* target; std::wstring name; unsigned char groups; };
enum Group : unsigned char { kMenu = 1, kStatus = 2 };

struct Hook {
    void* target = nullptr;
    void* original = nullptr; // Read by the stub.
    std::wstring name;
    unsigned char groups = 0;
};
std::vector<Hook> hooks; // Fixed size once hooks are set (stubs hold &original).

struct Module { ULONG64 base = 0, end = 0; std::wstring name; std::vector<std::pair<ULONG64, const std::wstring*>> symbols; };
std::vector<Module> modules;
std::vector<std::wstring> symbolNames; // Storage for Module::symbols.

std::atomic<bool> stopping{false};
int maxLinesPerAction = 3000;
thread_local bool inLogger = false;
thread_local int actionDepth = 0;
thread_local int actionLines = 0;
thread_local size_t lastStatus = SIZE_MAX;
thread_local ULONG64 lastStatusCaller = 0;
thread_local unsigned statusRepeats = 0;

std::vector<std::wstring> Split(PCWSTR text) {
    std::vector<std::wstring> out;
    std::wstring item;
    for (PCWSTR p = text;; ++p) {
        if (!*p || *p == L',') {
            while (!item.empty() && item.back() == L' ') item.pop_back();
            size_t s = item.find_first_not_of(L' ');
            if (s != std::wstring::npos) out.push_back(item.substr(s));
            item.clear();
            if (!*p) break;
        } else item += *p;
    }
    return out;
}

std::wstring Describe(ULONG64 address) {
    wchar_t text[300];
    for (const auto& m : modules) {
        if (address < m.base || address >= m.end) continue;
        auto it = std::upper_bound(m.symbols.begin(), m.symbols.end(), address,
            [](ULONG64 v, const auto& e) { return v < e.first; });
        if (it != m.symbols.begin()) {
            --it;
            swprintf_s(text, L"%s!%.200s+0x%llX", m.name.c_str(), it->second->c_str(),
                static_cast<unsigned long long>(address - it->first));
        } else swprintf_s(text, L"%s+0x%llX", m.name.c_str(), static_cast<unsigned long long>(address - m.base));
        return text;
    }
    HMODULE module = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(address), &module) && module) {
        wchar_t path[MAX_PATH]{};
        GetModuleFileNameW(module, path, ARRAYSIZE(path));
        const wchar_t* file = wcsrchr(path, L'\\');
        swprintf_s(text, L"%s+0x%llX", file ? file + 1 : path,
            static_cast<unsigned long long>(address - reinterpret_cast<ULONG64>(module)));
    } else swprintf_s(text, L"0x%llX", static_cast<unsigned long long>(address));
    return text;
}

void FlushStatusRepeats() {
    if (statusRepeats) Wh_Log(L"[CallTracer] status   (previous call repeated %u more times)", statusRepeats);
    statusRepeats = 0;
}

bool Readable(ULONG64 address, size_t bytes) {
    if (address < 0x10000) return false;
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) || info.State != MEM_COMMIT ||
        (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
        !(info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE)))
        return false;
    return address + bytes <= reinterpret_cast<ULONG64>(info.BaseAddress) + info.RegionSize;
}

// A property key's canonical name ("System.ItemTypeText"), when the argument
// points at one.
std::wstring KeyName(ULONG64 address) {
    if (!Readable(address, sizeof(PROPERTYKEY))) return {};
    PWSTR name = nullptr;
    std::wstring out;
    if (SUCCEEDED(PSGetNameFromPropertyKey(*reinterpret_cast<const PROPERTYKEY*>(address), &name)) && name) out = name;
    CoTaskMemFree(name);
    return out;
}

// shobjidl_core.h ISortColumnArray (declared here: not in every SDK).
struct ISortColumnArrayLocal : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetCount(UINT* count) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT index, SORTCOLUMN* column) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSortType(int* type) = 0;
};

// The first arguments, with property keys and sort-column arrays decoded.
std::wstring Arguments(const Hook& hook, const ULONG64* regs) {
    wchar_t text[160];
    swprintf_s(text, L"a1=0x%llX a2=0x%llX a3=0x%llX", static_cast<unsigned long long>(regs[2]),
        static_cast<unsigned long long>(regs[1]), static_cast<unsigned long long>(regs[0]));
    std::wstring out = text;
    if (hook.name.find(L"_tagpropertykey") != std::wstring::npos) {
        for (int i = 2; i >= 0; --i)
            if (auto name = KeyName(regs[i]); !name.empty()) out += L" a" + std::to_wstring(3 - i) + L"key=" + name;
    }
    if (hook.name.find(L"ISortColumnArray") != std::wstring::npos && Readable(regs[2], sizeof(void*))) {
        auto* array = reinterpret_cast<ISortColumnArrayLocal*>(regs[2]);
        UINT count = 0;
        if (SUCCEEDED(array->GetCount(&count))) {
            out += L" sort=[";
            for (UINT i = 0; i < count && i < 8; ++i) {
                SORTCOLUMN column{};
                if (FAILED(array->GetAt(i, &column))) break;
                PWSTR name = nullptr;
                PSGetNameFromPropertyKey(column.propkey, &name);
                out += (i ? L", " : L"") + std::wstring(name ? name : L"?") + (column.direction == SORT_DESCENDING ? L" desc" : L" asc");
                CoTaskMemFree(name);
            }
            out += L"]";
        }
    }
    return out;
}

// Called by every stub before it jumps to the original. regs: the saved
// r9, r8, rdx, rcx and the return address, in that order.
extern "C" void __stdcall OnCall(size_t index, const ULONG64* regs) {
    if (inLogger || stopping.load(std::memory_order_relaxed) || index >= hooks.size()) return;
    inLogger = true;
    const DWORD error = GetLastError();
    const Hook& hook = hooks[index];
    const ULONG64 self = regs[3], caller = regs[4];
    if ((hook.groups & kMenu) && actionDepth && actionLines < maxLinesPerAction) {
        ++actionLines;
        // An always-logged function keeps its arguments inside an action too.
        Wh_Log(L"[CallTracer] menu   %.220s  this=%p  %s  from %s", hook.name.c_str(), reinterpret_cast<void*>(self),
            (hook.groups & kStatus) ? Arguments(hook, regs).c_str() : L"", Describe(caller).c_str());
    } else if (hook.groups & kStatus) {
        if (index == lastStatus && caller == lastStatusCaller) ++statusRepeats;
        else {
            FlushStatusRepeats();
            lastStatus = index; lastStatusCaller = caller;
            Wh_Log(L"[CallTracer] status %.220s  this=%p  %s  from %s", hook.name.c_str(), reinterpret_cast<void*>(self),
                Arguments(hook, regs).c_str(), Describe(caller).c_str());
        }
    }
    SetLastError(error);
    inLogger = false;
}

// x64 pass-through stub: keeps rcx/rdx/r8/r9 and xmm0-3, calls OnCall(index,
// saved registers), then jumps to the original with the stack as it came.
void* BuildStub(BYTE* p, size_t index, void** originalSlot) {
    BYTE* start = p;
    auto put = [&](std::initializer_list<BYTE> bytes) { for (BYTE b : bytes) *p++ = b; };
    auto imm = [&](ULONG64 v) { memcpy(p, &v, 8); p += 8; };
    put({0x51, 0x52, 0x41, 0x50, 0x41, 0x51});             // push rcx, rdx, r8, r9
    put({0x48, 0x83, 0xEC, 0x68});                         // sub rsp, 0x68 (aligned)
    put({0xF3, 0x0F, 0x7F, 0x44, 0x24, 0x20});             // movdqu [rsp+20h], xmm0
    put({0xF3, 0x0F, 0x7F, 0x4C, 0x24, 0x30});             // xmm1
    put({0xF3, 0x0F, 0x7F, 0x54, 0x24, 0x40});             // xmm2
    put({0xF3, 0x0F, 0x7F, 0x5C, 0x24, 0x50});             // xmm3
    put({0x48, 0xB9}); imm(index);                         // mov rcx, index
    put({0x48, 0x8D, 0x54, 0x24, 0x68});                   // lea rdx, [rsp+68h] (saved registers)
    put({0x48, 0xB8}); imm(reinterpret_cast<ULONG64>(&OnCall)); // mov rax, OnCall
    put({0xFF, 0xD0});                                     // call rax
    put({0xF3, 0x0F, 0x6F, 0x44, 0x24, 0x20});             // movdqu xmm0, [rsp+20h]
    put({0xF3, 0x0F, 0x6F, 0x4C, 0x24, 0x30});
    put({0xF3, 0x0F, 0x6F, 0x54, 0x24, 0x40});
    put({0xF3, 0x0F, 0x6F, 0x5C, 0x24, 0x50});
    put({0x48, 0x83, 0xC4, 0x68});                         // add rsp, 0x68
    put({0x41, 0x59, 0x41, 0x58, 0x5A, 0x59});             // pop r9, r8, rdx, rcx
    put({0x48, 0xB8}); imm(reinterpret_cast<ULONG64>(originalSlot)); // mov rax, &original
    put({0x48, 0x8B, 0x00});                               // mov rax, [rax]
    put({0xFF, 0xE0});                                     // jmp rax
    return start;
}
constexpr size_t kStubSize = 160;
constexpr size_t kMinFunctionBytes = 32;

bool IsExecutable(void* address) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(address, &info, sizeof(info))) return false;
    return info.State == MEM_COMMIT &&
        (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

bool IsTriggeringAction(const MSG* msg) {
    if (!msg) return false;
    switch (msg->message) {
    case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_CONTEXTMENU: case WM_COMMAND: case WM_MENUCOMMAND:
        return true;
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        return msg->wParam == VK_APPS || (msg->wParam == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000));
    }
    return false;
}

using DispatchMessageW_t = decltype(&DispatchMessageW);
DispatchMessageW_t DispatchMessageWOriginal;
LRESULT WINAPI DispatchMessageWHook(const MSG* msg) {
    const bool action = !stopping.load(std::memory_order_relaxed) && IsTriggeringAction(msg);
    if (action) {
        if (!actionDepth++) actionLines = 0;
        wchar_t cls[64]{}; GetClassNameW(msg->hwnd, cls, ARRAYSIZE(cls));
        Wh_Log(L"[CallTracer] begin message=0x%X wParam=0x%llX hwnd=%p class=%s", msg->message,
            static_cast<unsigned long long>(msg->wParam), msg->hwnd, cls);
    }
    const LRESULT result = DispatchMessageWOriginal(msg);
    if (action) {
        Wh_Log(L"[CallTracer] end message=0x%X lines=%d", msg->message, actionLines);
        --actionDepth;
    }
    return result;
}

// The qualified function name alone ("CDefView::GetFolder"): no return type,
// parameters or template arguments, so a pattern names the function itself,
// never a type it is instantiated with (ComPtr<IContextMenu>::Release).
std::wstring QualifiedName(const std::wstring& symbol) {
    std::wstring out;
    int depth = 0;
    for (wchar_t c : symbol.substr(0, symbol.find(L'('))) {
        if (c == L'<') ++depth;
        else if (c == L'>') --depth;
        else if (!depth) out += c;
    }
    const size_t space = out.rfind(L' ');
    return space == std::wstring::npos ? out : out.substr(space + 1);
}

// Telemetry, feature-flag and smart-pointer plumbing: called everywhere,
// never the logic being traced.
bool IsPlumbing(const std::wstring& name) {
    // COM reference counting and interface queries (one shared body serves
    // many classes, so they flood a trace under whichever name they carry).
    for (PCWSTR suffix : {L"::AddRef", L"::Release", L"::QueryInterface"})
        if (name.size() >= wcslen(suffix) && !name.compare(name.size() - wcslen(suffix), wcslen(suffix), suffix)) return true;
    for (PCWSTR prefix : {L"tip2::", L"wil::", L"Microsoft::WRL::", L"ATL::", L"std::", L"tson::", L"SafeRelease", L"_tip_"})
        if (!name.compare(0, wcslen(prefix), prefix)) return true;
    return false;
}

bool Matches(const std::wstring& name, const std::vector<std::wstring>& patterns) {
    for (const auto& p : patterns) if (name.find(p) != std::wstring::npos) return true;
    return false;
}

} // namespace

BOOL Wh_ModInit() {
    maxLinesPerAction = std::max(10, Wh_GetIntSetting(L"maxLinesPerAction"));
    const size_t maxHooks = size_t(std::max(1, Wh_GetIntSetting(L"maxHooks")));
    auto readList = [](PCWSTR key) {
        PCWSTR value = Wh_GetStringSetting(key);
        auto list = Split(value);
        Wh_FreeStringSetting(value);
        return list;
    };
    const auto moduleNames = readList(L"modules");
    const auto menuPatterns = readList(L"menuPatterns");
    const auto statusPatterns = readList(L"statusPatterns");

    std::vector<Candidate> candidates;
    std::unordered_set<void*> seen;
    std::vector<std::pair<std::wstring, std::vector<std::pair<ULONG64, std::wstring>>>> raw;
    for (const auto& moduleName : moduleNames) {
        HMODULE module = LoadLibraryExW(moduleName.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) { Wh_Log(L"[CallTracer] module %s not loaded", moduleName.c_str()); continue; }
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const BYTE*>(module) + dos->e_lfanew);
        Module entry;
        entry.base = reinterpret_cast<ULONG64>(module);
        entry.end = entry.base + nt->OptionalHeader.SizeOfImage;
        entry.name = moduleName;
        std::vector<std::pair<ULONG64, std::wstring>> list;
        WH_FIND_SYMBOL found{};
        if (HANDLE search = Wh_FindFirstSymbol(module, nullptr, &found)) {
            do {
                if (!found.symbol || !found.address) continue;
                list.emplace_back(reinterpret_cast<ULONG64>(found.address), found.symbol);
                const std::wstring name = found.symbol;
                if (name.find(L'(') == std::wstring::npos || name.find(L'`') != std::wstring::npos ||
                    name.find(L"operator") != std::wstring::npos)
                    continue;
                const std::wstring qualified = QualifiedName(name);
                if (qualified.empty() || IsPlumbing(qualified)) continue;
                unsigned char groups = 0;
                if (Matches(qualified, menuPatterns)) groups |= kMenu;
                if (Matches(qualified, statusPatterns)) groups |= kStatus;
                if (!groups || !IsExecutable(found.address) || !seen.insert(found.address).second) continue;
                candidates.push_back({found.address, name, groups});
            } while (Wh_FindNextSymbol(search, &found));
            Wh_FindCloseSymbol(search);
        }
        std::sort(list.begin(), list.end());
        // A hook overwrites the first bytes of a function. A function shorter
        // than that (a getter, a fail-fast stub) would have its neighbour
        // overwritten too, so only functions with room for the patch and no
        // fail-fast (int 29h) in their first bytes are hooked.
        std::erase_if(candidates, [&](const Candidate& c) {
            const auto address = reinterpret_cast<ULONG64>(c.target);
            if (address < entry.base || address >= entry.end) return false; // Another module's.
            auto next = std::upper_bound(list.begin(), list.end(), address,
                [](ULONG64 v, const auto& e) { return v < e.first; });
            if (next == list.end() || next->first - address < kMinFunctionBytes) return true;
            const BYTE* code = static_cast<const BYTE*>(c.target);
            for (size_t i = 0; i + 1 < kMinFunctionBytes; ++i)
                if (code[i] == 0xCD && code[i + 1] == 0x29) return true;
            return false;
        });
        Wh_Log(L"[CallTracer] symbols %s: %zu", moduleName.c_str(), list.size());
        modules.push_back(std::move(entry));
        raw.emplace_back(moduleName, std::move(list));
    }
    // Symbol names for callers (stable storage before pointers are taken).
    size_t total = 0;
    for (const auto& r : raw) total += r.second.size();
    symbolNames.reserve(total);
    for (size_t i = 0; i < raw.size(); ++i)
        for (auto& [address, name] : raw[i].second) {
            symbolNames.push_back(std::move(name));
            modules[i].symbols.emplace_back(address, &symbolNames.back());
        }

    if (candidates.size() > maxHooks) {
        Wh_Log(L"[CallTracer] %zu functions match; hooking the first %zu (raise the hook limit or narrow the patterns)",
            candidates.size(), maxHooks);
        candidates.resize(maxHooks);
    }
    hooks.resize(candidates.size());
    BYTE* stubs = static_cast<BYTE*>(VirtualAlloc(nullptr, kStubSize * std::max<size_t>(1, candidates.size()),
        MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!stubs) return FALSE;
    size_t hooked = 0;
    for (size_t i = 0; i < candidates.size(); ++i) {
        hooks[i].target = candidates[i].target;
        hooks[i].name = std::move(candidates[i].name);
        hooks[i].groups = candidates[i].groups;
        void* stub = BuildStub(stubs + i * kStubSize, i, &hooks[i].original);
        if (Wh_SetFunctionHook(hooks[i].target, stub, &hooks[i].original)) {
            ++hooked;
            Wh_Log(L"[CallTracer] hook %c%c %.240s", (hooks[i].groups & kMenu) ? L'M' : L'-',
                (hooks[i].groups & kStatus) ? L'S' : L'-', hooks[i].name.c_str());
        }
    }
    FlushInstructionCache(GetCurrentProcess(), stubs, kStubSize * candidates.size());
    Wh_Log(L"[CallTracer] ready: %zu of %zu functions hooked", hooked, candidates.size());
    // The stubs stay allocated: a call already inside one may still be returning.
    return Wh_SetFunctionHook(reinterpret_cast<void*>(DispatchMessageW),
        reinterpret_cast<void*>(DispatchMessageWHook), reinterpret_cast<void**>(&DispatchMessageWOriginal));
}

void Wh_ModUninit() { stopping.store(true, std::memory_order_release); }
