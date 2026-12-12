// Switching between Details (expandable folders) and Miller columns, the
// columns' scrollbar room and their dividers. Private fixture folders listed
// by genuine ExplorerBrowsers; switches go through ApplyViewLayout as a
// Shell view mode change does.
namespace MillerSwitch {
using namespace InlineLive;
// root (MakeTree) whose gamma lists enough files that its column scrolls and
// gamma\c.txt sits far below the first screen.
inline std::wstring MakeDeepTree(const std::wstring& fixture,const wchar_t* name) {
    const auto root=MakeTree(fixture,name);
    const auto gamma=JoinPath(root,L"gamma");
    wchar_t leaf[32];
    for(int i=0;i<300;++i) { swprintf_s(leaf,L"b%03d.txt",i); MakeFile(JoinPath(gamma,leaf)); }
    return root;
}
inline void PresentDetails(Live& live) {
    auto& s=live.state;
    ApplyViewLayout(s,{FVM_DETAILS,16},false,true);
    live.Settle("Details did not settle after the switch");
    FinishColumnTransition(s); StopRowTransition(s);
    Check(!MillerLayout(s),"PRECONDITION: Details still presents Miller columns");
}
inline bool RowInView(ViewState& s,int row) {
    const float top=DocumentRowTop(s,row);
    return top>=s.scrollNow-.5f && top+s.rowPx<=s.scrollNow+float(ViewHeight(s))+.5f;
}
inline int SelectedRow(ViewState& s) {
    return s.selected>=0 && size_t(s.selected)<s.selectedFlags.size() && s.selectedFlags[size_t(s.selected)] ? s.selected : -1;
}
} // namespace MillerSwitch

// Leaving Miller columns, Details opens the worked-in column's path as
// expanded folders and selects and reveals the item selected there.
static void TestMillerSwitchReturnAnchor(const std::wstring& fixture) {
    using namespace MillerSwitch;
    MillerParity::MillerOn miller;
    const auto root=MakeDeepTree(fixture,L"miller-return");
    Live live(root,ListedCount(root));
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    MillerParity::PresentList(live);
    const int gamma=MillerParity::Row(s,0,L"gamma");
    Check(gamma>=0,"PRECONDITION: gamma is not listed");
    OpenMillerFolder(s,0,gamma);
    live.Settle("gamma's column did not list");
    Check(s.miller.columns.size()==2,"PRECONDITION: gamma did not open as a column");
    ActivateMillerColumn(s,1);
    {
        const int file=MillerParity::Row(s,1,L"c.txt");
        Check(file>=0,"PRECONDITION: c.txt is not listed in gamma's column");
        ColumnBinding bound(s,1,true);
        Select(s,file,false);
    }
    PresentDetails(live);
    const int row=SelectedRow(s);
    Check(row>=0,"Details lost the item selected in the column");
    Check(!_wcsicmp(s.entries[size_t(row)].path.c_str(),JoinPath(JoinPath(root,L"gamma"),L"c.txt").c_str()),
        "Details selected another item than the column's selection");
    Check(FindInlineTreeNode(s,JoinPath(root,L"gamma")),"Details did not keep the column's folder expanded");
    Check(RowInView(s,row),"Details did not scroll to the column's selection");
    std::cout<<"PASS: leaving Miller columns selects and reveals the column's selection in Details\n";
}

// Entering Miller columns, an item selected inside an expanded folder moves
// to its folder's column, which takes focus, scrolls it into view and opens
// the path; switching back and forth keeps the path's columns.
static void TestMillerSwitchSelectionToColumn(const std::wstring& fixture) {
    using namespace MillerSwitch;
    MillerParity::MillerOn miller;
    const auto root=MakeDeepTree(fixture,L"miller-enter");
    Live live(root,ListedCount(root));
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    live.Open(L"gamma");
    live.SelectOnly({L"gamma\\c.txt"});
    live.Settle("selection");
    MillerParity::PresentList(live);
    live.Settle("Miller columns did not settle after the switch");
    Check(s.miller.columns.size()==2,"the selection's folder did not open as a column");
    Check(s.miller.focus==1,"the selection's column did not take focus");
    {
        ColumnBinding bound(s,1,true);
        const int row=SelectedRow(s);
        Check(row>=0 && !_wcsicmp(PathFindFileNameW(s.entries[size_t(row)].path.c_str()),L"c.txt"),
            "the column did not select the item selected in Details");
        Check(RowInView(s,row),"the column did not scroll to its selection");
    }
    PresentDetails(live);
    MillerParity::PresentList(live);
    live.Settle("Miller columns did not settle after the round trip");
    Check(s.miller.columns.size()==2,"a Details round trip lost a column of the path");
    std::cout<<"PASS: entering Miller columns moves the selection to its column and a round trip keeps the path\n";
}

