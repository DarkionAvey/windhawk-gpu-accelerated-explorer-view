// Outcomes from the 1.1.28 release audit, against a real ExplorerBrowser and
// the real Shell: selections Explorer's readers receive when part of them
// cannot resolve, a queued rename across a navigation, the hidden-items
// policy in expanded folders, a renamed expanded archive, double-click
// pairing on expanded rows and the New menu wrapper's lifetime. Private
// fixture only; hooks are not installed, their bodies are exercised.

// A selection with items of expanded folders, one of which no longer
// resolves (deleted, its folder not listed again yet): Explorer's readers
// are refused rather than handed the view's own rows (a smaller set a
// command would act on); the count is the rows shown.
static void TestInlineBridgeRefusesPartialSelection(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"audit-partial-selection");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha");
    BindNativeViewInput(s.nativeHwnd,s.hwnd);
    struct Unbind { HWND native,overlay; ~Unbind() { UnbindNativeViewInput(native,overlay); } } unbind{s.nativeHwnd,s.hwnd};
    live.SelectOnly({L"zeta.txt",L"alpha\\a.txt"});
    Check(InlineSelectionViewOwner(s.folderView.Get(),nullptr)==&s,"PRECONDITION: the bridge does not own the selection");
    // Gone from disk; its row stays until the folder lists again (no pump).
    Check(DeleteFileW(live.Path(L"alpha\\a.txt").c_str()),"PRECONDITION: delete the selected child");
    // The hooks answer whatever the bridge reports unless it is E_NOINTERFACE
    // (an interface it does not provide): a failure here is a refusal there.
    // Their bodies cannot run in this process (its callers are this module).
    AwaitSelectionIdentities(s);
    Check(!InlineSelectionItemArray(s),"a selection with an unresolved item was answered (with a smaller set)");
    for(const IID* riid:{&IID_IShellItemArray,&IID_IObjectArray,&IID_IDataObject,&IID_IContextMenu}) {
        ComPtr<IUnknown> object;
        const HRESULT hr=InlineSelectionViewObject(s,*riid,reinterpret_cast<void**>(object.GetAddressOf()));
        Check(FAILED(hr) && hr!=E_NOINTERFACE && !object,
            "the bridge left an unresolved selection to the view's own answer (a smaller set)");
    }
    std::cout<<"PASS: a selection with an unresolved item is refused, never narrowed to the view's own rows\n";
}

// Explorer's Rename for the selection is queued so its call unwinds. A
// navigation before it is delivered cancels it: the next folder's selection
// (also one with expanded items) is not renamed.
static void TestInlineRenameQueuedAcrossNavigation(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"audit-rename-navigation");
    Live live(root,4);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    live.Open(L"alpha");
    BindNativeViewInput(s.nativeHwnd,s.hwnd);
    struct Unbind { HWND native,overlay; ~Unbind() { UnbindNativeViewInput(native,overlay); } } unbind{s.nativeHwnd,s.hwnd};
    const auto take=[&](MSG& message) {
        return PeekMessageW(&message,s.hwnd,kMsgInlineSelectionRename,kMsgInlineSelectionRename,PM_REMOVE)!=FALSE;
    };
    live.SelectOnly({L"alpha\\a.txt",L"zeta.txt"});
    Check(BridgeInlineRename(s.folderView.Get(),SVSI_EDIT,nullptr),"PRECONDITION: Explorer's Rename was not taken");
    MSG queued{};
    Check(take(queued),"PRECONDITION: the rename was not queued");
    // The next folder, with a selection that includes an expanded folder's item.
    live.host.Navigate(JoinPath(root,L"gamma"),2);
    live.root=JoinPath(root,L"gamma");
    live.Settle("the next folder did not list");
    // The new folder's native view, bound as on attachment.
    UnbindNativeViewInput(unbind.native,s.hwnd);
    unbind.native=s.nativeHwnd;
    BindNativeViewInput(s.nativeHwnd,s.hwnd);
    live.Open(L"inner");
    live.SelectOnly({L"inner\\i.txt",L"c.txt"});
    Check(InlineSelectionDetached(s),"PRECONDITION: the next folder's selection includes an expanded folder's item");
    OverlayProc(s.hwnd,queued.message,queued.wParam,queued.lParam);
    Check(!s.rename.editor,"a rename queued in the previous folder renamed the next folder's selection");
    // The same request made in this folder is delivered.
    Check(BridgeInlineRename(s.folderView.Get(),SVSI_EDIT,nullptr),"PRECONDITION: Explorer's Rename was not taken");
    MSG fresh{};
    Check(take(fresh),"PRECONDITION: the rename was not queued");
    OverlayProc(s.hwnd,fresh.message,fresh.wParam,fresh.lParam);
    Check(s.rename.editor!=nullptr,"a rename queued in this folder did not start");
    CancelRename(s);
    std::cout<<"PASS: a queued Rename is cancelled by a navigation and delivered in its own folder\n";
}

