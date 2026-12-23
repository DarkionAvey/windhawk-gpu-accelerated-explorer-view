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
// Row height and group heading height are the tab's, but every Miller column
// owns its group sections. Shared by the tests below.
namespace MillerColumnSections {
// A later column (root\alpha, column 1) grouped by type, at rest.
inline void GroupColumn(MillerParity::Pair& pair) {
    auto& s=pair.nested.state;
    for(auto& column:s.miller.columns) column.motionStarted={};
    ShellGroupSpec grouping; grouping.enabled=true; grouping.key=PKEY_ItemTypeText; grouping.ascending=TRUE;
    // No folder identity: the choice is not saved to Explorer's view state.
    ApplyMillerArrangement(s,nullptr,pair.Scope(),{SORTCOLUMN{PKEY_ItemNameDisplay,SORT_ASCENDING}},grouping);
    pair.nested.Settle("the column's grouping did not complete");
    ColumnBinding bound(s,1,true);
    StopRowTransition(s);
    Check(s.grouping.enabled && s.sections.size()>=2,"PRECONDITION: the column has no groups to lay out");
}
// Column 1's groups hold their rows at the current metrics: no group starts
// before the previous one's last row ends, each ends after its last row, the
// list is at least as tall as its last row (the scroll limit), and the centre
// of every visible row hit-tests to that row.
inline void CheckSectionsFollowRows(ViewState& s,const char* change) {
    Regression::Scope scope(change);
    ColumnBinding bound(s,1,true);
    StopRowTransition(s);
    s.scrollNow=s.scrollTarget=0.f;
    float bottom=0.f;
    for(const auto& section:s.sections) {
        Check(section.documentTop>=bottom-.5f,"a group starts over the previous group's rows");
        for(int row=section.first;row<section.end;++row) {
            Check(InlineDirs::Near(DisplayRowHeight(s,row),s.rowPx),"PRECONDITION: a row is not at the tab's height");
            bottom=std::max(bottom,DocumentRowTop(s,row)+DisplayRowHeight(s,row));
        }
        Check(section.documentEnd>=bottom-.5f,"a group ends before its last row");
    }
    Check(DocumentHeight(s)>=bottom-.5f,"the column's scroll limit stops before its last row");
    const float view=float(ViewHeight(s));
    int tested=0;
    for(int row=0;row<s.total;++row) {
        const float centre=DocumentRowTop(s,row)+DisplayRowHeight(s,row)*.5f;
        if(centre>=view) continue;
        const auto visual=LayoutRowVisual(s,row,1.f);
        const int x=int(ListStartX(s)+visual.left+visual.width*.5f);
        Check(RowFromPoint(s,int(s.headerPx+centre),x)==row,"a tap on a row of a later column missed it");
        ++tested;
    }
    Check(tested>=2,"PRECONDITION: no rows of the column are visible");
}
} // namespace MillerColumnSections

// After a zoom (Ctrl+wheel's animated path and a direct-touch pinch), a later
// grouped column's groups follow the new row height. Sections laid out only
// for the bound list kept the previous height, so taps missed the rows and
// the scroll limit stopped at the old end.
static void TestMillerZoomLaysOutEveryColumn(const std::wstring& fixture) {
    for(bool pinch : {false,true}) {
        Regression::Scope scope(pinch ? "direct pinch" : "wheel zoom");
        MillerParity::Pair pair(fixture,pinch ? L"miller-zoom-pinch" : L"miller-zoom-wheel");
        auto& s=pair.nested.state;
        MillerColumnSections::GroupColumn(pair);
        const float before=s.rowPx;
        const double target=double(ZoomHeight96(s))*1.8;
        if(pinch) {
            // Fingers over column 0 (the strip starts at the client's left).
            const POINT contact{20,LONG(s.headerPx)+10};
            Check(MillerColumnAt(s,float(contact.x))==0,"PRECONDITION: the pinch is not over column 0");
            ApplyManipulationPinch(s,0.f,&contact);
            ApplyManipulationPinch(s,float(std::log(target/s.touchpadPinchHeight96)),&contact);
        } else {
            AnimationClockFixture::Freeze clock;
            ApplyRowHeight(s,target);
            AdvanceRowHeight(s,true);
        }
        Check(s.rowPx>before*1.5f,"PRECONDITION: the zoom did not grow the rows");
        MillerColumnSections::CheckSectionsFollowRows(s,"after the zoom");
    }
    std::cout<<"PASS: a zoom lays out every Miller column's groups, so taps and scroll limits follow the new rows\n";
}

