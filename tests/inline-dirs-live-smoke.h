// Expandable folders against a genuine private ExplorerBrowser and the real
// Shell: native selection mirroring, Shell menus and data objects for
// selections that span folders, deletion, outside changes inside expanded
// folders, drops and spring-loaded folders, Back/Up restoration, the native
// view hand-off, the guide tooltip, and stress from rapid or careless use.
// Every file lives under the private fixture; nothing reaches the user's
// clipboard, desktop input, Recycle Bin or Explorer windows.
// A detached selection's Shell IDs resolve on the tab's identity lane: asks
// for them and pumps this thread as Explorer's loop does (the Shell may call
// into this apartment meanwhile) until the lane's answer is installed.
inline void AwaitSelectionIdentities(ViewState& s) {
    {
        // Miller: the focused column's selection, as the bridge answers. Explorer's
        // own confirmed selection has nothing to resolve (its view answers).
        ShownSelection shown(s);
        if (shown.Bridged() || NativeSelectionUnconfirmed(s)) InlineIdentitiesSettled(s);
    }
    // Also a lookup an action already asked for (a drag or menu in any column).
    // The lane's result is taken as published (its notification may have been
    // consumed by a loop that ran meanwhile), then what waited for it runs.
    while (s.inlineSelectionCache.pending) {
        ReceiveInlineIdentities(s);
        if (!s.inlineSelectionCache.pending) break;
        MSG message{};
        if (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.hwnd == s.hwnd && message.message == kMsgInlineIdentities) ReceiveInlineIdentities(s);
            else { TranslateMessage(&message); DispatchMessageW(&message); }
        } else MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    }
}
namespace InlineLive {
using InlineDirs::MakeFile;
using InlineDirs::MakeFolder;

struct Live {
    ProviderSelectionFixture::Browser host{true};
    ViewState& state=host.state;
    std::wstring root;
    InlineDirs::OptionScope option{true};
    bool keepMotion=false; // Settle ends the rows' motion, unless the test follows it.
    std::function<bool(const std::wstring&)> shared; // InlineDirs::TreeSettled.
    Live(const std::wstring& folder,int rows) : root(folder) {
        if(!g_writeFactory)
            Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(g_writeFactory.ReleaseAndGetAddressOf()))),"live inline fonts");
        host.Navigate(root,rows);
        ApplyViewLayout(state,{FVM_DETAILS,16},false); UpdateMetrics(state); UpdateColumns(state);
        Check(EnsureTarget(state),"live inline target");
        Check(InlineTreeActive(state),"inline folders unavailable in the live Details view");
    }
    // The production overlay's own continuations reach OverlayProc, exactly
    // as they would on the overlay window; everything else is dispatched.
    // trees=false leaves expanded-folder results to the caller
    // (ReceiveInlineTreeResults), which then observes each one in order.
    // each: called after every message, for outcomes that a later message in
    // the same drain would replace (a re-list publishing over a wrong row).
    void Pump(bool trees=true,const std::function<void()>& each={}) {
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {
            if(!trees && message.hwnd==state.hwnd && message.message==kMsgInlineTreeReady) continue;
            if(!trees && message.hwnd!=state.hwnd && message.message==kMsgInlineTreeReady && State(message.hwnd)) {
                // Another view's tree results: delivered, not left to the caller.
                OverlayProc(message.hwnd,message.message,message.wParam,message.lParam);
                continue;
            }
            // Any view of this thread: a test with two views pumps both, and
            // a continuation taken off the queue here is the only delivery
            // its view gets (a dropped flush latches its watch forever).
            const bool view=message.hwnd==state.hwnd || (message.hwnd && State(message.hwnd));
            const bool owned=view && (message.message==kMsgPreparedSelection ||
                message.message==kMsgFlushDirectoryChanges || message.message==kMsgNativeCatalog ||
                message.message==kMsgInlineTreeReady || message.message==kMsgAdoptNativeSelectAll ||
                message.message==kMsgInlineTreeReopen || message.message==kMsgInlineSelectionNotice ||
                message.message==kMsgReleaseShellNotify || message.message==kMsgDirectoryReady ||
                message.message==kMsgInlineSelectionRename || message.message==kMsgPaletteReady ||
                message.message==kMsgInlineIdentities || message.message==kMsgViewToggle ||
                message.message==kMsgTreeFoldersChanged || message.message==kMsgFilesystemChanged ||
                (message.message==WM_TIMER && message.wParam==kInlineTreeBusyTimerId));
            if(owned) OverlayProc(message.hwnd,message.message,message.wParam,message.lParam);
            else { TranslateMessage(&message); DispatchMessageW(&message); }
            if(each) each();
        }
    }
    // The mod's own completion state: the open folder and every expanded
    // folder listed in their final order (InlineDirs::TreeSettled).
    bool Idle() {
        // The folders' change watches are in place too, and nothing they saw waits.
        {
            ExclusiveSrwLock lock(state.background->directoryLock);
            const auto& work=*state.background;
            if(work.treeWatchReady!=work.treeWatchWanted || work.treeChangesQueued || !work.treeChanges.Empty()) return false;
        }
        if(state.dirChange!=INVALID_HANDLE_VALUE && WaitForSingleObject(state.dirChange,0)==WAIT_OBJECT_0) return false;
        return InlineDirs::TreeSettled(state,shared) && state.loaded && !state.directoryPending &&
            // A change of the open folder is held on purpose while a rename field is open.
            (!state.watchedChangePending || state.rename.editor) &&
            (!state.watchToken || state.watchReceivedToken==state.watchToken);
    }
    void Settle(const char* what,const std::function<void()>& each={}) {
        const bool idle=Eventually([&] { Pump(true,each); ReceiveDirectoryResults(state); ReceiveInlineTreeResults(state); return Idle(); },30000);
        if(!idle) {
            // What the mod was still waiting for: its queues, then each node.
            size_t jobs=0,sorts=0,results=0;
            {
                ExclusiveSrwLock lock(state.background->directoryLock);
                jobs=state.background->treeJobs.size(); sorts=state.background->treeSortJobs.size();
                results=state.background->treeResults.size();
            }
            std::cout<<"SETTLE loaded="<<state.loaded<<" directoryPending="<<state.directoryPending
                <<" watchedChange="<<state.watchedChangePending<<" flushQueued="<<state.directoryFlushQueued<<" watch="<<state.watchReceivedToken<<"/"<<state.watchToken
                <<" treeJobs="<<jobs<<" sortJobs="<<sorts<<" results="<<results
                <<" revealPending="<<state.inlineTreeSortRevealPending<<std::endl;
            for(const auto& node:state.inlineTree)
                if(!node.loaded || node.received!=node.request || node.orderPending)
                    std::wcout<<L"  node "<<node.path<<L" loaded="<<node.loaded<<L" received="<<node.received
                        <<L"/"<<node.request<<L" orderPending="<<node.orderPending<<std::endl;
        }
        Check(idle,what);
        if(!keepMotion) StopRowTransition(state);
    }
    // After real changes on disk: waits until the mod has answered them all.
    // The system completes a folder watch before the change itself returns, so
    // once the watch lane has been around again (it answers what it saw before
    // it answers a wake) nothing is still unseen. No report is sent, and no
    // listing is asked for: a change the mod misses stays missed.
    // each: called after every message (Pump).
    void Changed(const std::function<void()>& each={}) {
        auto& work=*state.background;
        unsigned long long asked=0;
        {
            ExclusiveSrwLock lock(work.directoryLock);
            asked=++work.treeWatchWanted;
        }
        SetEvent(work.watch.wake);
        Check(Eventually([&] {
            Pump(true,each);
            ExclusiveSrwLock lock(work.directoryLock);
            return work.treeWatchReady>=asked;
        },30000),"the watch lane never answered");
        Settle("the changed folders did not list",each);
    }
    template<class Done> void Settled(Done done,const char* what) {
        Settle(what);
        Check(done(),what);
    }
    // Only for outcomes with no completion signal the mod can observe (none
    // in these tests); prefer Flush + Settled.
    template<class Done> void Until(Done done,const char* what) {
        Check(Eventually([&] { Pump(); ReceiveDirectoryResults(state); ReceiveInlineTreeResults(state); return done(); },30000),what);
        StopRowTransition(state);
    }
    std::wstring Path(const std::wstring& relative) const { return JoinPath(root,relative); }
    int Row(const std::wstring& relative) const {
        const auto path=Path(relative);
        for(size_t i=0;i<state.entries.size();++i)
            if(!_wcsicmp(state.entries[i].path.c_str(),path.c_str())) return int(i);
        return -1;
    }
    void Toggle(const std::wstring& relative) {
        const int row=Row(relative);
        if(row<0) {
            std::cout<<"LIVE rows for missing "<<std::string(relative.begin(),relative.end())<<":"<<std::endl;
            for(const auto& e:state.entries) std::cout<<"  "<<e.treeDepth<<" "<<std::string(e.path.begin(),e.path.end())<<std::endl;
        }
        Check(row>=0,"live inline row missing");
        ToggleInlineFolder(state,row);
    }
    void Open(const std::wstring& relative) {
        if(FindInlineTreeNode(state,Path(relative))) return;
        Toggle(relative);
        Settle("expanded folder did not list");
    }
    void SelectOnly(std::initializer_list<const wchar_t*> items) {
        bool first=true;
        for(const auto* item:items) {
            const int row=Row(item);
            Check(row>=0,"selection row missing");
            SelectWithModifiers(state,row,!first,false);
            first=false;
        }
    }
    // The model is internally consistent: unique rows, lookups and flags
    // sized to the presented rows, depth only under an expanded folder.
    void CheckConsistent(const char* what) {
        Regression::Scope scope(what);
        Check(state.total==int(state.entries.size()) && state.selectedFlags.size()==state.entries.size(),
            "presented rows, total and selection flags disagree");
        int roots=0;
        std::unordered_set<std::wstring> seen;
        for(size_t i=0;i<state.entries.size();++i) {
            const auto& e=state.entries[i];
            std::wstring lower=e.path; CharLowerBuffW(lower.data(),DWORD(lower.size()));
            Check(seen.insert(lower).second,"a row is presented twice");
            if(!e.treeDepth) { ++roots; continue; }
            Check(i>0,"a child row has no folder above it");
            const auto& above=state.entries[i-1];
            Check(e.treeDepth<=above.treeDepth+1,"a child skipped a level");
            const size_t slash=e.path.find_last_of(L'\\');
            const auto parent=e.path.substr(0,slash);
            Check(FindInlineTreeNode(state,parent)!=nullptr,"a child row has no expanded folder");
        }
        Check(roots==state.rootTotal,"rootTotal does not count the folder's own rows");
        if(state.selected>=0) Check(state.selected<state.total,"focus outside the rows");
    }
    // Explorer's own Ctrl+A accelerator reads the physical Ctrl key, which a
    // parallel test may not press. Select every item through the real native
    // view instead, then continue exactly as SelectAllKeyboardItems does.
    void NativeSelectAll() {
        BeginNativeSelectAll(state);
        int count=0;
        Check(SUCCEEDED(state.folderView->ItemCount(SVGIO_ALLVIEW,&count)),"native item count");
        for(int i=0;i<count;++i) Check(SUCCEEDED(state.folderView->SelectItem(i,SVSI_SELECT)),"native select");
        PostMessageW(state.hwnd,kMsgAdoptNativeSelectAll,reinterpret_cast<WPARAM>(state.nativeHwnd),
            static_cast<LPARAM>(state.token));
    }
    int NativeSelected() {
        int count=-1;
        return state.folderView && SUCCEEDED(state.folderView->ItemCount(SVGIO_SELECTION,&count)) ? count : -1;
    }
};

