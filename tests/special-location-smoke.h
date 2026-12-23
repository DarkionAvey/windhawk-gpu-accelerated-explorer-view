// Ordinary folders shown under a virtual root (a library, This PC) behave as
// under a filesystem root: their rows follow the Shell's own reports for
// renames, new items, moves and deletions, and each listing matches the
// Shell's own enumeration of that folder. Real IFileOperation work in private
// fixtures; reports are delivered with SHCNF_FLUSH and received here, never
// made up. A library saved in the fixture is the virtual root: its locations
// are fixture folders, so no user data is read or changed.
namespace SpecialLocation {
using namespace InlineLive;
using InlineNamespace::ChildNames;
using InlineNamespace::ChildNamed;
using InlineNamespace::Parse;
using InlineNamespace::ShellNames;
using InlineNamespace::Sorted;

// A library in `root` whose locations are the given fixture folders.
inline std::wstring SaveLibrary(const std::wstring& root,std::initializer_list<std::wstring> folders) {
    ComPtr<IShellLibrary> library; ComPtr<IShellItem> into,saved;
    Check(SUCCEEDED(SHCreateLibrary(IID_PPV_ARGS(&library))),"PRECONDITION: a private library");
    for(const auto& path:folders) {
        ComPtr<IShellItem> folder;
        Check(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(library->AddFolder(folder.Get())),"PRECONDITION: a library location");
    }
    Check(SUCCEEDED(SHCreateItemFromParsingName(root.c_str(),nullptr,IID_PPV_ARGS(&into))) &&
        SUCCEEDED(library->Save(into.Get(),L"lib",LSF_FAILIFTHERE,&saved)),"PRECONDITION: save the library");
    PWSTR path=nullptr;
    Check(SUCCEEDED(saved->GetDisplayName(SIGDN_FILESYSPATH,&path)) && path,"PRECONDITION: the library's file");
    std::wstring result=path; CoTaskMemFree(path);
    return result;
}
inline int RowAt(const ViewState& s,const std::wstring& path) {
    for(int i=0;i<s.total;++i) if(!_wcsicmp(s.entries[size_t(i)].path.c_str(),path.c_str())) return i;
    return -1;
}
// One synchronous Shell operation, then its own reports delivered and the
// mod's completion state reached. No refresh of any folder is forced.
// reported=false: the Shell sends the open folder no report of its own (a
// profile folder's change is not reported below This PC; another program's
// change in Temp would be taken for it), so the mod must see it by its watch.
template<class Queue> void Perform(Live& live,const char* what,Queue queue,bool reported=true) {
    Regression::Scope scope(what);
    ComPtr<IFileOperation> operation;
    Check(SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
        SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)),"PRECONDITION: the Shell operation");
    queue(operation.Get());
    const unsigned hints=live.host.shellHints;
    Check(SUCCEEDED(operation->PerformOperations()),"PRECONDITION: the Shell did not perform the operation");
    BOOL aborted=FALSE; operation->GetAnyOperationsAborted(&aborted);
    Check(!aborted,"PRECONDITION: the Shell aborted the operation");
    SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
    if(!reported) { live.Changed(); return; }
    Check(Eventually([&] {live.Pump(); return live.host.shellHints>hints;},30000),"the Shell's report never arrived");
    live.Settle("the view did not settle after the Shell's report");
}
inline ComPtr<IShellItem> Item(const std::wstring& path) {
    ComPtr<IShellItem> item;
    Check(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item))),"PRECONDITION: a fixture item");
    return item;
}
// Rename, create, move out and delete (permanently: FOF_NO_UI without
// FOF_ALLOWUNDO, so the user's Recycle Bin is untouched) inside `folder`,
// each judged once against the Shell's own enumeration through `listed`.
template<class Listed> void ChangeAndCompare(Live& live,const std::wstring& folder,const std::wstring& away,Listed listed) {
    const auto compare=[&](const char* what) {
        const auto shown=Sorted(listed()), shell=Sorted(ShellNames(Parse(folder).get()));
        if(shown!=shell) {
            for(const auto& n:shown) std::cout<<"  shown "<<Narrow(n)<<std::endl;
            for(const auto& n:shell) std::cout<<"  shell "<<Narrow(n)<<std::endl;
        }
        Check(shown==shell,what);
    };
    compare("the folder lists differently from the Shell before any change");
    Perform(live,"rename",[&](IFileOperation* op) {
        Check(SUCCEEDED(op->RenameItem(Item(JoinPath(folder,L"deep.txt")).Get(),L"deep2.txt",nullptr)),"PRECONDITION: queue the rename");
    });
    compare("after a rename the folder lists differently from the Shell");
    Perform(live,"create",[&](IFileOperation* op) {
        Check(SUCCEEDED(op->NewItem(Item(folder).Get(),FILE_ATTRIBUTE_NORMAL,L"made.txt",nullptr,nullptr)),"PRECONDITION: queue the new item");
    });
    compare("after a new item the folder lists differently from the Shell");
    Perform(live,"move out",[&](IFileOperation* op) {
        Check(SUCCEEDED(op->MoveItem(Item(JoinPath(folder,L"deep2.txt")).Get(),Item(away).Get(),nullptr,nullptr)),"PRECONDITION: queue the move");
    });
    compare("after a move out the folder lists differently from the Shell");
    Perform(live,"delete",[&](IFileOperation* op) {
        Check(SUCCEEDED(op->DeleteItem(Item(JoinPath(folder,L"made.txt")).Get(),nullptr)),"PRECONDITION: queue the delete");
    });
    compare("after a delete the folder lists differently from the Shell");
}
} // namespace SpecialLocation

