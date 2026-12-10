// Paths longer than MAX_PATH, against a real ExplorerBrowser. Explorer and
// this test process are not long-path aware: a plain Win32 file call with
// such a path fails unless it is given the extended-length form (\\?\).
// The Shell names a folder deeper than MAX_PATH in that form itself; the
// paths at risk are the ones the mod joins: an open folder within MAX_PATH
// whose items' paths pass it.
namespace LongPath {
// The extended-length form, made here for the fixture's own file calls.
inline std::wstring Extended(const std::wstring& path) {
    return path.starts_with(L"\\\\?\\") ? path : L"\\\\?\\" + path;
}
inline void MakeFolder(const std::wstring& path) {
    Check(CreateDirectoryW(Extended(path).c_str(),nullptr) != FALSE,"long path fixture folder");
}
inline void MakeFile(const std::wstring& path) {
    HANDLE file=CreateFileW(Extended(path).c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"long path fixture file");
    CloseHandle(file);
}
// The child folder whose path passes MAX_PATH.
inline const std::wstring kAlpha=L"alpha-"+std::wstring(60,L'l');
// fixture\name\<folders>\ just within MAX_PATH, holding
// <kAlpha>\{a.txt,b.txt,sub\{deep.txt}}, beta\, zeta.txt. Removed with the
// extended form, which the private fixture's own cleanup may not use.
struct Tree {
    std::wstring top, root, deep;
    Tree(const std::wstring& fixture,const wchar_t* name) {
        // The fixture by its long name, as the Shell spells it.
        wchar_t full[1024]{};
        const DWORD length=GetLongPathNameW(fixture.c_str(),full,ARRAYSIZE(full));
        Check(length && length<ARRAYSIZE(full),"long path fixture name");
        top=root=JoinPath(full,name);
        MakeFolder(root);
        for(int level=0;root.size()+9<MAX_PATH-40;++level) {
            root=JoinPath(root,std::wstring(8,wchar_t(L'a'+level%26)));
            MakeFolder(root);
        }
        const auto alpha=JoinPath(root,kAlpha);
        Check(root.size()<MAX_PATH-12 && alpha.size()>MAX_PATH,
            "PRECONDITION: the folder is not within MAX_PATH or its child not past it");
        Check(GetFileAttributesW(alpha.c_str())==INVALID_FILE_ATTRIBUTES,
            "PRECONDITION: this process reads long paths without the extended form (long-path aware)");
        MakeFolder(alpha);
        MakeFile(JoinPath(alpha,L"b.txt"));
        MakeFile(JoinPath(alpha,L"a.txt"));
        MakeFolder(JoinPath(alpha,L"sub"));
        MakeFile(JoinPath(alpha,L"sub\\deep.txt"));
        MakeFolder(JoinPath(root,L"beta"));
        MakeFile(JoinPath(root,L"zeta.txt"));
        // deep: a folder whose path stays past MAX_PATH in every spelling
        // (8-letter names have no shorter 8.3 alias), holding a.txt.
        deep=JoinPath(root,L"deep");
        MakeFolder(deep);
        for(int level=0;;++level) {
            wchar_t shortForm[1024]{};
            const DWORD shortLength=GetShortPathNameW(Extended(deep).c_str(),shortForm,ARRAYSIZE(shortForm));
            Check(shortLength && shortLength<ARRAYSIZE(shortForm),"long path fixture short name");
            if(shortLength>4+MAX_PATH+20) break;
            deep=JoinPath(deep,std::wstring(8,wchar_t(L'a'+level%26)));
            MakeFolder(deep);
        }
        MakeFile(JoinPath(deep,L"a.txt"));
    }
    ~Tree() {
        std::error_code ignored;
        std::filesystem::remove_all(Extended(top),ignored);
    }
};
// An existing item's identity (the Shell parses a long path).
inline OwnedPidl Identity(const std::wstring& path) {
    PIDLIST_ABSOLUTE raw=nullptr;
    Check(SUCCEEDED(SHParseDisplayName(path.c_str(),nullptr,&raw,0,nullptr)),"long item identity");
    return OwnedPidl(raw);
}
// An item's own report, as Explorer sends it for its file operations,
// delivered (SHCNF_FLUSH) and received by the view.
inline void Report(InlineLive::Live& live,LONG event,PCIDLIST_ABSOLUTE item,PCIDLIST_ABSOLUTE renamed=nullptr) {
    const unsigned before=live.host.shellHints;
    SHChangeNotify(event,SHCNF_IDLIST|SHCNF_FLUSH,item,renamed);
    Check(Eventually([&] {live.Pump(); return live.host.shellHints>before;},30000),"the Shell's item report never arrived");
}
// The open folder, by the Shell's plain spelling (within MAX_PATH).
inline void Opened(InlineLive::Live& live) {
    live.Settle("the folder did not list");
    Check(!live.state.folderPath.starts_with(L"\\\\?\\") && live.state.folderPath==live.root,
        "PRECONDITION: the Shell did not name the open folder by its plain path");
    Check(live.Row(kAlpha)>=0 && live.Row(L"beta")>=0 && live.Row(L"zeta.txt")>=0,
        "PRECONDITION: the open folder did not list its items");
}
} // namespace LongPath