inline void Notify(LONG event,const std::wstring& path,const std::wstring& second={}) {
    SHChangeNotify(event,SHCNF_PATHW|SHCNF_FLUSH,path.c_str(),second.empty() ? nullptr : second.c_str());
}

inline std::vector<std::wstring> DropPaths(IDataObject* objects) {
    std::vector<std::wstring> paths;
    FORMATETC format{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if(FAILED(objects->GetData(&format,&medium))) return paths;
    const auto drop=static_cast<HDROP>(GlobalLock(medium.hGlobal));
    const UINT count=DragQueryFileW(drop,0xFFFFFFFF,nullptr,0);
    for(UINT i=0;i<count;++i) {
        std::wstring path(DragQueryFileW(drop,i,nullptr,0)+1,L'\0');
        path.resize(DragQueryFileW(drop,i,path.data(),UINT(path.size())));
        paths.push_back(path);
    }
    GlobalUnlock(medium.hGlobal); ReleaseStgMedium(&medium);
    return paths;
}

inline std::vector<std::wstring> MenuVerbs(IContextMenu* menu) {
    std::vector<std::wstring> verbs;
    HMENU popup=CreatePopupMenu();
    if(!popup) return verbs;
    if(SUCCEEDED(menu->QueryContextMenu(popup,0,1,0x7FFF,CMF_NORMAL))) {
        for(UINT id=1;id<0x7FFF;++id) {
            wchar_t verb[80]{};
            if(SUCCEEDED(menu->GetCommandString(id-1,GCS_VERBW,nullptr,reinterpret_cast<LPSTR>(verb),ARRAYSIZE(verb))) && *verb)
                verbs.push_back(verb);
            if(GetMenuState(popup,id,MF_BYCOMMAND)==UINT(-1) && id>256) break;
        }
    }
    DestroyMenu(popup);
    return verbs;
}
inline bool HasVerb(const std::vector<std::wstring>& verbs,const wchar_t* verb) {
    return std::any_of(verbs.begin(),verbs.end(),[&](const auto& v) {return !_wcsicmp(v.c_str(),verb);});
}

// root\alpha\{a.txt,b.txt,sub\{deep.txt}}, root\gamma\{c.txt,inner\{i.txt}},
// root\beta\ (empty), root\zeta.txt
inline std::wstring MakeTree(const std::wstring& fixture,const wchar_t* name) {
    const auto root=InlineDirs::MakeTree(fixture,name);
    const auto gamma=JoinPath(root,L"gamma");
    MakeFolder(gamma); MakeFile(JoinPath(gamma,L"c.txt"));
    MakeFolder(JoinPath(gamma,L"inner")); MakeFile(JoinPath(JoinPath(gamma,L"inner"),L"i.txt"));
    return root;
}

// What a user types in the rename box to give `item` the new name `leaf`.
// The box edits the Shell's editing name of the item, which leaves out the
// extension when this account hides known extensions (the Shell then keeps
// the extension on commit). Asked of the Shell for this item, never assumed.
inline std::wstring RenameText(const std::wstring& item,const std::wstring& leaf) {
    ComPtr<IShellItem> shell; PWSTR editing=nullptr;
    Check(SUCCEEDED(SHCreateItemFromParsingName(item.c_str(),nullptr,IID_PPV_ARGS(&shell))) &&
        SUCCEEDED(shell->GetDisplayName(SIGDN_PARENTRELATIVEEDITING,&editing)) && editing,
        "PRECONDITION: the Shell's editing name of the item");
    const bool extensionShown=!_wcsicmp(editing,PathFindFileNameW(item.c_str()));
    CoTaskMemFree(editing);
    if(extensionShown) return leaf;
    std::wstring stem=leaf;
    if(const auto dot=stem.find_last_of(L'.'); dot!=std::wstring::npos && dot) stem.resize(dot);
    return stem;
}

} // namespace InlineLive

