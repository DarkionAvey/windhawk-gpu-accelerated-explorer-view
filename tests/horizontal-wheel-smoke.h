// The mouse wheel sideways: Shift+wheel, a tilting wheel and the wheel over
// the horizontal bar, in Details columns and on the Miller strip.
namespace HorizontalWheel {
constexpr int kNotch=WHEEL_DELTA;
// One wheel message, with the pointer at a point of the view's client area.
inline void Turn(ViewState& s,UINT message,int delta,WORD keys=0,POINT client={40,60}) {
    ClientToScreen(s.hwnd,&client);
    // A held key is both in the message's flags and in the keyboard state.
    Check(ModifierFixture::active,"PRECONDITION: private modifier keys");
    auto* held=ModifierFixture::active;
    const BYTE shift=held[VK_SHIFT],control=held[VK_CONTROL];
    if(keys&MK_SHIFT) held[VK_SHIFT]=0x80;
    if(keys&MK_CONTROL) held[VK_CONTROL]=0x80;
    OverlayProc(s.hwnd,message,MAKEWPARAM(keys,WORD(short(delta))),MAKELPARAM(client.x,client.y));
    held[VK_SHIFT]=shift; held[VK_CONTROL]=control;
}
// The middle of the horizontal bar, in client coordinates.
inline POINT OnBar(ViewState& s) {
    const auto bar=HorizontalBar(s);
    Check(bar.usable,"PRECONDITION: the view shows no horizontal bar");
    return {LogicalX(s,LONG((bar.left+bar.right)*.5f)),LONG((bar.top+bar.bottom)*.5f)};
}
inline void Expect(float actual,float expected,const char* message) {
    if(std::fabs(actual-expected)>.51f) std::cout<<"WHEEL sideways moved="<<actual<<" expected="<<expected<<std::endl;
    Check(std::fabs(actual-expected)<=.51f,message);
}
// Details with a Name column wider than the view.
struct Details {
    std::vector<std::wstring> names;
    std::unique_ptr<OptionEffects::Canvas> canvas;
    OptionEffects::Settings settings;
    float pitch=0.f;
    Details(const std::wstring& fixture,const wchar_t* name,int dpi,bool rtl) {
        for(int i=0;i<120;++i) names.push_back(L"item "+std::to_wstring(1000+i)+L".txt");
        const auto folder=std::filesystem::path(fixture)/name;
        OptionEffects::MakeFiles(folder,names);
        canvas=std::make_unique<OptionEffects::Canvas>(folder,int(names.size()),dpi,rtl);
        OptionEffects::PrepareProbe(*canvas,settings);
        // Its Name column stays as wide as set: an auto-fit would narrow it.
        canvas->Apply(settings,L"Columns.autoRefitColumns",L"false");
        canvas->Layout(FVM_DETAILS,16);
        pitch=LayoutRowVisual(State(),1,1.f).top-LayoutRowVisual(State(),0,1.f).top;
        Check(pitch>0.f,"PRECONDITION: two rows");
    }
    ViewState& State() {return canvas->state;}
    void Theme(const std::wstring& variables) {
        canvas->Apply(settings,L"theme",variables.empty() ? L"" : L"<theme><variables "+variables+L" /></theme>");
    }
    // Both axes at their start, with room for every distance tried here.
    void Start() {
        auto& s=State();
        canvas->Settle();
        s.columns[0].width=float(Scale96(6000,ViewDpi(s))); UpdateColumns(s);
        // The columns have settled, as once Explorer has read them and a frame showed them.
        s.nativeColumnsDirty=false; s.columnPresentationPending=false;
        SetHorizontalScroll(s,0.f); SetScrollImmediate(s,0.f);
        Check(HorizontalScrollLimit(s)>float(Scale96(4000,ViewDpi(s))),"PRECONDITION: the columns do not overflow the view");
    }
    float Moved(UINT message,int delta,WORD keys) {
        Start(); Turn(State(),message,delta,keys);
        Check(State().scrollTarget==0.f,"a sideways wheel notch scrolled the rows");
        return State().horizontalTarget;
    }
};
}

