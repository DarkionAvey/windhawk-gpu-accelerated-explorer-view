// Miller column outcomes from the 1.1.29 code audit: a column's own listing
// error, renames of open columns, a new column's folder before its listing,
// hit testing while columns move, grouped columns' presentation model and the
// column menu's sort array lifetime. Private fixture folders listed by the
// tab's own workers and the real Shell; known instants from the frozen clock.
#include <aclapi.h>

namespace MillerAudit {
using namespace InlineDirs;
// Denies the current user listing of a fixture folder (a real NTFS ACL), and
// restores its original DACL so the fixture can be removed.
struct DenyListing {
    std::wstring path;
    PSECURITY_DESCRIPTOR original=nullptr;
    PACL dacl=nullptr;
    explicit DenyListing(std::wstring folder) : path(std::move(folder)) {
        Check(GetNamedSecurityInfoW(path.c_str(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,
            nullptr,nullptr,&dacl,nullptr,&original)==ERROR_SUCCESS,"PRECONDITION: read the folder's DACL");
        HANDLE token=nullptr;
        Check(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token),"PRECONDITION: process token");
        BYTE buffer[256]{}; DWORD size=sizeof(buffer);
        const BOOL got=GetTokenInformation(token,TokenUser,buffer,size,&size);
        CloseHandle(token);
        Check(got,"PRECONDITION: the current user");
        EXPLICIT_ACCESSW deny{};
        deny.grfAccessPermissions=FILE_LIST_DIRECTORY;
        deny.grfAccessMode=DENY_ACCESS;
        deny.grfInheritance=NO_INHERITANCE;
        deny.Trustee.TrusteeForm=TRUSTEE_IS_SID;
        deny.Trustee.TrusteeType=TRUSTEE_IS_USER;
        deny.Trustee.ptstrName=reinterpret_cast<LPWSTR>(reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid);
        PACL denied=nullptr;
        Check(SetEntriesInAclW(1,&deny,dacl,&denied)==ERROR_SUCCESS,"PRECONDITION: build the denying DACL");
        const DWORD set=SetNamedSecurityInfoW(path.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,nullptr,nullptr,denied,nullptr);
        LocalFree(denied);
        Check(set==ERROR_SUCCESS,"PRECONDITION: deny listing the folder");
    }
    ~DenyListing() {
        SetNamedSecurityInfoW(path.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,nullptr,nullptr,dacl,nullptr);
        LocalFree(original);
    }
};
inline void Present(Tab& tab) {
    ApplyViewLayout(tab.state,{FVM_LIST,16},false,true);
    FinishColumnTransition(tab.state); StopRowTransition(tab.state);
    Check(MillerLayout(tab.state),"PRECONDITION: List did not present Miller columns");
}
inline void OpenNamed(Tab& tab,size_t column,const wchar_t* name) {
    int row=-1;
    { ColumnBinding bound(tab.state,column,true); row=tab.Row(name); }
    Check(row>=0,"PRECONDITION: the folder to open is not listed in its column");
    OpenMillerFolder(tab.state,column,row);
}
struct MillerOn {
    bool previous=g_millerColumns.exchange(true);
    ~MillerOn() { g_millerColumns=previous; }
};
inline LONGLONG Ms(double ms) {
    LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
    return LONGLONG(double(frequency.QuadPart)*ms/1000.);
}
} // namespace MillerAudit