// Children are GPU-only: the native view never receives a child, a child-only
// selection leaves it empty, collapsing makes the folder the current item
// without selecting it, and native Select All adopts the shown children too.
static void TestInlineDirsLiveNativeSelection(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-selection");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub"); live.Open(L"gamma");
    live.CheckConsistent("expanded");
    live.SelectOnly({L"alpha\\a.txt",L"zeta.txt",L"gamma\\c.txt"});
    SyncNativeSelection(s);
    live.Until([&] {return live.NativeSelected()==1;},"native view did not hold the open folder's own selected row");
    Check(InlineSelectionDetached(s),"a selection with children was not treated as spanning folders");
    live.SelectOnly({L"alpha\\sub\\deep.txt"});
    SyncNativeSelection(s);
    live.Until([&] {return live.NativeSelected()==0;},"a child-only selection leaked into the native view");
    // Collapsing the selected child's grandparent makes it the current item
    // (Dolphin): the hidden child leaves the selection; nothing is selected.
    live.Toggle(L"alpha"); live.Settle("collapse");
    Check(s.selected==live.Row(L"alpha") && s.anchor==s.selected && !s.selectedFlags[size_t(s.selected)] &&
        !s.selectedFlags.Count(0,s.selectedFlags.size()),"the collapsed folder did not become the unselected current item");
    Check(live.NativeSelected()==0,"the native view selected the collapsed folder");
    live.CheckConsistent("collapsed");
    // Native Select All (Explorer's own Ctrl+A) selects every shown row.
    live.Open(L"alpha");
    live.NativeSelectAll();
    live.Until([&] {return s.selectedFlags.Count(0,s.selectedFlags.size())==s.entries.size();},
        "native Select All did not select the shown children");
    live.Until([&] {return live.NativeSelected()==s.rootTotal;},"native Select All count differs from the folder's own rows");
    live.Settle("select all echo");
    Check(s.selectedFlags.Count(0,s.selectedFlags.size())==s.entries.size(),"the native Select All echo undid the shown children");
    std::cout<<"PASS: live native selection holds only the folder's own rows; child selections stay GPU-only; "
        "collapse makes the folder current without selecting it; Select All includes shown children\n";
}

// The Shell objects behind a selection that includes children: one folder's
// own menu when all items share it, the desktop's default menu for items
// from several folders, and a data object carrying exactly those files.
static void TestInlineDirsLiveShellObjects(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-objects");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"gamma"); live.Open(L"gamma\\inner");
    for(const auto& selection:std::vector<std::vector<const wchar_t*>>{
            {L"alpha\\a.txt",L"alpha\\b.txt"},
            {L"alpha\\a.txt",L"gamma\\inner\\i.txt",L"zeta.txt"},
            {L"alpha\\sub",L"gamma\\c.txt"}}) {
        std::string label; for(const auto* item:selection) { label+=std::string(item,item+wcslen(item))+" "; }
        Regression::Scope scope("selection "+label);
        bool first=true;
        for(const auto* item:selection) { SelectWithModifiers(s,live.Row(item),!first,false); first=false; }
        ComPtr<IContextMenu> menu;
        AwaitSelectionIdentities(s);
        Check(InlineSelectionMenu(s,menu),"no Shell menu for the selection");
        const auto verbs=MenuVerbs(menu.Get());
        for(const auto* verb:{L"delete",L"copy",L"cut",L"properties"})
            Check(HasVerb(verbs,verb),"the selection's menu lacks a standard file command");
        int count=0;
        AwaitSelectionIdentities(s);
        const auto objects=InlineSelectionDataObject(s,&count);
        Check(objects && count==int(selection.size()),"no data object for the selection");
        auto paths=DropPaths(objects.Get());
        std::vector<std::wstring> expected;
        for(const auto* item:selection) expected.push_back(live.Path(item));
        const auto lower=[](std::vector<std::wstring> v) {
            for(auto& p:v) CharLowerBuffW(p.data(),DWORD(p.size()));
            std::sort(v.begin(),v.end()); return v;
        };
        Check(lower(paths)==lower(expected),"the data object does not carry exactly the selected files");
    }
    std::cout<<"PASS: shared-folder and cross-folder selections get full Shell menus and exact data objects\n";
}

