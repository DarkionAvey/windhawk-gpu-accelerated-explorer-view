// Miller columns against the same folder opened directly: whatever the open
// folder's list does, a later column showing that folder must do too. One
// private folder is shown twice in real ExplorerBrowsers, as the first
// column (opened directly) and as a later column of its parent. Explorer's own
// native view of the folder is the independent order. Hooks are not installed
// in the regression process; their bodies run with substituted originals.
namespace MillerParity {
using namespace InlineLive;
struct MillerOn {
    bool previous=g_millerColumns.exchange(true);
    ~MillerOn() { g_millerColumns=previous; }
};
inline void PresentList(Live& live) {
    auto& s=live.state;
    ApplyViewLayout(s,{FVM_LIST,16},false,true);
    FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
}
inline int Row(ViewState& s,size_t column,const std::wstring& leaf) {
    ColumnBinding bound(s,column,true);
    for(int i=0;i<s.total && size_t(i)<s.entries.size();++i)
        if(!_wcsicmp(PathFindFileNameW(s.entries[size_t(i)].path.c_str()),leaf.c_str())) return i;
    return -1;
}
inline std::vector<std::wstring> Names(ViewState& s,size_t column) {
    ColumnBinding bound(s,column,true);
    std::vector<std::wstring> names;
    for(int i=0;i<s.total && size_t(i)<s.entries.size();++i) names.emplace_back(PathFindFileNameW(s.entries[size_t(i)].path.c_str()));
    return names;
}
// Explorer's own order of its view (the open folder), Office lock files
// left out as the mod leaves them out (office-lock-filtering).
inline std::vector<std::wstring> NativeOrder(Live& live) {
    ComPtr<IShellItemArray> items;
    Check(live.state.folderView && SUCCEEDED(live.state.folderView->Items(SVGIO_ALLVIEW|SVGIO_FLAG_VIEWORDER,IID_PPV_ARGS(&items))) && items,
        "PRECONDITION: Explorer's view did not list its items");
    std::vector<std::wstring> names;
    DWORD count=0; items->GetCount(&count);
    for(DWORD i=0;i<count;++i) {
        ComPtr<IShellItem> item; PWSTR name=nullptr;
        if(SUCCEEDED(items->GetItemAt(i,&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING,&name))) {
            if(!std::wstring_view(name).starts_with(L"~$")) names.emplace_back(name);
            CoTaskMemFree(name);
        }
    }
    return names;
}
inline bool SameNames(const std::vector<std::wstring>& a,const std::vector<std::wstring>& b,const char* what) {
    const bool same=a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),
        [](const std::wstring& x,const std::wstring& y) { return !_wcsicmp(x.c_str(),y.c_str()); });
    if(!same) {
        std::cout<<"PARITY "<<what<<" column="<<a.size()<<" expected="<<b.size()<<"\n";
        for(size_t i=0;i<std::max(a.size(),b.size());++i)
            std::cout<<"  "<<(i<a.size() ? Narrow(a[i]) : std::string("-"))<<" | "<<(i<b.size() ? Narrow(b[i]) : std::string("-"))<<"\n";
    }
    return same;
}
// root\alpha (MakeParityTree) as column 1 of root, and alpha opened directly.
struct Pair {
    MillerOn miller;
    std::wstring root, folder;
    Live nested, top;
    Pair(const std::wstring& fixture,const wchar_t* name) :
        root(MakeParityTree(fixture,name)), folder(JoinPath(root,L"alpha")),
        nested(root,ListedCount(root)), top(folder,ListedCount(folder)) {
        PresentList(nested); PresentList(top);
        const int row=Row(nested.state,0,L"alpha");
        Check(row>=0,"PRECONDITION: the folder is not listed in its parent's column");
        OpenMillerFolder(nested.state,0,row);
        nested.Settle("the folder's column did not list");
        top.Settle("the folder opened directly did not list");
        Check(nested.state.miller.columns.size()==2,"PRECONDITION: the folder did not open as a column");
    }
    std::wstring Scope() const { return nested.state.miller.columns[1].scope; }
};
} // namespace MillerParity

