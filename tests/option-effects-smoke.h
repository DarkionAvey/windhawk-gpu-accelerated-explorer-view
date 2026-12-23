// User options verified by their result, not merely by a changed value.
//
// Canvas tests: real private files in a real ExplorerBrowser, the production
// settings handler (LoadSettings + kMsgSettings), then GPU pixels read back
// from the actual renderer. Expected geometry comes from the option value,
// DPI arithmetic and an independent DirectWrite measurement of the configured
// font; never from the mod's own layout helpers.
//
// Live sweep: the production AttachView on a genuine DefView, the production
// Wh_ModSettingsChanged broadcast and a real message loop. Every value of
// every option is applied in every view while the view is idle or busy
// (zoom, rename, hover/scroll, pinch, scrollbar drag); a crash is reported
// with the option, value, view and state that caused it.
//
// Adding an option: list it in OptionCatalog (options-smoke.h) and in
// kCoverage below with the release test that asserts its visible effect.
// option-coverage fails until both are done.
namespace OptionEffects {
using Values=std::map<std::wstring,std::wstring>;

// Where each option's user-visible effect is asserted.
struct Coverage { const wchar_t* key; const wchar_t* test; };
inline const Coverage kCoverage[]={
    {L"theme",L"theme-selection"},
    {L"Appearance.rowHeight",L"option-effects-list"},
    {L"Appearance.fontSizePercent",L"option-effects-list"},
    {L"Appearance.nativeGridTextPercent",L"option-effects-grid"},
    {L"Appearance.fontFamily",L"option-effects-appearance"},
    {L"Appearance.textAntialiasing",L"option-effects-appearance"},
    {L"Appearance.secondaryTextOpacity",L"option-effects-appearance"},
    {L"Appearance.dimDotFiles",L"option-effects-appearance"},
    {L"Appearance.middleEllipsis",L"option-effects-appearance"},
    {L"Appearance.listThumbnails",L"user-options"},
    {L"Appearance.zebraStripes",L"option-effects-appearance"},
    {L"Appearance.zebraOpacity",L"option-effects-appearance"},
    {L"Appearance.showEmptyRows",L"option-effects-appearance"},
    {L"Appearance.edgeMargin",L"option-effects-appearance"},
    {L"Selection.filenameOnlySelection",L"option-effects-list"},
    {L"Selection.selectionColor",L"option-effects-appearance"},
    {L"Selection.selectionOpacity",L"option-effects-appearance"},
    {L"Selection.selectionRadius",L"option-effects-appearance"},
    {L"Selection.gridSelectionRadius",L"option-effects-grid"},
    {L"Selection.marqueeOpacity",L"option-effects-appearance"},
    {L"Hover.detailedTooltips",L"item-tips"},
    {L"Hover.animateHover",L"user-options"},
    {L"Hover.hoverOpacity",L"option-effects-appearance"},
    {L"Hover.hoverSelectedOpacity",L"option-effects-appearance"},
    {L"Navigation.showNativeViewToggleButton",L"option-live-sweep-details"},
    {L"Navigation.smoothScrolling",L"user-options"},
    {L"Navigation.touchpadDirectManipulation",L"style-events"},
    {L"Navigation.touchpadSwipeNavigation",L"touch-input"},
    {L"Navigation.showScrollbar",L"user-options"},
    {L"Navigation.instantScrollbarScrub",L"user-options"},
    {L"Gestures.doubleClickUp",L"additional-gestures"},
    {L"Gestures.middleClickNewTab",L"additional-gestures"},
    {L"Gestures.twoFingerContextMenu",L"additional-gestures"},
    {L"Gestures.zoomGesture",L"option-effects-zoom"},
    {L"Columns.folderPlacement",L"option-live-sweep-details"},
    {L"Columns.autoRefitColumns",L"resize-auto-refit"},
    {L"Columns.expandableFolders",L"inline-dirs-expand-collapse"},
    {L"Columns.millerColumns",L"miller-first-column-motion"},
    {L"logVerbosity",L"user-options"},
};

// Settings host for the production LoadSettings path. Records which options
// a test changed so it can prove it exercised everything it claims.
struct Settings {
    Values values=OptionCatalog::Defaults();
    std::set<std::wstring> touched;
    Settings() {SettingsFixture::values=&values; LoadSettings();}
    ~Settings() {values=OptionCatalog::Defaults(); LoadSettings(); SettingsFixture::values=nullptr;}
    Settings(const Settings&)=delete;
    Settings& operator=(const Settings&)=delete;
    void Set(const std::wstring& key,const std::wstring& value) {
        Check(values.contains(key),"option test used a key that is not in the settings schema");
        values[key]=value; touched.insert(key);
    }
    void Reset(const std::wstring& key) {values[key]=OptionCatalog::Defaults().at(key);}
    void RequireExercised(const wchar_t* test) const {
        for(const auto& coverage:kCoverage) if(!wcscmp(coverage.test,test) && !touched.contains(coverage.key))
            throw std::runtime_error("option effect test did not exercise "+Regression::Narrow(coverage.key)+
                ", which kCoverage assigns to it");
    }
};

inline std::string Text(const std::wstring& key,const std::wstring& value) {
    return "option "+Regression::Narrow(key)+"="+Regression::Narrow(value);
}
inline const char* ModeName(UINT mode,int size) {
    switch(mode) {
    case FVM_DETAILS: return "Details";
    case FVM_LIST: return "List";
    case FVM_SMALLICON: return "Small icons";
    case FVM_TILE: return "Tiles";
    default: return size>=96 ? "Large icons" : "Medium icons";
    }
}

inline void MakeFiles(const std::filesystem::path& folder,const std::vector<std::wstring>& files,
                      const std::vector<std::wstring>& folders={}) {
    Check(std::filesystem::create_directory(folder),"option fixture folder");
    for(const auto& name:files) {
        HANDLE file=CreateFileW((folder/name).c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        Check(file!=INVALID_HANDLE_VALUE,"option fixture file");
        const char bytes[]="option fixture"; DWORD written=0;
        WriteFile(file,bytes,sizeof(bytes),&written,nullptr); CloseHandle(file);
    }
    for(const auto& name:folders) Check(CreateDirectoryW((folder/name).c_str(),nullptr)!=FALSE,"option fixture subfolder");
}

// ---------------------------------------------------------------- pixels --
struct Box {
    int left=INT_MAX,top=INT_MAX,right=INT_MIN,bottom=INT_MIN;  // Inclusive.
    bool Empty() const {return right<left;}
    int Width() const {return Empty() ? 0 : right-left+1;}
    int Height() const {return Empty() ? 0 : bottom-top+1;}
    void Add(int x,int y) {left=std::min(left,x); right=std::max(right,x); top=std::min(top,y); bottom=std::max(bottom,y);}
};
struct Image {
    int width=0,height=0;
    std::vector<BYTE> bgra;  // Premultiplied, as the swap chain stores it.
    const BYTE* At(int x,int y) const {return bgra.data()+(size_t(y)*width+x)*4;}
    BYTE Alpha(int x,int y) const {return At(x,y)[3];}
    // Failure evidence: a 32-bit BMP in the working directory, which the
    // runner retains with the logs. Alpha is kept so transparent pixels show.
    void Save(const std::string& name) const {
        BITMAPFILEHEADER file{}; BITMAPV5HEADER info{};
        info.bV5Size=sizeof(info); info.bV5Width=width; info.bV5Height=-height; info.bV5Planes=1;
        info.bV5BitCount=32; info.bV5Compression=BI_BITFIELDS; info.bV5RedMask=0x00FF0000;
        info.bV5GreenMask=0x0000FF00; info.bV5BlueMask=0x000000FF; info.bV5AlphaMask=0xFF000000;
        file.bfType=0x4D42; file.bfOffBits=sizeof(file)+sizeof(info); file.bfSize=DWORD(file.bfOffBits+bgra.size());
        std::ofstream out(name,std::ios::binary);
        out.write(reinterpret_cast<const char*>(&file),sizeof(file)); out.write(reinterpret_cast<const char*>(&info),sizeof(info));
        out.write(reinterpret_cast<const char*>(bgra.data()),std::streamsize(bgra.size()));
        std::cout<<"SAVED "<<name<<std::endl;
    }
    template<class Predicate> Box Find(RECT area,Predicate predicate) const {
        Box box;
        for(int y=std::max<LONG>(0,area.top);y<std::min<LONG>(height,area.bottom);++y)
            for(int x=std::max<LONG>(0,area.left);x<std::min<LONG>(width,area.right);++x)
                if(predicate(At(x,y))) box.Add(x,y);
        return box;
    }
};
// Opaque #FF0000 at 100% opacity: the probe selection colour.
inline bool Red(const BYTE* p) {return p[2]>=250 && p[1]<=8 && p[0]<=8 && p[3]>=250;}
inline bool Ink(const BYTE* p) {return p[3]>=128;}       // Half-covered edge: glyph heights.
inline bool Coverage(const BYTE* p) {return p[3]>=32;}  // Any visible glyph pixel: extents.

// The font the renderer actually uses, measured independently.
struct FontProbe {
    ComPtr<IDWriteTextFormat> format;
    explicit FontProbe(IDWriteTextFormat* like,const std::wstring& family={}) {
        Check(like!=nullptr,"option probe has no renderer text format");
        std::wstring name=family;
        if(name.empty()) {
            name.resize(like->GetFontFamilyNameLength()+1);
            Check(SUCCEEDED(like->GetFontFamilyName(name.data(),UINT32(name.size()))),"renderer font family");
            name.resize(wcslen(name.c_str()));
        }
        ComPtr<IDWriteFontCollection> collection; like->GetFontCollection(&collection);
        Check(SUCCEEDED(g_writeFactory->CreateTextFormat(name.c_str(),collection.Get(),like->GetFontWeight(),
            like->GetFontStyle(),like->GetFontStretch(),like->GetFontSize(),L"",&format)),"independent probe format");
    }
    float Advance(const std::wstring& text) const {
        ComPtr<IDWriteTextLayout> layout; DWRITE_TEXT_METRICS metrics{};
        Check(SUCCEEDED(g_writeFactory->CreateTextLayout(text.c_str(),UINT32(text.size()),format.Get(),
            100000.f,1000.f,&layout)) && SUCCEEDED(layout->GetMetrics(&metrics)),"independent text advance");
        return metrics.width;
    }
    float CapHeight() const {
        ComPtr<IDWriteFontCollection> collection; format->GetFontCollection(&collection);
        if(!collection) Check(SUCCEEDED(g_writeFactory->GetSystemFontCollection(&collection)),"system fonts");
        std::wstring name(format->GetFontFamilyNameLength()+1,L'\0');
        format->GetFontFamilyName(name.data(),UINT32(name.size()));
        UINT32 index=0; BOOL exists=FALSE; ComPtr<IDWriteFontFamily> family; ComPtr<IDWriteFont> font;
        Check(SUCCEEDED(collection->FindFamilyName(name.c_str(),&index,&exists)),"probe family lookup");
        if(!exists) Check(SUCCEEDED(collection->FindFamilyName(L"Segoe UI",&index,&exists)) && exists,"probe fallback family");
        Check(SUCCEEDED(collection->GetFontFamily(index,&family)) &&
            SUCCEEDED(family->GetFirstMatchingFont(format->GetFontWeight(),format->GetFontStretch(),
                format->GetFontStyle(),&font)),"probe font face");
        DWRITE_FONT_METRICS metrics{}; font->GetMetrics(&metrics);
        return format->GetFontSize()*metrics.capHeight/metrics.designUnitsPerEm;
    }
};

// Real Shell folder in a private offscreen ExplorerBrowser, painted by the
// GPU renderer into a buffer that is read back before presentation.
struct Canvas {
    StyleFixture::Session style;
    ModifierFixture::Session modifiers;  // Ctrl+wheel must not inherit the desktop's Shift.
    LANGID language=UiLocaleFixture::language;
    ProviderSelectionFixture::Browser host{true};
    ViewState& state=host.state;
    FocusFixture::Session focus{host.frame,host.state.hwnd};
    std::filesystem::path folder;
    Canvas(const std::filesystem::path& path,int count,int dpi,bool rtl) : folder(path) {
        StyleFixture::dpi=UINT(dpi);
        if(!g_writeFactory) Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))),"option canvas fonts");
        host.Navigate(path.wstring(),count);
        // The mod derives direction from the Shell UI on every settings change;
        // an RTL UI language makes that genuinely RTL, not just this flag.
        if(rtl) UiLocaleFixture::language=MAKELANGID(LANG_ARABIC,SUBLANG_ARABIC_SAUDI_ARABIA);
        state.rtlLayout=ShellUiIsRtl(state);
        Check(state.rtlLayout==rtl,"option canvas direction");
        state.deferColumnProviders=false;
        state.featureInitializationStep=kOverlayFeatureSteps;  // A fully initialized overlay requests Details values.
        FinishColumnTransition(state); RefreshExplorerColumns(state,true);
        state.nativeTextColor=state.nativeHeaderTextColor=RGB(255,255,255);
        state.textFormatsDirty=true;
        Check(EnsureTarget(state),"option canvas GPU target");
        // Like the real overlay window, receive every private worker/selection
        // message (Details values, selection imports, hints). Painting stays
        // explicit so frames can be read back before presentation.
        Check(SetWindowSubclass(state.hwnd,Forward,kCanvasSubclass,0),"option canvas private messages");
    }
    ~Canvas() {RemoveWindowSubclass(state.hwnd,Forward,kCanvasSubclass); UiLocaleFixture::language=language;}
    static constexpr UINT_PTR kCanvasSubclass=0x0BE;
    static LRESULT CALLBACK Forward(HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR) {
        if(message>=WM_APP && message<0xC000) return OverlayProc(hwnd,message,wp,lp);
        return DefSubclassProc(hwnd,message,wp,lp);
    }
    void Settle() {
        Check(Eventually([&] {
            // The overlay's column fit (auto-fit) reaches OverlayProc, as on its window.
            for(MSG m{}; PeekMessageW(&m,state.hwnd,kMsgColumnFitReady,kMsgColumnFitReady,PM_REMOVE);)
                OverlayProc(state.hwnd,m.message,m.wParam,m.lParam);
            // Highlight opacities and colours are drawn from the palette the
            // worker rebuilds after a settings change; wait for this revision's.
            for(MSG m{}; PeekMessageW(&m,state.hwnd,kMsgPaletteReady,kMsgPaletteReady,PM_REMOVE);)
                OverlayProc(state.hwnd,m.message,m.wParam,m.lParam);
            host.Pump(); ReceiveDirectoryResults(state);
            const bool palette=!state.paletteRevision ||
                (state.contrastPalette && state.contrastPalette->revision==state.paletteRevision);
            return state.loaded && !state.directoryPending && palette;},30000),"option canvas did not settle after a change");
        AdvanceRowHeight(state,true); StopRowTransition(state); StopScrollAnimation(state);
        StopHoverAnimation(state); StopKeyboardSelectionAnimation(state); FinishColumnTransition(state);
        state.hovered=-1;
    }
    // What Windhawk does on a settings change, delivered to this tab's owner.
    // The cross-window broadcast itself is covered by the live sweep.
    void Apply(Settings& settings,const std::wstring& key,const std::wstring& value) {
        Regression::Scope scope(Text(key,value));
        settings.Set(key,value); LoadSettings();
        OverlayProc(state.hwnd,kMsgSettings,0,0);
        Settle();
    }
    // Change the native view like a user command does; the GPU follows the
    // native mode on every later settings change, so both must agree.
    void Layout(UINT mode,int size) {
        {
            NativeViewInput input(&state,true);
            Check(SUCCEEDED(state.folderView->SetViewModeAndIconSize(FOLDERVIEWMODE(mode),size)),"option canvas native view mode");
        }
        ApplyViewLayout(state,{mode,size},false); state.cachedNativeMode=mode;
        state.textFormatsDirty=true; MakeTextFormats(state); UpdateMetrics(state); UpdateColumns(state);
        SetScrollImmediate(state,0); Settle();
        Check(state.cachedNativeMode==mode && state.gridView==IsIconViewMode(mode),"option canvas GPU and native view modes disagree");
    }
    int Row(const std::wstring& name) const {
        const int row=GpuRowForNativePath(state,(folder/name).wstring());
        Check(row>=0,"option canvas row is missing");
        // Probes measure on screen: bring the item (and the row after it) into view.
        const float top=DocumentRowTop(state,row), bottom=top+DisplayRowHeight(state,row)*3.f;
        if(top<state.scrollNow || bottom>state.scrollNow+float(ViewHeight(state)))
            SetScrollImmediate(state,std::max(0.f,top-state.rowPx));
        return row;
    }
    void Select(std::initializer_list<int> rows) {
        state.selectedFlags.assign(size_t(state.total),0);
        for(int row:rows) state.selectedFlags[size_t(row)]=1;
        state.selected=state.anchor=rows.size() ? *rows.begin() : -1;
        state.keyboardCaretVisible=false;
    }
    Image Render() {
        // Read the buffer just drawn, before Present rotates the flip chain.
        struct Detach {
            ViewState& state; ComPtr<IDXGISwapChain1> swap; HANDLE latency;
            ~Detach() {state.swapChain=std::move(swap); state.frameLatencyWaitable=latency;}
        } detach{state,std::move(state.swapChain),std::exchange(state.frameLatencyWaitable,nullptr)};
        // Measure the settled result: rasterize all text and let option-driven
        // transitions (such as dotfile opacity) reach their destination.
        // Column fitting can become ready after Settle (when its details
        // arrive); its Name-cell animation is a transition like opacity.
        Check(Eventually([&] {Paint(state); return !state.textRasterPending && !state.itemOpacityAnimating &&
                !state.columnTransitionActive;},10000) &&
            state.backbuffer && state.visible,"option canvas did not finish a settled GPU frame");
        const auto size=state.backbuffer->GetPixelSize();
        ComPtr<ID2D1Bitmap1> cpu;
        const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            state.backbuffer->GetPixelFormat());
        Check(SUCCEEDED(state.target->CreateBitmap(size,nullptr,0,&props,&cpu)) &&
            SUCCEEDED(cpu->CopyFromBitmap(nullptr,state.backbuffer.Get(),nullptr)),"option canvas readback");
        D2D1_MAPPED_RECT map{}; Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"option canvas map");
        Image image; image.width=int(size.width); image.height=int(size.height);
        image.bgra.resize(size_t(image.width)*image.height*4);
        for(int y=0;y<image.height;++y) memcpy(image.bgra.data()+size_t(y)*image.width*4,map.bits+size_t(y)*map.pitch,size_t(image.width)*4);
        cpu->Unmap();
        return image;
    }
    // Physical pixel span of a logical horizontal range.
    std::pair<int,int> Span(float left,float right) const {
        RECT client{}; GetClientRect(state.hwnd,&client);
        return state.rtlLayout ? std::pair<int,int>{int(client.right-right),int(client.right-left)} :
            std::pair<int,int>{int(left),int(right)};
    }
    // Vertical band and name region of an item, used only to choose where to look.
    RECT RowBand(int row) const {
        const auto visual=LayoutRowVisual(state,row,1.f);
        RECT client{}; GetClientRect(state.hwnd,&client);
        return {0,LONG(std::floor(visual.top))-2,client.right,LONG(std::ceil(visual.top+visual.height))+2};
    }
    RECT NameArea(int row) {
        const auto g=LayoutItem(state,LayoutRowVisual(state,row,1.f));
        if(state.gridView) {
            // Small icons put the caption beside the icon; larger grids below it.
            if(g.text.left>=g.icon.right) {
                const auto span=Span(g.icon.right+1.f,g.cell.right);
                return {span.first,LONG(std::floor(g.cell.top)),span.second,LONG(std::ceil(g.cell.bottom))};
            }
            const auto span=Span(g.cell.left,g.cell.right);
            return {span.first,LONG(std::ceil(g.icon.bottom))+1,span.second,LONG(std::ceil(g.cell.bottom))};
        }
        const float end=ColumnsPresented(state) ? NameColumnEnd(state) : ListEndX(state);
        const auto span=Span(g.icon.right+1.f,end);
        const RECT band=RowBand(row);
        // Only the list's own viewport: a Name column wider than the view
        // (overflowing columns) must not take in the scrollbar beside it.
        RECT client{}; GetClientRect(state.hwnd,&client);
        const LONG viewport=LONG(ListViewportWidth(state));
        const LONG left=state.rtlLayout ? client.right-viewport : 0, right=state.rtlLayout ? client.right : viewport;
        return {std::max<LONG>(span.first,left),band.top,std::min<LONG>(span.second,right),band.bottom};
    }
};

