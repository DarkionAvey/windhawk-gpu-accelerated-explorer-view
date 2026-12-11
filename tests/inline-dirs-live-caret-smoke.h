// The current item (caret), the Shift anchor and the selection around
// expandable folders, as in Dolphin; the re-sort reveal that follows the
// caret; selection kept across collapse and re-expand; and the uncontended
// cost of sorting a large expanded folder. Input enters the overlay's own
// window procedure with substituted modifiers and focus.
namespace InlineSort {
// The middle of a row's folder icon: inside its toggle target for every input.
inline POINT IconPoint(Live& live,const std::wstring& relative) {
    auto& s=live.state;
    const int row=live.Row(relative);
    Check(row>=0,"icon row missing");
    const auto visual=LayoutRowVisual(s,row,1.f);
    const auto item=LayoutItem(s,visual);
    return ClientX(s,(item.icon.left+item.icon.right)*.5f,visual.top+visual.height*.5f);
}
inline std::vector<std::wstring> SelectedPaths(Live& live) {
    std::vector<std::wstring> paths;
    for(size_t i=0;i<live.state.entries.size() && i<live.state.selectedFlags.size();++i)
        if(live.state.selectedFlags[i]) paths.push_back(live.state.entries[i].path.substr(live.root.size()+1));
    return paths;
}
inline void SameSelection(Live& live,const std::vector<std::wstring>& expected,const char* what) {
    const auto actual=SelectedPaths(live);
    if(actual!=expected) for(const auto& p:actual) std::cout<<"  selected "<<Narrow(p)<<std::endl;
    Check(actual==expected,what);
}
} // namespace InlineSort

// As in Dolphin, a press on a folder's toggle target or branch line makes the
// folder the current item and the Shift anchor without changing the
// selection; the next arrow key and Shift+click start from it.
static void TestInlineDirsLiveCaretAnchor(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-caret-anchor");
    ModifierFixture::Session modifiers;
    Live live(root,4);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    {
        Regression::Scope scope("expand by the arrow");
        live.SelectOnly({L"zeta.txt"});
        Click(live,IconPoint(live,L"gamma"));
        Check(FindInlineTreeNode(s,live.Path(L"gamma"))!=nullptr,"PRECONDITION: the press expanded the folder");
        SameSelection(live,{L"zeta.txt"},"the arrow press changed the selection");
        Check(s.selected==live.Row(L"gamma") && s.anchor==s.selected,"the arrow press did not make the folder the current item and anchor");
        NavigateKeyboardSelection(s,VK_DOWN,false,false);
        Check(s.selected==live.Row(L"gamma")+1 && s.entries[size_t(s.selected)].treeDepth==1,
            "Down after the arrow press did not move from the folder to its first item");
    }
    {
        Regression::Scope scope("Shift+click from the arrow's folder");
        live.SelectOnly({L"zeta.txt"});
        Click(live,IconPoint(live,L"gamma")); // Collapses gamma.
        Check(!FindInlineTreeNode(s,live.Path(L"gamma")),"PRECONDITION: the press collapsed the folder");
        Click(live,NamePoint(live,L"alpha"),false,true);
        std::vector<std::wstring> range;
        const int from=std::min(live.Row(L"alpha"),live.Row(L"gamma")), to=std::max(live.Row(L"alpha"),live.Row(L"gamma"));
        for(int i=from;i<=to;++i) range.push_back(s.entries[size_t(i)].path.substr(root.size()+1));
        SameSelection(live,range,"Shift+click did not extend from the folder whose arrow was pressed");
    }
    {
        Regression::Scope scope("a branch line");
        live.Open(L"alpha");
        live.SelectOnly({L"zeta.txt"});
        const int row=live.Row(L"alpha\\a.txt");
        const auto visual=LayoutRowVisual(s,row,1.f);
        const auto item=LayoutItem(s,visual);
        const float guide=InlineTreeChevronCenter(s,item.icon.left-InlineTreeLevelWidth(s));
        Click(live,ClientX(s,guide,visual.top+visual.height*.5f));
        Check(!FindInlineTreeNode(s,live.Path(L"alpha")),"PRECONDITION: the branch line collapsed its folder");
        SameSelection(live,{L"zeta.txt"},"the branch-line press changed the selection");
        Check(s.selected==live.Row(L"alpha") && s.anchor==s.selected,"the branch-line press did not make its folder the current item");
    }
    std::cout<<"PASS: arrow and branch-line presses make the folder current and the anchor; selection stays; keys and Shift start there\n";
}

