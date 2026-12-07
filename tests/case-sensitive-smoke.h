// Case-sensitive folders: "REPORT" and "report" are two items there. The view
// opens, expands, collapses, selects, renames and lists each one as itself,
// never as its case sibling. A private fixture folder is made case-sensitive
// (the per-directory flag that Windows keeps for it); nothing else changes.
// Also: Explorer's slow second click renames an item in a later Miller column.
namespace CaseSensitive {
using InlineLive::Live;

// root\{REPORT\upper.txt, report\lower.txt, zeta.txt}, in a folder that holds
// names that differ only in case.
inline std::wstring MakeRoot(const std::wstring& fixture,const wchar_t* name) {
    const auto root=JoinPath(fixture,name);
    InlineDirs::MakeFolder(root);
    {
        const HANDLE folder=CreateFileW(root.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
        Check(folder!=INVALID_HANDLE_VALUE,"PRECONDITION: open the fixture folder");
        // FILE_CASE_SENSITIVE_INFO { Flags = FILE_CS_FLAG_CASE_SENSITIVE_DIR }.
        ULONG flags=0x00000001;
        const BOOL set=SetFileInformationByHandle(folder,static_cast<FILE_INFO_BY_HANDLE_CLASS>(23) /*FileCaseSensitiveInfo*/,
            &flags,sizeof(flags));
        const DWORD error=set ? ERROR_SUCCESS : GetLastError();
        CloseHandle(folder);
        if(!set) std::cout<<"CASE flag error="<<error<<std::endl;
        Check(set,"PRECONDITION: Windows did not make the private fixture folder case-sensitive");
    }
    InlineDirs::MakeFolder(JoinPath(root,L"REPORT")); InlineDirs::MakeFile(JoinPath(root,L"REPORT\\upper.txt"));
    InlineDirs::MakeFolder(JoinPath(root,L"report")); InlineDirs::MakeFile(JoinPath(root,L"report\\lower.txt"));
    InlineDirs::MakeFile(JoinPath(root,L"zeta.txt"));
    // The file system's own listing: two folders.
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW data{};
    const HANDLE find=FindFirstFileW(JoinPath(root,L"*").c_str(),&data);
    Check(find!=INVALID_HANDLE_VALUE,"PRECONDITION: list the fixture");
    do if(wcscmp(data.cFileName,L".") && wcscmp(data.cFileName,L"..")) names.emplace_back(data.cFileName);
    while(FindNextFileW(find,&data));
    FindClose(find);
    std::sort(names.begin(),names.end());
    Check(names==std::vector<std::wstring>{L"REPORT",L"report",L"zeta.txt"},"PRECONDITION: the fixture does not hold both case siblings");
    return root;
}
// A row whose path is spelled exactly so.
inline int Row(const Live& live,const std::wstring& relative) {
    const auto path=live.Path(relative);
    for(size_t i=0;i<live.state.entries.size();++i) if(live.state.entries[i].path==path) return int(i);
    return -1;
}
inline void PrintRows(const Live& live) {
    for(const auto& e:live.state.entries) std::cout<<"  "<<e.treeDepth<<" "<<Regression::Narrow(e.path)<<std::endl;
}
inline void Toggle(Live& live,const std::wstring& relative,const char* what) {
    const int row=Row(live,relative);
    Check(row>=0,"PRECONDITION: the folder to toggle is not listed");
    ToggleInlineFolder(live.state,row);
    live.Settle(what);
}
// The one item the native view has selected, by its file-system path.
inline std::wstring NativeSelection(ViewState& s) {
    ComPtr<IShellItemArray> items; ComPtr<IShellItem> item; PWSTR text=nullptr; std::wstring result;
    DWORD count=0;
    if(s.folderView && SUCCEEDED(s.folderView->Items(SVGIO_SELECTION,IID_PPV_ARGS(&items))) && items &&
       SUCCEEDED(items->GetCount(&count)) && count==1 && SUCCEEDED(items->GetItemAt(0,&item)) &&
       SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&text)) && text) result=text;
    CoTaskMemFree(text);
    return result;
}
// The names Explorer's own view lists, sorted.
inline std::vector<std::wstring> NativeNames(ViewState& s) {
    std::vector<std::wstring> names;
    ComPtr<IShellItemArray> items; DWORD count=0;
    if(!s.folderView || FAILED(s.folderView->Items(SVGIO_ALLVIEW,IID_PPV_ARGS(&items))) || !items ||
       FAILED(items->GetCount(&count))) return names;
    for(DWORD i=0;i<count;++i) {
        ComPtr<IShellItem> item; PWSTR name=nullptr;
        if(SUCCEEDED(items->GetItemAt(i,&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING,&name)) && name)
            names.emplace_back(name);
        CoTaskMemFree(name);
    }
    std::sort(names.begin(),names.end());
    return names;
}
// Miller columns in List, every entrance ended (a known instant past them).
struct Columns {
    Live live;
    ViewState& s=live.state;
    struct MillerOption {
        bool previous=g_millerColumns.exchange(true);
        ~MillerOption() { g_millerColumns=previous; }
    } miller;
    AnimationClockFixture::Freeze clock;
    explicit Columns(const std::wstring& root) : live(root,3) {
        ApplyViewLayout(s,{FVM_LIST,16},false,true);
        FinishColumnTransition(s); StopRowTransition(s);
        Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
    }
    int Row(size_t column,const std::wstring& path) {
        ColumnBinding bound(s,column,true);
        for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].path==path) return i;
        return -1;
    }
    std::vector<std::wstring> Names(size_t column) {
        ColumnBinding bound(s,column,true);
        std::vector<std::wstring> names;
        for(int i=0;i<s.total;++i) names.push_back(s.entries[size_t(i)].name);
        return names;
    }
    std::wstring Folder(size_t column) {
        ColumnBinding bound(s,column,true);
        return ListedFolderPath(s);
    }
    void Open(const std::wstring& relative) {
        const int row=Row(0,live.Path(relative));
        Check(row>=0,"PRECONDITION: the folder to open is not listed in column 0");
        // As a click on it: the row is selected, then its column opens.
        ActivateMillerColumn(s,0);
        SelectWithModifiers(s,row,false,false);
        OpenMillerFolder(s,0,row);
        live.Settle("the opened column did not list");
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
        Check(s.miller.columns.size()==2,"PRECONDITION: the folder did not open one column");
    }
};
} // namespace CaseSensitive

