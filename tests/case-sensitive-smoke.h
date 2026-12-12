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
    explicit Columns(const std::wstring& root,int items=3) : live(root,items) {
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

// Slow second clicks in two Miller columns, the second before the first's
// double-click time has passed: the view has one rename timer, and only the
// second click (the last one made) starts renaming, in its own column.
static void TestMillerClickRenameLatestColumn(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-click-rename-two",true);
    auto& s=strip.s;
    ModifierFixture::Session modifiers;
    FocusFixture::Session focus(strip.live.host.frame,s.hwnd);
    // A slow second click on the name of an item selected in its column.
    const auto click=[&](size_t column,const wchar_t* name) {
        strip.Select(column,{name});
        const int row=strip.Row(column,name);
        POINT point{};
        {
            ColumnBinding bound(s,column,true);
            Check(bound.Active(),"PRECONDITION: the column did not bind");
            const auto at=LayoutItem(s,LayoutRowVisual(s,row,1.f));
            const POINT list{LogicalX(s,LONG(at.text.left+4.f)),LONG((at.text.top+at.text.bottom)*.5f)};
            Check(PointOnFilenameText(s,row,list),"PRECONDITION: the click point is not on the name");
            point=ListToClient(s,list);
        }
        FocusFixture::foreground=strip.live.host.frame; FocusFixture::focus=s.hwnd;
        OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(point.x,point.y));
        OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));
        ColumnBinding bound(s,column,true);
        Check(bound.Active() && s.clickRename.armed,"PRECONDITION: the slow second click was not armed");
    };
    click(1,L"a.txt");
    click(2,L"deep.txt");
    // Both double-click times have passed (the wake is due now), without
    // waiting them out; set through each column, as each holds its click.
    for (size_t column : {size_t(1),size_t(2)}) {
        ColumnBinding bound(s,column,true);
        if (s.clickRename.armed) s.clickRename.due=GetTickCount64();
    }
    Check(!s.rename.editor,"PRECONDITION: the rename started before the timer");
    // Windows' timer wake, as the overlay window receives it.
    OverlayProc(s.hwnd,WM_TIMER,kClickRenameTimerId,0);
    Check(s.rename.editor!=nullptr,"the later slow second click did not start renaming");
    Check(s.rename.path==strip.Path(L"alpha\\sub\\deep.txt"),"the earlier click's item was renamed");
    CancelRename(s);
    std::cout<<"PASS: of two slow second clicks in different columns, the later one renames its item\n";
}