// Membership and order: a later column lists exactly what the folder opened
// directly lists, in Explorer's own order for that folder.
static void TestMillerParityOrder(const std::wstring& fixture) {
    using namespace MillerParity;
    Pair pair(fixture,L"miller-parity-order");
    const auto native=NativeOrder(pair.top);
    Check(SameNames(Names(pair.top.state,0),native,"first column vs Explorer"),
        "PRECONDITION: the folder opened directly does not show Explorer's order");
    Check(SameNames(Names(pair.nested.state,1),native,"later column vs Explorer"),
        "a later column's items or order differ from the same folder opened directly");
    std::cout<<"PASS: a later Miller column lists the folder's items in Explorer's own order\n";
}

// Sort by and Group by chosen in a column's menu (as Explorer resolves them:
// the clicked key first, Name breaking ties) order the column exactly as
// Explorer's own view orders the folder opened directly with the same sort,
// including where folders go ("follow Explorer" placement), and the open
// folder follows Explorer's sort the same way. Group by applies to that
// column only.
namespace MillerParity {
// Explorer's view re-orders after a sort change on its own thread turns and
// reports the new order with DShellFolderViewEvents' file-list enumeration
// completion (DISPID_FILELISTENUMDONE, measured at 1.1.29).
struct ViewEvents final : IDispatch {
    static constexpr DISPID kEnumerationDone = 201;
    unsigned enumerated = 0;
    ComPtr<IConnectionPoint> point; DWORD cookie = 0;
    explicit ViewEvents(IFolderView* view) {
        ComPtr<IShellView> shell; ComPtr<IDispatch> automation; ComPtr<IConnectionPointContainer> container;
        Check(SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&shell))) &&
            SUCCEEDED(shell->GetItemObject(SVGIO_BACKGROUND,IID_PPV_ARGS(&automation))) &&
            SUCCEEDED(automation.As(&container)) &&
            SUCCEEDED(container->FindConnectionPoint(DIID_DShellFolderViewEvents,&point)) &&
            SUCCEEDED(point->Advise(this,&cookie)),"PRECONDITION: Explorer's view events");
    }
    ~ViewEvents() { if(point) point->Unadvise(cookie); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(iid==IID_IUnknown || iid==IID_IDispatch || iid==DIID_DShellFolderViewEvents) { *out=this; return S_OK; }
        *out=nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* count) override { *count=0; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT,LCID,ITypeInfo**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID,LPOLESTR*,UINT,LCID,DISPID*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Invoke(DISPID id,REFIID,LCID,WORD,DISPPARAMS*,VARIANT*,EXCEPINFO*,UINT*) override {
        if(id==kEnumerationDone) ++enumerated;
        return S_OK;
    }
};
}
static void TestMillerParityArrangement(const std::wstring& fixture) {
    using namespace MillerParity;
    Pair pair(fixture,L"miller-parity-arrange");
    ComPtr<IFolderView2> native;
    Check(SUCCEEDED(pair.top.state.folderView.As(&native)) && native,"PRECONDITION: Explorer's view has no IFolderView2");
    ViewEvents events(pair.top.state.folderView.Get());
    const auto firstColumn=Names(pair.nested.state,0);
    struct Case { const char* name; std::vector<SORTCOLUMN> sort; };
    const std::vector<Case> cases{
        {"size ascending",{{PKEY_Size,SORT_ASCENDING},{PKEY_ItemNameDisplay,SORT_ASCENDING}}},
        {"size descending",{{PKEY_Size,SORT_DESCENDING},{PKEY_ItemNameDisplay,SORT_DESCENDING}}},
        {"date modified descending",{{PKEY_DateModified,SORT_DESCENDING},{PKEY_ItemNameDisplay,SORT_DESCENDING}}},
        {"type ascending",{{PKEY_ItemTypeText,SORT_ASCENDING},{PKEY_ItemNameDisplay,SORT_ASCENDING}}},
        {"type descending",{{PKEY_ItemTypeText,SORT_DESCENDING},{PKEY_ItemNameDisplay,SORT_DESCENDING}}},
        {"name descending",{{PKEY_ItemNameDisplay,SORT_DESCENDING}}}};
    for(const auto& c:cases) {
        Regression::Scope scope(c.name);
        const unsigned before=events.enumerated;
        Check(SUCCEEDED(native->SetSortColumns(c.sort.data(),int(c.sort.size()))),"PRECONDITION: Explorer did not take the sort");
        // Explorer's own completion of its re-ordered view.
        Check(Eventually([&] { pair.top.Pump(); return events.enumerated>before; },30000),
            "PRECONDITION: Explorer's view never reported its new order");
        const auto expected=NativeOrder(pair.top);
        // The open folder follows Explorer's sort, as it does in Explorer.
        RefreshSortFromExplorer(pair.top.state,true,true);
        pair.top.Settle("the open folder's re-sort did not complete");
        const bool topSame=SameNames(Names(pair.top.state,0),expected,"open folder vs Explorer");
        // No folder: the test never writes the user's saved view state.
        ApplyMillerArrangement(pair.nested.state,nullptr,pair.Scope(),c.sort,ShellGroupSpec{});
        pair.nested.Settle("the column's re-sort did not complete");
        const bool columnSame=SameNames(Names(pair.nested.state,1),expected,"column vs Explorer");
        Check(topSame,"the open folder's order differs from Explorer's own sort of it");
        Check(columnSame,"a later column's Sort by differs from Explorer's own sort of the folder");
        Check(SameNames(Names(pair.nested.state,0),firstColumn,"first column"),"a later column's Sort by re-ordered the first column");
    }
    // Group by Type: the column takes the grouping, the first column keeps its own.
    {
        Regression::Scope scope("group by type");
        ShellGroupSpec grouping; grouping.enabled=true; grouping.key=PKEY_ItemTypeText; grouping.ascending=true;
        ApplyMillerArrangement(pair.nested.state,nullptr,pair.Scope(),cases.back().sort,grouping);
        pair.nested.Settle("the column's grouping did not complete");
        bool grouped=false, firstGrouped=true;
        {
            ColumnBinding bound(pair.nested.state,1,true);
            grouped=pair.nested.state.grouping.enabled && SameKey(pair.nested.state.grouping.key,PKEY_ItemTypeText) &&
                !pair.nested.state.sections.empty();
        }
        {
            ColumnBinding bound(pair.nested.state,0,true);
            firstGrouped=pair.nested.state.grouping.enabled;
        }
        Check(grouped,"a later column's Group by was not applied to it");
        Check(!firstGrouped,"a later column's Group by grouped the first column");
    }
    std::cout<<"PASS: the open folder and a column's Sort by follow Explorer's own order of the folder; Group by applies to that column only\n";
}