// Expanding "report" lists report's own items and leaves "REPORT" closed;
// expanding "REPORT" then opens it (not collapsing "report"); collapsing
// "report" leaves "REPORT" and its items in place.
static void TestCaseInlineExpandSibling(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-inline-expand");
    Live live(root,3);
    const auto expect=[&](bool lower,bool upper,const char* what) {
        const bool ok=(Row(live,L"report\\lower.txt")>=0)==lower && (Row(live,L"REPORT\\upper.txt")>=0)==upper &&
            Row(live,L"report")>=0 && Row(live,L"REPORT")>=0;
        if(!ok) PrintRows(live);
        Check(ok,what);
    };
    Toggle(live,L"report","expanding report did not settle");
    expect(true,false,"expanding report did not list exactly report's own items");
    Toggle(live,L"REPORT","expanding REPORT did not settle");
    expect(true,true,"expanding REPORT acted on report");
    Toggle(live,L"report","collapsing report did not settle");
    expect(false,true,"collapsing report also closed REPORT");
    std::cout<<"PASS: case-sibling folders expand and collapse each as itself\n";
}

// A case-only rename ("report" -> "Report") and back, with the folder
// expanded beside an expanded "REPORT", the second at once after the first
// (the Shell reports the first late): the row, its expansion and its items
// follow each rename, and "REPORT" is untouched.
static void TestCaseInlineRenameBack(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-inline-rename");
    Live live(root,3);
    auto& s=live.state;
    // The mod's tree decisions (Shell reports it handled), printed only on failure.
    std::vector<std::wstring> treeLog;
    SelectionLogFixture::Session logSession(treeLog);
    const wchar_t* previousPrefix=std::exchange(SelectionLogFixture::prefix,L"[GPU tree]");
    const bool previousPerf=g_perf.exchange(true);
    struct RestoreLog { const wchar_t* prefix; bool perf; ~RestoreLog() { SelectionLogFixture::prefix=prefix; g_perf=perf; } }
        restoreLog{previousPrefix,previousPerf};
    // Both siblings expanded: each one's items are listed under it.
    Toggle(live,L"report","expanding report did not settle");
    Toggle(live,L"REPORT","expanding REPORT did not settle");
    // Exactly these rows of the two folders, in the view and as expanded nodes.
    // items: the child rows too; right after a commit they keep their old
    // paths until the re-list rebuilds them (only the row and node follow).
    const auto expect=[&](const wchar_t* lower,const char* what,bool items=true) {
        const std::wstring item=std::wstring(lower)+L"\\lower.txt";
        const bool rows=Row(live,lower)>=0 && (!items || Row(live,item)>=0) &&
            Row(live,L"REPORT")>=0 && Row(live,L"REPORT\\upper.txt")>=0 &&
            s.entries.size()==5; // REPORT, upper.txt, the lower folder, lower.txt, zeta.txt.
        const auto expanded=[&](const std::wstring& path) {
            return std::any_of(s.inlineTree.begin(),s.inlineTree.end(),[&](const auto& node) {return node.path==path;});
        };
        const bool nodes=s.inlineTree.size()==2 && expanded(live.Path(lower)) && expanded(live.Path(L"REPORT"));
        if(!rows || !nodes) {
            PrintRows(live);
            for(const auto& node:s.inlineTree) std::cout<<"  node "<<Regression::Narrow(node.path)<<std::endl;
            for(const auto& line:treeLog) std::cout<<"  log "<<Regression::Narrow(line)<<std::endl;
        }
        Check(rows,what);
        Check(nodes,"the expanded folders do not follow the case-only rename exactly");
    };
    expect(L"report","the two case siblings were not both expanded");
    // The rename box's commit; SetNameOf has completed when it returns.
    const auto rename=[&](const wchar_t* from,const wchar_t* to) {
        const int row=Row(live,from);
        Check(row>=0,"PRECONDITION: the folder to rename is not listed");
        SelectWithModifiers(s,row,false,false);
        BeginRename(s,row);
        Check(s.rename.editor!=nullptr,"PRECONDITION: no rename editor");
        Check(SetWindowTextW(s.rename.editor,to),"PRECONDITION: rename text");
        FinishRename(s,true);
        Check(GetFileAttributesW(live.Path(to).c_str())!=INVALID_FILE_ATTRIBUTES,"PRECONDITION: the folder was not renamed on disk");
    };
    {
        Regression::Scope scope("report -> Report");
        rename(L"report",L"Report");
        expect(L"Report","the case-only rename was not shown at once (the row, or its sibling)",false);
    }
    {
        // Back again at once, without waiting for the Shell's report of the
        // first: two renames that differ only in case are both kept, and the
        // first one's late report changes nothing.
        Regression::Scope scope("Report -> report, before the re-list");
        const unsigned hints=live.host.shellHints;
        rename(L"Report",L"report");
        expect(L"report","the rename back was not shown at once (the row, or its sibling)",false);
        // The renames' own reports, delivered (SHCNF_FLUSH) and received here.
        // No refresh of the folder: Explorer's view would keep a directory
        // handle on it after closing (docs/1.1.26-new-item-handle.md).
        SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
        Check(Eventually([&] {live.Pump(); return live.host.shellHints>hints;},30000),"the Shell's rename report never arrived");
        live.Settle("the folder did not settle after the renames");
        expect(L"report","the rename back was not kept once the Shell's reports were handled");
    }
    std::cout<<"PASS: a case-only rename and its way back show exactly, beside a case sibling\n";
}

