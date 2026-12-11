// Sorting expanded folders against a real private ExplorerBrowser: provider
// orders on the layout lane with a provisional order first, newest listings
// first, cancellation, the open folder's size record, the re-sort reveal, the
// first-arrow seed, the toggle target, the freshest-value merge, one listing
// per node per sort, and the unchanged open-folder commit. The large folder is
// read-only Windows data found through FOLDERID_Windows; nothing is written
// there. Everything written lives under the private fixture.
namespace InlineSort {
using namespace InlineLive;

// A read-only Windows folder with thousands of entries, and its parent (the
// folder the tab opens). WinSxS\Manifests, else servicing\Packages.
struct LargeFolder { std::wstring parent, leaf, path; };
inline size_t CountEntries(const std::wstring& folder,size_t stopAfter) {
    WIN32_FIND_DATAW data{};
    HANDLE find=FindFirstFileExW(JoinPath(folder,L"*").c_str(),FindExInfoBasic,&data,FindExSearchNameMatch,nullptr,FIND_FIRST_EX_LARGE_FETCH);
    if(find==INVALID_HANDLE_VALUE) return 0;
    size_t count=0;
    do {
        if(!wcscmp(data.cFileName,L".") || !wcscmp(data.cFileName,L"..")) continue;
        if(++count>stopAfter) break;
    } while(FindNextFileW(find,&data));
    FindClose(find);
    return count;
}
inline LargeFolder FindLargeFolder() {
    PWSTR raw=nullptr;
    Check(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Windows,0,nullptr,&raw)) && raw,"PRECONDITION: the Windows folder");
    const std::wstring windows(raw); CoTaskMemFree(raw);
    for(const auto& [parent,leaf]:std::initializer_list<std::pair<const wchar_t*,const wchar_t*>>{
            {L"WinSxS",L"Manifests"},{L"servicing",L"Packages"}}) {
        const auto folder=JoinPath(windows,parent);
        if(CountEntries(JoinPath(folder,leaf),4000)>4000) return {folder,leaf,JoinPath(folder,leaf)};
    }
    Check(false,"PRECONDITION: no read-only Windows folder with more than 4,000 entries (WinSxS\\Manifests, servicing\\Packages)");
    return {};
}
// A small readable subfolder of the large folder's parent (1..64 entries).
inline std::wstring SmallSibling(const LargeFolder& large) {
    WIN32_FIND_DATAW data{};
    HANDLE find=FindFirstFileExW(JoinPath(large.parent,L"*").c_str(),FindExInfoBasic,&data,FindExSearchNameMatch,nullptr,FIND_FIRST_EX_LARGE_FETCH);
    std::wstring found;
    if(find!=INVALID_HANDLE_VALUE) {
        do {
            if(!(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || (data.dwFileAttributes&(FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_REPARSE_POINT)) ||
               !wcscmp(data.cFileName,L".") || !wcscmp(data.cFileName,L"..") || !_wcsicmp(data.cFileName,large.leaf.c_str())) continue;
            const size_t count=CountEntries(JoinPath(large.parent,data.cFileName),64);
            if(count>=1 && count<=64) { found=data.cFileName; break; }
        } while(FindNextFileW(find,&data));
        FindClose(find);
    }
    Check(!found.empty(),"PRECONDITION: no small readable folder beside the large one");
    return found;
}

// Explorer's own Details columns, captured as a started view captures them.
inline int ColumnOf(Live& live,const PROPERTYKEY& key) {
    auto& s=live.state;
    if(s.columns.size()<2) {
        s.featureInitializationStep=kOverlayFeatureSteps; s.deferColumnProviders=false;
        s.columnModeTransition=false; s.columnPresentationPending=false; s.nativeColumnsDirty=true;
        RefreshExplorerColumns(s,true);
        UpdateColumns(s);
    }
    for(size_t i=0;i<s.columns.size();++i) if(SameProperty(s.columns[i].key,key)) return int(i);
    Check(false,"PRECONDITION: Explorer's Details view does not show the column");
    return -1;
}
// The header click, repeated once if Explorer chose the other direction.
// Returns before the mod's re-sort completes.
inline void ClickSort(Live& live,const PROPERTYKEY& key,SORTDIRECTION direction) {
    const int column=ColumnOf(live,key);
    for(int i=0;i<2;++i) {
        SortByHeader(live.state,column);
        if(SameProperty(live.state.sort.key,key) && live.state.sort.direction==direction) return;
    }
    Check(false,"the header sort was not applied");
}
inline void Sort(Live& live,const PROPERTYKEY& key,SORTDIRECTION direction) {
    ClickSort(live,key,direction);
    live.Settle("the re-sort did not complete");
}

// Every expanded-folder result as the UI thread applies it, in order.
struct Arrival { std::wstring path; bool provisional=false; size_t rows=0; bool otherPending=false; };
struct Arrivals {
    std::vector<Arrival> list;
    std::wstring watchPending; // Records whether this node waited for its order at each arrival.
    int Count(const std::wstring& path,int provisional=-1) const {
        return int(std::count_if(list.begin(),list.end(),[&](const Arrival& a) {
            return !_wcsicmp(a.path.c_str(),path.c_str()) && (provisional<0 || a.provisional==bool(provisional)); }));
    }
};
inline void Observe(Live& live,Arrivals& arrivals) {
    auto& s=live.state;
    {
        ExclusiveSrwLock lock(s.background->directoryLock);
        for(const auto& result:s.background->treeResults) {
            const auto* node=FindInlineTreeNode(s,result.path);
            if(!node || node->request!=result.request) continue; // Superseded or collapsed: never applied.
            const auto* watched=arrivals.watchPending.empty() ? nullptr : FindInlineTreeNode(s,arrivals.watchPending);
            arrivals.list.push_back({result.path,result.provisional,result.entries.size(),
                watched && (watched->orderPending || watched->received!=watched->request)});
        }
    }
    ReceiveInlineTreeResults(s);
}
template<class Until> void Step(Live& live,Arrivals& arrivals,Until until,const char* what) {
    Check(Eventually([&] {
        live.Pump(false); ReceiveDirectoryResults(live.state); Observe(live,arrivals);
        return until();
    },30000),what);
}
inline void SettleObserved(Live& live,Arrivals& arrivals,const char* what) {
    Step(live,arrivals,[&] {return live.Idle();},what);
    StopRowTransition(live.state);
}
inline std::vector<std::wstring> ChildLeaves(Live& live,const std::wstring& folder) {
    std::vector<std::wstring> leaves;
    const auto prefix=folder+L"\\";
    for(const auto& e:live.state.entries)
        if(!_wcsnicmp(e.path.c_str(),prefix.c_str(),prefix.size()) && e.path.find(L'\\',prefix.size())==std::wstring::npos)
            leaves.push_back(e.path.substr(prefix.size()));
    return leaves;
}
inline double Ms(LARGE_INTEGER from) {
    LARGE_INTEGER now{},frequency{}; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&frequency);
    return 1000.*double(now.QuadPart-from.QuadPart)/double(frequency.QuadPart);
}
// The view's item height below the header, from the window itself.
inline float ViewportHeight(Live& live) {
    RECT client{}; GetClientRect(live.state.hwnd,&client);
    return float(client.bottom-client.top)-live.state.headerPx;
}
} // namespace InlineSort