// A column reserves room for its bar only while it scrolls (Finder). The
// rows end one edge margin before the bar's track, never closer than the
// bar's own inset from the column edge. Expected from DPI arithmetic of the
// documented metrics (3 px inset, 12 px track at 96 DPI).
static void TestMillerBarRoom(const std::wstring& fixture) {
    using namespace InlineDirs;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerParity::MillerOn miller;
    struct Margin {
        int previous=g_edgeMargin96.load();
        ~Margin() { g_edgeMargin96=previous; }
    } restore;
    const auto root=JoinPath(fixture,L"miller-bar");
    MakeFolder(root);
    MakeFolder(JoinPath(root,L"many"));
    MakeFile(JoinPath(root,L"one.txt"));
    wchar_t leaf[32];
    for(int i=0;i<200;++i) { swprintf_s(leaf,L"f%03d.txt",i); MakeFile(JoinPath(JoinPath(root,L"many"),leaf)); }
    for(int dpi:{96,144}) for(int margin:{0,1,8}) {
        Regression::Scope scope("dpi="+std::to_string(dpi)+" margin="+std::to_string(margin));
        g_edgeMargin96=margin;
        Tab tab(root,dpi,false);
        auto& s=tab.state;
        ApplyViewLayout(s,{FVM_LIST,16},false,true);
        FinishColumnTransition(s); StopRowTransition(s);
        Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
        int row=-1;
        { ColumnBinding bound(s,0,true); row=tab.Row(L"many"); }
        Check(row>=0,"PRECONDITION: the folder is not listed");
        AnimationClockFixture::Freeze clock;
        OpenMillerFolder(s,0,row);
        tab.Settle();
        FitMillerColumns(s);
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        {
            ColumnBinding bound(s,1,true);
            Check(HasVerticalScrollbar(s),"PRECONDITION: the long column does not scroll");
            Check(MillerColumnProgress(s,1)<1.f,"PRECONDITION: the column finished entering");
            Check(MillerBarRoom(s)==1.f,"a column still entering eased its bar room against its entrance");
        }
        AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
        {
            // A settled column that starts scrolling makes its room on the UI curve.
            ColumnBinding bound(s,1,true);
            s.millerBarRoomFrom=s.millerBarRoomTo=0.f; s.millerBarRoomStarted={};
            UpdateMillerBarRoom(s);
            Check(MillerBarRoom(s)<1.f,"a settled column's bar room did not ease in");
        }
        AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
        FitMillerColumns(s);
        const float inset=float(MulDiv(3,dpi,96)), track=float(MulDiv(12,dpi,96)), edge=float(MulDiv(margin,dpi,96));
        {
            ColumnBinding bound(s,0,true);
            RECT client{}; ViewClientRect(s,&client);
            Check(!HasVerticalScrollbar(s),"PRECONDITION: the short column scrolls");
            Check(Near(ListEndX(s),float(client.right)-edge),"a column without a bar still reserves room for it");
        }
        {
            ColumnBinding bound(s,1,true);
            RECT client{}; ViewClientRect(s,&client);
            const float trackLeft=float(client.right)-inset-track;
            Check(Near(trackLeft-ListEndX(s),std::max(edge,inset)),
                "the rows' gap to the bar differs from the edge margin (or falls under the bar's inset)");
        }
    }
    std::cout<<"PASS: Miller columns reserve bar room only while they scroll, eased, with an even gap to the bar\n";
}

