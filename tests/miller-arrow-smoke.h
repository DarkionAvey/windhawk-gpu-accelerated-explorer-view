// Miller columns opened one after another, against a real ExplorerBrowser:
// column motions on a held animation clock.
namespace MillerStripFixture {
// root\{alpha\{beta\{c.txt},x.txt},zeta.txt}
inline std::wstring Tree(const std::wstring& fixture,const wchar_t* name) {
    const auto root=JoinPath(fixture,name);
    InlineLive::MakeFolder(root);
    InlineLive::MakeFolder(JoinPath(root,L"alpha"));
    InlineLive::MakeFolder(JoinPath(root,L"alpha\\beta"));
    InlineLive::MakeFile(JoinPath(root,L"alpha\\beta\\c.txt"));
    InlineLive::MakeFile(JoinPath(root,L"alpha\\x.txt"));
    InlineLive::MakeFile(JoinPath(root,L"zeta.txt"));
    return root;
}
// The row of a name in a column.
inline int RowIn(ViewState& s,size_t column,const wchar_t* name) {
    ColumnBinding bound(s,column,true);
    for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].name==name) return i;
    return -1;
}
// The live view as Miller columns (List), column 0 only.
inline void Strip(InlineLive::Live& live) {
    auto& s=live.state;
    live.Settle("the folder did not list");
    ApplyViewLayout(s,{FVM_LIST,16},false,true);
    FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s) && s.miller.columns.size()==1,"PRECONDITION: List did not present one Miller column");
}
// Moves the held clock by a part of the column transition.
inline void Advance(const ViewState& s,double part) {
    AnimationClockFixture::instant.QuadPart+=LONGLONG(s.qpcFrequency*kUiTransitionDurationMs*part/1000.);
}
} // namespace MillerStripFixture

// A column still sliding in when the next column opens (it stops being the
// last column, so it narrows) keeps its slide: it shows beside its
// predecessor's moving edge, not at its final place (item 14).
static void TestMillerSlideKeptOnSecondOpen(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-slide");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        InlineLive::Live live(root,2);
        auto& s=live.state;
        AnimationClockFixture::Freeze clock;
        MillerStripFixture::Strip(live);
        const int alpha=MillerStripFixture::RowIn(s,0,L"alpha");
        Check(alpha>=0,"PRECONDITION: alpha is not in column 0");
        OpenMillerFolder(s,0,alpha);
        live.Settle("alpha did not list");
        Check(s.miller.columns.size()==2 && s.miller.columns[1].motion.Slides(),
            "PRECONDITION: alpha did not slide in as column 1");
        MillerStripFixture::Advance(s,.25);
        Check(MillerColumnProgress(s,size_t(1))<1.f,"PRECONDITION: column 1's entrance ended");
        const int beta=MillerStripFixture::RowIn(s,1,L"beta");
        Check(beta>=0,"PRECONDITION: beta is not in column 1");
        OpenMillerFolder(s,1,beta);
        live.Settle("beta did not list");
        Check(s.miller.columns.size()==3,"PRECONDITION: beta did not open as column 2");
        float left=0.f,opacity=1.f,end=0.f;
        MillerColumnPlace(s,s.miller.columns[1],left,opacity,end);
        float previousLeft=0.f,previousOpacity=1.f,previousEnd=0.f;
        MillerColumnPlace(s,s.miller.columns[0],previousLeft,previousOpacity,previousEnd);
        Check(fabsf(left-s.miller.columns[1].x)>=1.f,
            "a column still sliding in lost its slide when the next column opened");
        Check(left>=previousEnd-.5f,"a sliding column showed under its predecessor's moving edge");
    }
    std::cout<<"PASS: a column still sliding in keeps its slide when the next column opens\n";
}

// Right on a folder whose listing has not arrived: its column is held back
// (item 13), and the Right waits for it. Once listed, the caret enters the
// column on its first row and, a folder, opens it as the next column.
static void TestMillerRightAfterLateListing(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-right-late");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerStripFixture::Strip(live);
        const int alpha=MillerStripFixture::RowIn(s,0,L"alpha");
        Check(alpha>=0,"PRECONDITION: alpha is not in column 0");
        {
            ColumnBinding bound(s,0,true);
            Select(s,alpha,true);
        }
        // Right, with alpha's listing not yet received (nothing pumped).
        MillerArrow(s,true);
        Check(s.miller.columns.size()==1 && s.miller.focus==0,"Right entered a column whose folder had not listed");
        live.Settle("alpha did not list");
        Check(s.miller.columns.size()>=2 && s.miller.focus==1,"the waiting Right did not enter alpha's column once it listed");
        live.Settle("beta did not list");
        int selected=-1; std::wstring name;
        {
            ColumnBinding bound(s,1,true);
            selected=s.selected;
            if(selected>=0) name=s.entries[size_t(selected)].name;
        }
        Check(name==L"beta" && s.miller.columns.size()==3,"the waiting Right did not select the first row and open its folder");
    }
    std::cout<<"PASS: Right on a folder still listing enters its column once it lists\n";
}