// The group heading's height changes without a zoom: a theme's
// PaintGroupHeading height (the settings message Windhawk's settings change
// posts) and high contrast, which drops the theme's heading style (the
// queued system color change). A later grouped column's groups follow the
// new heading as the open folder's do.
static void TestMillerHeadingChangeLaysOutEveryColumn(const std::wstring& fixture) {
    using namespace ThemeRegression;
    // Listed under the machine's own Shell settings, as the other Miller
    // parity tests list it; the substitutions start once the column is open.
    MillerParity::Pair pair(fixture,L"miller-heading-change");
    OptionEffects::Settings settings;
    StyleFixture::Session style;
    auto& s=pair.nested.state;
    MillerColumnSections::GroupColumn(pair);
    // Only the heading changes (rows and the spacing below each group stay):
    // group i moves by i heading differences, and ends after i+1 of them.
    const auto moved=[&](const auto& change,const char* what) {
        std::vector<std::pair<float,float>> before;
        float heading=0.f;
        {
            ColumnBinding bound(s,1,true);
            for(const auto& section:s.sections) before.emplace_back(section.documentTop,section.documentEnd);
            heading=GroupHeadingHeight(s);
        }
        change();
        ColumnBinding bound(s,1,true);
        const float delta=GroupHeadingHeight(s)-heading;
        Check(fabsf(delta)>=1.f,"PRECONDITION: the change did not resize the group heading");
        Check(s.sections.size()==before.size(),"PRECONDITION: the change regrouped the column");
        for(size_t g=0;g<before.size();++g) {
            Regression::Scope scope(std::string(what)+" group="+std::to_string(g));
            Check(InlineDirs::Near(s.sections[g].documentTop,before[g].first+float(g)*delta),
                "a group of a later column did not move with the heading");
            Check(InlineDirs::Near(s.sections[g].documentEnd,before[g].second+float(g+1)*delta),
                "a group of a later column kept its previous heading's height");
        }
        return delta;
    };
    const float normal=GroupHeadingHeight(s);
    const float grown=moved([&] {
        settings.Set(L"theme",Element(L"PaintGroupHeading",L"height=\"" + std::to_wstring(int(normal*4.f)) + L"px\""));
        LoadSettings();
        OverlayProc(s.hwnd,kMsgThemeSettings,0,0);
    },"theme");
    Check(grown>0.f,"PRECONDITION: the theme did not grow the group heading");
    MillerColumnSections::CheckSectionsFollowRows(s,"theme heading height");
    const float shrunk=moved([&] {
        StyleFixture::highContrast=true;
        QueueStyleChange(s,kStyleColors);
        MSG message{};
        while(PeekMessageW(&message,nullptr,kMsgStyleChanged,kMsgStyleChanged,PM_REMOVE))
            OverlayProc(message.hwnd,message.message,message.wParam,message.lParam);
    },"high contrast");
    Check(shrunk<0.f,"PRECONDITION: high contrast kept the theme's heading");
    MillerColumnSections::CheckSectionsFollowRows(s,"high contrast heading");
    std::cout<<"PASS: a theme or high contrast heading change lays out every Miller column's groups\n";
}
// A finger on the Miller strip, delivered as the window's own WM_POINTER
// messages. Windows' pointer queries for it answer from its latest packet
// (TouchFixture::contacts), calibrated on a private digitizer.
namespace MillerTouchDivider {
using namespace MillerSequence;
struct Finger {
    TouchInputTest::Device& input;
    ViewState& s;
    UINT32 id;
    // area: the contact's client rectangle, as a digitizer reports it.
    void Send(UINT msg,POINT client,POINTER_FLAGS flags,const RECT* area=nullptr) {
        input.Next();
        auto& contact=TouchFixture::contacts[id];
        contact.info=input.Packet(s,id,client,flags);
        contact.area=area!=nullptr;
        if(area) {
            POINT a{area->left,area->top},b{area->right,area->bottom};
            MapUiPoint(s.hwnd,nullptr,a); MapUiPoint(s.hwnd,nullptr,b);
            contact.contact={a.x,a.y,b.x,b.y};
        }
        const POINT screen=contact.info.ptPixelLocation;
        OverlayProc(s.hwnd,msg,MAKEWPARAM(WORD(id),WORD(contact.info.pointerFlags&0xFFFF)),MAKELPARAM(screen.x,screen.y));
    }
    void Down(POINT at,const RECT* area=nullptr) { Send(WM_POINTERDOWN,at,TouchInputTest::down,area); }
    // Moves to `to` in 12-pixel steps, as a finger's packets arrive.
    POINT Move(POINT from,POINT to) {
        for(int i=1;i<=5;++i)
            Send(WM_POINTERUPDATE,POINT{from.x+(to.x-from.x)*i/5,from.y+(to.y-from.y)*i/5},TouchInputTest::move);
        return to;
    }
    void Up(POINT at) { Send(WM_POINTERUP,at,TouchInputTest::up); TouchFixture::contacts.erase(id); }
};
// root: 200 files (column 0 scrolls) and d1, opened as column 1.
inline std::wstring Tree(const std::wstring& fixture,const wchar_t* name) {
    const auto root=MakePath(fixture,name,1);
    wchar_t leaf[32];
    for(int i=0;i<200;++i) { swprintf_s(leaf,L"m%03d.txt",i); MakeFile(JoinPath(root,leaf)); }
    return root;
}
inline float ColumnScroll(ViewState& s,size_t column) {
    ColumnBinding bound(s,column,true);
    return std::max(s.scrollNow,s.scrollTarget);
}
// The middle of column 0's scroll bar thumb (its touch target), in client pixels.
inline POINT ThumbPoint(ViewState& s) {
    ColumnBinding bound(s,0,true);
    Check(HasVerticalScrollbar(s),"PRECONDITION: column 0 does not scroll");
    const auto bar=InputScrollbar(s,false,true);
    Check(bar.usable,"PRECONDITION: column 0's scroll bar is not usable");
    const float x=(bar.left+bar.right)*.5f,y=bar.thumbStart+bar.thumbLength*.5f;
    return ListToClient(s,POINT{LONG(s.rtlLayout ? s.paintWidth-x : x),LONG(y)});
}
} // namespace MillerTouchDivider