namespace CaseSensitive {
// The real folder, seen through a provider that matches names without case
// (its parse answers with the first item of that name in any case), and
// whose listing can fail (a provider that cannot list its items now).
// Items, names and binding are the real folder's own.
struct UnlistableFolder final : IShellFolder {
    ComPtr<IShellFolder> real; LONG refs = 1; bool listable;
    UnlistableFolder(IShellFolder* folder, bool canList) : real(folder), listable(canList) {}
    STDMETHODIMP QueryInterface(REFIID riid, void** out) override {
        if (riid == IID_IUnknown || riid == IID_IShellFolder) { *out = static_cast<IShellFolder*>(this); AddRef(); return S_OK; }
        *out = nullptr; return E_NOINTERFACE;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return ULONG(InterlockedIncrement(&refs)); }
    STDMETHODIMP_(ULONG) Release() override { const LONG left = InterlockedDecrement(&refs); if (!left) delete this; return ULONG(left); }
    STDMETHODIMP ParseDisplayName(HWND h, IBindCtx*, LPWSTR n, ULONG* e, PIDLIST_RELATIVE* p, ULONG* a) override {
        *p = nullptr; if (e) *e = 0;
        ComPtr<IEnumIDList> items;
        if (real->EnumObjects(h, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS | SHCONTF_INCLUDEHIDDEN, &items) != S_OK || !items) return E_FAIL;
        for (PITEMID_CHILD child = nullptr; items->Next(1, &child, nullptr) == S_OK; child = nullptr) {
            if (!_wcsicmp(ChildParsingName(real.Get(), child).c_str(), n)) {
                *p = reinterpret_cast<PIDLIST_RELATIVE>(child);
                if (a) { PCUITEMID_CHILD one = child; if (FAILED(real->GetAttributesOf(1, &one, a))) *a = 0; }
                return S_OK;
            }
            CoTaskMemFree(child);
        }
        return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
    }
    STDMETHODIMP EnumObjects(HWND h, SHCONTF f, IEnumIDList** out) override {
        if (listable) return real->EnumObjects(h, f, out);
        *out = nullptr; return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
    }
    STDMETHODIMP BindToObject(PCUIDLIST_RELATIVE p, IBindCtx* c, REFIID r, void** o) override { return real->BindToObject(p, c, r, o); }
    STDMETHODIMP BindToStorage(PCUIDLIST_RELATIVE p, IBindCtx* c, REFIID r, void** o) override { return real->BindToStorage(p, c, r, o); }
    STDMETHODIMP CompareIDs(LPARAM l, PCUIDLIST_RELATIVE a, PCUIDLIST_RELATIVE b) override { return real->CompareIDs(l, a, b); }
    STDMETHODIMP CreateViewObject(HWND h, REFIID r, void** o) override { return real->CreateViewObject(h, r, o); }
    STDMETHODIMP GetAttributesOf(UINT n, PCUITEMID_CHILD_ARRAY a, SFGAOF* f) override { return real->GetAttributesOf(n, a, f); }
    STDMETHODIMP GetUIObjectOf(HWND h, UINT n, PCUITEMID_CHILD_ARRAY a, REFIID r, UINT* x, void** o) override
        { return real->GetUIObjectOf(h, n, a, r, x, o); }
    STDMETHODIMP GetDisplayNameOf(PCUITEMID_CHILD c, SHGDNF f, STRRET* s) override { return real->GetDisplayNameOf(c, f, s); }
    STDMETHODIMP SetNameOf(HWND h, PCUITEMID_CHILD c, LPCWSTR n, SHGDNF f, PITEMID_CHILD* o) override
        { return real->SetNameOf(h, c, n, f, o); }
};
} // namespace CaseSensitive

// A name parsed to its case sibling is kept to the item spelled exactly so.
// When the folder cannot list its items, which item the name is stays
// unknown: the parse fails and names no item, never the sibling (a rename
// would otherwise act on the other item).
static void TestCaseExactParseUnlistable(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root = MakeRoot(fixture, L"case-parse-unlistable");
    PIDLIST_ABSOLUTE rootRaw = nullptr;
    Check(SUCCEEDED(SHParseDisplayName(root.c_str(), nullptr, &rootRaw, 0, nullptr)) && rootRaw, "PRECONDITION: the fixture's ID");
    const std::unique_ptr<std::remove_pointer_t<PIDLIST_ABSOLUTE>, decltype(&CoTaskMemFree)> rootId(rootRaw, &CoTaskMemFree);
    ComPtr<IShellFolder> folder;
    Check(SUCCEEDED(SHBindToObject(nullptr, rootId.get(), nullptr, IID_PPV_ARGS(&folder))), "PRECONDITION: the fixture's folder");
    const auto parse = [](IShellFolder* in, const wchar_t* text, HRESULT& hr, ULONG& attributes) {
        std::wstring name = text; PIDLIST_RELATIVE out = nullptr; attributes = SFGAO_FOLDER;
        hr = ParseDisplayNameExact(in, nullptr, nullptr, name.data(), nullptr, &out, &attributes);
        std::wstring parsed;
        if (out) { parsed = ChildParsingName(in, reinterpret_cast<PCUITEMID_CHILD>(out)); CoTaskMemFree(out); }
        return parsed;
    };
    ComPtr<IShellFolder> listing, failing;
    listing.Attach(new UnlistableFolder(folder.Get(), true));
    failing.Attach(new UnlistableFolder(folder.Get(), false));
    // The provider answers both spellings with the same (first) item: the
    // other spelling is the name it parses to its case sibling.
    std::wstring first, wanted;
    {
        std::wstring name = L"report"; PIDLIST_RELATIVE out = nullptr;
        Check(SUCCEEDED(listing->ParseDisplayName(nullptr, nullptr, name.data(), nullptr, &out, nullptr)) && out,
            "PRECONDITION: the provider did not parse report");
        first = ChildParsingName(folder.Get(), reinterpret_cast<PCUITEMID_CHILD>(out)); CoTaskMemFree(out);
        Check(first == L"REPORT" || first == L"report", "PRECONDITION: the provider did not answer report with an item of that name");
        wanted = first == L"REPORT" ? L"report" : L"REPORT";
    }
    HRESULT hr = E_FAIL; ULONG attributes = 0;
    Check(parse(listing.Get(), wanted.c_str(), hr, attributes) == wanted && SUCCEEDED(hr) && (attributes & SFGAO_FOLDER),
        "a listable folder did not give the item spelled exactly so");
    // The same provider while it cannot list its items: it still parses (the
    // test's own provider lists through the real folder), the exact step cannot.
    const auto parsed = parse(failing.Get(), wanted.c_str(), hr, attributes);
    Check(parsed != first, "a folder that could not list its items answered with the case sibling");
    Check(FAILED(hr) && parsed.empty() && !attributes, "an unknown item was not reported as a failure with no item");
    std::cout << "PASS: an exact parse that cannot list the folder fails instead of naming the case sibling\n";
}

