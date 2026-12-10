// Details column dividers against a real ExplorerBrowser, with the mouse
// messages the view receives (press, release, double-click, release).
namespace DividerFit {
// The live view with Name, Size and Type, values loaded, every column wide.
inline void Columns(InlineLive::Live& live) {
    auto& s=live.state;
    live.Settle("the folder did not list");
    const auto add=[&](const PROPERTYKEY& key,const wchar_t* title) {
        for(const auto& c : s.columns) if(SameKey(c.key,key)) return;
        ExplorerColumn column; column.key=key; column.title=title; s.columns.push_back(column);
    };
    if(std::none_of(s.columns.begin(),s.columns.end(),[](const ExplorerColumn& c) {return ClassifySort(c.key)==SortKind::Name;})) {
        ExplorerColumn column; column.key=PKEY_ItemNameDisplay; column.title=L"Name"; s.columns.insert(s.columns.begin(),column);
    }
    add(PKEY_Size,L"Size"); add(PKEY_ItemTypeText,L"Type");
    for(auto& column : s.columns) column.width=Scale96(250,ViewDpi(s));
    ++s.columnEpoch; InvalidateDetailJobs(s);
    UpdateColumns(s); FinishColumnTransition(s);
    QueueVisibleDetails(s);
    // Values arrive paced by frames; done when every visible row has them.
    const auto loaded=[&] {
        for(int r : VisibleItemRows(s,0.f)) if(!s.entries[size_t(r)].detailsReady || s.entries[size_t(r)].type.empty()) return false;
        return true;
    };
    Check(Eventually([&] {live.Pump(); ReceiveDirectoryResults(s); AdvanceAnimationFrame(s,true); QueueVisibleDetails(s); return loaded();},30000),
        "PRECONDITION: the visible rows' values did not load");
    FinishColumnTransition(s);
}
// Press, release, double-click, release on the divider after `column`.
inline void DoubleClick(ViewState& s,size_t column) {
    const POINT at{LogicalX(s,LONG(ListStartX(s)+s.columns[column].end-s.horizontalScroll)),LONG(ColumnHeaderHeight(s)/2)};
    Check(DividerAt(s,at.x,at.y)==int(column),"PRECONDITION: the point is not on the divider");
    const LPARAM point=MAKELPARAM(at.x,at.y);
    OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,point);
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,point);
    OverlayProc(s.hwnd,WM_LBUTTONDBLCLK,MK_LBUTTON,point);
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,point);
    FinishColumnTransition(s);
}
// DirectWrite's width of a text in a format (independent of the mod's fit).
inline float Measure(IDWriteTextFormat* format,const std::wstring& text) {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    Check(format && SUCCEEDED(g_writeFactory->CreateTextLayout(text.c_str(),UINT32(text.size()),format,
        100000.f,1000.f,&layout)),"PRECONDITION: text layout");
    DWRITE_TEXT_METRICS metrics{};
    Check(SUCCEEDED(layout->GetMetrics(&metrics)),"PRECONDITION: text metrics");
    return metrics.widthIncludingTrailingWhitespace;
}
} // namespace DividerFit

// A double-click on a divider fits only the column left of it, as Explorer's
// own header does: that column shows its caption and visible values whole;
// every other column keeps its width.
static void TestDividerDoubleClickFitsOneColumn(const std::wstring& fixture) {
    const auto folder=JoinPath(fixture,L"divider-fit");
    InlineLive::MakeFolder(folder);
    for(const wchar_t* name : {L"a.txt",L"a much longer file name for the fit.txt",L"c.txt"})
        InlineLive::MakeFile(JoinPath(folder,name));
    {
        InlineLive::Live live(folder,3);
        auto& s=live.state;
        DividerFit::Columns(live);
        size_t fitted=s.columns.size();
        for(size_t i=0;i<s.columns.size();++i) if(SameKey(s.columns[i].key,PKEY_ItemTypeText)) fitted=i;
        Check(fitted<s.columns.size() && fitted+1<s.columns.size()+1,"PRECONDITION: no Type column");
        // The divider after the last column is not draggable while it fills the view.
        if(fitted+1==s.columns.size()) std::swap(s.columns[fitted],s.columns[fitted-1]), --fitted, UpdateColumns(s);
        std::vector<int> before;
        for(const auto& column : s.columns) before.push_back(column.width);
        DividerFit::DoubleClick(s,fitted);
        for(size_t i=0;i<s.columns.size();++i)
            if(i!=fitted) Check(s.columns[i].width==before[i],"a divider double-click changed another column's width");
        const auto& column=s.columns[fitted];
        float widest=DividerFit::Measure(s.headerFormat.Get(),column.title);
        for(const auto& e : s.entries)
            if(const auto* cell=ColumnCellText(e,column.key,s.columnEpoch,s.propertyEpoch); cell && !cell->empty())
                widest=std::max(widest,DividerFit::Measure(s.textFormat.Get(),*cell));
        Check(widest>DividerFit::Measure(s.headerFormat.Get(),column.title),"PRECONDITION: the Type values did not load");
        Check(column.width<before[fitted],"a divider double-click did not fit the column to its content");
        Check(float(column.width)>=widest,"a divider double-click cut the column's caption or values");
        Check(column.userSized,"a divider double-click width is not kept as the user's width");
    }
    std::cout<<"PASS: a divider double-click fits only the column left of it\n";
}

// Names not on screen count too, by a quick estimate: a long name far below
// the visible rows widens Name past its on-screen names.
static void TestDividerDoubleClickCountsHiddenNames(const std::wstring& fixture) {
    const auto folder=JoinPath(fixture,L"divider-hidden");
    InlineLive::MakeFolder(folder);
    for(int i=0;i<80;++i) {
        wchar_t name[32]{}; swprintf_s(name,L"f%02d.txt",i);
        InlineLive::MakeFile(JoinPath(folder,name));
    }
    const std::wstring hidden=L"z"+std::wstring(90,L'f')+L".txt"; // Sorts last, far below the view.
    InlineLive::MakeFile(JoinPath(folder,hidden));
    {
        InlineLive::Live live(folder,81);
        auto& s=live.state;
        DividerFit::Columns(live);
        const auto visible=VisibleItemRows(s,0.f);
        const int row=live.Row(hidden);
        Check(row>=0 && std::find(visible.begin(),visible.end(),row)==visible.end(),
            "PRECONDITION: the long name is on screen");
        float shown=0.f;
        for(int r : visible) shown=std::max(shown,DividerFit::Measure(s.textFormat.Get(),EntryLabel(s.entries[size_t(r)])));
        const float longWidth=DividerFit::Measure(s.textFormat.Get(),hidden);
        Check(ClassifySort(s.columns[0].key)==SortKind::Name,"PRECONDITION: Name is not the first column");
        DividerFit::DoubleClick(s,0);
        Check(float(s.columns[0].width)>=shown+(longWidth-shown)/2.f,
            "a divider double-click left out a long name not on screen");
    }
    std::cout<<"PASS: a divider double-click counts names not on screen\n";
}
