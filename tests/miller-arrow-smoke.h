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

// Right on a folder enters its column before the listing arrives (no row to
// select yet). Once listed, Right again selects the column's first row and,
// a folder, opens it as the next column (item 16).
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
        Check(s.miller.columns.size()==2 && s.miller.focus==1,"PRECONDITION: Right did not enter alpha's column");
        {
            ColumnBinding bound(s,1,true);
            Check(s.total==0 && s.selected<0,"PRECONDITION: alpha's column was listed before Right entered it");
        }
        live.Settle("alpha did not list");
        Check(MillerStripFixture::RowIn(s,1,L"beta")>=0,"PRECONDITION: alpha's column did not list");
        MillerArrow(s,true);
        live.Settle("beta did not list");
        int selected=-1; std::wstring name;
        {
            ColumnBinding bound(s,1,true);
            selected=s.selected;
            if(selected>=0) name=s.entries[size_t(selected)].name;
        }
        Check(selected>=0,"Right in a column entered before its listing selected nothing");
        Check(name==L"beta" && s.miller.columns.size()==3,"Right did not open the first row's folder as the next column");
    }
    std::cout<<"PASS: Right in a column entered before its listing selects its first row\n";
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
        Check(s.itemTip.item==path && s.itemTip.name==L"x.txt","a file in a later Miller column shows no tooltip");
        Check(IsWindow(s.itemTip.hwnd) && IsWindowVisible(s.itemTip.hwnd),"the tooltip window is not shown");
        HideItemTip(s);
    }
    std::cout<<"PASS: a file in a later Miller column shows its tooltip\n";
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