// A library as the open folder: a folder expanded from it follows the Shell's
// reports, and its children's Type and Date modified resolve as Explorer's.
static void TestLibraryInlineChanges(const std::wstring& fixture) {
    using namespace SpecialLocation;
    const auto root=MakeTree(fixture,L"special-library-inline");
    const auto alpha=JoinPath(root,L"alpha"), sub=JoinPath(alpha,L"sub");
    Live live(SaveLibrary(root,{alpha,JoinPath(root,L"gamma")}),-1);
    auto& s=live.state;
    Check(s.folderPath.ends_with(L".library-ms"),"PRECONDITION: the open folder is not the library");
    Check(RowAt(s,sub)>=0,"PRECONDITION: the library does not list alpha's folder");
    InlineNamespace::Expand(live,RowAt(s,sub),"the folder in the library did not list");
    {
        Regression::Scope scope("Type and Date modified of a child");
        const int child=ChildNamed(s,RowAt(s,sub),L"deep.txt");
        Check(child>=0,"PRECONDITION: the child is not shown");
        ComPtr<IShellItem2> item;
        Check(SUCCEEDED(SHCreateItemFromParsingName(JoinPath(sub,L"deep.txt").c_str(),nullptr,IID_PPV_ARGS(&item))),"PRECONDITION: the child's Shell item");
        for(const PROPERTYKEY& key:{PKEY_ItemTypeText,PKEY_DateModified}) {
            const bool shown=std::any_of(s.columns.begin(),s.columns.end(),[&](const ExplorerColumn& c) {return SameProperty(c.key,key);});
            if(!shown) continue; // The library's view shows only its own column set.
            PROPVARIANT value{}; PWSTR text=nullptr; std::wstring expected;
            if(SUCCEEDED(item->GetProperty(key,&value)) && SUCCEEDED(PSFormatForDisplayAlloc(key,value,PDFF_DEFAULT,&text)) && text)
                expected=text;
            CoTaskMemFree(text); PropVariantClear(&value);
            QueueVisibleDetails(s);
            live.Until([&] {const int row=ChildNamed(s,RowAt(s,sub),L"deep.txt"); return row>=0 && s.entries[size_t(row)].detailsReady;},
                "the child's details never completed");
            const auto& entry=s.entries[size_t(ChildNamed(s,RowAt(s,sub),L"deep.txt"))];
            const auto cell=std::find_if(entry.cells.begin(),entry.cells.end(),[&](const ColumnCell& c) {return SameProperty(c.key,key);});
            Check(!expected.empty() && cell!=entry.cells.end() && cell->text==expected,
                "a child's column value under a library differs from the Shell's");
        }
    }
    ChangeAndCompare(live,sub,JoinPath(root,L"beta"),[&] {
        const int row=RowAt(s,sub);
        Check(row>=0 && s.entries[size_t(row)].treeExpanded,"the expanded folder collapsed or left the library");
        return ChildNames(s,row);
    });
    std::cout<<"PASS: a folder expanded from a library follows the Shell's reports and shows Explorer's values\n";
}

