// Findings of the windhawk-mods submission review of 1.2.1 (queued Paste,
// shell32 folder IDs, symbol hooks, saved views, New, column menu). Private fixture folders; a Paste uses
// the real clipboard (Serial).
namespace SubmissionAudit {
using namespace InlineLive;
// The clipboard's real sequence number: the mod reads the substituted one,
// which follows the real clipboard here.
inline void FollowClipboardSequence() {
    const auto real=reinterpret_cast<DWORD(WINAPI*)()>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetClipboardSequenceNumber"));
    Check(real!=nullptr,"PRECONDITION: the clipboard's sequence number");
    testClipboard.sequence=real();
}
// What the user copied some time before: `path`, by the Shell's own object.
inline void PutOnClipboard(const std::wstring& path) {
    PIDLIST_ABSOLUTE raw=nullptr;
    Check(SUCCEEDED(SHParseDisplayName(path.c_str(),nullptr,&raw,0,nullptr)),"PRECONDITION: parse the earlier item");
    OwnedPidl id(raw);
    ComPtr<IShellFolder> parent; PCUITEMID_CHILD leaf=nullptr; ComPtr<IDataObject> data;
    Check(SUCCEEDED(SHBindToParent(id.get(),IID_PPV_ARGS(&parent),&leaf)) &&
        SUCCEEDED(parent->GetUIObjectOf(nullptr,1,&leaf,IID_IDataObject,nullptr,reinterpret_cast<void**>(data.GetAddressOf()))),
        "PRECONDITION: the earlier item's data object");
    // The real clipboard is shared with other programs: one that has it open
    // (clipboard history just after sign-in) makes OpenClipboard fail with
    // CLIPBRD_E_CANT_OPEN. Windows gives no notice when it is free again, so
    // the test asks again until it gets it, for at most 60 s of its 120 s.
    // Only taking the clipboard is repeated; no assertion is.
    HRESULT placed=E_FAIL;
    for(const ULONGLONG until=GetTickCount64()+60000;;Sleep(50)) {
        placed=OleSetClipboard(data.Get());
        if(SUCCEEDED(placed)) placed=OleFlushClipboard();
        if(placed!=CLIPBRD_E_CANT_OPEN || GetTickCount64()>=until) break;
    }
    if(placed==CLIPBRD_E_CANT_OPEN) std::cout<<"CLIPBOARD another program kept the clipboard open for 60 s"<<std::endl;
    Check(SUCCEEDED(placed),"PRECONDITION: the earlier item on the clipboard");
    FollowClipboardSequence();
}
struct Ole {
    Ole() { Check(SUCCEEDED(OleInitialize(nullptr)),"PRECONDITION: OLE for the clipboard commands"); }
    ~Ole() { OleSetClipboard(nullptr); OleUninitialize(); }
};
// The files that a Paste of the earlier item (zeta.txt) adds to the folder:
// the copy has the Shell's own localized name, so every added item counts.
inline std::set<std::wstring> Items(const std::wstring& folder) {
    const auto names=NewItemFixture::Children(folder); return {names.begin(),names.end()};
}
}