// The same keys from the same item select and focus the same items in a later
// column as in the folder opened directly (arrows, Shift ranges, Ctrl focus
// moves, Ctrl+Space, Home/End), through the strip's own key routing; a folder
// selected by a key opens the same next column in both.
static void TestMillerParityKeyboard(const std::wstring& fixture) {
    using namespace MillerParity;
    Pair pair(fixture,L"miller-parity-keys");
    ModifierFixture::Session modifiers;
    const auto start=Names(pair.top.state,0).at(2);
    struct Side { Live& live; size_t column; };
    Side sides[]{{pair.nested,1},{pair.top,0}};
    for(auto& side:sides) {
        ActivateMillerColumn(side.live.state,int(side.column));
        ColumnBinding bound(side.live.state,side.column,true);
        SelectWithModifiers(side.live.state,Row(side.live.state,side.column,start),false,false);
    }
    const auto snapshot=[&](Side& side) {
        auto& s=side.live.state;
        std::vector<std::wstring> selected; std::wstring focus;
        const size_t column=MillerFocusColumn(s);
        ColumnBinding bound(s,column,true);
        for(size_t i=0;i<s.entries.size() && i<s.selectedFlags.size();++i)
            if(s.selectedFlags[i]) selected.emplace_back(PathFindFileNameW(s.entries[i].path.c_str()));
        if(s.selected>=0 && size_t(s.selected)<s.entries.size()) focus=PathFindFileNameW(s.entries[size_t(s.selected)].path.c_str());
        // Columns past the focused one (a selected folder opens one).
        return std::make_tuple(int(column)-int(side.column),selected,focus,s.miller.columns.size()-column);
    };
    struct Key { UINT key; bool control, shift; const char* name; };
    for(const Key& key:std::initializer_list<Key>{
            {VK_DOWN,false,false,"Down"},{VK_DOWN,false,true,"Shift+Down"},{VK_DOWN,false,true,"Shift+Down"},
            {VK_UP,false,true,"Shift+Up"},{VK_DOWN,true,false,"Ctrl+Down"},{VK_SPACE,true,false,"Ctrl+Space"},
            {VK_HOME,false,false,"Home"},{VK_END,false,true,"Shift+End"},{VK_END,false,false,"End"},
            {VK_UP,false,false,"Up"}}) {
        Regression::Scope scope(key.name);
        modifiers.keys[VK_CONTROL]=key.control ? 0x80 : 0; modifiers.keys[VK_SHIFT]=key.shift ? 0x80 : 0;
        for(auto& side:sides) {
            OverlayProc(side.live.state.hwnd,WM_KEYDOWN,key.key,0);
            OverlayProc(side.live.state.hwnd,WM_KEYUP,key.key,LPARAM(0xC0000000));
            side.live.Settle("the key's work did not complete");
        }
        const auto a=snapshot(sides[0]), b=snapshot(sides[1]);
        if(a!=b) {
            std::cout<<"PARITY keys after "<<key.name<<": column focus="<<Narrow(std::get<2>(a))<<" moved="<<std::get<0>(a)
                <<" open focus="<<Narrow(std::get<2>(b))<<" moved="<<std::get<0>(b)<<"\n";
            for(const auto& x:std::get<1>(a)) std::cout<<"  column selected "<<Narrow(x)<<"\n";
            for(const auto& x:std::get<1>(b)) std::cout<<"  open selected "<<Narrow(x)<<"\n";
        }
        Check(a==b,"keyboard selection in a later column differs from the folder opened directly");
    }
    std::cout<<"PASS: keys in a later Miller column select, focus and open exactly as in the folder opened directly\n";
}