// Touch near a Miller divider decides on its first movement: sideways from
// column 0's scroll bar, or from just inside the next column, resizes the
// column; down the scroll bar still scrolls; sideways from well inside the
// next column is the list's own.
static void TestMillerTouchDividerEdgeBand(const std::wstring& fixture) {
    using namespace MillerTouchDivider;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    TouchFixture::Session touch;
    const auto root=Tree(fixture,L"miller-touch-divider");
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenPath(tab,1);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    FitMillerColumns(s);
    TouchInputTest::Device input;
    TouchInputTest::Install(s);
    Check(s.miller.columns.size()==2,"PRECONDITION: d1 did not open as column 1");
    const float userWidth=s.miller.columns[0].userWidth,width=s.miller.columns[0].width;
    const float band=ScrollbarBreadth(s,false,true);
    const LONG sideways=Scale96(60,ViewDpi(s))*(s.rtlLayout ? -1 : 1);
    RECT client{}; GetClientRect(s.hwnd,&client);
    const auto restore=[&] {
        TouchInputTest::Reset(s,input);
        s.miller.columns[0].userWidth=userWidth;
        FitMillerColumns(s);
        { ColumnBinding bound(s,0,true); SetScrollImmediate(s,0.f); }
        Check(std::fabs(s.miller.columns[0].width-width)<=.5f,"PRECONDITION: column 0 did not return to its width");
    };
    const auto press=[&](POINT at,POINT to) {
        Finger finger{input,s,input.primary};
        finger.Down(at);
        finger.Up(finger.Move(at,to));
    };
    const POINT thumb=ThumbPoint(s);
    const float edge=MillerDividerX(s,0);
    Check(std::fabs(float(thumb.x)-edge)<band,"PRECONDITION: the scroll bar is not in the divider's edge band");
    Check(MillerDividerAt(s,float(thumb.x))<0,"PRECONDITION: the thumb point is on the divider itself");
    {
        Regression::Scope scope("sideways from the scroll bar");
        restore();
        press(thumb,POINT{thumb.x+sideways,thumb.y});
        Check(std::fabs(s.miller.columns[0].width-(width+std::fabs(float(sideways))))<=1.f,
            "a sideways touch drag from the scroll bar beside a divider did not resize the column");
        Check(ColumnScroll(s,0)<=.5f,"a sideways touch drag from the scroll bar scrolled the column");
        Check(s.miller.dividerColumn<0,"the touch divider drag did not end on release");
    }
    {
        Regression::Scope scope("down the scroll bar");
        restore();
        press(thumb,POINT{thumb.x,thumb.y+Scale96(60,ViewDpi(s))});
        Check(std::fabs(s.miller.columns[0].width-width)<=.5f,"a vertical touch drag on the scroll bar resized the column");
        Check(ColumnScroll(s,0)>1.f,"a vertical touch drag on the scroll bar beside a divider did not scroll the column");
    }
    const LONG inward=s.rtlLayout ? -1 : 1;
    {
        Regression::Scope scope("sideways from just inside the next column");
        restore();
        const POINT at{LONG(lroundf(edge))+inward*LONG(band*.5f),client.bottom/2};
        Check(MillerColumnAt(s,float(at.x))==1 && MillerDividerAt(s,float(at.x))<0,
            "PRECONDITION: the point is not just inside the next column");
        press(at,POINT{at.x+sideways,at.y});
        Check(std::fabs(s.miller.columns[0].width-(width+std::fabs(float(sideways))))<=1.f,
            "a sideways touch drag from just inside the next column did not resize the column before it");
    }
    {
        Regression::Scope scope("sideways from well inside the next column");
        restore();
        const POINT at{LONG(lroundf(edge))+inward*LONG(band*3.f),client.bottom/2};
        Check(MillerColumnAt(s,float(at.x))==1,"PRECONDITION: the point is not inside the next column");
        press(at,POINT{at.x+sideways,at.y});
        Check(std::fabs(s.miller.columns[0].width-width)<=.5f,"a sideways touch drag well inside a column resized its neighbour");
    }
    TouchInputTest::Reset(s,input);
    std::cout<<"PASS: touch beside a Miller divider resizes on a sideways start and scrolls on a vertical one\n";
}