// Right enters the column already open after the focused one even when the
// caret rests on a file there; with no column open after it, it stays put.
static void TestMillerArrowFromFile(const std::wstring& fixture) {
    using namespace InlineDirs;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerParity::MillerOn miller;
    const auto root=JoinPath(fixture,L"miller-arrow");
    MakeFolder(root);
    MakeFolder(JoinPath(root,L"sub"));
    MakeFile(JoinPath(JoinPath(root,L"sub"),L"inner.txt"));
    MakeFolder(JoinPath(JoinPath(root,L"sub"),L"deeper"));
    MakeFile(JoinPath(JoinPath(JoinPath(root,L"sub"),L"deeper"),L"leaf.txt"));
    MakeFile(JoinPath(root,L"one.txt"));
    Tab tab(root,96,false);
    auto& s=tab.state;
    ApplyViewLayout(s,{FVM_LIST,16},false,true);
    FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
    int sub=-1,file=-1;
    { ColumnBinding bound(s,0,true); sub=tab.Row(L"sub"); file=tab.Row(L"one.txt"); }
    Check(sub>=0 && file>=0,"PRECONDITION: the fixture rows are not listed");
    const auto right=[&] { OverlayProc(s.hwnd,WM_KEYDOWN,s.rtlLayout ? VK_LEFT : VK_RIGHT,0); };
    const auto caretOnFile=[&] {
        ActivateMillerColumn(s,0);
        ColumnBinding bound(s,0,true);
        Select(s,file,true);
    };
    OpenMillerFolder(s,0,sub);
    tab.Settle();
    const size_t open=s.miller.columns.size();
    Check(open==2,"PRECONDITION: the folder did not open its column");
    caretOnFile();
    right();
    // Its caret lands on its first row (Finder); a folder there opens next.
    Check(s.miller.focus==1 && s.miller.columns.size()>=open,
        "Right from a file did not enter the column already open after it");
    {
        ColumnBinding bound(s,1,true);
        Check(s.selected>=0 && s.selected<s.total && ModelSelected(s,s.selected),
            "the entered column has no caret on its own row");
    }
    OpenMillerFolder(s,0,-1);
    caretOnFile();
    right();
    Check(s.miller.focus==0 && s.miller.columns.size()==1,
        "Right from a file opened or entered a column that was not open");
    // The same from a later column: a file in column 1 enters column 2.
    OpenMillerFolder(s,0,sub);
    tab.Settle();
    int deeper=-1,inner=-1;
    { ColumnBinding bound(s,1,true); deeper=tab.Row(L"deeper"); inner=tab.Row(L"inner.txt"); }
    Check(deeper>=0 && inner>=0,"PRECONDITION: column 1 does not list its rows");
    OpenMillerFolder(s,1,deeper);
    tab.Settle();
    Check(s.miller.columns.size()==3,"PRECONDITION: the later folder did not open its column");
    ActivateMillerColumn(s,1);
    { ColumnBinding bound(s,1,true); Select(s,inner,true); }
    right();
    Check(s.miller.focus==2 && s.miller.columns.size()==3,
        "Right from a file in a later column did not enter the column open after it");
    {
        ColumnBinding bound(s,2,true);
        Check(s.selected>=0 && s.selected<s.total && s.entries[size_t(s.selected)].name==L"leaf.txt",
            "the entered later column has no caret on its own row");
    }
    std::cout<<"PASS: Right enters the open next column from a file and stays put without one\n";
}

// DrawMillerColumnDivider draws a dedicated, themable line at each column's
// trailing edge, and nothing for border-width 0.
static void TestMillerColumnDivider(const std::wstring& fixture) {
    using namespace ChevronInk;
    ThemeRegression::Fonts();
    for(bool shown:{true,false}) {
        Regression::Scope scope(shown ? "divider shown" : "divider width 0");
        OptionEffects::Settings settings;
        settings.Set(L"Columns.millerColumns",L"1");
        ThemeRegression::Load(settings,shown ?
            L"<theme><element name=\"DrawMillerColumnDivider\" border-width=\"2px\" border-color=\"#00c800\" border-opacity=\"100%\" /></theme>" :
            L"<theme><element name=\"DrawMillerColumnDivider\" border-width=\"0px\" border-color=\"#00c800\" border-opacity=\"100%\" /></theme>");
        const auto root=MakeTree(fixture,shown ? L"miller-divider" : L"miller-divider-off");
        Live live(root,ListedCount(root));
        auto& s=live.state;
        FocusFixture::Session focus(live.host.frame,s.hwnd);
        ApplyTheme(live);
        MillerParity::PresentList(live);
        const int gamma=MillerParity::Row(s,0,L"gamma");
        Check(gamma>=0,"PRECONDITION: gamma is not listed");
        OpenMillerFolder(s,0,gamma);
        live.Settle("gamma's column did not list");
        // A later column's own divider too (column 1 to column 2).
        const int inner=MillerParity::Row(s,1,L"inner");
        Check(inner>=0,"PRECONDITION: inner is not listed in column 1");
        OpenMillerFolder(s,1,inner);
        live.Settle("inner's column did not list");
        Check(s.miller.columns.size()==3,"PRECONDITION: inner did not open its column");
        AnimationClockFixture::Freeze clock;
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
        FitMillerColumns(s);
        Frame shot(s);
        const float height=float(shot.pixels.size()/4/shot.width);
        for(size_t next:{size_t(1),size_t(2)}) {
            const float edge=MillerColumnOriginX(s,next);
            const int tinted=Tinted(shot.pixels,shot.width,D2D1::RectF(edge-4.f,height*.5f,edge+4.f,height*.5f+40.f));
            Check(shown ? tinted>0 : tinted==0,shown ? "the themed divider did not draw at the column edge" :
                "a zero-width divider still drew");
        }
    }
    std::cout<<"PASS: the Miller column divider follows its own theme element and skips at zero width\n";
}

