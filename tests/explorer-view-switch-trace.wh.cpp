// ==WindhawkMod==
// @id              explorer-view-switch-trace
// @name            Explorer view switch trace
// @description     Temporary diagnostic: how Explorer swaps its Home (modern) and folder (classic) views
// @version         0.1
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lsynchronization
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Temporary diagnostic. Enable debug logging for this mod (and the GPU overlay
mod), open a new Explorer window on Home, click a folder in Home, then save
the [ViewTrace] lines and disable this mod.

It records, for windows inside Explorer frames only:
- creation, show, hide, reparent and destruction of the tab, folder host,
  folder view, file list, WinUI/XAML islands and the GPU overlay, with class,
  parent, visibility, styles and size;
- every ShowWindow/SetWindowPos call that shows or hides one of them, with
  the calling stack as module+offset, to tell Explorer's own changes from a
  mod's.
Calls pass through unchanged. No file or folder names are logged.
*/
// ==/WindhawkModReadme==

#include <windows.h>
#include <atomic>
#include <cwchar>

namespace {
std::atomic<bool> stopping{false};
std::atomic<unsigned> callbacks{0};
std::atomic<unsigned long long> sequence{0};
thread_local bool logging = false;
LARGE_INTEGER g_frequency{}, g_start{};
HANDLE g_thread = nullptr;
DWORD g_threadId = 0;

struct PreserveError {
    DWORD value = GetLastError();
    ~PreserveError() { SetLastError(value); }
};
#define Log(...) do { PreserveError preserve; Wh_Log(__VA_ARGS__); } while (0)
struct Callback {
    Callback() { callbacks.fetch_add(1, std::memory_order_acquire); }
    ~Callback() { PreserveError p; if (callbacks.fetch_sub(1, std::memory_order_release) == 1) WakeByAddressAll(&callbacks); }
};

double Now() {
    LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
    return double(now.QuadPart - g_start.QuadPart) * 1000.0 / double(g_frequency.QuadPart);
}

// The view-level windows of an Explorer tab. Others are ignored.
bool Interesting(const wchar_t* cls) {
    static const wchar_t* const kClasses[] = {
        L"ShellTabWindowClass", L"CtrlNotifySink", L"SHELLDLL_DefView", L"DirectUIHWND", L"SysListView32",
        L"Microsoft.UI.Content.DesktopChildSiteBridge", L"Windows.UI.Composition.DesktopWindowContentBridge",
        L"DesktopWindowXamlSource", L"Windows.UI.Core.CoreWindow", L"XamlExplorerHostIslandWindow",
        L"local@gpu-accelerated-explorer-view-overlay"};
    for (const auto* known : kClasses) if (!_wcsicmp(cls, known)) return true;
    return wcsstr(cls, L"Xaml") || wcsstr(cls, L"Island") || wcsstr(cls, L"gpu-accelerated");
}
bool InExplorerFrame(HWND hwnd) {
    const HWND root = GetAncestor(hwnd, GA_ROOT);
    wchar_t cls[64]{};
    return root && GetClassNameW(root, cls, ARRAYSIZE(cls)) && !_wcsicmp(cls, L"CabinetWClass");
}
bool Watched(HWND hwnd, wchar_t* cls, int length) {
    return hwnd && GetClassNameW(hwnd, cls, length) && Interesting(cls) && InExplorerFrame(hwnd);
}

void Describe(unsigned long long id, const wchar_t* what, HWND hwnd, const wchar_t* cls) {
    const HWND parent = GetParent(hwnd);
    wchar_t parentClass[96]{};
    if (parent) GetClassNameW(parent, parentClass, ARRAYSIZE(parentClass));
    RECT rect{}; GetWindowRect(hwnd, &rect);
    const LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE), ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    Log(L"[ViewTrace %llu] t=%.1f %s hwnd=%p class=%s parent=%p/%s root=%p tid=%lu visible=%d style=%08llX ex=%08llX size=%ldx%ld",
        id, Now(), what, hwnd, cls, parent, parentClass, GetAncestor(hwnd, GA_ROOT), GetWindowThreadProcessId(hwnd, nullptr),
        IsWindowVisible(hwnd) != FALSE, static_cast<unsigned long long>(style), static_cast<unsigned long long>(ex),
        rect.right - rect.left, rect.bottom - rect.top);
}

void Stack(unsigned long long id) {
    PreserveError preserve;
    if (logging || stopping.load(std::memory_order_acquire)) return;
    logging = true;
    void* frames[20]{};
    const USHORT count = CaptureStackBackTrace(2, ARRAYSIZE(frames), frames, nullptr);
    for (USHORT i = 0; i < count; ++i) {
        HMODULE module = nullptr; wchar_t path[MAX_PATH]{};
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(frames[i]), &module) && GetModuleFileNameW(module, path, ARRAYSIZE(path))) {
            const auto* name = wcsrchr(path, L'\\'); name = name ? name + 1 : path;
            Log(L"[ViewTrace %llu]   stack[%u] %s+0x%llX", id, i, name,
                static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(frames[i]) - reinterpret_cast<ULONG_PTR>(module)));
        } else Log(L"[ViewTrace %llu]   stack[%u] %p", id, i, frames[i]);
    }
    logging = false;
}

