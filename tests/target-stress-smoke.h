// The user's item of interest while other programs change the tree: a return
// (Back/Up) into a folder with expanded folders, Show in folder (Explorer's
// view selects and shows an item), and a switch between Miller columns and
// Details. Three more programs (ViewportLayout::Actors) make, save, rename,
// move, copy, delete and restore files and folders in the shown folders at
// random moments, also while the mod handles the change. After every message
// the selection is only the item of interest (or, while a return listing
// arrives, a folder on its way); once the programs stop, it is that item,
// alone, in view.
namespace TargetStress {
using namespace InlineLive;
using GroupLayoutFixture::Ascii;
// root: m000..m119 and the folder deep; deep: d000..d099 and the folder
// inner; inner: i000..i149. The item of interest is far from the top.
inline std::wstring MakeLongTree(const std::wstring& fixture,const wchar_t* name) {
    const auto root=JoinPath(fixture,name);
    MakeFolder(root);
    const auto deep=JoinPath(root,L"deep"),inner=JoinPath(deep,L"inner");
    MakeFolder(deep);
    MakeFolder(inner);
    wchar_t leaf[32];
    for(int i=0;i<120;++i) { swprintf_s(leaf,L"m%03d.txt",i); MakeFile(JoinPath(root,leaf)); }
    for(int i=0;i<100;++i) { swprintf_s(leaf,L"d%03d.txt",i); MakeFile(JoinPath(deep,leaf)); }
    for(int i=0;i<150;++i) { swprintf_s(leaf,L"i%03d.txt",i); MakeFile(JoinPath(inner,leaf)); }
    return root;
}
constexpr int kRootItems=121;
inline bool Within(const std::wstring& path,const std::wstring& folder) {
    return path.size()>folder.size() && path[folder.size()]==L'\\' && !_wcsnicmp(path.c_str(),folder.c_str(),folder.size());
}
inline bool Same(const std::wstring& a,const std::wstring& b) { return !_wcsicmp(a.c_str(),b.c_str()); }
inline std::vector<int> SelectedRows(const ViewState& s) {
    std::vector<int> rows;
    for(size_t i=0;i<s.entries.size() && i<s.selectedFlags.size();++i) if(s.selectedFlags[i]) rows.push_back(int(i));
    return rows;
}
inline void PrintSelection(const ViewState& s,const char* what) {
    std::cout<<"TARGET "<<what<<" total="<<s.total<<" selected="<<s.selected<<" scroll="<<s.scrollNow<<"->"<<s.scrollTarget<<" moving="<<s.animationActive<<std::endl;
    for(int row:SelectedRows(s)) std::cout<<"  selected "<<row<<" "<<Ascii(s.entries[size_t(row)].path)<<std::endl;
}
// Only allowed items are selected (none is fine: a listing is on its way).
template<class Allowed> void CheckOnly(const ViewState& s,Allowed allowed,const char* what) {
    for(int row:SelectedRows(s))
        if(!allowed(s.entries[size_t(row)].path)) {
            PrintSelection(s,what);
            Check(false,what);
        }
}
// Where the view comes to rest: a smooth scroll (no frames are drawn here)
// ends at its target.
inline bool InViewAtRest(ViewState& s,int row) {
    const float now=s.scrollNow;
    if(s.animationActive) s.scrollNow=s.scrollTarget;
    const bool shown=MillerSwitch::RowInView(s,row);
    s.scrollNow=now;
    return shown;
}
// The item alone is selected, current and in view.
inline void CheckTarget(ViewState& s,const std::wstring& target,const char* what) {
    const auto rows=SelectedRows(s);
    if(rows.size()!=1 || !Same(s.entries[size_t(rows[0])].path,target) || s.selected!=rows[0] ||
        !InViewAtRest(s,rows[0])) {
        std::cout<<"TARGET wanted "<<Ascii(target)<<std::endl;
        PrintSelection(s,what);
    }
    Check(rows.size()==1,what);
    Check(Same(s.entries[size_t(rows[0])].path,target),what);
    Check(s.selected==rows[0],what);
    Check(InViewAtRest(s,rows[0]),what);
}
// The real overlay window's procedure is OverlayProc: Explorer's view
// selection notices, and every continuation and timer of the mod's own, reach
// it there.
struct SelectionEvents {
    HWND hwnd;
    int notices=0; // Explorer's selection notices delivered.
    explicit SelectionEvents(ViewState& s) : hwnd(s.hwnd) {
        ComPtr<IShellView> view;
        Check(SUCCEEDED(s.folderView.As(&view)) && SUCCEEDED(view->GetWindow(&s.nativeHwnd)),"native view window");
        Check(AttachShellSelectionEvents(s,nullptr) && s.selectionEventCookie,"Explorer's view events");
        Check(SetWindowSubclass(hwnd,+[](HWND hwnd,UINT message,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data)->LRESULT {
            if(message==kMsgShellSelectionEvent) ++reinterpret_cast<SelectionEvents*>(data)->notices;
            if(message>=WM_APP || message==WM_TIMER) return OverlayProc(hwnd,message,wp,lp);
            return DefSubclassProc(hwnd,message,wp,lp);
        },7,reinterpret_cast<DWORD_PTR>(this)),"selection notice receiver");
        // The overlay's maintenance timer, which retries a notice held while the view moved.
        SetTimer(hwnd,kTimerId,250,nullptr);
    }
    ~SelectionEvents() {
        KillTimer(hwnd,kTimerId);
        RemoveWindowSubclass(hwnd,nullptr,7);
    }
};
// A frame, as the compositor draws one while the view moves: the mod resumes
// what it held during the motion (Explorer's selection notices) after it.
// This host has no presenter: the rows' motion starts on its first frame and
// goes on by the real clock, as a presented frame stamps it.
inline void Frame(ViewState& s) {
    if(s.rowTransitionActive) {
        if(!s.rowTransitionStartedQpc.QuadPart) {
            QueryPerformanceCounter(&s.rowTransitionStartedQpc);
            s.rowTransitionPresentedProgress=0.f;
        } else {
            s.rowTransitionPresentedProgress=LayoutTransitionProgress(s,true,s.rowTransitionStartedQpc);
            if(s.rowTransitionPresentedProgress>=1.f) StopRowTransition(s);
        }
    }
    if(LayoutAnimationActive(s,true)) AdvanceAnimationFrame(s,false);
}
inline bool SelectionImported(const ViewState& s) {
    return !s.nativeSelectionDirty && !s.pendingNativeSelection && !s.nativeSelectionImportPending &&
        !s.nativeSelectionAwaitingRefresh;
}
} // namespace TargetStress

