// ==WindhawkMod==
// @id              explorer-new-button-trace
// @name            Explorer New button tracer
// @description     Diagnostic: which Explorer function decides what the command bar's New button (and Windows 11's menu New) shows, and from which folder
// @version         0.1
// @author          DarkionAvey
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -lshell32 -luuid
// @license         GPL-2.0
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
Usage and findings: docs/probes/explorer/command-bar-new-button.md in the mod's repository.

Diagnostic, alongside any other mod. Enable debug logging, reproduce, save
the [NewTracer] lines and disable this mod.

Every function of the listed Windows modules whose public-symbol name
contains one of the patterns is hooked with a pass-through stub. Each call
logs the function, its caller, `this`, and every register argument whose
declared type names a location, decoded to its path:
wide strings, item IDs, IShellItem, IShellItemArray (first item),
IShellFolder and IPersistFolder2. The original then runs unchanged.

Identical consecutive calls (same function and caller) collapse into a
repeat count. A pointer press or key press in Explorer is logged as a
"input" marker, so a click on the New button separates the calls it causes.

Substitution test (setting "Substitute folder"): CanDoNewFolderInFolder,
CEnumNewItemSubCommands::s_CreateInstance and CNewMenu::Initialize get
that folder instead of their own, logged as SUBSTITUTE lines (given and
passed folder, result). DoesTopViewSupportNewFolders is substituted too.
CCommonCommandState::GetState, _CanNewFolder and CNewItemCommand::GetState
are logged with their result as STATE lines (the enabled state), and so
are windows.storage's RegDataDrivenCommand and BaseDataDrivenCommand
GetState (each with the command's canonical name and title). Empty
setting: trace and STATE lines only.

Inside patterns: logged, every call in order, only while
CNewItemCommand::GetState runs (INSIDE lines), to find the check that
decides whether New is enabled.

Call stacks: each CNewItemCommand::GetState and
CEnumNewItemSubCommands::s_CreateInstance call logs its stack (STACK
lines, nearest symbol per frame), to find what makes Explorer evaluate New.

A function is reported as "path-taking" when it received a location
argument; those are the candidates for supplying another folder.

Symbols come from Windhawk's symbol cache when the mod starts (the first run
may download them once). Nothing is resolved while tracing.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- modules: Windows.UI.FileExplorer.dll,shell32.dll,windows.storage.dll,ExplorerFrame.dll
  $name: Modules
- statusPatterns: NewMenu,NewItem,ShellNew,CreateNew,NewFolder,NewFile,CanCreate,ItemCreat,FolderCreat,NewButton,NewCommand,NewFlyout,Creatable,CreationOptions,_IsNew,GetNew,NewObject,CalculateState,DataDrivenCommand::GetState,DataDrivenCommand::_
  $name: Patterns
  $description: Comma-separated, case-sensitive substrings of qualified function names; every match is logged at any time
- substitutePath: "%USERPROFILE%\\Downloads"
  $name: Substitute folder
  $description: When set, the folder passed to CanDoNewFolderInFolder, CEnumNewItemSubCommands::s_CreateInstance and CNewMenu::Initialize is replaced by this one (environment variables expanded). Leave empty to trace only
