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
