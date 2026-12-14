// Listing and refresh: what a relisting or a Shell item report leaves shown.
// Private fixture folders listed by the tab's own workers (InlineDirs::Tab).
namespace ListingRefresh {
using namespace InlineDirs;

inline void Append(const std::wstring& path, DWORD bytes) {
    HANDLE file=CreateFileW(path.c_str(),FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"listing fixture append");
    std::vector<char> data(bytes,'x'); DWORD written=0;
    Check(WriteFile(file,data.data(),bytes,&written,nullptr) && written==bytes,"listing fixture size");
    CloseHandle(file);
}
inline ULONGLONG DiskSize(const std::wstring& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    Check(GetFileAttributesExW(path.c_str(),GetFileExInfoStandard,&data),"listing fixture facts");
    return (ULONGLONG(data.nFileSizeHigh)<<32)|data.nFileSizeLow;
}
inline void UseSizeColumn(ViewState& s) {
    ExplorerColumn name; name.key=PKEY_FileName; name.width=300;
    ExplorerColumn size; size.key=PKEY_Size; size.width=150;
    s.columns={name,size};
    UpdateColumns(s); InvalidateDetailJobs(s);
}
// Every visible row's details read for the current columns (the mod's own
// completion state).
inline void ReadVisibleDetails(ViewState& s,const char* what) {
    QueueVisibleDetails(s);
    Check(Eventually([&] {
        ReceiveDirectoryResults(s); QueueVisibleDetails(s);
        for(int i:VisibleItemRows(s,0.f)) {
            const auto& e=s.entries[size_t(i)];
            if(!e.detailsReady || e.columnEpoch!=s.columnEpoch) return false;
        }
        return true;
    }),what);
}
// Denies listing a folder to this process's user until destroyed.
struct DenyListing {
    std::wstring path; PACL original=nullptr, denied=nullptr; PSECURITY_DESCRIPTOR descriptor=nullptr;
    explicit DenyListing(std::wstring folder) : path(std::move(folder)) {
        Check(GetNamedSecurityInfoW(path.c_str(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,
            nullptr,nullptr,&original,nullptr,&descriptor)==ERROR_SUCCESS,"read fixture ACL");
        HANDLE token=nullptr;
        Check(OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token),"process token");
        DWORD size=0; GetTokenInformation(token,TokenUser,nullptr,0,&size);
        std::vector<BYTE> user(size);
        Check(GetTokenInformation(token,TokenUser,user.data(),size,&size),"token user");
        CloseHandle(token);
        EXPLICIT_ACCESSW deny{};
        deny.grfAccessPermissions=FILE_LIST_DIRECTORY;
        deny.grfAccessMode=DENY_ACCESS;
        deny.Trustee.TrusteeForm=TRUSTEE_IS_SID;
        deny.Trustee.TrusteeType=TRUSTEE_IS_USER;
        deny.Trustee.ptstrName=reinterpret_cast<LPWSTR>(reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid);
        Check(SetEntriesInAclW(1,&deny,original,&denied)==ERROR_SUCCESS,"deny entry");
        Check(SetNamedSecurityInfoW(path.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,
            nullptr,nullptr,denied,nullptr)==ERROR_SUCCESS,"apply deny entry");
    }
    ~DenyListing() {
        SetNamedSecurityInfoW(path.data(),SE_FILE_OBJECT,DACL_SECURITY_INFORMATION,nullptr,nullptr,original,nullptr);
        LocalFree(denied); LocalFree(descriptor);
    }
};
inline ViewState::InlineTreeNode& Node(ViewState& s,const std::wstring& path) {
    auto* node=FindInlineTreeNode(s,path);
    Check(node!=nullptr,"PRECONDITION: the folder is not expanded");
    return *node;
}
} // namespace ListingRefresh

// More item reports than the queue keeps one by one (a burst) still renew
// the files' listed size: every visible row reads its facts again, as a
// single report does.
static void TestListingBurstRefreshesFacts(const std::wstring& fixture) {
    using namespace ListingRefresh;
    StyleFixture::Session style;
    const auto root=JoinPath(fixture,L"listing-burst");
    MakeFolder(root);
    constexpr int kFiles=int(kMaxCoalescedShellItems)+4;
    std::vector<std::wstring> files;
    for(int i=0;i<kFiles;++i) {
        wchar_t name[16]; swprintf_s(name,L"f%02d.txt",i);
        files.push_back(JoinPath(root,name));
        MakeFile(files.back()); Append(files.back(),10);
    }
    Tab tab(root,96);
    auto& s=tab.state;
    UseSizeColumn(s);
    ReadVisibleDetails(s,"the first details were not read (hung)");
    const auto visible=VisibleItemRows(s,0.f);
    Check(!visible.empty(),"PRECONDITION: no row is visible");
    for(int i:visible) Check(s.entries[size_t(i)].byteSize==10,"PRECONDITION: the listed size is not the file's");
    // Every file grows; the Shell reports each one.
    for(const auto& file:files) Append(file,5000);
    for(const auto& file:files) QueueShellItemUpdate(s,file);
    Check(s.shellItemOverflow,"PRECONDITION: the reports did not overflow the item queue");
    FlushShellChangeHints(s,GetTickCount64()+kShellVisualCoalesceMs+1);
    ReadVisibleDetails(s,"the details after the burst were not read (hung)");
    int stale=0;
    for(int i:visible) {
        const auto& e=s.entries[size_t(i)];
        if(e.byteSize!=DiskSize(e.path)) ++stale;
    }
    if(stale) std::cout<<"CASE rows still showing the old size: "<<stale<<" of "<<visible.size()<<std::endl;
    Check(!stale,"a burst of item reports left the visible rows' sizes stale");
    std::cout<<"PASS: a burst of item reports renews every visible row's listed size\n";
}

