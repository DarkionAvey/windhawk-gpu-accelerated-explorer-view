// Miller columns (List with the option on). Private fixture folders listed by
// the tab's own workers through the inline-dirs Tab; no manufactured messages.

// A bound column (painting, hit testing, input) sits where the strip's scroll
// puts it: its model place less the scroll (mirrored in RTL). The binding once
// placed every column as if the strip were unscrolled, so the view stayed put
// while the strip's bar and the column hit test moved.
static void TestMillerStripScrollPlacesColumns(const std::wstring& fixture) {
    using namespace InlineDirs;
    StyleFixture::Session style;
    OptionScope option(true);
    struct MillerOption {
        bool previous=g_millerColumns.exchange(true);
        ~MillerOption() { g_millerColumns=previous; }
    } miller;
    constexpr size_t depth=6;
    const auto root=JoinPath(fixture,L"miller-strip");
    MakeFolder(root);
    std::wstring at=root;
    for(size_t d=1;d<=depth;++d) {
        at=JoinPath(at,L"d"+std::to_wstring(d));
        MakeFolder(at); MakeFile(JoinPath(at,L"f.txt"));
    }
    for(bool rtl:{false,true}) {
        Regression::Scope scope(rtl ? "strip rtl" : "strip ltr");
        Tab tab(root,96,rtl);
        auto& s=tab.state;
        ApplyViewLayout(s,{FVM_LIST,16},false,true);
        FinishColumnTransition(s); StopRowTransition(s);
        Check(MillerLayout(s),"List did not present Miller columns");
        for(size_t c=0;c<depth;++c) {
            int row=-1;
            {
                ColumnBinding bound(s,c,true);
                row=tab.Row(L"d"+std::to_wstring(c+1));
            }
            Check(row>=0,"the next fixture folder is not listed in its column");
            OpenMillerFolder(s,c,row);
            tab.Settle();
        }
        Check(s.miller.columns.size()==depth+1,"the path did not open a column per folder");
        // Every entrance has ended: a known instant past their motions.
        AnimationClockFixture::Freeze clock;
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
        FitMillerColumns(s);
        RECT client{}; GetClientRect(s.hwnd,&client);
        const float view=float(client.right-client.left);
        const float limit=s.miller.stripWidth-view;
        Check(limit>1.f,"the fixture's columns do not overflow the view");
        for(const float scroll:{limit*.5f,limit}) {
            Regression::Scope at("scroll="+std::to_string(scroll));
            SetHorizontalScroll(s,scroll);
            Check(Near(s.horizontalScroll,scroll),"the strip did not take the scroll");
            for(size_t c=0;c<s.miller.columns.size();++c) {
                const auto& column=s.miller.columns[c];
                const float left=column.x-scroll;
                const float expected=rtl ? view-left-column.width : left;
                {
                    ColumnBinding bound(s,c);
                    Check(bound.Active() && Near(s.listOriginX,expected),"a bound column ignores the strip's scroll");
                }
                {
                    // Rebound from inside another column (a drag, a rename).
                    ColumnBinding outer(s,0);
                    ColumnBinding inner(s,c,true);
                    Check(Near(s.listOriginX,expected),"a rebound column ignores the strip's scroll");
                }
                Check(MillerColumnAt(s,expected+column.width*.5f)==int(c),"the column hit test disagrees with its place");
            }
        }
    }
    std::cout<<"PASS: scrolled Miller columns are bound, painted and hit where the strip's scroll puts them (LTR and RTL)\n";
}

// Real window resizes (USER delivers WM_SIZE to the overlay's own procedure)
// and zoom refit the strip as auto fit refits Details: the last column fills
// the client area the window reports, every earlier column keeps one width,
// and the horizontal scroll stays within the strip.
static LRESULT CALLBACK MillerResizeSubclass(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
    if(msg==WM_SIZE) return OverlayProc(hwnd,msg,wp,lp);
    return DefSubclassProc(hwnd,msg,wp,lp);
}
static void TestMillerColumnsReflow(const std::wstring& fixture) {
    using namespace InlineDirs;
    StyleFixture::Session style;
    OptionScope option(true);
    struct MillerOption {
        bool previous=g_millerColumns.exchange(true);
        ~MillerOption() { g_millerColumns=previous; }
    } miller;
    const auto root=JoinPath(fixture,L"miller-reflow");
    MakeFolder(root);
    std::wstring at=root;
    for(int d=1;d<=3;++d) { at=JoinPath(at,L"d"+std::to_wstring(d)); MakeFolder(at); MakeFile(JoinPath(at,L"f.txt")); }
    Tab tab(root,96,false);
    auto& s=tab.state;
    ApplyViewLayout(s,{FVM_LIST,16},false,true);
    FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
    for(size_t c=0;c<3;++c) {
        int row=-1;
        { ColumnBinding bound(s,c,true); row=tab.Row(L"d"+std::to_wstring(c+1)); }
        Check(row>=0,"PRECONDITION: the next folder is not listed in its column");
        OpenMillerFolder(s,c,row);
        tab.Settle();
    }
    AnimationClockFixture::Freeze clock;
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    const auto later=[&] { AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10; };
    later(); FitMillerColumns(s);
    Check(SetWindowSubclass(s.hwnd,MillerResizeSubclass,1,0),"PRECONDITION: resize subclass");
    struct Unsubclass { HWND h; ~Unsubclass() { RemoveWindowSubclass(h,MillerResizeSubclass,1); } } unsubclass{s.hwnd};
    // The strip as the window reports its client area.
    const auto fitted=[&](const char* what) {
        Regression::Scope scope(what);
        RECT client{}; GetClientRect(s.hwnd,&client);
        const float view=float(client.right-client.left);
        const auto& cols=s.miller.columns;
        Check(cols.size()==4,"the open columns changed");
        for(size_t c=1;c+1<cols.size();++c) Check(Near(cols[c].width,cols[0].width),"earlier columns do not share one width");
        Check(Near(cols.back().x,cols[0].width*float(cols.size()-1)),"the last column does not follow the earlier ones");
        Check(Near(s.miller.stripWidth,std::max(view,cols.back().x+cols[0].width)),"the strip does not fill the view or keep its last column's width");
        const float limit=std::max(0.f,s.miller.stripWidth-view);
        Check(s.horizontalTarget>=0.f && s.horizontalTarget<=limit+.5f,"the horizontal scroll is aimed outside the strip");
        return limit;
    };
    const auto resize=[&](int width) {
        Check(SetWindowPos(s.hwnd,nullptr,0,0,width,600,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"resize the view");
    };
    resize(1600); later(); fitted("wide");
    resize(500);
    const float narrow=fitted("narrow");
    Check(narrow>1.f,"PRECONDITION: the narrow view does not overflow");
    SetHorizontalScroll(s,narrow);
    resize(1600);
    fitted("widened while scrolled to the end");
    // Zoom (Ctrl+wheel's own row height path): the columns follow the text.
    const float before=s.miller.columns[0].width;
    resize(700);
    ApplyRowHeight(s,double(ZoomHeight96(s))*1.5);
    later(); AdvanceRowHeight(s,true);
    fitted("zoomed in");
    Check(s.miller.columns[0].width>before+1.f,"zooming in did not widen the columns");
    std::cout<<"PASS: Miller columns refit to window resizes and zoom; the last column fills and the scroll stays in the strip\n";
}