// A provider order (Type) on a large expanded folder: its rows show first in a
// provisional order, the final order follows from the layout lane, equals the
// order of the same folder opened directly, and every row was given a Shell
// identity, so values were read through the parent's column binding.
static void TestInlineDirsLiveProviderSort(const std::wstring&) {
    using namespace InlineSort;
    const auto large=FindLargeFolder();
    Live nested(large.parent,ListedCount(large.parent));
    auto& s=nested.state;
    Sort(nested,PKEY_ItemTypeText,SORT_ASCENDING);
    LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
    nested.Toggle(large.leaf);
    Arrivals arrivals;
    SettleObserved(nested,arrivals,"the large folder did not list");
    std::cout<<"PROFILE provider-sort expand rows="<<ChildLeaves(nested,large.path).size()<<" ms="<<Ms(started)<<std::endl;
    Check(arrivals.Count(large.path,1)>=1,"the large folder's rows were not shown before their provider order");
    Check(!arrivals.list.empty() && !arrivals.list.back().provisional && !_wcsicmp(arrivals.list.back().path.c_str(),large.path.c_str()),
        "the provider order did not follow the provisional rows");
    const auto* node=FindInlineTreeNode(s,large.path);
    Check(node && node->loaded && !node->orderPending,"the large folder is still waiting for its order");
    const auto prefix=large.path+L"\\";
    size_t rows=0,identities=0;
    for(const auto& e:s.entries)
        if(!_wcsnicmp(e.path.c_str(),prefix.c_str(),prefix.size())) { ++rows; identities+=e.shellIdentity!=nullptr; }
    Check(rows>4000 && identities==rows,"provider values were not read through the parent's column binding (rows without a Shell identity)");
    const auto inside=ChildLeaves(nested,large.path);
    Live open(large.path,ListedCount(large.path));
    Sort(open,PKEY_ItemTypeText,SORT_ASCENDING);
    std::vector<std::wstring> own;
    for(const auto& e:open.state.entries) own.push_back(e.name);
    if(inside!=own) {
        for(size_t i=0,shown=0;i<std::max(inside.size(),own.size()) && shown<8;++i)
            if(i>=inside.size() || i>=own.size() || _wcsicmp(inside[i].c_str(),own[i].c_str()))
                { ++shown; std::cout<<"ORDER #"<<i<<" expanded="<<Narrow(i<inside.size()?inside[i]:L"(none)")<<" open="<<Narrow(i<own.size()?own[i]:L"(none)")<<std::endl; }
    }
    Check(inside.size()==own.size() && std::equal(inside.begin(),inside.end(),own.begin(),
        [](const std::wstring& a,const std::wstring& b) {return !_wcsicmp(a.c_str(),b.c_str());}),
        "the expanded folder's provider order differs from the folder opened directly");
    std::cout<<"PASS: a large expanded folder shows its rows at once, then the provider order of the folder opened directly, read through column bindings\n";
}

