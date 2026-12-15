#pragma once
// Grouped and sorted lists with expanded folders: each row is drawn where it
// is hit, in order, and moves from where it was. The changes are real file
// operations, Explorer's own sort and group commands, and the rename box.

namespace GroupLayoutFixture {
using InlineLive::Live;
using InlineLive::MakeFile;
using TreeWatchFixture::Grow;
using TreeWatchFixture::Move;

inline std::string Ascii(const std::wstring& text) {
    std::string out;
    for(const wchar_t ch:text) out.push_back(ch<128 ? char(ch) : '?');
    return out;
}
// The drawing lane's own list, fed as the lane is. Its rows are drawn where
// the window hits them, no two on one line, and no two headings are one group.
struct DrawnList {
    ViewState drawn;
    std::shared_ptr<PresentationLane> lane=std::make_shared<PresentationLane>();
    void Check(Live& live) {
        auto& s=live.state;
        const auto model=CapturePresentationModel(s);
        ::Check(model && model->active && model->directory,"PRECONDITION: the list publishes no rows to draw");
        lane->directory=model->directory.get();
        ::Check(ApplyPresentationModel(drawn,*model,lane),"PRECONDITION: the drawing lane refused the rows");
        std::set<std::wstring> groups;
        bool repeated=false,moved=drawn.total!=s.total;
        for(const auto& section:s.sections) repeated|=!groups.insert(section.key).second;
        // A line of a grid holds several items, each at its own left edge.
        std::set<std::pair<int,int>> lines;
        bool covered=false;
        for(int i=0;i<s.total && !moved;++i) {
            moved|=fabsf(DocumentRowTop(s,i)-DocumentRowTop(drawn,i))>.5f;
            covered|=!lines.insert({int(lroundf(DocumentRowTop(drawn,i))),int(lroundf(DocumentRowLeft(drawn,i)))}).second;
            moved|=fabsf(DocumentRowLeft(s,i)-DocumentRowLeft(drawn,i))>.5f;
        }
        if(repeated || moved || covered) for(int i=0;i<std::min(s.total,drawn.total);++i)
            std::cout<<"ROW "<<i<<" depth="<<s.entries[size_t(i)].treeDepth<<" "<<Ascii(s.entries[size_t(i)].name)
                <<" group="<<Ascii(s.entries[size_t(i)].groupKey)<<" hit="<<DocumentRowTop(s,i)<<" drawn="<<DocumentRowTop(drawn,i)<<std::endl;
        ::Check(!repeated,"one group shows under two headings");
        ::Check(!moved,"a row is drawn away from where it is hit");
        ::Check(!covered,"two rows are drawn on the same line");
    }
};
// Follows every row through each change of the layout, at the first instant of
// its motion: a row on screen starts where it was and is drawn until it is
// out of view; one from out of view does not start inside it.
struct RowWatch {
    struct Pose { float top=0.f; bool painted=false; };
    ViewState& s;
    std::map<std::wstring,Pose> before;
    unsigned long long revision=0;
    float scroll=0.f;
    explicit RowWatch(ViewState& state) : s(state) {}
    std::map<std::wstring,Pose> Now() const {
        const auto around=VisibleItemRows(s,float(kRowTransitionOverscan));
        std::set<int> painted(around.begin(),around.end());
        if(s.rowTransitionActive) for(size_t i=0;i<s.rowMotion.size();++i)
            painted.insert(s.groupingLayoutTransition ? s.rowMotion[i].newIndex : s.rowMotionFirst+int(i));
        std::map<std::wstring,Pose> poses;
        for(int i=0;i<s.total;++i) {
            const auto visual=LayoutRowVisual(s,i,s.rowTransitionActive ? 0.f : 1.f);
            poses[s.entries[size_t(i)].path]={visual.top,painted.contains(i) && visual.opacity>.05f};
        }
        return poses;
    }
    void Start() { StopRowTransition(s); Keep(Now()); }
    void Keep(std::map<std::wstring,Pose>&& now) { before=std::move(now); revision=s.rowSceneRevision; scroll=s.scrollNow; }
    void Look() {
        auto now=Now();
        // A smooth scroll moves the whole view, by itself.
        if(s.animationActive) return Keep(std::move(now));
        const float low=s.headerPx,high=low+float(ViewHeight(s));
        const auto shown=[&](float top) { return top+s.rowPx>low+1.f && top<high-1.f; };
        for(int i=0;i<s.total;++i) {
            const auto& path=s.entries[size_t(i)].path;
            const auto old=before.find(path);
            if(old==before.end()) continue;
            const auto& start=now[path];
            const bool was=old->second.painted && shown(old->second.top);
            const float end=LayoutRowVisual(s,i,1.f).top;
            const bool gone=was && !start.painted, jumped=was && fabsf(start.top-old->second.top)>1.f;
            const bool popped=!was && !shown(old->second.top) && shown(end) && shown(start.top);
            const bool raced=s.rowTransitionActive && start.painted && fabsf(end-start.top)>high-low+s.rowPx+1.f;
            if(gone || jumped || popped || raced)
                std::cout<<"ROW "<<Ascii(PathFindFileNameW(path.c_str()))<<" was="<<old->second.top<<" starts="<<start.top<<" ends="<<end
                    <<" scroll="<<scroll<<">"<<s.scrollNow<<" moving="<<s.rowTransitionActive<<std::endl;
            Check(!gone,"a row on screen vanished instead of moving to its new place");
            Check(!jumped,"a row on screen jumped instead of moving from its place");
            Check(!popped,"a row from out of view started inside the view");
            Check(!raced,"a row moves farther than the view, so it shows only for an instant");
        }
        Keep(std::move(now));
    }
};
inline FILETIME DaysAgo(int days) {
    FILETIME now{}; GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER time{{now.dwLowDateTime,now.dwHighDateTime}};
    time.QuadPart-=ULONGLONG(days)*864000000000ULL;
    return {time.LowPart,time.HighPart};
}
inline void Date(const std::wstring& path,int created,int accessed,int modified) {
    const HANDLE item=CreateFileW(path.c_str(),FILE_WRITE_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,nullptr);
    const auto c=DaysAgo(created),a=DaysAgo(accessed),m=DaysAgo(modified);
    const bool dated=item!=INVALID_HANDLE_VALUE && SetFileTime(item,&c,&a,&m);
    if(item!=INVALID_HANDLE_VALUE) CloseHandle(item);
    Check(dated,"PRECONDITION: date the item");
}
// Files over every date, size, letter and type group, with extensions that
// differ only in case.
inline void Fill(const std::wstring& folder,int count,int seed) {
    constexpr const wchar_t* extensions[]={L".txt",L".TXT",L".log",L".ini",L"",L".png"};
    constexpr int days[]={0,1,3,9,20,45,200,500,900};
    for(int i=0;i<count;++i) {
        const int k=i*7+seed;
        const auto path=JoinPath(folder,std::wstring(1,wchar_t(L'a'+k%23))+L"-"+std::to_wstring(i)+extensions[k%6]);
        MakeFile(path); Grow(path,DWORD(1+(k*k*37)%30000));
        Date(path,days[(k+2)%9],days[(k+5)%9],days[k%9]);
    }
}
// A list longer than its window, with folders expanded three levels deep.
struct List {
    Live live;
    ViewState& s=live.state;
    DrawnList drawn;
    RowWatch rows{s};
    static std::wstring Make(const std::wstring& fixture,const std::wstring& name) {
        const auto root=InlineLive::MakeTree(fixture,name.c_str());
        Fill(root,45,1); Fill(JoinPath(root,L"alpha"),6,3); Fill(JoinPath(root,L"alpha\\sub"),5,5);
        Fill(JoinPath(root,L"gamma\\inner"),5,8); Fill(JoinPath(root,L"beta"),3,4);
        Date(JoinPath(root,L"gamma"),9,9,9); Date(JoinPath(root,L"beta"),400,400,400);
        return root;
    }
    List(const std::wstring& fixture,const std::wstring& name) : live(Make(fixture,name),49) {
        s.startupAnimationsSuppressed=false;
        for(const auto* folder:{L"alpha",L"alpha\\sub",L"gamma",L"gamma\\inner",L"beta"}) live.Open(folder);
        live.Changed();
        Check(DocumentHeight(s)>2.f*float(ViewHeight(s)),"PRECONDITION: the list does not scroll far");
    }
    // Follows the rows while `act` runs and until it is answered.
    void Follow(const std::function<void()>& act) {
        rows.Start();
        act();
        rows.Look();
        live.Changed([&] { rows.Look(); });
        Judge();
    }
    void Judge() { live.CheckConsistent("after the change"); drawn.Check(live); }
    void Group(const PROPERTYKEY& key,bool ascending) {
        Check(SUCCEEDED(s.folderView->SetGroupBy(key,ascending)),"PRECONDITION: Explorer refused the grouping");
        ReconcileShellGrouping(s,true);
    }
    void Sort(const PROPERTYKEY& key,bool ascending) {
        const SORTCOLUMN column{key,ascending ? SORT_ASCENDING : SORT_DESCENDING};
        Check(SUCCEEDED(s.folderView->SetSortColumns(&column,1)),"PRECONDITION: Explorer refused the sort");
        RefreshSortFromExplorer(s,true,true,true);
    }
    void ScrollTo(int place) { SetScrollImmediate(s,float(place%std::max(1,int(MaxScrollPx(s))))); }
};
// The order the disk's own facts give: items of one folder, and in one group.
inline void CheckOrder(const ViewState& s,const PROPERTYKEY& key,bool ascending) {
    std::map<std::pair<std::wstring,bool>,std::wstring> last;
    for(const auto& e:s.entries) {
        auto& above=last[{InlineTreeParent(e.path)+L"|"+(e.treeDepth ? std::wstring() : e.groupKey),e.folder}];
        if(!above.empty()) {
            WIN32_FILE_ATTRIBUTE_DATA a{},b{};
            Check(GetFileAttributesExW(above.c_str(),GetFileExInfoStandard,&a) &&
                GetFileAttributesExW(e.path.c_str(),GetFileExInfoStandard,&b),"PRECONDITION: the shown items are on disk");
            int order=0;
            if(SameKey(key,PKEY_ItemNameDisplay)) order=StrCmpLogicalW(PathFindFileNameW(above.c_str()),PathFindFileNameW(e.path.c_str()));
            else if(SameKey(key,PKEY_DateModified)) order=CompareFileTime(&a.ftLastWriteTime,&b.ftLastWriteTime);
            else if(SameKey(key,PKEY_DateCreated)) order=CompareFileTime(&a.ftCreationTime,&b.ftCreationTime);
            else if(SameKey(key,PKEY_Size) && !e.folder) order=a.nFileSizeLow<b.nFileSizeLow ? -1 : a.nFileSizeLow>b.nFileSizeLow;
            const bool ordered=ascending ? order<=0 : order>=0;
            if(!ordered) std::cout<<"ORDER "<<Ascii(above)<<" before "<<Ascii(e.path)<<std::endl;
            Check(ordered,"the rows are not in the order of the sort");
        }
        above=e.path;
    }
}
} // namespace GroupLayoutFixture