// The items in the user's Recycle Bin that came from inside a private fixture
// (by their original location), optionally removed from the bin for good.
// Never touches anything recycled from elsewhere. Returns how many matched.
// System.Recycle.DeletedFrom (FMTID_Displaced, PID_DISPLACED_FROM); this
// toolchain's propkey.h does not declare it.
inline constexpr PROPERTYKEY kRecycleDeletedFrom{{0x9B174B33,0x40FF,0x11D2,{0xA2,0x7E,0x00,0xC0,0x4F,0xC3,0x08,0x71}},2};
static size_t RecycledFixtureItems(const std::wstring& root,bool purge) {
    PIDLIST_ABSOLUTE raw=nullptr;
    if(root.empty() || FAILED(SHGetKnownFolderIDList(FOLDERID_RecycleBinFolder,0,nullptr,&raw))) return 0;
    OwnedPidl bin(raw);
    ComPtr<IShellFolder> desktop; ComPtr<IShellFolder2> folder; ComPtr<IEnumIDList> items;
    if(FAILED(SHGetDesktopFolder(&desktop)) || FAILED(desktop->BindToObject(bin.get(),nullptr,IID_PPV_ARGS(&folder))) ||
        FAILED(folder->EnumObjects(nullptr,SHCONTF_FOLDERS|SHCONTF_NONFOLDERS|SHCONTF_INCLUDEHIDDEN|SHCONTF_INCLUDESUPERHIDDEN,&items)) ||
        !items) return 0;
    const auto inside=[&](const wchar_t* from) {
        const size_t length=wcslen(from);
        return length>=root.size() && !_wcsnicmp(from,root.c_str(),root.size()) &&
            (length==root.size() || from[root.size()]==L'\\');
    };
    std::vector<PITEMID_CHILD> own;
    for(PITEMID_CHILD child=nullptr;items->Next(1,&child,nullptr)==S_OK;child=nullptr) {
        VARIANT from; VariantInit(&from);
        const bool mine=SUCCEEDED(folder->GetDetailsEx(child,&kRecycleDeletedFrom,&from)) &&
            from.vt==VT_BSTR && from.bstrVal && inside(from.bstrVal);
        VariantClear(&from);
        if(mine) own.push_back(child); else CoTaskMemFree(child);
    }
    if(purge && !own.empty()) {
        // A file operation on just these bin entries: FOF_NO_UI never shows
        // the bin's "permanently delete" confirmation (its menu verb does,
        // even with CMIC_MASK_FLAG_NO_UI).
        ComPtr<IShellItemArray> entries; ComPtr<IFileOperation> operation;
        if(SUCCEEDED(SHCreateShellItemArray(bin.get(),nullptr,UINT(own.size()),
                const_cast<PCUITEMID_CHILD_ARRAY>(own.data()),&entries)) &&
            SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) && SUCCEEDED(operation->DeleteItems(entries.Get())))
            operation->PerformOperations();
    }
    for(auto child:own) CoTaskMemFree(child);
    return own.size();
}

// Deleting a selection that spans folders, including a whole expanded folder
// with an expanded folder inside it, removes exactly those files and their
// rows, and leaves no orphan tree state behind.
static void TestInlineDirsLiveDelete(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-delete");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub"); live.Open(L"gamma"); live.Open(L"gamma\\inner");
    live.SelectOnly({L"alpha\\a.txt",L"alpha\\sub\\deep.txt",L"gamma",L"zeta.txt"});
    // The Shell's delete verb recycles: it reads the physical Shift key, not
    // CMIC_MASK_SHIFT_DOWN. Remove exactly these private fixture items from
    // the bin afterwards, whatever the outcome.
    Regression::Claim(Regression::RecycleBin,"the Shell's delete verb recycles the fixture items");
    // Also on a failure path; never throws from the destructor.
    struct Purge { std::wstring root; ~Purge() { try { RecycledFixtureItems(root,true); } catch(...) {} } } purge{root};
    AwaitSelectionIdentities(s);
    Check(InvokeInlineSelectionCommand(s,"delete",CMIC_MASK_FLAG_NO_UI),"Shell delete was not invoked");
    Check(Eventually([&] {live.Pump(); return !std::filesystem::exists(live.Path(L"alpha\\a.txt")) &&
        !std::filesystem::exists(live.Path(L"alpha\\sub\\deep.txt")) && !std::filesystem::exists(live.Path(L"gamma")) &&
        !std::filesystem::exists(live.Path(L"zeta.txt"));},30000),"the selected files were not deleted");
    Check(std::filesystem::exists(live.Path(L"alpha\\b.txt")),"an unselected file was deleted");
    live.Until([&] {return live.Row(L"alpha\\a.txt")<0 && live.Row(L"alpha\\sub\\deep.txt")<0 &&
        live.Row(L"gamma")<0 && live.Row(L"gamma\\c.txt")<0 && live.Row(L"zeta.txt")<0 && live.Idle();},
        "deleted items kept their rows");
    Check(!FindInlineTreeNode(s,live.Path(L"gamma")) && !FindInlineTreeNode(s,live.Path(L"gamma\\inner")),
        "a deleted expanded folder left its tree state behind");
    Check(live.Row(L"alpha\\b.txt")>=0 && FindInlineTreeNode(s,live.Path(L"alpha\\sub")),"surviving expanded folders collapsed");
    live.CheckConsistent("after delete");
    // The four selected items (one a folder) went to the bin, and leave it again.
    Check(RecycledFixtureItems(root,false)==4,"the deleted items were not recycled as Explorer's Delete does");
    RecycledFixtureItems(root,true);
    Check(RecycledFixtureItems(root,false)==0,"the test's recycled items were left in the user's Recycle Bin");
    std::cout<<"PASS: deleting a cross-folder selection removes exactly those files, their rows and their tree state\n";
}