// Audit #1: Ctrl+C on items still being looked up, another item clicked, then
// Ctrl+V. The Copy is dropped (its selection is gone). The Paste must not run
// either: the clipboard still holds an earlier file. Also when the items
// arrive, and the Copy is dropped, before Ctrl+V. The next Copy that does run
// makes Paste work again.
static void TestPasteDroppedWithItsCopy(const std::wstring& fixture,bool arrivesFirst) {
    using namespace SubmissionAudit;
    Regression::Claim(Regression::Clipboard,"the Shell's Copy and Paste commands");
    Ole ole;
    const auto root=MakeTree(fixture,arrivesFirst ? L"paste-lost-copy-first" : L"paste-lost-copy");
    ModifierFixture::Session modifiers;
    Live live(root,4);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    live.Open(L"alpha");
    {
        PutOnClipboard(live.Path(L"zeta.txt"));
        const auto before=Items(root);
        {
            LateDrag::Hold hold(s.hwnd);
            ResetInlineIdentities(s); // As after a re-list: the items are looked up again.
            SelectList(live,{L"alpha\\a.txt"});
            Check(DeferredActions::Press(s,modifiers,'C'),"PRECONDITION: Ctrl+C was not handled");
            Check(s.inlineSelectionCache.commands.size()==1,"PRECONDITION: the Copy did not wait for its items");
            SelectList(live,{L"gamma"}); // The click on the place to paste.
            if(arrivesFirst) {
                hold.Release(); AwaitSelectionIdentities(s); ReceiveInlineIdentities(s);
                Check(s.inlineSelectionCache.commands.empty(),"PRECONDITION: the Copy still waits");
            }
            Check(DeferredActions::Press(s,modifiers,'V'),"PRECONDITION: Ctrl+V was not handled");
            hold.Release(); AwaitSelectionIdentities(s); ReceiveInlineIdentities(s);
        }
        // Judged at once (a Paste copies before it returns), then when idle.
        const char* pasted="Paste put the clipboard's earlier file in the folder after its Copy was dropped";
        Check(Items(root)==before,pasted);
        live.Settle("after the dropped Copy");
        Check(Items(root)==before,pasted);
    }
    {
        // Something copied elsewhere while the Copy still waits is what the
        // user pastes: the Copy's loss does not block it.
        LateDrag::Hold hold(s.hwnd);
        ResetInlineIdentities(s);
        SelectList(live,{L"alpha\\a.txt"});
        Check(DeferredActions::Press(s,modifiers,'C'),"PRECONDITION: Ctrl+C was not handled");
        PutOnClipboard(live.Path(L"gamma\\c.txt"));
        SelectList(live,{L"gamma"});
        Check(DeferredActions::Press(s,modifiers,'V'),"PRECONDITION: Ctrl+V was not handled");
        hold.Release(); AwaitSelectionIdentities(s); ReceiveInlineIdentities(s);
        Check(std::filesystem::exists(live.Path(L"c.txt")),"a lost Copy blocked what was copied after it");
    }
    live.Settle("after the later copy");
    // A Copy that runs: the clipboard holds it, and Paste works.
    SelectList(live,{L"alpha\\a.txt"});
    AwaitSelectionIdentities(s);
    Check(DeferredActions::Press(s,modifiers,'C'),"PRECONDITION: the second Ctrl+C was not handled");
    FollowClipboardSequence();
    Check(DeferredActions::Press(s,modifiers,'V'),"Ctrl+V was not handled after a Copy that ran");
    live.Settle("after the Copy that ran");
    Check(std::filesystem::exists(live.Path(L"a.txt")),"Paste stayed blocked after a Copy that ran");
    std::cout<<"PASS: a Paste never pastes what the clipboard held before a dropped Copy, and works after the next Copy\n";
}

// Audit #1: the items of a waiting Copy are listed again before they arrive,
// so the Copy waits again. The Paste behind it waits too, and then pastes
// that Copy.
static void TestPasteWaitsWhenCopyWaitsAgain(const std::wstring& fixture) {
    using namespace SubmissionAudit;
    Regression::Claim(Regression::Clipboard,"the Shell's Copy and Paste commands");
    Ole ole;
    const auto root=MakeTree(fixture,L"paste-requeued-copy");
    ModifierFixture::Session modifiers;
    Live live(root,4);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    live.Open(L"alpha");
    PutOnClipboard(live.Path(L"zeta.txt"));
    const auto before=Items(root);
    {
        LateDrag::Hold hold(s.hwnd);
        SelectList(live,{L"alpha\\a.txt"});
        Check(DeferredActions::Press(s,modifiers,'C') && DeferredActions::Press(s,modifiers,'V'),"PRECONDITION: the keys were not handled");
        Check(s.inlineSelectionCache.commands.size()==2,"PRECONDITION: Copy and Paste did not wait");
        ResetInlineIdentities(s);   // The rows were rebuilt, and its
        ReceiveInlineIdentities(s); // notification is handled.
        hold.Release(); AwaitSelectionIdentities(s); ReceiveInlineIdentities(s);
    }
    auto expected=before; expected.insert(L"a.txt");
    // Judged at once: a Paste copies before it returns.
    const auto after=Items(root);
    for(const auto& name:after) if(!expected.contains(name)) std::cout<<"UNEXPECTED "<<Regression::Narrow(name)<<std::endl;
    Check(std::none_of(after.begin(),after.end(),[&](const auto& name) {return !expected.contains(name);}),
        "Paste ran before the Copy that had to wait again (it pasted the clipboard's earlier file)");
    Check(after==expected,"the Copy that had to wait again was lost");
    live.Settle("after the Copy that waited twice");
    std::cout<<"PASS: a Copy that waits again keeps its place before its Paste\n";
}

