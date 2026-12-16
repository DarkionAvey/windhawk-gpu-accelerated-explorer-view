#pragma once
#include <condition_variable>
#include <thread>
// Sorts and groupings with expanded folders in windows from a few rows high to
// the whole list, at small, normal and large zoom, frame by frame on a held
// clock: rows never jump, also when listings arrive while rows still move or
// the view goes to another place by itself.

namespace ViewportLayout {
using namespace GroupLayoutFixture;
struct Frames {
    ViewState& s;
    LONGLONG frame=0;
    struct Pose { float top=0.f,left=0.f; bool painted=false; };
    std::map<std::wstring,Pose> last;
    float lastScroll=0.f;
    int lastView=0;
    float lastMax=0.f;
    float lastPad=0.f;
    explicit Frames(ViewState& state) : s(state) {
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        s.qpcFrequency=double(frequency.QuadPart); frame=frequency.QuadPart/125;
    }
    std::map<std::wstring,Pose> Now() const {
        const float progress=CurrentRowProgress(s);
        const auto around=VisibleItemRows(s,float(kRowTransitionOverscan));
        std::set<int> painted(around.begin(),around.end());
        if(s.rowTransitionActive) for(size_t i=0;i<s.rowMotion.size();++i)
            painted.insert(s.groupingLayoutTransition ? s.rowMotion[i].newIndex : s.rowMotionFirst+int(i));
        std::map<std::wstring,Pose> poses;
        for(int i=0;i<s.total;++i) {
            const auto visual=LayoutRowVisual(s,i,progress);
            poses[s.entries[size_t(i)].path]={visual.top,visual.left,painted.contains(i) && visual.opacity>.05f};
        }
        return poses;
    }
    void Restart() { last=Now(); lastScroll=s.scrollNow; lastView=ViewHeight(s); lastMax=MaxScrollPx(s); lastPad=ScrollBottomPadding(s); }
    // still: no time passed, so nothing on screen may move. Otherwise one 8 ms
    // frame, in which no row may cross more than about a third of the view,
    // past what the scroll itself moved the view in that frame.
    void Look(bool still) {
        auto now=Now();
        const float low=s.headerPx,high=low+float(ViewHeight(s));
        // The list's own sideways bar went away (its column got wider): a list
        // at its end comes back by the room the bar kept below the rows, with
        // no time passed, as when a window grows.
        const float shorter=lastMax-MaxScrollPx(s);
        const bool atEnd=shorter>0.f && s.scrollNow>=MaxScrollPx(s)-.5f && lastScroll-s.scrollNow<=shorter+.5f &&
            shorter<=lastPad-ScrollBottomPadding(s)+.5f;
        const float step=(still ? 1.f : (high-low+s.rowPx)*.35f+fabsf(s.scrollNow-lastScroll))+(atEnd && still ? lastScroll-s.scrollNow : 0.f);
        RECT client{};
        ViewClientRect(s,&client);
        const float wide=still ? 1.f : float(client.right-client.left)*.35f;
        const auto shown=[&](float top) { return top+s.rowPx>low+1.f && top<high-1.f; };
        for(const auto& [path,old]:last) {
            const auto found=now.find(path);
            if(found==now.end()) continue;
            const auto& at=found->second;
            const bool was=old.painted && shown(old.top),is=at.painted && shown(at.top);
            const bool leaving=old.top+s.rowPx<low+step || old.top>high-step;
            const bool gone=was && !at.painted && (shown(at.top) || !leaving);
            const bool jumped=was && at.painted && (fabsf(at.top-old.top)>step || fabsf(at.left-old.left)>wide);
            // A row that fades in where it already is (a new or renamed item) did not come from elsewhere.
            const bool popped=!was && is && at.top>low+step && at.top+s.rowPx<high-step && !(shown(old.top) && fabsf(at.top-old.top)<=step);
            if(gone || jumped || popped)
                std::cout<<"ROW "<<Ascii(PathFindFileNameW(path.c_str()))<<" was="<<old.left<<","<<old.top<<" now="<<at.left<<","<<at.top<<" still="<<still
                    <<" scroll="<<lastScroll<<"->"<<s.scrollNow<<" range="<<lastMax<<"->"<<MaxScrollPx(s)<<" view="<<lastView<<"->"<<ViewHeight(s)<<" target="<<s.scrollTarget<<" progress="<<CurrentRowProgress(s)<<std::endl;
            if(jumped || popped) {
                // Temporary (fails only under full-suite load): the row's motion record.
                int index=-1;
                for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].path==path) index=i;
                const RowMotion* motion=nullptr;
                for(size_t i=0;i<s.rowMotion.size();++i)
                    if((s.groupingLayoutTransition ? s.rowMotion[i].newIndex : s.rowMotionFirst+int(i))==index) motion=&s.rowMotion[i];
                RECT client{}; ViewClientRect(s,&client);
                std::cout<<"MOTION index="<<index<<" active="<<s.rowTransitionActive<<" grouping="<<s.groupingLayoutTransition
                    <<" first="<<s.rowMotionFirst<<" count="<<s.rowMotion.size()<<" oldScroll="<<s.rowTransitionOldScroll
                    <<" header="<<s.headerPx<<" row="<<s.rowPx<<" bottom="<<client.bottom<<" zoom="<<s.zoomLayoutTransition
                    <<" docTop="<<(index>=0 ? DocumentRowTop(s,index) : -1.f);
                if(motion) std::cout<<" oldTop="<<motion->oldTop<<" oldHeight="<<motion->oldHeight<<" entering="<<motion->entering;
                std::cout<<" from0="<<(index>=0 ? LayoutRowVisual(s,index,0.f).top : 0.f)
                    <<" to1="<<(index>=0 ? LayoutRowVisual(s,index,1.f).top : 0.f)<<std::endl;
            }
            Check(!gone,"a row on screen vanished");
            Check(!jumped,still ? "a row on screen jumped when a listing arrived" : "a row raced through the view in one frame");
            Check(!popped,"a row appeared in the middle of the view");
        }
        last=std::move(now);
        lastScroll=s.scrollNow;
        lastView=ViewHeight(s);
        lastMax=MaxScrollPx(s);
        lastPad=ScrollBottomPadding(s);
    }
    // What a drawn frame does to the motion: its clock starts with the first one.
    void Drawn() {
        if(!s.rowTransitionActive) return;
        if(!s.rowTransitionStartedQpc.QuadPart) {
            s.rowTransitionStartedQpc=AnimationClockFixture::instant; s.rowTransitionPresentedProgress=0.f;
            return;
        }
        s.rowTransitionPresentedProgress=LayoutTransitionProgress(s,true,s.rowTransitionStartedQpc);
        if(s.rowTransitionPresentedProgress>=1.f) StopRowTransition(s);
    }
    void Advance(int frames) {
        for(int i=0;i<frames && (s.rowTransitionActive || s.animationActive);++i) {
            AnimationClockFixture::instant.QuadPart+=frame; AdvanceAnimationFrame(s,false); Drawn(); Look(false);
        }
    }
    // The window `width` x `height`, then Details at `size` (a zoom) or
    // Explorer's own `mode` at icon `size`, as its View menu sets it.
    void Present(InlineLive::Live& live,int width,int height,UINT mode,int size) {
        Check(SetWindowPos(s.hwnd,nullptr,0,0,width,height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"PRECONDITION: resize");
        UpdateMetrics(s); UpdateColumns(s); ClampScroll(s);
        if(mode==FVM_DETAILS) BeginAnimatedZoom(s,size);
        else {
            Check(SUCCEEDED(s.folderView->SetViewModeAndIconSize(FOLDERVIEWMODE(mode),size)),"PRECONDITION: Explorer refused the view");
            live.Pump();
            FolderViewMode observed;
            Check(ReadNativeViewMode(s,observed) && observed.mode==mode,"PRECONDITION: the view did not change");
            ApplyViewLayout(s,observed,false);
            s.directoryModePinned=true;
            Check(mode==FVM_CONTENT || s.gridView,"PRECONDITION: the mod did not show the icons as a grid");
        }
        for(int i=0;i<60 && s.zoomAnimating;++i) { AnimationClockFixture::instant.QuadPart+=frame; AdvanceAnimationFrame(s,false); }
        Check(!s.zoomAnimating && ViewHeight(s)<=height,"PRECONDITION: the zoom did not end"); // No header in a grid.
        live.Changed();
        Finish();
    }
    void Finish() {
        last.clear(); Advance(100);
        Check(!s.rowTransitionActive && !s.animationActive,"the motion did not end");
    }
};
}