// Visibility changes made by calls: who shows or hides which view window.
using ShowWindow_t = BOOL(WINAPI*)(HWND, int);
using SetWindowPos_t = BOOL(WINAPI*)(HWND, HWND, int, int, int, int, UINT);
ShowWindow_t ShowWindow_Original = nullptr;
SetWindowPos_t SetWindowPos_Original = nullptr;
void TraceCall(const wchar_t* api, HWND hwnd, bool show) {
    if (logging || stopping.load(std::memory_order_acquire)) return;
    wchar_t cls[96]{};
    if (!Watched(hwnd, cls, ARRAYSIZE(cls))) return;
    const auto id = ++sequence;
    wchar_t what[64]; swprintf_s(what, L"%s(%s)", api, show ? L"show" : L"hide");
    Describe(id, what, hwnd, cls);
    Stack(id);
}
BOOL WINAPI ShowWindow_Hook(HWND hwnd, int command) {
    Callback callback;
    TraceCall(L"ShowWindow", hwnd, command != SW_HIDE);
    return ShowWindow_Original(hwnd, command);
}
BOOL WINAPI SetWindowPos_Hook(HWND hwnd, HWND after, int x, int y, int cx, int cy, UINT flags) {
    Callback callback;
    if (flags & (SWP_SHOWWINDOW | SWP_HIDEWINDOW)) TraceCall(L"SetWindowPos", hwnd, (flags & SWP_SHOWWINDOW) != 0);
    return SetWindowPos_Original(hwnd, after, x, y, cx, cy, flags);
}

// Window lifecycle as Windows reports it (also catches direct style changes).
void CALLBACK OnEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG object, LONG child, DWORD, DWORD) {
    Callback callback;
    if (stopping.load(std::memory_order_acquire) || object != OBJID_WINDOW || child != CHILDID_SELF) return;
    wchar_t cls[96]{};
    if (event == EVENT_OBJECT_DESTROY) {
        if (!hwnd || !GetClassNameW(hwnd, cls, ARRAYSIZE(cls)) || !Interesting(cls)) return;
    } else if (!Watched(hwnd, cls, ARRAYSIZE(cls))) return;
    const wchar_t* name = event == EVENT_OBJECT_CREATE ? L"CREATE" : event == EVENT_OBJECT_SHOW ? L"SHOW" :
        event == EVENT_OBJECT_HIDE ? L"HIDE" : event == EVENT_OBJECT_DESTROY ? L"DESTROY" :
        event == EVENT_OBJECT_PARENTCHANGE ? L"PARENT" : L"EVENT";
    Describe(++sequence, name, hwnd, cls);
}

DWORD WINAPI EventThread(LPVOID) {
    const DWORD process = GetCurrentProcessId();
    HWINEVENTHOOK lifecycle = SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_HIDE, nullptr, OnEvent, process, 0,
        WINEVENT_OUTOFCONTEXT);
    HWINEVENTHOOK parent = SetWinEventHook(EVENT_OBJECT_PARENTCHANGE, EVENT_OBJECT_PARENTCHANGE, nullptr, OnEvent, process, 0,
        WINEVENT_OUTOFCONTEXT);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    if (lifecycle) UnhookWinEvent(lifecycle);
    if (parent) UnhookWinEvent(parent);
    return 0;
}
}

BOOL Wh_ModInit() {
    QueryPerformanceFrequency(&g_frequency); QueryPerformanceCounter(&g_start);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    Wh_SetFunctionHook(reinterpret_cast<void*>(GetProcAddress(user32, "ShowWindow")),
        reinterpret_cast<void*>(ShowWindow_Hook), reinterpret_cast<void**>(&ShowWindow_Original));
    Wh_SetFunctionHook(reinterpret_cast<void*>(GetProcAddress(user32, "SetWindowPos")),
        reinterpret_cast<void*>(SetWindowPos_Hook), reinterpret_cast<void**>(&SetWindowPos_Original));
    g_thread = CreateThread(nullptr, 0, EventThread, nullptr, 0, &g_threadId);
    Log(L"[ViewTrace] started");
    return TRUE;
}

void Wh_ModUninit() {
    stopping.store(true, std::memory_order_release);
    if (g_thread) {
        PostThreadMessageW(g_threadId, WM_QUIT, 0, 0);
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
    }
    // Hooks are removed before Uninit; wait for callbacks already inside.
    for (unsigned active; (active = callbacks.load(std::memory_order_acquire));)
        WaitOnAddress(&callbacks, &active, sizeof(active), INFINITE);
}