namespace SubmissionAudit {
// Whether `given`, a block the Shell may still read, is still allocated and
// unchanged. A freed block is no longer valid in the process heap (the COM
// task allocator's), or was reused for other data.
inline bool StillHeld(PCIDLIST_ABSOLUTE given,const std::vector<BYTE>& bytes) {
    return HeapValidate(GetProcessHeap(),0,given) && HeapSize(GetProcessHeap(),0,given)>=bytes.size() &&
        !memcmp(given,bytes.data(),bytes.size());
}
inline std::vector<BYTE> Bytes(PCIDLIST_ABSOLUTE id) {
    const auto* first=reinterpret_cast<const BYTE*>(id);
    return {first,first+ILGetSize(id)};
}
}

// Audit #2: a folder ID the mod gives to shell32's New in place of Explorer's
// stays valid after the tab has closed (the command bar can keep its New
// list). One copy is kept for each distinct folder.
static void TestNewMenuFolderOutlivesTab(const std::wstring& fixture) {
    using namespace SubmissionAudit;
    PCIDLIST_ABSOLUTE given=nullptr; std::vector<BYTE> bytes;
    {
        MillerMenu::Strip strip(fixture,L"new-folder-outlives");
        const auto alpha=strip.Path(L"alpha");
        const auto root=MillerNew::ParseFolder(strip.live.root);
        ActivateMillerColumn(strip.s,1);
        given=NewTargetFolder(root.get(),L"test").get();
        Check(MillerNew::SamePath(MillerNew::PathOf(given),alpha),"PRECONDITION: New was not given the column's folder");
        bytes=Bytes(given);
        Check(StillHeld(given,bytes),"PRECONDITION: the given folder ID is not a heap block");
        Check(NewTargetFolder(root.get(),L"test").get()==given,"a second request made another copy of the same folder");
    }
    Check(StillHeld(given,bytes),"closing the tab freed a folder ID that shell32 was given");
    std::cout<<"PASS: a folder ID given to shell32's New outlives the tab\n";
}
// Audit #2: the same after Windows 11's New entry on a folder has returned.
static void TestNewMenuFolderOutlivesCommand(const std::wstring& fixture) {
    using namespace SubmissionAudit;
    const auto alpha=JoinPath(MakeTree(fixture,L"new-folder-outlives-command"),L"alpha");
    static thread_local PCIDLIST_ABSOLUTE during; static thread_local std::vector<BYTE> duringBytes;
    const auto invoke=std::exchange(g_newItemInvokeOriginal,+[](void*,IShellItemArray*,IBindCtx*) -> HRESULT {
        during=t_newMenuFolder; if(during) duringBytes=Bytes(during); return S_OK; });
    struct Restore { decltype(invoke) value; ~Restore() { g_newItemInvokeOriginal=value; } } restore{invoke};
    const auto id=MillerNew::ParseFolder(alpha);
    PCIDLIST_ABSOLUTE ids[]{id.get()}; ComPtr<IShellItemArray> items;
    Check(SUCCEEDED(SHCreateShellItemArrayFromIDLists(1,ids,&items)),"PRECONDITION: the invoked folder");
    Check(SUCCEEDED(NewItemInvokeHook(nullptr,items.Get(),nullptr)) && during,"PRECONDITION: New's entry got no folder");
    Check(StillHeld(during,duringBytes),"New's entry freed a folder ID that shell32 was given when it returned");
    std::cout<<"PASS: a folder ID given to shell32's New outlives the New command\n";
}