// part: a third of the groupings (none, type, accessed / name, size, extension
// / modified, created, owner) in one direction, each with every sort, both ways.
static void TestViewportLayout(const std::wstring& fixture,int height,int zoom,int part,bool groupUp,UINT mode=FVM_DETAILS,int width=1000) {
    using namespace ViewportLayout;
    Regression::Scope size("window="+std::to_string(height)+" zoom="+std::to_string(zoom));
    List list(fixture,L"viewport-layout-"+std::to_wstring(mode)+L"-"+std::to_wstring(width)+L"-"+std::to_wstring(height)+L"-"+
        std::to_wstring(zoom)+(groupUp ? L"-up" : L"-down"));
    auto& live=list.live;
    auto& s=list.s;
    AnimationClockFixture::Freeze clock;
    live.keepMotion=true;
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    Frames frames(s);
    frames.Present(live,width,height,mode,zoom);
    constexpr struct { const PROPERTYKEY* key; const char* name; } keys[]={{&PKEY_Null,"none"},
        {&PKEY_ItemNameDisplay,"name"},{&PKEY_DateModified,"modified"},{&PKEY_ItemTypeText,"type"},{&PKEY_Size,"size"},
        {&PKEY_DateCreated,"created"},{&PKEY_DateAccessed,"accessed"},{&PKEY_FileExtension,"extension"},{&PKEY_FileOwner,"owner"}};
    const auto change=[&](const std::string& what,const std::function<void()>& act) {
        Regression::Scope scope(what);
        frames.Finish(); frames.Restart();
        act(); frames.Look(true);
        // Frames are drawn between the listings as they arrive.
        live.Changed([&] { frames.Look(true); frames.Advance(1); });
        frames.Look(true); frames.Advance(100);
        list.Judge();
    };
    int step=0;
    for(size_t g=size_t(part);g<std::size(keys);g+=3) {
        Regression::Scope group(std::string("group ")+keys[g].name+(groupUp ? " up" : " down"));
        change("grouping",[&] { list.Group(*keys[g].key,groupUp); });
        for(size_t k=1;k<std::size(keys);++k) for(const bool up:{false,true}) {
            const auto sort=std::string("sort ")+keys[k].name+(up ? " up" : " down");
            ++step;
            // With a current item, which a sort brings into view, and without.
            if(step%3==0) Select(s,(step*13)%s.total,false);
            else if(step%3==1) { s.selectedFlags.Fill(0); s.selected=s.anchor=-1; }
            list.ScrollTo(step*157);
            change(sort,[&] { list.Sort(*keys[k].key,up); });
            list.ScrollTo(step*97);
            change(sort+", a file saved",[&] { Grow(live.Path(step%2 ? L"alpha\\sub\\deep.txt" : L"zeta.txt"),DWORD(100+step*991%40000)); });
            change(sort+" chosen while rows move",[&] { list.Sort(*keys[1+k%8].key,up); frames.Advance(6); list.Sort(*keys[k].key,up); });
        }
    }
    std::cout<<"PASS: "<<height<<" px window, zoom "<<zoom<<": rows never jump through "<<step<<" arrangements\n";
}