// The re-sort reveal follows the current item: an item selected before
// expanding by the arrow does not pull the view back; the expanded folder is
// at the top. An item clicked afterwards is centred.
static void TestInlineDirsLiveSortRevealCaret(const std::wstring&) {
    using namespace InlineSort;
    const auto large=FindLargeFolder();
    ModifierFixture::Session modifiers;
    Live live(large.parent,ListedCount(large.parent));
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    Check(s.sections.empty(),"PRECONDITION: the Details view is ungrouped");
    // An item selected first, far from the folder (the first row).
    const auto earlier=s.entries[0].path;
    Check(_wcsicmp(earlier.c_str(),large.path.c_str())!=0,"PRECONDITION: the first row is not the large folder");
    SelectWithModifiers(s,0,false,false);
    EnsureVisible(s,live.Row(large.leaf));
    StopRowTransition(s); SetScrollImmediate(s,s.scrollTarget);
    Click(live,IconPoint(live,large.leaf));
    Check(FindInlineTreeNode(s,large.path)!=nullptr,"PRECONDITION: the arrow press expanded the folder");
    const auto limit=[&] {return float(s.total)*s.rowPx-ViewportHeight(live);};
    {
        Regression::Scope scope("folder at the top");
        Sort(live,PKEY_ItemTypeText,SORT_DESCENDING);
        const int folder=live.Row(large.leaf);
        const float expected=float(folder)*s.rowPx;
        Check(folder>0 && expected<limit(),"PRECONDITION: the folder's top position is not clamped");
        Check(SelectedPaths(live).size()==1 && !_wcsicmp(JoinPath(large.parent,SelectedPaths(live)[0]).c_str(),earlier.c_str()),
            "the sort changed the selection");
        if(std::fabs(s.scrollNow-expected)>1.f) std::cout<<"REVEAL scroll="<<s.scrollNow<<" expected="<<expected<<std::endl;
        Check(std::fabs(s.scrollNow-expected)<=1.f,"the re-sort went back to the earlier selection instead of the expanded folder");
    }
    {
        Regression::Scope scope("an item clicked afterwards is centred");
        const auto leaves=ChildLeaves(live,large.path);
        Check(leaves.size()>8,"PRECONDITION: the folder's rows");
        const auto item=JoinPath(large.leaf,leaves[3]);
        Click(live,NamePoint(live,item));
        Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
        const int row=live.Row(item);
        const float expected=float(row)*s.rowPx+s.rowPx*.5f-ViewportHeight(live)*.5f;
        Check(row>=0 && expected>0.f && expected<limit(),"PRECONDITION: the item's centred position is not clamped");
        if(std::fabs(s.scrollNow-expected)>1.f) std::cout<<"REVEAL scroll="<<s.scrollNow<<" expected="<<expected<<std::endl;
        Check(std::fabs(s.scrollNow-expected)<=1.f,"the item clicked after expanding is not centred after the re-sort");
    }
    std::cout<<"PASS: the re-sort reveal follows the current item: the expanded folder over an older selection, else the clicked item\n";
}

// Items selected inside a folder are selected again when it is collapsed and
// re-expanded, unless something else was selected in between.
static void TestInlineDirsLiveReexpandSelection(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-reexpand");
    ModifierFixture::Session modifiers;
    Live live(root,4);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    live.Open(L"alpha");
    const std::vector<std::wstring> picked{L"alpha\\a.txt",L"alpha\\b.txt"};
    {
        Regression::Scope scope("unchanged selection");
        live.SelectOnly({L"alpha\\a.txt",L"alpha\\b.txt"});
        SameSelection(live,picked,"PRECONDITION: two items selected");
        Click(live,IconPoint(live,L"alpha"));
        SameSelection(live,{},"hidden items stayed in the selection");
        Click(live,IconPoint(live,L"alpha"));
        SameSelection(live,picked,"the re-expanded folder's items were not selected again");
    }
    {
        Regression::Scope scope("a new selection in between");
        Click(live,IconPoint(live,L"alpha"));
        Click(live,NamePoint(live,L"zeta.txt"));
        Click(live,IconPoint(live,L"alpha"));
        SameSelection(live,{L"zeta.txt"},"items hidden before a new selection came back");
    }
    live.CheckConsistent("after re-expanding");
    std::cout<<"PASS: re-expanding a folder selects its items again unless something else was selected meanwhile\n";
}