// Turning hidden items on lists expanded folders again under the new policy,
// as it lists the open folder (Shell settings substituted per thread).
static void TestInlineVisibilityRelistsChildren(const std::wstring& fixture) {
    using namespace InlineLive;
    StyleFixture::Session style;
    StyleFixture::showHidden=false;
    const auto root=MakeTree(fixture,L"audit-visibility");
    const auto hidden=JoinPath(JoinPath(root,L"alpha"),L"hidden.txt");
    MakeFile(hidden);
    Check(SetFileAttributesW(hidden.c_str(),FILE_ATTRIBUTE_HIDDEN),"PRECONDITION: hide the fixture file");
    Live live(root,4);
    auto& s=live.state;
    s.visibility=ReadShellVisibilityPolicy();
    live.Open(L"alpha");
    Check(live.Row(L"alpha\\hidden.txt")<0,"PRECONDITION: a hidden item is listed while hidden items are off");
    StyleFixture::showHidden=true;
    ReconcileShellVisibility(s);
    live.Settled([&] { return live.Row(L"alpha\\hidden.txt")>=0; },
        "turning hidden items on did not list the hidden item of an expanded folder");
    StyleFixture::showHidden=false;
    ReconcileShellVisibility(s);
    live.Settled([&] { return live.Row(L"alpha\\hidden.txt")<0; },
        "turning hidden items off left the hidden item of an expanded folder listed");
    std::cout<<"PASS: the hidden-items setting lists expanded folders again under the new policy\n";
}

// An expanded archive renamed in its rename box lists its contents under the
// new name (its Shell identity names the old file).
static void TestInlineRenamedArchiveRelists(const std::wstring& fixture) {
    using namespace InlineNamespace;
    const auto root=MakeTree(fixture,L"audit-archive-rename");
    WriteZip(JoinPath(root,L"pack.zip"),{{"one.txt","1"},{"two.txt","22"}});
    Live live(root,-1);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    Expand(live,ArchiveRow(live,L"pack.zip"),"the archive did not list");
    live.SelectOnly({L"pack.zip"});
    BeginRename(s,live.Row(L"pack.zip"));
    Check(s.rename.editor!=nullptr,"PRECONDITION: no rename editor for the archive");
    Check(SetWindowTextW(s.rename.editor,RenameText(JoinPath(root,L"pack.zip"),L"packed.zip").c_str()),"PRECONDITION: rename text");
    const unsigned hints=live.host.shellHints;
    FinishRename(s,true);
    const auto renamed=JoinPath(root,L"packed.zip");
    Check(GetFileAttributesW(renamed.c_str())!=INVALID_FILE_ATTRIBUTES,"PRECONDITION: the archive was not renamed");
    // The rename's own report (SHCNF_FLUSH), not a refresh of the open folder,
    // which leaves Explorer's view a directory handle (docs/probes/shell/new-item-directory-handle.md).
    SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
    Check(Eventually([&] {live.Pump(); return live.host.shellHints>hints;},30000),"the Shell's rename report never arrived");
    live.Settle("the renamed archive did not list");
    const auto* node=FindInlineTreeNode(s,renamed);
    Check(node && node->loaded && node->error==ERROR_SUCCESS,"the renamed archive did not list under its new name");
    const int row=live.Row(L"packed.zip");
    Check(row>=0 && Sorted(ChildNames(s,row))==Sorted(ShellNames(Parse(renamed).get())),
        "the renamed archive does not list what the Shell lists for it");
    std::cout<<"PASS: a renamed expanded archive lists its contents under the new name\n";
}