// A resting pointer on a file in a later Miller column shows its tooltip, as
// in column 0. The view's real mouse messages (move, then hover) go through
// OverlayProc, and so does the tooltip lane's result message.
static void TestMillerItemTipInLaterColumn(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-item-tip");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerStripFixture::Strip(live);
        const int alpha=MillerStripFixture::RowIn(s,0,L"alpha");
        Check(alpha>=0,"PRECONDITION: alpha is not in column 0");
        {
            ColumnBinding bound(s,0,true);
            Select(s,alpha,true);
        }
        MillerArrow(s,true);
        live.Settle("alpha did not list");
        FinishColumnTransition(s); StopRowTransition(s);
        Check(s.miller.columns.size()>=2,"PRECONDITION: alpha's column did not open");
        const int file=MillerStripFixture::RowIn(s,1,L"x.txt");
        Check(file>=0,"PRECONDITION: x.txt is not in alpha's column");
        POINT at{}; std::wstring path;
        {
            ColumnBinding bound(s,1,true);
            const auto item=LayoutItem(s,LayoutRowVisual(s,file,1.f));
            const float x=(item.cell.left+item.cell.right)*.5f;
            at=ListToClient(s,POINT{LONG(s.rtlLayout ? s.paintWidth-x : x),LONG((item.cell.top+item.cell.bottom)*.5f)});
            path=s.entries[size_t(file)].path;
        }
        Check(MillerColumnAt(s,float(at.x))==1,"PRECONDITION: the point is not in alpha's column");
        Check(RegisterItemTipClass(OverlayModuleInstance()),"PRECONDITION: item tip window class");
        s.clickPolicy.itemTips=true;
        s.pointerHoverSuppressed=false;
        const LPARAM point=MAKELPARAM(at.x,at.y);
        OverlayProc(s.hwnd,WM_MOUSEMOVE,0,point);
        OverlayProc(s.hwnd,WM_MOUSEHOVER,0,point);
        Check(s.itemTip.item==path && s.itemTip.token,"PRECONDITION: the hover did not request x.txt's tooltip");
        // Done when the lane's result clears the request (a hung lane is the only wait).
        Check(Eventually([&] {
            MSG message{};
            while(PeekMessageW(&message,s.hwnd,kMsgItemTipReady,kMsgItemTipReady,PM_REMOVE)) OverlayProc(message.hwnd,message.message,message.wParam,message.lParam);
            return !s.itemTip.token;
        },30000),"the tooltip lane never finished (hung)");
        // The name as Windows shows it: without its extension when the user hides them.
        SHFILEINFOW shown{};
        Check(SHGetFileInfoW(path.c_str(),0,&shown,sizeof(shown),SHGFI_DISPLAYNAME)!=0,"PRECONDITION: Windows' name of x.txt");
        Check(s.itemTip.item==path && s.itemTip.name==shown.szDisplayName,"a file in a later Miller column shows no tooltip");
        Check(IsWindow(s.itemTip.hwnd) && IsWindowVisible(s.itemTip.hwnd),"the tooltip window is not shown");
        HideItemTip(s);
    }
    std::cout<<"PASS: a file in a later Miller column shows its tooltip\n";
}


// Single-click mode in Miller columns: a mouse resting on a folder selects it
// and opens its column, as an arrow key's selection does. A rest is a still
// pointer, so a move alone selects and opens nothing.
static void TestMillerRestOpensColumn(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-rest");
    const bool previous=g_millerColumns.exchange(true);
    struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
    AnimationClockFixture::Freeze clock;
    InlineLive::Live live(root,2);
    auto& s=live.state;
    MillerStripFixture::Strip(live);
    s.clickPolicy.singleClick=true;
    s.clickPolicy.itemTips=false;
    s.pointerHoverSuppressed=false;
    const auto pointAt=[&](const wchar_t* name) {
        const int row=MillerStripFixture::RowIn(s,0,name);
        Check(row>=0,"PRECONDITION: the item is not in column 0");
        ColumnBinding bound(s,0,true);
        const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
        const float x=(item.cell.left+item.cell.right)*.5f;
        const POINT at=ListToClient(s,POINT{LONG(s.rtlLayout ? s.paintWidth-x : x),LONG((item.cell.top+item.cell.bottom)*.5f)});
        return MAKELPARAM(at.x,at.y);
    };
    const auto selectedName=[&] {
        ColumnBinding bound(s,0,true);
        return s.selected>=0 && size_t(s.selected)<s.entries.size() ? s.entries[size_t(s.selected)].name : std::wstring();
    };
    const LPARAM alpha=pointAt(L"alpha");
    OverlayProc(s.hwnd,WM_MOUSEMOVE,0,alpha);
    Check(s.miller.columns.size()==1 && selectedName().empty(),"a move alone selected or opened");
    OverlayProc(s.hwnd,WM_MOUSEHOVER,0,alpha);
    Check(selectedName()==L"alpha","the rest did not select the folder");
    live.Settle("alpha did not list");
    FinishColumnTransition(s); StopRowTransition(s);
    Check(s.miller.columns.size()==2,"the rest selected the folder but did not open its column");
    std::cout<<"PASS: a rest in a Miller column selects and opens like an arrow key\n";
}
namespace MillerDividerFixture {
// The live strip with alpha opened as column 1.
inline void Open(InlineLive::Live& live) {
    auto& s=live.state;
    MillerStripFixture::Strip(live);
    const int alpha=MillerStripFixture::RowIn(s,0,L"alpha");
    Check(alpha>=0,"PRECONDITION: alpha is not in column 0");
    {
        ColumnBinding bound(s,0,true);
        Select(s,alpha,true);
    }
    MillerArrow(s,true);
    live.Settle("alpha did not list");
    FinishColumnTransition(s); StopRowTransition(s);
    MillerStripFixture::Advance(s,1.5); // Past every column's slide-in.
    FitMillerColumns(s);
    Check(s.miller.columns.size()>=2,"PRECONDITION: alpha's column did not open");
    for(size_t d=0;d<s.miller.columns.size();++d) Check(MillerColumnProgress(s,d)>=1.f,"PRECONDITION: a column is still sliding in");
}
// A client point on the divider after column 0, halfway down the view.
inline POINT Divider(ViewState& s) {
    RECT client{}; GetClientRect(s.hwnd,&client);
    const POINT at{LONG(lroundf(MillerDividerX(s,0))),(client.top+client.bottom)/2};
    Check(MillerDividerAt(s,float(at.x))==0,"PRECONDITION: the point is not on the divider");
    return at;
}
} // namespace MillerDividerFixture