// Back/Up from a folder two levels down into its ancestor that shows them as
// expanded folders: the mod reopens them and selects and centres the folder
// the user came from, while other programs add items before it, move and
// delete them. The selection never lands on another item.
static void TestTargetReturn(const std::wstring& fixture) {
    using namespace TargetStress;
    const auto root=MakeLongTree(fixture,L"target-return");
    Live live(root,kRootItems);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    live.Open(L"deep");
    live.Open(L"deep\\inner");
    const auto origin=live.Path(L"deep\\inner");
    ViewportLayout::Actors actors(root,11);
    actors.Where({root,live.Path(L"deep"),origin});
    const auto onChain=[&](const std::wstring& path) { return Same(path,origin) || Within(origin,path); };
    for(int trip=0;trip<8;++trip) {
        Regression::Scope scope("round trip "+std::to_string(trip));
        actors.Allow(4);
        live.host.returning=false;
        live.host.Navigate(origin,-1);
        actors.Go(1+trip%3);
        live.host.returning=true;
        live.host.Navigate(root,-1);
        live.host.returning=false;
        actors.Go(1+trip%2);
        live.Settle("return listing",[&] {
            actors.Jolt();
            CheckOnly(s,onChain,"the return selected an item off the way to the folder the user came from");
        });
        actors.Quiet();
        live.Changed([&] { CheckOnly(s,onChain,"a change after the return selected another item"); });
        ViewportLayout::CheckListed(s,"after the return");
        Check(FindInlineTreeNode(s,origin)!=nullptr,"the folder the user came from was not reopened");
        CheckTarget(s,origin,"the return did not select and show the folder the user came from");
        live.CheckConsistent("after the return");
    }
    Check(actors.Done()>=12,"PRECONDITION: the other programs did too little");
    std::cout<<"PASS: Back/Up selects and shows the folder the user came from while other programs change the tree\n";
}