// A later Miller column lists a case-sensitive folder's "report" and "REPORT".
// When the selected "report" is deleted, its selection, caret and anchor
// leave with it: the relisted column never gives them to "REPORT" (a command
// on the selection would then act on an item the user never selected).
static void TestCaseMillerSelectionLeavesWithItem(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto outer = JoinPath(fixture, L"case-miller-delete");
    InlineDirs::MakeFolder(outer);
    const auto root = MakeRoot(outer, L"pair");
    Columns columns(outer, 1);
    auto& s = columns.s;
    columns.Open(L"pair");
    const auto lower = JoinPath(root, L"report"), upper = JoinPath(root, L"REPORT");
    {
        ActivateMillerColumn(s, 1);
        ColumnBinding bound(s, 1, true);
        const int row = columns.Row(1, lower);
        Check(row >= 0 && columns.Row(1, upper) >= 0, "PRECONDITION: the column does not list both case siblings");
        SelectWithModifiers(s, row, false, false);
        Check(s.selected == row && s.selectedFlags[size_t(row)], "PRECONDITION: report was not selected");
    }
    Check(DeleteFileW(JoinPath(lower, L"lower.txt").c_str()) && RemoveDirectoryW(lower.c_str()),
        "PRECONDITION: delete report");
    columns.live.Flush({L"pair"});
    columns.live.Settle("the column did not list the deletion");
    ColumnBinding bound(s, 1, true);
    Check(columns.Row(1, lower) < 0, "PRECONDITION: the column still lists the deleted report");
    const int survivor = MillerListRow(s, upper, true);
    Check(survivor >= 0, "PRECONDITION: the column lost REPORT");
    Check(!s.selectedFlags[size_t(survivor)], "the deleted report's selection passed to its case sibling REPORT");
    Check(s.selected != survivor && s.anchor != survivor, "the deleted report's caret or anchor passed to REPORT");
    std::cout << "PASS: a deleted item's selection leaves with it, not to its case sibling\n";
}