namespace SubmissionAudit {
// Runs the mod's symbol lookups with recorded answers and puts its state back.
struct SymbolRun {
    std::vector<SymbolHookFixture::Lookup> lookups;
    bool inlineMenu=g_inlineNativeMenu.load(),columnMenu=g_columnNativeMenu.load();
    decltype(g_viewGetItemObjectOriginal) viewObject=g_viewGetItemObjectOriginal;
    explicit SymbolRun(std::function<void*(const std::wstring&,const std::wstring&)> resolve) {
        // Explorer has it loaded; the mod looks symbols up only in loaded modules.
        Check(LoadLibraryExW(L"windows.storage.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32)!=nullptr,"PRECONDITION: windows.storage.dll");
        SymbolHookFixture::resolve=std::move(resolve);
        SymbolHookFixture::lookups=&lookups;
        // As at an Explorer start: the view's COM hooks are installed and the
        // New menu object exists. Windhawk's hook calls do nothing here.
        static char address;
        if(!viewObject) g_viewGetItemObjectOriginal=reinterpret_cast<decltype(viewObject)>(&address);
        InstallSymbolHooks(&address);
        SymbolHookFixture::lookups=nullptr; SymbolHookFixture::resolve=nullptr;
    }
    ~SymbolRun() {
        for(const auto& lookup:lookups) for(const auto& [symbol,slot]:lookup.found) {
            // Locals of InstallSymbolHooks are gone; only the mod's own slots are cleared.
            MEMORY_BASIC_INFORMATION where{};
            if(VirtualQuery(slot,&where,sizeof(where)) && where.Type==MEM_IMAGE) *slot=nullptr;
        }
        g_inlineNativeMenu=inlineMenu; g_columnNativeMenu=columnMenu; g_viewGetItemObjectOriginal=viewObject;
        std::lock_guard lock(g_missingSymbolsMutex); g_missingSymbols.clear();
    }
};
}

// Audit #3: Windhawk keeps one symbol cache for each module, and each lookup
// replaces it. Every symbol of a module is asked for in one lookup, or every
// Explorer start reads the symbol files again.
static void TestSymbolLookupOncePerModule(const std::wstring&) {
    using namespace SubmissionAudit;
    // A build that has every symbol: each feature looks up all of its own.
    static char present;
    std::map<std::wstring,int> lookups; std::map<std::wstring,size_t> symbols;
    {
        SymbolRun run([](const std::wstring&,const std::wstring&) -> void* {return &present;});
        for(const auto& lookup:run.lookups) { ++lookups[lookup.module]; symbols[lookup.module]+=lookup.symbols.size(); }
    }
    for(const auto& [module,count]:lookups)
        std::cout<<"LOOKUPS "<<Regression::Narrow(module)<<" calls="<<count<<" symbols="<<symbols[module]<<std::endl;
    Check(symbols[L"shell32.dll"]>1 && symbols[L"windows.storage.dll"]>1,"PRECONDITION: the mod looked up no Shell symbols");
    Check(std::all_of(lookups.begin(),lookups.end(),[](const auto& module) {return module.second==1;}),
        "a module's symbols were looked up more than once, so Windhawk's symbol cache never holds them all");
    {
        // A build that has none: each missing symbol is still reported, once.
        SymbolRun run([](const std::wstring&,const std::wstring&) -> void* {return nullptr;});
        std::lock_guard lock(g_missingSymbolsMutex);
        const std::set<std::wstring> distinct(g_missingSymbols.begin(),g_missingSymbols.end());
        Check(distinct.size()==g_missingSymbols.size() && distinct.contains(L"SHELL32.dll!CDefView::_GetItems")+
            distinct.contains(L"shell32.dll!CDefView::_GetItems")==1,"the missing symbols were not each reported once");
    }
    std::cout<<"PASS: each module's symbols are found in one lookup\n";
}

// Audit #3: the view's settings functions exist in shell32 or windows.storage.
// When each module has some of them, each is kept apart: the second module
// never overwrites the function pointer the first one's hook calls.
static void TestSymbolViewSettingsByModule(const std::wstring&) {
    using namespace SubmissionAudit;
    static char present;
    const auto settings=[](const std::wstring& symbol) { return symbol.find(L"CViewSettings::")!=std::wstring::npos; };
    SymbolRun run([](const std::wstring& module,const std::wstring& symbol) -> void* {
        // shell32 has only one of the two; everything else is present.
        const bool group=symbol.find(L"CViewSettings::GetGroupByProperty")!=std::wstring::npos;
        return module==L"shell32.dll" && group ? nullptr : &present;
    });
    std::vector<void**> slots;
    for(const auto& lookup:run.lookups) for(const auto& [symbol,slot]:lookup.found) if(settings(symbol)) slots.push_back(slot);
    Check(slots.size()==3,"PRECONDITION: the view's settings functions were not looked up in both modules");
    const std::set<void**> distinct(slots.begin(),slots.end());
    Check(distinct.size()==slots.size(),"windows.storage's function replaced the original that shell32's hook calls");
    std::cout<<"PASS: each module's view settings functions keep their own original\n";
}

// Audit #5: New is added to a folder's menu only in a tab that shows the
// mod's view. A tab switched to Explorer's own view and a view the mod does
// not manage (as the desktop's) show Explorer's menu unchanged.
static void TestFolderNewMenuOnlyInManagedTabs(const std::wstring& fixture,bool explorerView) {
    using namespace SubmissionAudit;
    const auto root=MakeTree(fixture,explorerView ? L"new-menu-explorer-view" : L"new-menu-unmanaged");
    Live live(root,4);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    static thread_local IUnknown* shown;
    const auto popup=std::exchange(g_defViewPopupOriginal,+[](void*,IUnknown* menu,UINT,POINT,int) -> HRESULT { shown=menu; return S_OK; });
    struct Restore { decltype(popup) value; ~Restore() { g_defViewPopupOriginal=value; } } restore{popup};
    live.SelectOnly({L"beta"});
    Check(SyncNativeSelection(s),"PRECONDITION: Explorer's view did not take the selection");
    AwaitSelectionIdentities(s);
    ComPtr<IShellView> view; ComPtr<IContextMenu> menu;
    Check(SUCCEEDED(s.folderView.As(&view)) && SUCCEEDED(view->GetItemObject(SVGIO_SELECTION,IID_PPV_ARGS(&menu))),
        "PRECONDITION: Explorer's menu for the folder");
    const auto addsNew=[&] {
        shown=nullptr;
        Check(SUCCEEDED(DefViewPopupHook(view.Get(),menu.Get(),0,{},0)) && shown,"PRECONDITION: the menu was not shown");
        return shown!=static_cast<IUnknown*>(menu.Get());
    };
    if(!explorerView) Check(!addsNew(),"a view without the mod's tab (as the desktop) got New in its folder menus");
    BindNativeViewInput(s.nativeHwnd,s.hwnd);
    struct Unbind { HWND native,overlay; ~Unbind() { UnbindNativeViewInput(native,overlay); } } unbind{s.nativeHwnd,s.hwnd};
    Check(addsNew(),"a tab showing the mod's view lost New in its folder menus");
    if(explorerView) {
        s.visible=false; // Switched to Explorer's own view.
        const bool native=addsNew();
        s.visible=true;
        Check(!native,"a tab showing Explorer's own view got New in its folder menus");
    }
    std::cout<<"PASS: New is added to folder menus only in tabs that show the mod's view\n";
}

// Audit #6: a Miller column's Windows 11 menu closed without a command leaves
// its record, with Explorer's menu object, on the tab's thread. Closing the
// tab (as unloading the mod does) releases it; another tab's closing does not.
static void TestColumnMenuReleasedWithTab(const std::wstring& fixture) {
    using namespace SubmissionAudit;
    NativeReturnFixture::Fonts();
    FocusFixture::Session focus(nullptr,nullptr);
    const auto root=MakeTree(fixture,L"column-menu-release");
    struct Popup final : IUnknown {
        LONG references=1;
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
            if(iid!=IID_IUnknown) {*out=nullptr; return E_NOINTERFACE;}
            *out=this; AddRef(); return S_OK;
        }
        ULONG STDMETHODCALLTYPE AddRef() override {return ULONG(++references);}
        ULONG STDMETHODCALLTYPE Release() override {return ULONG(--references);}
    } popup;
    {
        OptionEffects::LiveExplorer tab(root);
        const auto folder=MillerNew::ParseFolder(JoinPath(root,L"alpha"));
        const auto open=[&](HWND owner) {
            ColumnMenu menu;
            menu.owner=owner; menu.lifetime=tab.state->lifetimeToken; menu.token=tab.state->token;
            menu.folder=SharedPidl(ILCloneFull(folder.get()),TaskMemDeleter{});
            t_columnMenu=std::move(menu);
            NoteColumnMenuPopup(&popup); // As DefView's popup step names the menu.
            t_columnMenu.shown=true;     // Windows 11's menu showed it, then closed.
        };
        open(tab.overlay);
        Check(popup.references==2,"PRECONDITION: the record does not hold the menu object");
        DestroyWindow(tab.overlay); // The tab's end, as on close, disable and update.
        const LONG held=popup.references-1; const bool recorded=t_columnMenu.owner!=nullptr;
        EndColumnMenu();
        Check(!held && !recorded,"closing the tab left Explorer's menu object held on its thread");
    }
    std::cout<<"PASS: a tab's end releases its column menu record\n";
}

// Unload while the missing-symbols dialog's thread runs but has no window yet:
// the dialog still closes itself, and unload does not wait for the user.
static void TestMissingSymbolsDialogClosedBeforeShown(const std::wstring&) {
    struct Restore {
        bool perf=g_perf.exchange(true);
        ~Restore() {
            AuditFixture::threadProbe=nullptr;
            AuditFixture::beforeWait=nullptr;
            g_perf=perf; std::lock_guard lock(g_missingSymbolsMutex); g_missingSymbols.clear();
        }
    } restore;
    // The dialog's thread stops at its start until unload waits for it.
    static HANDLE gate; gate=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    AuditFixture::threadProbe=+[](LPTHREAD_START_ROUTINE procedure,LPVOID) {
        if(procedure==MissingSymbolsDialogProc) ::WaitForSingleObject(gate,INFINITE);
    };
    NoteMissingSymbol(GetModuleHandleW(L"kernel32.dll"),L"WindhawkRegressionMissingSymbol");
    ReportMissingSymbols();
    Check(g_missingSymbolsDialog!=nullptr,"PRECONDITION: the dialog's thread did not start");
    const HANDLE thread=g_missingSymbolsDialog; const DWORD id=g_missingSymbolsDialogThread;
    bool waited=false,early=true,alone=false;
    AuditFixture::beforeWait=[&](HANDLE handle) {
        if(handle!=thread || waited) return;
        waited=true;
        EnumThreadWindows(id,[](HWND window,LPARAM found) -> BOOL {
            wchar_t name[16]{}; GetClassNameW(window,name,ARRAYSIZE(name));
            if(!wcscmp(name,L"#32770")) *reinterpret_cast<bool*>(found)=false;
            return TRUE; },LPARAM(&early));
        SetEvent(gate);
        alone=::WaitForSingleObject(thread,5000)==WAIT_OBJECT_0;
        // The failure: end the wait as a user would.
        if(!alone) EnumThreadWindows(id,[](HWND window,LPARAM) -> BOOL {PostMessageW(window,WM_CLOSE,0,0); return TRUE;},0);
    };
    CloseMissingSymbolsDialog();
    CloseHandle(gate);
    Check(waited && early,"PRECONDITION: unload did not come before the dialog's window");
    Check(alone,"unload waited for the user to close a dialog that appeared after its close request");
    std::cout<<"PASS: a missing-symbols dialog that unload overtakes closes itself\n";
}

// A menu open inside one of the mod's callbacks at unload is cancelled on its
// own thread. Real popup on a private desktop; its owner is a child window, as
// a Shell view is.
static void TestUnloadCancelsOpenMenuCore(const std::wstring&) {
    struct Menu {
        HANDLE shown=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        bool expired=false; UINT chosen=99;
        static LRESULT CALLBACK Proc(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data) {
            // Windows' own menu loop, once the popup is visible.
            if(message==WM_ENTERIDLE && wp==MSGF_MENU) SetEvent(reinterpret_cast<Menu*>(data)->shown);
            return DefSubclassProc(hwnd,message,wp,lp);
        }
        static void CALLBACK Watchdog(HWND hwnd,UINT,UINT_PTR id,DWORD) {
            reinterpret_cast<Menu*>(id)->expired=true; KillTimer(hwnd,id); EndMenu();
        }
        ~Menu() {CloseHandle(shown);}
    } menu;
    std::thread thread([&] {
        const HWND frame=CreateWindowExW(0,L"STATIC",L"",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,400,300,nullptr,nullptr,nullptr,nullptr);
        const HWND owner=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE,0,0,200,200,frame,nullptr,nullptr,nullptr);
        SetWindowSubclass(owner,Menu::Proc,1,DWORD_PTR(&menu));
        const HMENU popup=CreatePopupMenu(); AppendMenuW(popup,MF_STRING,1,L"Copy here");
        {
            ApiCallbackGuard callback(ApiHook::InlineMenu); // As the mod's hook that opened it.
            SetTimer(owner,UINT_PTR(&menu),5000,Menu::Watchdog); // Ends the failure only.
            menu.chosen=::TrackPopupMenuEx(popup,TPM_RETURNCMD,20,20,owner,nullptr);
            KillTimer(owner,UINT_PTR(&menu));
        }
        DestroyMenu(popup); DestroyWindow(frame);
    });
    const bool shown=::WaitForSingleObject(menu.shown,5000)==WAIT_OBJECT_0;
    DrainApiCallbacks();
    thread.join();
    Check(shown,"PRECONDITION: the menu did not open");
    Check(!menu.expired,"unload waited for the user to close an open menu");
    Check(!menu.chosen,"cancelling the menu ran a command");
    std::cout<<"PASS: unload cancels a menu open inside the mod's callbacks\n";
}
static void TestUnloadCancelsOpenMenu(const std::wstring&) {
    PrivateDesktopFixture::Run(L"unload-menu",L"--test unload-cancels-open-menu-core",120000);
}