// Selecting "report" selects report in Explorer's own view, and opening it
// (double-click on its name) navigates to report, not to "REPORT".
static void TestCaseOpenExactFolder(const std::wstring& fixture) {
    using namespace CaseSensitive;
    using namespace InlineLive;
    const auto root=MakeRoot(fixture,L"case-open");
    ModifierFixture::Session modifiers;
    Live live(root,3);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    const int row=Row(live,L"report");
    Check(row>=0,"PRECONDITION: report is not listed");
    SelectWithModifiers(s,row,false,false);
    Check(SyncNativeSelection(s) && !s.pendingNativeSelection,"PRECONDITION: the selection was not given to Explorer's view");
    const auto selected=NativeSelection(s);
    if(selected!=live.Path(L"report")) {
        std::cout<<"CASE native selection: "<<Regression::Narrow(selected)<<std::endl;
        PITEMID_CHILD child=nullptr;
        const HRESULT hr=EntryChildPidl(s,s.entries[size_t(row)],&child);
        std::wstring name=L"-";
        STRRET value{}; PWSTR text=nullptr;
        if(child && SUCCEEDED(s.folder->GetDisplayNameOf(child,SHGDN_INFOLDER|SHGDN_FORPARSING,&value)) &&
           SUCCEEDED(StrRetToStrW(&value,child,&text)) && text) name=text;
        CoTaskMemFree(text); CoTaskMemFree(child);
        std::cout<<"CASE row child hr="<<std::hex<<hr<<std::dec<<" identity="<<bool(s.entries[size_t(row)].shellIdentity)
            <<" name="<<Regression::Narrow(name)<<std::endl;
    }
    Check(selected==live.Path(L"report"),"Explorer's view selected the case sibling");
    // Double-click on the name: the native view navigates.
    const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
    const POINT point=ClientX(s,item.text.left+4.f,(item.text.top+item.text.bottom)*.5f);
    FocusFixture::foreground=live.host.frame; FocusFixture::focus=s.hwnd;
    OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,At(point));
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,At(point));
    live.host.sink->navigationComplete=false;
    OverlayProc(s.hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON,At(point));
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,At(point));
    WaitNavigation(live,"double-clicking report did not navigate");
    const auto opened=NativeFolder(live);
    if(opened!=live.Path(L"report")) std::cout<<"CASE opened: "<<Regression::Narrow(opened)<<std::endl;
    Check(opened==live.Path(L"report"),"double-clicking report opened its case sibling");
    std::cout<<"PASS: selecting and opening a folder keep it apart from its case sibling\n";
}