// Changes made by other programs inside expanded folders: created, deleted
// and renamed children, and expanded folders renamed or removed from under
// the view, including bursts.
static void TestInlineDirsLiveOutsideChanges(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-outside");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub"); live.Open(L"gamma"); live.Open(L"gamma\\inner");
    // A burst of creations in a nested folder.
    for(int i=0;i<20;++i) {
        const auto path=live.Path(L"alpha\\sub\\new"+std::to_wstring(i)+L".txt");
        MakeFile(path);
    }
    live.Changed();
    live.Settled([&] {return live.Row(L"alpha\\sub\\new19.txt")>=0 && live.Row(L"alpha\\sub\\new0.txt")>=0;},
        "files created inside an expanded folder did not appear");
    live.CheckConsistent("after creations");
    // Delete and rename children.
    Check(DeleteFileW(live.Path(L"alpha\\b.txt").c_str()),"outside delete");
    Check(MoveFileW(live.Path(L"gamma\\c.txt").c_str(),live.Path(L"gamma\\renamed.txt").c_str()),"outside rename");
    live.Changed();
    live.Settled([&] {return live.Row(L"alpha\\b.txt")<0 && live.Row(L"gamma\\c.txt")<0 &&
        live.Row(L"gamma\\renamed.txt")>=0;},"outside deletes/renames inside expanded folders were missed");
    // Rename an expanded folder: it stays expanded under its new name.
    Check(MoveFileW(live.Path(L"alpha\\sub").c_str(),live.Path(L"alpha\\moved").c_str()),"rename expanded folder");
    live.Changed();
    live.Settled([&] {return live.Row(L"alpha\\sub")<0 && live.Row(L"alpha\\moved")>=0 &&
        live.Row(L"alpha\\sub\\deep.txt")<0 && live.Row(L"alpha\\moved\\deep.txt")>=0;},"a renamed expanded folder kept its old rows or collapsed");
    Check(!FindInlineTreeNode(s,live.Path(L"alpha\\sub")),"a renamed expanded folder kept stale tree state");
    // Remove an expanded folder tree from under the view.
    std::filesystem::remove_all(live.Path(L"gamma"));
    live.Changed();
    live.Settled([&] {return live.Row(L"gamma")<0 && live.Row(L"gamma\\inner\\i.txt")<0;},
        "a removed expanded folder kept its rows");
    Check(!FindInlineTreeNode(s,live.Path(L"gamma\\inner")),"a removed folder's expanded child kept tree state");
    live.CheckConsistent("after outside changes");
    std::cout<<"PASS: outside creations, deletions and renames inside expanded folders, and removal of expanded folders, "
        "keep the tree current\n";
}

// Dropping onto a child folder stores the file in that folder; holding a drag
// over a closed folder opens it (spring-loaded) so a deeper folder becomes a
// target; rows that move during the drag never retarget the drop.
static void TestInlineDirsLiveDrop(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-drop");
    const auto outside=JoinPath(fixture,L"live-drop-source");
    MakeFolder(outside);
    const auto payload=JoinPath(outside,L"payload.txt");
    MakeFile(payload);
    Live live(root,4);
    auto& s=live.state;
    InitializeShellDragDrop(s);
    Check(s.shellDropBridge!=nullptr,"drop target unavailable");
    live.Open(L"alpha");
    ComPtr<IShellItem> item;
    Check(SUCCEEDED(SHCreateItemFromParsingName(payload.c_str(),nullptr,IID_PPV_ARGS(&item))),"payload item");
    ComPtr<IDataObject> objects;
    Check(SUCCEEDED(item->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&objects))),"payload data object");
    const auto over=[&](const std::wstring& relative) {
        const int row=live.Row(relative);
        Check(row>=0,"drop row missing");
        const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
        POINT point{LONG((item.text.left+item.text.right)*.5f),LONG((item.text.top+item.text.bottom)*.5f)};
        if(s.rtlLayout) point.x=LONG(s.paintWidth)-point.x;
        ClientToScreen(s.hwnd,&point);
        return POINTL{point.x,point.y};
    };
    auto& target=*s.shellDropBridge.Get();
    // Spring-loading: hold over the closed "gamma" until it opens.
    DWORD effect=DROPEFFECT_COPY;
    Check(SUCCEEDED(target.DragEnter(objects.Get(),0,over(L"gamma"),&effect)),"drag enter");
    live.Until([&] {
        DWORD hold=DROPEFFECT_COPY;
        target.DragOver(0,over(L"gamma"),&hold);
        return FindInlineTreeNode(s,live.Path(L"gamma"))!=nullptr && live.Idle();
    },"holding a drag over a closed folder did not open it");
    // A deeper folder that only exists in the opened listing takes the drop.
    effect=DROPEFFECT_COPY;
    target.DragOver(0,over(L"gamma\\inner"),&effect);
    effect=DROPEFFECT_COPY;
    Check(SUCCEEDED(target.Drop(objects.Get(),0,over(L"gamma\\inner"),&effect)),"drop");
    Check(Eventually([&] {live.Pump(); return std::filesystem::exists(live.Path(L"gamma\\inner\\payload.txt"));},30000),
        "dropping on a child folder did not store the file there");
    Check(!std::filesystem::exists(live.Path(L"payload.txt")) && !std::filesystem::exists(live.Path(L"gamma\\payload.txt")),
        "the drop landed in the wrong folder");
    // A drop onto a child file goes to that file's folder.
    effect=DROPEFFECT_COPY;
    Check(SUCCEEDED(target.DragEnter(objects.Get(),0,over(L"alpha\\a.txt"),&effect)),"second drag enter");
    effect=DROPEFFECT_COPY;
    Check(SUCCEEDED(target.Drop(objects.Get(),0,over(L"alpha\\a.txt"),&effect)),"drop on child file");
    Check(Eventually([&] {live.Pump(); return std::filesystem::exists(live.Path(L"alpha\\payload.txt"));},30000),
        "dropping on a child file did not store the file in its folder");
    Check(std::filesystem::exists(payload),"a copy removed its source");
    live.Settle("drop settle");
    live.CheckConsistent("after drops");
    std::cout<<"PASS: drops onto child folders and child files land in their own folders; holding a drag opens a folder\n";
}