// Dragging the divider between two Miller columns resizes the column before
// it by the distance dragged; the next column moves with its edge. The view's
// real mouse messages go through OverlayProc.
static void TestMillerDividerDragResizes(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-divider-drag");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerDividerFixture::Open(live);
        const POINT at=MillerDividerFixture::Divider(s);
        const float before=s.miller.columns[0].width, nextX=s.miller.columns[1].x;
        const LONG drag=Scale96(60,ViewDpi(s));
        const LONG to=at.x+(s.rtlLayout ? -drag : drag);
        OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(at.x,at.y));
        OverlayProc(s.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(to,at.y));
        OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(to,at.y));
        Check(std::fabs(s.miller.columns[0].width-(before+float(drag)))<=1.f,"a Miller divider drag did not resize the column before it");
        Check(std::fabs(s.miller.columns[1].x-(nextX+float(drag)))<=1.f,"the next Miller column did not move with the divider");
        Check(s.miller.dividerColumn<0 && GetCapture()!=s.hwnd,"the divider drag did not end on release");
        {
            ColumnBinding bound(s,1,true);
            Check(s.selected<0 || s.total>0,"PRECONDITION: alpha's column");
        }
    }
    std::cout<<"PASS: a Miller divider drag resizes the column before it\n";
}

// Dragging a Miller divider far toward its column stops at half the shared
// column width (the width every column has before it is sized), not at a
// sliver that shows only the icon; the column then widens again freely.
static void TestMillerDividerMinimumWidth(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-divider-min");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerDividerFixture::Open(live);
        Check(s.miller.columns[0].userWidth==0.f,"PRECONDITION: column 0 is already sized");
        const float shared=s.miller.columns[0].width;
        const POINT at=MillerDividerFixture::Divider(s);
        const LONG distance=Scale96(2000,ViewDpi(s));
        const LONG to=at.x+(s.rtlLayout ? distance : -distance);
        OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(at.x,at.y));
        OverlayProc(s.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(to,at.y));
        OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(to,at.y));
        const float narrowest=s.miller.columns[0].width;
        if(std::fabs(narrowest-std::ceil(shared*.5f))>1.f)
            std::cout<<"CASE shared="<<shared<<" narrowest="<<narrowest<<std::endl;
        Check(std::fabs(narrowest-std::ceil(shared*.5f))<=1.f,"a Miller column did not stop at half the shared width");
        const POINT back=MillerDividerFixture::Divider(s);
        const LONG wider=Scale96(30,ViewDpi(s));
        const LONG out=back.x+(s.rtlLayout ? -wider : wider);
        OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(back.x,back.y));
        OverlayProc(s.hwnd,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(out,back.y));
        OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(out,back.y));
        Check(std::fabs(s.miller.columns[0].width-(narrowest+float(wider)))<=1.f,"a Miller column at its minimum did not widen again");
    }
    std::cout<<"PASS: a Miller column narrows to half the shared width and no further\n";
}

// Double-clicking the divider fits the column before it to its names: the
// longest name shows whole (its DirectWrite width in the view's text format).
static void TestMillerDividerDoubleClickFits(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-divider-fit");
    const std::wstring longName=L"a much longer file name than the shared column width.txt";
    InlineLive::MakeFile(JoinPath(root,longName));
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,3);
        auto& s=live.state;
        MillerDividerFixture::Open(live);
        const POINT at=MillerDividerFixture::Divider(s);
        const float before=s.miller.columns[0].width;
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        Check(s.textFormat && SUCCEEDED(g_writeFactory->CreateTextLayout(longName.c_str(),UINT32(longName.size()),
            s.textFormat.Get(),100000.f,1000.f,&layout)),"PRECONDITION: text layout");
        DWRITE_TEXT_METRICS metrics{};
        Check(SUCCEEDED(layout->GetMetrics(&metrics)),"PRECONDITION: text metrics");
        Check(before<metrics.widthIncludingTrailingWhitespace,"PRECONDITION: the long name already fits");
        const LPARAM point=MAKELPARAM(at.x,at.y);
        OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,point);
        OverlayProc(s.hwnd,WM_LBUTTONUP,0,point);
        OverlayProc(s.hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON,point);
        OverlayProc(s.hwnd,WM_LBUTTONUP,0,point);
        // It moves there on the strip's clock, from its old edge.
        float left=0.f,opacity=1.f,end=0.f;
        MillerColumnPlace(s,s.miller.columns[0],left,opacity,end);
        Check(s.miller.columns[0].motionStarted.QuadPart && std::fabs((end-left)-before)<=1.f,"a Miller divider double-click did not animate the fit");
        MillerStripFixture::Advance(s,1.5);
        MillerColumnPlace(s,s.miller.columns[0],left,opacity,end);
        const float width=s.miller.columns[0].width;
        Check(width>before,"a Miller divider double-click did not fit the column to its names");
        Check(std::fabs((end-left)-width)<=1.f,"the fit animation did not end at the fitted width");
        Check(width>=metrics.widthIncludingTrailingWhitespace,"a Miller divider double-click cut the longest name");
        // The last column fills the rest of the view; it gets no width of its own.
        Check(s.miller.columns[1].userWidth==0.f,"a Miller divider double-click sized another column");
        Check(s.miller.dividerColumn<0,"the double-click left the divider held");
    }
    std::cout<<"PASS: a Miller divider double-click fits the column before it\n";
}

