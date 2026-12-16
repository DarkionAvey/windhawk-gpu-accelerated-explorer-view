// Actions asked while a cold inline selection's identities are still being
// resolved (the identity lane held by LateDrag::Hold) run when they arrive,
// in order and on the items they were asked for (audit 1.1.42 #1, #2, #3,
// #11). Private fixture folders; outcomes are judged on disk and in the
// native view, once, after the mod's own completion state.
namespace DeferredActions {
using namespace InlineLive;
inline void WriteText(const std::wstring& path,const char* text) {
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"deferred fixture file");
    DWORD written=0; WriteFile(file,text,DWORD(strlen(text)),&written,nullptr); CloseHandle(file);
}
inline std::string ReadText(const std::wstring& path) {
    std::ifstream in(std::filesystem::path(path),std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),{});
}
inline bool Press(ViewState& s,ModifierFixture::Session& modifiers,WPARAM key) {
    modifiers.keys[VK_CONTROL]=0x80;
    static DWORD time=GetTickCount();
    MSG msg{s.hwnd,WM_KEYDOWN,key,1}; msg.time=++time;
    const bool handled=IsNativeFileKey(msg) && HandleNativeFileKey(msg,&s);
    modifiers.keys[VK_CONTROL]=0;
    return handled;
}
}