// A folder past MAX_PATH, under an open folder within it, lists its items as
// an expanded folder, as a Miller column and as the open folder.
static void TestLongPathListing(const std::wstring& fixture) {
    using LongPath::kAlpha;
    LongPath::Tree tree(fixture,L"long-listing");
    {
        InlineLive::Live live(tree.root,4);
        auto& s=live.state;
        LongPath::Opened(live);
        live.Open(kAlpha);
        Check(live.Row(kAlpha+L"\\a.txt")>=0 && live.Row(kAlpha+L"\\b.txt")>=0 && live.Row(kAlpha+L"\\sub")>=0,
            "an expanded folder past MAX_PATH did not list its items");
        live.Open(kAlpha+L"\\sub");
        Check(live.Row(kAlpha+L"\\sub\\deep.txt")>=0,"an expanded folder past MAX_PATH did not list its folder's items");
        // The same folder as a Miller column.
        live.Toggle(kAlpha); live.Settle("collapse");
        const bool previous=g_millerColumns.exchange(true);
        struct Restore { bool value; ~Restore() { g_millerColumns=value; } } restore{previous};
        AnimationClockFixture::Freeze clock;
        ApplyViewLayout(s,{FVM_LIST,16},false,true);
        FinishColumnTransition(s); StopRowTransition(s);
        Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
        int row=-1;
        {
            ColumnBinding bound(s,0,true);
            for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].name==kAlpha) row=i;
        }
        Check(row>=0,"PRECONDITION: the long folder is not in the first column");
        OpenMillerFolder(s,0,row);
        live.Settle("the Miller column did not list");
        Check(s.miller.columns.size()==2,"PRECONDITION: the long folder did not open a column");
        std::vector<std::wstring> names;
        {
            ColumnBinding bound(s,1,true);
            for(int i=0;i<s.total;++i) names.push_back(s.entries[size_t(i)].name);
        }
        std::sort(names.begin(),names.end());
        Check(names==std::vector<std::wstring>{L"a.txt",L"b.txt",L"sub"},
            "a Miller column past MAX_PATH did not list its items");
    }
    {
        // The folder past MAX_PATH as the open folder.
        InlineLive::Live live(JoinPath(tree.root,kAlpha),3);
        live.Settle("the folder past MAX_PATH did not list");
        // The Shell may name it by its 8.3 short form (within MAX_PATH);
        // never by the extended form.
        Check(!live.state.folderPath.starts_with(L"\\\\?\\"),"the open folder past MAX_PATH is named by its \\\\?\\ form");
        live.root=live.state.folderPath;
        Check(live.Row(L"a.txt")>=0 && live.Row(L"b.txt")>=0 && live.Row(L"sub")>=0,
            "the open folder past MAX_PATH did not list its items");
    }
    {
        // A folder past MAX_PATH in every spelling as the open folder: the
        // Shell names it in the extended form; the mod keeps the plain one.
        InlineLive::Live live(tree.deep,1);
        live.Settle("the deep folder did not list");
        Check(live.state.folderPath==tree.deep,"the open folder past MAX_PATH is not named by its plain path");
        Check(live.Row(L"a.txt")>=0,"the open folder past MAX_PATH in every spelling did not list its items");
    }
    std::cout<<"PASS: a folder past MAX_PATH lists its items as an expanded folder, a Miller column and the open folder\n";
}