// One grouping (none: PKEY_Null) with every sort, both ways: the order, where
// rows are drawn and how they move, after the choice and after saves, new and
// deleted files in the open folder and in expanded ones.
static void TestGroupLayoutSorts(const std::wstring& fixture,const PROPERTYKEY& group,const char* name) {
    using namespace GroupLayoutFixture;
    List list(fixture,L"group-layout-"+std::wstring(name,name+strlen(name)));
    auto& live=list.live;
    constexpr struct { const PROPERTYKEY* key; const char* name; } sorts[]={
        {&PKEY_ItemNameDisplay,"name"},{&PKEY_DateModified,"modified"},{&PKEY_ItemTypeText,"type"},{&PKEY_Size,"size"},
        {&PKEY_DateCreated,"created"},{&PKEY_DateAccessed,"accessed"},{&PKEY_FileExtension,"extension"},{&PKEY_FileOwner,"owner"}};
    const bool grouped=!SameKey(group,PKEY_Null);
    int step=0;
    for(const bool groupUp:{false,true}) {
        if(!grouped && groupUp) break;
        list.Follow([&] { list.Group(group,groupUp); });
        Check(list.s.sections.empty()!=grouped,"PRECONDITION: the list did not take the grouping");
        for(const auto& sort:sorts) for(const bool up:{false,true}) {
            Regression::Scope scope(std::string("group ")+name+(groupUp ? " up" : " down")+", sort "+sort.name+(up ? " up" : " down"));
            list.Follow([&] { list.Sort(*sort.key,up); });
            CheckOrder(list.s,*sort.key,up);
            list.ScrollTo(++step*97);
            { Regression::Scope what("a file saved in an expanded folder");
              list.Follow([&] { Grow(live.Path(step%2 ? L"alpha\\sub\\deep.txt" : L"gamma\\inner\\i.txt"),DWORD(100+step*991%40000)); }); }
            { Regression::Scope what("a file saved in the open folder");
              list.Follow([&] { Grow(live.Path(L"zeta.txt"),DWORD(100+step*577%40000)); }); }
            { Regression::Scope what(step%2 ? "files made" : "files deleted");
              list.Follow([&] {
                for(const auto* file:{L"alpha\\new.txt",L"mnew.log"}) {
                    if(step%2) MakeFile(live.Path(file));
                    else Check(DeleteFileW(live.Path(file).c_str()),"PRECONDITION: delete the file");
                }
              }); }
        }
    }
    std::cout<<"PASS: grouped by "<<name<<", every sort shows, draws and moves its rows in place\n";
}