// #1: Ctrl+C on a cold inline selection, then Ctrl+V before its identities
// arrive: the Paste pastes what that Copy put on the clipboard, not what the
// clipboard held before (emptied here). Uses the real clipboard (Serial).
static void TestInlineDirsLivePasteWaitsForCopy(const std::wstring& fixture) {
    using namespace DeferredActions;
    Regression::Claim(Regression::Clipboard,"the Shell's Copy and Paste commands");
    const HRESULT ole=OleInitialize(nullptr);
    Check(SUCCEEDED(ole),"OLE for the clipboard commands");
    struct Ole { ~Ole() { OleUninitialize(); } } oleScope;
    const auto root=MakeTree(fixture,L"live-paste-waits");
    ModifierFixture::Session modifiers;
    Live live(root,4);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    live.Open(L"alpha");
    const HMODULE user32=GetModuleHandleW(L"user32.dll");
    const auto realOpen=reinterpret_cast<BOOL(WINAPI*)(HWND)>(GetProcAddress(user32,"OpenClipboard"));
    const auto realClose=reinterpret_cast<BOOL(WINAPI*)()>(GetProcAddress(user32,"CloseClipboard"));
    Check(realOpen && realClose && SUCCEEDED(OleSetClipboard(nullptr)) && realOpen(nullptr) && EmptyClipboard() && realClose(),
        "PRECONDITION: empty the clipboard");
    // Failure diagnostics only: the real clipboard sequence number and what
    // the clipboard holds tell a Copy that never reached it (another program
    // held it) from a Paste that ran before it.
    const auto realSequence=reinterpret_cast<DWORD(WINAPI*)()>(GetProcAddress(user32,"GetClipboardSequenceNumber"));
    const DWORD before=realSequence ? realSequence() : 0;
    {
        LateDrag::Hold hold(s.hwnd);
        SelectList(live,{L"alpha\\a.txt"});
        Check(Press(s,modifiers,'C'),"Ctrl+C was not handled for the inline selection");
        Check(Press(s,modifiers,'V'),"Ctrl+V was not handled");
        hold.Release();
        AwaitSelectionIdentities(s);
    }
    live.Settle("after the waiting commands");
    if(!std::filesystem::exists(live.Path(L"a.txt"))) {
        const DWORD after=realSequence ? realSequence() : 0;
        std::wstring held=L"(none)";
        ComPtr<IDataObject> data;
        if(SUCCEEDED(OleGetClipboard(&data))) {
            FORMATETC format{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
            STGMEDIUM medium{};
            if(SUCCEEDED(data->GetData(&format,&medium))) {
                wchar_t path[MAX_PATH]{};
                if(DragQueryFileW(static_cast<HDROP>(medium.hGlobal),0,path,MAX_PATH)) held=path;
                ReleaseStgMedium(&medium);
            }
        }
        std::wcout<<L"CLIPBOARD sequence="<<before<<L"->"<<after<<L" holds="<<held<<L" owner="<<GetClipboardOwner()<<std::endl;
    }
    Check(std::filesystem::exists(live.Path(L"a.txt")),
        "Paste ran before the Copy it followed (it pasted the clipboard's previous contents)");
    std::cout<<"PASS: a Paste pressed while a Copy waits for its items pastes that Copy\n";
}

// #2: a batch rename typed while its items resolve is not lost to a re-sort
// that reorders them, and keeps the numbering of the order it was typed in:
// a.txt (first then) becomes "x (1).txt" although b.txt sorts first now.
static void TestInlineDirsLiveRenameWaitsAcrossSort(const std::wstring& fixture) {
    using namespace DeferredActions;
    const auto root=MakeTree(fixture,L"live-rename-sort");
    WriteText(JoinPath(JoinPath(root,L"alpha"),L"a.txt"),"A");
    WriteText(JoinPath(JoinPath(root,L"alpha"),L"b.txt"),"B");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha");
    {
        LateDrag::Hold hold(s.hwnd);
        SelectList(live,{L"alpha\\a.txt",L"alpha\\b.txt"});
        Check(live.Row(L"alpha\\a.txt")<live.Row(L"alpha\\b.txt"),"PRECONDITION: a.txt is listed first");
        RenameInlineSelection(s,L"x");
        InlineSort::Sort(live,PKEY_ItemNameDisplay,SORT_DESCENDING);
        Check(live.Row(L"alpha\\b.txt")<live.Row(L"alpha\\a.txt"),"PRECONDITION: the re-sort put b.txt first");
        hold.Release();
        AwaitSelectionIdentities(s);
    }
    live.Settle("after the waiting rename");
    const auto first=live.Path(L"alpha\\x (1).txt"), second=live.Path(L"alpha\\x (2).txt");
    Check(std::filesystem::exists(first) && std::filesystem::exists(second),"a re-sort dropped the waiting batch rename");
    Check(ReadText(first)=="A" && ReadText(second)=="B","the waiting batch rename was renumbered in the new order");
    std::cout<<"PASS: a batch rename waiting for its items survives a re-sort, numbered as typed\n";
}

// #3: switching to Explorer's view with a cold selection inside one expanded
// folder opens that folder natively and selects the items, as with a warm one.
static void TestInlineDirsLiveNativeSwitchWaitsForItems(const std::wstring& fixture) {
    using namespace DeferredActions;
    const auto root=MakeTree(fixture,L"live-switch-waits");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha");
    live.host.sink->navigationComplete=false;
    {
        LateDrag::Hold hold(s.hwnd);
        SelectList(live,{L"alpha\\a.txt",L"alpha\\b.txt"});
        Check(TabOwnsActiveView(s) && s.visible,"PRECONDITION: the GPU view is in front");
        OverlayProc(s.hwnd,kMsgViewToggle,0,0);
        hold.Release();
        AwaitSelectionIdentities(s);
    }
    // The switch (now or after the identities) and the native navigation it
    // starts; complete when the native view applied the reveal or never had one.
    Check(Eventually([&] {
        live.Pump();
        if(live.host.sink->navigationComplete) ApplyNativeInlineReveal(s);
        return !s.visible && !s.nativeRevealFolder;
    },30000),"the switch to Explorer's view did not complete (hung)");
    ComPtr<IShellView> view; ComPtr<IFolderView2> folderView;
    Check(SUCCEEDED(live.host.browser->GetCurrentView(IID_PPV_ARGS(&view))) && SUCCEEDED(view.As(&folderView)),"native view");
    std::wstring location; ComPtr<IShellFolder> folder;
    Check(GetFolderPath(folderView.Get(),location,folder),"the native view's folder");
    if(_wcsicmp(location.c_str(),live.Path(L"alpha").c_str())) std::wcout<<L"SWITCH native folder="<<location<<std::endl;
    Check(!_wcsicmp(location.c_str(),live.Path(L"alpha").c_str()),
        "switching with a cold selection did not open its folder in Explorer's view");
    ComPtr<IShellItemArray> selected; DWORD count=0;
    Check(SUCCEEDED(folderView->GetSelection(FALSE,&selected)) && selected && SUCCEEDED(selected->GetCount(&count)) && count==2,
        "Explorer's view did not select the items");
    std::cout<<"PASS: switching to Explorer's view with a cold child selection reveals it there\n";
}

// #11: no identity lane can start (the tab's background stopped, its own
// failure path): the selection's lookup is a failure at once, so what asks
// for it does not wait for an answer that never comes.
static void TestInlineIdentitiesLaneStartFailure(const std::wstring& fixture) {
    using namespace DeferredActions;
    const auto root=MakeTree(fixture,L"identity-lane-failure");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha");
    SelectList(live,{L"alpha\\a.txt"});
    s.background->Stop();
    const bool settled=InlineIdentitiesSettled(s);
    std::vector<OwnedPidl> items;
    const bool resolved=InlineSelectionPidls(s,items);
    Check(settled,"a lookup no lane can answer leaves the selection waiting forever");
    Check(!resolved && items.empty(),"a failed lookup handed out identities");
    std::cout<<"PASS: a selection whose identity lane cannot start fails at once instead of waiting\n";
}