// One notch moves Windows' characters per notch, in steps as wide as a row is
// high, or what the theme's view-wheel-lines-horizontal says (steps, or px at
// 96 DPI). The vertical setting and variables do not change it.
static void TestHorizontalWheelDistance(const std::wstring& fixture,int dpi,bool rtl) {
    using namespace HorizontalWheel;
    StyleFixture::Session style;
    Details details(fixture,L"wheel-sideways",dpi,rtl);
    auto& s=details.State();
    StyleFixture::wheel=7;
    for(const UINT chars:{3u,5u}) {
        Regression::Scope scope("Windows characters="+std::to_string(chars));
        StyleFixture::wheelChars=chars; details.Theme(L"");
        const float notch=float(chars)*details.pitch;
        Expect(details.Moved(WM_MOUSEWHEEL,-kNotch,MK_SHIFT),notch,"Shift+wheel did not move Windows' characters per notch");
        // A tilt to the right goes to the physical right, which is toward the
        // first column in right-to-left views.
        Expect(details.Moved(WM_MOUSEHWHEEL,rtl ? -kNotch : kNotch,0),notch,"a tilt did not move Windows' characters per notch");
        Expect(details.Moved(WM_MOUSEHWHEEL,rtl ? kNotch : -kNotch,0),0.f,"a tilt away from the last column moved toward it");
        Expect(details.Moved(WM_MOUSEWHEEL,-kNotch/4,MK_SHIFT),notch/4.f,"a partial notch did not move its share");
    }
    // Windows at 0: no movement, unless the theme sets the distance.
    StyleFixture::wheelChars=0; details.Theme(L"");
    Expect(details.Moved(WM_MOUSEWHEEL,-kNotch,MK_SHIFT),0.f,"the wheel scrolled sideways with Windows set to 0 characters");
    for(const double steps:{2.,.5}) {
        details.Theme(L"view-wheel-lines-horizontal=\""+std::to_wstring(steps)+L"\"");
        Expect(details.Moved(WM_MOUSEWHEEL,-kNotch,MK_SHIFT),float(steps)*details.pitch,"the theme's steps did not set the sideways distance");
    }
    details.Theme(L"view-wheel-lines-horizontal=\"37.5px\"");
    Expect(details.Moved(WM_MOUSEWHEEL,-kNotch,MK_SHIFT),float(37.5*dpi/96.),"the theme's px did not set the sideways distance");
    Turn(s,WM_MOUSEWHEEL,-kNotch);
    Expect(s.scrollTarget,7.f*details.pitch,"the sideways variable changed the vertical distance");
    StyleFixture::wheelChars=3; details.Theme(L"view-wheel-lines-list=\"9\" view-wheel-lines-grid=\"9\"");
    Expect(details.Moved(WM_MOUSEWHEEL,-kNotch,MK_SHIFT),3.f*details.pitch,"the vertical variables changed the sideways distance");
    details.Theme(L"");
    std::cout<<"PASS: a sideways wheel notch moves Windows' characters, or the theme's steps or px\n";
}

// Both axes ease alike: after the same time, the same notch has covered the
// same share of its distance. Fast notches add up, and smooth scrolling off
// moves at once.
static void TestHorizontalWheelSmooth(const std::wstring& fixture) {
    using namespace HorizontalWheel;
    StyleFixture::Session style;
    Details details(fixture,L"wheel-smooth",96,false);
    auto& s=details.State();
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    StyleFixture::wheel=StyleFixture::wheelChars=3; details.Theme(L"");
    const float notch=3.f*details.pitch;
    AnimationClockFixture::Freeze clock;
    const auto wait=[&](double ms) {
        AnimationClockFixture::instant.QuadPart+=LONGLONG(s.qpcFrequency*ms/1000.);
        AdvanceAnimationFrame(s,false);
    };
    details.Start();
    Turn(s,WM_MOUSEWHEEL,-kNotch); Turn(s,WM_MOUSEWHEEL,-kNotch,MK_SHIFT);
    Check(s.horizontalScroll==0.f && s.horizontalAnimating,"a sideways notch jumped instead of easing");
    for(const double part:{.25,.25,.25}) {
        wait(kScrollSmoothingDurationMs*part);
        Check(s.horizontalScroll>0.f && s.horizontalScroll<notch,"PRECONDITION: the notch is not under way");
        Expect(s.horizontalScroll,s.scrollNow,"the sideways motion differs from the vertical one");
    }
    // A second notch during the first adds to its destination.
    Turn(s,WM_MOUSEWHEEL,-kNotch,MK_SHIFT);
    Expect(s.horizontalTarget,2.f*notch,"a fast second notch lost distance");
    wait(kScrollSmoothingDurationMs*2.);
    Expect(s.horizontalScroll,2.f*notch,"the sideways motion missed its destination");
    Check(!s.horizontalAnimating,"the sideways motion did not end");
    g_smooth=false;
    details.Start(); Turn(s,WM_MOUSEWHEEL,-kNotch,MK_SHIFT);
    Expect(s.horizontalScroll,notch,"smooth scrolling off did not move at once");
    Check(!s.horizontalAnimating,"smooth scrolling off left a sideways motion");
    std::cout<<"PASS: sideways wheel scrolling eases as vertical scrolling does\n";
}