// A drop over an inline file goes to the file's folder only when the file
// takes no drops (the Shell answers E_NOTIMPL, as for a plain text file). An
// item whose drop handler fails to start (a corrupt shortcut: the Shell's
// shortcut handler answers E_FAIL) refuses the drop instead of sending it to
// the folder (audit 1.1.40 #25). Judged by the effect the bridge reports.
static void TestInlineDirsLiveFailedItemDropRefused(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-drop-failed");
    {
        std::ofstream corrupt(std::filesystem::path(JoinPath(root,L"alpha\\broken.lnk")),std::ios::binary);
        corrupt<<"not a shortcut";
    }
    const auto outside=JoinPath(fixture,L"live-drop-failed-source");
    MakeFolder(outside);
    const auto payload=JoinPath(outside,L"payload.txt");
    MakeFile(payload);
    Live live(root,4);
    auto& s=live.state;
    InitializeShellDragDrop(s);
    Check(s.shellDropBridge!=nullptr,"PRECONDITION: drop target unavailable");
    live.Open(L"alpha");
    Check(live.Row(L"alpha\\broken.lnk")>=0 && live.Row(L"alpha\\a.txt")>=0,"PRECONDITION: alpha's files are not listed");
    ComPtr<IShellItem> item;
    Check(SUCCEEDED(SHCreateItemFromParsingName(payload.c_str(),nullptr,IID_PPV_ARGS(&item))),"PRECONDITION: payload item");
    ComPtr<IDataObject> objects;
    Check(SUCCEEDED(item->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&objects))),"PRECONDITION: payload data object");
    const auto over=[&](const std::wstring& relative) {
        const int row=live.Row(relative);
        const auto shown=LayoutItem(s,LayoutRowVisual(s,row,1.f));
        POINT point{LONG((shown.text.left+shown.text.right)*.5f),LONG((shown.text.top+shown.text.bottom)*.5f)};
        if(s.rtlLayout) point.x=LONG(s.paintWidth)-point.x;
        ClientToScreen(s.hwnd,&point);
        return POINTL{point.x,point.y};
    };
    auto& target=*s.shellDropBridge.Get();
    const auto effectOver=[&](const wchar_t* relative) {
        DWORD effect=DROPEFFECT_COPY;
        Check(SUCCEEDED(target.DragEnter(objects.Get(),0,over(relative),&effect)),"drag enter");
        effect=DROPEFFECT_COPY;
        target.DragOver(0,over(relative),&effect);
        target.DragLeave();
        return effect;
    };
    Check(effectOver(L"alpha\\a.txt")!=DROPEFFECT_NONE,"PRECONDITION: a plain file no longer passes the drop to its folder");
    const DWORD broken=effectOver(L"alpha\\broken.lnk");
    if(broken!=DROPEFFECT_NONE) std::cout<<"CASE effect over the corrupt shortcut="<<broken<<std::endl;
    Check(broken==DROPEFFECT_NONE,"a drop over an item whose handler failed was offered to its folder");
    std::cout<<"PASS: a drop over an item whose handler failed is refused, not sent to its folder\n";
}

// Back/Up into a folder left with expanded folders reopens them and selects
// the folder the user came from, at once from the cache; repeated
// round trips, collapsing everything and turning the option off all hold.
static void TestInlineDirsLiveReturn(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-return");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub");
    for(int trip=0;trip<4;++trip) {
        Regression::Scope scope("round trip "+std::to_string(trip));
        live.host.returning=false;
        try { live.host.Navigate(live.Path(L"alpha\\sub"),1); }
        catch(...) {
            const auto narrow=[](const std::wstring& w){return std::string(w.begin(),w.end());};
            std::cout<<"RETURN folder="<<narrow(s.folderPath)<<" total="<<s.total<<" root="<<s.rootTotal
                <<" loaded="<<s.loaded<<" dir="<<s.directoryPending<<" watch="<<bool(s.directoryWatch)
                <<" changed="<<s.watchedChangePending<<" ns="<<s.namespaceCheckPending<<" tree="<<s.inlineTree.size()<<std::endl;
            for(const auto& e:s.entries) std::cout<<"  "<<e.treeDepth<<" "<<narrow(e.path)<<std::endl;
            throw;
        }
        Check(s.inlineTree.empty() && s.total==1,"the child folder inherited the parent's tree");
        live.host.returning=true;
        live.host.Navigate(root,4);
        live.host.returning=false;
        live.Settle("return listing");
        Check(FindInlineTreeNode(s,live.Path(L"alpha")) && FindInlineTreeNode(s,live.Path(L"alpha\\sub")),
            "expanded folders were not reopened on return");
        Check(s.selected==live.Row(L"alpha\\sub") && s.selectedFlags.Count(0,s.selectedFlags.size())==1,
            "the folder the user came from was not selected");
        live.CheckConsistent("after return");
    }
    // Collapsing everything is remembered too.
    live.Toggle(L"alpha"); live.Settle("collapse all");
    live.host.Navigate(live.Path(L"beta"),0);
    live.host.returning=true; live.host.Navigate(root,4); live.host.returning=false;
    live.Settle("return after collapse");
    Check(s.inlineTree.empty() && s.total==4,"collapsed folders reopened on return");
    // Turning the option off forgets expansion.
    live.Open(L"alpha");
    live.host.Navigate(live.Path(L"beta"),0);
    g_expandableFolders=false;
    SendMessageW(s.hwnd,WM_NULL,0,0);
    OverlayProc(s.hwnd,kMsgSettings,0,0);
    g_expandableFolders=true;
    live.host.Navigate(root,4);
    live.Settle("return after option off");
    Check(s.inlineTree.empty() && s.total==4,"expansion came back after the option was turned off");
    std::cout<<"PASS: Back/Up reopens expanded folders and selects the origin across round trips; collapse and "
        "the option switch are honored\n";
}

// Switching to the native view with items selected inside one expanded folder
// opens that folder natively and selects them; mixed origins stay put.
static void TestInlineDirsLiveNativeHandoff(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-handoff");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"gamma");
    // Mixed origins: no hand-off.
    live.SelectOnly({L"alpha\\a.txt",L"gamma\\c.txt"});
    AwaitSelectionIdentities(s);
    Check(!PrepareNativeInlineReveal(s) && !s.nativeRevealFolder,"a mixed-origin selection prepared a hand-off");
    live.SelectOnly({L"alpha\\a.txt",L"zeta.txt"});
    AwaitSelectionIdentities(s);
    Check(!PrepareNativeInlineReveal(s),"a selection with a root row prepared a hand-off");
    // One folder: hand off.
    live.SelectOnly({L"alpha\\a.txt",L"alpha\\b.txt"});
    AwaitSelectionIdentities(s);
    Check(PrepareNativeInlineReveal(s),"a single-folder child selection did not prepare a hand-off");
    s.visible=false; // As SetActive does when switching to the native view.
    live.host.sink->navigationComplete=false;
    BrowseNativeToInlineSelection(s);
    // The navigation signal handler applies the selection once the native
    // view shows the folder (retrying while it is still enumerating).
    Check(Eventually([&] {
        live.Pump();
        if(live.host.sink->navigationComplete) ApplyNativeInlineReveal(s);
        return !s.nativeRevealFolder;
    },30000),"the native view never showed the hand-off selection");
    ComPtr<IShellView> view; ComPtr<IFolderView2> folderView;
    Check(SUCCEEDED(live.host.browser->GetCurrentView(IID_PPV_ARGS(&view))) && SUCCEEDED(view.As(&folderView)),"native view");
    std::wstring location; ComPtr<IShellFolder> folder;
    Check(GetFolderPath(folderView.Get(),location,folder) && !_wcsicmp(location.c_str(),live.Path(L"alpha").c_str()),
        "the native view did not open the items' folder");
    ComPtr<IShellItemArray> selected;
    DWORD count=0;
    Check(SUCCEEDED(folderView->GetSelection(FALSE,&selected)) && selected && SUCCEEDED(selected->GetCount(&count)) && count==2,
        "the native view did not select the handed-off items");
    s.visible=true;
    std::cout<<"PASS: native-view hand-off opens the single shared folder and selects the items; mixed origins stay\n";
}