// A finger whose contact area covers a Miller divider grabs it at once (no
// scroll bar under its middle), and two taps there fit the column.
static void TestMillerTouchDividerContact(const std::wstring& fixture) {
    using namespace MillerTouchDivider;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    TouchFixture::Session touch;
    const auto root=Tree(fixture,L"miller-touch-contact");
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenPath(tab,1);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    FitMillerColumns(s);
    TouchInputTest::Device input;
    TouchInputTest::Install(s);
    Check(s.miller.columns.size()==2,"PRECONDITION: d1 did not open as column 1");
    RECT client{}; GetClientRect(s.hwnd,&client);
    const float edge=MillerDividerX(s,0);
    const LONG inward=s.rtlLayout ? -1 : 1, reach=Scale96(12,ViewDpi(s));
    // The finger's middle just inside column 1; its contact spans the divider.
    const POINT at{LONG(lroundf(edge))+inward*reach,client.bottom/2};
    const RECT area{std::min(at.x-2*reach,at.x+2*reach),at.y-reach,std::max(at.x-2*reach,at.x+2*reach),at.y+reach};
    Check(MillerDividerAt(s,float(at.x))<0,"PRECONDITION: the finger's middle is on the divider itself");
    const float width=s.miller.columns[0].width;
    {
        Finger finger{input,s,input.primary};
        finger.Down(at,&area);
        Check(s.miller.dividerColumn==0,"a touch whose contact covers a Miller divider did not grab it");
        const LONG drag=Scale96(40,ViewDpi(s))*inward;
        const POINT moved=finger.Move(at,POINT{at.x+drag,at.y});
        finger.Up(moved);
        Check(std::fabs(s.miller.columns[0].width-(width+float(std::labs(drag))))<=1.f,"the grabbed divider did not follow the finger");
    }
    TouchInputTest::Reset(s,input);
    const float dragged=s.miller.columns[0].width;
    const POINT tapAt{at.x+(LONG(lroundf(MillerDividerX(s,0)))-LONG(lroundf(edge))),at.y};
    const RECT tapArea{area.left+(tapAt.x-at.x),area.top,area.right+(tapAt.x-at.x),area.bottom};
    for(int tap=0;tap<2;++tap) {
        Finger finger{input,s,input.primary};
        finger.Down(tapAt,&tapArea);
        finger.Up(tapAt);
        TouchInputTest::Reset(s,input);
    }
    AnimationClockFixture::instant.QuadPart+=Ms(10000); // The fit has settled.
    Check(std::fabs(s.miller.columns[0].width-dragged)>1.f,"a double tap on a Miller divider did not fit its column");
    std::cout<<"PASS: a touch contact over a Miller divider grabs it, and a double tap fits the column\n";
}