namespace ViewportLayout {
// The names a folder holds on disk.
inline std::set<std::wstring> OnDisk(const std::wstring& folder) {
    std::set<std::wstring> names;
    WIN32_FIND_DATAW found{};
    const HANDLE find=FindFirstFileW(JoinPath(folder,L"*").c_str(),&found);
    if(find==INVALID_HANDLE_VALUE) return names;
    do if(wcscmp(found.cFileName,L".") && wcscmp(found.cFileName,L"..")) names.insert(found.cFileName);
    while(FindNextFileW(find,&found));
    FindClose(find);
    return names;
}
// Other programs, each on its own thread: a writer makes, saves and renames
// files, a deleter deletes them, and an undo puts the deleted ones back, last
// first, as Ctrl+Z does. Explorer's delete moves an item to the Recycle Bin of
// its volume and its undo moves it back; here the bin is a private folder on
// the fixture's volume, so the user's Recycle Bin is not touched. The view's
// thread lets them go at random moments, also from inside its own message
// handling, so their changes land while the mod handles others, and at the
// same time as each other. They touch only their own files (zz-* and 0zz-*,
// which sort before and after the fixture's names, a to w): a move, a copy,
// a new folder with files, a folder deleted for good, too.
struct Actors {
    enum Kind { writer, deleter, undo, kinds };
    std::mutex lock;
    std::condition_variable wake,idle;
    std::vector<std::wstring> folders;
    std::vector<std::pair<std::wstring,std::wstring>> bin; // Where an item was, where it is held.
    std::wstring binFolder;
    int pending[kinds]{},busy=0,done[kinds]{},named=0,budget=0;
    bool calm=false; // The view's thread only.
    bool stop=false;
    unsigned random;
    std::thread threads[kinds];
    explicit Actors(const std::wstring& root,unsigned seed) : binFolder(root+L"-bin"),random(seed*747796405u+1u) {
        InlineDirs::MakeFolder(binFolder);
        for(int k=0;k<kinds;++k) threads[k]=std::thread([this,k] { Run(Kind(k)); });
    }
    ~Actors() {
        {
            std::lock_guard guard(lock);
            stop=true;
        }
        wake.notify_all();
        for(auto& thread:threads) thread.join();
    }
    static bool Mine(const std::wstring& path) {
        const wchar_t* leaf=PathFindFileNameW(path.c_str());
        return !_wcsnicmp(leaf,L"zz-",3) || !_wcsnicmp(leaf,L"0zz-",4);
    }
    void Where(std::vector<std::wstring> now) {
        std::lock_guard guard(lock);
        folders=std::move(now);
    }
    // The view's thread: a few of them go now (sometimes all three at once).
    // At most `allowed` more jolts before the next Allow: the changes they make
    // wake the view, and the view must come to rest.
    void Allow(int allowed) { budget=allowed; calm=false; }
    void Jolt() {
        if(calm || budget<=0) return;
        random^=random<<13; random^=random>>17; random^=random<<5;
        if(random%5) return;
        --budget;
        {
            std::lock_guard guard(lock);
            for(int k=0;k<kinds;++k) if(random>>(4+k)&1) ++pending[k];
        }
        wake.notify_all();
    }
    // One of each goes now (`count` times), whatever the random moment.
    void Go(int count=1) {
        {
            std::lock_guard guard(lock);
            for(auto& wanted:pending) wanted+=count;
        }
        wake.notify_all();
    }
    // Nothing more goes, and nothing is still on its way.
    void Quiet() {
        calm=true;
        std::unique_lock guard(lock);
        for(auto& count:pending) count=0;
        idle.wait(guard,[&] { return !busy; });
    }
    int Done() {
        std::lock_guard guard(lock);
        return done[writer]+done[deleter]+done[undo];
    }
    void Run(Kind kind) {
        unsigned own=random+unsigned(kind)*2891336453u;
        const auto chance=[&](unsigned n) { own^=own<<13; own^=own>>17; own^=own<<5; return own%n; };
        for(;;) {
            std::wstring folder,elsewhere;
            int name=0;
            std::pair<std::wstring,std::wstring> back;
            {
                std::unique_lock guard(lock);
                wake.wait(guard,[&] { return stop || pending[kind]>0; });
                if(stop) return;
                --pending[kind];
                if(kind==undo) {
                    if(bin.empty()) continue;
                    back=bin.back();
                    bin.pop_back();
                } else if(folders.empty()) continue;
                else {
                    folder=folders[chance(unsigned(folders.size()))];
                    elsewhere=folders[chance(unsigned(folders.size()))];
                }
                name=++named;
                ++busy;
            }
            bool did=false;
            // New names sort before the fixture's (0zz-) or after them (zz-).
            const std::wstring lead=chance(2) ? L"0zz-" : L"zz-";
            std::vector<std::wstring> mine;
            for(const auto& item:OnDisk(folder)) if(Mine(item)) mine.push_back(JoinPath(folder,item));
            if(kind==undo) {
                did=MoveFileW(back.second.c_str(),back.first.c_str());
                if(!did) DeleteFileW(back.second.c_str()); // Its folder went away: the undo fails, as Explorer's would.
            } else if(kind==deleter) {
                if(!mine.empty()) {
                    const auto& path=mine[chance(unsigned(mine.size()))];
                    const auto hold=JoinPath(binFolder,std::to_wstring(name)+L"-"+PathFindFileNameW(path.c_str()));
                    did=MoveFileW(path.c_str(),hold.c_str());
                    if(did) {
                        std::lock_guard guard(lock);
                        bin.emplace_back(path,hold);
                    }
                }
            } else {
                const unsigned what=mine.empty() ? 0 : chance(8);
                if(what==4) {
                    // Moved to another shown folder (or kept, if that is this one).
                    const auto& path=mine[chance(unsigned(mine.size()))];
                    did=MoveFileW(path.c_str(),JoinPath(elsewhere,PathFindFileNameW(path.c_str())).c_str());
                } else if(what==5) {
                    // Copied.
                    const auto& path=mine[chance(unsigned(mine.size()))];
                    did=CopyFileW(path.c_str(),JoinPath(folder,lead+std::to_wstring(name)+L"-c.txt").c_str(),TRUE);
                } else if(what==6) {
                    // A new folder with files in it.
                    const auto made=JoinPath(folder,lead+std::to_wstring(name)+L"-d");
                    if(CreateDirectoryW(made.c_str(),nullptr)) {
                        did=true;
                        for(int i=0;i<2;++i) {
                            const HANDLE file=CreateFileW(JoinPath(made,L"f"+std::to_wstring(i)+L".txt").c_str(),GENERIC_WRITE,
                                FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,CREATE_NEW,0,nullptr);
                            if(file!=INVALID_HANDLE_VALUE) CloseHandle(file);
                        }
                    }
                } else if(what==7) {
                    // A folder of theirs deleted for good, with what it holds.
                    for(const auto& path:mine)
                        if(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_DIRECTORY) {
                            std::error_code error;
                            did=std::filesystem::remove_all(path,error)>0 && !error;
                            break;
                        }
                } else if(what<2) {
                    // A new file, and sometimes a burst of several at once.
                    const int count=1+int(chance(3));
                    for(int i=0;i<count;++i) {
                        const auto path=JoinPath(folder,lead+std::to_wstring(name)+L"-"+std::to_wstring(i)+L".txt");
                        const HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,CREATE_NEW,0,nullptr);
                        if(file!=INVALID_HANDLE_VALUE) { did=true; CloseHandle(file); }
                    }
                } else {
                    const auto& path=mine[chance(unsigned(mine.size()))];
                    if(what==2) {
                        // Saved: the content grows.
                        const HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,0,nullptr);
                        if(file!=INVALID_HANDLE_VALUE) {
                            const std::string text(size_t(64+chance(4000)),'x');
                            DWORD wrote=0;
                            did=WriteFile(file,text.data(),DWORD(text.size()),&wrote,nullptr);
                            CloseHandle(file);
                        }
                    } else did=MoveFileW(path.c_str(),JoinPath(folder,lead+std::to_wstring(name)+L"-r.txt").c_str());
                }
            }
            {
                std::lock_guard guard(lock);
                if(did) ++done[kind];
                if(!--busy) idle.notify_all();
            }
        }
    }
};
// What the view lists is what the disk holds: the open folder's own rows and
// every expanded folder's. A change that was missed, or an item that stays
// after it went away, fails here.
inline void CheckListed(ViewState& s,const char* when) {
    Regression::Scope scope(when);
    const auto compare=[&](const std::wstring& folder,const std::set<std::wstring>& listed) {
        const auto disk=OnDisk(folder);
        for(const auto& name:disk) if(!listed.contains(name)) std::cout<<"LISTED "<<Ascii(folder)<<" misses "<<Ascii(name)<<std::endl;
        for(const auto& name:listed) if(!disk.contains(name)) std::cout<<"LISTED "<<Ascii(folder)<<" shows gone "<<Ascii(name)<<std::endl;
        Check(listed==disk,"the view does not list what the folder holds");
    };
    std::set<std::wstring> roots;
    for(const auto& entry:s.entries) if(!entry.treeDepth) roots.insert(PathFindFileNameW(entry.path.c_str()));
    compare(s.folderPath,roots);
    for(const auto& node:s.inlineTree) {
        if(!node.loaded) continue;
        std::set<std::wstring> listed;
        for(const auto& entry:node.children) listed.insert(PathFindFileNameW(entry.path.c_str()));
        compare(node.path,listed);
    }
}
}
namespace MillerChain { inline void CheckChain(ViewState& s,const char* when); }