// The command bar's DLL is held only while the mod is loaded.
static void TestCommandBarModuleReleased(const std::wstring&) {
    using namespace SubmissionAudit;
    constexpr wchar_t name[]=L"Windows.UI.FileExplorer.dll";
    Check(!GetModuleHandleW(name),"PRECONDITION: the command bar's DLL is already loaded");
    { SymbolRun run([](const std::wstring&,const std::wstring&) -> void* {return nullptr;}); }
    Check(GetModuleHandleW(name)!=nullptr,"PRECONDITION: this Windows has no command bar DLL");
    Wh_ModBeforeUninit(); Wh_ModUninit();
    Check(!GetModuleHandleW(name),"unload left the command bar's DLL loaded");
    std::cout<<"PASS: unload releases the command bar's DLL\n";
}

// The least opaque ink meets its contrast with the ink's real color. The
// expectation blends each channel and measures APCA lightness contrast
// (APCA-W3 0.0.98G-4g reference constants) on its own.
static void TestContrastInkChannels(const std::wstring&) {
    const auto contrast=[](const double (&text)[3],const double (&back)[3]) {
        const auto screen=[](const double (&rgb)[3]) {
            double y=.2126729*std::pow(rgb[0]/255,2.4)+.7151522*std::pow(rgb[1]/255,2.4)+.0721750*std::pow(rgb[2]/255,2.4);
            return y<.022 ? y+std::pow(.022-y,1.414) : y;
        };
        const double t=screen(text),b=screen(back);
        if(std::abs(b-t)<.0005) return 0.;
        const double sapc=b>t ? (std::pow(b,.56)-std::pow(t,.57))*1.14 : (std::pow(b,.65)-std::pow(t,.62))*1.14;
        return std::abs(sapc)<.1 ? 0. : (std::abs(sapc)-.027)*100.;
    };
    const struct { COLORREF surface,ink; double lightness; } cases[]{
        {RGB(255,255,255),RGB(0,0,255),60.},{RGB(255,255,255),RGB(160,0,0),60.},
        {RGB(32,32,32),RGB(255,255,0),75.},{RGB(32,32,32),RGB(0,255,0),60.},
        {RGB(255,255,255),RGB(0,0,0),60.},{RGB(32,32,32),RGB(255,255,255),60.},
    };
    for(const auto& item:cases) {
        const auto result=ContrastInk(item.surface,item.lightness,255,item.ink);
        const double surface[]{double(GetRValue(item.surface)),double(GetGValue(item.surface)),double(GetBValue(item.surface))};
        const double ink[]{double(GetRValue(item.ink)),double(GetGValue(item.ink)),double(GetBValue(item.ink))};
        const auto at=[&](double alpha) {
            double blended[3];
            for(int i=0;i<3;++i) blended[i]=std::floor(surface[i]+(ink[i]-surface[i])*alpha);
            return contrast(blended,surface);
        };
        Regression::Scope scope("surface="+std::to_string(item.surface)+" ink="+std::to_string(item.ink));
        Check(result.rgb==item.ink,"the ink's color changed");
        Check(at(result.alpha)>=item.lightness-.5,"the ink is too faint for its contrast");
        Check(at(result.alpha-3./255)<item.lightness,"the ink is more opaque than its contrast needs");
    }
    std::cout<<"PASS: contrast inks are measured with all three color channels\n";
}

