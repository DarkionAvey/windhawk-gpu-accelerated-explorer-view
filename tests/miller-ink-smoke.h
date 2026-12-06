// Folder chevrons take their row's text color in every state, in Miller
// columns and in expandable folders. A theme gives selected rows a text color
// no system palette uses; the independent expectation is that color itself,
// read back from the rendered pixels.
namespace ChevronInk {
using namespace InlineLive;
inline const wchar_t* kTheme=L"<theme><element name=\"FillSelectionRect:selected\" background=\"#202020\" "
    L"border-width=\"0px\" text-color=\"#00c800\" /><element name=\"FillSelectionRect:selected:hover\" "
    L"background=\"#202020\" border-width=\"0px\" text-color=\"#00c800\" /></theme>";
// Pixels in a client rectangle drawn in the selected text color's hue.
inline int Tinted(const std::vector<BYTE>& pixels,UINT width,D2D1_RECT_F rect) {
    int count=0;
    const UINT height=UINT(pixels.size()/4/width);
    for(LONG y=std::max(0L,LONG(rect.top));y<std::min(LONG(height),LONG(rect.bottom));++y)
        for(LONG x=std::max(0L,LONG(rect.left));x<std::min(LONG(width),LONG(rect.right));++x) {
            const BYTE* p=pixels.data()+(size_t(y)*width+x)*4; // BGRA
            if(p[1]>p[0]+60 && p[1]>p[2]+60) ++count;
        }
    return count;
}
// The view's own Paint into its backbuffer, read back (offscreen: the swap
// chain is set aside so nothing is presented).
struct Frame {
    std::vector<BYTE> pixels;
    UINT width=0;
    explicit Frame(ViewState& s) {
        StopRowTransition(s); FinishColumnTransition(s);
        auto swap=std::move(s.swapChain);
        Paint(s);
        s.swapChain=std::move(swap);
        const auto size=s.backbuffer->GetPixelSize();
        ComPtr<ID2D1Bitmap1> cpu;
        const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            s.backbuffer->GetPixelFormat());
        Check(SUCCEEDED(s.target->CreateBitmap(size,nullptr,0,&props,&cpu)) &&
            SUCCEEDED(cpu->CopyFromBitmap(nullptr,s.backbuffer.Get(),nullptr)),"chevron readback");
        D2D1_MAPPED_RECT map{}; Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"chevron map");
        width=size.width; pixels.resize(size_t(size.width)*size.height*4);
        for(UINT32 y=0;y<size.height;++y) memcpy(pixels.data()+size_t(y)*size.width*4,map.bits+y*map.pitch,size.width*4);
        cpu->Unmap();
    }
};
// The theme reaches the view as Windhawk's settings change does: the view
// takes the new snapshot and its palette lane resolves the colors.
inline void ApplyTheme(Live& live) {
    auto& s=live.state;
    s.themeSnapshot=Theme::Snapshot(); QueueContrastPalette(s);
    // Judged against the view's theme at completion: a system settings or
    // theme broadcast meanwhile (another program, a parallel test changing
    // machine settings) reloads the theme into a new, equal snapshot and
    // queues its own palette, which this follows. The pump hands the
    // worker's completion to OverlayProc as the overlay window would.
    bool done=Eventually([&] {
        live.Pump();
        return s.contrastPalette && s.contrastPalette->theme==s.themeSnapshot &&
            s.contrastPalette->revision==s.paletteRevision;
    },30000);
    if(!done) std::cout<<"INK palette="<<(s.contrastPalette!=nullptr)<<" paletteTheme="<<(s.contrastPalette ? s.contrastPalette->theme.get() : nullptr)
        <<" viewTheme="<<s.themeSnapshot.get()<<" current="<<Theme::Snapshot().get()
        <<" revision="<<(s.contrastPalette ? s.contrastPalette->revision : 0)<<"/"<<s.paletteRevision
        <<" queued="<<s.background->paletteJob.has_value()<<" stage="<<s.background->paletteStage.load()
        <<" posted="<<(s.background->paletteResult!=nullptr)<<" target="<<s.background->hwnd<<"/"<<s.hwnd<<" window="<<IsWindow(s.background->hwnd)<<" lifetime="<<s.background->notificationLifetime<<"/"<<s.lifetimeToken<<std::endl;
    Check(done,"the themed palette was not resolved");
}
inline D2D1_RECT_F Shift(D2D1_RECT_F r,float dx) { r.left+=dx; r.right+=dx; return r; }
} // namespace ChevronInk