// With a folder open as the next column, clicking a file in the same column
// selects the file and keeps the folder open: the folder's highlight shrinks
// to its chevron square on the emphasized curve, and grows back when the
// folder is selected again. Real mouse messages through OverlayProc.
static void TestMillerOpenFolderShrinksBesideSelection(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-open-folder");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerDividerFixture::Open(live);
        const int alpha=MillerStripFixture::RowIn(s,0,L"alpha"), zeta=MillerStripFixture::RowIn(s,0,L"zeta.txt");
        Check(alpha>=0 && zeta>=0 && s.millerPathRow==alpha,"PRECONDITION: alpha is not column 0's open folder");
        Check(!s.millerPathCollapsed && MillerPathCollapse(s)==0.f,"PRECONDITION: the open folder is already shrunk");
        const auto click=[&](int row) {
            POINT at{};
            {
                ColumnBinding bound(s,0,true);
                const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
                const float x=(item.text.left+item.text.right)*.5f;
                at=ListToClient(s,POINT{LONG(s.rtlLayout ? s.paintWidth-x : x),LONG((item.cell.top+item.cell.bottom)*.5f)});
            }
            Check(MillerColumnAt(s,float(at.x))==0 && MillerDividerAt(s,float(at.x))<0,"PRECONDITION: the point is not in column 0's row");
            OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(at.x,at.y));
            OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(at.x,at.y));
            live.Settle("the click's work did not settle");
        };
        click(zeta);
        Check(s.miller.columns.size()>=2 && s.millerPathRow==alpha,"PRECONDITION: selecting a file closed the open folder's column");
        Check(ModelSelected(s,zeta) && !ModelSelected(s,alpha),"PRECONDITION: the click did not select only zeta.txt");
        Check(s.millerPathCollapsed && s.millerPathCollapseStarted.QuadPart,"the open folder's highlight did not start shrinking beside the selection");
        Check(MillerPathCollapse(s)<.01f,"the open folder's highlight jumped instead of animating");
        MillerStripFixture::Advance(s,.5);
        Check(std::fabs(MillerPathCollapse(s)-SharedAxis::Ease(.5f))<.01f,"the shrink does not follow the emphasized curve");
        MillerStripFixture::Advance(s,1.);
        Check(MillerPathCollapse(s)==1.f,"the open folder's highlight did not end at its chevron square");
        click(alpha);
        Check(ModelSelected(s,alpha) && !s.millerPathCollapsed,"the open folder's highlight did not grow back when it was selected");
    }
    std::cout<<"PASS: a Miller column's open folder shrinks to its chevron beside the selection\n";
}

// The open folder's chevron square beside the selection, with side margins.
// Square selections (corner rounding 0) run edge to edge past the margins:
// the square then reaches that same edge (the selected row's, measured), from
// where it starts on the chevron. Rounded selections stay inside the margin,
// and so does the square: it ends at the column's end less the margin.
// Pixels of the view's own Paint, the selection in a known color; the margin
// from the option and the DPI alone.
static void TestMillerOpenFolderSquareMargin(const std::wstring& fixture) {
    for(const int radius:{0,4}) {
        Regression::Scope scope(radius ? "rounded selections" : "square selections");
        const auto root=MillerStripFixture::Tree(fixture,radius ? L"miller-square-rounded" : L"miller-square-margin");
        OptionEffects::Settings settings;
        settings.Set(L"Columns.millerColumns",L"1");
        settings.Set(L"Selection.selectionColor",L"#00C800");
        settings.Set(L"Selection.selectionOpacity",L"100");
        settings.Set(L"Selection.selectionRadius",std::to_wstring(radius).c_str());
        settings.Set(L"Appearance.edgeMargin",L"24");
        LoadSettings();
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerDividerFixture::Open(live);
        const int alpha=MillerStripFixture::RowIn(s,0,L"alpha"), zeta=MillerStripFixture::RowIn(s,0,L"zeta.txt");
        Check(alpha>=0 && zeta>=0 && s.millerPathRow==alpha,"PRECONDITION: alpha is not column 0's open folder");
        {
            POINT at{};
            {
                ColumnBinding bound(s,0,true);
                const auto item=LayoutItem(s,LayoutRowVisual(s,zeta,1.f));
                const float x=(item.text.left+item.text.right)*.5f;
                at=ListToClient(s,POINT{LONG(s.rtlLayout ? s.paintWidth-x : x),LONG((item.cell.top+item.cell.bottom)*.5f)});
            }
            OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(at.x,at.y));
            OverlayProc(s.hwnd,WM_LBUTTONUP,0,MAKELPARAM(at.x,at.y));
        }
        live.Settle("the click did not settle");
        Check(s.millerPathCollapsed,"PRECONDITION: the open folder's highlight did not shrink beside the selection");
        MillerStripFixture::Advance(s,1.5);
        Check(MillerPathCollapse(s)==1.f,"PRECONDITION: the shrink did not finish");
        ChevronInk::Frame shot(s);
        // A row's middle line, in client pixels.
        const auto middle=[&](int row) {
            ColumnBinding bound(s,0,true);
            const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
            return (float(ListToClient(s,POINT{0,LONG(item.cell.top)}).y)+float(ListToClient(s,POINT{0,LONG(item.cell.bottom)}).y))*.5f;
        };
        // Column 0 alone: its last whole pixel, short of column 1.
        const float start=MillerColumnOriginX(s,0), end=std::floor(start+s.miller.columns[0].width)-1.f;
        const auto span=[&](float y) {
            float left=-1.f,right=-1.f;
            for(float x=start;x<end;x+=1.f)
                if(ChevronInk::Tinted(shot.pixels,shot.width,D2D1::RectF(x,y-1.f,x+1.f,y+1.f))) { if(left<0.f) left=x; right=x; }
            return std::pair{left,right};
        };
        const auto [squareLeft,squareRight]=span(middle(alpha));
        const auto [rowLeft,rowRight]=span(middle(zeta));
        Check(squareRight>=0.f && rowRight>=0.f,"PRECONDITION: the square or the selection did not draw");
        const float inside=start+s.miller.columns[0].width-float(Scale96(24,ViewDpi(s))); // The column's true end, a fraction of a pixel.
        const float expected=radius ? inside : rowRight;
        if(squareRight<expected-3.f || squareRight>expected+1.f)
            std::cout<<"CASE square "<<squareLeft<<".."<<squareRight<<", expected end "<<expected<<", row ends "<<rowRight<<std::endl;
        Check(squareRight<=expected+1.f && squareRight>=expected-3.f,radius ?
            "a rounded selection's open-folder square left the side margin" :
            "a square selection's open-folder square stops short of the row's edge");
        // It still starts on the chevron: about a row's height before the margin.
        Check(squareLeft<inside-4.f && squareLeft>rowLeft+4.f,"the open folder's square does not start on its chevron");
    }
    std::cout<<"PASS: the open folder's square reaches the edge with square selections and stays inside the margin with rounded ones\n";
}