// The wheel over the horizontal bar scrolls sideways; over the rows it scrolls
// them; with Ctrl it still zooms.
static void TestHorizontalWheelOverBar(const std::wstring& fixture) {
    using namespace HorizontalWheel;
    StyleFixture::Session style;
    for(const bool rtl:{false,true}) {
        Regression::Scope scope(rtl ? "rtl" : "ltr");
        Details details(fixture,rtl ? L"wheel-bar-rtl" : L"wheel-bar",96,rtl);
        auto& s=details.State();
        StyleFixture::wheel=StyleFixture::wheelChars=3; details.Theme(L"");
        details.Start();
        const POINT bar=OnBar(s);
        Turn(s,WM_MOUSEWHEEL,-kNotch,0,bar);
        Check(s.scrollTarget==0.f,"the wheel over the horizontal bar scrolled the rows");
        Expect(s.horizontalTarget,3.f*details.pitch,"the wheel over the horizontal bar did not scroll sideways");
        details.Start();
        Turn(s,WM_MOUSEWHEEL,-kNotch,0,{bar.x,LONG(s.headerPx+details.pitch*2.f)});
        Expect(s.scrollTarget,3.f*details.pitch,"the wheel over the rows did not scroll them");
        Check(s.horizontalTarget==0.f,"the wheel over the rows scrolled sideways");
        details.Start();
        const int size=ZoomHeight96(s);
        Turn(s,WM_MOUSEWHEEL,kNotch,MK_CONTROL,bar);
        Check(s.horizontalTarget==0.f && ZoomHeight96(s)>size,"Ctrl+wheel over the horizontal bar did not zoom");
        details.canvas->Settle();
    }
    std::cout<<"PASS: the wheel over the horizontal bar scrolls sideways\n";
}

// The Miller strip: Shift+wheel, a tilt and the wheel over its bar move it
// with the same easing, whichever column is under the pointer.
static void TestHorizontalWheelMillerStrip(const std::wstring& fixture) {
    using namespace HorizontalWheel;
    ModifierFixture::Session modifiers;
    MillerHeldReplace::Strip strip(fixture,L"miller-wheel");
    auto& s=strip.live->state;
    struct Smooth {bool previous=g_smooth.exchange(true); ~Smooth() {g_smooth=previous;}} smooth;
    RECT full{}; FullClientRect(s,&full);
    const float viewport=float(full.right-full.left);
    for(auto& column:s.miller.columns) column.userWidth=viewport;
    FitMillerColumns(s); strip.Settled();
    Check(s.miller.stripWidth-viewport>viewport,"PRECONDITION: the strip is not wider than the view");
    UINT chars=3;
    Check(SystemParametersInfoW(SPI_GETWHEELSCROLLCHARS,0,&chars,0) && chars && chars<=100,"PRECONDITION: Windows' wheel characters");
    float pitch=0.f;
    {
        ColumnBinding bound(s,1,true);
        pitch=LayoutRowVisual(s,1,1.f).top-LayoutRowVisual(s,0,1.f).top;
    }
    const float notch=std::min(float(chars)*pitch,s.miller.stripWidth-viewport);
    const auto check=[&](const char* how,UINT message,int delta,WORD keys,POINT at) {
        Regression::Scope scope(how);
        SetHorizontalScroll(s,0.f);
        Turn(s,message,delta,keys,at);
        Check(s.horizontalScroll==0.f && s.horizontalAnimating,"the strip did not ease");
        Expect(s.horizontalTarget,notch,"the strip did not move one notch");
        AnimationClockFixture::instant.QuadPart+=LONGLONG(s.qpcFrequency*kScrollSmoothingDurationMs*2./1000.);
        AdvanceAnimationFrame(s,false);
        Expect(s.horizontalScroll,notch,"the strip missed its destination");
    };
    const POINT row{40,LONG(pitch*1.5f)};
    check("Shift+wheel",WM_MOUSEWHEEL,-kNotch,MK_SHIFT,row);
    check("tilt",WM_MOUSEHWHEEL,kNotch,0,row);
    check("over the bar",WM_MOUSEWHEEL,-kNotch,0,OnBar(s));
    SetHorizontalScroll(s,0.f);
    Turn(s,WM_MOUSEWHEEL,-kNotch,0,row);
    Check(s.horizontalTarget==0.f,"the wheel over a column's rows moved the strip");
    std::cout<<"PASS: the wheel moves the Miller strip sideways with easing\n";
}