// Ink of a name, then the probe selection over it: the highlight must cover
// every glyph pixel, with the configured padding, and nothing should depend
// on the renderer's own idea of where the text is.
struct Highlight { Box ink, fill, firstUncovered; int uncovered=0; Image plain, selected; void Save(const std::string& name) const {plain.Save(name+"-plain.bmp"); selected.Save(name+"-selected.bmp");} };
inline Highlight MeasureHighlight(Canvas& canvas,int row) {
    canvas.Select({});
    const auto plain=canvas.Render();
    const RECT area=canvas.NameArea(row);
    Highlight result;
    result.ink=plain.Find(area,Coverage);
    canvas.Select({row});
    const auto selected=canvas.Render();
    RECT band=canvas.state.gridView ? RECT{0,0,selected.width,selected.height} : canvas.RowBand(row);
    if(canvas.state.gridView) {
        const auto g=LayoutItem(canvas.state,LayoutRowVisual(canvas.state,row,1.f));
        const auto span=canvas.Span(g.cell.left-2.f,g.cell.right+2.f);
        band={span.first,LONG(g.cell.top)-2,span.second,LONG(g.cell.bottom)+2};
    }
    result.fill=selected.Find(band,Red);
    for(int y=std::max<LONG>(0,area.top);y<std::min<LONG>(plain.height,area.bottom);++y)
        for(int x=std::max<LONG>(0,area.left);x<std::min<LONG>(plain.width,area.right);++x)
            if(Coverage(plain.At(x,y)) && selected.Alpha(x,y)<250) {++result.uncovered; result.firstUncovered.Add(x,y);}
    result.plain=plain; result.selected=selected;
    canvas.Select({});
    Check(!result.ink.Empty(),"option probe found no filename ink");
    Check(!result.fill.Empty(),"option probe found no selection highlight");
    return result;
}

inline void PrepareProbe(Canvas& canvas,Settings& settings) {
    canvas.Apply(settings,L"Selection.selectionColor",L"#FF0000");
    canvas.Apply(settings,L"Selection.selectionOpacity",L"100");
    canvas.Apply(settings,L"Selection.selectionRadius",L"0");
    canvas.Apply(settings,L"Selection.gridSelectionRadius",L"0");
    canvas.Apply(settings,L"Appearance.zebraStripes",L"false");
    canvas.Apply(settings,L"Hover.animateHover",L"false");
}

// List/Details: filename-only highlight must span exactly the name.
inline void CheckFilenameHighlight(Canvas& canvas,const std::wstring& name,const char* where) {
    auto& state=canvas.state;
    const int dpi=ViewDpi(state);
    const int row=canvas.Row(name);
    const auto h=MeasureHighlight(canvas,row);
    const float pad=float(Scale96(7,dpi));
    // The name as Explorer shows it: Folder Options may hide its extension.
    const float advance=FontProbe(state.textFormat.Get()).Advance(EntryLabel(state.entries[size_t(row)]));
    const float bearing=.15f*state.fontPx+2.f;
    const int leading=h.ink.left-h.fill.left, trailing=h.fill.right-h.ink.right;
    // An ellipsized name is highlighted to its visible end; the exact width
    // applies when the whole name fits the item's text area (the Name cell
    // less its trailing gap), which the row was laid out with.
    const auto text=LayoutItem(state,LayoutRowVisual(state,row,1.f)).text;
    // Filename layouts use the box's width rounded to whole pixels: a name
    // beyond that width is ellipsized, however small the excess.
    const bool fits=advance<=std::round(text.right-text.left);
    const bool exact=!fits || std::abs(h.fill.Width()-(advance+2*pad))<=2.5f;
    if(h.uncovered || !exact || leading<pad-2 || trailing<pad-2.5f || leading>pad+bearing || trailing>pad+bearing)
        std::cout<<"FILENAME HIGHLIGHT "<<where<<" name="<<Regression::Narrow(name)<<" shown="<<Regression::Narrow(EntryLabel(state.entries[size_t(row)]))<<" row="<<row<<" formatSize="<<state.textFormat->GetFontSize()<<" scroll="<<state.scrollNow<<" zoomAnimating="<<state.zoomAnimating<<" fill="<<h.fill.left<<".."<<h.fill.right
            <<" ink="<<h.ink.left<<".."<<h.ink.right<<" expected-width="<<advance+2*pad<<" font="<<state.fontPx
            <<" uncovered="<<h.uncovered<<" dpi="<<dpi<<" rtl="<<state.rtlLayout
            <<" text="<<text.left<<".."<<text.right<<" columns="<<state.columnTransitionActive
            <<" refit="<<state.autoRefitPending<<" fitEpoch="<<state.columnFitPendingEpoch<<std::endl, h.Save("option-filename-highlight");
    Check(!h.uncovered,"filename-only highlight left part of the filename uncovered");
    Check(exact,"filename-only highlight width differs from the measured filename plus its padding");
    Check(leading>=pad-2 && trailing>=pad-2.5f && leading<=pad+bearing && trailing<=pad+bearing,
        "filename-only highlight padding is not the configured inset on both sides");
}
inline void CheckFullRowHighlight(Canvas& canvas,const std::wstring& name) {
    const auto h=MeasureHighlight(canvas,canvas.Row(name));
    RECT client{}; GetClientRect(canvas.state.hwnd,&client);
    if(h.uncovered || h.fill.Width()<client.right-Scale96(40,ViewDpi(canvas.state))) {
        std::cout<<"FULL ROW fill="<<h.fill.left<<".."<<h.fill.right<<" uncovered="<<h.uncovered<<" client="<<client.right
            <<" content="<<canvas.state.columnContentWidth<<" viewport="<<ListViewportWidth(canvas.state)<<" hscroll="<<canvas.state.horizontalScroll<<std::endl;
        h.Save("option-full-row");
    }
    Check(!h.uncovered && h.fill.Width()>=client.right-Scale96(40,ViewDpi(canvas.state)),
        "full-row highlight did not span the row");
}
// Text size: the DirectWrite format and the rendered capital height.
inline void CheckFont(Canvas& canvas,float expected,const std::wstring& capitals,const char* what) {
    auto& state=canvas.state;
    Check(state.textFormat && std::abs(state.textFormat->GetFontSize()-float(expected))<.01f,what);
    canvas.Select({});
    const int row=canvas.Row(capitals);  // Scrolls it into view before the frame is drawn.
    const auto image=canvas.Render();
    const RECT area=canvas.NameArea(row);
    // Any visible coverage: thin stems of small text never reach 50%. The
    // antialiased fringe adds up to a pixel above and below the cap height.
    const auto ink=image.Find(area,Coverage);
    const float cap=FontProbe(state.textFormat.Get()).CapHeight();
    const bool capMatches=ink.Height()>=cap-1.f-cap*.05f && ink.Height()<=cap+2.5f+cap*.05f;
    if(!capMatches) {
        std::cout<<"FONT "<<what<<" expected-px="<<expected<<" cap="<<cap<<" ink-height="<<ink.Height()
            <<" area="<<area.left<<","<<area.top<<","<<area.right<<","<<area.bottom<<" image="<<image.width<<"x"<<image.height
            <<" row="<<state.rowPx<<" header="<<state.headerPx<<" total="<<state.total<<" scroll="<<state.scrollNow<<std::endl;
        for(const auto& c:state.columns) std::cout<<"  COLUMN "<<c.start<<"-"<<c.end<<" width="<<c.width<<std::endl;
        std::cout<<"  hscroll="<<state.horizontalScroll<<" content="<<state.columnContentWidth<<" viewport="<<ListViewportWidth(state)<<std::endl;
        image.Save("option-font-failure.bmp");
    }
    Check(capMatches,"rendered capital height does not match the configured text size");
}
// The list text floor is 7 px at 96 DPI, scaled like every view distance.
inline int ListFont(int row96,int percent,int dpi) {return std::max(Scale96(7,dpi),MulDiv(Scale96(row96,dpi),percent,100));}