// The folder opened last lists first: a small folder opened while a large
// folder's provider order is still being computed shows its rows meanwhile.
static void TestInlineDirsLiveNewestFirst(const std::wstring&) {
    using namespace InlineSort;
    const auto large=FindLargeFolder();
    const auto small=SmallSibling(large);
    Live live(large.parent,ListedCount(large.parent));
    Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
    Arrivals arrivals;
    arrivals.watchPending=large.path;
    live.Toggle(large.leaf);
    // The large folder's provisional rows are shown; its order is pending.
    Step(live,arrivals,[&] {const auto* n=FindInlineTreeNode(live.state,large.path); return n && n->loaded;},
        "the large folder's rows never arrived");
    const auto* bigNode=FindInlineTreeNode(live.state,large.path);
    Check(bigNode && bigNode->orderPending,"PRECONDITION: the large folder's provider order was not pending after its rows arrived");
    live.Toggle(small);
    SettleObserved(live,arrivals,"the folders did not list");
    const auto smallPath=JoinPath(large.parent,small);
    const auto first=std::find_if(arrivals.list.begin(),arrivals.list.end(),[&](const Arrival& a) {return !_wcsicmp(a.path.c_str(),smallPath.c_str());});
    Check(first!=arrivals.list.end(),"the small folder's rows never arrived");
    Check(first->otherPending,"the small folder waited for the large folder's provider order");
    std::cout<<"PASS: a folder opened later shows its rows while an earlier folder's provider order is computed\n";
}

// Collapsing a folder whose provider order is still being computed cancels
// it: its node and rows are gone, no result is applied for it, and the lanes
// become idle.
static void TestInlineDirsLiveCancelSort(const std::wstring&) {
    using namespace InlineSort;
    const auto large=FindLargeFolder();
    Live live(large.parent,ListedCount(large.parent));
    auto& s=live.state;
    Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
    const int before=s.total;
    Arrivals arrivals;
    live.Toggle(large.leaf);
    Step(live,arrivals,[&] {const auto* n=FindInlineTreeNode(s,large.path); return n && n->loaded;},"the large folder's rows never arrived");
    const auto* node=FindInlineTreeNode(s,large.path);
    Check(node && node->orderPending,"PRECONDITION: the provider order was not pending");
    const auto cancelled=node->cancelled;
    Check(cancelled && !cancelled->load(),"PRECONDITION: the listing has its own cancellation");
    live.Toggle(large.leaf);
    Check(cancelled->load(),"collapsing did not cancel the folder's provider order");
    const size_t applied=arrivals.list.size();
    SettleObserved(live,arrivals,"the lanes did not become idle after the cancellation");
    Check(arrivals.list.size()==applied,"a result was applied for the collapsed folder");
    Check(!FindInlineTreeNode(s,large.path) && s.total==before,"the collapsed folder's node or rows remained");
    live.CheckConsistent("after cancel");
    std::cout<<"PASS: collapsing during a provider order cancels it; nothing is applied and the lanes become idle\n";
}