// A column whose folder cannot be listed reports its own listing error (the
// empty-folder caption is drawn only for a successful empty listing), and a
// readable column beside it keeps reporting success.
static void TestMillerUnreadableColumn(const std::wstring& fixture) {
    using namespace MillerAudit;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const auto root=JoinPath(fixture,L"miller-unreadable");
    MakeFolder(root);
    const auto locked=JoinPath(root,L"locked");
    MakeFolder(locked); MakeFile(JoinPath(locked,L"hidden.txt"));
    MakeFolder(JoinPath(root,L"open")); MakeFile(JoinPath(root,L"open\\f.txt"));
    DenyListing deny(locked);
    // The independent expectation: Windows' own answer for listing it.
    WIN32_FIND_DATAW data{};
    const HANDLE find=FindFirstFileExW(JoinPath(locked,L"*").c_str(),FindExInfoBasic,&data,FindExSearchNameMatch,nullptr,0);
    const DWORD expected=find==INVALID_HANDLE_VALUE ? GetLastError() : ERROR_SUCCESS;
    if(find!=INVALID_HANDLE_VALUE) FindClose(find);
    Check(expected!=ERROR_SUCCESS,"PRECONDITION: the denied folder is still listable");
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    {
        ColumnBinding bound(s,0,true);
        Check(s.enumerationError==ERROR_SUCCESS,"PRECONDITION: the strip's own folder did not list");
    }
    OpenNamed(tab,0,L"locked");
    tab.Settle();
    Check(s.miller.columns.size()==2,"PRECONDITION: the denied folder did not open a column");
    {
        ColumnBinding bound(s,1,true);
        Check(bound.Active() && s.total==0,"an unreadable column listed rows");
        if(s.enumerationError!=expected)
            std::cout<<"ERROR column="<<s.enumerationError<<" windows="<<expected<<" loaded="<<s.loaded<<"\n";
        Check(s.enumerationError==expected,"an unreadable column does not report its listing error (it reads as an empty folder)");
    }
    {
        ColumnBinding bound(s,0,true);
        Check(s.enumerationError==ERROR_SUCCESS,"the readable column took its neighbour's listing error");
    }
    std::cout<<"PASS: an unreadable Miller column reports Windows' listing error, not an empty folder\n";
}

// A new column waits for its listing (item 13): until then the strip stays
// as it was and the folder shows as column 0's open folder; once it lists,
// its column carries the folder and its rows.
static void TestMillerNewColumnFolder(const std::wstring& fixture) {
    using namespace MillerAudit;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const auto root=JoinPath(fixture,L"miller-new-folder");
    MakeFolder(root);
    const auto folder=JoinPath(root,L"d1");
    MakeFolder(folder); MakeFile(JoinPath(folder,L"f.txt"));
    Tab tab(root,96,false);
    auto& s=tab.state;
    Present(tab);
    OpenNamed(tab,0,L"d1");
    Check(s.miller.columns.size()==1,"a column opened before its folder listed");
    {
        ColumnBinding bound(s,0,true);
        Check(s.millerPathRow>=0 && s.millerPathRow==tab.Row(L"d1"),"the folder waiting for its listing is not column 0's open folder");
    }
    tab.Settle();
    Check(s.miller.columns.size()==2,"the folder's column did not open once it listed");
    {
        ColumnBinding bound(s,1,true);
        Check(!_wcsicmp(ListedFolderPath(s).c_str(),folder.c_str()) && tab.Row(L"f.txt")>=0,"the listed column lost its folder");
    }
    std::cout<<"PASS: a new Miller column opens with its folder once it lists\n";
}