// An expanded folder whose relisting fails (here: listing denied) keeps the
// rows it showed; an unreadable folder is not an empty one.
static void TestInlineRelistFailureKeepsRows(const std::wstring& fixture) {
    using namespace ListingRefresh;
    StyleFixture::Session style;
    OptionScope option(true);
    const auto root=MakeTree(fixture,L"inline-relist-failure");
    const auto alpha=JoinPath(root,L"alpha");
    Tab tab(root,96);
    auto& s=tab.state;
    tab.Toggle(L"alpha");
    Check(tab.Row(L"a.txt")>=0 && tab.Row(L"b.txt")>=0,"PRECONDITION: alpha's files are not listed");
    {
        DenyListing deny(alpha);
        RequestInlineTreeNode(s,Node(s,alpha));
        tab.Settle();
        Check(Node(s,alpha).received==Node(s,alpha).request,"PRECONDITION: the relisting did not complete");
        const bool kept=tab.Row(L"a.txt")>=0 && tab.Row(L"b.txt")>=0 && tab.Row(L"sub")>=0;
        Check(kept,"a failed relisting emptied the expanded folder");
    }
    std::cout<<"PASS: an expanded folder whose relisting fails keeps its rows\n";
}

// A relisting that finds the same items, with only an attribute changed,
// gives the row its new attributes.
static void TestInlineRelistTakesAttributes(const std::wstring& fixture) {
    using namespace ListingRefresh;
    StyleFixture::Session style;
    OptionScope option(true);
    const auto root=MakeTree(fixture,L"inline-relist-attributes");
    const auto alpha=JoinPath(root,L"alpha");
    const auto file=JoinPath(alpha,L"a.txt");
    Tab tab(root,96);
    auto& s=tab.state;
    tab.Toggle(L"alpha");
    const int row=tab.Row(L"a.txt");
    Check(row>=0 && !(s.entries[size_t(row)].attributes&FILE_ATTRIBUTE_READONLY),"PRECONDITION: a.txt is listed writable");
    const DWORD before=GetFileAttributesW(file.c_str());
    Check(SetFileAttributesW(file.c_str(),before|FILE_ATTRIBUTE_READONLY),"set read-only");
    struct Restore { std::wstring path; DWORD attributes; ~Restore() { SetFileAttributesW(path.c_str(),attributes); } }
        restore{file,before};
    const DWORD expected=GetFileAttributesW(file.c_str());
    RequestInlineTreeNode(s,Node(s,alpha));
    tab.Settle();
    const int now=tab.Row(L"a.txt");
    Check(now>=0,"a.txt left the listing");
    if(s.entries[size_t(now)].attributes!=expected)
        std::cout<<"CASE attributes shown=0x"<<std::hex<<s.entries[size_t(now)].attributes<<" disk=0x"<<expected<<std::dec<<std::endl;
    Check(s.entries[size_t(now)].attributes==expected,"a relisting with only an attribute changed kept the old attributes");
    std::cout<<"PASS: a relisting with only an attribute changed updates the row\n";
}

// A Shell item report for a file listed in a Miller column renews that row
// (its artwork), as it does for the open folder's own rows.
static void TestMillerItemUpdate(const std::wstring& fixture) {
    using namespace ListingRefresh;
    StyleFixture::Session style;
    OptionScope option(true);
    struct MillerOption {
        bool previous=g_millerColumns.exchange(true);
        ~MillerOption() { g_millerColumns=previous; }
    } miller;
    const auto root=MakeTree(fixture,L"miller-item-update");
    const auto file=JoinPath(JoinPath(root,L"alpha"),L"a.txt");
    Tab tab(root,96);
    auto& s=tab.state;
    ApplyViewLayout(s,{FVM_LIST,16},false,true);
    FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
    int alpha=-1;
    {
        ColumnBinding bound(s,0,true);
        alpha=tab.Row(L"alpha");
    }
    Check(alpha>=0,"PRECONDITION: alpha is not listed");
    OpenMillerFolder(s,0,alpha);
    tab.Settle();
    Check(s.miller.columns.size()==2,"PRECONDITION: alpha did not open a column");
    Check(GpuRowForNativePath(s,file)<0,"PRECONDITION: the view's own list holds the column's file");
    // The row's artwork as resolved (what an extraction leaves).
    std::wstring key;
    {
        ColumnBinding bound(s,1,true);
        const int row=GpuRowForNativePath(s,file);
        Check(row>=0,"PRECONDITION: the column does not list a.txt");
        std::wstring lookup; bool attrs=false;
        key=IconKey(s.entries[size_t(row)],lookup,attrs);
    }
    auto& record=s.icons[key];
    record.resolved=true; record.needsRefresh=false; record.pending=false;
    QueueShellItemUpdate(s,file);
    FlushShellChangeHints(s,GetTickCount64()+kShellVisualCoalesceMs+1);
    const auto now=s.icons.find(key);
    Check(now==s.icons.end() || !now->second.resolved || now->second.needsRefresh,
        "an item report for a file in a Miller column left its row current");
    std::cout<<"PASS: an item report for a file in a Miller column renews its row\n";
}