// The guide tooltip names the guide's folder relative to the open folder,
// with the leading path muted; moving off the guide or collapsing hides it.
static void TestInlineDirsLiveGuideTip(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-tip");
    Live live(root,4);
    auto& s=live.state;
    RegisterItemTipClass(OverlayModuleInstance());
    live.Open(L"alpha"); live.Open(L"alpha\\sub");
    s.clickPolicy.itemTips=true; s.pointerInside=true; s.pointingDevice=PointingDevice::Mouse;
    const int row=live.Row(L"alpha\\sub\\deep.txt");
    const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
    const float level=InlineTreeLevelWidth(s);
    const float base=item.icon.left-3*level;
    const auto guide=[&](int ancestor) {
        const float x=InlineTreeChevronCenter(s,base+(ancestor+1)*level);
        return POINT{LONG(s.rtlLayout ? s.paintWidth-x : x),LONG((item.cell.top+item.cell.bottom)*.5f)};
    };
    s.hovered=row;
    const POINT inner=guide(1);
    Check(InlineTreeBranchAt(s,inner)==live.Row(L"alpha\\sub"),"the inner guide does not belong to sub");
    HandlePointerHover(s,inner,0);
    Check(s.itemTip.item.ends_with(live.Path(L"alpha\\sub")),"no tooltip for the guide");
    Check(s.itemTip.name==L"alpha\\sub" && s.itemTip.mutedPrefix==6,"the guide tooltip is not the relative path with a muted prefix");
    // The outer guide names a first-level folder with nothing muted.
    UpdateInlineTreeBranchHover(s,guide(0));
    HandlePointerHover(s,guide(0),0);
    Check(s.itemTip.name==L"alpha" && s.itemTip.mutedPrefix==0,"the first-level guide tooltip");
    // Collapsing the folder under the tooltip hides it.
    live.Toggle(L"alpha"); live.Settle("collapse under tip");
    Check(s.itemTip.item.empty(),"the guide tooltip outlived its rows");
    HideItemTip(s); s.itemTip.Release();
    std::cout<<"PASS: guide tooltips show the relative folder path with a muted prefix and hide with their rows\n";
}

// Careless and power use: hammering a toggle while a large folder lists,
// refreshing in the middle, deep nesting, Ctrl+A then collapse, and toggling
// a folder whose listing was cancelled. The tree must end consistent.
static void TestInlineDirsLiveStress(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-stress");
    const auto big=JoinPath(root,L"big");
    MakeFolder(big);
    constexpr int kBig=1500;
    for(int i=0;i<kBig;++i) {
        wchar_t name[32]; swprintf_s(name,L"f%05d.txt",i);
        MakeFile(JoinPath(big,name));
    }
    std::wstring chain=JoinPath(root,L"deep");
    MakeFolder(chain);
    constexpr int kDepth=24;
    for(int i=0;i<kDepth;++i) { chain=JoinPath(chain,L"d"+std::to_wstring(i)); MakeFolder(chain); }
    MakeFile(JoinPath(chain,L"bottom.txt"));
    Live live(root,6);
    auto& s=live.state;
    // 31 toggles without waiting, with a refresh of the open folder midway.
    for(int i=0;i<31;++i) {
        live.Toggle(L"big");
        if(i==15) QueueDirectoryRefresh(s,true);
        if(i%5==0) live.Pump();
    }
    live.Settle("hammered toggle");
    Check(FindInlineTreeNode(s,big)!=nullptr,"an odd number of toggles did not leave the folder open");
    const int first=live.Row(L"big")+1;
    Check(s.total==6+kBig,"the large folder's rows are missing or duplicated");
    for(int i=0;i<kBig;++i) {
        wchar_t name[32]; swprintf_s(name,L"f%05d.txt",i);
        Check(s.entries[size_t(first+i)].name==name,"the large folder's rows are out of order");
    }
    live.CheckConsistent("after hammering");
    // Ctrl+A, then collapse: children leave the selection, the rest stays.
    live.NativeSelectAll();
    live.Until([&] {return s.selectedFlags.Count(0,s.selectedFlags.size())==s.entries.size();},"select all");
    live.Toggle(L"big"); live.Settle("collapse after select all");
    Check(s.total==6 && s.selectedFlags.Count(0,s.selectedFlags.size())==6,"collapse broke the remaining selection");
    live.CheckConsistent("after select all and collapse");
    // Deep nesting, opened level by level with Right.
    Select(s,live.Row(L"deep"),true);
    std::wstring path=L"deep";
    for(int i=0;i<=kDepth;++i) {
        NavigateKeyboardSelection(s,VK_RIGHT,false,false); live.Settle("deep open");
        NavigateKeyboardSelection(s,VK_RIGHT,false,false);
    }
    Check(live.Row(chain.substr(root.size()+1)+L"\\bottom.txt")>=0,"the deepest file never appeared");
    Check(s.entries[size_t(live.Row(chain.substr(root.size()+1)+L"\\bottom.txt"))].treeDepth==kDepth+1,"deep row depth");
    live.CheckConsistent("deep");
    // Collapsing the top forgets every level.
    live.Toggle(L"deep"); live.Settle("collapse deep");
    Check(s.inlineTree.empty() && s.total==6,"collapsing the top level left descendants");
    // Expand and collapse before the listing arrives: the result is dropped.
    live.Toggle(L"big"); live.Toggle(L"big");
    live.Settle("cancelled listing");
    Check(s.total==6 && s.inlineTree.empty(),"a cancelled listing was grafted");
    std::cout<<"PASS: rapid toggles with a refresh, a 1500-item folder, 25 nested levels, select-all then collapse and "
        "cancelled listings leave a consistent tree\n";
}