// The rename box renames "report" to "other" beside its case sibling
// "REPORT" (with an expanded folder, so the Shell's rename report reaches the
// expanded-folder handler). The view shows "other" at once; the Shell's own
// report of the same rename then arrives. At no point does "REPORT" lose its
// row or take the name "other". newAtOldName: a new folder named "report" is
// made before the report arrives; the late report does not rename it either.
static void TestCaseRenameReportKeepsSibling(const std::wstring& fixture, bool newAtOldName) {
    using namespace CaseSensitive;
    const auto root = MakeRoot(fixture, newAtOldName ? L"case-rename-report-new" : L"case-rename-report");
    Live live(root, 3);
    auto& s = live.state;
    Toggle(live, L"REPORT", "expanding REPORT did not settle");
    const auto exactRows = [&](const wchar_t* relative) {
        const auto path = live.Path(relative);
        return std::count_if(s.entries.begin(), s.entries.end(), [&](const Entry& e) { return e.path == path; });
    };
    // Checked after every message, not only once it settles: the open
    // folder's own re-list replaces a wrong row, often in the same drain.
    std::string broken;
    const auto observe = [&](const char* when) {
        if (!broken.empty()) return;
        if (exactRows(L"REPORT") != 1 || exactRows(L"other") > 1 || (newAtOldName && exactRows(L"report") > 1)) {
            broken = when; std::cout << "CASE rows broke at: " << when << std::endl;
            PrintRows(live);
        }
    };
    const int row = Row(live, L"report");
    Check(row >= 0, "PRECONDITION: report is not listed");
    SelectWithModifiers(s, row, false, false);
    BeginRename(s, row);
    Check(s.rename.editor != nullptr, "PRECONDITION: no rename editor");
    Check(SetWindowTextW(s.rename.editor, L"other"), "PRECONDITION: rename text");
    const unsigned hints = live.host.shellHints;
    FinishRename(s, true);
    Check(GetFileAttributesW(live.Path(L"other").c_str()) != INVALID_FILE_ATTRIBUTES, "PRECONDITION: report was not renamed on disk");
    Check(exactRows(L"other") == 1 && exactRows(L"REPORT") == 1, "PRECONDITION: the rename was not shown at once");
    if (newAtOldName) InlineDirs::MakeFolder(live.Path(L"report"));
    // The rename's own report, delivered (SHCNF_FLUSH) and received here.
    SHChangeNotify(0, SHCNF_FLUSH, nullptr, nullptr);
    Check(Eventually([&] { live.Pump(true, [&] { observe("a message of the Shell or the mod"); }); return live.host.shellHints > hints; }, 30000),
        "the Shell's rename report never arrived");
    Check(Eventually([&] {
        live.Pump(true, [&] { observe("a message of the Shell or the mod"); });
        ReceiveDirectoryResults(s); observe("the folder's re-list");
        ReceiveInlineTreeResults(s); observe("the expanded folder's re-list");
        return live.Idle();
    }, 30000), "the folder did not settle after the rename");
    Check(broken.empty(), newAtOldName ?
        "a late rename report renamed REPORT or the new report (rows above)" :
        "the Shell's report of the rename renamed the case sibling REPORT (rows above)");
    Check(exactRows(L"other") == 1 && exactRows(L"REPORT") == 1 && exactRows(L"report") == (newAtOldName ? 1 : 0),
        "the settled folder does not list other, REPORT and the new report each once");
    Check(std::any_of(s.inlineTree.begin(), s.inlineTree.end(), [&](const auto& node) { return node.path == live.Path(L"REPORT"); }),
        "REPORT lost its expansion");
    std::cout << "PASS: the Shell's report of a rename changes only the renamed item, never its case sibling\n";
}

// "report" and "REPORT" both selected, with the caret on either one: the
// selection that Explorer's own view holds is both of them, and its caret is
// the item spelled exactly so. The caret's focus call never deselects the
// other sibling as a wrong item.
static void TestCaseNativeSelectionKeepsBothSiblings(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root = MakeRoot(fixture, L"case-native-both");
    Live live(root, 3);
    auto& s = live.state;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    // Explorer's view, read through the Shell's items (their own names).
    const auto selectedNames = [&] {
        std::vector<std::wstring> names;
        ComPtr<IShellItemArray> items; DWORD count = 0;
        if (SUCCEEDED(s.folderView->Items(SVGIO_SELECTION, IID_PPV_ARGS(&items))) && items && SUCCEEDED(items->GetCount(&count)))
            for (DWORD i = 0; i < count; ++i) {
                ComPtr<IShellItem> item; PWSTR name = nullptr;
                if (SUCCEEDED(items->GetItemAt(i, &item)) && SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &name)) && name)
                    names.emplace_back(name);
                CoTaskMemFree(name);
            }
        std::sort(names.begin(), names.end());
        return names;
    };
    const auto focusedName = [&] {
        int index = -1; ComPtr<IShellItem> item; PWSTR name = nullptr; std::wstring result;
        if (SUCCEEDED(s.folderView->GetFocusedItem(&index)) && index >= 0 &&
            SUCCEEDED(s.folderView->GetItem(index, IID_PPV_ARGS(&item))) && item &&
            SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &name)) && name) result = name;
        CoTaskMemFree(name);
        return result;
    };
    for (const auto& [first, caret] : {std::pair{L"REPORT", L"report"}, std::pair{L"report", L"REPORT"}}) {
        Regression::Scope scope(Regression::Narrow(std::wstring(L"caret on ") + caret));
        const int one = Row(live, first), two = Row(live, caret);
        Check(one >= 0 && two >= 0, "PRECONDITION: both case siblings are not listed");
        SelectWithModifiers(s, one, false, false);
        SelectWithModifiers(s, two, true, false);
        Check(s.selectedFlags[size_t(one)] && s.selectedFlags[size_t(two)] && s.selected == two,
            "PRECONDITION: the view did not select both siblings with the caret on the second");
        const bool synced = SyncNativeSelection(s) && !s.pendingNativeSelection;
        const auto names = selectedNames();
        const auto focused = focusedName();
        if (names != std::vector<std::wstring>{L"REPORT", L"report"} || focused != caret) {
            std::cout << "CASE native selection:";
            for (const auto& name : names) std::cout << " " << Regression::Narrow(name);
            std::cout << " focused=" << Regression::Narrow(focused) << " synced=" << synced << std::endl;
        }
        Check(names == std::vector<std::wstring>{L"REPORT", L"report"},
            "Explorer's view did not keep both case siblings selected");
        Check(focused == caret, "Explorer's caret is not on the item spelled exactly so");
        Check(synced, "the selection was not confirmed in Explorer's view");
    }
    std::cout << "PASS: both case siblings stay selected in Explorer's view, with the caret on either one\n";
}

