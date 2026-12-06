// Miller strip motion as one sequence, column re-listings, narrowing views,
// touch pans over a column and scroll smoothing apart from UI transitions.
// Private fixture folders listed by the tab's own workers; real window
// resizes and calibrated Ninput contacts; known instants from the frozen clock.
namespace MillerSequence {
using namespace InlineDirs;
// root\d1\...\d<depth>, each with f.txt; d<busy> also lists `many` files.
inline std::wstring MakePath(const std::wstring& fixture,const wchar_t* name,size_t depth,size_t busy=0,int many=0) {
    const auto root=JoinPath(fixture,name);
    MakeFolder(root);
    std::wstring at=root;
    for(size_t d=1;d<=depth;++d) {
        at=JoinPath(at,L"d"+std::to_wstring(d));
        MakeFolder(at); MakeFile(JoinPath(at,L"f.txt"));
        if(d==busy) {
            wchar_t leaf[32];
            for(int i=0;i<many;++i) { swprintf_s(leaf,L"m%03d.txt",i); MakeFile(JoinPath(at,leaf)); }
        }
    }
    return root;
}
inline void Present(Tab& tab) {
    ApplyViewLayout(tab.state,{FVM_LIST,16},false,true);
    FinishColumnTransition(tab.state); StopRowTransition(tab.state);
    Check(MillerLayout(tab.state),"PRECONDITION: List did not present Miller columns");
}
// Opens d1..d<count> as columns 1..count.
inline void OpenPath(Tab& tab,size_t count) {
    auto& s=tab.state;
    for(size_t c=0;c<count;++c) {
        int row=-1;
        { ColumnBinding bound(s,c,true); row=tab.Row(L"d"+std::to_wstring(c+1)); }
        Check(row>=0,"PRECONDITION: the next folder is not listed in its column");
        OpenMillerFolder(s,c,row);
        tab.Settle();
    }
}
inline LONGLONG Ms(double ms) {
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    return LONGLONG(double(frequency.QuadPart)*ms/1000.);
}
struct MillerOn {
    bool previous=g_millerColumns.exchange(true);
    ~MillerOn() { g_millerColumns=previous; }
};
} // namespace MillerSequence

// A column entering beside one that narrows to make room slides in behind
// that column's moving edge at every instant (never under it), and takes
// its bar room at once: its contents were not seen before.
static void TestMillerEntranceSequence(const std::wstring& fixture) {
    using namespace MillerSequence;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const auto root=MakePath(fixture,L"miller-sequence",2,2,200);
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenPath(tab,1);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000); // Earlier motion has ended.
    FitMillerColumns(s);
    const float wide=s.miller.columns[1].width;
    int row=-1;
    { ColumnBinding bound(s,1,true); row=tab.Row(L"d2"); }
    Check(row>=0,"PRECONDITION: d2 is not listed");
    OpenMillerFolder(s,1,row);
    tab.Settle();
    Check(s.miller.columns.size()==3,"PRECONDITION: d2 did not open as a column");
    Check(s.miller.columns[1].width<wide-1.f,"PRECONDITION: the previous last column did not narrow");
    Check(MillerColumnProgress(s,2)<1.f,"PRECONDITION: the entrance is not running at its start");
    {
        ColumnBinding bound(s,2,true);
        Check(HasVerticalScrollbar(s),"PRECONDITION: the entering column does not scroll");
        Check(MillerBarRoom(s)==1.f,"an entering column eased its bar room under its entrance");
    }
    for(int step=0;step<=20;++step) {
        Regression::Scope scope("step="+std::to_string(step));
        float left=0.f,opacity=0.f;
        MillerColumnPlace(s,2,left,opacity);
        const float edge=MillerColumnShownEnd(s,1);
        Check(left>=edge-.5f,"the entering column slid under its narrowing predecessor");
        AnimationClockFixture::instant.QuadPart+=Ms(25);
    }
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    float left=0.f,opacity=0.f;
    MillerColumnPlace(s,2,left,opacity);
    Check(Near(left,s.miller.columns[2].x) && Near(MillerColumnShownEnd(s,1),s.miller.columns[1].x+s.miller.columns[1].width),
        "the sequence did not end with both columns at rest");
    std::cout<<"PASS: an entering column follows its narrowing predecessor's edge and takes its bar room at once\n";
}