// Row pitch from two highlighted rows two apart.
inline void CheckRowPitch(Canvas& canvas,int row96) {
    auto& state=canvas.state;
    const int first=canvas.Row(L"filler-01.txt"), third=first+2;
    canvas.Select({first,third});
    const auto image=canvas.Render();
    RECT client{}; GetClientRect(state.hwnd,&client);
    const RECT a=canvas.RowBand(first), b=canvas.RowBand(third);
    const auto boxA=image.Find(RECT{0,a.top,client.right,a.bottom},Red), boxB=image.Find(RECT{0,b.top,client.right,b.bottom},Red);
    canvas.Select({});
    const float expected=float(Scale96(row96,ViewDpi(state)));
    const float pitch=(boxB.top-boxA.top)*.5f;
    const float inset=float(Scale96(2,ViewDpi(state))); // Between rows, at the view's DPI.
    if(std::abs(pitch-expected)>.6f || std::abs(boxA.Height()-(expected-2.f*inset))>1.5f)
        std::cout<<"ROW PITCH row96="<<row96<<" expected="<<expected<<" pitch="<<pitch<<" band="<<boxA.Height()<<std::endl;
    Check(std::abs(pitch-expected)<=.6f,"row pitch does not match the configured row height");
    Check(std::abs(boxA.Height()-(expected-2.f*inset))<=1.5f,"row highlight height does not match the configured row height");
}

inline std::vector<std::wstring> ListNames() {
    std::vector<std::wstring> names={L"H",L"HHHH.TXT",L"Wide WWWW name.txt",L"iii narrow.txt",L".dotfile.txt",
        L"AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA.WWWW",L"Café ünïcødé.txt"};
    for(int i=1;i<=30;++i) names.push_back(L"filler-"+std::wstring(i<10 ? L"0" : L"")+std::to_wstring(i)+L".txt");
    return names;
}

static void TestListLayouts(const std::wstring& fixture) {
    const auto names=ListNames();
    const auto folder=std::filesystem::path(fixture)/L"option-list";
    MakeFiles(folder,names,{L"Folder"});
    Settings settings;
    for(int dpi:{96,144}) for(bool rtl:{false,true}) {
        Regression::Scope scope("dpi="+std::to_string(dpi)+(rtl ? " RTL" : " LTR"));
        Canvas canvas(folder,int(names.size())+1,dpi,rtl);
        PrepareProbe(canvas,settings);
        // Classic List: column view (on by default) is covered by the miller-* tests.
        canvas.Apply(settings,L"Columns.millerColumns",L"false");
        for(UINT mode:{UINT(FVM_DETAILS),UINT(FVM_LIST)}) {
            Regression::Scope view(std::string("view=")+ModeName(mode,16));
            canvas.Layout(mode,16);
            for(int row96:{24,32,60,96}) for(int percent:{20,52,80}) {
                canvas.Apply(settings,L"Appearance.rowHeight",std::to_wstring(row96));
                canvas.Apply(settings,L"Appearance.fontSizePercent",std::to_wstring(percent));
                Regression::Scope values("row="+std::to_string(row96)+" text="+std::to_string(percent)+"%");
                CheckFont(canvas,ListFont(row96,percent,dpi),L"H","list text size did not reach the renderer format");
                canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOff");
                CheckRowPitch(canvas,row96);
                CheckFullRowHighlight(canvas,L"Wide WWWW name.txt");
                canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOn");
                for(const auto* name:{L"Wide WWWW name.txt",L"iii narrow.txt",L"Café ünïcødé.txt"})
                    CheckFilenameHighlight(canvas,name,"list");
                canvas.Apply(settings,L"Selection.filenameOnlySelection",L"gridOnly");
                CheckFullRowHighlight(canvas,L"iii narrow.txt");
            }
        }
    }
    settings.RequireExercised(L"option-effects-list");
    std::cout<<"PASS: row height, list text size and filename-only/full-row highlights match independent DPI arithmetic, "
        "DirectWrite advances and rendered glyph pixels in Details/List at 96/144 DPI, LTR/RTL\n";
}

// Measured in the native ExplorerBrowser probe with a 1250 x 1800 client,
// twelve items and 168 DPI. Counts come from filename positions, independent
// of the GPU packing code and of the image provider.
static constexpr struct { UINT mode; int size, columns; } nativeIconPresets[] = {
    {FVM_SMALLICON,16,2}, {FVM_ICON,48,9}, {FVM_ICON,96,6}, {FVM_ICON,256,4}
};

static void TestNativeGridColumns(const std::wstring& fixture) {
    PresentationFixture::Tab tab(L"native column reference",12,false,false,false,1250,1800);
    auto& state=tab.state;
    state.presentationOnly=true;
    state.presentationDpi=168;
    state.presentationClient={0,0,1250,1800};
    for(const auto& preset:nativeIconPresets) {
        Regression::Scope scope("native preset "+std::to_string(preset.size));
        ApplyViewLayout(state,{preset.mode,preset.size},false);
        UpdateMetrics(state);
        const float top=DocumentRowTop(state,0);
        int firstRow=1;
        while(firstRow<state.total && DocumentRowTop(state,firstRow)==top) ++firstRow;
        if(firstRow!=preset.columns) std::cerr<<"native columns="<<preset.columns<<" GPU columns="<<firstRow<<"\n";
        Check(firstRow==preset.columns,"first row differs from native Explorer at the reference viewport");
    }
    state.presentationOnly=false;
}

static void TestNativeGridCaptionFont(const std::wstring& fixture) {
    const auto folder=std::filesystem::path(fixture)/L"native-captions";
    MakeFiles(folder,{L"H",L"Hg.txt"});
    Settings settings;
    for(int dpi:{96,168,192}) {
        Canvas canvas(folder,2,dpi,false);
        PrepareProbe(canvas,settings);
        for(const auto& preset:nativeIconPresets) {
            Regression::Scope scope("DPI "+std::to_string(dpi)+" native preset "+std::to_string(preset.size));
            canvas.Layout(preset.mode,preset.size);
            CheckFont(canvas,ExpectedIconCaptionSize(dpi),L"H","caption format differs from the Windows icon-title font size");
        }
    }
}
static void TestGridLayouts(const std::wstring& fixture) {
    const std::vector<std::wstring> names={L"H",L"HHHH.TXT",L"Wide WWWW name.txt",L"iii.txt",
        L"A longer caption that wraps onto two lines.txt",L"filler-01.txt",L"filler-02.txt",L"filler-03.txt"};
    const auto folder=std::filesystem::path(fixture)/L"option-grid";
    MakeFiles(folder,names);
    Settings settings;
    for(int dpi:{96,144}) for(bool rtl:{false,true}) {
        Regression::Scope scope("dpi="+std::to_string(dpi)+(rtl ? " RTL" : " LTR"));
        Canvas canvas(folder,int(names.size()),dpi,rtl);
        PrepareProbe(canvas,settings);
        for(auto [mode,size]:std::initializer_list<std::pair<UINT,int>>{{FVM_SMALLICON,16},{FVM_ICON,48},{FVM_ICON,96}}) {
            Regression::Scope view(std::string("view=")+ModeName(mode,size));
            canvas.Layout(mode,size);
            for(int row96:{24,32,96}) for(int percent:{50,100,150}) {
                canvas.Apply(settings,L"Appearance.rowHeight",std::to_wstring(row96));
                canvas.Apply(settings,L"Appearance.nativeGridTextPercent",std::to_wstring(percent));
                Regression::Scope values("row="+std::to_string(row96)+" grid text="+std::to_string(percent)+"%");
                CheckFont(canvas,ExpectedIconCaptionSize(dpi,percent),L"H","grid text size did not reach the renderer format");
                for(const auto* name:{L"Wide WWWW name.txt",L"A longer caption that wraps onto two lines.txt"}) {
                    canvas.Apply(settings,L"Selection.filenameOnlySelection",L"gridOnly");
                    const auto h=MeasureHighlight(canvas,canvas.Row(name));
                    // Outer padding always; the inner inset is symmetric and bounded by
                    // the room on both sides of the caption box (a rename EDIT covers it).
                    const float outer=2.f*dpi/96.f, pad=float(Scale96(3,dpi))+outer, bearing=.15f*canvas.state.fontPx+2.f;
                    const int leading=h.ink.left-h.fill.left, trailing=h.fill.right-h.ink.right;
                    const auto g=LayoutItem(canvas.state,LayoutRowVisual(canvas.state,canvas.Row(name),1.f));
                    const bool padded=leading>=outer-1 && trailing>=outer-1 && leading<=pad+bearing && trailing<=pad+bearing &&
                        std::abs(leading-trailing)<=2.f+.08f*canvas.state.fontPx;
                    if(h.uncovered || !padded)
                    {std::cout<<"GRID HIGHLIGHT name="<<Regression::Narrow(name)<<" fill="<<h.fill.left<<".."<<h.fill.right
                            <<" ink="<<h.ink.left<<","<<h.ink.top<<".."<<h.ink.right<<","<<h.ink.bottom<<" fill-y="<<h.fill.top<<".."<<h.fill.bottom<<" uncovered="<<h.uncovered<<" at="<<h.firstUncovered.left<<","<<h.firstUncovered.top<<".."<<h.firstUncovered.right<<","<<h.firstUncovered.bottom<<std::endl; h.Save("option-grid-highlight");}
                    Check(!h.uncovered,"grid filename highlight left caption pixels uncovered");
                    Check(padded,
                        "grid filename highlight is not the caption plus its padding");
                    const auto icon=canvas.Span(g.icon.left,g.icon.right);
                    Check(g.text.left>=g.icon.right ?
                        (rtl ? h.fill.right<=icon.first+1 : h.fill.left>=icon.second-1) : h.fill.top>=int(g.icon.bottom)-1,
                        "grid filename highlight covered the icon");
                    canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOff");
                    const auto cell=MeasureHighlight(canvas,canvas.Row(name));
                    const int visibleBottom=std::min(int(g.cell.bottom),cell.selected.height);  // Cells may extend below the frame.
                    if(cell.uncovered || cell.fill.top>int(g.icon.top)+1 || cell.fill.Height()<visibleBottom-int(g.cell.top)-2)
                        std::cout<<"GRID CELL name="<<Regression::Narrow(name)<<" fill="<<cell.fill.left<<","<<cell.fill.top<<".."
                            <<cell.fill.right<<","<<cell.fill.bottom<<" cell="<<g.cell.left<<","<<g.cell.top<<".."<<g.cell.right<<","
                            <<g.cell.bottom<<" icon-top="<<g.icon.top<<" uncovered="<<cell.uncovered<<std::endl;
                    Check(!cell.uncovered && cell.fill.top<=int(g.icon.top)+1 && cell.fill.Height()>=visibleBottom-int(g.cell.top)-2,
                        "whole-item grid highlight did not cover the item cell");
                }
                // Corner rounding: the topmost highlight scanline is inset by
                // the circle's chord; zero radius keeps square corners.
                canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOff");
                for(int radius:{0,16}) {
                    canvas.Apply(settings,L"Selection.gridSelectionRadius",std::to_wstring(radius));
                    const int row=canvas.Row(L"iii.txt");
                    canvas.Select({row}); const auto image=canvas.Render(); canvas.Select({});
                    const auto g=LayoutItem(canvas.state,LayoutRowVisual(canvas.state,row,1.f));
                    const auto span=canvas.Span(g.cell.left-2.f,g.cell.right+2.f);
                    const auto fill=image.Find(RECT{span.first,LONG(g.cell.top)-2,span.second,LONG(g.cell.bottom)+2},
                        [](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;});
                    const auto top=image.Find(RECT{span.first,fill.top,span.second,fill.top+1},
                        [](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;});
                    const float r=std::min(float(Scale96(radius,dpi)),std::min<float>(fill.Width(),fill.Height())*.5f);
                    const float inset=r-std::sqrt(std::max(0.f,r*r-(r-.5f)*(r-.5f)));
                    Check(std::abs((top.left-fill.left)-inset)<=1.5f,"grid corner rounding does not match the configured radius");
                }
                canvas.Apply(settings,L"Selection.gridSelectionRadius",L"0");
            }
        }
    }
    settings.RequireExercised(L"option-effects-grid");
    std::cout<<"PASS: grid text size, filename-only and whole-item highlights, and grid corner rounding match independent "
        "measurements in Small/Medium/Large icons at 96/144 DPI, LTR/RTL\n";
}