// The user turns the wheel one notch each 100 ms to the end of the list and back three times, while
// other programs save, rename and delete items in view and make new ones in an
// expanded folder. Three more programs (Actors) make, delete and restore
// files at the same time, also while the mod handles a change. Frame by
// frame on a held clock, rows never jump; once they stop, the view lists
// exactly what each folder holds.
static void TestScrollSweep(const std::wstring& fixture,int height,int zoom,const PROPERTYKEY& group,const char* name,
    UINT mode=FVM_DETAILS,int width=1000) {
    using namespace ViewportLayout;
    Regression::Scope size("window="+std::to_string(height)+" zoom="+std::to_string(zoom)+" grouped by "+name);
    List list(fixture,L"scroll-sweep-"+std::to_wstring(mode)+L"-"+std::to_wstring(width)+L"-"+std::to_wstring(height)+L"-"+
        std::to_wstring(zoom)+L"-"+std::wstring(name,name+strlen(name)));
    auto& live=list.live;
    auto& s=list.s;
    AnimationClockFixture::Freeze clock;
    live.keepMotion=true;
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    Frames frames(s);
    frames.Present(live,width,height,mode,zoom);
    list.Group(group,true);
    list.Sort(PKEY_ItemNameDisplay,true);
    live.Changed();
    frames.Finish();
    SetScrollImmediate(s,0.f);
    s.selectedFlags.Fill(0); s.selected=s.anchor=-1;
    Check(MaxScrollPx(s)>float(ViewHeight(s)),"PRECONDITION: the list is not longer than two views");
    frames.Restart();
    Actors actors(live.root,unsigned(height*31+zoom+mode));
    actors.Where({live.root,live.Path(L"alpha"),live.Path(L"alpha\\sub"),live.Path(L"gamma\\inner"),live.Path(L"beta")});
    // One drawn 8 ms frame.
    const auto frame=[&] {
        actors.Jolt();
        AnimationClockFixture::instant.QuadPart+=frames.frame; AdvanceAnimationFrame(s,false); frames.Drawn(); frames.Look(false);
    };
    // The other programs stop; the mod answers what they did.
    const auto quiet=[&](const char* when) {
        actors.Quiet();
        live.Changed([&] { frames.Look(true); frame(); });
        CheckListed(s,when);
        list.Judge();
    };
    // The file nearest the middle of the view, from the open folder or an expanded one.
    const auto shownFile=[&]() -> std::wstring {
        const float middle=s.scrollNow+float(ViewHeight(s))*.5f;
        int best=-1;
        for(int i=0;i<s.total;++i) if(!s.entries[size_t(i)].folder && !Actors::Mine(s.entries[size_t(i)].path) &&
            (best<0 || fabsf(DocumentRowTop(s,i)-middle)<fabsf(DocumentRowTop(s,best)-middle))) best=i;
        return best<0 ? std::wstring() : s.entries[size_t(best)].path;
    };
    RECT client{};
    GetClientRect(s.hwnd,&client);
    POINT middle{client.right/2,client.bottom/2};
    ClientToScreen(s.hwnd,&middle);
    int down=1,ends=0,changes=0;
    // A bound only: six passes, each with twice the notches the length needs
    // (the length now: the other programs add files while the list scrolls).
    const auto ticks=[&] { return 12*int(MaxScrollPx(s)/std::max(1.f,WheelTravel(s,false)))+60; };
    for(int tick=0;tick<ticks() && ends<6;++tick) {
        Regression::Scope at("scroll="+std::to_string(int(s.scrollNow))+(down>0 ? " down" : " up"));
        actors.Allow(3);
        // One wheel notch to the mod's window procedure, as the mouse sends it; it
        // picks the distance and the easing.
        OverlayProc(s.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-down*WHEEL_DELTA))),MAKELPARAM(middle.x,middle.y));
        if(down>0 ? s.scrollTarget>=MaxScrollPx(s) : s.scrollTarget<=0.f) { down=-down; ++ends; }
        if(tick%2==1) {
            const auto path=shownFile();
            Check(!path.empty(),"PRECONDITION: no file in the list");
            ++changes;
            Regression::Scope what(std::to_string(changes%4)+" "+Ascii(PathFindFileNameW(path.c_str())));
            frames.Look(true);
            if(changes%4==0) Grow(path,DWORD(100+changes*991%40000));
            else if(changes%4==1) Check(MoveFileW(path.c_str(),JoinPath(InlineTreeParent(path),L"~"+std::wstring(PathFindFileNameW(path.c_str()))).c_str()),
                "PRECONDITION: rename the file");
            else if(changes%4==2) Check(DeleteFileW(path.c_str()),"PRECONDITION: delete the file");
            else MakeFile(live.Path((changes%8==3 ? L"alpha\\sub\\new-" : L"new-")+std::to_wstring(changes)+L".txt"));
            frames.Look(true);
            // The scroll goes on while the listings arrive.
            live.Changed([&] { frames.Look(true); frame(); });
            list.Judge();
            if(changes%8==0) quiet("after the other programs stopped");
        }
        for(int f=0;f<12;++f) frame();
    }
    Check(ends==6,"the scroll did not go to both ends of the list three times");
    quiet("at the end");
    Check(actors.Done()>=12,"PRECONDITION: the other programs changed too little");
    std::cout<<"PASS: "<<height<<" px window, zoom "<<zoom<<", grouped by "<<name<<": rows never jump through "<<changes<<" changes and "
        <<actors.Done()<<" by other programs at the same time while scrolling\n";
}