// A narrower view (a pane opening beside it, the window narrowing) brings the
// column holding the selection to the view's end; a wider view leaves the
// strip where it is. Real resizes reach the overlay's own procedure.
static void TestMillerNarrowRevealsFocus(const std::wstring& fixture) {
    using namespace MillerSequence;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const auto root=MakePath(fixture,L"miller-narrow",6);
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    Check(SetWindowSubclass(s.hwnd,MillerResizeSubclass,1,0),"PRECONDITION: resize subclass");
    struct Unsubclass { HWND h; ~Unsubclass() { RemoveWindowSubclass(h,MillerResizeSubclass,1); } } unsubclass{s.hwnd};
    const auto resize=[&](int width) {
        Check(SetWindowPos(s.hwnd,nullptr,0,0,width,600,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"resize the view");
    };
    resize(2400);
    OpenPath(tab,6);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    resize(2400);
    ActivateMillerColumn(s,2);
    SetHorizontalScroll(s,0.f);
    resize(700);
    const auto& column=s.miller.columns[2];
    const float limit=std::max(0.f,s.miller.stripWidth-700.f);
    const float expected=std::clamp(column.x+column.width-700.f,0.f,limit);
    Check(expected>1.f,"PRECONDITION: the focused column stays whole in the narrower view");
    Check(Near(s.horizontalTarget,expected),"a narrower view did not bring the focused column to its end");
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    AdvanceHorizontalTrack(s);
    const float settled=s.horizontalScroll;
    resize(1000);
    Check(Near(s.horizontalTarget,settled) && Near(s.horizontalScroll,settled),"a wider view moved the strip");
    std::cout<<"PASS: a narrower view brings the focused column to its end; a wider one leaves the strip\n";
}

// Two fingers panning sideways over a later column move the strip from where
// it is (the strip's scroll, not the column's own), and a pan that scrolls it
// shows no history swipe.
static void TestMillerTouchPanMovesStrip(const std::wstring& fixture) {
    using namespace MillerSequence;
    using namespace TouchInputTest;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const bool swipe=g_touchpadSwipeNavigation.exchange(true);
    struct RestoreSwipe { bool v; ~RestoreSwipe() { g_touchpadSwipeNavigation=v; } } restoreSwipe{swipe};
    const auto root=MakePath(fixture,L"miller-touch",6);
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenPath(tab,6);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    FitMillerColumns(s);
    Device input;
    Install(s);
    const float limit=HorizontalScrollLimit(s);
    Check(limit>200.f,"PRECONDITION: the strip does not overflow");
    for(bool forward:{true,false}) {
        Regression::Scope scope(forward ? "pan forward" : "pan back");
        Reset(s,input);
        const float start=limit*.5f;
        SetHorizontalScroll(s,start);
        // Over the column right of the middle of the view.
        RECT client{}; GetClientRect(s.hwnd,&client);
        POINT point{client.right*2/3,client.bottom/2}, second{point.x+60,point.y};
        input.Next(); input.Send(s,{input.Packet(s,input.primary,point,down)});
        input.Next(); input.Send(s,{input.Packet(s,input.primary,point,move),input.Packet(s,input.primary+1,second,down)});
        const LONG step=forward ? -12 : 12;
        for(int i=0;i<8;++i) {
            point.x+=step; second.x+=step; input.Next();
            input.Send(s,{input.Packet(s,input.primary,point,move),input.Packet(s,input.primary+1,second,move)});
        }
        Check(s.touch.gesture==TouchGesture::Horizontal,"PRECONDITION: the pan was not recognized as horizontal");
        Check(forward ? s.horizontalScroll>start+1.f : s.horizontalScroll<start-1.f,
            "a touch pan over a column did not move the strip from where it was");
        Check(!s.swipeFeedbackActive && s.swipeEdgeX==0.f,"a touch pan that scrolls the strip showed a history swipe");
        input.Next(); input.Send(s,{input.Packet(s,input.primary,point,up),input.Packet(s,input.primary+1,second,up)});
        StopTouch(s);
    }
    std::cout<<"PASS: a touch pan over a column moves the strip from its own scroll without a history swipe\n";
}

// Scroll smoothing follows input: a wheel or thumb scroll lands within the
// smoothing period, while a UI transition started at the same instant
// is still running.
static void TestScrollSmoothingSeparate(const std::wstring& fixture) {
    using namespace MillerSequence;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const auto root=MakePath(fixture,L"scroll-smoothing",1,1,300);
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenPath(tab,1);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    FitMillerColumns(s);
    // A scroll in the long column, and a UI transition clock from the same instant.
    ColumnBinding first(s,1,true);
    Check(MaxScrollPx(s)>400.f,"PRECONDITION: the column does not scroll");
    MoveScroll(s,400.f);
    Check(s.animationActive,"PRECONDITION: the scroll did not animate");
    const LARGE_INTEGER started=AnimationClockFixture::instant;
    if(s.qpcFrequency<=0.) { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); s.qpcFrequency=double(f.QuadPart); }
    s.startupAnimationsSuppressed=false;
    AnimationClockFixture::instant.QuadPart+=Ms(kScrollSmoothingDurationMs/2);
    AdvanceScroll(s);
    Check(s.animationActive && s.scrollNow>0.f && s.scrollNow<400.f,"PRECONDITION: the scroll is not moving half-way");
    AnimationClockFixture::instant.QuadPart+=Ms(kScrollSmoothingDurationMs-kScrollSmoothingDurationMs/2+1);
    AdvanceScroll(s);
    Check(!s.animationActive && Near(s.scrollNow,400.f),"scroll smoothing outlasted its duration");
    Check(UiTransitionProgress(s,started,kUiTransitionDurationMs,{},true)<1.f,"UI transitions are as short as scroll smoothing");
    std::cout<<"PASS: scroll smoothing lands within its own duration while UI transitions run longer\n";
}