// Ctrl+wheel and pinch change the tab's zoom, keep the configured text ratio
// and keep highlights exact; a settings change returns to the option values.
static void TestZoomInputs(const std::wstring& fixture) {
    const auto names=ListNames();
    const auto folder=std::filesystem::path(fixture)/L"option-zoom";
    MakeFiles(folder,names);
    Settings settings;
    for(int dpi:{96,144}) {
        Regression::Scope scope("dpi="+std::to_string(dpi));
        Canvas canvas(folder,int(names.size()),dpi,false);
        auto& state=canvas.state;
        PrepareProbe(canvas,settings);
        canvas.Layout(FVM_DETAILS,16);
        canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOn");
        const auto wheel=[&](int notches) {
            OverlayProc(state.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,WORD(short(notches*WHEEL_DELTA))),0);
            canvas.Settle();
        };
        // A notch scales the row by the smallest size's 2 px step (24 to 26),
        // never less than 2 px, so large sizes change as fast as small ones.
        int row96=32; // The zoom keeps whole px at 96 DPI.
        for(int notches:{3,-5,40,-80}) {
            Regression::Scope step("Ctrl+wheel "+std::to_string(notches));
            wheel(notches);
            const double scaled=row96*std::pow(26./24.,notches);
            row96=int(std::llround(std::clamp(notches>0 ? std::max(scaled,row96+2.*notches) : std::min(scaled,row96+2.*notches),24.,96.)));
            Check(std::abs(state.rowPx-float(Scale96(row96,dpi)))<.01f,"Ctrl+wheel did not scale the row height per notch within limits");
            CheckFont(canvas,ListFont(row96,44,dpi),L"H","Ctrl+wheel did not keep the list text size ratio");
            CheckFilenameHighlight(canvas,L"Wide WWWW name.txt","Ctrl+wheel");
        }
        for(float scale:{1.5f,.5f}) {
            Regression::Scope step("pinch x"+std::to_string(scale));
            const int before=state.rowHeight96[false] ? state.rowHeight96[false] : 32;
            ApplyManipulationStatus(state,1); ApplyManipulationPinch(state,std::log(scale)); ApplyManipulationStatus(state,0);
            canvas.Settle();
            row96=std::clamp(int(std::llround(before*double(scale))),24,96);
            Check(std::abs(state.rowPx-float(Scale96(row96,dpi)))<1.01f,"touchpad pinch did not scale the row height");
            CheckFilenameHighlight(canvas,L"Wide WWWW name.txt","pinch");
        }
        // A settings change resets zoom to the configured values.
        canvas.Apply(settings,L"Appearance.fontSizePercent",L"60");
        Check(std::abs(state.rowPx-float(Scale96(32,dpi)))<.01f,"settings change kept the old zoom");
        CheckFont(canvas,ListFont(32,60,dpi),L"H","settings change after zoom did not apply the new text size");
        CheckRowPitch(canvas,32);
        canvas.Apply(settings,L"Appearance.fontSizePercent",L"44");
        // Grid zoom scales icons proportionally and caps caption text.
        canvas.Layout(FVM_ICON,48);
        const float icon=state.iconPx;
        wheel(3); // Stays inside the medium icon size (zooming past it switches Explorer's view).
        // Icon grids zoom from 16 px: a notch scales by 18/16, at least 2 px.
        const double grid96=std::max(48.*std::pow(18./16.,3),48.+6.);
        Check(std::abs(state.iconPx/icon-float(grid96/48.))<.03f,
            "grid Ctrl+wheel did not scale icons in proportion to the zoom");
        CheckFont(canvas,ExpectedIconCaptionSize(dpi),L"H","grid zoom did not keep its caption ratio");
        canvas.Apply(settings,L"Appearance.nativeGridTextPercent",L"100");
        Check(std::abs(state.iconPx-icon)<.5f,"settings change kept the grid zoom");
    }
    // "Change the view": Ctrl+wheel and pinch step Explorer's own view in the
    // View menu order (Content, Tiles, Details, List, Small to Extra large
    // icons) instead of zooming rows; inside the icon views zoom stays
    // progressive. The view is read back from Explorer's IFolderView2.
    {
        Regression::Scope scope("zoom gesture changes the view");
        Canvas canvas(folder,int(names.size()),96,false);
        auto& state=canvas.state;
        PrepareProbe(canvas,settings);
        canvas.Layout(FVM_DETAILS,16);
        canvas.Apply(settings,L"Gestures.zoomGesture",L"viewMode");
        const auto native=[&] {
            FOLDERVIEWMODE mode{}; int size=0;
            Check(SUCCEEDED(state.folderView->GetViewModeAndIconSize(&mode,&size)),"native view mode readback");
            return std::pair<UINT,int>{UINT(mode),size};
        };
        const auto wheel=[&](int notches) {
            OverlayProc(state.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,WORD(short(notches*WHEEL_DELTA))),0);
            canvas.Settle();
        };
        const auto pinch=[&](float scale) {
            ApplyManipulationStatus(state,1); ApplyManipulationPinch(state,std::log(scale)); ApplyManipulationStatus(state,0);
            canvas.Settle();
        };
        const float row=state.rowPx;
        wheel(1);
        Check(native().first==FVM_LIST,"Ctrl+wheel up from Details did not change to List");
        Check(std::abs(state.rowPx-row)<.01f,"view-changing Ctrl+wheel also zoomed the rows");
        wheel(-1);
        Check(native().first==FVM_DETAILS,"Ctrl+wheel down from List did not return to Details");
        // A pinch smaller than twice Explorer's step (ln 0.30) keeps the view.
        pinch(1.25f);
        Check(native().first==FVM_DETAILS && std::abs(state.rowPx-row)<.01f,"a small pinch changed the view or zoomed");
        pinch(1.5f);
        Check(native().first==FVM_LIST,"pinch-out from Details did not change to List");
        pinch(.5f);
        Check(native().first==FVM_TILE,"pinch-in of two steps from List did not change to Tiles");
        // Inside the icon views Ctrl+wheel zooms the icons; Explorer's view stays.
        canvas.Layout(FVM_ICON,48);
        const float icon=state.iconPx;
        wheel(3); // Below the large icon size: past it, the zoom switches Explorer's view.
        Check(native()==std::pair<UINT,int>{FVM_ICON,48},"Ctrl+wheel inside the icon views changed Explorer's view");
        Check(state.iconPx>icon*1.2f,"Ctrl+wheel inside the icon views did not zoom progressively");
        // "Zoom smoothly" zooms Details rows and keeps Explorer's view.
        canvas.Layout(FVM_DETAILS,16);
        canvas.Apply(settings,L"Gestures.zoomGesture",L"zoom");
        const float zoomRow=state.rowPx;
        wheel(3);
        Check(native().first==FVM_DETAILS,"Ctrl+wheel changed the view when the option zooms");
        Check(state.rowPx>zoomRow+1.f,"Ctrl+wheel did not zoom the rows when the option zooms");
    }
    settings.RequireExercised(L"option-effects-zoom");
    std::cout<<"PASS: Ctrl+wheel and touchpad pinch change row height within limits, keep text ratio and exact filename "
        "highlights, scale grid icons proportionally, and a settings change restores option values; the zoom gesture "
        "option steps Explorer's view in menu order (wheel per notch, pinch at twice Explorer's threshold) and keeps "
        "icon views progressive\n";
}

// Every DPI-dependent distance of the view's item layout scales with its DPI.
// The same view at 96 and 384 DPI (4x), with option values that divide evenly
// (32 px rows, 50% text), shows an unscaled pixel constant as an error of
// three times its size. Explorer's own columns and the fixture window do not
// follow the substituted DPI, so distances are taken from the view's own
// anchors (row, cell, Name column start/end), never absolute positions.
static void TestDpiScaledGeometry(const std::wstring& fixture) {
    const auto names=ListNames();
    const auto folder=std::filesystem::path(fixture)/L"dpi-geometry";
    MakeFiles(folder,names);
    struct Mode {UINT mode; int size; const char* name;};
    using Snapshot=std::vector<std::pair<std::string,float>>;
    const auto measure=[&](int dpi,const Mode& m) {
        Settings settings;
        Canvas canvas(folder,int(names.size()),dpi,false);
        auto& state=canvas.state;
        canvas.Apply(settings,L"Appearance.rowHeight",L"32");
        canvas.Apply(settings,L"Appearance.fontSizePercent",L"50");
        canvas.Apply(settings,L"Appearance.nativeGridTextPercent",L"50");
        canvas.Layout(m.mode,m.size);
        Snapshot s;
        const auto add=[&](std::string what,float value) {s.push_back({std::move(what),value});};
        // Icon views take their image size (and so row and caption position)
        // from Explorer's own icon size, which the fixture's native view
        // reports at the process DPI, like its column widths.
        const bool nativeImage=state.gridView && state.cachedNativeMode!=FVM_SMALLICON;
        if(!nativeImage) {add("row",state.rowPx); add("icon",IconPixelSize(state));}
        add("font",state.fontPx);
        add("group heading",GroupHeadingHeight(state)); add("Name trailing gap",NameTrailingGap(state));
        add("edge margin start",EdgeMarginStartPx(state)); add("edge margin end",EdgeMarginEndPx(state));
        for(int row:{0,1}) {
            const std::string at=" [row "+std::to_string(row)+"]";
            const auto visual=LayoutRowVisual(state,row,1.f);
            const auto g=LayoutItem(state,visual);
            const float height=visual.height>0.f ? visual.height : state.rowPx;
            add("cell top inset"+at,g.cell.top-visual.top);
            add("cell bottom inset"+at,visual.top+height-g.cell.bottom);
            if(!nativeImage) {
                add("icon width"+at,g.icon.right-g.icon.left); add("icon height"+at,g.icon.bottom-g.icon.top);
                add("icon top"+at,g.icon.top-visual.top); add("text top"+at,g.text.top-visual.top);
            }
            add("text height"+at,g.text.bottom-g.text.top);
            if(state.gridView) {
                add("cell leading inset"+at,g.cell.left-(ListStartX(state)+visual.left));
                continue;
            }
            const float column=ColumnsPresented(state) ? NameColumnStart(state) : ListStartX(state);
            add("icon from Name start"+at,g.icon.left-column); add("text from Name start"+at,g.text.left-column);
            add("text end before Name end"+at,NameContentEnd(state)-g.text.right);
            const auto band=RowHighlightRect(state,visual.top,height);
            add("row highlight top inset"+at,band.top-visual.top);
            add("row highlight bottom inset"+at,visual.top+height-band.bottom);
            const auto hover=PointerHoverRect(state,row);
            add("hover height"+at,hover.bottom-hover.top); add("hover before text"+at,g.text.left-hover.left);
            const RECT rename=RenameEditorRect(state,row,false);
            add("rename top"+at,float(rename.top)-g.text.top); add("rename height"+at,float(rename.bottom-rename.top));
            add("rename from text"+at,float(rename.left)-g.text.left);
        }
        return s;
    };
    bool failed=false;
    for(const Mode& m : {Mode{FVM_DETAILS,16,"details"},Mode{FVM_LIST,16,"list"},
            Mode{FVM_SMALLICON,16,"small icons"},Mode{FVM_ICON,48,"medium icons"}}) {
        const auto base=measure(96,m), scaled=measure(384,m);
        Check(base.size()==scaled.size(),"DPI geometry snapshots differ in shape");
        for(size_t i=0;i<base.size();++i) {
            const float expected=4.f*base[i].second, actual=scaled[i].second;
            if(std::abs(actual-expected)<=1.f) continue;
            failed=true;
            std::cout<<"UNSCALED "<<m.name<<" "<<base[i].first<<": 96 DPI="<<base[i].second
                <<" 384 DPI="<<actual<<" expected="<<expected<<std::endl;
        }
    }
    Check(!failed,"a layout distance does not scale with the view's DPI");
    std::cout<<"PASS: row, text, icon, cell, highlight, hover, Name gap and rename geometry scale exactly with DPI "
        "(96 vs 384) in details, list, small and medium icons\n";
}


// Theme variables view-wheel-lines-list and view-wheel-lines-grid: one wheel
// notch moves the view by that many rows, measured as the distance between
// two laid-out rows (fractions too). Without them a list moves the system's
// lines per notch (read from Windows here) and a grid one row of items; a
// list variable leaves grids alone and the other way round.
static void TestWheelLinesVariables(const std::wstring& fixture) {
    std::vector<std::wstring> names;
    for(int i=0;i<400;++i) names.push_back(L"item "+std::to_wstring(1000+i)+L".txt");
    const auto folder=std::filesystem::path(fixture)/L"option-wheel-lines";
    MakeFiles(folder,names);
    UINT lines=3;
    Check(SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0),"PRECONDITION: Windows' wheel lines");
    Settings settings;
    for(const int dpi:{96,144}) for(const bool grid:{false,true}) {
        Regression::Scope scope(std::to_string(dpi)+(grid ? " dpi, icons" : " dpi, details"));
        Canvas canvas(folder,int(names.size()),dpi,false);
        auto& state=canvas.state;
        PrepareProbe(canvas,settings);
        if(grid) canvas.Layout(FVM_ICON,48); else canvas.Layout(FVM_DETAILS,16);
        Check(state.gridView==grid,"PRECONDITION: the view mode");
        const int next=grid ? std::max(1,state.itemsPerRow) : 1;
        const float pitch=LayoutRowVisual(state,next,1.f).top-LayoutRowVisual(state,0,1.f).top;
        Check(pitch>0.f,"PRECONDITION: two rows");
        const auto moved=[&](const std::wstring& theme) {
            canvas.Apply(settings,L"theme",theme);
            SetScrollImmediate(state,0.f); canvas.Settle();
            OverlayProc(state.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-WHEEL_DELTA))),0);
            const float distance=state.scrollTarget;
            canvas.Settle();
            return distance;
        };
        const auto check=[&](float distance,double rows,const char* message) {
            if(std::abs(distance-float(rows)*pitch)>.51f)
                std::cout<<"WHEEL moved="<<distance<<" expected rows="<<rows<<" pitch="<<pitch<<std::endl;
            Check(std::abs(distance-float(rows)*pitch)<=.51f,message);
        };
        check(moved(L""),grid ? 1. : double(lines),grid ? "a grid notch did not move one row of items" :
            "a list notch did not move Windows' lines per notch");
        const wchar_t* own=grid ? L"view-wheel-lines-grid" : L"view-wheel-lines-list";
        const wchar_t* other=grid ? L"view-wheel-lines-list" : L"view-wheel-lines-grid";
        for(const double rows:{2.,.5}) {
            check(moved(std::wstring(L"<theme><variables ")+own+L"=\""+std::to_wstring(rows)+L"\" /></theme>"),rows,"the wheel lines variable did not set the rows a notch moves");
        }
        check(moved(std::wstring(L"<theme><variables ")+other+L"=\"7\" /></theme>"),grid ? 1. : double(lines),
            "one view kind's wheel lines variable changed the other's");
        // In px: that distance at 96 DPI, scaled with the view's DPI,
        // whatever the row pitch; the other view kind is left alone.
        for(const double px:{10.,37.5}) {
            const float distance=moved(std::wstring(L"<theme><variables ")+own+L"=\""+std::to_wstring(px)+L"px\" /></theme>");
            const float expected=float(px*dpi/96.);
            if(std::abs(distance-expected)>.51f) std::cout<<"WHEEL px moved="<<distance<<" expected="<<expected<<std::endl;
            Check(std::abs(distance-expected)<=.51f,"the wheel lines variable in px did not set the distance a notch moves");
        }
        check(moved(std::wstring(L"<theme><variables ")+other+L"=\"10px\" /></theme>"),grid ? 1. : double(lines),
            "one view kind's wheel px variable changed the other's");
        // Windows set to 0 lines per notch: the wheel does not scroll; a
        // theme's rows still apply. Settings re-read Windows' value, so it is
        // set after each theme is applied (the real value is left alone).
        const auto movedWithoutLines=[&](const std::wstring& theme) {
            canvas.Apply(settings,L"theme",theme);
            const UINT systemLines=g_wheelLines.exchange(0);
            SetScrollImmediate(state,0.f); canvas.Settle();
            OverlayProc(state.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,WORD(short(-WHEEL_DELTA))),0);
            const float distance=state.scrollTarget;
            g_wheelLines=systemLines;
            canvas.Settle();
            return distance;
        };
        check(movedWithoutLines(L""),0.,"the wheel scrolled with Windows set to 0 lines per notch");
        check(movedWithoutLines(std::wstring(L"<theme><variables ")+own+L"=\"2\" /></theme>"),2.,
            "0 system lines overrode the theme's wheel lines");
        canvas.Apply(settings,L"theme",L"");
    }
    std::cout<<"PASS: view-wheel-lines-list and -grid set the rows (or px, DPI-scaled) a wheel notch moves; built-ins are Windows' lines (lists) and one row (grids)\n";
}