// A size order inside an expanded folder never replaces the open folder's
// record of folder sizes.
static void TestInlineDirsLiveSizeRecord(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-size-record");
    Live live(root,4);
    auto& s=live.state;
    Sort(live,PKEY_Size,SORT_DESCENDING);
    const auto record=[&] {
        ExclusiveSrwLock lock(s.background->directoryLock);
        return std::make_pair(s.background->folderSizeFolder,
            std::map<std::wstring,ULONGLONG>(s.background->folderSizes.begin(),s.background->folderSizes.end()));
    };
    const auto before=record();
    Check(before.second.empty() || !_wcsicmp(before.first.c_str(),root.c_str()),"PRECONDITION: the record is not the open folder's");
    if(before.second.empty()) std::cout<<"NOTE: no folder-size provider on this PC; the open folder's record is empty"<<std::endl;
    live.Open(L"alpha"); live.Open(L"gamma");
    Sort(live,PKEY_Size,SORT_ASCENDING);
    const auto after=record();
    Check(after.second==before.second && (after.second.empty() || !_wcsicmp(after.first.c_str(),root.c_str())),
        "an expanded folder's size order replaced the open folder's size record");
    std::cout<<"PASS: expanded folders' size orders keep the open folder's size record\n";
}

// The re-sort reveal: a selected item deep in an expanded folder is centred
// in the new order; with nothing selected, the folder expanded last is at the
// top; a scroll by the user before the folders' new order arrives cancels it.
static void TestInlineDirsLiveSortReveal(const std::wstring&) {
    using namespace InlineSort;
    const auto large=FindLargeFolder();
    Live live(large.parent,ListedCount(large.parent));
    auto& s=live.state;
    live.Open(large.leaf);
    Check(s.sections.empty() && s.itemsPerRow<=1,"PRECONDITION: the Details view is ungrouped");
    const auto leaves=ChildLeaves(live,large.path);
    Check(leaves.size()>4000,"PRECONDITION: the large folder's rows");
    const auto item=JoinPath(large.path,leaves[leaves.size()/2]);
    const auto rowOf=[&](const std::wstring& path) {
        for(size_t i=0;i<s.entries.size();++i) if(!_wcsicmp(s.entries[i].path.c_str(),path.c_str())) return int(i);
        return -1;
    };
    const auto limit=[&] {return float(s.total)*s.rowPx-ViewportHeight(live);};
    {
        Regression::Scope scope("selected item centred");
        SelectWithModifiers(s,rowOf(item),false,false);
        Sort(live,PKEY_ItemTypeText,SORT_DESCENDING);
        const int row=rowOf(item);
        Check(row>=0 && s.selectedFlags[size_t(row)],"the selection did not follow the item");
        const float expected=float(row)*s.rowPx+s.rowPx*.5f-ViewportHeight(live)*.5f;
        Check(expected>0.f && expected<limit(),"PRECONDITION: the item's centred position is not clamped");
        if(std::fabs(s.scrollNow-expected)>1.f) std::cout<<"REVEAL scroll="<<s.scrollNow<<" expected="<<expected<<" row="<<row<<std::endl;
        Check(std::fabs(s.scrollNow-expected)<=1.f,"the selected item is not centred after the re-sort");
    }
    {
        Regression::Scope scope("last expanded at top");
        s.selected=-1; s.anchor=-1; s.selectedFlags.Fill(0);
        Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
        const int folder=live.Row(large.leaf);
        const float expected=float(folder)*s.rowPx;
        Check(folder>0 && expected<limit(),"PRECONDITION: the folder's top position is not clamped");
        if(std::fabs(s.scrollNow-expected)>1.f) std::cout<<"REVEAL scroll="<<s.scrollNow<<" expected="<<expected<<" row="<<folder<<std::endl;
        Check(std::fabs(s.scrollNow-expected)<=1.f,"the folder expanded last is not at the top after the re-sort");
    }
    {
        Regression::Scope scope("user scroll cancels");
        ClickSort(live,PKEY_ItemTypeText,SORT_DESCENDING);
        // The open folder commits in its new order; the expanded folder's new
        // order is held back (its results are not applied yet).
        Arrivals arrivals;
        Check(Eventually([&] {
            live.Pump(false); ReceiveDirectoryResults(s);
            return s.loaded && !s.directoryPending;
        },30000),"the open folder did not commit its new order");
        Check(s.inlineTreeSortRevealPending,"PRECONDITION: the reveal does not wait for the expanded folder's new order");
        const float scrolled=std::floor(limit()*.25f);
        SetScrollImmediate(s,scrolled);
        // What the user now sees at the top: the row and its offset.
        const int topRow=int(std::floor(s.scrollNow/s.rowPx));
        const auto topPath=s.entries[size_t(topRow)].path;
        const float topOffset=float(topRow)*s.rowPx-s.scrollNow;
        SettleObserved(live,arrivals,"the expanded folder's new order did not arrive");
        Check(arrivals.Count(large.path)>=1,"PRECONDITION: the expanded folder's new order arrived after the scroll");
        // The rebuild keeps the user's top row where it was; the reveal
        // would have moved the view instead.
        const int row=rowOf(topPath);
        const float offset=float(row)*s.rowPx-s.scrollNow;
        if(row<0 || std::fabs(offset-topOffset)>1.f)
            std::cout<<"REVEAL top row "<<topRow<<"->"<<row<<" offset "<<topOffset<<"->"<<offset<<" scroll="<<s.scrollNow<<std::endl;
        Check(row>=0 && std::fabs(offset-topOffset)<=1.f,"the re-sort reveal overrode the user's scroll");
        Check(!s.inlineTreeSortRevealPending,"the reveal still waits after the user's scroll");
    }
    std::cout<<"PASS: re-sorts centre the selection, else show the folder expanded last at the top; a user scroll cancels the reveal\n";
}