// A library as the open folder in Miller columns: a later column follows the
// Shell's reports for its folder.
static void TestLibraryMillerChanges(const std::wstring& fixture) {
    using namespace SpecialLocation;
    const auto root=MakeTree(fixture,L"special-library-miller");
    const auto alpha=JoinPath(root,L"alpha"), sub=JoinPath(alpha,L"sub");
    struct MillerOption { bool previous=g_millerColumns.exchange(true); ~MillerOption() { g_millerColumns=previous; } } miller;
    AnimationClockFixture::Freeze clock;
    Live live(SaveLibrary(root,{alpha}),-1);
    auto& s=live.state;
    ApplyViewLayout(s,{FVM_LIST,16},false,true);
    FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
    const int row=RowAt(s,sub);
    Check(row>=0,"PRECONDITION: the library does not list alpha's folder");
    OpenMillerFolder(s,0,row);
    live.Settle("the folder's column did not list");
    Check(s.miller.columns.size()==2,"PRECONDITION: the folder did not open a column");
    ChangeAndCompare(live,sub,JoinPath(root,L"beta"),[&] {
        Check(s.miller.columns.size()==2,"the folder's column closed");
        ColumnBinding bound(s,1,true);
        std::vector<std::wstring> names;
        for(int i=0;i<s.total;++i) names.push_back(s.entries[size_t(i)].name);
        return names;
    });
    std::cout<<"PASS: a Miller column opened from a library follows the Shell's reports\n";
}

