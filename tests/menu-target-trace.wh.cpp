// ==WindhawkMod==
// @id              explorer-menu-target-trace
// @name            Explorer menu target trace
// @description     Temporary diagnostic: which folder Explorer's empty-space menu commands act on, and how they find it
// @version         0.1
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -lshell32 -luuid -lsynchronization
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Temporary diagnostic, alongside the GPU overlay mod. Enable debug logging,
right-click empty space in a Miller column past the first, then use New, Paste
(with a file copied), Sort by and Group by. Save the [MenuTrace] lines and
disable this mod.

It records, with the folder each one receives and the calling stack
(module+offset):
- the view asking for its menu objects (CDefView::GetItemObject, _GetItems)
  and building its empty-space menu (DoBackgroundContextMenu);
- New: its commands' Invoke and the New menu's Initialize;
- Paste: Explorer's paste check (_CanPaste) and the file operation's target;
- Sort by / Group by: the view they are applied to.
Calls pass through unchanged.
*/
// ==/WindhawkModReadme==

#include <windhawk_utils.h>
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <atomic>
#include <cwchar>

namespace {
std::atomic<bool> stopping{false};
std::atomic<unsigned> callbacks{0};
std::atomic<unsigned long long> sequence{0};
thread_local bool logging = false;

struct PreserveError {
    DWORD value = GetLastError();
    ~PreserveError() { SetLastError(value); }
};
#define Log(...) do { PreserveError preserve; Wh_Log(__VA_ARGS__); } while (0)
struct Callback {
    Callback() { callbacks.fetch_add(1, std::memory_order_acquire); }
    ~Callback() { PreserveError p; if (callbacks.fetch_sub(1, std::memory_order_release) == 1) WakeByAddressAll(&callbacks); }
};
struct Reentry {
    bool outer = !logging;
    Reentry() { logging = true; }
    ~Reentry() { if (outer) logging = false; }
};

void Stack(unsigned long long id) {
    void* frames[24]{};
    const USHORT count = CaptureStackBackTrace(2, ARRAYSIZE(frames), frames, nullptr);
    for (USHORT i = 0; i < count; ++i) {
        HMODULE module = nullptr; wchar_t path[MAX_PATH]{};
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(frames[i]), &module) && GetModuleFileNameW(module, path, ARRAYSIZE(path))) {
            const auto* name = wcsrchr(path, L'\\'); name = name ? name + 1 : path;
            Log(L"[MenuTrace %llu]   stack[%u] %s+0x%llX", id, i, name,
                static_cast<unsigned long long>(reinterpret_cast<ULONG_PTR>(frames[i]) - reinterpret_cast<ULONG_PTR>(module)));
        } else Log(L"[MenuTrace %llu]   stack[%u] %p", id, i, frames[i]);
    }
}
void Name(PCIDLIST_ABSOLUTE id, wchar_t* out, size_t length) {
    out[0] = 0;
    PWSTR name = nullptr;
    if (id && SUCCEEDED(SHGetNameFromIDList(id, SIGDN_DESKTOPABSOLUTEPARSING, &name))) {
        wcsncpy_s(out, length, name, _TRUNCATE); CoTaskMemFree(name);
    }
}
void ItemName(IShellItem* item, wchar_t* out, size_t length) {
    out[0] = 0;
    PWSTR name = nullptr;
    if (item && SUCCEEDED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &name))) {
        wcsncpy_s(out, length, name, _TRUNCATE); CoTaskMemFree(name);
    }
}
void Items(IUnknown* object, wchar_t* out, size_t length) {
    out[0] = 0;
    IShellItemArray* array = nullptr;
    if (!object || FAILED(object->QueryInterface(IID_PPV_ARGS(&array)))) { wcsncpy_s(out, length, L"(not an item array)", _TRUNCATE); return; }
    DWORD count = 0; array->GetCount(&count);
    swprintf_s(out, length, L"%lu:", count);
    for (DWORD i = 0; i < count && i < 4; ++i) {
        IShellItem* item = nullptr; wchar_t name[MAX_PATH]{};
        if (SUCCEEDED(array->GetItemAt(i, &item))) { ItemName(item, name, ARRAYSIZE(name)); item->Release(); }
        wcsncat_s(out, length, L" ", _TRUNCATE); wcsncat_s(out, length, name, _TRUNCATE);
    }
    array->Release();
}
// The folder a CDefView shows (IFolderView::GetFolder on the view object).
void ViewFolder(void* defView, wchar_t* out, size_t length) {
    out[0] = 0;
    IFolderView* view = nullptr;
    if (!defView || FAILED(static_cast<IUnknown*>(defView)->QueryInterface(IID_PPV_ARGS(&view)))) return;
    IPersistFolder2* folder = nullptr;
    if (SUCCEEDED(view->GetFolder(IID_PPV_ARGS(&folder)))) {
        PIDLIST_ABSOLUTE id = nullptr;
        if (SUCCEEDED(folder->GetCurFolder(&id))) { Name(id, out, length); CoTaskMemFree(id); }
        folder->Release();
    }
    view->Release();
}
template<class F> void Trace(F describe) {
    if (logging || stopping.load(std::memory_order_acquire)) return;
    Reentry reentry;
    const auto id = ++sequence;
    describe(id);
    Stack(id);
}