// The first arrow with nothing selected: the hovered row, else the folder
// expanded last, else the first row.
static void TestInlineDirsLiveArrowSeed(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-arrow-seed");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"gamma");
    const auto clear=[&] {
        s.selected=-1; s.anchor=-1; s.selectedFlags.Fill(0);
        s.restoredKeyboardRow=-1; s.vacantKeyboardRow=-1; s.hovered=-1;
    };
    clear();
    NavigateKeyboardSelection(s,VK_DOWN,false,false);
    Check(s.selected==live.Row(L"gamma"),"the first arrow did not select the folder expanded last");
    clear();
    s.pointerInside=true; s.pointingDevice=PointingDevice::Mouse;
    // The previous arrow suppressed hover until the pointer moves; the real
    // cursor is never moved by a parallel test, so the move is the mod's own.
    s.pointerHoverSuppressed=false;
    UpdatePointerHover(s,NamePoint(live,L"alpha\\b.txt"),false);
    Check(s.hovered==live.Row(L"alpha\\b.txt"),"PRECONDITION: the pointer hovers the row");
    NavigateKeyboardSelection(s,VK_DOWN,false,false);
    Check(s.selected==live.Row(L"alpha\\b.txt"),"the first arrow did not select the hovered row");
    live.Toggle(L"gamma"); live.Settle("collapse");
    clear();
    NavigateKeyboardSelection(s,VK_DOWN,false,false);
    Check(s.selected==0,"with the folder expanded last collapsed, the first arrow did not select the first row");
    std::cout<<"PASS: the first arrow selects the hovered row, else the folder expanded last, else the first row\n";
}