// The exact-name check (it reads the view's selection and compares names)
// runs only where an item has a case sibling. A many-item selection in a
// folder with none reaches Explorer's view whole, with no check; the caret
// on one of two case siblings (a case-sensitive folder) is checked.
static void TestNativeSelectionExactCheckOnlyForSiblings(const std::wstring& fixture) {
    using namespace CaseSensitive;
    std::vector<std::wstring> checks;
    SelectionLogFixture::Session logSession(checks);
    const wchar_t* previousPrefix = std::exchange(SelectionLogFixture::prefix, L"[GPU selection] exact check");
    const bool previousPerf = g_perf.exchange(true);
    struct RestoreLog { const wchar_t* prefix; bool perf; ~RestoreLog() { SelectionLogFixture::prefix = prefix; g_perf = perf; } }
        restoreLog{previousPrefix, previousPerf};
    {
        Regression::Scope scope("no case siblings");
        const auto root = JoinPath(fixture, L"plain-selection");
        InlineDirs::MakeFolder(root);
        constexpr int kItems = 40; // Within the direct (unprepared) selection limit.
        for (int i = 0; i < kItems; ++i) {
            wchar_t name[16]; swprintf_s(name, L"item%02d.txt", i);
            InlineDirs::MakeFile(JoinPath(root, name));
        }
        Live live(root, kItems);
        auto& s = live.state;
        FocusFixture::Session focus(live.host.frame, s.hwnd);
        SelectWithModifiers(s, 0, false, false);
        SelectWithModifiers(s, kItems - 1, false, true);
        Check(std::count(s.selectedFlags.begin(), s.selectedFlags.end(), 1) == kItems, "PRECONDITION: the view did not select every item");
        checks.clear();
        const bool synced = SyncNativeSelection(s) && !s.pendingNativeSelection;
        int count = -1;
        Check(synced && SUCCEEDED(s.folderView->ItemCount(SVGIO_SELECTION, &count)) && count == kItems,
            "Explorer's view did not take the whole selection");
        for (const auto& line : checks) std::cout << "  " << Regression::Narrow(line) << std::endl;
        Check(checks.empty(), "a selection with no case siblings ran the exact-name check");
    }
    {
        Regression::Scope scope("case siblings");
        const auto root = MakeRoot(fixture, L"case-exact-check");
        Live live(root, 3);
        auto& s = live.state;
        FocusFixture::Session focus(live.host.frame, s.hwnd);
        const int row = Row(live, L"report");
        Check(row >= 0, "PRECONDITION: report is not listed");
        SelectWithModifiers(s, row, false, false);
        checks.clear();
        Check(SyncNativeSelection(s) && !s.pendingNativeSelection, "the selection was not confirmed in Explorer's view");
        Check(!checks.empty(), "an item with a case sibling was given to Explorer's view without the exact-name check");
    }
    std::cout << "PASS: the exact-name check runs only for items with a case sibling\n";
}