// Theme variables view-item-gap and view-item-gap-compact: the unpainted
// scanlines between two neighbouring selected rows equal the gap in px scaled
// to the view's DPI (MulDiv, as Windows scales), with Explorer's Compact view
// off (view-item-gap, built-in 4 px) and on (view-item-gap-compact, built-in
// 0 px). Compact never takes view-item-gap and the other way round.
static void TestItemGapVariables(const std::wstring& fixture) {
    const std::vector<std::wstring> names={L"first.txt",L"second.txt",L"third.txt"};
    const auto folder=std::filesystem::path(fixture)/L"option-item-gap";
    MakeFiles(folder,names);
    Settings settings;
    struct ResetCompact { ~ResetCompact() { ExplorerSettingsFixture::compact=false; } } resetCompact;
    for(const int dpi:{96,192}) for(const bool compact:{false,true}) {
        Regression::Scope scope((std::to_string(dpi)+(compact ? " dpi, compact" : " dpi")).c_str());
        ExplorerSettingsFixture::compact=compact;
        Canvas canvas(folder,int(names.size()),dpi,false);
        auto& state=canvas.state;
        PrepareProbe(canvas,settings);
        canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOff");
        canvas.Layout(FVM_DETAILS,16);
        Check(state.compactRows==compact,"PRECONDITION: Explorer's Compact view setting was not taken");
        const int first=canvas.Row(L"first.txt"), second=canvas.Row(L"second.txt");
        Check(first>=0 && second==first+1,"PRECONDITION: two neighbouring rows");
        RECT client{}; GetClientRect(state.hwnd,&client);
        const auto gap=[&](const std::wstring& theme) {
            canvas.Apply(settings,L"theme",theme);
            canvas.Select({first,second}); const auto image=canvas.Render(); canvas.Select({});
            const auto red=[](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;};
            // A column without text: the end of the Name cell, past the short names.
            const int x=int(canvas.NameArea(first).right)-Scale96(6,dpi);
            const auto a=LayoutRowVisual(state,first,1.f), b=LayoutRowVisual(state,second,1.f);
            int y=int(std::floor(a.top+a.height*.5f)), end=int(std::ceil(b.top+b.height*.5f));
            Check(red(image.At(x,y)) && red(image.At(x,end)),"PRECONDITION: both rows are highlighted at the probe");
            // Unpainted scanlines between the two highlights.
            int empty=0;
            for(;y<end;++y) if(image.At(x,y)[3]==0) ++empty;
            return empty;
        };
        const auto both=[&](int normal,int compactGap) {
            return L"<theme><variables view-item-gap=\""+std::to_wstring(normal)+L"px\" view-item-gap-compact=\""+
                std::to_wstring(compactGap)+L"px\" /></theme>";
        };
        const int builtIn=gap(L"");
        const int expectedBuiltIn=compact ? 0 : 2*MulDiv(2,dpi,96);
        if(builtIn!=expectedBuiltIn) std::cout<<"GAP built-in="<<builtIn<<" expected="<<expectedBuiltIn<<std::endl;
        Check(builtIn==expectedBuiltIn,"the built-in gap between rows changed");
        for(const auto [normal,compactGap]:std::initializer_list<std::pair<int,int>>{{0,2},{8,0},{6,2}}) {
            const int expected=MulDiv(compact ? compactGap : normal,dpi,96);
            const int measured=gap(both(normal,compactGap));
            if(std::abs(measured-expected)>1)
                std::cout<<"GAP normal="<<normal<<" compact="<<compactGap<<" measured="<<measured<<" expected="<<expected<<std::endl;
            Check(std::abs(measured-expected)<=1,compact ? "view-item-gap-compact did not set the gap between compact rows" :
                "view-item-gap did not set the gap between rows");
        }
        // Each variable alone leaves the other mode's built-in gap.
        const int other=gap(compact ? L"<theme><variables view-item-gap=\"12px\" /></theme>" :
            L"<theme><variables view-item-gap-compact=\"12px\" /></theme>");
        Check(other==expectedBuiltIn,"one mode's gap variable changed the other mode's gap");
        canvas.Apply(settings,L"theme",L"");
    }
    std::cout<<"PASS: view-item-gap and view-item-gap-compact set the gap between rows, DPI-scaled, in each mode\n";
}