// This PC as the open folder: the fixture is reached by expanding its drive
// and every folder down to it (real folders are only read). A rename and a
// delete there follow the Shell's reports, and the drive row's own update
// (its free space changes) keeps the expanded rows.
static void TestThisPcExpandedChanges(const std::wstring& fixture) {
    using namespace SpecialLocation;
    const auto root=MakeTree(fixture,L"special-this-pc");
    wchar_t longPath[MAX_PATH*2]{};
    Check(GetLongPathNameW(JoinPath(root,L"alpha").c_str(),longPath,ARRAYSIZE(longPath))>0,"PRECONDITION: the fixture's long path");
    const std::wstring alpha=longPath;
    // This PC's own Shell ID (FOLDERID_ComputerFolder), not a fixed string.
    PIDLIST_ABSOLUTE computer=nullptr;
    Check(SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder,0,nullptr,&computer)) && computer,"PRECONDITION: This PC");
    OwnedPidl computerId(computer);
    PWSTR parsing=nullptr;
    Check(SUCCEEDED(SHGetNameFromIDList(computer,SIGDN_DESKTOPABSOLUTEPARSING,&parsing)) && parsing,"PRECONDITION: This PC's parsing name");
    const std::wstring thisPc=parsing; CoTaskMemFree(parsing);
    // The way to the fixture runs through the user's profile, whose folders
    // (AppData) may be hidden: show hidden items in this process only, so the
    // walk does not depend on them. Windows' own setting is not changed.
    StyleFixture::Session style; StyleFixture::showHidden=true;
    Live live(thisPc,-1);
    auto& s=live.state;
    Check(s.thisPcGpu,"PRECONDITION: This PC did not open as This PC");
    Check(s.visibility.showHidden,"PRECONDITION: the view does not show hidden items in this process");
    // The folders above the fixture are the machine's own: every process writes
    // into Temp, so the view may never be done listing them. The fixture's own
    // folders must be.
    const auto own=InlineTreeParent(alpha);
    live.shared=[own](const std::wstring& path) { return _wcsnicmp(path.c_str(),own.c_str(),own.size())!=0; };
    // Its drive, then each folder down to alpha.
    std::wstring path=alpha.substr(0,3); // "X:\"
    int row=RowAt(s,path);
    Check(row>=0,"PRECONDITION: the fixture's drive is not listed in This PC");
    InlineNamespace::Expand(live,row,"the drive did not list");
    for(size_t at=3;at<alpha.size();) {
        const size_t slash=alpha.find(L'\\',at);
        path=alpha.substr(0,slash==std::wstring::npos ? alpha.size() : slash);
        row=RowAt(s,path);
        if(row<0) { std::wcout<<L"WAY missing "<<path<<L" rows="<<s.entries.size()<<std::endl; for(const auto& e:s.entries) std::wcout<<L"  "<<e.treeDepth<<L" "<<e.path<<std::endl; }
        Check(row>=0,"PRECONDITION: a folder on the way to the fixture is not listed");
        InlineNamespace::Expand(live,row,"a folder on the way to the fixture did not list");
        at=slash==std::wstring::npos ? alpha.size() : slash+1;
    }
    const auto listed=[&] {
        const int owner=RowAt(s,alpha);
        Check(owner>=0 && s.entries[size_t(owner)].treeExpanded,"the expanded fixture folder collapsed or left This PC");
        Check(s.entries[size_t(RowAt(s,alpha.substr(0,3)))].treeExpanded,"the drive collapsed");
        return ChildNames(s,owner);
    };
    const auto compare=[&](const char* what) {
        const auto shown=Sorted(listed()), shell=Sorted(ShellNames(Parse(alpha).get()));
        if(shown!=shell) {
            for(const auto& n:shown) std::cout<<"  shown "<<Narrow(n)<<std::endl;
            for(const auto& n:shell) std::cout<<"  shell "<<Narrow(n)<<std::endl;
        }
        Check(shown==shell,what);
    };
    compare("the fixture lists differently from the Shell under This PC");
    Perform(live,"rename",[&](IFileOperation* op) {
        Check(SUCCEEDED(op->RenameItem(Item(JoinPath(alpha,L"a.txt")).Get(),L"a2.txt",nullptr)),"PRECONDITION: queue the rename");
    },false);
    compare("after a rename under This PC the folder lists differently from the Shell");
    Perform(live,"delete",[&](IFileOperation* op) {
        Check(SUCCEEDED(op->DeleteItem(Item(JoinPath(alpha,L"a2.txt")).Get(),nullptr)),"PRECONDITION: queue the delete");
    },false);
    compare("after a delete under This PC the folder lists differently from the Shell");
    // By another program: no report is sent.
    const auto made=JoinPath(alpha,L"made.txt"), named=JoinPath(alpha,L"named.txt");
    InlineDirs::MakeFile(made); live.Changed();
    compare("a file another program made under This PC did not show");
    Check(MoveFileW(made.c_str(),named.c_str()),"PRECONDITION: rename the file"); live.Changed();
    compare("a file another program renamed under This PC did not change");
    Check(DeleteFileW(named.c_str()),"PRECONDITION: delete the file"); live.Changed();
    compare("a file another program deleted under This PC stayed");
    // The watch holds no folder between the drive and alpha: each can be renamed.
    const auto renamedRoot=JoinPath(fixture,L"special-this-pc-renamed");
    Check(MoveFileW(root.c_str(),renamedRoot.c_str()),"a folder above an expanded one could not be renamed");
    Check(MoveFileW(renamedRoot.c_str(),root.c_str()),"a folder above an expanded one could not be renamed back");
    live.Changed();
    std::cout<<"PASS: folders expanded down from This PC follow the Shell's reports and stay expanded\n";
}