// Renaming an open column's folder, or a folder above it, in its column's
// rename box keeps every column open and moves the columns to the new path.
static void TestMillerRenameOpenColumn(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-rename-open",true);
    auto& s=strip.s;
    Check(s.miller.columns.size()==3,"PRECONDITION: the strip did not open alpha and sub");
    // The column's own rename box: the Shell's SetNameOf has finished when it returns.
    const auto rename=[&](size_t column,const wchar_t* name,const wchar_t* renamed,const wchar_t* folder) {
        strip.Select(column,{name});
        {
            ColumnBinding bound(s,column,true);
            BeginRename(s,strip.Row(column,name));
            Check(s.rename.editor!=nullptr,"PRECONDITION: no rename editor in the column");
            Check(SetWindowTextW(s.rename.editor,renamed),"PRECONDITION: rename text");
            FinishRename(s,true);
        }
        strip.live.Changed();
        strip.live.Settle("the strip did not settle after the rename");
    };
    const auto columnFolder=[&](size_t column) {
        ColumnBinding bound(s,column,true);
        return ListedFolderPath(s);
    };
    {
        Regression::Scope scope("the last column");
        rename(1,L"sub",L"sub2",L"alpha");
        Check(std::filesystem::exists(strip.Path(L"alpha\\sub2")),"PRECONDITION: the folder was not renamed");
        Check(s.miller.columns.size()==3,"renaming an open column's folder closed it");
        Check(!_wcsicmp(columnFolder(2).c_str(),strip.Path(L"alpha\\sub2").c_str()),"the renamed column kept its old folder");
        Check(strip.Row(2,L"deep.txt")>=0,"the renamed column lost its rows");
    }
    {
        Regression::Scope scope("a folder above the last column");
        rename(0,L"alpha",L"alpha2",L"");
        Check(std::filesystem::exists(strip.Path(L"alpha2\\sub2")),"PRECONDITION: the folder was not renamed");
        Check(s.miller.columns.size()==3,"renaming a folder above open columns closed them");
        Check(!_wcsicmp(columnFolder(1).c_str(),strip.Path(L"alpha2").c_str()),"the renamed column kept its old folder");
        Check(!_wcsicmp(columnFolder(2).c_str(),strip.Path(L"alpha2\\sub2").c_str()),"the column below the renamed folder kept its old path");
        Check(strip.Row(2,L"deep.txt")>=0,"the column below the renamed folder lost its rows");
    }
    std::cout<<"PASS: renaming an open Miller column, or a folder above it, keeps the columns on the new path\n";
}

// While a column enters and its predecessor narrows, a point hits the column
// drawn under it (its animated edges), not the one its final width implies.
static void TestMillerHitDuringEntrance(const std::wstring& fixture) {
    using namespace MillerAudit;
    StyleFixture::Session style;
    OptionScope option(true);
    MillerOn miller;
    const auto root=MillerSequence::MakePath(fixture,L"miller-hit-entrance",2,2,200);
    for(const bool rtl:{false,true}) {
        Regression::Scope scope(rtl ? "rtl" : "ltr");
        Tab tab(root,96,rtl);
        auto& s=tab.state;
        Present(tab);
        OpenNamed(tab,0,L"d1"); tab.Settle();
        AnimationClockFixture::Freeze clock;
        AnimationClockFixture::instant.QuadPart+=Ms(10000);
        FitMillerColumns(s);
        SetHorizontalScroll(s,0.f);
        OpenNamed(tab,1,L"d2"); tab.Settle();
        Check(s.miller.columns.size()==3 && MillerColumnProgress(s,2)<1.f,"PRECONDITION: d2 is not entering");
        RECT client{}; GetClientRect(s.hwnd,&client);
        const float view=float(client.right-client.left);
        const auto toClient=[&](float from,float to,float& a,float& b) {
            from-=s.horizontalScroll; to-=s.horizontalScroll;
            a=rtl ? view-to : from; b=rtl ? view-from : to;
        };
        int sampled=0;
        for(int step=1;step<20;++step) {
            Regression::Scope at("step="+std::to_string(step));
            AnimationClockFixture::instant.QuadPart+=Ms(25);
            if(MillerColumnProgress(s,2)>=1.f) break;
            float left1=0.f,left2=0.f,opacity=0.f;
            MillerColumnPlace(s,1,left1,opacity);
            MillerColumnPlace(s,2,left2,opacity);
            const float end1=MillerColumnShownEnd(s,1), end2=MillerColumnShownEnd(s,2);
            const float final1=s.miller.columns[1].x+s.miller.columns[1].width;
            if(end1-final1<2.f || end2-left2<4.f) continue; // Nothing between the drawn and final edges.
            float a=0.f,b=0.f;
            // Column 1's drawn part past its final width.
            toClient(final1,end1,a,b);
            Check(MillerColumnAt(s,(a+b)*.5f)==1,"a point on the narrowing column hits another column");
            toClient(left2,end2,a,b);
            Check(MillerColumnAt(s,(a+b)*.5f)==2,"a point on the entering column hits another column");
            ++sampled;
        }
        Check(sampled>0,"PRECONDITION: no instant had the narrowing column wider than its final width");
    }
    std::cout<<"PASS: hit testing follows the columns' drawn edges while they move (LTR and RTL)\n";
}