// The toggle target runs from the end of the guide's target to the end of the
// folder's icon over the full row height; the guide collapses its ancestor and
// the name selects. Edges come from the guide and icon geometry.
static void TestInlineDirsLiveToggleTarget(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-toggle-target");
    ModifierFixture::Session modifiers;
    Live live(root,4);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    const auto sub=live.Path(L"alpha\\sub");
    const auto press=[&](POINT point) { Click(live,point); };
    const auto open=[&] { live.Open(L"alpha"); };
    open();
    const auto geometry=[&] {
        const int row=live.Row(L"alpha\\sub");
        Check(row>=0,"sub row");
        const auto visual=LayoutRowVisual(s,row,1.f);
        return std::make_pair(visual,LayoutItem(s,visual));
    };
    const float level=InlineTreeLevelWidth(s);
    Check(level>0.f,"PRECONDITION: inline levels have a width");
    const auto toggles=[&](float x,float y,const char* where) {
        Regression::Scope scope(where);
        const bool wasOpen=FindInlineTreeNode(s,sub)!=nullptr;
        press(ClientX(s,x,y));
        Check((FindInlineTreeNode(s,sub)!=nullptr)!=wasOpen,"a press inside the toggle target did not toggle the folder");
        Check(FindInlineTreeNode(s,live.Path(L"alpha"))!=nullptr,"a press inside the toggle target collapsed the parent");
    };
    {
        auto [visual,item]=geometry();
        // The parent's guide is centred under its arrow, one level before the
        // child's own band; its target reaches half a level past that centre.
        const float base=item.icon.left-2*level;
        const float guide=InlineTreeChevronCenter(s,base+level);
        const float middle=visual.top+visual.height*.5f;
        toggles(std::ceil(guide+level*.5f)+1.f,middle,"just past the guide's target");
        toggles(std::floor(item.icon.right)-1.f,middle,"the icon's far edge");
        const float iconX=(item.icon.left+item.icon.right)*.5f;
        toggles(iconX,std::ceil(visual.top),"the row's top");
        toggles(iconX,std::floor(visual.top+visual.height)-1.f,"the row's bottom");
    }
    {
        Regression::Scope scope("the name selects");
        auto [visual,item]=geometry();
        const bool wasOpen=FindInlineTreeNode(s,sub)!=nullptr;
        press(NamePoint(live,L"alpha\\sub"));
        Check((FindInlineTreeNode(s,sub)!=nullptr)==wasOpen && s.selected==live.Row(L"alpha\\sub"),
            "a press on the name toggled the folder or did not select it");
    }
    {
        Regression::Scope scope("the guide collapses its folder");
        auto [visual,item]=geometry();
        const float guide=InlineTreeChevronCenter(s,item.icon.left-level);
        press(ClientX(s,guide,visual.top+visual.height*.5f));
        Check(!FindInlineTreeNode(s,live.Path(L"alpha")),"a press on the guide did not collapse its folder");
    }
    {
        Regression::Scope scope("a top-level folder from the cell edge");
        const int row=live.Row(L"gamma");
        const auto visual=LayoutRowVisual(s,row,1.f);
        const auto item=LayoutItem(s,visual);
        const float middle=visual.top+visual.height*.5f;
        float edge=std::ceil(item.cell.left)+1.f;
        // With this account's item check boxes on, the row's check box owns
        // the start of the cell: a press there selects and does not expand,
        // and the toggle target begins right after the check box.
        if(SelectionCheckboxAt(s,ClientX(s,edge,middle))==row) {
            press(ClientX(s,edge,middle));
            Check(FindInlineTreeNode(s,live.Path(L"gamma"))==nullptr,"a press on a folder's check box expanded it");
            edge=std::ceil(SelectionCheckboxHitRect(s,item,visual).right)+1.f;
            Check(SelectionCheckboxAt(s,ClientX(s,edge,middle))!=row,"PRECONDITION: the point past the check box is still on it");
        }
        press(ClientX(s,edge,middle));
        Check(FindInlineTreeNode(s,live.Path(L"gamma"))!=nullptr,"a press at a top-level folder's cell edge did not expand it");
    }
    std::cout<<"PASS: the toggle target spans guide end to icon end over the row height; guides collapse, names select\n";
}

// After a fresh listing (the folder's Shell change report), an item that changed shows the listing's new values;
// an unchanged item keeps its resolved details without asking again.
static void TestInlineDirsLiveFreshMetadata(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-fresh");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha");
    Present(live);
    const auto entry=[&](const wchar_t* relative) -> const Entry& {
        const int row=live.Row(relative); Check(row>=0,"fresh row"); return s.entries[size_t(row)];
    };
    const auto sizeText=[&](const Entry& e) {
        for(const auto& cell:e.cells) if(SameProperty(cell.key,PKEY_Size)) return cell.text;
        return std::wstring(L"(none)");
    };
    Check(entry(L"alpha\\a.txt").detailsReady && entry(L"alpha\\b.txt").detailsReady,"PRECONDITION: details resolved");
    const auto oldSize=sizeText(entry(L"alpha\\a.txt"));
    const auto keptCells=entry(L"alpha\\b.txt").cells;
    {
        constexpr DWORD kBytes=300*1024;
        HANDLE h=CreateFileW(live.Path(L"alpha\\a.txt").c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
        Check(h!=INVALID_HANDLE_VALUE,"open the touched file");
        std::string data(kBytes,'x'); DWORD written=0;
        Check(WriteFile(h,data.data(),kBytes,&written,nullptr) && written==kBytes,"grow the touched file");
        CloseHandle(h);
    }
    // A fresh listing of the folder (its Shell change report), not F5: F5
    // asks for every visible row's details again by design.
    live.Flush({L"alpha"});
    live.Settle("the re-list did not complete");
    const auto& kept=entry(L"alpha\\b.txt");
    if(!kept.detailsReady || kept.detailsPending) std::cout<<"FRESH kept ready="<<kept.detailsReady<<" pending="<<kept.detailsPending<<" cells="<<kept.cells.size()<<"/"<<keptCells.size()<<std::endl;
    Check(kept.detailsReady && !kept.detailsPending && kept.cells.size()==keptCells.size() &&
        std::equal(kept.cells.begin(),kept.cells.end(),keptCells.begin(),[](const ColumnCell& a,const ColumnCell& b) {
            return SameProperty(a.key,b.key) && a.text==b.text;}),"the unchanged item lost or re-requested its resolved details");
    Check(entry(L"alpha\\a.txt").byteSize==300*1024,"the touched item kept its old size");
    Present(live);
    Check(sizeText(entry(L"alpha\\a.txt"))!=oldSize,"the touched item's Size column did not show its new size");
    std::cout<<"PASS: after a refresh, changed items take the listing's values; unchanged items keep their resolved details\n";
}