// Explorer's view keeps the mod's item menu after its popup returns. When
// Windows 11's menu never reports its dismissal, the end of the tab (as unload
// ends it) has the view let go of it: otherwise unload waits for the object
// until Explorer restarts. A menu the view released already needs no cleanup.
static void TestHeldItemMenuReleasedWithTab(const std::wstring& fixture) {
    using namespace SubmissionAudit;
    NativeReturnFixture::Fonts();
    const auto root=MakeTree(fixture,L"held-item-menu");
    // The view's part (CDefView::_DoContextMenuPopup and its cleanup).
    static IUnknown* held; static void* holder; static unsigned cleanups; static DWORD thread;
    const auto popup=std::exchange(g_defViewPopupOriginal,+[](void* self,IUnknown* menu,UINT,POINT,int) -> HRESULT {
        if(held) held->Release();
        held=menu; held->AddRef(); holder=self; return S_OK; });
    const auto cleanup=std::exchange(g_defViewCleanupMenu,+[](void* self) {
        ++cleanups; thread=GetCurrentThreadId();
        if(self==holder && held) std::exchange(held,nullptr)->Release(); });
    struct Restore { decltype(popup) show; decltype(cleanup) clean;
        ~Restore() { g_defViewPopupOriginal=show; g_defViewCleanupMenu=clean; } } restore{popup,cleanup};
    const unsigned before=g_callbackObjects.load();
    for(const bool dismissed:{true,false}) {
        held=nullptr; cleanups=0; thread=0;
        {
            FocusFixture::Session focus(nullptr,nullptr);
            OptionEffects::LiveExplorer tab(root);
            auto& s=*tab.state;
            const unsigned opened=g_callbackObjects.load();
            ComPtr<IShellFolder> parent; PITEMID_CHILD raw=nullptr;
            Check(SUCCEEDED(s.folderView->GetFolder(IID_PPV_ARGS(&parent))) &&
                SUCCEEDED(parent->ParseDisplayName(nullptr,nullptr,const_cast<PWSTR>(L"beta"),nullptr,reinterpret_cast<PIDLIST_RELATIVE*>(&raw),nullptr)),
                "PRECONDITION: the folder's item");
            const HRESULT selected=s.folderView->SelectAndPositionItems(1,const_cast<PCUITEMID_CHILD*>(&raw),nullptr,SVSI_SELECT|SVSI_DESELECTOTHERS);
            CoTaskMemFree(raw);
            Check(SUCCEEDED(selected),"PRECONDITION: Explorer's view did not take the selection");
            ComPtr<IShellView> view; ComPtr<IContextMenu> menu;
            Check(SUCCEEDED(s.folderView.As(&view)) && SUCCEEDED(view->GetItemObject(SVGIO_SELECTION,IID_PPV_ARGS(&menu))),
                "PRECONDITION: Explorer's menu for the folder");
            Check(SUCCEEDED(DefViewPopupHook(view.Get(),menu.Get(),0,{},0)) && held,"PRECONDITION: the menu was not shown");
            Check(g_callbackObjects.load()==opened+1,"PRECONDITION: the view does not hold the mod's menu");
            if(dismissed) std::exchange(held,nullptr)->Release(); // As the view's own cleanup.
            DestroyWindow(tab.overlay); // The tab's end, as unload does it.
        }
        const bool left=held!=nullptr;
        if(left) std::exchange(held,nullptr)->Release();
        Check(!left,"the tab's end left the view holding the mod's item menu (unload waits for it without end)");
        Check(cleanups==(dismissed ? 0u : 1u),"the view's cleanup did not run exactly when it held the menu");
        Check(dismissed || thread==GetCurrentThreadId(),"the view's cleanup ran off its own thread");
        Check(g_callbackObjects.load()==before,"the tab's end left a callback object");
    }
    std::cout<<"PASS: a tab's end has Explorer's view release the mod's item menu\n";
}