- menuPatterns: Attributes,FileSystem,IsFolder,Restricted,_Can,Supports,ReadOnly,Readonly,Policy,GetFolder,Site,Capab,Writ,Storage,Librar,_Is,::Is,GetState,Disallow,Allow,Shell::,Namespace
  $name: Inside patterns
  $description: Logged only while CNewItemCommand::GetState runs on that thread (what decides New's enabled state), every call, in order
- maxHooks: 5000
  $name: Hook limit
- maxLinesPerAction: 3000
  $name: Unused
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>
#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shlguid.h>
#include <exdisp.h>
#include <exdispid.h>
#include <shldisp.h>
#include <shdispid.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <mutex>

namespace {

// ---- Substitution test: does the New list follow these functions' folder? ----
PIDLIST_ABSOLUTE substitute = nullptr; // Parsed from the setting; null: trace only.
// F7 turns the substitute on and off at run time (no reload, so the kept
// command-bar adapter stays valid): the setting's folder, else Downloads.
PIDLIST_ABSOLUTE substituteToggle = nullptr;
// F8 substitutes only the target IUnknown_GetCommandTargetFromSite returns (all
// threads): the one point the mod would redirect. Read on other threads too.
std::atomic<PIDLIST_ABSOLUTE> targetSubstitute{nullptr};
std::wstring IdListText(ULONG64 address);
// F8: the record the GPU mod would publish while a Miller column's menu is
// open. A right-click (window thread) records "this window's folder ->
// Downloads"; IsIDListFolderTargetReadOnly and s_CreateInstance use it on any
// thread (the menu's worker thread included), only for that folder. The
// record's IDs stay alive (never freed while the probe runs), as shell32 may
// keep them. Replaced at the next right-click; F8 again turns it off.
std::atomic<bool> recordMode{false};
std::mutex recordLock;
PIDLIST_ABSOLUTE recordColumn0 = nullptr; // The folder Explorer asks about.
PIDLIST_ABSOLUTE recordFolder = nullptr;  // The folder given instead.
PCIDLIST_ABSOLUTE RecordFor(PCIDLIST_ABSOLUTE given, const wchar_t* caller) {
    if (!given || !recordMode.load()) return nullptr;
    std::lock_guard lock(recordLock);
    if (!recordColumn0 || !recordFolder || !ILIsEqual(given, recordColumn0)) return nullptr;
    Wh_Log(L"[NewTracer] RECORD used by %s thread=%lu", caller, GetCurrentThreadId());
    return recordFolder;
}
void PublishRecord(HWND hwnd) {
    auto* browser = reinterpret_cast<IShellBrowser*>(SendMessageW(GetAncestor(hwnd, GA_ROOT), WM_USER + 7, 0, 0));
    IShellView* view = nullptr;
    IFolderView* folderView = nullptr;
    IPersistFolder2* persist = nullptr;
    PIDLIST_ABSOLUTE column0 = nullptr;
    if (browser && SUCCEEDED(browser->QueryActiveShellView(&view)) && view &&
        SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&folderView))) && folderView &&
        SUCCEEDED(folderView->GetFolder(IID_PPV_ARGS(&persist))) && persist)
        persist->GetCurFolder(&column0);
    if (persist) persist->Release();
    if (folderView) folderView->Release();
    if (view) view->Release();
    PIDLIST_ABSOLUTE folder = nullptr;
    SHGetKnownFolderIDList(FOLDERID_Downloads, 0, nullptr, &folder);
    {
        // The previous IDs are not freed: shell32 may still point at them.
        std::lock_guard lock(recordLock);
        recordColumn0 = column0;
        recordFolder = folder;
    }
    Wh_Log(L"[NewTracer] RECORD published thread=%lu column0=\"%s\" folder=\"%s\"", GetCurrentThreadId(),
        column0 ? IdListText(reinterpret_cast<ULONG64>(column0)).c_str() : L"(none)",
        folder ? IdListText(reinterpret_cast<ULONG64>(folder)).c_str() : L"(none)");
}
std::wstring ItemName(IShellItem* item) {
    PWSTR name = nullptr;
    std::wstring out;
    if (item && SUCCEEDED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &name)) && name) out = name;
    CoTaskMemFree(name);
    return out;
}
using CanDoNewFolderInFolder_t = BOOL (*)(IShellItem*);
void LogStack(const wchar_t* what); // Defined after the symbol table.
using NewItemSubCommandsCreate_t = HRESULT (*)(PCIDLIST_ABSOLUTE, REFIID, void**);
using NewMenuInitialize_t = HRESULT (*)(void*, PCIDLIST_ABSOLUTE, IDataObject*, HKEY);
CanDoNewFolderInFolder_t canDoNewFolderOriginal = nullptr;
NewItemSubCommandsCreate_t subCommandsCreateOriginal = nullptr;
NewMenuInitialize_t newMenuInitializeOriginal = nullptr;
BOOL CanDoNewFolderInFolderHook(IShellItem* folder) {
    IShellItem* replaced = nullptr;
    if (substitute) SHCreateItemFromIDList(substitute, IID_PPV_ARGS(&replaced));
    const BOOL result = canDoNewFolderOriginal(replaced ? replaced : folder);
    Wh_Log(L"[NewTracer] SUBSTITUTE CanDoNewFolderInFolder given=\"%s\" passed=\"%s\" result=%d", ItemName(folder).c_str(),
        ItemName(replaced ? replaced : folder).c_str(), result);
    if (replaced) replaced->Release();
    return result;
}
HRESULT SubCommandsCreateHook(PCIDLIST_ABSOLUTE folder, REFIID riid, void** out) {
    LogStack(L"CEnumNewItemSubCommands::s_CreateInstance");
    PCIDLIST_ABSOLUTE recorded = RecordFor(folder, L"s_CreateInstance");
    PCIDLIST_ABSOLUTE passed = substitute ? substitute : recorded ? recorded : folder;
    const HRESULT hr = subCommandsCreateOriginal(passed, riid, out);
    Wh_Log(L"[NewTracer] SUBSTITUTE CEnumNewItemSubCommands::s_CreateInstance given=\"%s\" passed=\"%s\" hr=0x%08X",
        IdListText(reinterpret_cast<ULONG64>(folder)).c_str(), IdListText(reinterpret_cast<ULONG64>(passed)).c_str(),
        static_cast<unsigned>(hr));
    return hr;
}
HRESULT NewMenuInitializeHook(void* self, PCIDLIST_ABSOLUTE folder, IDataObject* data, HKEY key) {
    PCIDLIST_ABSOLUTE passed = substitute ? substitute : folder;
    const HRESULT hr = newMenuInitializeOriginal(self, passed, data, key);
    Wh_Log(L"[NewTracer] SUBSTITUTE CNewMenu::Initialize this=%p given=\"%s\" passed=\"%s\" hr=0x%08X", self,
        IdListText(reinterpret_cast<ULONG64>(folder)).c_str(), IdListText(reinterpret_cast<ULONG64>(passed)).c_str(),
        static_cast<unsigned>(hr));
    return hr;
}
// The enabled state (New greyed out at This PC): which function decides it,
// with its result. DoesTopViewSupportNewFolders takes a folder: substituted.
using DoesTopViewSupport_t = BOOL (*)(IShellItem*);
using CommonCommandStateGetState_t = HRESULT (*)(void*, IShellItemArray*, BOOL, DWORD*);
using CanNewFolder_t = HRESULT (*)(IUnknown*, IShellItemArray*, BOOL, BOOL*);
using NewItemCommandGetState_t = HRESULT (*)(void*, IShellItemArray*, BOOL, EXPCMDSTATE*);
DoesTopViewSupport_t doesTopViewOriginal = nullptr;
CommonCommandStateGetState_t commonGetStateOriginal = nullptr;
CanNewFolder_t canNewFolderOriginal = nullptr;
NewItemCommandGetState_t newItemGetStateOriginal = nullptr;
std::wstring ArrayName(IShellItemArray* array) {
    DWORD count = 0;
    IShellItem* first = nullptr;
    std::wstring out;
    if (array && SUCCEEDED(array->GetCount(&count)) && count && SUCCEEDED(array->GetItemAt(0, &first)))
        out = L"[" + std::to_wstring(count) + L"] " + ItemName(first);
    if (first) first->Release();
    return out;
}
// The folder of the view a site leads to (the command's site), when it has one.
std::wstring SiteFolder(IUnknown* site) {
    if (!site) return {};
    IFolderView* view = nullptr;
    IServiceProvider* provider = nullptr;
    if (FAILED(site->QueryInterface(IID_PPV_ARGS(&view))) &&
        SUCCEEDED(site->QueryInterface(IID_PPV_ARGS(&provider))) && provider)
        provider->QueryService(SID_SFolderView, IID_PPV_ARGS(&view));
    if (provider) provider->Release();
    std::wstring out;
    IPersistFolder2* persist = nullptr;
    PIDLIST_ABSOLUTE folder = nullptr;
    if (view && SUCCEEDED(view->GetFolder(IID_PPV_ARGS(&persist))) && persist && SUCCEEDED(persist->GetCurFolder(&folder)))
        out = IdListText(reinterpret_cast<ULONG64>(folder));
    CoTaskMemFree(folder);
    if (persist) persist->Release();
    if (view) view->Release();
    return out;
}
BOOL DoesTopViewSupportHook(IShellItem* folder) {
    IShellItem* replaced = nullptr;
    if (substitute) SHCreateItemFromIDList(substitute, IID_PPV_ARGS(&replaced));
    const BOOL result = doesTopViewOriginal(replaced ? replaced : folder);
    Wh_Log(L"[NewTracer] SUBSTITUTE DoesTopViewSupportNewFolders given=\"%s\" passed=\"%s\" result=%d",
        ItemName(folder).c_str(), ItemName(replaced ? replaced : folder).c_str(), result);
    if (replaced) replaced->Release();
    return result;
}
HRESULT CommonGetStateHook(void* self, IShellItemArray* items, BOOL slow, DWORD* state) {
    const HRESULT hr = commonGetStateOriginal(self, items, slow, state);
    Wh_Log(L"[NewTracer] STATE CCommonCommandState::GetState this=%p items=\"%s\" hr=0x%08X state=0x%lX", self,
        ArrayName(items).c_str(), static_cast<unsigned>(hr), state ? *state : 0xFFFFFFFFul);
    return hr;
}
HRESULT CanNewFolderHook(IUnknown* site, IShellItemArray* items, BOOL slow, BOOL* can) {
    const HRESULT hr = canNewFolderOriginal(site, items, slow, can);
    Wh_Log(L"[NewTracer] STATE _CanNewFolder site=%p siteFolder=\"%s\" items=\"%s\" hr=0x%08X can=%d", site,
        SiteFolder(site).c_str(), ArrayName(items).c_str(), static_cast<unsigned>(hr), can ? *can : -1);
    return hr;
}
thread_local int insideNewState = 0; // CNewItemCommand::GetState is running.
HRESULT NewItemGetStateHook(void* self, IShellItemArray* items, BOOL slow, EXPCMDSTATE* state) {
    LogStack(L"CNewItemCommand::GetState");
    Wh_Log(L"[NewTracer] INSIDE begin CNewItemCommand::GetState");
    ++insideNewState;
    const HRESULT hr = newItemGetStateOriginal(self, items, slow, state);
    --insideNewState;
    Wh_Log(L"[NewTracer] STATE CNewItemCommand::GetState this=%p items=\"%s\" hr=0x%08X state=0x%X", self,
        ArrayName(items).c_str(), static_cast<unsigned>(hr), state ? unsigned(*state) : 0xFFFFFFFFu);
    return hr;
}
// The check that greys New out (measured): CNewItemCommand::GetState asks its
// site for the command target (IUnknown_GetCommandTargetFromSite) and tests it
// with IsIDListFolderTargetReadOnly. The target is logged; the test gets the
// substitute folder (setting "Substitute folder"), when set.
using CommandTargetFromSite_t = HRESULT (*)(IUnknown*, PIDLIST_ABSOLUTE*);
using TargetReadOnly_t = bool (*)(PCIDLIST_ABSOLUTE);
CommandTargetFromSite_t commandTargetOriginal = nullptr;
TargetReadOnly_t targetReadOnlyOriginal = nullptr;
HRESULT CommandTargetFromSiteHook(IUnknown* site, PIDLIST_ABSOLUTE* target) {
    LogStack(L"IUnknown_GetCommandTargetFromSite");
    const HRESULT hr = commandTargetOriginal(site, target);
    Wh_Log(L"[NewTracer] STATE IUnknown_GetCommandTargetFromSite site=%p hr=0x%08X target=\"%s\"", site,
        static_cast<unsigned>(hr), SUCCEEDED(hr) && target && *target ? IdListText(reinterpret_cast<ULONG64>(*target)).c_str() : L"");
    if (SUCCEEDED(hr) && target && *target && targetSubstitute) {
        PIDLIST_ABSOLUTE replaced = ILCloneFull(targetSubstitute);
        if (replaced) {
            Wh_Log(L"[NewTracer] SUBSTITUTE IUnknown_GetCommandTargetFromSite thread=%lu given=\"%s\" passed=\"%s\"",
                GetCurrentThreadId(), IdListText(reinterpret_cast<ULONG64>(*target)).c_str(),
                IdListText(reinterpret_cast<ULONG64>(replaced)).c_str());
            // Test: the original is not freed (leaked), in case shell32 still
            // points at it. Freeing it crashed NewMenuExtIterator.
            *target = replaced;
        }
    }
    return hr;
}
bool TargetReadOnlyHook(PCIDLIST_ABSOLUTE folder) {
    LogStack(L"IsIDListFolderTargetReadOnly");
    PCIDLIST_ABSOLUTE recorded = RecordFor(folder, L"IsIDListFolderTargetReadOnly");
    PCIDLIST_ABSOLUTE passed = substitute ? substitute : recorded ? recorded : folder;
    const bool readOnly = targetReadOnlyOriginal(passed);
    Wh_Log(L"[NewTracer] SUBSTITUTE IsIDListFolderTargetReadOnly given=\"%s\" passed=\"%s\" readOnly=%d",
        IdListText(reinterpret_cast<ULONG64>(folder)).c_str(), IdListText(reinterpret_cast<ULONG64>(passed)).c_str(),
        int(readOnly));
    return readOnly;
}
// windows.storage's wrappers around registered commands (the command bar's// New is a RegDataDrivenCommand around CNewItemCommand, measured): an
// IExplorerCommand::GetState each, logged with the command it serves.
using ExplorerCommandGetState_t = HRESULT (*)(IExplorerCommand*, IShellItemArray*, BOOL, EXPCMDSTATE*);
constexpr const wchar_t* kWrapperStates[]{L"RegDataDrivenCommand::GetState", L"BaseDataDrivenCommand::GetState"};
ExplorerCommandGetState_t wrapperStateOriginals[std::size(kWrapperStates)]{};
template <size_t I>
HRESULT WrapperGetStateHook(IExplorerCommand* self, IShellItemArray* items, BOOL slow, EXPCMDSTATE* state) {
    const HRESULT hr = wrapperStateOriginals[I](self, items, slow, state);
    GUID canonical{};
    wchar_t guid[64]{};
    PWSTR title = nullptr;
    if (self && SUCCEEDED(self->GetCanonicalName(&canonical))) StringFromGUID2(canonical, guid, ARRAYSIZE(guid));
    if (self) self->GetTitle(items, &title);
    Wh_Log(L"[NewTracer] STATE %s this=%p command=%s title=\"%s\" items=\"%s\" hr=0x%08X state=0x%X", kWrapperStates[I],
        self, guid, title ? title : L"", ArrayName(items).c_str(), static_cast<unsigned>(hr),
        state ? unsigned(*state) : 0xFFFFFFFFu);
    CoTaskMemFree(title);
    return hr;
}
// Re-trigger test: the command bar evaluates New only on navigation, through
// CommandBarViewAdapter::SetNavigationState and ::OnBrowserNavigated (both
// call UpdateCommands). The last adapter and state seen on a thread are kept;
// F8 calls SetNavigationState again with that state, F9 calls
// OnBrowserNavigated, so the log shows whether New is evaluated again
// (new STACK and SUBSTITUTE lines) without a navigation.
using SetNavigationState_t = HRESULT (*)(void*, DWORD);
using OnBrowserNavigated_t = HRESULT (*)(void*);
SetNavigationState_t setNavigationStateOriginal = nullptr;
OnBrowserNavigated_t onBrowserNavigatedOriginal = nullptr;
thread_local void* lastNavigationAdapter = nullptr;
thread_local DWORD lastNavigationState = 0;
thread_local void* lastNavigatedAdapter = nullptr;
HRESULT SetNavigationStateHook(void* self, DWORD state) {
    lastNavigationAdapter = self;
    lastNavigationState = state;
    Wh_Log(L"[NewTracer] NAV CommandBarViewAdapter::SetNavigationState this=%p state=0x%lX", self, state);
    return setNavigationStateOriginal(self, state);
}
HRESULT OnBrowserNavigatedHook(void* self) {
    lastNavigatedAdapter = self;
    Wh_Log(L"[NewTracer] NAV CommandBarViewAdapter::OnBrowserNavigated this=%p", self);
    return onBrowserNavigatedOriginal(self);
}
// F6: the view's SelectionChanged (DShellFolderViewEvents), sent to every
// listener of the window's active view, as the GPU mod's notice sends it.
// Tests whether it makes the command bar show a state F9 computed.
void NotifySelectionChanged(HWND hwnd) {
    const HWND root = GetAncestor(hwnd, GA_ROOT);
    // CWM_GETISHELLBROWSER (WM_USER + 7): the frame's IShellBrowser, not AddRef'd.
    auto* browser = reinterpret_cast<IShellBrowser*>(SendMessageW(root, WM_USER + 7, 0, 0));
    IShellView* view = nullptr;
    IDispatch* document = nullptr;
    IConnectionPointContainer* container = nullptr;
    IConnectionPoint* point = nullptr;
    IEnumConnections* connections = nullptr;
    int sent = 0;
    if (browser && SUCCEEDED(browser->QueryActiveShellView(&view)) && view &&
        SUCCEEDED(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&document))) && document &&
        SUCCEEDED(document->QueryInterface(IID_PPV_ARGS(&container))) && container &&
        SUCCEEDED(container->FindConnectionPoint(DIID_DShellFolderViewEvents, &point)) && point &&
        SUCCEEDED(point->EnumConnections(&connections)) && connections) {
        CONNECTDATA data{};
        while (connections->Next(1, &data, nullptr) == S_OK) {
            IDispatch* listener = nullptr;
            if (data.pUnk && SUCCEEDED(data.pUnk->QueryInterface(IID_PPV_ARGS(&listener))) && listener) {
                DISPPARAMS none{};
                listener->Invoke(DISPID_SELECTIONCHANGED, IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_METHOD, &none,
                    nullptr, nullptr, nullptr);
                listener->Release();
                ++sent;
            }
            if (data.pUnk) data.pUnk->Release();
        }
    }
    Wh_Log(L"[NewTracer] RETRIGGER F6 SelectionChanged browser=%p view=%p document=%p point=%p listeners=%d", browser,
        view, document, point, sent);
    if (connections) connections->Release();
    if (point) point->Release();
    if (container) container->Release();
    if (document) document->Release();
    if (view) view->Release();
}
// Called on the thread that owns the adapter (its window's thread), before
// the key message is dispatched.
void Retrigger(WPARAM key, HWND hwnd) {
    if (key == VK_F8) {
        recordMode = !recordMode.load();
        Wh_Log(L"[NewTracer] RETRIGGER F8 record mode %s", recordMode.load() ? L"on (right-click publishes)" : L"off");
        return;
    }
    if (key == VK_F7) {
        if (!substituteToggle) SHGetKnownFolderIDList(FOLDERID_Downloads, 0, nullptr, &substituteToggle);
        substitute = substitute ? nullptr : substituteToggle;
        Wh_Log(L"[NewTracer] RETRIGGER F7 substitute %s", substitute ? IdListText(reinterpret_cast<ULONG64>(substitute)).c_str() : L"off");
        return;
    }
    if (key == VK_F9) {
        if (!lastNavigatedAdapter || !onBrowserNavigatedOriginal) {
            Wh_Log(L"[NewTracer] RETRIGGER F9: no OnBrowserNavigated seen on this thread");
            return;
        }
        Wh_Log(L"[NewTracer] RETRIGGER F9 begin OnBrowserNavigated this=%p", lastNavigatedAdapter);
        const HRESULT hr = onBrowserNavigatedOriginal(lastNavigatedAdapter);
        Wh_Log(L"[NewTracer] RETRIGGER F9 end hr=0x%08X", static_cast<unsigned>(hr));
    }
}
// Matched by qualified name (class::function), whatever the signature's
// spelling; each hook's own type is the signature measured by the trace.
struct Substitution { const wchar_t* symbol; void* hook; void** original; };
const Substitution substitutions[]{
    {L"CanDoNewFolderInFolder",
        reinterpret_cast<void*>(CanDoNewFolderInFolderHook), reinterpret_cast<void**>(&canDoNewFolderOriginal)},
    {L"CEnumNewItemSubCommands::s_CreateInstance",
        reinterpret_cast<void*>(SubCommandsCreateHook), reinterpret_cast<void**>(&subCommandsCreateOriginal)},
    {L"CNewMenu::Initialize",
        reinterpret_cast<void*>(NewMenuInitializeHook), reinterpret_cast<void**>(&newMenuInitializeOriginal)},
    {L"DoesTopViewSupportNewFolders",
        reinterpret_cast<void*>(DoesTopViewSupportHook), reinterpret_cast<void**>(&doesTopViewOriginal)},
    {L"CCommonCommandState::GetState",
        reinterpret_cast<void*>(CommonGetStateHook), reinterpret_cast<void**>(&commonGetStateOriginal)},
    {L"_CanNewFolder",
        reinterpret_cast<void*>(CanNewFolderHook), reinterpret_cast<void**>(&canNewFolderOriginal)},
    {L"CNewItemCommand::GetState",
        reinterpret_cast<void*>(NewItemGetStateHook), reinterpret_cast<void**>(&newItemGetStateOriginal)},
    {kWrapperStates[0], reinterpret_cast<void*>(WrapperGetStateHook<0>), reinterpret_cast<void**>(&wrapperStateOriginals[0])},
    {kWrapperStates[1], reinterpret_cast<void*>(WrapperGetStateHook<1>), reinterpret_cast<void**>(&wrapperStateOriginals[1])},
    {L"IUnknown_GetCommandTargetFromSite", reinterpret_cast<void*>(CommandTargetFromSiteHook), reinterpret_cast<void**>(&commandTargetOriginal)},
    {L"IsIDListFolderTargetReadOnly", reinterpret_cast<void*>(TargetReadOnlyHook), reinterpret_cast<void**>(&targetReadOnlyOriginal)},
    {L"CommandBarViewAdapter::SetNavigationState", reinterpret_cast<void*>(SetNavigationStateHook), reinterpret_cast<void**>(&setNavigationStateOriginal)},
    {L"CommandBarViewAdapter::OnBrowserNavigated", reinterpret_cast<void*>(OnBrowserNavigatedHook), reinterpret_cast<void**>(&onBrowserNavigatedOriginal)},
};