// A header sort lists each expanded folder once; Explorer's own sort
// notification does not list them again.
static void TestInlineDirsLiveNoDuplicateRelist(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-relist");
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha"); live.Open(L"alpha\\sub"); live.Open(L"gamma");
    for(const auto& [key,direction,what]:std::initializer_list<std::tuple<PROPERTYKEY,SORTDIRECTION,const char*>>{
            {PKEY_ItemTypeText,SORT_ASCENDING,"type"},{PKEY_Size,SORT_DESCENDING,"size"},{PKEY_ItemNameDisplay,SORT_DESCENDING,"name"}}) {
        Regression::Scope scope(what);
        const auto before=s.inlineTreeRequest;
        Sort(live,key,direction);
        // The native view's own sort notification has arrived by now (Pump).
        live.Pump(); live.Settle("after the sort notification");
        Check(s.inlineTreeRequest-before==s.inlineTree.size(),"an expanded folder was listed more than once for one sort");
    }
    std::cout<<"PASS: one header sort lists each expanded folder exactly once\n";
}

// An open-folder refresh whose rows come back unchanged keeps the presented
// rows: no graft of the expanded folder, no re-list of it.
static void TestInlineDirsLiveUnchangedCommit(const std::wstring&) {
    using namespace InlineSort;
    const auto large=FindLargeFolder();
    Live live(large.parent,ListedCount(large.parent));
    auto& s=live.state;
    live.Open(large.leaf);
    const auto* rows=s.entries.data();
    std::vector<std::wstring> paths; paths.reserve(s.entries.size());
    for(const auto& e:s.entries) paths.push_back(e.path);
    const auto requests=s.inlineTreeRequest;
    LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
    ForceRefresh(s,false); // Explorer's enumeration event: the open folder only.
    live.Settle("the refresh did not complete");
    std::cout<<"PROFILE unchanged-commit rows="<<s.entries.size()<<" ms="<<Ms(started)<<std::endl;
    Check(s.inlineTreeRequest==requests,"the open folder's refresh listed the expanded folder again");
    Check(s.entries.data()==rows,"the unchanged refresh grafted the expanded folder again");
    Check(s.entries.size()==paths.size() && std::equal(paths.begin(),paths.end(),s.entries.begin(),
        [](const std::wstring& p,const Entry& e) {return p==e.path;}),"the unchanged refresh changed the rows");
    std::cout<<"PASS: an unchanged open-folder refresh keeps the expanded rows without a graft or re-list\n";
}