// Miller columns: opening "report" lists report in the next column and keeps
// report selected (also in Explorer's view); opening "REPORT" then lists
// REPORT, and going back lists report again (no rows shared between them).
static void TestCaseMillerSiblingColumn(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-miller");
    Columns columns(root);
    auto& s=columns.s;
    const auto expect=[&](const wchar_t* folder,const wchar_t* item) {
        Regression::Scope scope(Regression::Narrow(folder));
        const auto path=columns.live.Path(folder);
        const auto listed=columns.Folder(1);
        const auto names=columns.Names(1);
        const bool ok=listed==path && names==std::vector<std::wstring>{item};
        if(!ok) {
            std::cout<<"CASE column 1 folder: "<<Regression::Narrow(listed)<<std::endl;
            for(const auto& n:names) std::cout<<"  "<<Regression::Narrow(n)<<std::endl;
        }
        Check(ok,"the column does not list exactly the opened folder");
        const int row=columns.Row(0,path);
        if(row<0 || s.selected!=row)
            std::cout<<"CASE column 0 row="<<row<<" selected="<<s.selected<<" path="<<(s.selected>=0 && size_t(s.selected)<s.entries.size() ?
                Regression::Narrow(s.entries[size_t(s.selected)].path) : std::string("-"))<<std::endl;
        Check(row>=0 && s.selected==row,"column 0 does not keep the opened folder selected");
        Check(SyncNativeSelection(s) && !s.pendingNativeSelection,"PRECONDITION: the selection was not given to Explorer's view");
        const auto selected=NativeSelection(s);
        if(selected!=path) std::cout<<"CASE native selection: "<<Regression::Narrow(selected)<<std::endl;
        Check(selected==path,"Explorer's view selected the case sibling");
    };
    columns.Open(L"report");  expect(L"report",L"lower.txt");
    columns.Open(L"REPORT");  expect(L"REPORT",L"upper.txt");
    columns.Open(L"report");  expect(L"report",L"lower.txt");
    std::cout<<"PASS: Miller columns open, list and select case siblings each as itself\n";
}

// A slow second click on the name of the selected item in a later Miller
// column starts renaming it, as in column 0 (the click is armed in the
// column's own list; the timer arrives unbound).
static void TestMillerClickRenameColumn(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-click-rename");
    auto& s=strip.s;
    ModifierFixture::Session modifiers;
    FocusFixture::Session focus(strip.live.host.frame,s.hwnd);
    strip.Select(1,{L"a.txt"});
    const int row=strip.Row(1,L"a.txt");
    // A client point on the start of the item's name, in its own column.
    POINT point{};
    {
        ColumnBinding bound(s,1,true);
        Check(bound.Active(),"PRECONDITION: the column did not bind");
        const auto at=LayoutItem(s,LayoutRowVisual(s,row,1.f));
        const POINT list{LogicalX(s,LONG(at.text.left+4.f)),LONG((at.text.top+at.text.bottom)*.5f)};
        Check(PointOnFilenameText(s,row,list),"PRECONDITION: the click point is not on the name");
        point=ListToClient(s,list);
    }
    FocusFixture::foreground=strip.live.host.frame; FocusFixture::focus=s.hwnd;
    OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(point.x,point.y));
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));
    {
        ColumnBinding bound(s,1,true);
        Check(bound.Active() && s.clickRename.armed,"PRECONDITION: the slow second click was not armed in the column");
        // The double-click time has passed (the wake is due now), without waiting it out.
        s.clickRename.due=GetTickCount64();
    }
    Check(!s.rename.editor,"PRECONDITION: the rename started before the timer");
    // Windows' timer wake, as the overlay window receives it.
    OverlayProc(s.hwnd,WM_TIMER,kClickRenameTimerId,0);
    Check(s.rename.editor!=nullptr,"the slow second click in a later column did not start renaming");
    Check(s.rename.path==strip.Path(L"alpha\\a.txt"),"the slow second click renamed another item");
    CancelRename(s);
    std::cout<<"PASS: a slow second click renames an item in a later Miller column\n";
}