// A folder with many more items than the view holds is expanded near the top
// of the view. Its items that end in view unfold from it; those that end below
// the view are never on screen, so none of them is drawn sliding there over
// the others.
static void TestExpandManyItems(const std::wstring& fixture) {
    using namespace ViewportLayout;
    const auto root=InlineLive::MakeTree(fixture,L"expand-many");
    Fill(root,30,1);
    Fill(JoinPath(root,L"alpha"),90,3);
    Live live(root,34); // The 30 files and the tree's own 4 items.
    auto& s=live.state;
    s.startupAnimationsSuppressed=false;
    AnimationClockFixture::Freeze clock;
    live.keepMotion=true;
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    const int folder=live.Row(L"alpha");
    Check(folder>=0,"PRECONDITION: the folder is not listed");
    SetScrollImmediate(s,std::max(0.f,DocumentRowTop(s,folder)-s.rowPx));
    Frames frames(s);
    frames.Restart();
    live.Open(L"alpha");
    Check(s.rowTransitionActive,"PRECONDITION: the expansion did not move the rows");
    Check(DocumentRowTop(s,folder+90)-s.scrollNow>2.f*float(ViewHeight(s)),"PRECONDITION: the folder's items fit in the view");
    frames.Look(true);
    const float low=s.headerPx,high=low+float(ViewHeight(s));
    for(int i=0;i<100 && s.rowTransitionActive;++i) {
        AnimationClockFixture::instant.QuadPart+=frames.frame;
        AdvanceAnimationFrame(s,false);
        frames.Drawn();
        frames.Look(false);
        const float progress=CurrentRowProgress(s);
        std::map<int,std::wstring> lines;
        for(size_t m=0;m<s.rowMotion.size() && s.rowTransitionActive;++m) {
            const int row=s.groupingLayoutTransition ? s.rowMotion[m].newIndex : s.rowMotionFirst+int(m);
            const auto visual=LayoutRowVisual(s,row,progress);
            if(visual.opacity<.5f || visual.height<s.rowPx*.9f || visual.top+visual.height<=low || visual.top>=high) continue;
            const auto [at,added]=lines.emplace(int(lroundf(visual.top)),s.entries[size_t(row)].name);
            if(!added) std::cout<<"OVER "<<Ascii(at->second)<<" and "<<Ascii(s.entries[size_t(row)].name)<<" at "<<visual.top
                <<" progress="<<progress<<std::endl;
            Check(added,"rows are drawn one over the other");
        }
    }
    Check(!s.rowTransitionActive,"the motion did not end");
    std::cout<<"PASS: a folder of 90 items expands with no rows drawn over each other\n";
}