// Show in folder: Explorer's view selects an item and makes it visible (the
// call SHOpenFolderAndSelectItems makes on a window that shows the folder),
// with expanded folders open and the view scrolled away from it. The mod
// takes that selection and shows the item, while other programs add items
// before it, move and delete others. For an item in an expanded folder,
// Explorer opens that folder in the window and selects it there.
static void TestTargetShowInFolder(const std::wstring& fixture) {
    using namespace TargetStress;
    const auto root=MakeLongTree(fixture,L"target-show");
    Live live(root,kRootItems);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    live.Open(L"deep");
    live.Open(L"deep\\inner");
    ViewportLayout::Actors actors(root,23);
    actors.Where({root,live.Path(L"deep"),live.Path(L"deep\\inner")});
    std::wstring previous;
    for(int round=0;round<12;++round) {
        Regression::Scope scope("round "+std::to_string(round));
        const bool nested=round%4==3;
        wchar_t leaf[32];
        if(nested) swprintf_s(leaf,L"d%03d.txt",(round*37)%100);
        else swprintf_s(leaf,L"m%03d.txt",(round*53)%120);
        const auto folder=nested ? live.Path(L"deep") : root;
        const auto target=JoinPath(folder,leaf);
        if(nested) live.host.Navigate(folder,-1);
        else if(!Same(s.folderPath,root)) {
            live.host.Navigate(root,-1);
            live.Open(L"deep");
            live.Open(L"deep\\inner");
        }
        live.Settle("the folder did not list");
        SelectionEvents events(s);
        // Away from the item: to the other end of the list.
        const int row=GpuRowForNativePath(s,target);
        Check(row>=0,"PRECONDITION: the item is not listed");
        SetScrollImmediate(s,DocumentRowTop(s,row)>MaxScrollPx(s)*.5f ? 0.f : MaxScrollPx(s));
        actors.Allow(4);
        actors.Go(1+round%3);
        ComPtr<IShellView> view;
        Check(SUCCEEDED(s.folderView.As(&view)),"Explorer's view");
        PIDLIST_RELATIVE child=nullptr;
        Check(SUCCEEDED(s.folder->ParseDisplayName(nullptr,nullptr,const_cast<LPWSTR>(leaf),nullptr,&child,nullptr)),"the item's ID");
        const int noticed=events.notices;
        const HRESULT shown=view->SelectItem(child,SVSI_SELECT|SVSI_DESELECTOTHERS|SVSI_FOCUSED|SVSI_ENSUREVISIBLE);
        CoTaskMemFree(child);
        Check(SUCCEEDED(shown),"Explorer's view did not select the item");
        const auto allowed=[&](const std::wstring& path) { return Same(path,target) || (!previous.empty() && Same(path,previous)); };
        live.Until([&] {
            actors.Jolt();
            Frame(s);
            CheckOnly(s,allowed,"Show in folder selected another item");
            return events.notices>noticed;
        },"Explorer's view sent no selection change notice");
        const bool imported=Eventually([&] {
            live.Pump(); ReceiveDirectoryResults(s); ReceiveInlineTreeResults(s);
            Frame(s);
            actors.Jolt();
            CheckOnly(s,allowed,"Show in folder selected another item");
            return SelectionImported(s) && live.Idle();
        },30000);
        if(!imported) std::cout<<"IMPORT dirty="<<s.nativeSelectionDirty<<" pending="<<bool(s.pendingNativeSelection)
            <<" import="<<s.nativeSelectionImportPending<<" awaiting="<<s.nativeSelectionAwaitingRefresh<<" idle="<<live.Idle()
            <<" visible="<<s.visible<<" scope="<<s.inScope<<" details="<<s.detailsViewActive<<" optimistic="<<s.optimisticStartedAt
            <<" owns="<<TabOwnsActiveView(s)<<" layout="<<LayoutAnimationActive(s,true)<<" anim="<<s.animationActive<<" rows="<<s.rowTransitionActive
            <<" group="<<s.groupAnimating<<" keys="<<s.keyboardSelectionAnimating<<" hover="<<s.hoverAnimationActive<<" press="<<s.mousePressActive
            <<" marquee="<<s.marqueePossible<<" queued="<<s.nativeSelectionMessageQueued<<" signal="<<(s.nativeSelectionSignalView==s.nativeHwnd)
            <<" loaded="<<s.loaded<<" preview="<<s.namesPreview<<std::endl;
        Check(imported,"the selection import did not finish");
        actors.Quiet();
        const auto only=[&](const std::wstring& path) { return Same(path,target); };
        live.Changed([&] { CheckOnly(s,only,"a change after Show in folder selected another item"); });
        ViewportLayout::CheckListed(s,"after Show in folder");
        CheckTarget(s,target,"Show in folder did not select and show the item");
        live.CheckConsistent("after Show in folder");
        previous=target;
    }
    Check(actors.Done()>=12,"PRECONDITION: the other programs did too little");
    std::cout<<"PASS: Show in folder selects and shows its item while other programs change the tree\n";
}