// ---- CDefView: menu objects, empty-space menu, sort and group ----
using GetItemObject_t = HRESULT (*)(void*, UINT, REFIID, void**);
using GetItems_t = HRESULT (*)(void*, UINT, int, REFIID, void**);
using DoBackground_t = void (*)(void*, const POINT&, int);
using SetSort_t = HRESULT (*)(void*, const SORTCOLUMN*, int);
using SetGroup_t = HRESULT (*)(void*, REFPROPERTYKEY, BOOL);
GetItemObject_t GetItemObject_Original = nullptr;
GetItems_t GetItems_Original = nullptr;
DoBackground_t DoBackground_Original = nullptr;
SetSort_t SetSort_Original = nullptr;
SetGroup_t SetGroup_Original = nullptr;
HRESULT GetItemObject_Hook(void* self, UINT svgio, REFIID riid, void** out) {
    Callback callback;
    const HRESULT hr = GetItemObject_Original(self, svgio, riid, out);
    if ((svgio & SVGIO_TYPE_MASK) == SVGIO_BACKGROUND)
        Trace([&](unsigned long long id) {
            wchar_t folder[MAX_PATH]; ViewFolder(self, folder, ARRAYSIZE(folder));
            Log(L"[MenuTrace %llu] CDefView::GetItemObject(BACKGROUND) iid={%08lX} hr=0x%08X view=%s", id, riid.Data1,
                static_cast<unsigned>(hr), folder);
        });
    return hr;
}
HRESULT GetItems_Hook(void* self, UINT svgio, int option, REFIID riid, void** out) {
    Callback callback;
    const HRESULT hr = GetItems_Original(self, svgio, option, riid, out);
    if ((svgio & SVGIO_TYPE_MASK) == SVGIO_BACKGROUND)
        Trace([&](unsigned long long id) {
            wchar_t folder[MAX_PATH]; ViewFolder(self, folder, ARRAYSIZE(folder));
            Log(L"[MenuTrace %llu] CDefView::_GetItems(BACKGROUND,%d) iid={%08lX} hr=0x%08X view=%s", id, option, riid.Data1,
                static_cast<unsigned>(hr), folder);
        });
    return hr;
}
void DoBackground_Hook(void* self, const POINT& point, int mode) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t folder[MAX_PATH]; ViewFolder(self, folder, ARRAYSIZE(folder));
        Log(L"[MenuTrace %llu] CDefView::DoBackgroundContextMenu mode=%d view=%s", id, mode, folder);
    });
    DoBackground_Original(self, point, mode);
}
HRESULT SetSort_Hook(void* self, const SORTCOLUMN* columns, int count) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t folder[MAX_PATH]; ViewFolder(self, folder, ARRAYSIZE(folder));
        Log(L"[MenuTrace %llu] CDefView::SetSortColumns count=%d view=%s", id, count, folder);
    });
    return SetSort_Original(self, columns, count);
}
HRESULT SetGroup_Hook(void* self, REFPROPERTYKEY key, BOOL ascending) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t folder[MAX_PATH]; ViewFolder(self, folder, ARRAYSIZE(folder));
        Log(L"[MenuTrace %llu] CDefView::SetGroupBy pid=%lu view=%s", id, key.pid, folder);
    });
    return SetGroup_Original(self, key, ascending);
}