// A theme's item gap never cuts into an item: with a huge gap (400 px) the
// highlight still spans everything the item draws (icon, name, selection
// checkbox), and the item's own drawing does not move or change. List rows
// with Compact view off and on, large and small icons and tiles, at 96 and
// 192 DPI. What the
// item draws is read from the frame itself (the selected item with an
// invisible highlight), not from the mod's layout.
static void TestItemGapKeepsContent(const std::wstring& fixture) {
    const std::vector<std::wstring> names={L"first.txt",L"second.txt",L"third.txt"};
    const auto folder=std::filesystem::path(fixture)/L"option-item-gap-content";
    MakeFiles(folder,names);
    Settings settings;
    struct ResetCompact { ~ResetCompact() { ExplorerSettingsFixture::compact=false; } } resetCompact;
    struct Mode { const char* name; UINT view; int size; bool compact; };
    for(const int dpi:{96,192}) for(const Mode mode:{Mode{"details",FVM_DETAILS,16,false},Mode{"compact",FVM_DETAILS,16,true},
                                                     Mode{"large icons",FVM_ICON,48,false},
                                                     Mode{"small icons",FVM_SMALLICON,16,false},Mode{"tiles",FVM_TILE,48,false}}) {
        Regression::Scope scope((std::to_string(dpi)+" dpi, "+mode.name).c_str());
        ExplorerSettingsFixture::compact=mode.compact;
        Canvas canvas(folder,int(names.size()),dpi,false);
        auto& state=canvas.state;
        PrepareProbe(canvas,settings);
        canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOff");
        canvas.Layout(mode.view,mode.size);
        Check(state.compactRows==mode.compact,"PRECONDITION: Explorer's Compact view setting was not taken");
        // Explorer's "Item check boxes": the selected item shows its checkbox.
        state.clickPolicy.checkSelect=true;
        const int row=canvas.Row(L"first.txt");
        Check(row>=0,"PRECONDITION: the item is listed");
        const auto visual=LayoutRowVisual(state,row,1.f);
        RECT client{}; GetClientRect(state.hwnd,&client);
        const RECT band{state.gridView ? LONG(std::floor(ListStartX(state)+visual.left)) : 0,LONG(std::floor(visual.top)),
            state.gridView ? LONG(std::ceil(ListStartX(state)+visual.left+(visual.width>0.f ? visual.width : state.itemWidth))) : client.right,
            LONG(std::ceil(visual.top+visual.height))};
        const auto frame=[&](const std::wstring& theme,int opacity) {
            canvas.Apply(settings,L"theme",theme);
            canvas.Apply(settings,L"Selection.selectionOpacity",std::to_wstring(opacity));
            canvas.Select({row}); const auto image=canvas.Render(); canvas.Select({});
            return image;
        };
        const auto drawn=[&](const Image& image) {return image.Find(band,[](const BYTE* p) {return p[3]>0;});};
        const std::wstring huge=L"<theme><variables view-item-gap=\"400px\" view-item-gap-compact=\"400px\" /></theme>";
        const auto content=drawn(frame(L"",0)), hugeContent=drawn(frame(huge,0));
        Check(!content.Empty(),"PRECONDITION: the item drew nothing");
        if(hugeContent.left!=content.left || hugeContent.right!=content.right ||
           hugeContent.top!=content.top || hugeContent.bottom!=content.bottom)
            std::cout<<"GAP content "<<content.left<<","<<content.top<<".."<<content.right<<","<<content.bottom<<" huge "
                <<hugeContent.left<<","<<hugeContent.top<<".."<<hugeContent.right<<","<<hugeContent.bottom<<std::endl;
        Check(hugeContent.left==content.left && hugeContent.right==content.right &&
            hugeContent.top==content.top && hugeContent.bottom==content.bottom,"a huge item gap moved or cut the item's drawing");
        const auto highlight=frame(huge,100).Find(band,[](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;});
        if(highlight.Empty() || highlight.top>content.top || highlight.bottom<content.bottom ||
           (state.gridView && (highlight.left>content.left || highlight.right<content.right)))
            std::cout<<"GAP highlight "<<highlight.left<<","<<highlight.top<<".."<<highlight.right<<","<<highlight.bottom
                <<" content "<<content.left<<","<<content.top<<".."<<content.right<<","<<content.bottom<<std::endl;
        Check(!highlight.Empty() && highlight.top<=content.top && highlight.bottom>=content.bottom,
            "a huge item gap cut the highlight into the item's icon, name or checkbox (height)");
        Check(!state.gridView || (highlight.left<=content.left && highlight.right>=content.right),
            "a huge item gap cut the highlight into the item's icon or caption (width)");
        canvas.Apply(settings,L"theme",L"");
    }
    std::cout<<"PASS: a huge item gap leaves every item element whole and inside its highlight\n";
}
static void TestAppearance(const std::wstring& fixture) {
    const std::vector<std::wstring> names={L"HHHH.TXT",L"Wide WWWW name.txt",L".dotfile.txt",
        L"AAAAAAAAAAAAAAAAAAAAAAAA.WWWW"};
    const auto folder=std::filesystem::path(fixture)/L"option-appearance";
    MakeFiles(folder,names);
    Settings settings;
    for(bool rtl:{false,true}) {
        Regression::Scope scope(rtl ? "RTL" : "LTR");
        Canvas canvas(folder,int(names.size()),96,rtl);
        auto& state=canvas.state;
        PrepareProbe(canvas,settings);
        canvas.Layout(FVM_DETAILS,16);
        RECT client{}; GetClientRect(state.hwnd,&client);
        const int wide=canvas.Row(L"Wide WWWW name.txt");
        const auto leadingEdge=[&](const Box& box) {return rtl ? client.right-1-box.right : box.left;};
        // Side margins: rounded rows stop at the margin; names move with it.
        canvas.Apply(settings,L"Selection.selectionRadius",L"8");
        canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOff");
        int baseInk=0;
        for(int margin:{0,10,70}) {
            canvas.Apply(settings,L"Appearance.edgeMargin",std::to_wstring(margin));
            canvas.Select({wide}); const auto image=canvas.Render(); canvas.Select({});
            const RECT band=canvas.RowBand(wide);
            const auto fill=image.Find(band,[](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;});
            Check(std::abs(leadingEdge(fill)-margin)<=1,"side margin does not offset the row highlight");
            const auto ink=image.Find(canvas.NameArea(wide),[](const BYTE* p) {return p[1]>=128;});
            if(!margin) baseInk=leadingEdge(ink);
            else {
                if(std::abs(leadingEdge(ink)-baseInk-margin)>1)
                    std::cout<<"MARGIN margin="<<margin<<" ink="<<ink.left<<".."<<ink.right<<" base="<<baseInk<<" fill="<<fill.left<<".."<<fill.right<<std::endl;
                Check(std::abs(leadingEdge(ink)-baseInk-margin)<=1,"side margin did not move names by its value");
            }
        }
        canvas.Apply(settings,L"Appearance.edgeMargin",L"10");
        // Theme variables view-edge-margin-start/-end: each side on its own, in
        // reading order. The highlight starts at the start margin; its far
        // edge moves in by exactly the change of the end margin.
        {
            const auto trailingEdge=[&](const Box& box) {return rtl ? client.right-1-box.left : box.right;};
            const auto measure=[&](int start,int end) {
                canvas.Apply(settings,L"theme",L"<theme><variables view-edge-margin-start=\""+std::to_wstring(start)+
                    L"px\" view-edge-margin-end=\""+std::to_wstring(end)+L"px\" /></theme>");
                canvas.Select({wide}); const auto image=canvas.Render(); canvas.Select({});
                return image.Find(canvas.RowBand(wide),[](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;});
            };
            const auto zeroEnd=measure(30,0), wideEnd=measure(30,50);
            Check(std::abs(leadingEdge(zeroEnd)-30)<=1 && std::abs(leadingEdge(wideEnd)-30)<=1,
                "view-edge-margin-start did not set the start side only");
            Check(std::abs((trailingEdge(zeroEnd)-trailingEdge(wideEnd))-50)<=1,"view-edge-margin-end did not set the end side only");
            canvas.Apply(settings,L"theme",L"");
            Check(std::abs(leadingEdge(measure(10,10))-10)<=1,"edge margin variables changed the default layout");
            canvas.Apply(settings,L"theme",L"");
        }
        // List corner rounding: top scanline inset follows the radius; -1 is a pill.
        for(int radius:{0,8,-1}) {
            canvas.Apply(settings,L"Selection.selectionRadius",std::to_wstring(radius));
            canvas.Select({wide}); const auto image=canvas.Render(); canvas.Select({});
            const auto any=[](const BYTE* p) {return p[2]>=128 && p[1]<=8 && p[3]>=128;};
            const auto fill=image.Find(canvas.RowBand(wide),any);
            const auto top=image.Find(RECT{0,fill.top,client.right,fill.top+1},any);
            const float r=radius<0 ? fill.Height()*.5f : std::min<float>(float(radius),fill.Height()*.5f);
            const float inset=r-std::sqrt(std::max(0.f,r*r-(r-.5f)*(r-.5f)));
            Check(std::abs((rtl ? fill.right-top.right : top.left-fill.left)-inset)<=1.5f,
                "list corner rounding does not match the configured radius");
        }
        canvas.Apply(settings,L"Selection.selectionRadius",L"0");
        // Colour and opacity: a highlight pixel away from text.
        for(auto [color,opacity,r,g,b]:std::initializer_list<std::tuple<const wchar_t*,int,int,int,int>>{
                {L"#3399FF",40,0x33,0x99,0xFF},{L"#FF0000",100,255,0,0},{L"#00C000",0,0,0xC0,0}}) {
            canvas.Apply(settings,L"Selection.selectionColor",color);
            canvas.Apply(settings,L"Selection.selectionOpacity",std::to_wstring(opacity));
            canvas.Select({wide}); const auto image=canvas.Render(); canvas.Select({});
            const RECT band=canvas.RowBand(wide);
            const int x=rtl ? 4 : client.right-Scale96(30,96), y=(band.top+band.bottom)/2;
            const BYTE* p=image.At(x,y);
            const float a=opacity/100.f;
            Check(std::abs(p[3]-255*a)<=3 && std::abs(p[2]-r*a)<=3 && std::abs(p[1]-g*a)<=3 && std::abs(p[0]-b*a)<=3,
                "selection colour/opacity did not produce the configured highlight pixel");
        }
        canvas.Apply(settings,L"Selection.selectionColor",L"#FF0000");
        canvas.Apply(settings,L"Selection.selectionOpacity",L"100");
        // Hover over an unselected and over a selected row.
        for(int hover:{30,90}) for(int both:{40,100}) {
            canvas.Apply(settings,L"Hover.hoverOpacity",std::to_wstring(hover));
            canvas.Apply(settings,L"Hover.hoverSelectedOpacity",std::to_wstring(both));
            const int other=canvas.Row(L"HHHH.TXT");
            for(bool selected:{false,true}) {
                canvas.Select(selected ? std::initializer_list<int>{other} : std::initializer_list<int>{});
                state.inputFocusIndicators=true; state.hovered=other; state.hoverAnimationActive=false;
                const auto image=canvas.Render(); state.hovered=-1; canvas.Select({});
                const RECT band=canvas.RowBand(other);
                const int x=rtl ? 4 : client.right-Scale96(30,96);
                const float expected=255.f*(selected ? std::min(100,both) : hover)/100.f;
                const float actual=image.Alpha(x,(band.top+band.bottom)/2);
                if(std::abs(actual-expected)>4.f)
                    std::cout<<"HOVER rtl="<<rtl<<" selected="<<selected<<" hover="<<hover<<" both="<<both
                        <<" expected="<<expected<<" actual="<<actual<<" x="<<x<<" band="<<band.top<<".."<<band.bottom
                        <<" scroll="<<state.scrollNow<<" columns-moving="<<state.columnTransitionActive
                        <<" at-startup="<<state.columnTransitionAtStartup<<" startup="<<state.startupAnimationsSuppressed
                        <<" selection-fade="<<state.selectionFadeActive<<" rows-moving="<<state.rowTransitionActive<<std::endl;
                Check(std::abs(actual-expected)<=4.f,
                    selected ? "hover over a selected item did not use its configured opacity" :
                               "hover highlight did not use the configured opacity");
            }
        }
        // Stripes on alternate rows at half the configured opacity; with
        // "show stripes below the last file" they continue past the content.
        canvas.Apply(settings,L"Appearance.zebraStripes",L"true");
        for(int opacity:{20,100}) for(bool empty:{false,true}) {
            canvas.Apply(settings,L"Appearance.zebraOpacity",std::to_wstring(opacity));
            canvas.Apply(settings,L"Appearance.showEmptyRows",empty ? L"true" : L"false");
            const auto image=canvas.Render();
            const int x=rtl ? 4 : client.right-Scale96(30,96);
            std::vector<int> alphas;
            for(int row=0;row<state.total;++row) {const RECT band=canvas.RowBand(row); alphas.push_back(image.Alpha(x,(band.top+band.bottom)/2));}
            const float stripe=255.f*opacity/100.f*.5f;
            for(int row=0;row<state.total;++row)
                Check(std::abs(alphas[size_t(row)]-(row%2 ? stripe : 0.f))<=3.f,"stripe opacity or alternation is wrong");
            const RECT last=canvas.RowBand(state.total-1);
            const int belowOdd=last.bottom-2+int(state.rowPx*(state.total%2 ? .5f : 1.5f));
            if(belowOdd<image.height)
                Check(std::abs(image.Alpha(x,belowOdd)-(empty ? stripe : 0.f))<=3.f,"stripes below the last file ignored the option");
        }
        canvas.Apply(settings,L"Appearance.zebraStripes",L"false");
        // Marquee interior at its configured opacity, below the last file.
        for(int opacity:{15,60}) {
            canvas.Apply(settings,L"Selection.marqueeOpacity",std::to_wstring(opacity));
            const RECT last=canvas.RowBand(state.total-1);
            const int top=last.bottom+Scale96(20,96), bottom=std::min<int>(client.bottom-4,top+Scale96(80,96));
            Check(bottom>top+20,"marquee probe needs empty space below the last file");
            state.marqueeActive=true; state.marqueeFading=false;
            state.marqueeStart={client.right/4,top}; state.marqueeCurrent={client.right/2,bottom};
            state.marqueeStartDocumentY=float(top)-state.headerPx+state.scrollNow;
            const auto image=canvas.Render(); state.marqueeActive=false;
            Check(std::abs(image.Alpha(client.right*3/8,(top+bottom)/2)-255.f*opacity/100.f)<=3.f,
                "marquee interior did not use the configured opacity");
        }
        // Secondary text and dimmed dotfiles: peak ink alpha relative to names.
        const auto peak=[&](const Image& image,RECT area) {
            int best=0; for(int y=std::max<LONG>(0,area.top);y<std::min<LONG>(image.height,area.bottom);++y)
                for(int x=std::max<LONG>(0,area.left);x<std::min<LONG>(image.width,area.right);++x) best=std::max<int>(best,image.Alpha(x,y));
            return best;
        };
        int nameColumnEnd=0; for(const auto& column:state.columns) if(ClassifySort(column.key)==SortKind::Name) nameColumnEnd=int(ListStartX(state)+column.end);
        const bool detailsArrived=Eventually([&] {
            canvas.host.Pump(); ReceiveDirectoryResults(state); QueueVisibleDataFrame(state); Paint(state);
            return ModelEntry(state,wide).detailsReady;
        },30000);
        if(!detailsArrived) {
            const auto& entry=ModelEntry(state,wide);
            std::cout<<"DETAILS ready="<<entry.detailsReady<<" cells="<<entry.cells.size()<<" columns="<<state.columns.size()
                <<" columns-view="<<state.columnsView<<" defer="<<state.deferColumnProviders<<" step="<<state.featureInitializationStep
                <<" pending="<<state.detailResultsPending<<" epoch="<<entry.columnEpoch<<"/"<<state.columnEpoch
                <<" property="<<entry.propertyEpoch<<"/"<<state.propertyEpoch<<" mode="<<state.cachedNativeMode<<std::endl;
        }
        Check(detailsArrived,"Details values never arrived for the secondary-text probe");
        for(int opacity:{0,45,100}) {
            canvas.Apply(settings,L"Appearance.secondaryTextOpacity",std::to_wstring(opacity));
            const auto image=canvas.Render();
            const RECT band=canvas.RowBand(wide);
            const auto metadata=canvas.Span(float(nameColumnEnd+4),ListEndX(state));
            const int value=peak(image,RECT{metadata.first,band.top,metadata.second,band.bottom});
            const int name=peak(image,canvas.NameArea(wide));
            Check(name>=240 && std::abs(value-name*opacity/100.f)<=6.f,"Date/type/size opacity is not the configured fraction of name text");
        }
        for(bool dim:{true,false}) {
            canvas.Apply(settings,L"Appearance.dimDotFiles",dim ? L"true" : L"false");
            const auto image=canvas.Render();
            const int dot=peak(image,canvas.NameArea(canvas.Row(L".dotfile.txt"))), plain=peak(image,canvas.NameArea(wide));
            if(std::abs(dot-plain*(dim ? kDimmedItemContentOpacity : 1.f))>6.f)
                std::cout<<"DOTFILE dim="<<dim<<" dot-peak="<<dot<<" name-peak="<<plain<<std::endl;
            Check(std::abs(dot-plain*(dim ? kDimmedItemContentOpacity : 1.f))<=6.f,"dotfile dimming does not follow its option");
        }
        // Antialiasing: aliased text has no partial coverage; smooth text is grayscale.
        for(const auto* mode:{L"aliased",L"smooth"}) {
            canvas.Apply(settings,L"Appearance.textAntialiasing",mode);
            const auto image=canvas.Render();
            const RECT area=canvas.NameArea(wide);
            size_t ink=0,partial=0,colour=0;
            for(int y=std::max<LONG>(0,area.top);y<std::min<LONG>(image.height,area.bottom);++y)
                for(int x=std::max<LONG>(0,area.left);x<std::min<LONG>(image.width,area.right);++x) {
                    const BYTE* p=image.At(x,y); if(!p[3]) continue;
                    ++ink; if(p[3]<250) ++partial;
                    if(std::max({p[0],p[1],p[2]})-std::min({p[0],p[1],p[2]})>2) ++colour;
                }
            Check(ink>20,"antialiasing probe found no text");
            const bool aliased=!wcscmp(mode,L"aliased");
            Check(state.textAntialiasMode==(aliased ? D2D1_TEXT_ANTIALIAS_MODE_ALIASED : D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE),
                "text antialiasing option did not reach the renderer's text mode");
            // A native font customizer (as the option's description says) may
            // rewrite rasterization; then only the requested mode is ours.
            const bool customizer=GetModuleHandleW(L"MacType64.dll") || GetModuleHandleW(L"MacType64.Core.dll");
            if(customizer) continue;
            if(aliased) Check(partial*100<=ink,"No antialiasing still rendered partial-coverage text");
            else Check(partial*20>=ink && !colour,"Smooth grayscale rendered aliased or colour-fringed text");
        }
        canvas.Apply(settings,L"Appearance.textAntialiasing",L"system");
        // Font family reaches body text: the filename-only highlight equals the
        // name's advance in that family.
        canvas.Apply(settings,L"Selection.filenameOnlySelection",L"alwaysOn");
        canvas.Apply(settings,L"Appearance.fontFamily",L"Courier New");
        {
            std::wstring family(state.textFormat->GetFontFamilyNameLength()+1,L'\0');
            state.textFormat->GetFontFamilyName(family.data(),UINT32(family.size()));
            Check(!_wcsicmp(family.c_str(),L"Courier New"),"font family did not reach the renderer");
            CheckFilenameHighlight(canvas,L"Wide WWWW name.txt","font family");
        }
        canvas.Apply(settings,L"Appearance.fontFamily",L"");
        // Middle ellipsis keeps the extension visible in a narrow column; end
        // trimming does not. Compare trailing glyph columns with a reference.
        canvas.Apply(settings,L"Selection.filenameOnlySelection",L"gridOnly");
        const int longRow=canvas.Row(names[3]);
        const auto profile=[&](const Image& image) {
            const auto ink=image.Find(canvas.NameArea(longRow),Ink);
            const int width=int(std::ceil(FontProbe(state.textFormat.Get()).Advance(L".WWWW")));
            const RECT band=canvas.RowBand(longRow);
            std::vector<int> columns;
            // The trailing glyph patch itself (rows x columns), not column sums:
            // "A..." and "WWWW" have similar column totals.
            for(int y=band.top;y<band.bottom;++y) for(int i=0;i<width;++i)
                columns.push_back(image.Alpha(ink.right-width+1+i,y));  // A left-to-right name ends at the right, also in RTL views.
            return columns;
        };
        const auto similarity=[](const std::vector<int>& a,const std::vector<int>& b) {
            double dot=0,na=0,nb=0; for(size_t i=0;i<a.size();++i) {dot+=double(a[i])*b[i]; na+=double(a[i])*a[i]; nb+=double(b[i])*b[i];}
            return na && nb ? dot/std::sqrt(na*nb) : 0.;
        };
        for(auto& column:state.columns) if(ClassifySort(column.key)==SortKind::Name) column.width=Scale96(700,96);
        UpdateColumns(state);
        const auto referenceImage=canvas.Render();  // Wide column: the whole name fits.
        const auto reference=profile(referenceImage);
        for(auto& column:state.columns) if(ClassifySort(column.key)==SortKind::Name) column.width=Scale96(200,96);
        UpdateColumns(state);
        // The extension patch must resemble the untrimmed suffix much more with
        // middle ellipsis than with end trimming (subpixel placement differs).
        double middle=0.,end=0.;
        for(const auto* mode:{L"alwaysOn",L"alwaysOff"}) {
            canvas.Apply(settings,L"Appearance.middleEllipsis",mode);
            const auto trimmed=canvas.Render();
            (!wcscmp(mode,L"alwaysOn") ? middle : end)=similarity(profile(trimmed),reference);
            if(!wcscmp(mode,L"alwaysOn")) trimmed.Save("option-ellipsis-middle.bmp");
        }
        if(middle<.8 || middle<end+.1) {
            std::cout<<"ELLIPSIS middle="<<middle<<" end="<<end<<std::endl; referenceImage.Save("option-ellipsis-reference.bmp");
        } else std::filesystem::remove("option-ellipsis-middle.bmp");
        Check(middle>=.8 && middle>=end+.1,"middle ellipsis did not keep the extension visible while end trimming hides it");
    }
    settings.RequireExercised(L"option-effects-appearance");
    std::cout<<"PASS: side margins, corner rounding, selection colour/opacity, hover opacities, stripes and stripes below the "
        "last file, marquee opacity, secondary text opacity, dotfile dimming, antialiasing modes, font family and middle "
        "ellipsis produce the configured GPU pixels in LTR/RTL\n";
}