// The directory lane queues a folder's provider order before it publishes the
// provisional rows, so the final order can reach the UI thread first. The
// lanes' own two results for one expansion are delivered final-first: the
// later provisional rows never replace the final order.
static void TestInlineDirsLiveFinalBeforeProvisional(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-final-first");
    for(const wchar_t* leaf:{L"m.zip",L"z.bmp",L"c.log"}) MakeFile(JoinPath(JoinPath(root,L"alpha"),leaf));
    Live live(root,ListedCount(root));
    auto& s=live.state;
    Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
    live.Toggle(L"alpha");
    const auto path=live.Path(L"alpha");
    // Both of the expansion's results are queued (the lanes' completion).
    const auto queued=[&](bool provisional) {
        return std::count_if(s.background->treeResults.begin(),s.background->treeResults.end(),
            [&](const InlineTreeResult& r) {return !_wcsicmp(r.path.c_str(),path.c_str()) && r.provisional==provisional;});
    };
    Check(Eventually([&] {
        live.Pump(false);
        ExclusiveSrwLock lock(s.background->directoryLock);
        return queued(true)==1 && queued(false)==1;
    },30000),"PRECONDITION: the expansion did not produce provisional rows and a final order");
    std::vector<std::wstring> final;
    {
        ExclusiveSrwLock lock(s.background->directoryLock);
        auto& results=s.background->treeResults;
        std::stable_partition(results.begin(),results.end(),[](const InlineTreeResult& r) {return !r.provisional;});
        for(const auto& r:results) if(!r.provisional) for(const auto& e:r.entries) final.push_back(e.name);
    }
    ReceiveInlineTreeResults(s);
    const auto* node=FindInlineTreeNode(s,path);
    Check(node && node->loaded && !node->orderPending,"the folder waits for an order that already arrived");
    live.Settle("the expanded folder did not settle");
    const auto shown=ChildLeaves(live,path);
    Check(shown.size()==final.size() && std::equal(shown.begin(),shown.end(),final.begin(),
        [](const std::wstring& a,const std::wstring& b) {return !_wcsicmp(a.c_str(),b.c_str());}),
        "late provisional rows replaced the folder's final order");
    live.CheckConsistent("after final-first delivery");
    std::cout<<"PASS: provisional rows arriving after their final order never replace it\n";
}

// A folder expanded under a provider order (Type) first shows its rows in a
// provisional name order, sliding out of the folder; the final order arrives
// while they still slide. Every row then continues from where it is drawn,
// out of the folder, downward to its final place: none comes up from the
// place far below that the provisional order gave it.
static void TestInlineDirsLiveFinalOrderMidEntrance(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-final-mid-entrance");
    const wchar_t* types[]={L".zip",L".bmp",L".log"};
    for(int i=0;i<60;++i) MakeFile(JoinPath(JoinPath(root,L"alpha"),L"f"+std::to_wstring(100+i)+types[i%3]));
    Live live(root,ListedCount(root));
    auto& s=live.state;
    Sort(live,PKEY_ItemTypeText,SORT_ASCENDING);
    live.Toggle(L"alpha");
    const auto path=live.Path(L"alpha");
    const auto queued=[&](bool provisional) {
        return std::count_if(s.background->treeResults.begin(),s.background->treeResults.end(),
            [&](const InlineTreeResult& r) {return !_wcsicmp(r.path.c_str(),path.c_str()) && r.provisional==provisional;});
    };
    Check(Eventually([&] {
        live.Pump(false);
        ExclusiveSrwLock lock(s.background->directoryLock);
        return queued(true)==1 && queued(false)==1;
    },30000),"PRECONDITION: the expansion did not produce provisional rows and a final order");
    // The provisional rows arrive first (their usual order), the final order
    // while their entrance has not advanced.
    std::deque<InlineTreeResult> finals;
    {
        ExclusiveSrwLock lock(s.background->directoryLock);
        auto& results=s.background->treeResults;
        for(auto it=results.begin();it!=results.end();)
            if(!it->provisional && !_wcsicmp(it->path.c_str(),path.c_str())) { finals.push_back(std::move(*it)); it=results.erase(it); }
            else ++it;
    }
    ReceiveInlineTreeResults(s);
    Check(s.rowTransitionActive,"PRECONDITION: the provisional rows did not slide in");
    const int folder=live.Row(L"alpha");
    const float folderBottom=LayoutRowVisual(s,folder,1.f).top+LayoutRowVisual(s,folder,1.f).height;
    {
        ExclusiveSrwLock lock(s.background->directoryLock);
        for(auto& r:finals) s.background->treeResults.push_back(std::move(r));
    }
    ReceiveInlineTreeResults(s);
    Check(s.rowTransitionActive && s.groupingLayoutTransition,"PRECONDITION: the final order started no motion");
    int checked=0;
    for(const auto& motion:s.rowMotion) {
        if(motion.newIndex<=folder || size_t(motion.newIndex)>=s.entries.size() ||
            s.entries[size_t(motion.newIndex)].treeDepth!=1) continue;
        const float target=LayoutRowVisual(s,motion.newIndex,1.f).top;
        if(target>float(ViewHeight(s))) continue;
        ++checked;
        Check(motion.oldTop<=folderBottom+.5f && motion.oldTop<=target+.5f,
            "a row of the expanded folder slides up from below instead of out of the folder");
    }
    Check(checked>5,"PRECONDITION: too few of the folder's rows are in view");
    std::cout<<"PASS: a final order mid-entrance moves every row out of the folder\n";
}