// Uncontended timing: a provider sort of the large folder expanded inline
// costs no more than about the same sort with the folder opened
// directly (it took minutes before 1.1.24). The open folder's own re-sort is
// measured separately (folder collapsed) and taken out.
static void TestInlineDirsLiveSortTiming(const std::wstring&) {
    using namespace InlineSort;
    Regression::Claim(Regression::QuietCpu,"uncontended expanded-folder sort timings");
    const auto large=FindLargeFolder();
    const auto median=[](Live& live,const char* what) {
        std::vector<double> times;
        for(int i=0;i<3;++i) {
            LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
            ClickSort(live,PKEY_ItemTypeText,i%2 ? SORT_ASCENDING : SORT_DESCENDING);
            live.Settle(what);
            times.push_back(Ms(started));
        }
        std::sort(times.begin(),times.end());
        return times[1];
    };
    double direct=0.,parent=0.,inlineSort=0.;
    {
        Live open(large.path,ListedCount(large.path));
        Sort(open,PKEY_ItemTypeText,SORT_ASCENDING);
        direct=median(open,"the direct sort did not complete");
    }
    {
        Live live(large.parent,ListedCount(large.parent));
        Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
        parent=median(live,"the parent's sort did not complete");
        live.Open(large.leaf);
        inlineSort=median(live,"the expanded sort did not complete");
    }
    const double added=inlineSort-parent;
    std::cout<<"PROFILE sort-timing direct-ms="<<direct<<" parent-ms="<<parent
        <<" inline-ms="<<inlineSort<<" added-ms="<<added<<std::endl;
    // A re-sort re-orders the rows already listed (no listing, no identity
    // rebuild): it costs about the direct sort; 1.5x leaves room for noise.
    Check(added<=1.5*direct,"sorting the expanded folder costs more than sorting it opened directly");
    std::cout<<"PASS: an expanded folder's provider sort costs about what the same sort costs with the folder opened\n";
}

// A branch line pressed deep inside a long expanded folder (its row far above
// the view) collapses the folder and scrolls back to it: the folder's row
// ends up where the pressed row was, under the pointer.
static void TestInlineDirsLiveBranchReturns(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=JoinPath(fixture,L"live-branch-returns");
    MakeFolder(root);
    const auto deep=JoinPath(root,L"deep");
    MakeFolder(deep);
    for(int i=0;i<300;++i) MakeFile(JoinPath(deep,L"f"+std::to_wstring(1000+i)+L".txt"));
    // Rows above the folder (folders sort first), so it can come back under
    // the pointer, and files after it.
    for(int i=0;i<100;++i) MakeFolder(JoinPath(root,L"a"+std::to_wstring(1000+i)));
    for(int i=0;i<300;++i) MakeFile(JoinPath(root,L"z"+std::to_wstring(1000+i)+L".txt"));
    Live live(root,401); // 101 folders and 300 files.
    auto& s=live.state;
    live.Open(L"deep");
    const int folder=live.Row(L"deep");
    Check(folder>=0 && s.total>700,"PRECONDITION: the long folder is not expanded");
    // Browse inside it: 200 rows below the folder's row.
    SetScrollImmediate(s,DocumentRowTop(s,folder)+s.rowPx*200.f);
    const int pressed=RowFromPoint(s,ViewHeight(s)/2,ClientX(s,0.f,0.f).x);
    Check(pressed>folder && s.entries[size_t(pressed)].treeDepth==1,"PRECONDITION: the view is not inside the folder");
    const float pressedTop=DocumentRowTop(s,pressed)-s.scrollNow;
    const auto visual=LayoutRowVisual(s,pressed,1.f);
    const auto item=LayoutItem(s,visual);
    const float guide=InlineTreeChevronCenter(s,item.icon.left-InlineTreeLevelWidth(s));
    const POINT at=ClientX(s,guide,visual.top+visual.height*.5f);
    OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,At(at));
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,At(at));
    live.Settle("the press did not settle");
    Check(!FindInlineTreeNode(s,deep),"PRECONDITION: the branch line did not collapse its folder");
    const int row=live.Row(L"deep");
    // Judged at the scroll's destination, against the row's own geometry.
    Check(std::fabs(DocumentRowTop(s,row)-s.scrollTarget-pressedTop)<1.f,
        "the collapsed folder did not come back under the pointer");
    std::cout<<"PASS: a branch line pressed deep inside a folder scrolls back to it\n";
}