// Navigating elsewhere (the navigation pane, the address bar) takes the
// columns opened from the folder left with it: only the new folder's first
// column stays. From This PC, leaving marks the view unloaded before the
// navigation resets it, so the departure's own regraft does not rebuild the
// strip; the destination opens in List as Explorer keeps it, so no layout
// change drops the strip either. Only the navigation itself can.
static void TestMillerNavigationDropsColumns(const std::wstring& fixture) {
    using namespace InlineLive;
    OptionEffects::Settings settings;
    settings.Set(L"Columns.millerColumns",L"1");
    const auto root=MakeTree(fixture,L"miller-navigate-from"), away=MakeTree(fixture,L"miller-navigate-to");
    wchar_t longPath[MAX_PATH*2]{};
    Check(GetLongPathNameW(root.c_str(),longPath,ARRAYSIZE(longPath))>0,"PRECONDITION: the fixture's long path");
    const std::wstring folder=longPath;
    // This PC's own Shell ID (FOLDERID_ComputerFolder), not a fixed string.
    PIDLIST_ABSOLUTE computer=nullptr;
    Check(SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder,0,nullptr,&computer)) && computer,"PRECONDITION: This PC");
    OwnedPidl computerId(computer);
    PWSTR parsing=nullptr;
    Check(SUCCEEDED(SHGetNameFromIDList(computer,SIGDN_DESKTOPABSOLUTEPARSING,&parsing)) && parsing,"PRECONDITION: This PC's parsing name");
    const std::wstring thisPc=parsing; CoTaskMemFree(parsing);
    Live live(thisPc,-1);
    auto& s=live.state;
    Check(s.thisPcGpu,"PRECONDITION: This PC did not open as This PC");
    // List through Explorer's own view: the Shell view's mode, then the mod's
    // native mode sync, as a view-mode change reaches it.
    FOLDERSETTINGS list{FVM_LIST,FWF_NOBROWSERVIEWSTATE};
    const auto takeList=[&](const char* what) {
        Check(SUCCEEDED(live.host.browser->SetFolderSettings(&list)) && s.folderView &&
            SUCCEEDED(s.folderView->SetCurrentViewMode(FVM_LIST)),what);
        RefreshNativeViewMode(s,true); ApplyNativePresentation(s); FinishColumnTransition(s); StopRowTransition(s);
    };
    takeList("PRECONDITION: This PC's view takes List");
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns in This PC");
    const auto rowIn=[&](size_t column,const std::wstring& path) {
        ColumnBinding bound(s,column,true);
        for(int i=0;i<s.total && size_t(i)<s.entries.size();++i)
            if(!_wcsicmp(s.entries[size_t(i)].path.c_str(),path.c_str())) return i;
        return -1;
    };
    // The fixture's drive, then the first folder on the way to the fixture.
    const std::wstring drive=folder.substr(0,3); // The drive root.
    const size_t slash=folder.find(L'\\',3);
    const std::wstring onTheWay=folder.substr(0,slash==std::wstring::npos ? folder.size() : slash);
    int row=rowIn(0,drive);
    Check(row>=0,"PRECONDITION: the fixture's drive is not listed in This PC");
    OpenMillerFolder(s,0,row); live.Settle("the drive's column did not list");
    row=rowIn(1,onTheWay);
    Check(row>=0,"PRECONDITION: the first folder on the way to the fixture is not listed");
    OpenMillerFolder(s,1,row); live.Settle("the folder's column did not list");
    Check(s.miller.columns.size()==3 && s.miller.path.size()==2,"PRECONDITION: three columns are not open");
    live.host.Navigate(away,ListedCount(away));
    takeList("PRECONDITION: the destination's view takes List");
    live.Settle("the destination did not settle");
    Check(!s.thisPcGpu && MillerLayout(s),"PRECONDITION: the destination did not open in List");
    Check(s.miller.path.empty() && s.miller.columns.size()==1 && s.millerPanes.size()==1 && s.miller.columns[0].scope.empty(),
        "the columns opened in This PC stayed open after navigating elsewhere");
    std::cout<<"PASS: navigating from This PC in List closes the columns opened there\n";
}

