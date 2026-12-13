// ==WindhawkMod==
// @id              explorer-drop-target-trace
// @name            Explorer drop target tracer
// @description     Diagnostic: what Explorer's item list offers a drag over it (operations and the target name it writes into the drag), per mouse button
// @version         0.1
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -lshell32 -luuid
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Diagnostic, alongside any other mod. Enable debug logging, drag in a normal
Explorer window (GPU view mod off or toggled to the native view), save the
[DropTrace] lines and disable this mod.

The drop target Explorer registers on its item list (the DirectUIHWND or
SysListView32 inside SHELLDLL_DefView) is hooked through its interface
table, so every Explorer window shares the hooks. Each DragEnter, a change
of buttons, operations or target name during DragOver, and the Drop are
logged with: the mouse buttons and keys, the operations offered, and the
drop description Explorer wrote into the drag ("Move to %1", insert).
Nothing is changed: the originals run as they are.

Windows open before the mod loaded are found once at load; later windows
are hooked when Explorer registers their target.
*/
// ==/WindhawkModReadme==

#include <windows.h>
#include <ole2.h>
#include <shlobj.h>
#include <string>

using DragEnter_t = HRESULT(STDMETHODCALLTYPE*)(IDropTarget*, IDataObject*, DWORD, POINTL, DWORD*);
using DragOver_t = HRESULT(STDMETHODCALLTYPE*)(IDropTarget*, DWORD, POINTL, DWORD*);
using DragLeave_t = HRESULT(STDMETHODCALLTYPE*)(IDropTarget*);
using Drop_t = HRESULT(STDMETHODCALLTYPE*)(IDropTarget*, IDataObject*, DWORD, POINTL, DWORD*);
using RegisterDragDrop_t = HRESULT(WINAPI*)(HWND, IDropTarget*);

DragEnter_t DragEnter_orig;
DragOver_t DragOver_orig;
DragLeave_t DragLeave_orig;
Drop_t Drop_orig;
RegisterDragDrop_t RegisterDragDrop_orig;
void** g_hookedTable;
IDataObject* g_data; // Non-owning, between DragEnter and DragLeave/Drop (UI thread).
std::wstring g_last;