// Two fingers pan the strip: a divider never resizes its column for them,
// whether the first finger landed on the divider or in its edge band. A drag
// the first finger started is undone when the second lands.
static void TestMillerTouchDividerTwoFingers(const std::wstring& fixture) {
    using namespace MillerTouchDivider;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    TouchFixture::Session touch;
    const auto root=Tree(fixture,L"miller-touch-two-fingers");
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenPath(tab,1);
    AnimationClockFixture::Freeze clock;
    AnimationClockFixture::instant.QuadPart+=Ms(10000);
    FitMillerColumns(s);
    TouchInputTest::Device input;
    TouchInputTest::Install(s);
    Check(s.miller.columns.size()==2,"PRECONDITION: d1 did not open as column 1");
    const float userWidth=s.miller.columns[0].userWidth,width=s.miller.columns[0].width;
    RECT client{}; GetClientRect(s.hwnd,&client);
    const LONG inward=s.rtlLayout ? -1 : 1, sideways=Scale96(60,ViewDpi(s))*inward, apart=Scale96(80,ViewDpi(s));
    const float edge=MillerDividerX(s,0);
    const POINT onDivider{LONG(lroundf(edge)),client.bottom/2};
    const POINT inBand=ThumbPoint(s);
    Check(MillerDividerAt(s,float(onDivider.x))==0,"PRECONDITION: the first finger is not on the divider");
    Check(MillerDividerAt(s,float(inBand.x))<0,"PRECONDITION: the band point is on the divider itself");
    for(const bool band : {false,true}) {
        Regression::Scope scope(band ? "first finger in the edge band" : "first finger on the divider");
        TouchInputTest::Reset(s,input);
        const POINT first=band ? inBand : onDivider;
        Finger one{input,s,input.primary};
        Finger two{input,s,input.primary+1};
        one.Down(first);
        // On the divider, the first finger alone moves it before the second lands.
        POINT at=band ? first : one.Move(first,POINT{first.x+sideways/3,first.y});
        const POINT second{at.x,at.y+apart};
        two.Down(second);
        Check(s.miller.dividerColumn<0 && !s.miller.dividerBand,"a second finger left the divider holding the contact");
        Check(std::fabs(s.miller.columns[0].width-width)<=.5f && s.miller.columns[0].userWidth==userWidth,
            "a divider drag was not undone when a second finger landed");
        at=one.Move(at,POINT{at.x+sideways,at.y});
        const POINT moved=two.Move(second,POINT{second.x+sideways,second.y});
        Check(s.miller.dividerColumn<0 && std::fabs(s.miller.columns[0].width-width)<=.5f,
            "a two-finger swipe resized the Miller column");
        one.Up(at); two.Up(moved);
        Check(std::fabs(s.miller.columns[0].width-width)<=.5f,"the column changed width after a two-finger swipe");
    }
    std::cout<<"PASS: two fingers on a Miller divider or its edge band pan the strip and never resize the column\n";
}