// Deep Miller columns to Details and back: Details opens the worked-in
// column's path as expanded folders and selects and shows its item; Miller
// columns open the item's column and show it there. Other programs add items
// before the item, move and delete others, during each switch.
static void TestTargetMillerDetails(const std::wstring& fixture) {
    using namespace TargetStress;
    using namespace MillerSwitch;
    MillerParity::MillerOn miller;
    const auto root=MakeLongTree(fixture,L"target-miller");
    Live live(root,kRootItems);
    auto& s=live.state;
    FocusFixture::Session focus(live.host.frame,s.hwnd);
    ViewportLayout::Actors actors(root,37);
    actors.Where({root,live.Path(L"deep"),live.Path(L"deep\\inner")});
    std::wstring previous;
    for(int round=0;round<6;++round) {
        Regression::Scope scope("round "+std::to_string(round));
        wchar_t leaf[32];
        swprintf_s(leaf,L"i%03d.txt",(round*61+90)%150);
        const auto target=live.Path(std::wstring(L"deep\\inner\\")+leaf);
        MillerParity::PresentList(live);
        live.Settle("Miller columns did not settle");
        // The user opens deep, then inner, and selects the item there.
        const int deep=MillerParity::Row(s,0,L"deep");
        Check(deep>=0,"PRECONDITION: deep is not listed");
        OpenMillerFolder(s,0,deep);
        live.Settle("deep's column did not list");
        const int inner=MillerParity::Row(s,1,L"inner");
        Check(s.miller.columns.size()>=2 && inner>=0,"PRECONDITION: inner is not listed in deep's column");
        OpenMillerFolder(s,1,inner);
        live.Settle("inner's column did not list");
        Check(s.miller.columns.size()==3,"PRECONDITION: inner did not open as a column");
        ActivateMillerColumn(s,2);
        {
            const int file=MillerParity::Row(s,2,leaf);
            Check(file>=0,"PRECONDITION: the item is not listed in inner's column");
            ColumnBinding bound(s,2,true);
            Select(s,file,false);
        }
        const auto allowed=[&](const std::wstring& path) {
            return Same(path,target) || Within(target,path) || (!previous.empty() && Same(path,previous));
        };
        actors.Allow(4);
        actors.Go(1+round%3);
        ApplyViewLayout(s,{FVM_DETAILS,16},false,true);
        live.Settle("Details did not settle after the switch",[&] {
            actors.Jolt();
            CheckOnly(s,allowed,"leaving Miller columns selected another item");
        });
        FinishColumnTransition(s);
        StopRowTransition(s);
        actors.Quiet();
        const auto only=[&](const std::wstring& path) { return Same(path,target); };
        live.Changed([&] { CheckOnly(s,only,"a change after leaving Miller columns selected another item"); });
        ViewportLayout::CheckListed(s,"in Details");
        Check(FindInlineTreeNode(s,live.Path(L"deep\\inner"))!=nullptr,"Details did not keep the column's folder expanded");
        CheckTarget(s,target,"Details did not select and show the column's item");
        live.CheckConsistent("in Details");
        // And back: the item's column opens and shows it.
        actors.Allow(4);
        actors.Go(1);
        ApplyViewLayout(s,{FVM_LIST,16},false,true);
        FinishColumnTransition(s);
        live.Settle("Miller columns did not settle after the switch back",[&] { actors.Jolt(); });
        actors.Quiet();
        live.Changed();
        Check(s.miller.columns.size()==3 && s.miller.focus==2,"Miller columns did not open the item's column");
        {
            ColumnBinding bound(s,2,true);
            CheckTarget(s,target,"the column did not select and show the item from Details");
        }
        MillerChain::CheckChain(s,"after the switch back");
        // The next round starts from the first column.
        ApplyViewLayout(s,{FVM_DETAILS,16},false,true);
        FinishColumnTransition(s);
        live.Settle("Details did not settle");
        for(const auto* folder:{L"deep\\inner",L"deep"}) if(FindInlineTreeNode(s,live.Path(folder))) live.Toggle(folder);
        live.Settle("the folders did not close");
        s.selectedFlags.Fill(0); s.selected=s.anchor=-1;
        previous=target;
    }
    Check(actors.Done()>=12,"PRECONDITION: the other programs did too little");
    std::cout<<"PASS: switching between deep Miller columns and Details keeps and shows the item while other programs change the tree\n";
}