// A folder expanded after the tab's background stopped (a worker failed:
// TabBackground::Stop, before its failure notice reaches the view): no lane
// can start, so no listing completes the request. The folder does not wait
// forever and the view stays on: the folder stays closed with no busy
// indicator and no turned chevron, so the next click tries again.
static void TestInlineDirsLiveWorkerStartFailure(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=JoinPath(fixture,L"worker-start-failure");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFolder(JoinPath(root,L"inner"));
    InlineDirs::MakeFile(JoinPath(JoinPath(root,L"inner"),L"a.txt"));
    Live live(root,1);
    auto& s=live.state;
    live.Settle("the folder did not settle");
    Check(s.visible && !s.suppressedNativeHosts.empty(),"PRECONDITION: the GPU view does not replace the native list");
    s.background->Stop(); // The tab's own failure path (a worker threw).
    live.Toggle(L"inner");
    const auto* node=FindInlineTreeNode(s,live.Path(L"inner"));
    const bool waiting=node && !node->loaded && (node->requestedQpc.QuadPart || node->spinnerQpc.QuadPart);
    const bool chevron=std::any_of(s.inlineTreeChevrons.begin(),s.inlineTreeChevrons.end(),
        [](const ViewState::InlineTreeChevron& c) { return c.expanded; });
    if(node || chevron || !s.visible)
        std::cout<<"CASE node="<<(node!=nullptr)<<" waiting="<<waiting<<" chevron="<<chevron
            <<" gpuVisible="<<s.visible<<" spinners="<<s.inlineTreeSpinners.size()<<std::endl;
    Check(!waiting,"an expanded folder waits for a listing that no lane can complete");
    Check(!node && !chevron && s.inlineTreeSpinners.empty(),"a folder that could not list stayed expanded");
    Check(s.visible && !s.suppressedNativeHosts.empty() && s.total==1,"a folder that could not list turned the view off");
    std::cout<<"PASS: a folder expanded when no lane can start stays closed, with the view on and no busy indicator\n";
}

// A rename inside a folder that is not expanded, while another folder is:
// the view shows neither name, so the Shell's report changes no row or
// expansion. The UI thread does no rename work for it (no disk check of the
// names, no row-rename record); the report is still received and handled.
static void TestInlineDirsLiveUnshownRename(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=JoinPath(fixture,L"unshown-rename");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFolder(JoinPath(root,L"open"));
    InlineDirs::MakeFile(JoinPath(JoinPath(root,L"open"),L"a.txt"));
    const auto deep=JoinPath(JoinPath(root,L"closed"),L"deep");
    InlineDirs::MakeFolder(JoinPath(root,L"closed"));
    InlineDirs::MakeFolder(deep);
    const auto before=JoinPath(deep,L"x.txt"), after=JoinPath(deep,L"y.txt");
    InlineDirs::MakeFile(before);
    Live live(root,2);
    auto& s=live.state;
    live.Open(L"open");
    std::vector<std::wstring> treeLog;
    SelectionLogFixture::Session logSession(treeLog);
    const wchar_t* previousPrefix=std::exchange(SelectionLogFixture::prefix,L"[GPU tree]");
    const bool previousPerf=g_perf.exchange(true);
    struct RestoreLog { const wchar_t* prefix; bool perf; ~RestoreLog() { SelectionLogFixture::prefix=prefix; g_perf=perf; } }
        restoreLog{previousPrefix,previousPerf};
    // Checked after every message: a rebuild clears the record.
    bool recorded=false;
    const auto observe=[&] {
        recorded=recorded || std::any_of(s.inlineRowRenames.begin(),s.inlineRowRenames.end(),
            [&](const auto& rename) { return !_wcsicmp(rename.from.c_str(),before.c_str()); });
    };
    Check(MoveFileW(before.c_str(),after.c_str()),"PRECONDITION: the file was not renamed on disk");
    live.Changed(observe);
    const bool gone=std::any_of(treeLog.begin(),treeLog.end(),[&](const std::wstring& line) {
        return line.find(L"rename late=")!=std::wstring::npos && line.find(before)!=std::wstring::npos; });
    if(recorded || gone) {
        std::cout<<"CASE recorded="<<recorded<<" gone="<<gone<<std::endl;
        for(const auto& line:treeLog) std::wcout<<L"  "<<line<<std::endl;
    }
    Check(!recorded && !gone,"a rename the view does not show was handled as a rename of a shown item");
    Check(live.Row(L"open")>=0 && FindInlineTreeNode(s,live.Path(L"open")),"the expanded folder changed");
    std::cout<<"PASS: a rename the view does not show does no rename work on the UI thread\n";
}

// Returning to the window lists the folder and its expanded folders again
// (RefreshView). Nothing changed on disk: the tree is not rebuilt, its rows
// keep their order and no motion starts (a 20,000-row tree froze the window
// for each folder and shuffled its rows through a provisional order).
static void TestInlineDirsLiveUnchangedRelist(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-unchanged-relist");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub");
    live.Settle("the expanded folders did not settle");
    StopRowTransition(s);
    const auto* alpha=FindInlineTreeNode(s,live.Path(L"alpha"));
    Check(alpha && alpha->loaded,"PRECONDITION: alpha is not listed");
    std::vector<std::wstring> before;
    for(const auto& e:s.entries) before.push_back(e.path);
    const auto* rows=s.entries.data();
    const auto request=alpha->request;
    RefreshView(s,L"window activation",false);
    live.Settle("the relist did not settle");
    Check(alpha->request!=request && alpha->received==alpha->request,"PRECONDITION: the return did not list alpha again");
    std::vector<std::wstring> after;
    for(const auto& e:s.entries) after.push_back(e.path);
    Check(after==before,"an unchanged relist changed the rows' order");
    Check(!s.rowTransitionActive,"an unchanged relist started row motion");
    Check(s.entries.data()==rows,"an unchanged relist rebuilt the tree's rows");
    std::cout<<"PASS: an unchanged relist on return keeps the tree as it is\n";
}

// With expanded folders, the presentation lane draws rows far from the
// viewport (a fast drag) from the names model each capture carries. That model
// holds every presented row, the expanded folders' rows included, in order;
// without it those rows drew blank.
static void TestInlineDirsLivePresentationNames(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"live-presentation-names");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub");
    live.Settle("the expanded folders did not settle");
    Check(s.total>s.rootTotal,"PRECONDITION: no expanded rows are presented");
    const auto check=[&](const char* stage) {
        Regression::Scope scope(stage);
        const auto model=CapturePresentationModel(s);
        Check(model && model->directory,"the presentation model carries no names for the tree's rows");
        Check(model->directory->size()==size_t(s.total),"the names model does not hold every presented row");
        for(int i=0;i<s.total;++i) {
            const auto& drawn=(*model->directory)[size_t(i)];
            Check(drawn.path==s.entries[size_t(i)].path && drawn.name==s.entries[size_t(i)].name &&
                drawn.treeDepth==s.entries[size_t(i)].treeDepth,"a row of the names model is not the presented row");
        }
    };
    check("after expanding");
    RefreshView(s,L"window activation",false); // The open folder's own listing publishes too.
    live.Settle("the relist did not settle");
    check("after a relist");
    std::cout<<"PASS: the presentation lane gets every tree row's name\n";
}