// A grouped later column's presentation model carries its grouping after the
// column is listed again (a Shell refresh refills the pane).
static void TestMillerGroupedColumnModel(const std::wstring& fixture) {
    MillerParity::Pair pair(fixture,L"miller-grouped-model");
    auto& s=pair.nested.state;
    for(auto& column:s.miller.columns) column.motionStarted={};
    ShellGroupSpec grouping; grouping.enabled=true; grouping.key=PKEY_ItemTypeText; grouping.ascending=TRUE;
    ApplyMillerArrangement(s,nullptr,pair.Scope(),{SORTCOLUMN{PKEY_ItemNameDisplay,SORT_ASCENDING}},grouping);
    pair.nested.Settle("the column's grouping did not complete");
    const auto check=[&](const char* what) {
        Regression::Scope scope(what);
        ColumnBinding bound(s,1,true);
        StopRowTransition(s);
        Check(s.displayedGrouping.enabled && !s.sections.empty(),"PRECONDITION: the column is not grouped");
        Check(SameShellGroup(s.presentationModelGrouping,s.displayedGrouping),
            "a grouped column's presentation model has another grouping than it shows");
    };
    check("grouped");
    // A real new item in the column's folder lists it again; its own report
    // is delivered (SHCNF_FLUSH). A refresh report would leave Explorer's view
    // a directory handle (docs/probes/shell/new-item-directory-handle.md).
    {
        const unsigned hints=pair.nested.host.shellHints;
        ComPtr<IShellItem> folder; ComPtr<IFileOperation> operation;
        Check(SUCCEEDED(SHCreateItemFromParsingName(pair.nested.Path(L"alpha").c_str(),nullptr,IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) &&
            SUCCEEDED(operation->NewItem(folder.Get(),FILE_ATTRIBUTE_NORMAL,L"added.txt",nullptr,nullptr)) &&
            SUCCEEDED(operation->PerformOperations()),"PRECONDITION: a new item in the column's folder");
        SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
        Check(Eventually([&] {pair.nested.Pump(); return pair.nested.host.shellHints>hints;},30000),"the Shell's report never arrived");
    }
    pair.nested.Settle("the column did not list again");
    check("listed again");
    std::cout<<"PASS: a grouped Miller column's presentation model keeps its grouping across a refill\n";
}

// A grouped column listed again with the same rows and groups (returning to
// the window revalidates it) replays no grouping motion; a real change does.
static void TestMillerGroupedRelistKeepsMotion(const std::wstring& fixture) {
    MillerParity::Pair pair(fixture,L"miller-grouped-relist");
    auto& s=pair.nested.state;
    for(auto& column:s.miller.columns) column.motionStarted={};
    ShellGroupSpec grouping; grouping.enabled=true; grouping.key=PKEY_ItemTypeText; grouping.ascending=TRUE;
    ApplyMillerArrangement(s,nullptr,pair.Scope(),{SORTCOLUMN{PKEY_ItemNameDisplay,SORT_ASCENDING}},grouping);
    pair.nested.Settle("the column's grouping did not complete");
    { ColumnBinding bound(s,1,true); StopRowTransition(s);
      Check(s.displayedGrouping.enabled && !s.sections.empty(),"PRECONDITION: the column is not grouped"); }
    // The same folder listed again through the column's own request.
    {
        auto* node=FindInlineTreeScope(s,pair.Scope());
        Check(node!=nullptr,"PRECONDITION: the column has no node");
        RequestInlineTreeNode(s,*node);
    }
    pair.nested.Settle("the column did not list again");
    { ColumnBinding bound(s,1,true);
      Check(!s.rowTransitionActive,"an unchanged grouped listing replayed the grouping motion");
      StopRowTransition(s); }
    // A real new item changes the column: it moves.
    {
        const unsigned hints=pair.nested.host.shellHints;
        ComPtr<IShellItem> folder; ComPtr<IFileOperation> operation;
        Check(SUCCEEDED(SHCreateItemFromParsingName(pair.nested.Path(L"alpha").c_str(),nullptr,IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) &&
            SUCCEEDED(operation->NewItem(folder.Get(),FILE_ATTRIBUTE_NORMAL,L"added.txt",nullptr,nullptr)) &&
            SUCCEEDED(operation->PerformOperations()),"PRECONDITION: a new item in the column's folder");
        SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
        Check(Eventually([&] {pair.nested.Pump(); return pair.nested.host.shellHints>hints;},30000),"the Shell's report never arrived");
    }
    pair.nested.Settle("the column did not list the new item");
    { ColumnBinding bound(s,1,true);
      Check(s.rowTransitionActive,"a grouped column's real change did not move"); }
    std::cout<<"PASS: a grouped Miller column's unchanged revalidation keeps still; a real change moves\n";
}

// A Miller column's part of the presentation model carries its own list
// fields only; the strip-wide fields are the model's, captured once.
static void TestMillerColumnPartsListOnly(const std::wstring& fixture) {
    MillerParity::Pair pair(fixture,L"miller-parts-list-only");
    auto& s=pair.nested.state;
    pair.nested.Settle("the strip did not settle");
    const auto model=CapturePresentationModel(s);
    Check(model->active && model->miller.columns.size()>1,"PRECONDITION: the model has no Miller strip");
    Check(!model->panes.empty(),"PRECONDITION: no column parts were captured");
    for(size_t i=0;i<model->panes.size();++i) {
        const auto& part=*model->panes[i];
        Check(part.miller.columns.empty(),"a column's part carries the strip's columns");
        Check(part.columns.empty(),"a column's part carries the header columns");
    }
    // Each part still carries its own list: its rows match its bound column.
    size_t part=0;
    for(size_t column=0;column<s.millerPanes.size() && part<model->panes.size();++column) {
        if(!MillerPane(s,column)) continue;
        ColumnBinding bound(s,column);
        if(!bound.Active()) continue;
        const auto& p=*model->panes[part++];
        Check(p.total==s.total,"a column's part lost its own row count");
    }
    Check(part==model->panes.size(),"PRECONDITION: parts and bound columns differ in number");
    std::cout<<"PASS: Miller column parts carry their own list fields only\n";
}

// The column menu's sort array can outlive the hook that returned it
// (Explorer holds it): unload waits for it like any other callback object.
static void TestMillerSortArrayLifetime(const std::wstring&) {
    const unsigned before=g_callbackObjects.load();
    // The layout's interface is whatever Explorer asked for; any non-IUnknown id.
    constexpr IID iid{0x1b5e9e6d,0xa5c4,0x4f63,{0x9b,0x1d,0x4a,0x5e,0x6c,0x2b,0x7f,0x01}};
    auto* array=new ColumnSortArray(iid,{SORTCOLUMN{PKEY_ItemNameDisplay,SORT_ASCENDING}},0);
    Check(g_callbackObjects.load()==before+1,"the sort array is not counted as a live callback object");
    ComPtr<IUnknown> held;
    Check(SUCCEEDED(array->QueryInterface(IID_IUnknown,reinterpret_cast<void**>(held.GetAddressOf()))),"PRECONDITION: IUnknown");
    array->Release();
    Check(g_callbackObjects.load()==before+1,"a held sort array stopped counting before its last release");
    held.Reset();
    Check(g_callbackObjects.load()==before,"a released sort array is still counted");
    std::cout<<"PASS: the column menu's sort array holds unload until Explorer releases it\n";
}