// An expanded folder deleted beside its case sibling, the deletion seen only
// by the next listing: "report" is forgotten with its expansion although
// "REPORT" (another folder) is still listed (audit 1.1.40 #1).
static void TestCaseDeletedExpandedBesideSibling(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-deleted-expanded");
    Live live(root,3);
    auto& s=live.state;
    Toggle(live,L"report","expanding report did not settle");
    Check(FindInlineTreeNode(s,live.Path(L"report"))!=nullptr,"PRECONDITION: report is not expanded");
    std::error_code error;
    std::filesystem::remove_all(live.Path(L"report"),error);
    Check(!error && !std::filesystem::exists(live.Path(L"report")) && std::filesystem::exists(live.Path(L"REPORT")),
        "PRECONDITION: report was not deleted alone");
    ForceRefresh(s);
    live.Settle("the view did not settle after the deleted folder's refresh");
    if(Row(live,L"report")>=0) PrintRows(live);
    Check(Row(live,L"report")<0 && Row(live,L"REPORT")>=0,"PRECONDITION: the listing does not show REPORT alone");
    Check(!FindInlineTreeNode(s,live.Path(L"report")),"a deleted expanded folder stayed expanded beside its case sibling");
    std::cout<<"PASS: a deleted expanded folder is forgotten beside its case sibling\n";
}

// A row renamed into a case sibling ("other" -> "REPORT" beside "report"),
// checked before the folder lists again: the case-sibling check that guards
// the exact native selection sees REPORT (audit 1.1.40 #2). The rows are
// read directly for the expectation.
static void TestCaseSiblingSeenAfterRename(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root = MakeRoot(fixture, L"case-sibling-renamed");
    std::error_code error;
    std::filesystem::remove_all(JoinPath(root, L"REPORT"), error);
    InlineDirs::MakeFolder(JoinPath(root, L"other"));
    Check(!error, "PRECONDITION: the fixture's REPORT was not removed");
    Live live(root, 3);
    auto& s = live.state;
    const int row = Row(live, L"other");
    Check(row >= 0 && Row(live, L"report") >= 0, "PRECONDITION: report and other are not listed");
    SelectWithModifiers(s, row, false, false);
    BeginRename(s, row);
    Check(s.rename.editor != nullptr, "PRECONDITION: no rename editor");
    Check(SetWindowTextW(s.rename.editor, L"REPORT"), "PRECONDITION: rename text");
    FinishRename(s, true);
    Check(GetFileAttributesW(live.Path(L"REPORT").c_str()) != INVALID_FILE_ATTRIBUTES, "PRECONDITION: other was not renamed on disk");
    Check(Row(live, L"REPORT") >= 0 && Row(live, L"report") >= 0, "PRECONDITION: the rename was not shown at once");
    const auto report = live.Path(L"report");
    const bool expected = std::any_of(s.entries.begin(), s.entries.end(), [&](const Entry& e) {
        return e.path != report && !_wcsicmp(e.path.c_str(), report.c_str()); });
    Check(expected, "PRECONDITION: the rows do not hold REPORT beside report");
    Check(HasCaseSibling(s, report), "the case-sibling check missed a row just renamed into report's sibling");
    std::cout << "PASS: a row just renamed into a case sibling is seen as one\n";
}

// The New command's folder record, published for column 0's folder REPORT,
// is not used for its case sibling report (another folder): the record
// answers only for the folder it was made for (audit 1.1.40 #3).
static void TestCaseNewRecordKeepsItsFolder(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root = MakeRoot(fixture, L"case-new-record");
    const auto parse = [](const std::wstring& path) {
        PIDLIST_ABSOLUTE raw = nullptr;
        Check(SUCCEEDED(SHParseDisplayNameExact(path.c_str(), nullptr, &raw, 0, nullptr)) && raw,
            "PRECONDITION: a fixture folder did not parse");
        return SharedPidl(raw, TaskMemDeleter{});
    };
    const auto upper = parse(JoinPath(root, L"REPORT")), lower = parse(JoinPath(root, L"report"));
    const auto column = parse(JoinPath(root, L"REPORT"));
    PublishMillerNewRecord(upper.get(), column);
    Check(RecordedMillerNewFolder(upper.get()) != nullptr, "PRECONDITION: the record does not answer for its own folder");
    const bool wrong = RecordedMillerNewFolder(lower.get()) != nullptr;
    PublishMillerNewRecord(upper.get(), SharedPidl{});
    Check(!wrong, "the New record for REPORT answered for its case sibling report");
    std::cout << "PASS: the New record answers only for its own folder, not its case sibling\n";
}