// A double-click on an expanded folder's item opens only the item its first
// click was on: a second click landing on another item is a first press.
static void TestInlineDoubleClickPairsRows(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"audit-double-click");
    MakeFolder(JoinPath(JoinPath(root,L"alpha"),L"sub2"));
    ModifierFixture::Session modifiers;
    Live live(root,4);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    live.Open(L"alpha");
    const auto point=[&](const wchar_t* relative) {
        const int row=live.Row(relative);
        Check(row>=0,"PRECONDITION: the row is not listed");
        const auto at=LayoutItem(s,LayoutRowVisual(s,row,1.f));
        return ListToClient(s,POINT{LogicalX(s,LONG((at.text.left+at.text.right)*.5f)),LONG((at.text.top+at.text.bottom)*.5f)});
    };
    const POINT first=point(L"alpha\\sub"), second=point(L"alpha\\sub2");
    const std::wstring folder=s.folderPath;
    OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(first.x,first.y));
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(first.x,first.y));
    OverlayProc(s.hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON,MAKELPARAM(second.x,second.y));
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(second.x,second.y));
    live.Pump();
    Check(!_wcsicmp(s.folderPath.c_str(),folder.c_str()),"a double-click split across two items opened the second");
    Check(s.selected==live.Row(L"alpha\\sub2"),"the unpaired second click did not act as a first press");
    std::cout<<"PASS: a double-click on expanded rows opens only when both clicks are on the same item\n";
}

// The New menu wrapper Explorer can keep after the popup counts as a live
// callback object until its last release, so unload waits for it.
static void TestFolderNewMenuLifetime(const std::wstring& fixture) {
    const auto root=JoinPath(fixture,L"audit-new-menu");
    InlineDirs::MakeFolder(root);
    PIDLIST_ABSOLUTE raw=nullptr;
    Check(SUCCEEDED(SHParseDisplayName(root.c_str(),nullptr,&raw,0,nullptr)),"PRECONDITION: parse the fixture");
    OwnedPidl id(raw);
    ComPtr<IShellFolder> folder;
    Check(SUCCEEDED(SHBindToObject(nullptr,id.get(),nullptr,IID_PPV_ARGS(&folder))),"PRECONDITION: bind the fixture");
    ComPtr<IContextMenu> inner,added;
    Check(SUCCEEDED(folder->CreateViewObject(nullptr,IID_PPV_ARGS(&inner))) &&
        SUCCEEDED(folder->CreateViewObject(nullptr,IID_PPV_ARGS(&added))),"PRECONDITION: the folder's own menus");
    const unsigned before=g_callbackObjects.load();
    auto* menu=new FolderNewMenu(inner,added);
    Check(g_callbackObjects.load()==before+1,"the New menu wrapper is not counted as a live callback object");
    menu->Release();
    Check(g_callbackObjects.load()==before,"a released New menu wrapper is still counted");
    std::cout<<"PASS: the New menu wrapper holds unload until Explorer releases it\n";
}

