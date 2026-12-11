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