static void TestMillerChevronInk(const std::wstring& fixture) {
    using namespace ChevronInk;
    ThemeRegression::Fonts();
    OptionEffects::Settings settings;
    settings.Set(L"Columns.millerColumns",L"1");
    ThemeRegression::Load(settings,kTheme);
    const auto root=MakeTree(fixture,L"miller-ink");
    // A second folder beside alphasub: column 1 holds a selected and an
    // unselected folder (the first column is Explorer's own list).
    MakeFolder(JoinPath(JoinPath(root,L"alpha"),L"other"));
    Live live(root,ListedCount(root));
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    ApplyTheme(live);
    MillerParity::PresentList(live);
    // Column 1 (alpha) is the one judged: its folder `sub`, selected there as
    // a click does, opens column 2; `other` stays unselected.
    const int alphaRow=MillerParity::Row(s,0,L"alpha");
    Check(alphaRow>=0,"PRECONDITION: alpha is not listed");
    OpenMillerFolder(s,0,alphaRow);
    live.Settle("the folder's column did not list");
    constexpr size_t kColumn=1;
    const int selectedRow=MillerParity::Row(s,kColumn,L"sub");
    Check(selectedRow>=0,"PRECONDITION: sub is not listed in column 1");
    ActivateMillerColumn(s,int(kColumn));
    { ColumnBinding bound(s,kColumn,true); Select(s,selectedRow,false); }
    MillerSelectionChanged(s,kColumn);
    live.Settle("the selected folder's column did not list");
    Check(s.miller.columns.size()==kColumn+2,"PRECONDITION: the selected folder did not open its column");
    // The column's entrance has ended: a known instant past its motion.
    AnimationClockFixture::Freeze clock;
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
    FitMillerColumns(s);
    Frame shot(s);
    const auto band=[&](const wchar_t* leaf) {
        const int row=MillerParity::Row(s,kColumn,leaf);
        Check(row>=0,"PRECONDITION: the folder is not listed");
        ColumnBinding bound(s,kColumn,true);
        Check(MillerFolderRow(s,row),"PRECONDITION: the row has no chevron");
        // The row after its name, up to the next column: only the chevron
        // draws there.
        const RowVisual visual=LayoutRowVisual(s,row,1.f);
        const float origin=float(ListToClient(s,POINT{0,0}).x);
        const float left=LayoutItem(s,visual).text.right+origin+1.f;
        const float right=s.miller.columns.size()>kColumn+1 ? MillerColumnOriginX(s,kColumn+1) : float(shot.width);
        Check(right-left>InlineTreeChevronBox(s),"PRECONDITION: no room after the name for the chevron");
        return D2D1::RectF(left,visual.top,right,visual.top+visual.height);
    };
    const auto name=[&](const wchar_t* leaf) {
        const int row=MillerParity::Row(s,kColumn,leaf);
        ColumnBinding bound(s,kColumn,true);
        return Shift(LayoutItem(s,LayoutRowVisual(s,row,1.f)).text,float(ListToClient(s,POINT{0,0}).x));
    };
    Check(Tinted(shot.pixels,shot.width,name(L"sub"))>0,"PRECONDITION: the themed selected text color did not draw in column 1");
    Check(Tinted(shot.pixels,shot.width,band(L"sub"))>0,"a selected folder's Miller chevron is not drawn in the row's text color");
    Check(Tinted(shot.pixels,shot.width,band(L"other"))==0,"an unselected folder's Miller chevron took the selected text color");
    std::cout<<"PASS: Miller column chevrons (column 1) draw in their row's state text color\n";
}

static void TestInlineChevronInk(const std::wstring& fixture) {
    using namespace ChevronInk;
    ThemeRegression::Fonts();
    OptionEffects::Settings settings;
    settings.Set(L"Columns.expandableFolders",L"1");
    ThemeRegression::Load(settings,kTheme);
    const auto root=MakeTree(fixture,L"inline-ink");
    Live live(root,ListedCount(root));
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    ApplyTheme(live);
    const int selectedRow=live.Row(L"gamma");
    Check(selectedRow>=0 && live.Row(L"alpha")>=0,"PRECONDITION: the folders are not listed");
    SelectWithModifiers(s,selectedRow,false,false);
    live.Settle("selection");
    Frame shot(s);
    const auto expander=[&](const wchar_t* relative) {
        const int row=live.Row(relative);
        return InlineTreeExpanderRect(s,LayoutItem(s,LayoutRowVisual(s,row,1.f)));
    };
    const auto name=[&](const wchar_t* relative) { return LayoutItem(s,LayoutRowVisual(s,live.Row(relative),1.f)).text; };
    Check(Tinted(shot.pixels,shot.width,name(L"gamma"))>0,"PRECONDITION: the themed selected text color did not draw");
    Check(Tinted(shot.pixels,shot.width,expander(L"gamma"))>0,"a selected folder's expander is not drawn in the row's text color");
    Check(Tinted(shot.pixels,shot.width,expander(L"alpha"))==0,"an unselected folder's expander took the selected text color");
    std::cout<<"PASS: expandable folder chevrons draw in their row's state text color\n";
}