// A new file renamed in its rename box, then opened at once with Enter before
// Explorer's view has handled the rename: Enter is delivered to Explorer's
// view, so the item it has selected at that moment must be the renamed file.
// It was still the old one: the click before renaming had verified the
// selection, so Open skipped syncing and Explorer opened
// "New Text document.txt", which no longer existed.
static void TestRenamedRowOpensNewName(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root=MakeTree(fixture,L"audit-renamed-open");
    MakeFile(JoinPath(root,L"New Text document.txt"));
    Live live(root,5);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    // What Explorer's Enter would open: its own selection after Open's sync.
    const auto nativeTarget=[&]() -> std::wstring {
        const bool verified=s.verifiedSelectionToken==s.token && s.verifiedSelectionDirectory==s.directoryToken &&
            s.verifiedSelectionFlags.SharesStorage(s.selectedFlags);
        if(!verified && !SyncNativeSelection(s)) {
            // Open then runs the default command on the rows' own Shell items.
            if(!s.nativeSelectionLagging) return L"(Open refuses)";
            std::vector<OwnedPidl> own; PWSTR path=nullptr; std::wstring result;
            AwaitSelectionIdentities(s);
            if(InlineSelectionPidls(s,own) && own.size()==1 && SUCCEEDED(SHGetNameFromIDList(own[0].get(),SIGDN_FILESYSPATH,&path)) && path)
                result=path;
            CoTaskMemFree(path);
            return result;
        }
        if(s.pendingNativeSelection) return L"(Open refuses)";
        ComPtr<IShellItemArray> items; ComPtr<IShellItem> item; PWSTR text=nullptr; std::wstring result;
        DWORD count=0;
        if(SUCCEEDED(s.folderView->Items(SVGIO_SELECTION,IID_PPV_ARGS(&items))) && items &&
           SUCCEEDED(items->GetCount(&count)) && count==1 && SUCCEEDED(items->GetItemAt(0,&item)) &&
           SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&text)) && text) result=text;
        CoTaskMemFree(text);
        return result;
    };
    const auto renameTo=[&](const wchar_t* from,const wchar_t* to) {
        Regression::Scope scope(Narrow(std::wstring(from)+L" -> "+to));
        const int row=live.Row(from);
        Check(row>=0,"PRECONDITION: the file is not listed");
        live.SelectOnly({from});
        Check(SyncNativeSelection(s) && !s.pendingNativeSelection,"PRECONDITION: the click did not select the file");
        Check(!_wcsicmp(nativeTarget().c_str(),live.Path(from).c_str()),"PRECONDITION: Explorer does not have the file selected");
        BeginRename(s,row);
        Check(s.rename.editor!=nullptr,"PRECONDITION: no rename editor");
        Check(SetWindowTextW(s.rename.editor,RenameText(live.Path(from),to).c_str()),"PRECONDITION: rename text");
        const unsigned hints=live.host.shellHints;
        FinishRename(s,true);
        Check(GetFileAttributesW(live.Path(to).c_str())!=INVALID_FILE_ATTRIBUTES,"PRECONDITION: the file was not renamed");
        // At once: no Shell report has been handled yet (nothing pumped).
        Check(live.Row(to)>=0,"the renamed row does not carry the new name");
        const auto target=nativeTarget();
        Check(!_wcsicmp(target.c_str(),live.Path(to).c_str()),
            "Enter would not open the renamed file (Explorer's view still focuses the old name)");
        // The rename's own report, delivered (SHCNF_FLUSH) and received here.
        // No refresh of the folder: Explorer's view would keep a directory
        // handle on it after closing (docs/probes/shell/new-item-directory-handle.md).
        SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
        Check(Eventually([&] {live.Pump(); return live.host.shellHints>hints;},30000),"the Shell's rename report never arrived");
        live.Settle("the folder did not settle after the rename");
        Check(!_wcsicmp(nativeTarget().c_str(),live.Path(to).c_str()),"Enter does not open the renamed file once Explorer caught up");
    };
    renameTo(L"New Text document.txt",L"notes.txt");
    renameTo(L"notes.txt",L"notes2.txt");
    std::cout<<"PASS: Enter right after a rename never opens the old name\n";
}