// The status bar's idle "N items" (Explorer's _GetShellItemArrayView): the
// focused later column reports its own count, which is the count of the same
// folder opened directly; the first column keeps Explorer's own answer.
static void TestMillerParityStatusCount(const std::wstring& fixture) {
    using namespace MillerParity;
    Pair pair(fixture,L"miller-parity-status");
    auto& s=pair.nested.state;
    constexpr UINT kExplorerCount=0x7FFF; // Explorer's own answer, recognisable.
    struct Original {
        decltype(g_statusViewItemsOriginal) previous=std::exchange(g_statusViewItemsOriginal,
            [](void*,IFolderView*,IShellItemArray**,UINT* count) -> HRESULT { if(count) *count=kExplorerCount; return S_OK; });
        ~Original() { g_statusViewItemsOriginal=previous; }
    } original;
    // The overlay's attachment to Explorer's view window, as production makes
    // it on attach (hooks find their tab through it).
    struct Attach {
        HWND native, overlay;
        Attach(HWND n,HWND o) : native(n), overlay(o) { BindNativeViewInput(native,overlay); }
        ~Attach() { UnbindNativeViewInput(native,overlay); }
    } attach(s.nativeHwnd,s.hwnd);
    Check(NativeViewTab(s.folderView.Get())==&s,"PRECONDITION: Explorer's view does not resolve to its tab");
    const auto count=[&] {
        UINT n=0;
        Check(SUCCEEDED(StatusViewItemsHook(nullptr,s.folderView.Get(),nullptr,&n)),"the status count failed");
        return n;
    };
    ActivateMillerColumn(s,1);
    const UINT column=count();
    int direct=0;
    Check(SUCCEEDED(pair.top.state.folderView->ItemCount(SVGIO_ALLVIEW,&direct)),"PRECONDITION: Explorer's count of the folder");
    if(int(column)!=direct) std::cout<<"STATUS column="<<column<<" direct="<<direct<<"\n";
    Check(int(column)==direct,"the focused column's status count differs from the folder opened directly");
    ActivateMillerColumn(s,0);
    Check(count()==kExplorerCount,"the first column's status count was replaced");
    std::cout<<"PASS: the status bar counts the focused Miller column as the folder opened directly; the first column stays Explorer's\n";
}