// Grouping a later column through its own menu choice moves its rows and
// headings as grouping the open folder does (a layout transition), not in
// one jump. Explorer's own browsers list both folders.
static void TestMillerRegroupTransition(const std::wstring& fixture) {
    MillerParity::Pair pair(fixture,L"miller-regroup");
    auto& s=pair.nested.state;
    // The column's entrance has ended, as it has once its user groups it.
    for(auto& column:s.miller.columns) column.motionStarted={};
    {
        ColumnBinding bound(s,1,true);
        StopRowTransition(s);
        Check(!s.grouping.enabled && s.total>1,"PRECONDITION: the column is grouped already or empty");
    }
    ShellGroupSpec grouping; grouping.enabled=true; grouping.key=PKEY_ItemTypeText; grouping.ascending=TRUE;
    // No folder identity: the choice is not saved to Explorer's view state.
    ApplyMillerArrangement(s,nullptr,pair.Scope(),{SORTCOLUMN{PKEY_ItemNameDisplay,SORT_ASCENDING}},grouping);
    pair.nested.Settle("the column's grouping did not complete");
    ColumnBinding bound(s,1,true);
    Check(s.grouping.enabled && !s.sections.empty(),"PRECONDITION: the column did not take the grouping");
    if(!s.rowTransitionActive)
        std::cout<<"PROFILE regroup visible="<<s.visible<<" startup="<<s.startupAnimationsSuppressed<<" smooth="<<g_smooth.load()
            <<" total="<<s.total<<" rows="<<VisibleItemRows(s,0.f).size()<<"\n";
    Check(s.rowTransitionActive,"grouping a later column did not animate its rows and headings");
    std::cout<<"PASS: grouping a later column animates its layout as the open folder's does\n";
}