// ------------------------------------------------------------ live sweep --
// Minimal browser events: navigation completion only.
struct BrowserEvents : IExplorerBrowserEvents {
    LONG references=1; bool complete=false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out) override {
        if(iid==IID_IUnknown || iid==__uuidof(IExplorerBrowserEvents)) {*out=this; AddRef(); return S_OK;}
        *out=nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ULONG(++references);}
    ULONG STDMETHODCALLTYPE Release() override {const LONG left=--references; if(!left) delete this; return ULONG(left);}
    HRESULT STDMETHODCALLTYPE OnNavigationPending(PCIDLIST_ABSOLUTE) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE OnViewCreated(IShellView*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE OnNavigationComplete(PCIDLIST_ABSOLUTE) override {complete=true; return S_OK;}
    HRESULT STDMETHODCALLTYPE OnNavigationFailed(PCIDLIST_ABSOLUTE) override {return S_OK;}
};

// The production attachment on a genuine DefView inside a private Explorer
// frame. Nothing reaches the user's Explorer, desktop focus or clipboard.
struct LiveExplorer {
    HWND frame=nullptr,overlay=nullptr,native=nullptr;
    ViewState* state=nullptr;
    ComPtr<IExplorerBrowser> browser;
    ComPtr<IFolderView2> folderView;
    BrowserEvents* events=new BrowserEvents;
    DWORD cookie=0;
    std::wstring path;
    HWND tab=nullptr; // With explorerTab: the ShellTabWindowClass host Explorer puts each tab's view in.
    // explorerTab: host the view in a tab window as Explorer does, so the frame's
    // children are in Explorer's own shape (the overlay stacks above the tab).
    explicit LiveExplorer(const std::wstring& location,UINT mode=FVM_DETAILS,int size=16,bool explorerTab=false) : path(location) {
        WNDCLASSW cls{}; cls.hInstance=GetModuleHandleW(nullptr); cls.lpfnWndProc=DefWindowProcW; cls.lpszClassName=L"CabinetWClass";
        RegisterClassW(&cls);
        Check(RegisterOverlayClass() || g_overlayClassRegistered,"live overlay class");
        frame=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"CabinetWClass",L"private option sweep",
            WS_POPUP|WS_VISIBLE,-32000,-32000,1000,700,nullptr,nullptr,cls.hInstance,nullptr);
        Check(frame!=nullptr,"live Explorer frame");
        Check(SUCCEEDED(CoCreateInstance(CLSID_ExplorerBrowser,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&browser))),"live ExplorerBrowser");
        RECT bounds{0,0,1000,700}; FOLDERSETTINGS settings{mode,FWF_NOBROWSERVIEWSTATE};
        if(explorerTab) {
            WNDCLASSW tabClass{}; tabClass.hInstance=cls.hInstance; tabClass.lpfnWndProc=DefWindowProcW;
            tabClass.lpszClassName=L"ShellTabWindowClass"; RegisterClassW(&tabClass);
            tab=CreateWindowExW(0,L"ShellTabWindowClass",L"",WS_CHILD|WS_VISIBLE|WS_CLIPCHILDREN,0,0,1000,700,
                frame,nullptr,cls.hInstance,nullptr);
            Check(tab!=nullptr,"live Explorer tab window");
        }
        Check(SUCCEEDED(browser->Initialize(tab ? tab : frame,&bounds,&settings)),"live browser initialization");
        browser->SetOptions(EBO_NOBORDER|EBO_NOTRAVELLOG);
        Check(SUCCEEDED(browser->Advise(events,&cookie)),"live browser events");
        PIDLIST_ABSOLUTE raw=nullptr;
        Check(SUCCEEDED(SHParseDisplayName(path.c_str(),nullptr,&raw,0,nullptr)),"live folder PIDL");
        OwnedPidl pidl(raw);
        Check(SUCCEEDED(browser->BrowseToIDList(pidl.get(),SBSP_ABSOLUTE)),"live navigation");
        // A namespace folder (This PC) reaches the mod by its location name, as the hook resolves it.
        if(const wchar_t* location=NamespaceLocation(pidl.get())) path=location;
        Check(Eventually([&] {Pump(); return events->complete;},30000),"live navigation did not complete");
        ComPtr<IShellView> view;
        Check(SUCCEEDED(browser->GetCurrentView(IID_PPV_ARGS(&view))) && SUCCEEDED(view.As(&folderView)) &&
            SUCCEEDED(view->GetWindow(&native)),"live native view");
        ComPtr<IShellFolder> folder; Check(SUCCEEDED(folderView->GetFolder(IID_PPV_ARGS(&folder))),"live Shell folder");
        ComPtr<IShellBrowser> shell;
        ComPtr<IServiceProvider> services;
        if(FAILED(browser.As(&shell)) && SUCCEEDED(folderView.As(&services)))
            services->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&shell));
        Check(bool(shell),"live Shell browser");
        folderView->SetViewModeAndIconSize(FOLDERVIEWMODE(mode),size);  // Explorer opened in this view.
        AttachView(native,folderView,folder,shell,path);
        overlay=OverlayForTab(tab ? tab : frame); state=overlay ? State(overlay) : nullptr;
        Check(state!=nullptr,"production attachment rejected the private Explorer view");
        if(!Eventually([&] {Pump(); return state->loaded && state->firstContentSubmittedAt && Presented();},30000))
            std::cout<<"LIVE attach loaded="<<state->loaded<<" content="<<state->firstContentSubmittedAt
                <<" visible="<<state->visible<<" scope="<<state->inScope<<" presenter="<<bool(state->presenter)
                <<" graphics="<<state->graphicsReady<<" failure=0x"<<std::hex<<unsigned(state->graphicsFailure)<<std::dec
                <<" sequence="<<state->presentationSequence<<" overlay-visible="<<::IsWindowVisible(overlay)
                <<" total="<<state->total<<" mode="<<state->cachedNativeMode<<" accepted="<<state->presentationAcceptedSequence<<std::endl;
        Check(state->loaded && state->firstContentSubmittedAt && Presented(),"attached view never presented");
    }
    ~LiveExplorer() {
        if(IsWindow(overlay)) DestroyWindow(overlay);
        Pump();
        if(browser) {browser->Unadvise(cookie); browser->Destroy();}
        events->Release(); folderView.Reset(); browser.Reset();
        DestroyWindow(frame); StopTabVisibilityObserver();
    }
    // The real message loop: every queued message reaches its own window.
    void Pump() {
        MSG message{};
        while(PeekMessageW(&message,nullptr,0,0,PM_REMOVE)) {TranslateMessage(&message); DispatchMessageW(&message);}
    }
    bool Alive() const {return IsWindow(overlay) && State(overlay)==state;}
    // The owner consumes renderer receipts on its own message loop; its
    // accepted sequence is the acknowledgement that the latest frame showed.
    bool Presented() const {
        return state->presenter && state->graphicsReady && state->presentationSequence &&
            state->presentationAcceptedSequence>=state->presentationSequence;
    }
    // Settled once work is idle and a frame submitted after `since` (the
    // change) was acknowledged; continuous animation cannot starve this.
    void Settle(const char* what,unsigned long long since) {
        const bool settled=Eventually([&] {
            Pump();
            if(!Alive()) return true;
            return state->loaded && !state->directoryPending && !state->watchedChangePending && !state->zoomAnimating &&
                !state->rowTransitionActive && !state->columnTransitionActive &&
                !state->iconResultsPending && !state->detailResultsPending && !state->viewportDemandPending &&
                (!state->visible || (state->presenter && state->graphicsReady &&
                    state->presentationAcceptedSequence>=std::min(state->presentationSequence,since+1)));
        },30000);
        Check(Alive(),"overlay was destroyed by an option change");
        if(!settled) std::cout<<"LIVE settle timeout "<<what<<" directory="<<state->directoryPending<<" watch="<<state->watchedChangePending
            <<" zoom="<<state->zoomAnimating<<" rows="<<state->rowTransitionActive<<" columns="<<state->columnTransitionActive
            <<" visible="<<state->visible<<" presented="<<Presented()<<" loaded="<<state->loaded
            <<" icons="<<state->iconResultsPending<<" details="<<state->detailResultsPending
            <<" demand="<<state->viewportDemandPending<<" accepted="<<state->presentationAcceptedSequence
            <<" submitted="<<state->presentationSequence<<" since="<<since<<std::endl;
        Check(settled,what);
    }
    void SetMode(UINT mode,int size) {
        {
            // The mod's own scope for a user view command; programmatic Shell
            // calls raise none of Explorer's command notifications.
            NativeViewInput input(state,true);
            Check(SUCCEEDED(folderView->SetViewModeAndIconSize(FOLDERVIEWMODE(mode),size)),"live native view mode");
        }
        if(!Eventually([&] {Pump(); return state->cachedNativeMode==mode && state->gridView==IsIconViewMode(mode);},30000)) {
            FOLDERVIEWMODE nativeMode{}; int nativeSize=0; folderView->GetViewModeAndIconSize(&nativeMode,&nativeSize);
            std::cout<<"LIVE mode requested="<<mode<<" native="<<nativeMode<<" size="<<nativeSize<<" cached="<<state->cachedNativeMode
                <<" grid="<<state->gridView<<" visible="<<state->visible<<" active="<<state->detailsViewActive<<std::endl;
        }
        Check(state->cachedNativeMode==mode && state->gridView==IsIconViewMode(mode),"GPU view did not follow the native view mode");
        Settle("view mode change did not settle",state->presentationSequence);
    }
};

// Values exercised for every option, derived from the schema; integers use
// the catalog's limits and free-form text uses explicit probes.
inline std::vector<std::wstring> ProbeValues(const OptionCatalog::Option& option) {
    std::vector<std::wstring> values;
    if(!option.choices.empty()) {
        for(const auto& choice:option.choices) if(choice!=option.initial) values.push_back(choice);
    } else if(option.initial==L"true" || option.initial==L"false") {
        values.push_back(option.initial==L"true" ? L"false" : L"true");
    } else if(option.key==L"Appearance.fontFamily") {
        values={L"Courier New",L"  Segoe UI  ",L"No Such Font Family 4d2f",std::wstring(300,L'W')};
    } else if(option.key==L"theme") {
        values={LR"(<theme><element name="FillSelectionRect" background="#dc2626" border-width="1px" /></theme>)",
            LR"xml(<theme><element name="FillSelectionRect:hover" background="linear-gradient(to right, #3b82f6, #1e3a8a1a)" /></theme>)xml",
            LR"(<theme><element name="RenderItemTip" background="#202020" border-radius="0" box-shadow="6px 8px 0px #000000" /></theme>)",
            L"<theme><element"};
    } else if(option.key==L"Selection.selectionColor") {
        values={L"#FF0000",L"12aBef",L"not a colour"};
    } else {
        const auto integer=std::find_if(std::begin(OptionCatalog::integers),std::end(OptionCatalog::integers),
            [&](const auto& candidate) {return option.key==candidate.key;});
        if(integer==std::end(OptionCatalog::integers))
            throw std::runtime_error("option sweep has no probe values for "+Regression::Narrow(option.key)+
                "; add it to OptionCatalog or ProbeValues");
        values={std::to_wstring(integer->minimum),std::to_wstring(integer->maximum),
            std::to_wstring((integer->minimum+integer->maximum)/2)};
    }
    values.push_back(option.initial);  // Always finish on the default.
    return values;
}

// Interactions that are in flight when the option changes.
enum class Busy { Idle, Zoom, Rename, HoverScroll, Pinch, ScrollbarDrag, Count };
inline const char* BusyName(Busy busy) {
    switch(busy) {
    case Busy::Zoom: return "Ctrl+wheel zoom in flight";
    case Busy::Rename: return "rename editor open";
    case Busy::HoverScroll: return "hover, selection and smooth scroll in flight";
    case Busy::Pinch: return "touchpad pinch active";
    case Busy::ScrollbarDrag: return "scrollbar thumb held";
    default: return "idle";
    }
}
inline void BeginBusy(LiveExplorer& live,Busy busy) {
    auto& s=*live.state;
    RECT client{}; GetClientRect(live.overlay,&client);
    switch(busy) {
    case Busy::Zoom:
        SendMessageW(live.overlay,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,WHEEL_DELTA*2),0); break;
    case Busy::Rename:
        if(s.total) BeginRename(s,0); break;
    case Busy::HoverScroll:
        if(s.total>2) {::Select(s,1); BeginHoverTransition(s,2,true); MoveScroll(s,s.rowPx*3);} break;
    case Busy::Pinch:
        ApplyManipulationStatus(s,1); ApplyManipulationPinch(s,std::log(1.2f)); break;
    case Busy::ScrollbarDrag: {
        const auto bar=Scrollbar(s);
        if(bar.usable) BeginScrollbarInteraction(s,int((bar.left+bar.right)*.5f),int(bar.thumbStart+bar.thumbLength*.5f));
        break;
    }
    default: break;
    }
}
inline void EndBusy(LiveExplorer& live,Busy busy) {
    if(!live.Alive()) return;
    auto& s=*live.state;
    if(busy==Busy::Pinch) ApplyManipulationStatus(s,0);
    if(busy==Busy::Rename) CancelRename(s);
    if(s.draggingScrollbar || s.draggingHorizontal) SendMessageW(live.overlay,WM_CANCELMODE,0,0);
    StopHoverAnimation(s); s.hovered=-1;
}