// Miller columns: three long columns on a strip wider than the window. The
// wheel turns a notch each 100 ms over each column in turn, up and down its
// list, and Shift+wheel moves the strip sideways, to its ends and back, while
// the open folder's sort changes and other programs save, rename and delete
// items in the columns and make new ones. Frame by frame on a held clock, no
// row of any column jumps, vanishes or appears in the middle of its column,
// and no column jumps sideways past what the strip itself moved. Three more
// programs (Actors) make, delete and restore files in the columns at the same
// time; once they stop, each column lists exactly what its folder holds.
static void TestMillerSweep(const std::wstring& fixture,int width,int height,const PROPERTYKEY& group,const char* name) {
    using namespace ViewportLayout;
    Regression::Scope size("window="+std::to_string(width)+"x"+std::to_string(height)+" grouped by "+name);
    MillerParity::MillerOn miller;
    ModifierFixture::Session modifiers;
    const auto root=InlineLive::MakeTree(fixture,(L"miller-sweep-"+std::to_wstring(width)+L"-"+std::to_wstring(height)+L"-"+
        std::wstring(name,name+strlen(name))).c_str());
    Fill(root,40,1);
    Fill(JoinPath(root,L"alpha"),40,3);
    Fill(JoinPath(root,L"alpha\\sub"),40,5);
    Live live(root,44); // The 40 files and the tree's own 4 items.
    auto& s=live.state;
    s.startupAnimationsSuppressed=false;
    AnimationClockFixture::Freeze clock;
    live.keepMotion=true;
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    Check(SetWindowPos(s.hwnd,nullptr,0,0,width,height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"PRECONDITION: resize");
    UpdateMetrics(s); UpdateColumns(s);
    MillerParity::PresentList(live);
    Check(SUCCEEDED(s.folderView->SetGroupBy(group,TRUE)),"PRECONDITION: Explorer refused the grouping");
    ReconcileShellGrouping(s,true);
    live.Changed();
    OpenMillerFolder(s,0,MillerParity::Row(s,0,L"alpha"));
    live.Settle("alpha did not list");
    OpenMillerFolder(s,1,MillerParity::Row(s,1,L"sub"));
    live.Settle("sub did not list");
    Check(s.miller.columns.size()==3,"PRECONDITION: the folders did not open as columns");
    RECT full{};
    FullClientRect(s,&full);
    const float viewport=float(full.right-full.left);
    for(auto& column:s.miller.columns) column.userWidth=viewport*.55f;
    FitMillerColumns(s);
    std::vector<std::unique_ptr<Frames>> frames;
    for(size_t c=0;c<3;++c) frames.push_back(std::make_unique<Frames>(s));
    const LONGLONG tick8=frames[0]->frame;
    const auto each=[&](const std::function<void(size_t)>& act) {
        for(size_t c=0;c<s.miller.columns.size() && c<3;++c) { ColumnBinding bound(s,c,true); act(c); }
    };
    for(int i=0;i<400 && (s.horizontalAnimating || s.miller.heldEnd>0.f);++i) {
        AnimationClockFixture::instant.QuadPart+=tick8; AdvanceAnimationFrame(s,false);
    }
    each([&](size_t c) { frames[c]->Finish(); frames[c]->Restart(); SetScrollImmediate(s,0.f); });
    Check(s.miller.stripWidth-viewport>viewport*.4f,"PRECONDITION: the strip is not wider than the view");
    std::vector<float> origins(3);
    float lastStrip=s.horizontalScroll;
    for(size_t c=0;c<3;++c) origins[c]=MillerColumnOriginX(s,c);
    Actors actors(root,unsigned(width+height));
    actors.Where({root,JoinPath(root,L"alpha"),JoinPath(root,L"alpha\\sub")});
    // One drawn 8 ms frame: every column's rows, and where the columns are.
    const auto frame=[&](bool still) {
        actors.Jolt();
        if(!still) { AnimationClockFixture::instant.QuadPart+=tick8; AdvanceAnimationFrame(s,false); }
        each([&](size_t c) { if(!still) frames[c]->Drawn(); frames[c]->Look(still); });
        const float wide=(still ? 1.f : viewport*.35f)+fabsf(s.horizontalScroll-lastStrip);
        for(size_t c=0;c<3;++c) {
            const float x=MillerColumnOriginX(s,c);
            if(fabsf(x-origins[c])>wide) std::cout<<"COLUMN "<<c<<" was="<<origins[c]<<" now="<<x<<" strip="<<s.horizontalScroll<<std::endl;
            Check(fabsf(x-origins[c])<=wide,"a column jumped sideways");
            origins[c]=x;
        }
        lastStrip=s.horizontalScroll;
    };
    // The file nearest the middle of column `c`.
    const auto middleFile=[&](size_t c) {
        ColumnBinding bound(s,c,true);
        const float middle=s.scrollNow+float(ViewHeight(s))*.5f;
        int best=-1;
        for(int i=0;i<s.total;++i) if(!s.entries[size_t(i)].folder && !Actors::Mine(s.entries[size_t(i)].path) &&
            (best<0 || fabsf(DocumentRowTop(s,i)-middle)<fabsf(DocumentRowTop(s,best)-middle))) best=i;
        return best<0 ? std::wstring() : s.entries[size_t(best)].path;
    };
    // The other programs stop; the columns answer what they did.
    const auto quiet=[&](const char* when) {
        actors.Quiet();
        live.Changed([&] { frame(true); frame(false); });
        MillerChain::CheckChain(s,when);
    };
    constexpr struct { const PROPERTYKEY* key; bool up; } sorts[]={{&PKEY_ItemNameDisplay,true},{&PKEY_Size,false},
        {&PKEY_DateModified,true},{&PKEY_ItemTypeText,false},{&PKEY_ItemNameDisplay,false}};
    int down[3]={1,1,1},ends[3]={},sideways=1,stripEnds=0,changes=0,tick=0;
    for(const auto& sort:sorts) {
        Regression::Scope order("sort "+std::to_string(sort.key->pid)+(sort.up ? " up" : " down"));
        // The sort changes while the columns still scroll and move.
        const SORTCOLUMN column{*sort.key,sort.up ? SORT_ASCENDING : SORT_DESCENDING};
        Check(SUCCEEDED(s.folderView->SetSortColumns(&column,1)),"PRECONDITION: Explorer refused the sort");
        RefreshSortFromExplorer(s,true,true,true);
        frame(true);
        live.Changed([&] { frame(true); frame(false); });
        for(int n=0;n<60;++n,++tick) {
            const size_t c=size_t(tick%3);
            Regression::Scope at("tick "+std::to_string(tick)+" column "+std::to_string(c));
            actors.Allow(3);
            {
                ColumnBinding bound(s,c,true);
                const float target=s.scrollTarget;
                if(down[c]>0 ? target>=MaxScrollPx(s) : target<=0.f) { down[c]=-down[c]; ++ends[c]; }
            }
            const POINT over{LONG(MillerColumnOriginX(s,c)+20.f),LONG(s.headerPx+60.f)};
            HorizontalWheel::Turn(s,WM_MOUSEWHEEL,-down[c]*WHEEL_DELTA,0,over);
            if(tick%3==2) {
                if(sideways>0 ? s.horizontalTarget>=HorizontalScrollLimit(s) : s.horizontalTarget<=0.f) { sideways=-sideways; ++stripEnds; }
                HorizontalWheel::Turn(s,WM_MOUSEWHEEL,-sideways*WHEEL_DELTA,MK_SHIFT,over);
            }
            if(tick%2==1) {
                const auto path=middleFile(size_t(tick/2%3));
                Check(!path.empty(),"PRECONDITION: no file in the column");
                ++changes;
                Regression::Scope what(std::to_string(changes%4)+" "+Ascii(PathFindFileNameW(path.c_str())));
                frame(true);
                if(changes%4==0) Grow(path,DWORD(100+changes*991%40000));
                else if(changes%4==1) Check(MoveFileW(path.c_str(),JoinPath(InlineTreeParent(path),L"~"+std::wstring(PathFindFileNameW(path.c_str()))).c_str()),
                    "PRECONDITION: rename the file");
                else if(changes%4==2) Check(DeleteFileW(path.c_str()),"PRECONDITION: delete the file");
                else MakeFile(JoinPath(InlineTreeParent(path),L"new-"+std::to_wstring(changes)+L".txt"));
                frame(true);
                live.Changed([&] { frame(true); frame(false); });
                Check(s.miller.columns.size()==3,"a column closed");
                if(changes%8==0) quiet("after the other programs stopped");
            }
            for(int f=0;f<12;++f) frame(false);
        }
    }
    for(size_t c=0;c<3;++c) Check(ends[c]>=2,"PRECONDITION: a column was not scrolled to both ends");
    Check(stripEnds>=2,"PRECONDITION: the strip was not moved to both ends");
    quiet("at the end");
    Check(actors.Done()>=12,"PRECONDITION: the other programs changed too little");
    std::cout<<"PASS: "<<width<<"x"<<height<<", grouped by "<<name<<": no row or column jumps through "<<changes<<" changes and "
        <<actors.Done()<<" by other programs at the same time while scrolling both ways\n";
}

namespace MillerChain {
using namespace GroupLayoutFixture;
// A folder with 30 files and, above `depth` 0, the folders d0 and d1 built the same way.
inline void Build(const std::wstring& folder,int depth,int seed) {
    InlineDirs::MakeFolder(folder);
    Fill(folder,30,seed);
    if(depth>0) for(const auto* sub:{L"d0",L"d1"}) Build(JoinPath(folder,sub),depth-1,seed+3);
}
using ViewportLayout::OnDisk;
// The folder column `c` lists: the open folder, or its node's.
inline std::wstring ColumnFolder(const ViewState& s,size_t c) {
    if(!c) return s.folderPath;
    const auto* node=FindInlineTreeScope(s,s.miller.path[c-1]);
    return node ? node->path : std::wstring();
}
// The chain: each column lists a folder that is on disk, inside the folder of
// the column before it, where that column shows it; and it lists exactly the
// folder's items. A column left over from a parent that changed fails here.
inline void CheckChain(ViewState& s,const char* when) {
    Regression::Scope scope(when);
    Check(s.miller.columns.size()==s.miller.path.size()+1,"the columns and the opened folders differ in number");
    for(size_t c=0;c<s.miller.columns.size();++c) {
        const auto folder=ColumnFolder(s,c);
        const DWORD attributes=GetFileAttributesW(folder.c_str());
        if(folder.empty() || attributes==INVALID_FILE_ATTRIBUTES || !(attributes&FILE_ATTRIBUTE_DIRECTORY))
            std::cout<<"CHAIN column "<<c<<" folder="<<Ascii(folder)<<" is not on disk"<<std::endl;
        Check(!folder.empty() && attributes!=INVALID_FILE_ATTRIBUTES && (attributes&FILE_ATTRIBUTE_DIRECTORY),
            "a column shows a folder that is no longer on disk");
        if(c) {
            Check(!_wcsicmp(InlineTreeParent(folder).c_str(),ColumnFolder(s,c-1).c_str()),"a column is not inside the folder of the column before it");
            Check(MillerListRow(s,folder,true)>=0 || [&] { ColumnBinding bound(s,c-1,true);
                for(int i=0;i<s.total;++i) if(!_wcsicmp(s.entries[size_t(i)].path.c_str(),folder.c_str())) return true;
                return false; }(),"the column before a column does not show its folder");
        }
        std::set<std::wstring> listed;
        {
            ColumnBinding bound(s,c,true);
            for(int i=0;i<s.total;++i) listed.insert(PathFindFileNameW(s.entries[size_t(i)].path.c_str()));
        }
        const auto disk=OnDisk(folder);
        if(listed!=disk) {
            for(const auto& name:disk) if(!listed.contains(name)) std::cout<<"CHAIN column "<<c<<" misses "<<Ascii(name)<<std::endl;
            for(const auto& name:listed) if(!disk.contains(name)) std::cout<<"CHAIN column "<<c<<" shows gone "<<Ascii(name)<<std::endl;
        }
        Check(listed==disk,"a column does not list what its folder holds");
    }
}
} // namespace MillerChain

// Miller columns four deep. Each column has its own sort and grouping, and
// events in random order: the wheel over each column and along the strip,
// a column's Sort by and Group by, files saved, renamed, deleted and made in
// any column, another folder chosen in a parent column, and an open folder
// renamed, deleted and made again by another program. Three more programs
// (Actors) make, delete and restore files in the open columns at the same
// time, also while the mod handles an event. Frame by frame, no row or column
// jumps; after each event, once they stop, the chain of columns is whole and
// each column lists exactly what its folder holds.
static void TestMillerChain(const std::wstring& fixture,int width,int height,unsigned seed) {
    using namespace ViewportLayout;
    using namespace MillerChain;
    Regression::Scope size("window="+std::to_string(width)+"x"+std::to_string(height)+" seed="+std::to_string(seed));
    MillerParity::MillerOn miller;
    ModifierFixture::Session modifiers;
    const auto root=JoinPath(fixture,L"miller-chain-"+std::to_wstring(seed));
    Build(root,3,int(seed));
    Live live(root,32); // 30 files, d0 and d1.
    auto& s=live.state;
    s.startupAnimationsSuppressed=false;
    AnimationClockFixture::Freeze clock;
    live.keepMotion=true;
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    Check(SetWindowPos(s.hwnd,nullptr,0,0,width,height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"PRECONDITION: resize");
    UpdateMetrics(s); UpdateColumns(s);
    MillerParity::PresentList(live);
    RECT full{};
    FullClientRect(s,&full);
    const float viewport=float(full.right-full.left);
    std::vector<std::unique_ptr<Frames>> frames;
    std::vector<float> origins;
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    s.qpcFrequency=double(frequency.QuadPart);
    const LONGLONG tick8=frequency.QuadPart/125; // One 8 ms frame.
    float lastStrip=0.f;
    // From column `from` on, a column's rows and place are new: watched anew.
    const auto restart=[&](size_t from) {
        frames.resize(std::min(frames.size(),from));
        origins.resize(frames.size());
        for(size_t c=frames.size();c<s.miller.columns.size();++c) {
            frames.push_back(std::make_unique<Frames>(s));
            ColumnBinding bound(s,c,true);
            frames[c]->Restart();
            origins.push_back(MillerColumnOriginX(s,c));
        }
        lastStrip=s.horizontalScroll;
    };
    Actors* others=nullptr; // Set once the columns are open.
    const auto frame=[&](bool still) {
        if(others) others->Jolt();
        if(!still) { AnimationClockFixture::instant.QuadPart+=tick8; AdvanceAnimationFrame(s,false); }
        Check(frames.size()<=s.miller.columns.size(),"a column closed without a change of the chain");
        for(size_t c=0;c<frames.size();++c) {
            ColumnBinding bound(s,c,true);
            if(!still) frames[c]->Drawn();
            Regression::Scope in("column "+std::to_string(c));
            frames[c]->Look(still);
        }
        const float wide=(still ? 1.f : viewport*.35f)+fabsf(s.horizontalScroll-lastStrip);
        for(size_t c=0;c<frames.size();++c) {
            const float x=MillerColumnOriginX(s,c);
            if(fabsf(x-origins[c])>wide) std::cout<<"COLUMN "<<c<<" was="<<origins[c]<<" now="<<x<<" strip="<<s.horizontalScroll<<std::endl;
            Check(fabsf(x-origins[c])<=wide,"a column jumped sideways");
            origins[c]=x;
        }
        lastStrip=s.horizontalScroll;
    };
    // The entrance of new columns ends; then the columns are watched again.
    const auto settle=[&](size_t from) {
        for(int i=0;i<200 && (s.horizontalAnimating || s.miller.heldEnd>0.f);++i) frame(false);
        for(int i=0;i<60;++i) { AnimationClockFixture::instant.QuadPart+=tick8; AdvanceAnimationFrame(s,false); }
        for(auto& column:s.miller.columns) column.userWidth=viewport*.45f;
        FitMillerColumns(s);
        for(int i=0;i<60;++i) { AnimationClockFixture::instant.QuadPart+=tick8; AdvanceAnimationFrame(s,false); }
        // Time passed unwatched: the columns before `from` are watched anew
        // from where they are now, as the new ones are.
        for(size_t c=0;c<std::min(from,frames.size());++c) {
            ColumnBinding bound(s,c,true);
            frames[c]->Drawn(); // The frame drawn now shows the motion where its clock is.
            frames[c]->Restart();
            origins[c]=MillerColumnOriginX(s,c);
        }
        restart(from);
    };
    // The user opens a subfolder in the last column until four columns show.
    const auto extend=[&](unsigned pick) {
        while(s.miller.columns.size()<4) {
            const size_t last=s.miller.columns.size()-1;
            int row=-1;
            {
                ColumnBinding bound(s,last,true);
                std::vector<int> folders;
                for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].folder && !Actors::Mine(s.entries[size_t(i)].path)) folders.push_back(i);
                if(!folders.empty()) row=folders[pick++%folders.size()];
            }
            if(row<0) break;
            OpenMillerFolder(s,last,row);
            live.Settle("the opened folder did not list");
            Check(s.miller.columns.size()==last+2,"PRECONDITION: the folder did not open as a column");
        }
    };
    extend(0);
    settle(0);
    CheckChain(s,"at the start");
    Actors actors(root,seed);
    others=&actors;
    const auto watched=[&] {
        std::vector<std::wstring> open;
        for(size_t c=0;c<s.miller.columns.size();++c) open.push_back(ColumnFolder(s,c));
        actors.Where(std::move(open));
    };
    // The other programs stop; the columns answer what they did.
    const auto quiet=[&](const char* when) {
        actors.Quiet();
        live.Changed([&] { restart(std::min(frames.size(),s.miller.columns.size())); frame(true); frame(false); });
        CheckChain(s,when);
    };
    // A fixed sequence for each seed (xorshift), the same in every run.
    unsigned state=seed*2654435761u+1u;
    const auto chance=[&](unsigned n) { state^=state<<13; state^=state>>17; state^=state<<5; return state%n; };
    constexpr const PROPERTYKEY* sorts[]={&PKEY_ItemNameDisplay,&PKEY_Size,&PKEY_DateModified,&PKEY_ItemTypeText};
    constexpr const PROPERTYKEY* groups[]={&PKEY_Null,&PKEY_ItemTypeText,&PKEY_DateModified,&PKEY_Size};
    std::vector<int> down(8,1);
    int sideways=1,events=0,chainEvents=0,renamed=0,refused=0;
    for(int tick=0;tick<120;++tick) {
        const size_t columns=s.miller.columns.size();
        watched();
        actors.Allow(3);
        const size_t c=chance(unsigned(columns));
        Regression::Scope at("tick "+std::to_string(tick)+" column "+std::to_string(c)+" of "+std::to_string(columns));
        {
            ColumnBinding bound(s,c,true);
            if(down[c]>0 ? s.scrollTarget>=MaxScrollPx(s) : s.scrollTarget<=0.f) down[c]=-down[c];
        }
        const POINT over{LONG(MillerColumnOriginX(s,c)+20.f),LONG(s.headerPx+60.f)};
        HorizontalWheel::Turn(s,WM_MOUSEWHEEL,-down[c]*WHEEL_DELTA,0,over);
        if(chance(3)==0) {
            if(sideways>0 ? s.horizontalTarget>=HorizontalScrollLimit(s) : s.horizontalTarget<=0.f) sideways=-sideways;
            HorizontalWheel::Turn(s,WM_MOUSEWHEEL,-sideways*WHEEL_DELTA,MK_SHIFT,over);
        }
        if(tick%2==1) {
            ++events;
            const unsigned kind=chance(10);
            const auto folder=ColumnFolder(s,c);
            std::string what;
            size_t changedFrom=s.miller.columns.size();
            frame(true);
            if(kind<4) {
                // Another program changes an item of the column.
                std::vector<std::wstring> files;
                // Not the other programs' files: they may be gone already.
                for(const auto& name:OnDisk(folder)) if(!(GetFileAttributesW(JoinPath(folder,name).c_str())&FILE_ATTRIBUTE_DIRECTORY) &&
                    !Actors::Mine(name)) files.push_back(JoinPath(folder,name));
                Check(!files.empty(),"PRECONDITION: no file in the column");
                const auto& path=files[chance(unsigned(files.size()))];
                what="file "+std::to_string(kind)+" "+Ascii(PathFindFileNameW(path.c_str()));
                if(kind==0) Grow(path,DWORD(100+events*991%40000));
                else if(kind==1) Check(MoveFileW(path.c_str(),JoinPath(folder,L"~"+std::wstring(PathFindFileNameW(path.c_str()))).c_str()),
                    "PRECONDITION: rename the file");
                else if(kind==2) Check(DeleteFileW(path.c_str()),"PRECONDITION: delete the file");
                else MakeFile(JoinPath(folder,L"new-"+std::to_wstring(events)+L".txt"));
            } else if(kind<6) {
                // The column's own Sort by and Group by.
                const SORTCOLUMN sort{*sorts[chance(4)],chance(2) ? SORT_ASCENDING : SORT_DESCENDING};
                ShellGroupSpec grouping;
                const auto* group=groups[chance(4)];
                grouping.enabled=!SameKey(*group,PKEY_Null);
                if(grouping.enabled) { grouping.key=*group; grouping.ascending=chance(2); }
                what="arrange key="+std::to_string(sort.propkey.pid)+" group="+std::to_string(grouping.enabled ? group->pid : 0);
                if(c==0) {
                    Check(SUCCEEDED(s.folderView->SetGroupBy(grouping.enabled ? grouping.key : PKEY_Null,grouping.ascending)),
                        "PRECONDITION: Explorer refused the grouping");
                    ReconcileShellGrouping(s,true);
                    Check(SUCCEEDED(s.folderView->SetSortColumns(&sort,1)),"PRECONDITION: Explorer refused the sort");
                    RefreshSortFromExplorer(s,true,true,true);
                } else ApplyMillerArrangement(s,nullptr,s.miller.columns[c].scope,{sort},grouping);
            } else if(kind<8 && c+1<columns) {
                actors.Quiet(); // The view's own click, not a folder of theirs.
                // Another folder chosen in a parent column: the columns after it change.
                const auto open=ColumnFolder(s,c+1);
                int row=-1;
                {
                    ColumnBinding bound(s,c,true);
                    for(int i=0;i<s.total;++i)
                        if(s.entries[size_t(i)].folder && !Actors::Mine(s.entries[size_t(i)].path) &&
                            _wcsicmp(s.entries[size_t(i)].path.c_str(),open.c_str())) { row=i; break; }
                }
                if(row>=0) {
                    what="choose another folder";
                    changedFrom=c+1;
                    restart(changedFrom); // The columns after it close at once.
                    OpenMillerFolder(s,c,row);
                    restart(std::min(changedFrom,s.miller.columns.size()));
                    live.Settle("the chosen folder did not list",[&] { restart(std::min(changedFrom,s.miller.columns.size())); });
                    ++chainEvents;
                }
            } else if(c>0) {
                // Another program renames, deletes or makes again an open folder;
                // the others are not in the middle of writing in it.
                actors.Quiet();
                const auto parent=InlineTreeParent(folder);
                ++chainEvents;
                changedFrom=c;
                if(kind==8) {
                    what="rename an open folder";
                    // Windows refuses while a file in it is open without delete
                    // sharing (an icon or thumbnail being read): the other
                    // program's rename then fails, as it would for anyone.
                    if(!MoveFileW(folder.c_str(),JoinPath(parent,L"r"+std::to_wstring(++renamed)).c_str())) {
                        const DWORD error=GetLastError();
                        Check(error==ERROR_ACCESS_DENIED || error==ERROR_SHARING_VIOLATION,"PRECONDITION: rename the folder");
                        ++refused;
                    }
                } else {
                    what="delete an open folder";
                    std::error_code error;
                    std::filesystem::remove_all(folder,error);
                    Check(!error,"PRECONDITION: delete the folder");
                }
            }
            Regression::Scope event(what.empty() ? "nothing" : what);
            frame(true);
            live.Changed([&] {
                if(s.miller.columns.size()<frames.size()) changedFrom=std::min(changedFrom,s.miller.columns.size());
                restart(std::min(changedFrom,frames.size()));
                frame(true);
                frame(false);
            });
            quiet("after the event");
            if(changedFrom<s.miller.columns.size() || s.miller.columns.size()<4) {
                const auto again=JoinPath(ColumnFolder(s,s.miller.columns.size()-1),L"d"+std::to_wstring(chance(2)));
                if(s.miller.columns.size()<4 && chance(2) && GetFileAttributesW(again.c_str())==INVALID_FILE_ATTRIBUTES) {
                    // A deleted folder is made again by the other program.
                    actors.Quiet();
                    Build(again,1,int(events));
                    live.Changed();
                    CheckChain(s,"after a folder was made again");
                }
                actors.Quiet();
                extend(chance(4));
                settle(std::min(changedFrom,s.miller.columns.size()));
                CheckChain(s,"after the columns were opened again");
            }
        }
        for(int f=0;f<12;++f) frame(false);
    }
    Check(chainEvents>=3,"PRECONDITION: too few changes of the chain");
    Check(actors.Done()>=12,"PRECONDITION: the other programs changed too little");
    std::cout<<"PASS: "<<width<<"x"<<height<<" seed "<<seed<<": "<<events<<" events, "<<chainEvents
        <<" chain changes ("<<refused<<" renames refused by Windows), "<<actors.Done()
        <<" changes by other programs at the same time; the columns stay whole and nothing jumps\n";
}