// ---- New ----
using Invoke_t = HRESULT (*)(void*, IShellItemArray*, IBindCtx*);
using Initialize_t = HRESULT (*)(void*, PCIDLIST_ABSOLUTE, IDataObject*, HKEY);
Invoke_t NewCommand_Original = nullptr;
Invoke_t NewSubCommand_Original = nullptr;
Initialize_t NewMenuInitialize_Original = nullptr;
HRESULT NewCommand_Hook(void* self, IShellItemArray* items, IBindCtx* context) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t names[1024]; Items(items, names, ARRAYSIZE(names));
        Log(L"[MenuTrace %llu] CNewItemCommand::Invoke items=%s", id, names);
    });
    return NewCommand_Original(self, items, context);
}
HRESULT NewSubCommand_Hook(void* self, IShellItemArray* items, IBindCtx* context) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t names[1024]; Items(items, names, ARRAYSIZE(names));
        Log(L"[MenuTrace %llu] CNewItemSubCommand::Invoke items=%s", id, names);
    });
    return NewSubCommand_Original(self, items, context);
}
HRESULT NewMenuInitialize_Hook(void* self, PCIDLIST_ABSOLUTE folder, IDataObject* data, HKEY key) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t name[MAX_PATH]; Name(folder, name, ARRAYSIZE(name));
        Log(L"[MenuTrace %llu] CNewMenu::Initialize folder=%s", id, name);
    });
    return NewMenuInitialize_Original(self, folder, data, key);
}

// ---- Paste ----
using CanPaste_t = HRESULT (*)(IUnknown*, IShellItemArray*, int, int*);
CanPaste_t CanPaste_Original = nullptr;
HRESULT CanPaste_Hook(IUnknown* site, IShellItemArray* items, int option, int* result) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t names[1024]; Items(items, names, ARRAYSIZE(names));
        Log(L"[MenuTrace %llu] _CanPaste site=%p option=%d items=%s", id, site, option, names);
    });
    return CanPaste_Original(site, items, option, result);
}
// The file operation that performs a paste (or a New): its destination.
using MoveCopyItems_t = HRESULT (STDMETHODCALLTYPE*)(IFileOperation*, IUnknown*, IShellItem*);
using NewItem_t = HRESULT (STDMETHODCALLTYPE*)(IFileOperation*, IShellItem*, DWORD, LPCWSTR, LPCWSTR, IFileOperationProgressSink*);
MoveCopyItems_t MoveItems_Original = nullptr, CopyItems_Original = nullptr;
NewItem_t NewItem_Original = nullptr;
HRESULT TraceTransfer(const wchar_t* what, IUnknown* items, IShellItem* destination) {
    Trace([&](unsigned long long id) {
        wchar_t names[1024], target[MAX_PATH];
        Items(items, names, ARRAYSIZE(names)); ItemName(destination, target, ARRAYSIZE(target));
        Log(L"[MenuTrace %llu] IFileOperation::%s to=%s items=%s", id, what, target, names);
    });
    return S_OK;
}
HRESULT STDMETHODCALLTYPE MoveItems_Hook(IFileOperation* self, IUnknown* items, IShellItem* destination) {
    Callback callback; TraceTransfer(L"MoveItems", items, destination);
    return MoveItems_Original(self, items, destination);
}
HRESULT STDMETHODCALLTYPE CopyItems_Hook(IFileOperation* self, IUnknown* items, IShellItem* destination) {
    Callback callback; TraceTransfer(L"CopyItems", items, destination);
    return CopyItems_Original(self, items, destination);
}
HRESULT STDMETHODCALLTYPE NewItem_Hook(IFileOperation* self, IShellItem* destination, DWORD attributes, LPCWSTR name,
                                       LPCWSTR templateName, IFileOperationProgressSink* sink) {
    Callback callback;
    Trace([&](unsigned long long id) {
        wchar_t target[MAX_PATH]; ItemName(destination, target, ARRAYSIZE(target));
        Log(L"[MenuTrace %llu] IFileOperation::NewItem to=%s name=%s", id, target, name ? name : L"");
    });
    return NewItem_Original(self, destination, attributes, name, templateName, sink);
}
void HookFileOperation() {
    // From an STA, so the object is the Shell's own and not a COM proxy.
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return;
    IFileOperation* operation = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&operation)))) {
        void** table = *reinterpret_cast<void***>(operation);
        // IFileOperation: MoveItems 15, CopyItems 17, NewItem 20.
        Wh_SetFunctionHook(table[15], reinterpret_cast<void*>(MoveItems_Hook), reinterpret_cast<void**>(&MoveItems_Original));
        Wh_SetFunctionHook(table[17], reinterpret_cast<void*>(CopyItems_Hook), reinterpret_cast<void**>(&CopyItems_Original));
        Wh_SetFunctionHook(table[20], reinterpret_cast<void*>(NewItem_Hook), reinterpret_cast<void**>(&NewItem_Original));
        operation->Release();
    } else Log(L"[MenuTrace] IFileOperation unavailable");
    CoUninitialize();
}
}