struct ExpectedZoom {
    std::array<int,2> height{};
    std::array<double,2> precise{};
};
// Ordinary option edits reset zoom. Theme-only and no-op edits preserve the
// intent observed before the settings callback, not the configured row default.
inline void CheckLiveResult(LiveExplorer& live,const Settings& settings,const ExpectedZoom& zoom={}) {
    auto& s=*live.state;
    Check(s.visible && s.inScope,"option change fell back to the native view");
    Check(s.graphicsReady && SUCCEEDED(s.graphicsFailure),"option change failed GPU rendering");
    const int dpi=ViewDpi(s);
    Check(s.rowHeight96==zoom.height,"settings callback unexpectedly reset or retained the tab's zoom intent");
    const int configuredRow=std::stoi(settings.values.at(L"Appearance.rowHeight"));
    const int row96=zoom.height[s.gridView] ? zoom.height[s.gridView]:configuredRow;
    const double precise=zoom.precise[s.gridView];
    const bool continuous=precise>0 && std::llround(precise)==row96;
    const double fontRow=s.gridView ? std::min(continuous ? precise:double(row96),96.):(continuous ? precise:double(row96));
    const int percent=std::stoi(settings.values.at(s.gridView ? L"Appearance.nativeGridTextPercent":L"Appearance.fontSizePercent"));
    const double physical=continuous ? fontRow*dpi/96.:MulDiv(int(fontRow),dpi,96);
    const float font=s.gridView ? ExpectedIconCaptionSize(dpi,percent) : continuous ? std::max(float(MulDiv(7,dpi,96)),float(physical*percent/100.)):
        float(std::max(MulDiv(7,dpi,96),MulDiv(int(physical),percent,100)));
    Check(std::abs(s.fontPx-float(font))<.01f,"text size after an option change does not match the options");
    if(!s.gridView) {
        const double row=continuous ? precise*dpi/96.:MulDiv(row96,dpi,96);
        const double expected=s.compactRows ? (continuous ? row*27./37.:std::round(row*27./37.)):row;
        Check(std::abs(s.rowPx-expected)<.01,"row height after an option change does not match the option/zoom intent");
    }
    {
        // The immutable model the renderer draws from carries the new metrics.
        const auto model=CapturePresentationModel(s);
        Check(model && std::abs(model->rowPx-s.rowPx)<.01f && std::abs(model->fontPx-s.fontPx)<.01f,
            "renderer model did not receive the changed metrics");
    }
    const bool toggle=settings.values.at(L"Navigation.showNativeViewToggleButton")==L"true";
    Check((IsWindow(s.viewToggle) && ::IsWindowVisible(s.viewToggle))==toggle,"native view toggle button does not follow its option");
    // Name sort with folders "b-folder" and "n-folder" among files.
    if(s.sort.explicitOrder && ClassifySort(s.sort.key)==SortKind::Name && s.sort.direction==SORT_ASCENDING) {
        std::vector<bool> folders; for(int i=0;i<s.total;++i) folders.push_back(s.entries[size_t(i)].folder);
        const auto placement=g_folderPlacement.load();
        const auto firstFile=std::find(folders.begin(),folders.end(),false)-folders.begin();
        const auto lastFolder=folders.rend()-std::find(folders.rbegin(),folders.rend(),true);
        if(placement==FolderPlacement::AlwaysTop || placement==FolderPlacement::ExplorerDefault)
            Check(lastFolder<=firstFile,"folders were not placed first");
        else if(placement==FolderPlacement::AlwaysBottom)
            Check(std::find(folders.begin(),folders.end(),true)-folders.begin()>=std::count(folders.begin(),folders.end(),false),
                "folders were not placed last");
        else Check(!(lastFolder<=firstFile),"mixed folder placement kept folders together");
    }
}

// Real-world folder content: images that have thumbnails (tiny, typical,
// very large and extreme aspect), a shortcut, an archive, hidden/system,
// empty, extensionless and long-named files beside ordinary ones.
inline void WriteImage(const std::filesystem::path& path,UINT width,UINT height,REFGUID container) {
    ComPtr<IWICImagingFactory> factory; ComPtr<IWICStream> stream; ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)) &&
        SUCCEEDED(factory->CreateEncoder(container,nullptr,&encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(width,height)),"option fixture image encoder");
    WICPixelFormatGUID format=GUID_WICPixelFormat24bppBGR;
    Check(SUCCEEDED(frame->SetPixelFormat(&format)),"option fixture image format");
    const UINT stride=(width*(format==GUID_WICPixelFormat32bppBGRA ? 4u : 3u)+3u)&~3u;
    std::vector<BYTE> pixels(size_t(stride)*height);
    for(UINT y=0;y<height;++y) for(UINT x=0;x<stride;++x) pixels[size_t(y)*stride+x]=BYTE((x*7+y*3)&255);
    Check(SUCCEEDED(frame->WritePixels(height,stride,UINT(pixels.size()),pixels.data())) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()),"option fixture image pixels");
}
inline void MakeLiveFolder(const std::filesystem::path& folder) {
    std::vector<std::wstring> files={L"a.txt",L"c.txt",L"m-file.txt",L"z.txt",L".dotfile.txt",L"no-extension",
        L"A very long filename that will need trimming in narrow columns and grid captions.txt",
        L"Café ünïcødé 日本語.txt"};
    for(int i=1;i<=60;++i) files.push_back(L"item-"+std::to_wstring(i)+L".txt");
    MakeFiles(folder,files,{L"b-folder",L"n-folder"});
    WriteImage(folder/L"photo.jpg",1600,1200,GUID_ContainerFormatJpeg);
    WriteImage(folder/L"tiny.png",1,1,GUID_ContainerFormatPng);
    WriteImage(folder/L"huge.png",4000,3000,GUID_ContainerFormatPng);
    WriteImage(folder/L"strip.png",3000,10,GUID_ContainerFormatPng);
    WriteImage(folder/L"bitmap.bmp",64,64,GUID_ContainerFormatBmp);
    HANDLE empty=CreateFileW((folder/L"empty.txt").c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,0,nullptr);
    Check(empty!=INVALID_HANDLE_VALUE,"option fixture empty file"); CloseHandle(empty);
    Check(SetFileAttributesW((folder/L"z.txt").c_str(),FILE_ATTRIBUTE_HIDDEN) &&
        SetFileAttributesW((folder/L"c.txt").c_str(),FILE_ATTRIBUTE_SYSTEM),"option fixture attributes");
    ComPtr<IShellLinkW> link; ComPtr<IPersistFile> persist;
    Check(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))) &&
        SUCCEEDED(link->SetPath((folder/L"photo.jpg").c_str())) && SUCCEEDED(link.As(&persist)) &&
        SUCCEEDED(persist->Save((folder/L"shortcut.lnk").c_str(),TRUE)),"option fixture shortcut");
    ProviderSelectionFixture::WriteZip(folder/L"archive.zip",ProviderSelectionFixture::ZipBytes({{"inside.txt","zip"}}));
}

// After a change, every item is drawn under the new value: scroll to the end
// and back, letting icons, thumbnails and Details values arrive for each page.
inline void VisitAllItems(LiveExplorer& live) {
    auto& s=*live.state;
    const float end=std::max(0.f,DocumentHeight(s)-float(ViewHeight(s)));
    for(float target=0.f;;target=std::min(end,target+float(ViewHeight(s)))) {
        const auto submitted=s.presentationSequence;
        SetScrollImmediate(s,target); QueueVisibleDataFrame(s); Redraw(s);
        live.Settle("page did not settle while visiting every item",submitted);
        if(target>=end) break;
    }
    const auto submitted=s.presentationSequence;
    SetScrollImmediate(s,0); Redraw(s);
    live.Settle("returning to the first item did not settle",submitted);
}

// Windhawk calls Wh_ModSettingsChanged on its own thread, not Explorer's UI thread.
inline void ChangeSettingsFromWindhawkThread() {
    std::thread([] {Wh_ModSettingsChanged();}).join();
}

// Where a sweep spends its time (printed with its result).
namespace SweepClock {
inline double open=0,change=0,check=0,visit=0,close=0;
template<class F> void Time(double& total,F f) {
    const auto start=std::chrono::steady_clock::now(); f();
    total+=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
}
}
static void TestLiveSweep(const std::wstring& fixture,std::initializer_list<std::pair<UINT,int>> modes,const wchar_t* test,
                          bool startup, bool startupOnly = false, size_t shard = 0, size_t shards = 1) {
    Check(SUCCEEDED(OleInitialize(nullptr)),"live sweep STA");
    if(!g_writeFactory) Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))),"live sweep fonts");
    const auto folder=std::filesystem::path(fixture)/(std::wstring(L"option-live-")+test);
    MakeLiveFolder(folder);
    size_t applied=0,started=0;
    {
        FocusFixture::Session focus(nullptr,nullptr);
        SelectionLogFixture::FormatAll formatting;  // Logging on formats every line, as Windhawk does.
        Settings settings;
        if (!startupOnly) {
            LiveExplorer live(folder.wstring());
            for(auto [mode,size]:modes) {
                Regression::Scope view(std::string("view=")+ModeName(mode,size));
                live.SetMode(mode,size);
                const float baselineRow=live.state->rowPx, baselineFont=live.state->fontPx;
                int busy=0;
                for(const auto& option:OptionCatalog::Schema()) for(const auto& value:ProbeValues(option)) {
                    const auto state=Busy(busy++%int(Busy::Count));
                    Regression::Scope scope(Text(option.key,value)+" while "+BusyName(state));
                    // With "Change the view" on, Ctrl+wheel is that option's
                    // effect: Explorer's own view steps (two notches from
                    // Details/List/Tiles; icon views zoom). Check it, then return to the view
                    // under test before this change is judged.
                    const bool stepsView=state==Busy::Zoom && settings.values.at(L"Gestures.zoomGesture")==L"viewMode" &&
                        (mode==FVM_DETAILS || mode==FVM_LIST || mode==FVM_TILE || mode==FVM_CONTENT);
                    BeginBusy(live,state);
                    if(stepsView) {
                        FOLDERVIEWMODE stepped{}; int steppedSize=0;
                        Check(SUCCEEDED(live.folderView->GetViewModeAndIconSize(&stepped,&steppedSize)),"live native view readback");
                        Check(UINT(stepped)!=mode,"Ctrl+wheel with zoomGesture=viewMode did not change Explorer's view");
                        Check(live.state->rowHeight96==std::array<int,2>{},"Ctrl+wheel with zoomGesture=viewMode also zoomed");
                        live.SetMode(mode,size);
                    }
                    const bool preserve=option.key==L"theme" || settings.values.at(option.key)==value;
                    const ExpectedZoom zoom=preserve ? ExpectedZoom{live.state->rowHeight96,live.state->preciseRowHeight96}:ExpectedZoom{};
                    const HWND editor=live.state->rename.editor;
                    const auto submitted=live.state->presentationSequence;
                    settings.Set(option.key,value);
                    ChangeSettingsFromWindhawkThread();
                    SweepClock::Time(SweepClock::change,[&]{live.Settle("option change did not settle",submitted);});
                    if(preserve) {
                        Check(live.state->preciseRowHeight96==zoom.precise,"theme/no-op update changed continuous zoom intent");
                        Check(live.state->rename.editor==editor,"theme/no-op update canceled the rename editor");
                    }
                    EndBusy(live,state);
                    live.Settle("interaction did not settle after an option change",live.state->presentationSequence);
                    SweepClock::Time(SweepClock::check,[&]{CheckLiveResult(live,settings,zoom);});
                    SweepClock::Time(SweepClock::visit,[&]{VisitAllItems(live);});
                    ++applied;
                }
                // Zoom is an interaction state, not an option. Explicitly
                // change/restore an ordinary option before checking the default
                // layout; a final theme/no-op edit must not silently reset it.
                if(live.state->rowHeight96!=std::array<int,2>{}) {
                    const auto saved=settings.values.at(L"Appearance.rowHeight");
                    for(const auto& height:{saved==L"24" ? std::wstring(L"96"):std::wstring(L"24"),saved}) {
                        const auto submitted=live.state->presentationSequence;
                        settings.Set(L"Appearance.rowHeight",height); ChangeSettingsFromWindhawkThread();
                        live.Settle("explicit zoom reset did not settle",submitted);
                        CheckLiveResult(live,settings);
                    }
                }
                Check(std::abs(live.state->rowPx-baselineRow)<.01f && std::abs(live.state->fontPx-baselineFont)<.01f,
                    "restoring every option to its default did not restore the original layout");
            }
        }
        // Explorer opened while a non-default value is already configured.
        // Each startup is independent (configured, opened, checked, reset), so
        // a manifest entry may take every `shards`-th option from `shard`.
        size_t optionIndex=0;
        if(startup) for(auto [mode,size]:modes) for(const auto& option:OptionCatalog::Schema()) {
            if(optionIndex++%shards!=shard) continue;
            for(const auto& value:ProbeValues(option)) {
                if(value==option.initial) continue;
                Regression::Scope scope(Text(option.key,value)+" at startup / view="+ModeName(mode,size));
                settings.Set(option.key,value); LoadSettings();
                {
                    std::optional<LiveExplorer> live;
                    SweepClock::Time(SweepClock::open,[&]{
                        live.emplace(folder.wstring(),mode,size);
                        live->Settle("startup with a configured option did not settle",live->state->presentationSequence);
                    });
                    SweepClock::Time(SweepClock::check,[&]{CheckLiveResult(*live,settings);});
                    SweepClock::Time(SweepClock::visit,[&]{VisitAllItems(*live);});
                    SweepClock::Time(SweepClock::close,[&]{live.reset();});
                }
                settings.Reset(option.key); LoadSettings();
                ++started;
            }
        }
    }
    std::cout<<"SWEEP TIMING open="<<SweepClock::open<<"s change="<<SweepClock::change<<"s check="<<SweepClock::check
        <<"s visit="<<SweepClock::visit<<"s close="<<SweepClock::close<<"s values="<<applied<<" startups="<<started<<std::endl;
    std::cout<<"PASS: live sweep applied "<<applied<<" option values from Windhawk's thread on a genuine DefView with "
        "images, shortcut, archive and hidden/system files, while idle, zooming, renaming, hovering/scrolling, pinching "
        "and dragging the scrollbar, visiting every item after each change; "<<started<<" startups with a configured "
        "value; exact metrics, renderer model, toggle button and folder placement each time\n";
    Check(Eventually([] {
        std::lock_guard lock(g_backgroundLifetimeMutex);
        return std::none_of(g_backgroundLifetimes->begin(),g_backgroundLifetimes->end(),
            [](const auto& work) {return work->stopping.load() && work->presentation.thread &&
                WaitForSingleObject(work->presentation.thread,0)!=WAIT_OBJECT_0;});
    }),"live sweep renderer did not drain");
    g_writeFactory.Reset();
    OleUninitialize();
}
}