// In an expanded folder past MAX_PATH, an item made, renamed and deleted
// shows, changes and leaves; the file system's spelling and the type of its
// items are read.
static void TestLongPathChanges(const std::wstring& fixture) {
    using LongPath::kAlpha;
    LongPath::Tree tree(fixture,L"long-changes");
    {
        InlineLive::Live live(tree.root,4);
        LongPath::Opened(live);
        live.Open(kAlpha);
        const auto item=live.Path(kAlpha+L"\\a.txt");
        Check(item.size()>MAX_PATH,"PRECONDITION: the item's path is within MAX_PATH");
        Check(DiskSpellingOf(item)==DiskSpelling::Exact,
            "the file system's spelling of an item past MAX_PATH was not read");
        Check(DiskSpellingOf(live.Path(kAlpha+L"\\A.txt"))==DiskSpelling::OtherCase,
            "another case of an item past MAX_PATH was not told apart");
        Check(DiskSpellingOf(live.Path(kAlpha+L"\\missing.txt"))==DiskSpelling::Missing,
            "a missing item past MAX_PATH was not reported missing");
        // The Shell's type for the name alone (the file is not read).
        SHFILEINFOW expected{};
        Check(SHGetFileInfoW(L"a.txt",FILE_ATTRIBUTE_NORMAL,&expected,sizeof(expected),
            SHGFI_USEFILEATTRIBUTES|SHGFI_TYPENAME) && expected.szTypeName[0],"PRECONDITION: the Shell's type of a .txt name");
        std::map<std::wstring,std::wstring> types;
        Check(GetTypeName(types,item,false)==expected.szTypeName,"the type of an item past MAX_PATH was not read");
        const auto made=live.Path(kAlpha+L"\\made.txt"), renamed=live.Path(kAlpha+L"\\renamed.txt");
        LongPath::MakeFile(made);
        const auto madeIdentity=LongPath::Identity(made);
        LongPath::Report(live,SHCNE_CREATE,madeIdentity.get());
        live.Settled([&] {return live.Row(kAlpha+L"\\made.txt")>=0;},"an item made in a folder past MAX_PATH did not show");
        Check(MoveFileW(LongPath::Extended(made).c_str(),LongPath::Extended(renamed).c_str()) != FALSE,"long path rename");
        const auto renamedIdentity=LongPath::Identity(renamed);
        LongPath::Report(live,SHCNE_RENAMEITEM,madeIdentity.get(),renamedIdentity.get());
        live.Settled([&] {return live.Row(kAlpha+L"\\made.txt")<0 && live.Row(kAlpha+L"\\renamed.txt")>=0;},
            "an item renamed in a folder past MAX_PATH did not change");
        Check(DeleteFileW(LongPath::Extended(renamed).c_str()) != FALSE,"long path delete");
        LongPath::Report(live,SHCNE_DELETE,renamedIdentity.get());
        live.Settled([&] {return live.Row(kAlpha+L"\\renamed.txt")<0;},"an item deleted in a folder past MAX_PATH did not leave");
    }
    std::cout<<"PASS: items made, renamed and deleted in a folder past MAX_PATH show, change and leave\n";
}