// Loading: a large read-only Windows folder (WinSxS\Manifests, found through
// FOLDERID_Windows) opened as a Miller column takes at most 100 ms longer than
// the same folder opened as the open folder (Explorer's view and the mod's
// list, until both are complete). Medians of three after a warming load.
static void TestMillerParityLoadTime(const std::wstring&) {
    using namespace MillerParity;
    using namespace InlineSort;
    Regression::Claim(Regression::QuietCpu,"uncontended folder loading times");
    MillerOn miller;
    const auto large=FindLargeFolder();
    const auto small=SmallSibling(large);
    const int largeCount=ListedCount(large.path), smallCount=ListedCount(JoinPath(large.parent,small));
    const auto median=[](std::vector<double> times) { std::sort(times.begin(),times.end()); return times[times.size()/2]; };
    std::vector<double> topTimes, columnTimes;
    {
        Live top(JoinPath(large.parent,small),smallCount);
        PresentList(top);
        for(int i=0;i<4;++i) {
            LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
            top.host.Navigate(large.path,largeCount);
            top.Settle("the folder opened directly did not list");
            if(i) topTimes.push_back(Ms(started)); // The first load warms the caches.
            top.host.Navigate(JoinPath(large.parent,small),smallCount);
            top.Settle("the small folder did not list");
        }
    }
    {
        Live live(large.parent,ListedCount(large.parent));
        PresentList(live);
        auto& s=live.state;
        for(int i=0;i<4;++i) {
            const int row=Row(s,0,large.leaf);
            Check(row>=0,"PRECONDITION: the large folder is not listed in its parent's column");
            LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
            OpenMillerFolder(s,0,row);
            live.Settle("the large folder's column did not list");
            if(i) columnTimes.push_back(Ms(started));
            Check(s.miller.columns.size()==2 && Names(s,1).size()==size_t(largeCount),
                "the large folder's column does not list the folder");
            // Another folder replaces it (its listing is not kept warm).
            OpenMillerFolder(s,0,Row(s,0,small));
            live.Settle("the small folder's column did not list");
        }
    }
    const double top=median(topTimes), column=median(columnTimes);
    std::cout<<"PROFILE miller-load rows="<<largeCount<<" top-ms="<<top<<" column-ms="<<column<<" added-ms="<<column-top<<std::endl;
    Check(column-top<=100.,"a Miller column loads the folder more than 100 ms slower than opening it");
    std::cout<<"PASS: a large folder loads as a Miller column within 100 ms of opening it directly\n";
}