BOOL Wh_ModInit() {
    const HMODULE shell32 = LoadLibraryW(L"shell32.dll");
    WindhawkUtils::SYMBOL_HOOK hooks[]{
        {{L"public: virtual long __cdecl CDefView::GetItemObject(unsigned int,struct _GUID const &,void * *)"},
            &GetItemObject_Original, GetItemObject_Hook, true},
        {{L"private: long __cdecl CDefView::_GetItems(unsigned int,int,struct _GUID const &,void * *)"},
            &GetItems_Original, GetItems_Hook, true},
        {{L"private: void __cdecl CDefView::DoBackgroundContextMenu(struct tagPOINT const &,enum FileExplorerContextMenu::Mode)"},
            &DoBackground_Original, DoBackground_Hook, true},
        {{L"public: virtual long __cdecl CDefView::SetSortColumns(struct SORTCOLUMN const *,int)"},
            &SetSort_Original, SetSort_Hook, true},
        {{L"public: virtual long __cdecl CDefView::SetGroupBy(struct _tagpropertykey const &,int)"},
            &SetGroup_Original, SetGroup_Hook, true},
        {{L"public: virtual long __cdecl CNewItemCommand::Invoke(struct IShellItemArray *,struct IBindCtx *)"},
            &NewCommand_Original, NewCommand_Hook, true},
        {{L"public: virtual long __cdecl CNewItemSubCommand::Invoke(struct IShellItemArray *,struct IBindCtx *)"},
            &NewSubCommand_Original, NewSubCommand_Hook, true},
        {{L"public: virtual long __cdecl CNewMenu::Initialize(struct _ITEMIDLIST_ABSOLUTE const *,struct IDataObject *,struct HKEY__ *)"},
            &NewMenuInitialize_Original, NewMenuInitialize_Hook, true},
        {{L"long __cdecl _CanPaste(struct IUnknown *,struct IShellItemArray *,int,int *)"},
            &CanPaste_Original, CanPaste_Hook, true},
    };
    if (!shell32 || !WindhawkUtils::HookSymbols(shell32, hooks, ARRAYSIZE(hooks))) Log(L"[MenuTrace] shell32 symbols unavailable");
    Log(L"[MenuTrace] found GetItemObject=%d _GetItems=%d DoBackground=%d SetSort=%d SetGroup=%d NewCommand=%d NewSubCommand=%d NewInitialize=%d CanPaste=%d",
        GetItemObject_Original != nullptr, GetItems_Original != nullptr, DoBackground_Original != nullptr, SetSort_Original != nullptr,
        SetGroup_Original != nullptr, NewCommand_Original != nullptr, NewSubCommand_Original != nullptr,
        NewMenuInitialize_Original != nullptr, CanPaste_Original != nullptr);
    HookFileOperation();
    Log(L"[MenuTrace] started");
    return TRUE;
}

void Wh_ModUninit() {
    stopping.store(true, std::memory_order_release);
    // Hooks are removed before Uninit; wait for callbacks already inside.
    for (unsigned active; (active = callbacks.load(std::memory_order_acquire));)
        WaitOnAddress(&callbacks, &active, sizeof(active), INFINITE);
}