// Files from "REPORT" and "report" selected together (both expanded inline,
// each holding a "same.txt"): the selection's Shell object names each file
// in its own folder, never one folder's twice.
static void TestCaseMixedParentsKeepEachFile(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-mixed-parents");
    InlineDirs::MakeFile(JoinPath(root,L"REPORT\\same.txt"));
    InlineDirs::MakeFile(JoinPath(root,L"report\\same.txt"));
    Live live(root,3);
    auto& s=live.state;
    Toggle(live,L"REPORT","expanding REPORT did not settle");
    Toggle(live,L"report","expanding report did not settle");
    const int upper=Row(live,L"REPORT\\same.txt"),lower=Row(live,L"report\\same.txt");
    if(upper<0 || lower<0) PrintRows(live);
    Check(upper>=0 && lower>=0,"PRECONDITION: both same.txt rows are not listed");
    SelectWithModifiers(s,upper,false,false);
    SelectWithModifiers(s,lower,true,false);
    Check(s.selectedFlags[size_t(upper)] && s.selectedFlags[size_t(lower)],"PRECONDITION: both rows are not selected");
    int count=0;
    AwaitSelectionIdentities(s);
    const auto data=InlineSelectionDataObject(s,&count);
    Check(data && count==2,"PRECONDITION: the selection has no Shell data object");
    // The file list a paste or a drop reads (CF_HDROP). Not
    // SHCreateShellItemArrayFromDataObject: it folds case itself and reads
    // "report\same.txt" as "REPORT\same.txt" from a correct object.
    FORMATETC format{CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM medium{};
    Check(SUCCEEDED(data->GetData(&format,&medium)),"PRECONDITION: the data object has no file list");
    std::vector<std::wstring> paths;
    const auto drop=static_cast<HDROP>(medium.hGlobal);
    for(UINT i=0,n=DragQueryFileW(drop,0xFFFFFFFF,nullptr,0);i<n;++i) {
        std::wstring path(DragQueryFileW(drop,i,nullptr,0),L'\0');
        DragQueryFileW(drop,i,path.data(),UINT(path.size()+1));
        paths.push_back(path);
    }
    ReleaseStgMedium(&medium);
    std::sort(paths.begin(),paths.end());
    std::vector<std::wstring> expected{live.Path(L"REPORT\\same.txt"),live.Path(L"report\\same.txt")};
    std::sort(expected.begin(),expected.end());
    if(paths!=expected) for(const auto& p:paths) std::cout<<"CASE item "<<Regression::Narrow(p)<<std::endl;
    Check(paths==expected,"a selection from both case-sibling folders named one folder's file twice");
    std::cout<<"PASS: a selection from both case-sibling folders keeps each file in its own folder\n";
}

// Explorer's view with "REPORT" selected does not verify an expectation of
// "report": the check that confirms a selection tells case siblings apart.
static void TestCaseVerifierTellsSiblingsApart(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-verifier");
    Live live(root,3);
    auto& s=live.state;
    Check(s.folderView && s.folder,"PRECONDITION: Explorer's view is not bound");
    // Explorer's own IDs for both, from its view.
    OwnedPidl upper,lower; int upperIndex=-1;
    int total=0; s.folderView->ItemCount(SVGIO_ALLVIEW,&total);
    for(int i=0;i<total;++i) {
        PITEMID_CHILD child=nullptr;
        if(FAILED(s.folderView->Item(i,&child)) || !child) continue;
        const auto name=NativeChildName(s.folder.Get(),child);
        if(name==L"REPORT") { upper.reset(reinterpret_cast<PIDLIST_ABSOLUTE>(child)); upperIndex=i; }
        else if(name==L"report") lower.reset(reinterpret_cast<PIDLIST_ABSOLUTE>(child));
        else CoTaskMemFree(child);
    }
    Check(upper && lower && upperIndex>=0,"PRECONDITION: Explorer's view does not list both siblings");
    Check(SUCCEEDED(s.folderView->SelectItem(upperIndex,SVSI_SELECT|SVSI_DESELECTOTHERS)),"PRECONDITION: select REPORT in Explorer's view");
    PidlSelection same; same.children.push_back(reinterpret_cast<PCUITEMID_CHILD>(upper.get()));
    Check(VerifyNativeSelection(s,same),"PRECONDITION: the selected REPORT does not verify");
    PidlSelection sibling; sibling.children.push_back(reinterpret_cast<PCUITEMID_CHILD>(lower.get()));
    Check(!VerifyNativeSelection(s,sibling),"Explorer's selected REPORT verified an expectation of report");
    std::cout<<"PASS: a selection check tells case siblings apart\n";
}

// A selection prepared for "report" does not authorize a command on the
// selected "REPORT" when "report" is gone (a case-only rename): the lookup
// that finds its row must not settle for the other spelling.
static void TestCasePreparedSelectionExact(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-prepared");
    Check(DeleteFileW(JoinPath(root,L"report\\lower.txt").c_str()) && RemoveDirectoryW(JoinPath(root,L"report").c_str()),
        "PRECONDITION: remove report");
    Live live(root,2);
    auto& s=live.state;
    const int upper=Row(live,L"REPORT");
    Check(upper>=0 && Row(live,L"report")<0,"PRECONDITION: only REPORT is listed");
    SelectWithModifiers(s,upper,false,false);
    PreparedNativeSelection prepared;
    prepared.viewToken=s.token; prepared.directoryToken=s.directoryToken; prepared.native=s.nativeHwnd;
    prepared.entries.push_back(s.entries[size_t(upper)]);
    Check(GpuSelectionMatches(s,prepared),"PRECONDITION: a selection prepared for REPORT does not match it");
    prepared.entries.front().path=live.Path(L"report");
    prepared.entries.front().name=L"report";
    Check(!GpuSelectionMatches(s,prepared),"a selection prepared for report authorized the selected REPORT");
    std::cout<<"PASS: a prepared selection matches only the item spelled exactly so\n";
}

// Cut of report (Explorer's CF_HDROP with a Move effect) marks report alone
// as cut, never its case sibling REPORT; the same path spelled with other
// case in its folders (a typed path) still marks report (audit 1.1.40 #28).
static void TestCaseCutDimsOnlyItself(const std::wstring& fixture) {
    using namespace CaseSensitive;
    const auto root=MakeRoot(fixture,L"case-cut");
    Live live(root,3);
    auto& s=live.state;
    const auto report=live.Path(L"report"), upper=live.Path(L"REPORT");
    Check(Row(live,L"report")>=0 && Row(live,L"REPORT")>=0,"PRECONDITION: both siblings are listed");
    // The folders above it in other case: the fixture's own folder name uppercased.
    std::wstring typed=report;
    const size_t leaf=typed.find_last_of(L'\\');
    CharUpperBuffW(typed.data(),DWORD(leaf));
    Check(typed!=report && !_wcsicmp(typed.c_str(),report.c_str()),"PRECONDITION: the typed spelling differs only in its folders' case");
    for(const auto& clipboard:{report,typed}) {
        Regression::Scope scope(clipboard==report ? "exact path" : "typed path");
        testClipboard.Seed(DROPEFFECT_MOVE,clipboard);
        RefreshClipboardItems(s);
        Check(s.clipboardIsCut && s.clipboardPaths.size()==1,"PRECONDITION: the cut was not read");
        Check(IsCutClipboardItem(s,report),"the cut folder is not shown as cut");
        Check(!IsCutClipboardItem(s,upper),"the cut folder's case sibling is shown as cut too");
    }
    testClipboard.SeedNonFiles(); RefreshClipboardItems(s);
    std::cout<<"PASS: a cut item is dimmed alone, not with its case sibling\n";
}