// A selection keeps its fill when its view loses focus, drawn weaker than the
// focused fill and in the same hue (Explorer's inactive selection).
static void TestUnfocusedSelectionFill(const std::wstring& fixture) {
    using namespace ChevronInk;
    ThemeRegression::Fonts();
    const auto root=MakeTree(fixture,L"unfocused-selection");
    Live live(root,ListedCount(root));
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    const int row=live.Row(L"gamma"), other=live.Row(L"alpha");
    Check(row>=0 && other>=0,"PRECONDITION: the folders are not listed");
    SelectWithModifiers(s,row,false,false);
    live.Settle("selection");
    // A pixel in the row's fill past its text, against the same pixel of an
    // unselected row.
    const auto sample=[&](const Frame& f,int index) {
        const auto visual=LayoutRowVisual(s,index,1.f);
        const auto item=LayoutItem(s,visual);
        const LONG x=LONG(item.text.right)+6, y=LONG(visual.top+visual.height*.5f);
        const BYTE* p=f.pixels.data()+(size_t(y)*f.width+size_t(x))*4;
        return std::array<int,3>{p[2],p[1],p[0]};
    };
    const auto distance=[](std::array<int,3> a,std::array<int,3> b) {
        return std::abs(a[0]-b[0])+std::abs(a[1]-b[1])+std::abs(a[2]-b[2]);
    };
    Frame focused(s);
    const auto background=sample(focused,other), active=sample(focused,row);
    // Another application takes the foreground and the keyboard focus.
    struct Other { HWND h=CreateWindowExW(0,L"STATIC",L"",WS_POPUP,0,0,1,1,nullptr,nullptr,nullptr,nullptr); ~Other() { DestroyWindow(h); } } away;
    Check(away.h,"PRECONDITION: another window");
    FocusFixture::Set(away.h); FocusFixture::foreground=away.h;
    StopKeyboardSelectionAnimation(s);
    AnimationClockFixture::Freeze clock;
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
    Frame unfocused(s);
    const auto inactive=sample(unfocused,row);
    const int strong=distance(active,background), weak=distance(inactive,background);
    std::cout<<"PROFILE selection distance focused="<<strong<<" unfocused="<<weak<<" scale="<<g_inactiveSelectionScale.load()<<"\n";
    Check(strong>0,"PRECONDITION: the focused selection drew no fill");
    Check(weak>0,"the unfocused selection lost its fill");
    // The theme itself says whether Explorer draws an unfocused selection
    // weaker: its own list item states, where this process can open them.
    HTHEME theme=OpenThemeData(nullptr,L"Explorer::ItemsView");
    const bool themed=theme && IsThemePartDefined(theme,LVP_LISTITEM,LISS_SELECTEDNOTFOCUS);
    if(theme) CloseThemeData(theme);
    if(themed) Check(weak<strong,"the unfocused selection is not weaker than the focused one");
    else Check(weak==strong,"without list item theme states the unfocused selection is not kept at full strength");
    // Same hue: the dominant channel of the change from the background.
    const auto dominant=[&](std::array<int,3> c) {
        int best=0;
        for(int i=1;i<3;++i) if(std::abs(c[i]-background[i])>std::abs(c[best]-background[best])) best=i;
        return best;
    };
    Check(dominant(active)==dominant(inactive),"the unfocused selection changed hue");
    std::cout<<"PASS: an unfocused selection keeps its fill, in the same hue, at the theme's inactive strength\n";
}