// The open folder's square yields to the name: with its room on both sides of
// the chevron, the square would reach under a long name. It starts after the name's last
// drawn pixel, with a margin, and still covers the chevron. A short name leaves
// it square. A filename-only selection puts it in the same place.
// Pixels of the view's own Paint, with and without the highlight.
static void TestMillerOpenFolderClearOfName(const std::wstring& fixture) {
    const std::wstring lengthy=L"lengthy-folder-name-that-does-not-fit-in-its-column-and-is-cut-in-the-middle-by-the-view";
    const auto root=MillerStripFixture::Tree(fixture,L"miller-square-name");
    InlineLive::MakeFolder(JoinPath(root,lengthy));
    InlineLive::MakeFile(JoinPath(root,lengthy+L"\\inside.txt"));
    struct Language { LANGID value=UiLocaleFixture::language; ~Language() { UiLocaleFixture::language=value; } } language;
    for(const bool rtl:{false,true}) for(const bool filenameOnly:{false,true}) for(const bool cut:{false,true}) {
        Regression::Scope scope(std::string(rtl ? "rtl" : "ltr")+(filenameOnly ? ", filename only" : ", full row")+(cut ? ", long name" : ", short name"));
        OptionEffects::Settings settings;
        settings.Set(L"Columns.millerColumns",L"1");
        settings.Set(L"Selection.selectionColor",L"#00C800");
        settings.Set(L"Selection.selectionOpacity",L"100");
        settings.Set(L"Selection.selectionRadius",L"0");
        settings.Set(L"Selection.filenameOnlySelection",filenameOnly ? L"alwaysOn" : L"alwaysOff");
        settings.Set(L"Appearance.edgeMargin",L"12"); // With square corners: drawn past it, to the edge.
        // A named face, not Explorer's system font: where the cut name ends must not follow the machine's font.
        settings.Set(L"Appearance.fontFamily",L"Arial");
        if(rtl) UiLocaleFixture::language=MAKELANGID(LANG_ARABIC,SUBLANG_ARABIC_SAUDI_ARABIA);
        else UiLocaleFixture::language=language.value;
        LoadSettings();
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,3);
        auto& s=live.state;
        s.rtlLayout=ShellUiIsRtl(s);
        s.textFormatsDirty=true; MakeTextFormats(s); UpdateMetrics(s); // Formats carry the direction.
        Check(s.rtlLayout==rtl,"PRECONDITION: the reading direction");
        MillerStripFixture::Strip(live);
        const int folder=MillerStripFixture::RowIn(s,0,cut ? lengthy.c_str() : L"alpha");
        const int file=MillerStripFixture::RowIn(s,0,L"zeta.txt");
        Check(folder>=0 && file>=0,"PRECONDITION: the items are not in column 0");
        OpenMillerFolder(s,0,folder);
        live.Settle("the folder did not list");
        { ColumnBinding bound(s,0,true); Select(s,file,true); }
        UpdateMillerPathCollapse(s);
        MillerStripFixture::Advance(s,1.5);
        FitMillerColumns(s);
        Check(s.millerPathRow==folder && MillerPathCollapse(s)==1.f,"PRECONDITION: the open folder's highlight did not shrink");
        D2D1_RECT_F row{};
        {
            ColumnBinding bound(s,0,true);
            row=LayoutRowVisual(s,folder,1.f).top>=0.f ? LayoutItem(s,LayoutRowVisual(s,folder,1.f)).cell : D2D1_RECT_F{};
        }
        const int width=int(s.miller.columns[0].width)-2; // Short of the divider.
        const float origin=MillerColumnOriginX(s,0);
        const int dpi=ViewDpi(s);
        // A pixel of column 0, counted from the row's trailing end.
        const auto pixel=[&](const ChevronInk::Frame& shot,int fromEnd,int y) {
            const int x=int(std::lround(origin))+(rtl ? 1+fromEnd : width-1-fromEnd);
            return shot.pixels.data()+(size_t(y)*shot.width+size_t(x))*4;
        };
        const auto green=[](const BYTE* p) { return p[1]>p[0]+60 && p[1]>p[2]+60; };
        // Without the highlight: the chevron's and the name's ink alone.
        s.millerPathRow=-1;
        const ChevronInk::Frame plain(s);
        s.millerPathRow=folder;
        const ChevronInk::Frame shot(s);
        const int top=int(row.top)+3, bottom=int(row.bottom)-3;
        const auto inked=[&](int fromEnd) {
            const BYTE* clear=pixel(plain,fromEnd,top);
            for(int y=top;y<bottom;++y) {
                const BYTE* p=pixel(plain,fromEnd,y);
                for(int c=0;c<4;++c) if(abs(int(p[c])-int(clear[c]))>24) return true;
            }
            return false;
        };
        int chevron=0; while(chevron<width && !inked(chevron)) ++chevron;
        int blank=0, name=chevron;
        int chevronEnd=chevron;
        // The chevron ends at the first gap of some pixels; the name follows it.
        for(;name<width;++name) {
            if(!inked(name)) { ++blank; continue; }
            if(blank>=Scale96(4,dpi)) break;
            blank=0; chevronEnd=name;
        }
        if(chevron>=width || name>=width) std::cout<<"INK chevron="<<chevron<<" name="<<name<<" width="<<width<<" row="<<row.top<<".."<<row.bottom<<" origin="<<origin<<" shot="<<shot.width<<std::endl;
        Check(chevron<width && name<width,"PRECONDITION: the chevron or the name did not draw");
        const int margin=Scale96(12,dpi);
        int reach=0;
        const int edge=top; // Above the name and the chevron.
        for(int i=0;i<width;++i) if(green(pixel(shot,i,edge))) reach=i+1;
        int height=0;
        for(int y=int(row.top)-4;y<int(row.bottom)+4;++y) if(y>=0 && green(pixel(shot,margin+Scale96(3,dpi),y))) ++height;
        // The whole square: as wide as tall, or the chevron with equal room on
        // both sides, from the side margin on.
        const int square=margin+std::max(height,chevron+chevronEnd+1-2*margin);
        std::cout<<"SQUARE reach="<<reach<<" square="<<square<<" height="<<height<<" chevron="<<chevron<<".."<<chevronEnd<<" name="<<name<<" width="<<width<<std::endl;
        Check(reach>chevronEnd,"the open folder's highlight does not cover its chevron");
        Check(name-reach>=Scale96(2,dpi),"the open folder's highlight reaches under its name");
        if(cut) Check(name<square,"PRECONDITION: the name was not in the square's way");
        else Check(abs(reach-square)<=Scale96(4,dpi),"a short name changed the open folder's square");
    }
    std::cout<<"PASS: a Miller column's open-folder square stays clear of the name\n";
}

