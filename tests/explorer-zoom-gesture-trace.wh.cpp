// ==WindhawkMod==
// @id              explorer-zoom-gesture-trace
// @name            Explorer zoom gesture trace
// @description     Temporary diagnostic: how Explorer turns Ctrl+wheel and pinch into view changes
// @version         0.2
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -luuid
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Temporary diagnostic. Disable the GPU overlay mod. Enable debug logging for
this mod. In an Explorer window in Content view, make one slow touchpad pinch
out, then one slow pinch in, then one Ctrl+wheel step each way. Save the
[ZoomTrace] lines and disable this mod.

For every input message that Explorer's own windows dispatch and that can
carry a zoom (Ctrl+wheel, pointer, gesture and DirectManipulation hit-test),
it logs the time, the window class, the wheel delta and keys. After each such
message it logs Explorer's view mode and icon size when they changed.
Messages pass through unchanged. No file or folder names are logged.
*/
// ==/WindhawkModReadme==

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <windowsx.h>

namespace {
LARGE_INTEGER g_frequency{}, g_start{};
thread_local FOLDERVIEWMODE t_mode = FVM_AUTO;
thread_local int t_size = -1;
thread_local unsigned t_pointerUpdates = 0;
// Touchscreen contacts: the two tracked pointers and their last positions.
thread_local UINT32 t_ids[2] = {0, 0};
thread_local POINT t_points[2] = {};
thread_local double t_loggedSpan = 0.;

double Now() {
    LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
    return double(now.QuadPart - g_start.QuadPart) * 1000.0 / double(g_frequency.QuadPart);
}

const wchar_t* Name(UINT message) {
    switch (message) {
    case WM_MOUSEWHEEL: return L"WM_MOUSEWHEEL";
    case WM_GESTURE: return L"WM_GESTURE";
    case WM_POINTERDOWN: return L"WM_POINTERDOWN";
    case WM_POINTERUP: return L"WM_POINTERUP";
    case WM_POINTERUPDATE: return L"WM_POINTERUPDATE";
    case DM_POINTERHITTEST: return L"DM_POINTERHITTEST";
    case WM_POINTERWHEEL: return L"WM_POINTERWHEEL";
    }
    return nullptr;
}

// The tab or frame that owns the view answers WM_USER+7
// (CWM_GETISHELLBROWSER) with its browser. Try each ancestor.
void LogViewIfChanged(HWND hwnd, const wchar_t* cause) {
    IShellBrowser* browser = nullptr;
    for (HWND w = GetParent(hwnd); w && !browser; w = GetParent(w))
        browser = reinterpret_cast<IShellBrowser*>(SendMessageW(w, WM_USER + 7, 0, 0));
    if (!browser) { Wh_Log(L"[ZoomTrace] no shell browser for view query"); return; }
    IShellView* view = nullptr;
    if (FAILED(browser->QueryActiveShellView(&view)) || !view) return;
    IFolderView2* folder = nullptr;
    FOLDERVIEWMODE mode = FVM_AUTO; int size = 0;
    if (SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&folder)))) {
        folder->GetViewModeAndIconSize(&mode, &size);
        folder->Release();
    }
    view->Release();
    if (mode == t_mode && size == t_size) return;
    t_mode = mode; t_size = size;
    Wh_Log(L"[ZoomTrace] t=%.1f VIEW mode=%d size=%d after=%s", Now(), int(mode), size, cause);
}

using DispatchMessageW_t = decltype(&DispatchMessageW);
DispatchMessageW_t DispatchMessageW_Original;
LRESULT WINAPI DispatchMessageW_Hook(const MSG* msg) {
    const wchar_t* name = msg ? Name(msg->message) : nullptr;
    if (!name) return DispatchMessageW_Original(msg);
    wchar_t cls[64]{};
    GetClassNameW(msg->hwnd, cls, ARRAYSIZE(cls));
    if (msg->message == WM_POINTERDOWN || msg->message == WM_POINTERUPDATE || msg->message == WM_POINTERUP) {
        // Track two touch contacts; log their span when it changes by 1%.
        const UINT32 id = GET_POINTERID_WPARAM(msg->wParam);
        const POINT at{GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam)};
        int slot = id == t_ids[0] ? 0 : id == t_ids[1] ? 1 : -1;
        if (msg->message == WM_POINTERDOWN && slot < 0) { slot = !t_ids[0] ? 0 : !t_ids[1] ? 1 : -1; if (slot >= 0) t_ids[slot] = id; }
        if (slot >= 0) {
            t_points[slot] = at;
            if (msg->message == WM_POINTERUP) { t_ids[slot] = 0; t_loggedSpan = 0.; }
            else if (t_ids[0] && t_ids[1]) {
                const double dx = double(t_points[0].x - t_points[1].x), dy = double(t_points[0].y - t_points[1].y);
                const double span = __builtin_sqrt(dx * dx + dy * dy);
                if (t_loggedSpan <= 0. || span > t_loggedSpan * 1.01 || span < t_loggedSpan * .99) {
                    t_loggedSpan = span;
                    Wh_Log(L"[ZoomTrace] t=%.1f SPAN %.1f", Now(), span);
                }
            }
        }
    }
    if (msg->message == WM_POINTERUPDATE) {
        // Pointer updates are frequent: log every 10th, with a running count.
        if (++t_pointerUpdates % 10 == 1)
            Wh_Log(L"[ZoomTrace] t=%.1f %s #%u class=%s id=%u", Now(), name, t_pointerUpdates, cls,
                unsigned(GET_POINTERID_WPARAM(msg->wParam)));
    } else if (msg->message == WM_MOUSEWHEEL || msg->message == WM_POINTERWHEEL) {
        Wh_Log(L"[ZoomTrace] t=%.1f %s class=%s delta=%d keys=0x%X ctrl=%d", Now(), name, cls,
            int(GET_WHEEL_DELTA_WPARAM(msg->wParam)), unsigned(GET_KEYSTATE_WPARAM(msg->wParam)),
            (GetKeyState(VK_CONTROL) & 0x8000) ? 1 : 0);
    } else {
        Wh_Log(L"[ZoomTrace] t=%.1f %s class=%s wParam=0x%llX", Now(), name, cls,
            static_cast<unsigned long long>(msg->wParam));
    }
    const LRESULT result = DispatchMessageW_Original(msg);
    if (msg->message != WM_POINTERUPDATE || t_pointerUpdates % 10 == 1) LogViewIfChanged(msg->hwnd, name);
    return result;
}
}

BOOL Wh_ModInit() {
    QueryPerformanceFrequency(&g_frequency);
    QueryPerformanceCounter(&g_start);
    return Wh_SetFunctionHook(reinterpret_cast<void*>(DispatchMessageW),
        reinterpret_cast<void*>(DispatchMessageW_Hook),
        reinterpret_cast<void**>(&DispatchMessageW_Original));
}