std::wstring Description(IDataObject* data) {
    if (!data) return L"(no data)";
    static const CLIPFORMAT format = CLIPFORMAT(RegisterClipboardFormatW(CFSTR_DROPDESCRIPTION));
    FORMATETC fe{format, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if (FAILED(data->GetData(&fe, &medium))) return L"(none)";
    std::wstring text = L"(empty)";
    if (auto* d = static_cast<DROPDESCRIPTION*>(GlobalLock(medium.hGlobal))) {
        wchar_t buffer[700];
        swprintf_s(buffer, L"type=%d message=\"%s\" insert=\"%s\"", int(d->type), d->szMessage, d->szInsert);
        text = buffer;
        GlobalUnlock(medium.hGlobal);
    }
    ReleaseStgMedium(&medium);
    return text;
}

std::wstring Line(const wchar_t* what, DWORD keys, POINTL pt, HRESULT hr, DWORD effect, IDataObject* data) {
    wchar_t buffer[200];
    swprintf_s(buffer, L"%s buttons=%s%s%s keys=0x%04lX at=%ld,%ld hr=0x%08X effect=%s%s%s(0x%lX) ", what,
        keys & MK_LBUTTON ? L"L" : L"", keys & MK_RBUTTON ? L"R" : L"", keys & MK_MBUTTON ? L"M" : L"",
        keys, pt.x, pt.y, unsigned(hr),
        effect & DROPEFFECT_COPY ? L"copy " : L"", effect & DROPEFFECT_MOVE ? L"move " : L"",
        effect & DROPEFFECT_LINK ? L"link " : L"", effect);
    return buffer + Description(data);
}

HRESULT STDMETHODCALLTYPE DragEnter_hook(IDropTarget* self, IDataObject* data, DWORD keys, POINTL pt, DWORD* effect) {
    const DWORD offered = effect ? *effect : 0;
    const HRESULT hr = DragEnter_orig(self, data, keys, pt, effect);
    g_data = data;
    g_last.clear();
    Wh_Log(L"[DropTrace] target=%p source-offers=0x%lX %s", self, offered,
        Line(L"enter", keys, pt, hr, effect ? *effect : 0, data).c_str());
    return hr;
}

HRESULT STDMETHODCALLTYPE DragOver_hook(IDropTarget* self, DWORD keys, POINTL pt, DWORD* effect) {
    const HRESULT hr = DragOver_orig(self, keys, pt, effect);
    // Only changes, not every mouse sample (the point is left out of the comparison).
    const std::wstring line = Line(L"over", keys, POINTL{}, hr, effect ? *effect : 0, g_data);
    if (line != g_last) {
        g_last = line;
        Wh_Log(L"[DropTrace] target=%p %s", self, Line(L"over", keys, pt, hr, effect ? *effect : 0, g_data).c_str());
    }
    return hr;
}

HRESULT STDMETHODCALLTYPE DragLeave_hook(IDropTarget* self) {
    Wh_Log(L"[DropTrace] target=%p leave", self);
    g_data = nullptr;
    return DragLeave_orig(self);
}

HRESULT STDMETHODCALLTYPE Drop_hook(IDropTarget* self, IDataObject* data, DWORD keys, POINTL pt, DWORD* effect) {
    Wh_Log(L"[DropTrace] target=%p %s", self, Line(L"drop (before)", keys, pt, S_OK, effect ? *effect : 0, data).c_str());
    const HRESULT hr = Drop_orig(self, data, keys, pt, effect);
    Wh_Log(L"[DropTrace] target=%p drop returned hr=0x%08X effect=0x%lX", self, unsigned(hr), effect ? *effect : 0);
    g_data = nullptr;
    return hr;
}

bool IsItemList(HWND hwnd) {
    wchar_t cls[64]{}, parent[64]{};
    if (!GetClassNameW(hwnd, cls, ARRAYSIZE(cls))) return false;
    const HWND owner = GetParent(hwnd);
    if (!owner || !GetClassNameW(owner, parent, ARRAYSIZE(parent))) return false;
    return !wcscmp(parent, L"SHELLDLL_DefView") && (!wcscmp(cls, L"DirectUIHWND") || !wcscmp(cls, L"SysListView32"));
}

void HookTarget(IDropTarget* target, HWND hwnd) {
    if (!target) return;
    void** table = *reinterpret_cast<void***>(target);
    if (g_hookedTable) {
        if (table != g_hookedTable) Wh_Log(L"[DropTrace] window %p has another target class; not hooked", hwnd);
        return;
    }
    g_hookedTable = table;
    // IUnknown (3), then DragEnter, DragOver, DragLeave, Drop.
    Wh_SetFunctionHook(table[3], (void*)DragEnter_hook, (void**)&DragEnter_orig);
    Wh_SetFunctionHook(table[4], (void*)DragOver_hook, (void**)&DragOver_orig);
    Wh_SetFunctionHook(table[5], (void*)DragLeave_hook, (void**)&DragLeave_orig);
    Wh_SetFunctionHook(table[6], (void*)Drop_hook, (void**)&Drop_orig);
    Wh_Log(L"[DropTrace] hooked the item list target of window %p", hwnd);
}

HRESULT WINAPI RegisterDragDrop_hook(HWND hwnd, IDropTarget* target) {
    const HRESULT hr = RegisterDragDrop_orig(hwnd, target);
    if (SUCCEEDED(hr) && IsItemList(hwnd)) {
        HookTarget(target, hwnd);
        Wh_ApplyHookOperations();
    }
    return hr;
}

BOOL CALLBACK FindChild(HWND hwnd, LPARAM) {
    if (IsItemList(hwnd))
        if (auto* target = static_cast<IDropTarget*>(GetPropW(hwnd, L"OleDropTargetInterface"))) {
            HookTarget(target, hwnd);
            return FALSE;
        }
    return TRUE;
}

BOOL CALLBACK FindTop(HWND hwnd, LPARAM) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) EnumChildWindows(hwnd, FindChild, 0);
    return !g_hookedTable;
}

BOOL Wh_ModInit() {
    Wh_SetFunctionHook((void*)GetProcAddress(GetModuleHandleW(L"ole32.dll"), "RegisterDragDrop"),
        (void*)RegisterDragDrop_hook, (void**)&RegisterDragDrop_orig);
    EnumWindows(FindTop, 0);
    if (!g_hookedTable) Wh_Log(L"[DropTrace] no Explorer window yet; open one");
    return TRUE;
}

void Wh_ModUninit() {}