// Each Miller column has its own divider at its end, drawn with it. The last
// column's (not draggable: it fills the view) shows only while its width
// animates: from the animation's first frame to its last, never when settled.
// The width animation is a real one: Left in the first column closes the
// columns after it, and that column widens to fill the view.
// Frames are the view's own Paint at the frozen clock, mid-animation.
static void TestMillerLastColumnDivider(const std::wstring& fixture) {
    using namespace ChevronInk;
    ThemeRegression::Fonts();
    OptionEffects::Settings settings;
    settings.Set(L"Columns.millerColumns",L"1");
    ThemeRegression::Load(settings,
        L"<theme><element name=\"DrawMillerColumnDivider\" border-width=\"2px\" border-color=\"#00c800\" border-opacity=\"100%\" /></theme>");
    const auto root=MillerStripFixture::Tree(fixture,L"miller-last-divider");
    AnimationClockFixture::Freeze clock;
    InlineLive::Live live(root,2);
    auto& s=live.state;
    ApplyTheme(live);
    MillerDividerFixture::Open(live);
    size_t last=s.miller.columns.size()-1;
    // Paints as it is now (Frame would finish the animation first).
    const auto dividerAtEnd=[&] {
        StopRowTransition(s);
        auto swap=std::move(s.swapChain);
        Paint(s);
        s.swapChain=std::move(swap);
        const auto size=s.backbuffer->GetPixelSize();
        ComPtr<ID2D1Bitmap1> cpu;
        const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,s.backbuffer->GetPixelFormat());
        Check(SUCCEEDED(s.target->CreateBitmap(size,nullptr,0,&props,&cpu)) && SUCCEEDED(cpu->CopyFromBitmap(nullptr,s.backbuffer.Get(),nullptr)),"readback");
        D2D1_MAPPED_RECT map{}; Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"map");
        std::vector<BYTE> pixels(size_t(size.width)*size.height*4);
        for(UINT32 y=0;y<size.height;++y) memcpy(pixels.data()+size_t(y)*size.width*4,map.bits+y*map.pitch,size.width*4);
        cpu->Unmap();
        const float edge=MillerDividerX(s,last), height=float(size.height);
        return Tinted(pixels,size.width,D2D1::RectF(edge-4.f,height*.5f,edge,height*.5f+40.f))>0;
    };
    Check(!dividerAtEnd(),"the settled last column shows a divider");
    // Left into column 0, then Left again: the columns after it close and
    // column 0, now the last, widens to fill the view.
    MillerArrow(s,false);
    MillerArrow(s,false);
    Check(s.miller.columns.size()==1,"PRECONDITION: Left in column 0 did not close the columns after it");
    last=0;
    const auto& motion=s.miller.columns[last].motion;
    Check(MillerColumnProgress(s,last)<1.f && std::fabs((motion.toEnd-motion.toStart)-(motion.fromEnd-motion.fromStart))>=.5f,
        "PRECONDITION: the last column's width is not animating");
    Check(dividerAtEnd(),"the last column's divider did not show on its width animation's first frame");
    MillerStripFixture::Advance(s,.5);
    Check(dividerAtEnd(),"the last column's divider did not stay during its width animation");
    MillerStripFixture::Advance(s,1.5);
    FitMillerColumns(s);
    Check(MillerColumnProgress(s,last)>=1.f,"PRECONDITION: the width animation did not end");
    Check(!dividerAtEnd(),"the last column's divider stayed after its width settled");
    std::cout<<"PASS: the last Miller column shows its divider only while its width animates\n";
}