// One grouping through the ways a user changes files: the rename box (files,
// an expanded folder, a change of case), renames by another program, an editor
// that writes the same file again, and one that replaces it.
static void TestGroupLayoutEdits(const std::wstring& fixture,const PROPERTYKEY& group,const char* name) {
    using namespace GroupLayoutFixture;
    List list(fixture,L"group-edits-"+std::wstring(name,name+strlen(name)));
    auto& live=list.live;
    auto& s=list.s;
    for(const auto* file:{L"one.log",L"two.log",L"alpha\\sub\\one.log",L"alpha\\sub\\two.log"}) {
        MakeFile(live.Path(file)); Date(live.Path(file),3,3,3);
    }
    live.Changed();
    list.Group(group,false); live.Settle("the grouping did not list");
    const auto rewrite=[&](const wchar_t* file,DWORD bytes) { // Notepad: the same file, emptied and written.
        const HANDLE item=CreateFileW(live.Path(file).c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        Check(item!=INVALID_HANDLE_VALUE && SetEndOfFile(item),"PRECONDITION: empty the file");
        const std::string text(bytes,'n'); DWORD written=0;
        const bool wrote=WriteFile(item,text.data(),bytes,&written,nullptr) && written==bytes;
        CloseHandle(item);
        Check(wrote,"PRECONDITION: write the file again");
    };
    const auto replace=[&](const wchar_t* file) {
        const auto fresh=live.Path(L"~edit.tmp");
        MakeFile(fresh); Grow(fresh,500);
        Check(ReplaceFileW(live.Path(file).c_str(),fresh.c_str(),nullptr,0,nullptr,nullptr),"PRECONDITION: replace the file");
    };
    for(const auto& sort:{PKEY_DateModified,PKEY_ItemNameDisplay}) {
        list.Sort(sort,false); live.Settle("the sort did not list");
        int step=0;
        const auto change=[&](const char* what,const std::function<void()>& act) {
            Regression::Scope scope(std::string(SameKey(sort,PKEY_DateModified) ? "sort modified, " : "sort name, ")+what);
            list.ScrollTo(++step*211);
            list.Follow(act);
        };
        const auto box=[&](const char* what,const wchar_t* item,const wchar_t* leaf) {
            change(what,[&] {
                // The box brings its row into view first.
                CenterRow(s,live.Row(item)); list.rows.Start();
                InlineLive::RenameSet(live,{item},InlineLive::RenameText(live.Path(item),leaf).c_str());
            });
            const auto renamed=JoinPath(InlineTreeParent(live.Path(item)),leaf);
            Check(std::any_of(s.entries.begin(),s.entries.end(),[&](const Entry& e) { return e.path==renamed; }),
                "the renamed item does not show under its new name");
        };
        const auto program=[&](const char* what,const wchar_t* from,const wchar_t* to) {
            change(what,[&] { Move(live.Path(from),live.Path(to)); });
            Check(live.Row(to)>=0,"the item another program renamed does not show under its new name");
        };
        change("a log in an expanded folder written again",[&] { rewrite(L"alpha\\sub\\one.log",77); });
        change("a log of the open folder written again",[&] { rewrite(L"one.log",9000); });
        change("the first log written again",[&] { rewrite(L"alpha\\sub\\one.log",30000); });
        change("a file in an expanded folder replaced",[&] { replace(L"gamma\\inner\\i.txt"); });
        change("a file of the open folder replaced",[&] { replace(L"zeta.txt"); });
        box("a nested file renamed in the box",L"alpha\\sub\\two.log",L"zlog.log");
        box("only its case",L"alpha\\sub\\zlog.log",L"ZLOG.log");
        box("its name given back",L"alpha\\sub\\ZLOG.log",L"two.log");
        box("an expanded folder renamed in the box",L"gamma",L"a gamma");
        change("a file in it written again",[&] { rewrite(L"a gamma\\inner\\i.txt",640); });
        box("that folder's name given back",L"a gamma",L"gamma");
        box("a file of the open folder renamed in the box",L"two.log",L"zz.log");
        program("that file renamed by a program",L"zz.log",L"two.log");
        program("a nested file renamed by a program",L"alpha\\sub\\two.log",L"alpha\\sub\\a.log");
        program("its name given back by a program",L"alpha\\sub\\a.log",L"alpha\\sub\\two.log");
        program("an expanded folder renamed by a program",L"alpha\\sub",L"alpha\\bus");
        change("a log written again after that",[&] { rewrite(L"one.log",50); });
        program("that folder's name given back",L"alpha\\bus",L"alpha\\sub");
    }
    std::cout<<"PASS: grouped by "<<name<<", renames and saves keep each row drawn in place\n";
}

// Extensions that differ only in case are two groups, each shown once.
static void TestGroupLayoutExtensionCase(const std::wstring& fixture) {
    using namespace GroupLayoutFixture;
    const auto root=InlineDirs::MakeTree(fixture,L"group-extension-case");
    for(const auto* file:{L"a1.txt",L"b1.TXT",L"c1.txt",L"d1.TXT",L"e1.txt"}) MakeFile(JoinPath(root,file));
    int listed=0;
    for([[maybe_unused]] const auto& item:std::filesystem::directory_iterator(root)) ++listed;
    Live live(root,listed);
    auto& s=live.state;
    for(const bool ascending:{true,false}) {
        Regression::Scope scope(ascending ? "ascending" : "descending");
        Check(SUCCEEDED(s.folderView->SetGroupBy(PKEY_FileExtension,ascending)),"PRECONDITION: Explorer refused the grouping");
        ReconcileShellGrouping(s,true);
        live.Settle("the grouping did not list");
        int lower=0,upper=0;
        for(const auto& section:s.sections) { lower+=section.key==L".txt"; upper+=section.key==L".TXT"; }
        Check(lower==1 && upper==1,"extensions that differ in case do not show as one group each");
    }
    std::cout<<"PASS: extensions that differ only in case are one group each\n";
}

// A later Miller column's re-sort moves its rows as the open folder's does.
static void TestGroupLayoutMillerSort(const std::wstring& fixture) {
    using namespace GroupLayoutFixture;
    MillerParity::Pair pair(fixture,L"group-layout-miller");
    auto& s=pair.nested.state;
    Fill(pair.folder,60,1);
    pair.nested.Changed();
    for(auto& column:s.miller.columns) column.motionStarted={}; // Its entrance has ended.
    ShellGroupSpec dates; dates.enabled=true; dates.key=PKEY_DateModified; dates.ascending=FALSE;
    for(const auto& group:{ShellGroupSpec{},dates}) for(const auto& key:{PKEY_ItemNameDisplay,PKEY_Size,PKEY_DateModified})
        for(const auto direction:{SORT_DESCENDING,SORT_ASCENDING}) {
            Regression::Scope scope(std::string(group.enabled ? "grouped" : "not grouped")+" key="+std::to_string(key.pid)+
                (direction==SORT_ASCENDING ? " up" : " down"));
            std::map<std::wstring,RowWatch::Pose> before;
            {
                ColumnBinding bound(s,1,true);
                Check(s.total>=60,"PRECONDITION: the column did not list the files");
                SetScrollImmediate(s,MaxScrollPx(s)*.5f);
                RowWatch rows(s); rows.Start(); before=rows.before;
            }
            ApplyMillerArrangement(s,nullptr,pair.Scope(),{SORTCOLUMN{key,direction}},group);
            pair.nested.Settle("the column's order did not list");
            ColumnBinding bound(s,1,true);
            RowWatch rows(s); rows.before=std::move(before);
            rows.Look();
        }
    std::cout<<"PASS: a later column's rows move from their places when its order changes\n";
}