void* substitutionTargets[std::size(substitutions)]{};
std::wstring substitutionNames[std::size(substitutions)]; // The full symbols found.
std::wstring QualifiedName(const std::wstring& symbol);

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

// Who asked: the call stack of a New evaluation, one line a frame, each named
// by the nearest symbol of the traced modules (else module+offset).
void LogStack(const wchar_t* what) {
    void* frames[48]{};
    const USHORT count = RtlCaptureStackBackTrace(1, ARRAYSIZE(frames), frames, nullptr);
    Wh_Log(L"[NewTracer] STACK begin %s thread=%lu frames=%u", what, GetCurrentThreadId(), unsigned(count));
    for (USHORT i = 0; i < count; ++i)
        Wh_Log(L"[NewTracer] STACK   #%02u %s", unsigned(i), Describe(reinterpret_cast<ULONG64>(frames[i])).c_str());
    Wh_Log(L"[NewTracer] STACK end %s", what);
}

void FlushStatusRepeats() {
    if (statusRepeats) Wh_Log(L"[NewTracer]   (previous call repeated %u more times)", statusRepeats);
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

// The declared parameter types of a symbol, in order (top-level commas only).
std::vector<std::wstring> ParameterTypes(const std::wstring& symbol) {
    std::vector<std::wstring> out;
    const size_t open = symbol.find(L'(');
    if (open == std::wstring::npos) return out;
    std::wstring item;
    int depth = 0;
    for (size_t i = open + 1; i < symbol.size(); ++i) {
        const wchar_t c = symbol[i];
        if (c == L'(' || c == L'<') ++depth;
        if ((c == L')' || c == L'>') && depth) { --depth; item += c; continue; }
        if (c == L')' && !depth) { if (!item.empty() && item != L"void") out.push_back(item); break; }
        if (c == L',' && !depth) { out.push_back(item); item.clear(); continue; }
        item += c;
    }
    return out;
}

// A wide string at the address, when it is a readable, terminated text.
std::wstring WideText(ULONG64 address) {
    std::wstring out;
    for (size_t i = 0; i < 1024; ++i) {
        if (!Readable(address + i * 2, 2)) return {};
        const wchar_t c = reinterpret_cast<const wchar_t*>(address)[i];
        if (!c) return out;
        if (c < 0x20) return {};
        out += c;
    }
    return {};
}

// An item ID list's path, after its whole chain was proved readable.
std::wstring IdListText(ULONG64 address) {
    ULONG64 at = address;
    for (int items = 0;; ++items) {
        if (items > 64 || !Readable(at, 2)) return {};
        const USHORT cb = *reinterpret_cast<const USHORT*>(at);
        if (!cb) break;
        if (cb < 2 || !Readable(at, cb + 2)) return {};
        at += cb;
    }
    PWSTR name = nullptr;
    std::wstring out;
    if (SUCCEEDED(SHGetNameFromIDList(reinterpret_cast<PCIDLIST_ABSOLUTE>(address), SIGDN_DESKTOPABSOLUTEPARSING, &name)) &&
        name) out = name;
    CoTaskMemFree(name);
    return out;
}

// A COM object's location, only when the declared type says which interface
// the argument is (an arbitrary pointer is never called).
std::wstring ItemText(IShellItem* item) {
    PWSTR name = nullptr;
    std::wstring out;
    if (item && SUCCEEDED(item->GetDisplayName(SIGDN_DESKTOPABSOLUTEPARSING, &name)) && name) out = name;
    CoTaskMemFree(name);
    return out;
}
std::wstring ObjectText(const std::wstring& type, ULONG64 address) {
    if (!Readable(address, sizeof(void*)) || !Readable(*reinterpret_cast<const ULONG64*>(address), sizeof(void*)))
        return {};
    auto* unknown = reinterpret_cast<IUnknown*>(address);
    if (type.find(L"IShellItemArray") != std::wstring::npos) {
        auto* array = static_cast<IShellItemArray*>(unknown);
        DWORD count = 0;
        IShellItem* first = nullptr;
        std::wstring out;
        if (SUCCEEDED(array->GetCount(&count)) && count && SUCCEEDED(array->GetItemAt(0, &first)))
            out = L"[" + std::to_wstring(count) + L"] " + ItemText(first);
        if (first) first->Release();
        return out;
    }
    if (type.find(L"IShellItem") != std::wstring::npos) return ItemText(static_cast<IShellItem*>(unknown));
    if (type.find(L"IShellFolder") != std::wstring::npos || type.find(L"IPersistFolder") != std::wstring::npos) {
        IPersistFolder2* persist = nullptr;
        PIDLIST_ABSOLUTE folder = nullptr;
        std::wstring out;
        if (SUCCEEDED(unknown->QueryInterface(IID_PPV_ARGS(&persist))) && persist &&
            SUCCEEDED(persist->GetCurFolder(&folder)) && folder) out = IdListText(reinterpret_cast<ULONG64>(folder));
        CoTaskMemFree(folder);
        if (persist) persist->Release();
        return out;
    }
    return {};
}

// The register arguments whose declared type names a location, decoded.
// regs: r9, r8, rdx, rcx. A member function's first register is `this`.
std::wstring Arguments(const Hook& hook, const ULONG64* regs, bool& located) {
    const auto types = ParameterTypes(hook.name);
    const bool member = hook.name.find(L"static ") == std::wstring::npos && hook.name.find(L"::") != std::wstring::npos &&
        (hook.name.starts_with(L"public:") || hook.name.starts_with(L"private:") || hook.name.starts_with(L"protected:"));
    const ULONG64 registers[4]{regs[3], regs[2], regs[1], regs[0]};
    std::wstring out;
    for (size_t i = 0; i < types.size(); ++i) {
        const size_t slot = i + (member ? 1 : 0);
        if (slot >= 4) break;
        const std::wstring& type = types[i];
        const ULONG64 value = registers[slot];
        std::wstring text;
        if (type.find(L"wchar_t") != std::wstring::npos || type.find(L"unsigned short const *") != std::wstring::npos ||
            type.find(L"HSTRING") != std::wstring::npos) {
            if (type.find(L"HSTRING") != std::wstring::npos) {
                // An HSTRING's text, read by the runtime's own accessor.
                using RawBuffer_t = PCWSTR (WINAPI*)(void*, UINT32*);
                static const auto rawBuffer = reinterpret_cast<RawBuffer_t>(
                    GetProcAddress(GetModuleHandleW(L"combase.dll"), "WindowsGetStringRawBuffer"));
                if (rawBuffer && value && Readable(value, sizeof(void*))) {
                    UINT32 length = 0;
                    if (PCWSTR raw = rawBuffer(reinterpret_cast<void*>(value), &length)) text.assign(raw, length);
                }
            } else text = WideText(value);
        } else if (type.find(L"_ITEMIDLIST") != std::wstring::npos) text = IdListText(value);
        else if (type.find(L"IShellItem") != std::wstring::npos || type.find(L"IShellFolder") != std::wstring::npos ||
                 type.find(L"IPersistFolder") != std::wstring::npos) text = ObjectText(type, value);
        if (text.empty()) continue;
        located = true;
        out += L" a" + std::to_wstring(i + 1) + L"=\"" + text + L"\"";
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
    if ((hook.groups & kMenu) && insideNewState) {
        bool located = false;
        const std::wstring arguments = Arguments(hook, regs, located);
        Wh_Log(L"[NewTracer] INSIDE %.260s  this=%p%s  from %s", hook.name.c_str(), reinterpret_cast<void*>(self),
            arguments.c_str(), Describe(caller).c_str());
    } else if (!(hook.groups & kStatus)) {
        // An inside-only function outside CNewItemCommand::GetState.
    } else if (index == lastStatus && caller == lastStatusCaller) ++statusRepeats;
    else {
        FlushStatusRepeats();
        lastStatus = index; lastStatusCaller = caller;
        bool located = false;
        const std::wstring arguments = Arguments(hook, regs, located);
        Wh_Log(L"[NewTracer] %s tid=%lu %.260s  this=%p%s  from %s", located ? L"path-taking" : L"call",
            GetCurrentThreadId(), hook.name.c_str(), reinterpret_cast<void*>(self), arguments.c_str(),
            Describe(caller).c_str());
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

// A press the user made (pointer, mouse button or key): an "input" marker
// separates the calls each press causes.
bool IsPress(const MSG* msg) {
    if (!msg) return false;
    switch (msg->message) {
    case WM_POINTERDOWN: case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_KEYDOWN: case WM_SYSKEYDOWN:
        return true;
    }
    return false;
}

using DispatchMessageW_t = decltype(&DispatchMessageW);
DispatchMessageW_t DispatchMessageWOriginal;
LRESULT WINAPI DispatchMessageWHook(const MSG* msg) {
    if (!stopping.load(std::memory_order_relaxed) && IsPress(msg)) {
        FlushStatusRepeats();
        lastStatus = SIZE_MAX;
        wchar_t cls[64]{}; GetClassNameW(msg->hwnd, cls, ARRAYSIZE(cls));
        POINT at{}; GetCursorPos(&at);
        Wh_Log(L"[NewTracer] ---- input message=0x%X wParam=0x%llX tid=%lu class=%s cursor=(%ld,%ld)", msg->message,
            static_cast<unsigned long long>(msg->wParam), GetCurrentThreadId(), cls, at.x, at.y);
        if (msg->message == WM_KEYDOWN) Retrigger(msg->wParam, msg->hwnd);
        if (msg->message == WM_RBUTTONDOWN && recordMode.load()) PublishRecord(msg->hwnd);
    }
    return DispatchMessageWOriginal(msg);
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
    if (PCWSTR value = Wh_GetStringSetting(L"substitutePath")) {
        wchar_t expanded[32768]{};
        if (*value && ExpandEnvironmentStringsW(value, expanded, ARRAYSIZE(expanded)) &&
            FAILED(SHParseDisplayName(expanded, nullptr, &substitute, 0, nullptr)))
            substitute = nullptr;
        substituteToggle = substitute;
        Wh_Log(L"[NewTracer] substitute folder: \"%s\" (%s)", expanded, substitute ? L"parsed" : L"none: trace only");
        Wh_FreeStringSetting(value);
    }
    const auto moduleNames = readList(L"modules");
    const auto menuPatterns = readList(L"menuPatterns");
    const auto statusPatterns = readList(L"statusPatterns");

    std::vector<Candidate> candidates;
    std::unordered_set<void*> seen;
    std::vector<std::pair<std::wstring, std::vector<std::pair<ULONG64, std::wstring>>>> raw;
    for (const auto& moduleName : moduleNames) {
        HMODULE module = LoadLibraryExW(moduleName.c_str(), nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) { Wh_Log(L"[NewTracer] module %s not loaded", moduleName.c_str()); continue; }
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
                // A substituted function gets its own hook, never the tracing stub.
                bool substituted = false;
                if ((!_wcsicmp(moduleName.c_str(), L"shell32.dll") || !_wcsicmp(moduleName.c_str(), L"windows.storage.dll") ||
                     !_wcsicmp(moduleName.c_str(), L"Windows.UI.FileExplorer.dll")) &&
                    name.find(L'(') != std::wstring::npos) {
                    const std::wstring qualified = QualifiedName(name);
                    for (size_t i = 0; i < std::size(substitutions); ++i)
                        if (qualified == substitutions[i].symbol) {
                            if (substitutionTargets[i] && substitutionTargets[i] != found.address)
                                Wh_Log(L"[NewTracer] %s has several bodies; the first is used", substitutions[i].symbol);
                            else { substitutionTargets[i] = found.address; substitutionNames[i] = name; }
                            substituted = true;
                        }
                }
                if (substituted) continue;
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
        Wh_Log(L"[NewTracer] symbols %s: %zu", moduleName.c_str(), list.size());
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
        Wh_Log(L"[NewTracer] %zu functions match; hooking the first %zu (raise the hook limit or narrow the patterns)",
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
            if (hooks[i].groups & kStatus) Wh_Log(L"[NewTracer] hook %c%c %.240s", (hooks[i].groups & kMenu) ? L'M' : L'-',
                (hooks[i].groups & kStatus) ? L'S' : L'-', hooks[i].name.c_str());
        }
    }
    FlushInstructionCache(GetCurrentProcess(), stubs, kStubSize * candidates.size());
    for (size_t i = 0; i < std::size(substitutions); ++i) {
        const bool set = substitutionTargets[i] &&
            Wh_SetFunctionHook(substitutionTargets[i], substitutions[i].hook, substitutions[i].original);
        Wh_Log(L"[NewTracer] dedicated hook %s: %s  %.240s", set ? L"set" : L"NOT FOUND", substitutions[i].symbol,
            substitutionNames[i].c_str());
    }
    Wh_Log(L"[NewTracer] ready: %zu of %zu functions hooked", hooked, candidates.size());
    // The stubs stay allocated: a call already inside one may still be returning.
    return Wh_SetFunctionHook(reinterpret_cast<void*>(DispatchMessageW),
        reinterpret_cast<void*>(DispatchMessageWHook), reinterpret_cast<void**>(&DispatchMessageWOriginal));
}

void Wh_ModUninit() { stopping.store(true, std::memory_order_release); }