// A Miller folder's column waits for its listing (item 13): choosing another
// folder in column 1 of a three-column strip keeps the strip's room (the old
// column 2 fades in place, column 1 keeps its divider) until the new folder
// lists; then its column enters with its rows. The listing is a real one on
// the tab's lane; its result is only applied when the view's queue runs.
static void TestMillerColumnWaitsForListing(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-column-waits");
    InlineLive::MakeFolder(JoinPath(root,L"alpha\\gamma"));
    InlineLive::MakeFile(JoinPath(root,L"alpha\\gamma\\g.txt"));
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerStripFixture::Strip(live);
        OpenMillerFolder(s,0,MillerStripFixture::RowIn(s,0,L"alpha"));
        live.Settle("alpha did not list");
        OpenMillerFolder(s,1,MillerStripFixture::RowIn(s,1,L"beta"));
        live.Settle("beta did not list");
        MillerStripFixture::Advance(s,1.5);
        FitMillerColumns(s);
        Check(s.miller.columns.size()==3,"PRECONDITION: beta did not open as column 2");
        const float strip=s.miller.stripWidth;
        const int gamma=MillerStripFixture::RowIn(s,1,L"gamma");
        Check(gamma>=0,"PRECONDITION: gamma is not in column 1");
        OpenMillerFolder(s,1,gamma);
        const auto* node=FindInlineTreeScope(s,s.miller.path.back());
        Check(node && !node->loaded,"PRECONDITION: gamma listed before the view's queue ran");
        Check(s.miller.columns.size()==2,"a folder still listing opened its column empty");
        Check(s.miller.heldEnd>0.f && s.miller.stripWidth>=strip-.5f,"the strip shrank while the next column was held");
        Check(MillerDividerAt(s,MillerDividerX(s,1))==1,"the column before the held one lost its divider");
        live.Settle("gamma did not list");
        Check(s.miller.columns.size()==3 && s.miller.heldEnd==0.f,"gamma's column did not open once it listed");
        Check(MillerStripFixture::RowIn(s,2,L"g.txt")>=0,"gamma's column opened without its rows");
    }
    std::cout<<"PASS: a Miller column waits for its folder's listing, keeping the strip's room\n";
}