// Fitting This PC's Miller column to its content keeps the drives' storage
// bars: the fit leaves room for the narrowest bar it draws. A column dragged
// narrower than that still hides them (the bars have no minimum of their own).
// Whether the shared width shows them depends on the drives' names; the fit
// shows them either way.
static void TestMillerFitKeepsStorageBars(const std::wstring& fixture) {
    using namespace InlineLive;
    OptionEffects::Settings settings;
    settings.Set(L"Columns.millerColumns",L"1");
    const auto root=MakeTree(fixture,L"miller-fit-drives");
    wchar_t longPath[MAX_PATH*2]{};
    Check(GetLongPathNameW(root.c_str(),longPath,ARRAYSIZE(longPath))>0,"PRECONDITION: the fixture's long path");
    const std::wstring drive=std::wstring(longPath).substr(0,3);
    // This PC's own Shell ID (FOLDERID_ComputerFolder), not a fixed string.
    PIDLIST_ABSOLUTE computer=nullptr;
    Check(SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder,0,nullptr,&computer)) && computer,"PRECONDITION: This PC");
    OwnedPidl computerId(computer);
    PWSTR parsing=nullptr;
    Check(SUCCEEDED(SHGetNameFromIDList(computer,SIGDN_DESKTOPABSOLUTEPARSING,&parsing)) && parsing,"PRECONDITION: This PC's parsing name");
    const std::wstring thisPc=parsing; CoTaskMemFree(parsing);
    Live live(thisPc,-1);
    auto& s=live.state;
    Check(s.thisPcGpu,"PRECONDITION: This PC did not open as This PC");
    FOLDERSETTINGS list{FVM_LIST,FWF_NOBROWSERVIEWSTATE};
    Check(SUCCEEDED(live.host.browser->SetFolderSettings(&list)) && s.folderView &&
        SUCCEEDED(s.folderView->SetCurrentViewMode(FVM_LIST)),"PRECONDITION: This PC's view takes List");
    RefreshNativeViewMode(s,true); ApplyNativePresentation(s); FinishColumnTransition(s); StopRowTransition(s);
    live.Settle("This PC did not settle in List");
    // The drives' sizes have arrived (Settle); the next frame merges them into
    // the rows. That frame's own merge, as it runs before painting:
    Check(s.loaded && s.nativeRowsComplete && !s.nativeRowsPending,"PRECONDITION: This PC's rows are not complete");
    if(s.thisPcRowsDirty) RefreshThisPcRows(s,false);
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns in This PC");
    int row=-1;
    {
        ColumnBinding bound(s,0,true);
        for(int i=0;i<s.total && size_t(i)<s.entries.size();++i)
            if(!_wcsicmp(s.entries[size_t(i)].path.c_str(),drive.c_str())) row=i;
    }
    Check(row>=0,"PRECONDITION: the fixture's drive is not listed in This PC");
    // The drive opens as column 1, so column 0 is not the last (which fills the view).
    OpenMillerFolder(s,0,row); live.Settle("the drive's column did not list");
    Check(s.miller.columns.size()==2,"PRECONDITION: the drive did not open as a column");
    AnimationClockFixture::Freeze clock;
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    const auto settle=[&] { AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10; FitMillerColumns(s); };
    settle();
    const auto barShown=[&] {
        ColumnBinding bound(s,0,true);
        return LayoutDriveBar(s,row,LayoutItem(s,LayoutRowVisual(s,row,1.f))).visible;
    };
    FitMillerColumnToContent(s,0);
    settle();
    Check(s.miller.columns[0].userWidth>0.f,"PRECONDITION: the fit did not size the column");
    Check(barShown(),"fitting This PC's column to its content hid the storage bars");
    const float fitted=s.miller.columns[0].width;
    // Narrowed by hand as far as it goes: the bars give way, the names stay.
    s.miller.columns[0].userWidth=1.f;
    FitMillerColumns(s);
    settle();
    Check(s.miller.columns[0].width<fitted,"PRECONDITION: the column did not narrow");
    Check(!barShown(),"a narrowed column kept its storage bars (they have a minimum of their own)");
    std::cout<<"PASS: fitting This PC's Miller column keeps the storage bars; narrowing it further hides them\n";
}