// "Enable logging": hook symbols that were not found are listed in a dialog
// captioned with Windows' own text for a missing procedure, and the dialog
// closes when the mod unloads. Without logging nothing is shown. Runs on a
// private desktop (a real message box).
static void TestMissingSymbolsDialog(const std::wstring&) {
    wchar_t desktop[256]{}; DWORD bytes=0;
    Check(GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,desktop,sizeof(desktop),&bytes),
        "missing symbols desktop");
    if(!std::wstring_view(desktop).starts_with(L"gpu-overlay-missing-symbols-")) {
        PrivateDesktopFixture::Run(L"missing-symbols",L"--test missing-symbols-dialog",60000);
        return;
    }
    struct Restore {
        bool perf=g_perf.exchange(false);
        ~Restore() { g_perf=perf; std::lock_guard lock(g_missingSymbolsMutex); g_missingSymbols.clear(); }
    } restore;
    { std::lock_guard lock(g_missingSymbolsMutex); g_missingSymbols.clear(); }
    HMODULE kernel=GetModuleHandleW(L"kernel32.dll");
    wchar_t path[MAX_PATH]{}; GetModuleFileNameW(kernel,path,MAX_PATH);
    const std::wstring expected=std::wstring(PathFindFileNameW(path))+L"!WindhawkRegressionMissingSymbol";
    NoteMissingSymbol(kernel,L"WindhawkRegressionMissingSymbol");
    {
        std::lock_guard lock(g_missingSymbolsMutex);
        Check(g_missingSymbols.size()==1 && g_missingSymbols[0]==expected,"the missing symbol was not recorded by module and name");
    }
    // Logging off: nothing shown.
    ReportMissingSymbols();
    Check(!g_missingSymbolsDialog,"the dialog was shown without logging");
    g_perf=true;
    ReportMissingSymbols();
    Check(g_missingSymbolsDialog && g_missingSymbolsDialogThread,"the dialog was not shown with logging");
    // The dialog's own window, once its thread has created it.
    HWND dialog=nullptr;
    Check(Eventually([&] {
        EnumThreadWindows(g_missingSymbolsDialogThread,[](HWND window,LPARAM found) -> BOOL {
            wchar_t name[16]{}; GetClassNameW(window,name,ARRAYSIZE(name));
            if(!wcscmp(name,L"#32770")) { *reinterpret_cast<HWND*>(found)=window; return FALSE; }
            return TRUE; },LPARAM(&dialog));
        return dialog!=nullptr;
    },10000),"the dialog window never appeared");
    PWSTR system=nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,nullptr,
        ERROR_PROC_NOT_FOUND,0,reinterpret_cast<PWSTR>(&system),0,nullptr);
    Check(system && *system,"PRECONDITION: Windows has no text for a missing procedure");
    const std::wstring caption(system); LocalFree(system);
    wchar_t title[512]{}; GetWindowTextW(dialog,title,ARRAYSIZE(title));
    Check(caption==title,"the dialog's caption is not Windows' own text for a missing procedure");
    wchar_t body[1024]{}; GetDlgItemTextW(dialog,0xFFFF,body,ARRAYSIZE(body));
    Check(std::wstring_view(body).find(expected)!=std::wstring_view::npos,"the dialog does not list the missing symbol");
    // Unload closes it and waits for its thread.
    CloseMissingSymbolsDialog();
    Check(!g_missingSymbolsDialog && !IsWindow(dialog),"unloading left the dialog open");
    std::cout<<"PASS: missing hook symbols are listed in a dialog with Windows' own caption, only with logging, closed on unload\n";
}

namespace MillerPrepared {
using namespace MillerParity;
// A parent with one folder of files, presented as Miller columns; the folder
// is opened as column 1 and its listing results are left in the tab's queue
// (Pump(false)) until the caller receives them.
struct Column {
    MillerOn miller;
    std::wstring root, folder;
    std::unique_ptr<Live> live;
    std::wstring scope;
    explicit Column(const std::wstring& fixture, const wchar_t* name) {
        root = JoinPath(fixture, name);
        folder = JoinPath(root, L"files");
        InlineDirs::MakeFolder(root);
        InlineDirs::MakeFolder(folder);
        for (int i = 0; i < 200; ++i) {
            wchar_t leaf[32]; swprintf_s(leaf, L"file%03d.txt", i);
            InlineDirs::MakeFile(JoinPath(folder, leaf));
        }
        live = std::make_unique<Live>(root, 1);
        PresentList(*live);
        auto& s = live->state;
        const int row = Row(s, 0, L"files");
        Check(row >= 0, "PRECONDITION: the folder is not listed in its parent's column");
        OpenMillerFolder(s, 0, row);
        Check(s.miller.path.size() == 1, "PRECONDITION: the folder did not open as a column");
        scope = s.miller.path[0];
    }
    // The column's final listing (its rows as the column presents them),
    // queued and not yet received.
    bool Queued(const std::function<void(InlineTreeResult&)>& take = {}) {
        auto& work = *live->state.background;
        ExclusiveSrwLock lock(work.directoryLock);
        for (auto& result : work.treeResults)
            if (result.scope == scope && result.presented) { if (take) take(result); return true; }
        return false;
    }
    void WaitQueued() {
        // The lane's own completion: its result is in the tab's queue.
        Check(Eventually([&] { live->Pump(false); return Queued(); }, 30000),
            "PRECONDITION: the column's listing never arrived");
    }
};
}

