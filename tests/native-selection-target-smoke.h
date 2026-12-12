// File commands and drags take the items the list shows selected, never
// another set Explorer's view still holds. Private fixture files, Explorer's
// real view (ProviderSelectionFixture), the real key route
// (HandleNativeFileKey) and Shift+Delete's real confirmation, accepted by its
// owner. Files only the mod's own rescan lists stand in for a share or mount
// that sends no change report (issue 56).
namespace NativeSelectionTarget {
inline void MakeFile(const std::wstring& path) {
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,CREATE_NEW,0,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"selection target fixture file"); CloseHandle(file);
}
inline bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES; }
// The mod rescans; Explorer's view is not pumped, so it keeps its old items.
inline void RescanModOnly(ViewState& state) {
    QueueDirectoryRefresh(state,true);
    auto result=WaitForComplete(*state.background,state.directoryToken);
    PublishDirectoryResult(*state.background,std::move(result));
    ReceiveDirectoryResults(state);
    StopRowTransition(state);
}
inline void Pump(ViewState& state) {
    for(MSG m{}; PeekMessageW(&m,nullptr,0,0,PM_REMOVE);) {
        if(m.hwnd==state.hwnd && m.message>=WM_APP) OverlayProc(m.hwnd,m.message,m.wParam,m.lParam);
        else { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    ReceiveDirectoryResults(state);
}
inline std::vector<std::wstring> DropPaths(IDataObject* objects) {
    std::vector<std::wstring> paths;
    FORMATETC format{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if (!objects || FAILED(objects->GetData(&format,&medium))) return paths;
    const auto drop=static_cast<HDROP>(GlobalLock(medium.hGlobal));
    for (UINT i=0,count=DragQueryFileW(drop,0xFFFFFFFF,nullptr,0); i<count; ++i) {
        wchar_t path[MAX_PATH]{};
        DragQueryFileW(drop,i,path,MAX_PATH);
        paths.push_back(path);
    }
    GlobalUnlock(medium.hGlobal); ReleaseStgMedium(&medium);
    return paths;
}
} // namespace NativeSelectionTarget

// Explorer's view holds A; the user clicks B, which only the mod lists. Until
// Explorer's view lists and selects B, Shift+Delete and a drag must take B,
// never A.
static void TestUnlistedSelectionTarget(const std::wstring& fixture) {
    using namespace NativeSelectionTarget;
    const auto root=JoinPath(fixture,L"unlisted-selection-target");
    std::filesystem::create_directory(root);
    const auto shown=JoinPath(root,L"listed.txt");
    MakeFile(shown);
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    host.Navigate(root,1);
    ComPtr<IShellView> shellView;
    Check(SUCCEEDED(state.folderView.As(&shellView)) && SUCCEEDED(shellView->GetWindow(&state.nativeHwnd)),"native view window");
    Check(AttachShellSelectionEvents(state,nullptr) && state.selectionEventCookie,"Explorer's view events");
    const int listed=GpuRowForNativePath(state,shown);
    Check(listed>=0,"PRECONDITION: the listed file");
    SelectWithModifiers(state,listed,false,false);
    int nativeSelected=-1;
    state.folderView->ItemCount(SVGIO_SELECTION,&nativeSelected);
    Check(nativeSelected==1 && !state.nativeSelectionLagging,"PRECONDITION: Explorer's view selects the listed file");
    const auto unlisted=JoinPath(root,L"remote.txt");
    MakeFile(unlisted);
    RescanModOnly(state);
    const int row=GpuRowForNativePath(state,unlisted);
    int nativeItems=-1;
    state.folderView->ItemCount(SVGIO_ALLVIEW,&nativeItems);
    Check(row>=0 && nativeItems==1,"PRECONDITION: only the mod lists the new file");
    SelectWithModifiers(state,row,false,false);
    AwaitSelectionIdentities(state); // Explorer's view does not hold it: its Shell ID is looked up first.
    Check(state.nativeSelectionLagging && state.selectedFlags[size_t(row)],
        "PRECONDITION: Explorer's view does not hold the clicked file yet");
    {
        Regression::Scope scope("Shift+Delete");
        Check(MillerShownSelection::ShiftDelete(state,host.frame),"Shift+Delete was not handled");
        Check(Exists(shown),"Shift+Delete removed the item Explorer's view still held, not the clicked one");
        Check(!Exists(unlisted),"Shift+Delete did not remove the clicked item");
    }
    {
        // With Explorer's list focused the key reaches the mod from that
        // window; left unhandled, Explorer's view would run it on its own
        // selection (the listed file).
        Regression::Scope scope("Shift+Delete from Explorer's list");
        const auto next=JoinPath(root,L"remote-list.txt");
        MakeFile(next);
        RescanModOnly(state);
        const int clicked=GpuRowForNativePath(state,next);
        Check(clicked>=0,"PRECONDITION: the third new file");
        SelectWithModifiers(state,clicked,false,false);
    AwaitSelectionIdentities(state); // Explorer's view does not hold it: its Shell ID is looked up first.
        Check(state.nativeSelectionLagging,"PRECONDITION: Explorer's view does not hold the third file yet");
        ModifierFixture::Session modifiers;
        modifiers.keys[VK_SHIFT]=0x80;
        // The production binding of Explorer's view window to the list.
        BindNativeViewInput(state.nativeHwnd,state.hwnd);
        struct Unbind { HWND native,overlay; ~Unbind() {UnbindNativeViewInput(native,overlay);} } unbind{state.nativeHwnd,state.hwnd};
        MillerShownSelection::AcceptShellDialog dialog(host.frame,state.hwnd);
        MSG msg{state.nativeHwnd,WM_KEYDOWN,VK_DELETE,1}; msg.time=GetTickCount()+1;
        Check(IsNativeFileKey(msg),"PRECONDITION: Shift+Delete is a file key");
        Check(HandleNativeFileKey(msg),"Shift+Delete was left to Explorer's view, which holds another item");
        Check(Exists(shown) && !Exists(next),"Shift+Delete from Explorer's list did not remove only the clicked item");
    }
    {
        Regression::Scope scope("drag");
        const auto dragged=JoinPath(root,L"remote-drag.txt");
        MakeFile(dragged);
        RescanModOnly(state);
        const int next=GpuRowForNativePath(state,dragged);
        Check(next>=0,"PRECONDITION: the second new file");
        SelectWithModifiers(state,next,false,false);
    AwaitSelectionIdentities(state); // Explorer's view does not hold it: its Shell ID is looked up first.
        Check(state.nativeSelectionLagging,"PRECONDITION: Explorer's view does not hold the second file yet");
        int count=0;
        const auto objects=ShellDragObjects(state,count);
        const auto paths=DropPaths(objects.Get());
        Check(count==1 && paths.size()==1 && !_wcsicmp(paths[0].c_str(),dragged.c_str()),
            "the drag carries another item than the clicked one");
    }
    std::cout<<"PASS: an unconfirmed selection's commands and drags take the shown items\n";
}

// A Delete queued while a large selection is prepared never runs on what is
// left of it after an item could not be confirmed in Explorer's view.
static void TestQueuedCommandReducedSelection(const std::wstring& fixture) {
    using namespace NativeSelectionTarget;
    const auto root=JoinPath(fixture,L"queued-command-reduced");
    std::filesystem::create_directory(root);
    constexpr int listed=int(kMaxDirectNativeSelectionItems)+1;
    for (int i=0;i<listed;++i) {
        wchar_t name[32]; swprintf_s(name,L"f%03d.txt",i);
        MakeFile(JoinPath(root,name));
    }
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    host.Navigate(root,listed);
    ComPtr<IShellView> shellView;
    Check(SUCCEEDED(state.folderView.As(&shellView)) && SUCCEEDED(shellView->GetWindow(&state.nativeHwnd)),"native view window");
    const auto unlisted=JoinPath(root,L"z-remote.txt");
    MakeFile(unlisted);
    RescanModOnly(state);
    Check(state.rootTotal==listed+1,"PRECONDITION: only the mod lists the new file");
    SelectWithModifiers(state,0,false,false);
    Pump(state);
    SelectWithModifiers(state,state.total-1,false,true);
    Check(state.pendingNativeSelection!=0,"PRECONDITION: the large selection is being prepared");
    Check(MillerShownSelection::ShiftDelete(state,host.frame) && !state.deferredSelectionKeys.empty(),
        "PRECONDITION: Shift+Delete waits for the preparation");
    {
        // A replayed Delete shows its confirmation: accepted, so a wrong
        // replay deletes and is seen, instead of waiting on the dialog.
        MillerShownSelection::AcceptShellDialog dialog(host.frame,state.hwnd);
        Check(Eventually([&] { Pump(state); return !state.pendingNativeSelection; },30000),"the preparation did not finish");
        Pump(state);
    }
    int remaining=0;
    for (int i=0;i<listed;++i) {
        wchar_t name[32]; swprintf_s(name,L"f%03d.txt",i);
        remaining+=Exists(JoinPath(root,name));
    }
    if (remaining!=listed) std::cout<<"REDUCED deleted "<<(listed-remaining)<<" of "<<listed<<std::endl;
    Check(remaining==listed && Exists(unlisted),"a queued Delete ran on the reduced selection");
    std::cout<<"PASS: a queued command is dropped when its selection loses an item\n";
}

// Explorer's view changes its own selection (its SelectItem, as Explorer does
// after a paste or a new item); its change notice is handled and the import
// is still queued when Shift+Delete arrives. The key must not run on the
// item the list has not shown; once shown, a fresh press deletes it.
static void TestExternalSelectionChangeTarget(const std::wstring& fixture) {
    using namespace NativeSelectionTarget;
    const auto root=JoinPath(fixture,L"external-selection-target");
    std::filesystem::create_directory(root);
    const auto first=JoinPath(root,L"a.txt"), second=JoinPath(root,L"b.txt");
    MakeFile(first); MakeFile(second);
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    host.Navigate(root,2);
    ComPtr<IShellView> shellView;
    Check(SUCCEEDED(state.folderView.As(&shellView)) && SUCCEEDED(shellView->GetWindow(&state.nativeHwnd)),"native view window");
    Check(AttachShellSelectionEvents(state,nullptr) && state.selectionEventCookie,"Explorer's view events");
    const int shownRow=GpuRowForNativePath(state,first), otherRow=GpuRowForNativePath(state,second);
    Check(shownRow>=0 && otherRow>=0,"PRECONDITION: both files listed");
    SelectWithModifiers(state,shownRow,false,false);
    Pump(state);
    int nativeSelected=-1;
    state.folderView->ItemCount(SVGIO_SELECTION,&nativeSelected);
    Check(state.selectedFlags[size_t(shownRow)] && nativeSelected==1,"PRECONDITION: the list and Explorer's view select a.txt");
    Check(SUCCEEDED(state.folderView->SelectItem(otherRow,SVSI_SELECT|SVSI_DESELECTOTHERS|SVSI_FOCUSED)),
        "Explorer's view selection change");
    // Explorer's view raises its change notice from its own posted work.
    // Dispatch that and the notice; the list's import it queues waits.
    Check(Eventually([&] {
        for(MSG m{}; PeekMessageW(&m,nullptr,0,0,PM_REMOVE);) {
            if(m.hwnd==state.hwnd && m.message==kMsgShellSelectionEvent) OverlayProc(m.hwnd,m.message,m.wParam,m.lParam);
            else if(m.hwnd==state.hwnd && m.message>=WM_APP) { PostMessageW(m.hwnd,m.message,m.wParam,m.lParam); break; }
            else { TranslateMessage(&m); DispatchMessageW(&m); }
        }
        return state.nativeSelectionDirty;
    },30000),"Explorer's view sent no selection change notice");
    Check(state.nativeSelectionDirty && state.selectedFlags[size_t(shownRow)],
        "PRECONDITION: the change is noticed and not yet shown");
    {
        // From Explorer's focused list (production binding of its window):
        // left unhandled, Explorer's view would delete b.txt.
        BindNativeViewInput(state.nativeHwnd,state.hwnd);
        struct Unbind { HWND native,overlay; ~Unbind() {UnbindNativeViewInput(native,overlay);} } unbind{state.nativeHwnd,state.hwnd};
        ModifierFixture::Session modifiers;
        modifiers.keys[VK_SHIFT]=0x80;
        MillerShownSelection::AcceptShellDialog dialog(host.frame,state.hwnd);
        MSG msg{state.nativeHwnd,WM_KEYDOWN,VK_DELETE,1}; msg.time=GetTickCount()+1;
        Check(HandleNativeFileKey(msg),"Shift+Delete was left to Explorer's view before the list showed its selection");
        Check(Exists(first) && Exists(second),"Shift+Delete ran on a selection the list had not shown");
    }
    {
        Regression::Scope scope("drag");
        int count=0;
        Check(!ShellDragObjects(state,count),"a drag took a selection the list had not shown");
    }
    // The import completes on its own lane (no command pending).
    Check(Eventually([&] { Pump(state); return !state.nativeSelectionDirty && !state.pendingNativeSelection &&
        !state.nativeSelectionImportPending; },30000),"the selection import did not finish");
    Check(state.selectedFlags[size_t(GpuRowForNativePath(state,second))],"the list does not show Explorer's new selection");
    Check(MillerShownSelection::ShiftDelete(state,host.frame) && Exists(first) && !Exists(second),
        "a fresh Shift+Delete did not delete the shown selection");
    std::cout<<"PASS: a selection change not yet shown takes no command\n";
}

// The menu key (Shift+F10, Apps) after Ctrl+arrow moved the caret to an
// unselected row (audit 1.1.40 #2): as in Explorer's list, the menu is the
// selection's and the selection is kept; with nothing selected it is the
// folder's, and nothing is selected for it.
static void TestKeyboardMenuKeepsSelection(const std::wstring& fixture) {
    using namespace NativeSelectionTarget;
    const auto root=JoinPath(fixture,L"keyboard-menu-selection");
    std::filesystem::create_directory(root);
    const std::wstring names[]{L"a.txt",L"b.txt",L"c.txt"};
    for(const auto& name:names) MakeFile(JoinPath(root,name));
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    host.Navigate(root,3);
    int rows[3]{};
    for(int i=0;i<3;++i) { rows[i]=GpuRowForNativePath(state,JoinPath(root,names[i])); Check(rows[i]>=0,"PRECONDITION: the files are listed"); }
    std::sort(std::begin(rows),std::end(rows));
    SelectWithModifiers(state,rows[0],false,false);
    SelectWithModifiers(state,rows[1],true,false);
    Pump(state);
    {
        // Ctrl+Down: the caret moves on, the selection stays.
        ModifierFixture::Session modifiers;
        modifiers.keys[VK_CONTROL]=0x80;
        OverlayProc(state.hwnd,WM_KEYDOWN,VK_DOWN,1);
    }
    Pump(state);
    const auto selection=[&] { return std::to_string(int(state.selectedFlags[size_t(rows[0])]))+
        std::to_string(int(state.selectedFlags[size_t(rows[1])]))+std::to_string(int(state.selectedFlags[size_t(rows[2])])); };
    Check(state.selected==rows[2] && selection()=="110","PRECONDITION: Ctrl+Down left the caret on the unselected row");
    int nativeDuring=-1; std::string shownDuring;
    {
        Regression::Scope scope("selection");
        MenuFixture::Session menu(state.hwnd);
        MenuFixture::during=[&] { state.folderView->ItemCount(SVGIO_SELECTION,&nativeDuring); shownDuring=selection(); };
        OverlayProc(state.hwnd,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(state.hwnd),LPARAM(-1));
        Pump(state);
        if(shownDuring!="110" || nativeDuring!=2 || selection()!="110")
            std::cout<<"CASE during="<<shownDuring<<" native="<<nativeDuring<<" after="<<selection()<<" calls="<<MenuFixture::calls<<std::endl;
        Check(MenuFixture::calls==1,"the menu key raised no menu");
        Check(shownDuring=="110" && nativeDuring==2,"the menu key's menu was not the selection's");
        Check(selection()=="110","the menu key replaced the selection");
    }
    {
        Regression::Scope scope("nothing selected");
        ClearSelectionForFolderMenu(state);
        Pump(state);
        state.selected=rows[2];
        Check(selection()=="000","PRECONDITION: nothing selected");
        MenuFixture::Session menu(state.hwnd);
        MenuFixture::during=[&] { state.folderView->ItemCount(SVGIO_SELECTION,&nativeDuring); shownDuring=selection(); };
        OverlayProc(state.hwnd,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(state.hwnd),LPARAM(-1));
        Pump(state);
        Check(MenuFixture::calls==1,"the menu key raised no menu");
        Check(shownDuring=="000" && nativeDuring==0 && selection()=="000","the menu key selected a row for the folder's menu");
    }
    std::cout<<"PASS: the menu key opens the selection's menu and keeps the selection\n";
}

// Ctrl+A while one side has not listed a replacement yet (audit 1.1.40 #19):
// the list shows a.txt and c.txt, Explorer's view still a.txt and b.txt
// (same count). Explorer selects all of its items; the list must not take
// that as "all of mine": c.txt is not selected, and Shift+Delete cannot then
// delete b.txt while the list shows c.txt selected.
namespace NativeSelectionTarget {
inline IFolderView2* selectAllView=nullptr;
inline int WINAPI SelectAllAccelerator(HWND,HACCEL,LPMSG msg) {
    // Explorer's own accelerator: its view selects every item it lists.
    if(!selectAllView || msg->message!=WM_KEYDOWN || msg->wParam!='A') return 0;
    int count=0; selectAllView->ItemCount(SVGIO_ALLVIEW,&count);
    for(int i=0;i<count;++i) selectAllView->SelectItem(i,SVSI_SELECT);
    return 1;
}
}
static void TestSelectAllSameCountReplacement(const std::wstring& fixture) {
    using namespace NativeSelectionTarget;
    const auto root=JoinPath(fixture,L"select-all-same-count");
    std::filesystem::create_directory(root);
    const auto a=JoinPath(root,L"a.txt"), b=JoinPath(root,L"b.txt"), c=JoinPath(root,L"c.txt");
    MakeFile(a); MakeFile(b);
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.nativeHwnd);
    host.Navigate(root,2);
    ComPtr<IShellView> shellView;
    Check(SUCCEEDED(state.folderView.As(&shellView)) && SUCCEEDED(shellView->GetWindow(&state.nativeHwnd)),"native view window");
    // b.txt is replaced by c.txt; only the list has looked again.
    std::filesystem::remove(b); MakeFile(c);
    RescanModOnly(state);
    Check(GpuRowForNativePath(state,c)>=0 && GpuRowForNativePath(state,b)<0 && state.rootTotal==2,
        "PRECONDITION: the list shows a.txt and c.txt");
    int nativeAll=0; state.folderView->ItemCount(SVGIO_ALLVIEW,&nativeAll);
    Check(nativeAll==2,"PRECONDITION: Explorer's view still lists two items");
    BindNativeViewInput(state.nativeHwnd,state.hwnd);
    selectAllView=state.folderView.Get();
    const auto previous=std::exchange(g_translateAcceleratorOriginal,&SelectAllAccelerator);
    struct Restore { HWND native,overlay; decltype(g_translateAcceleratorOriginal) accelerator;
        ~Restore() { UnbindNativeViewInput(native,overlay); g_translateAcceleratorOriginal=accelerator; selectAllView=nullptr; } }
        restore{state.nativeHwnd,state.hwnd,previous};
    {
        ModifierFixture::Session modifiers;
        modifiers.keys[VK_CONTROL]=0x80;
        MSG msg{state.nativeHwnd,WM_KEYDOWN,'A',1};
        TranslateAcceleratorInput(host.frame,nullptr,&msg);
    }
    int nativeSelected=0; state.folderView->ItemCount(SVGIO_SELECTION,&nativeSelected);
    Check(nativeSelected==2,"PRECONDITION: Explorer's view did not select all");
    // The mod's own posted work and its selection lane only: Explorer's view
    // keeps its old listing (its change notices wait).
    Check(Eventually([&] {
        for(MSG m{}; PeekMessageW(&m,state.hwnd,WM_APP,0xBFFF,PM_REMOVE);) OverlayProc(m.hwnd,m.message,m.wParam,m.lParam);
        // Until the import is decided: an item the list lacks (b.txt) makes it
        // list the folder again first, and only then is the import judged.
        return !state.pendingNativeSelection && !state.nativeSelectionCaptureJob &&
            !state.nativeSelectionImportPending && !state.nativeSelectionAwaitingRefresh && !state.directoryPending;
    },30000),"the select-all did not settle");
    const int cRow=GpuRowForNativePath(state,c);
    const bool cTaken=cRow>=0 && state.selectedFlags[size_t(cRow)] && !state.nativeSelectionUnsafe;
    if(cTaken) std::cout<<"CASE c.txt taken as selected: verified="<<(state.verifiedSelectionToken==state.token)<<std::endl;
    Check(!cTaken,"Ctrl+A took a file Explorer's view does not hold as selected");
    std::cout<<"PASS: Ctrl+A with a same-count replacement does not claim the list's other file\n";
}