// Another folder chosen in the column before a held one replaces that column
// along it (shared axis Y), as when its listing is immediate: the old column
// leaves along the column at once, the new one comes in along it once it
// lists, never across. A folder further down comes up from below, one
// further up from above. The strip's horizontal scroll stays where it is
// while the column is held (it does not ease back to the shorter columns
// and forward again).
namespace MillerHeldReplace {
struct Strip {
    std::wstring root;
    std::unique_ptr<InlineLive::Live> live;
    bool previous;
    AnimationClockFixture::Freeze clock;
    Strip(const std::wstring& fixture,const wchar_t* name) : previous(g_millerColumns.exchange(true)) {
        root=MillerStripFixture::Tree(fixture,name);
        for(const auto* folder:{L"alpha\\aleph",L"alpha\\gamma"}) {
            InlineLive::MakeFolder(JoinPath(root,folder));
            InlineLive::MakeFile(JoinPath(root,std::wstring(folder)+L"\\inside.txt"));
        }
        live=std::make_unique<InlineLive::Live>(root,2);
        auto& s=live->state;
        MillerStripFixture::Strip(*live);
        OpenMillerFolder(s,0,MillerStripFixture::RowIn(s,0,L"alpha"));
        live->Settle("alpha did not list");
        OpenMillerFolder(s,1,MillerStripFixture::RowIn(s,1,L"beta"));
        live->Settle("beta did not list");
        Settled();
        Check(s.miller.columns.size()==3,"PRECONDITION: beta did not open as column 2");
    }
    ~Strip() { live.reset(); g_millerColumns=previous; }
    void Settled() {
        MillerStripFixture::Advance(live->state,1.5);
        FitMillerColumns(live->state);
    }
    // Chooses `name` in column 1; its folder has not listed yet.
    void Choose(const wchar_t* name) {
        auto& s=live->state;
        const int row=MillerStripFixture::RowIn(s,1,name);
        Check(row>=0,"PRECONDITION: the folder is not in column 1");
        OpenMillerFolder(s,1,row);
        const auto* node=FindInlineTreeScope(s,s.miller.path.back());
        Check(node && !node->loaded && s.miller.columns.size()==2 && s.miller.heldEnd>0.f,
            "PRECONDITION: the chosen folder's column was not held for its listing");
    }
};
}
static void TestMillerHeldReplacementSharedAxis(const std::wstring& fixture) {
    MillerHeldReplace::Strip strip(fixture,L"miller-held-replace");
    auto& s=strip.live->state;
    const float slide=float(Scale96(SharedAxis::kSlideDistance96,ViewDpi(s)));
    // dir: +1 = the new folder is further down (its column comes up from below).
    const auto replace=[&](const wchar_t* name,int dir) {
        Regression::Scope scope(dir>0 ? "further down" : "further up");
        const std::wstring old=s.miller.columns[2].scope;
        strip.Choose(name);
        const auto gone=std::find_if(s.miller.leaving.begin(),s.miller.leaving.end(),[&](const auto& l) {return l.column.scope==old;});
        Check(gone!=s.miller.leaving.end(),"the replaced column did not leave");
        const auto& out=gone->column.motion;
        if(std::fabs(out.toOffsetY+dir*slide)>.5f || std::fabs(out.toStart-out.fromStart)>.5f)
            std::cout<<"CASE leaving dx="<<(out.toStart-out.fromStart)<<" dy="<<out.toOffsetY<<" slide="<<slide<<std::endl;
        Check(std::fabs(out.toStart-out.fromStart)<.5f && std::fabs(out.toEnd-out.fromEnd)<.5f,"the replaced column left across the strip");
        Check(std::fabs(out.toOffsetY+dir*slide)<.5f,"the replaced column did not leave along the column, away from the new folder");
        strip.live->Settle("the chosen folder did not list");
        Check(s.miller.columns.size()==3 && s.miller.heldEnd==0.f,"PRECONDITION: the chosen folder's column did not open");
        const auto& in=s.miller.columns[2].motion;
        const bool across=std::fabs(in.fromStart-in.toStart)>.5f || std::fabs(in.fromEnd-in.toEnd)>.5f;
        if(std::fabs(in.fromOffsetY-dir*slide)>.5f || across)
            std::cout<<"CASE entering across="<<across<<" fromStart="<<in.fromStart<<" toStart="<<in.toStart<<" dy="<<in.fromOffsetY<<std::endl;
        Check(!across,"the new column came in across the strip");
        Check(std::fabs(in.fromOffsetY-dir*slide)<.5f,"the new column did not come in along the column from the chosen folder's side");
        strip.Settled();
    };
    replace(L"gamma",1);
    replace(L"aleph",-1);
    std::cout<<"PASS: a held Miller column replaces the old one along the column, in the list's direction\n";
}
static void TestMillerHeldReplacementKeepsScroll(const std::wstring& fixture) {
    MillerHeldReplace::Strip strip(fixture,L"miller-held-scroll");
    auto& s=strip.live->state;
    RECT full{}; FullClientRect(s,&full);
    const float viewport=float(full.right-full.left);
    // Column 1 as wide as the view: the strip runs past it, scrolled to its end.
    s.miller.columns[1].userWidth=viewport;
    FitMillerColumns(s);
    const float limit=s.miller.stripWidth-viewport;
    Check(limit>1.f,"PRECONDITION: the strip is not wider than the view");
    SetHorizontalScroll(s,limit);
    Check(std::fabs(s.horizontalScroll-limit)<.5f,"PRECONDITION: the strip did not scroll to its end");
    strip.Choose(L"gamma");
    FitMillerColumns(s);
    if(std::fabs(s.horizontalTarget-limit)>.5f) std::cout<<"CASE target="<<s.horizontalTarget<<" scroll="<<s.horizontalScroll<<" limit="<<limit<<std::endl;
    Check(std::fabs(s.horizontalScroll-limit)<.5f && std::fabs(s.horizontalTarget-limit)<.5f,
        "the strip's scroll moved while the new column was held");
    strip.live->Settle("gamma did not list");
    FitMillerColumns(s);
    Check(std::fabs(s.horizontalTarget-limit)<.5f,"the strip's scroll moved when the held column came in");
    std::cout<<"PASS: a held Miller column keeps the strip's horizontal scroll\n";
}

// Explorer's selection queries answer for the focused Miller column even when
// they arrive while another column is bound (a Shell callback inside an
// operation on that column): with column 1 focused, the bridge answers while
// column 0 is bound; with column 0 focused, the native view answers while
// column 1 is bound (audit 1.1.40 #4).
static void TestMillerSelectionQueryAnswersFocusedColumn(const std::wstring& fixture) {
    const auto root=MillerStripFixture::Tree(fixture,L"miller-selection-query");
    {
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        InlineLive::Live live(root,2);
        auto& s=live.state;
        MillerDividerFixture::Open(live);
        BindNativeViewInput(s.nativeHwnd,s.hwnd);
        struct Unbind { HWND native,overlay; ~Unbind() { UnbindNativeViewInput(native,overlay); } } unbind{s.nativeHwnd,s.hwnd};
        Check(s.miller.focus==1,"PRECONDITION: Right did not move the keyboard to column 1");
        {
            ColumnBinding bound(s,1,true);
            Check(s.selected>=0,"PRECONDITION: column 1 has no selection");
        }
        Check(InlineSelectionViewOwner(s.folderView.Get(),nullptr)==&s,"PRECONDITION: the bridge does not answer for column 1");
        {
            ColumnBinding bound(s,0,true);
            Check(InlineSelectionViewOwner(s.folderView.Get(),nullptr)==&s,
                "a selection query inside column 0's binding answered for column 0, not the focused column 1");
        }
        MillerArrow(s,false);
        Check(s.miller.focus==0,"PRECONDITION: Left did not move the keyboard to column 0");
        Check(InlineSelectionViewOwner(s.folderView.Get(),nullptr)==nullptr,"PRECONDITION: the bridge answers for column 0");
        {
            ColumnBinding bound(s,1,true);
            Check(InlineSelectionViewOwner(s.folderView.Get(),nullptr)==nullptr,
                "a selection query inside column 1's binding answered for column 1, not the focused column 0");
        }
    }
    std::cout<<"PASS: selection queries answer for the focused Miller column whatever column is bound\n";
}