// The column's mutable rows come from the tab's lane: the refill moves them
// in, and the UI thread copies no row of the listing.
static void TestMillerColumnRowsFromLane(const std::wstring& fixture) {
    using namespace MillerPrepared;
    Column column(fixture, L"miller-rows-from-lane");
    auto& s = column.live->state;
    column.WaitQueued();
    // Every queued result of the column (a provisional order can come first):
    // the rows the column shows must be one of theirs.
    std::vector<std::pair<const Entry*, size_t>> lane;
    {
        ExclusiveSrwLock lock(s.background->directoryLock);
        for (auto& result : s.background->treeResults)
            if (result.scope == column.scope) {
                lane.push_back({result.paneRows.data(), result.paneRows.size()});
            }
    }
    ReceiveInlineTreeResults(s);
    const auto* node = FindInlineTreeScope(s, column.scope);
    Check(node && node->loaded && node->presented && node->presented->size() == 200,
        "PRECONDITION: the column's listing was not taken");
    ColumnBinding bound(s, 1, true);
    const bool taken = std::any_of(lane.begin(), lane.end(), [&](const auto& rows) {
        return rows.second == 200 && rows.first == s.entries.data(); });
    if (!taken) std::cout << "CASE column rows=" << s.entries.size() << " are none of the " << lane.size() << " queued results' rows" << std::endl;
    Check(taken,
        "the column copied its listing's rows on the UI thread instead of taking the lane's");
    Check(s.entries.size() == 200 && s.entries.front().treeDepth == 1 && !s.entries.front().treeExpanded,
        "the column's rows are not presented at its depth");
    std::cout << "PASS: a Miller column takes its rows from the tab's lane without a copy\n";
}

// A listing replaced before it is received (the folder listed again): its
// rows are freed on the tab's properties lane, not on the UI thread.
static void TestMillerStaleResultFreedOffThread(const std::wstring& fixture) {
    using namespace MillerPrepared;
    Column column(fixture, L"miller-stale-result");
    auto& s = column.live->state;
    column.WaitQueued();
    // The folder lists again (as a Shell report makes it): the queued result
    // now answers an older request.
    auto* node = FindInlineTreeScope(s, column.scope);
    Check(node != nullptr, "PRECONDITION: the column has no node");
    RequestInlineTreeNode(s, *node);
    // Probe: the stale result's prepared rows, released through a deleter
    // that records the releasing thread (the rows are the same).
    struct Release { std::atomic<DWORD> thread{0}; HANDLE done = CreateEventW(nullptr, TRUE, FALSE, nullptr); ~Release() { CloseHandle(done); } };
    auto release = std::make_shared<Release>();
    column.Queued([&](InlineTreeResult& result) {
        auto rows = new std::vector<Entry>(*result.presented);
        result.presented = std::shared_ptr<const std::vector<Entry>>(rows, [release](const std::vector<Entry>* p) {
            delete p; release->thread = GetCurrentThreadId(); SetEvent(release->done); });
    });
    const DWORD ui = GetCurrentThreadId();
    ReceiveInlineTreeResults(s);
    // Released on some thread: its own completion (the event), then judged once.
    Check(WaitForSingleObject(release->done, 30000) == WAIT_OBJECT_0, "the stale result's rows were never released");
    if (release->thread == ui) std::cout << "CASE the stale rows were released on the UI thread" << std::endl;
    Check(release->thread != ui, "a stale column listing's rows were freed on the UI thread");
    column.live->Settle("the column did not settle after its re-list");
    std::cout << "PASS: a stale column listing's rows are freed off the UI thread\n";
}
