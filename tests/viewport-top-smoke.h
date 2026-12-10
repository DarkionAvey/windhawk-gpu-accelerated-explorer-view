// The top of a scrollable view, against a real ExplorerBrowser and the Shell's
// own change report.

// At scroll 0, an item made outside the view that sorts above the first row
// shows as the new first row: the view stays at its top (PR #67).
static void TestNewItemAtTopShows(const std::wstring& fixture) {
    const auto folder=JoinPath(fixture,L"top-insert");
    InlineLive::MakeFolder(folder);
    constexpr int kItems=80;
    for(int i=0;i<kItems;++i) {
        wchar_t name[32]{}; swprintf_s(name,L"m%02d.txt",i);
        InlineLive::MakeFile(JoinPath(folder,name));
    }
    {
        InlineLive::Live live(folder,kItems);
        auto& s=live.state;
        live.Settle("the folder did not list");
        Check(MaxScrollPx(s)>s.rowPx,"PRECONDITION: the view does not scroll");
        Check(s.scrollNow==0.f && live.Row(L"m00.txt")==0,"PRECONDITION: the view is not at its top");
        const auto made=JoinPath(folder,L"a.txt");
        InlineLive::MakeFile(made);
        const auto identity=LongPath::Identity(made);
        LongPath::Report(live,SHCNE_CREATE,identity.get());
        live.Settled([&] {return live.Row(L"a.txt")>=0;},"the new item did not show");
        Check(live.Row(L"a.txt")==0,"PRECONDITION: the new item does not sort first");
        Check(s.scrollNow==0.f,"a new first item at the top of the view was scrolled out of sight");
    }
    std::cout<<"PASS: at the top of the view, a new first item shows\n";
}
