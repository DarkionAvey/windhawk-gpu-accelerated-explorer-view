// Archives and Shell namespace folders expanded inline (1.1.26): whatever
// opens as a folder at the top level expands in place and lists what the Shell
// lists for it. Private fixtures only: a stored .zip written here and a
// private library saved in the fixture folder. Expectations come from the
// Shell's own enumeration and the folder opened directly, never the mod's.
namespace InlineNamespace {
using namespace InlineLive;

// A stored (uncompressed) zip archive: local headers, central directory, end
// record. CRC-32 is computed here (IEEE polynomial).
inline unsigned Crc32(const std::string& data) {
    unsigned crc=0xFFFFFFFFu;
    for(unsigned char byte:data) {
        crc^=byte;
        for(int bit=0;bit<8;++bit) crc=(crc>>1)^(0xEDB88320u & (0u-(crc&1u)));
    }
    return ~crc;
}
inline void WriteZip(const std::wstring& path,const std::vector<std::pair<std::string,std::string>>& files) {
    std::string out,directory;
    const auto u16=[](std::string& s,unsigned v) {s.push_back(char(v&255)); s.push_back(char((v>>8)&255));};
    const auto u32=[&](std::string& s,unsigned v) {u16(s,v&0xFFFF); u16(s,v>>16);};
    for(const auto& [name,data]:files) {
        const unsigned offset=unsigned(out.size()), crc=Crc32(data), size=unsigned(data.size());
        u32(out,0x04034b50); u16(out,10); u16(out,0); u16(out,0); u16(out,0); u16(out,0x21);
        u32(out,crc); u32(out,size); u32(out,size); u16(out,unsigned(name.size())); u16(out,0);
        out+=name; out+=data;
        u32(directory,0x02014b50); u16(directory,20); u16(directory,10); u16(directory,0); u16(directory,0);
        u16(directory,0); u16(directory,0x21); u32(directory,crc); u32(directory,size); u32(directory,size);
        u16(directory,unsigned(name.size())); u16(directory,0); u16(directory,0); u16(directory,0); u16(directory,0);
        u32(directory,0); u32(directory,offset); directory+=name;
    }
    const unsigned start=unsigned(out.size());
    out+=directory;
    u32(out,0x06054b50); u16(out,0); u16(out,0); u16(out,unsigned(files.size())); u16(out,unsigned(files.size()));
    u32(out,unsigned(directory.size())); u32(out,start); u16(out,0);
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"private archive");
    DWORD written=0;
    Check(WriteFile(file,out.data(),DWORD(out.size()),&written,nullptr) && written==out.size(),"private archive content");
    CloseHandle(file);
}
// What the Shell lists in a folder (its own enumeration), by display name.
inline std::vector<std::wstring> ShellNames(PCIDLIST_ABSOLUTE folder,SIGDN form=SIGDN_NORMALDISPLAY) {
    ComPtr<IShellItem> item; ComPtr<IEnumShellItems> items;
    Check(SUCCEEDED(SHCreateItemFromIDList(folder,IID_PPV_ARGS(&item))) &&
        SUCCEEDED(item->BindToHandler(nullptr,BHID_EnumItems,IID_PPV_ARGS(&items))),"the Shell's own enumeration");
    std::vector<std::wstring> names;
    for(ComPtr<IShellItem> child; items->Next(1,&child,nullptr)==S_OK; child.Reset()) {
        PWSTR name=nullptr;
        if(SUCCEEDED(child->GetDisplayName(form,&name))) names.emplace_back(name);
        CoTaskMemFree(name);
    }
    return names;
}
inline std::vector<std::wstring> Sorted(std::vector<std::wstring> names) {
    for(auto& n:names) CharLowerBuffW(n.data(),DWORD(n.size()));
    std::sort(names.begin(),names.end()); return names;
}
// The rows listed directly under row `owner` (one level deeper).
inline std::vector<int> ChildRows(const ViewState& s,int owner) {
    std::vector<int> rows;
    const int depth=s.entries[size_t(owner)].treeDepth;
    for(int i=owner+1;i<s.total && s.entries[size_t(i)].treeDepth>depth;++i)
        if(s.entries[size_t(i)].treeDepth==depth+1) rows.push_back(i);
    return rows;
}
// The names the rows show (EntryLabel), compared with the Shell's own
// display names: both follow this account's extension setting.
inline std::vector<std::wstring> ChildNames(const ViewState& s,int owner) {
    std::vector<std::wstring> names;
    for(int row:ChildRows(s,owner)) names.push_back(EntryLabel(s.entries[size_t(row)]));
    return names;
}
// The child whose own name is `name`: the Shell's parsing name of its item
// (an archive's or a library's), else its path's leaf. Never its displayed
// name, which leaves out an extension this account hides.
inline std::wstring OwnName(const Entry& e) {
    std::wstring own;
    PWSTR parsing=nullptr;
    if(e.shellIdentity && SUCCEEDED(SHGetNameFromIDList(e.shellIdentity.get(),SIGDN_PARENTRELATIVEPARSING,&parsing)) && parsing)
        own=parsing;
    CoTaskMemFree(parsing);
    return own.empty() ? std::wstring(PathFindFileNameW(e.path.c_str())) : own;
}
inline int ChildNamed(const ViewState& s,int owner,const wchar_t* name) {
    for(int row:ChildRows(s,owner))
        if(!_wcsicmp(OwnName(s.entries[size_t(row)]).c_str(),name)) return row;
    return -1;
}
inline OwnedPidl Parse(const std::wstring& path) {
    PIDLIST_ABSOLUTE raw=nullptr;
    Check(SUCCEEDED(SHParseDisplayName(path.c_str(),nullptr,&raw,0,nullptr)) && raw,"parse a fixture item");
    return OwnedPidl(raw);
}
// The archive's row, which the Shell must browse as a folder on this PC.
inline int ArchiveRow(Live& live,const wchar_t* relative) {
    const int row=live.Row(relative);
    Check(row>=0,"PRECONDITION: the archive is listed");
    Check(InlineTreeExpandable(live.state.entries[size_t(row)]),
        "PRECONDITION: this PC's .zip association does not browse archives as folders");
    return row;
}
// Expands a row that has no file path of its own (a namespace item) and waits
// for the mod's completion state.
inline void Expand(Live& live,int row,const char* what) {
    ToggleInlineFolder(live.state,row);
    live.Settle(what);
}
} // namespace InlineNamespace

// An archive expands in place and lists exactly what the Shell lists for it;
// a folder inside it nests; its items keep their Shell identity (open, drag);
// its branch line answers hover; a change inside it lists it again; and it
// matches the archive opened directly in Explorer.
static void TestInlineDirsLiveNamespaceArchive(const std::wstring& fixture) {
    using namespace InlineNamespace;
    const auto root=MakeTree(fixture,L"live-ns-archive");
    const auto zip=JoinPath(root,L"pack.zip");
    WriteZip(zip,{{"one.txt","1"},{"two.txt","22"},{"dir/three.txt","333"}});
    ModifierFixture::Session modifiers;
    Live live(root,-1); // Count from Explorer (it lists the archive too).
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    int archive=ArchiveRow(live,L"pack.zip");
    Check(!s.entries[size_t(archive)].folder,"PRECONDITION: the archive is a file");
    const auto archiveId=Parse(zip);
    {
        Regression::Scope scope("listing");
        Expand(live,archive,"the archive did not list");
        archive=live.Row(L"pack.zip");
        const auto listed=ChildNames(s,archive);
        if(Sorted(listed)!=Sorted(ShellNames(archiveId.get())))
            for(const auto& n:listed) std::cout<<"  listed "<<Narrow(n)<<std::endl;
        Check(Sorted(listed)==Sorted(ShellNames(archiveId.get())),"the expanded archive does not list what the Shell lists");
        for(int row:ChildRows(s,archive))
            Check(s.entries[size_t(row)].shellIdentity!=nullptr,"an archive item has no Shell identity");
    }
    {
        Regression::Scope scope("nested folder");
        const int dir=ChildNamed(s,archive,L"dir");
        Check(dir>=0 && InlineTreeExpandable(s.entries[size_t(dir)]),"the archive's folder is not expandable");
        Expand(live,dir,"the archive's folder did not list");
        const int nested=ChildNamed(s,live.Row(L"pack.zip"),L"dir");
        Check(ChildNamed(s,nested,L"three.txt")>=0,"the archive's folder did not show its item");
        const int item=ChildNamed(s,nested,L"three.txt");
        OwnedPidl id(InlineRowItemId(s.entries[size_t(item)]));
        Check(id && ILIsParent(archiveId.get(),id.get(),FALSE),"an archive item does not resolve to its Shell item (open, menus, drag)");
        // Its branch line: hovering it lights the lines of the rows it spans.
        const auto visual=LayoutRowVisual(s,item,1.f);
        const int y=int(visual.top+visual.height*.5f);
        bool lit=false;
        RECT client{}; GetClientRect(s.hwnd,&client);
        for(int x=0;x<client.right && !lit;++x) {
            const POINT p{x,y};
            if(InlineTreeBranchAt(s,p)<0) continue;
            UpdateInlineTreeBranchHover(s,p);
            lit=s.inlineGuideHotFirst>=0 && item>s.inlineGuideHotFirst && item<=s.inlineGuideHotLast;
        }
        Check(lit,"hovering an archive item's branch line does not light it");
        UpdateInlineTreeBranchHover(s,POINT{},false);
    }
    {
        Regression::Scope scope("change inside the archive");
        // The archive file is rewritten with one more item (as an archiver saves
        // it: a new file replacing the old), and the Shell reports the update.
        const auto staged=JoinPath(root,L"pack.new");
        WriteZip(staged,{{"one.txt","1"},{"two.txt","22"},{"dir/three.txt","333"},{"four.txt","4444"}});
        Check(MoveFileExW(staged.c_str(),zip.c_str(),MOVEFILE_REPLACE_EXISTING),"replace the archive");
        {
            // The items' own (parsing) names: display names leave out an
            // extension this account hides.
            const auto shell=ShellNames(archiveId.get(),SIGDN_PARENTRELATIVEPARSING);
            Check(std::find(shell.begin(),shell.end(),std::wstring(L"four.txt"))!=shell.end(),"PRECONDITION: the Shell lists the rewritten archive");
        }
        // The Shell's report for the archive file, delivered now (FLUSH).
        SHChangeNotify(SHCNE_UPDATEITEM,SHCNF_IDLIST|SHCNF_FLUSH,archiveId.get(),nullptr);
        live.Settle("the archive did not list again");
        if(ChildNamed(s,live.Row(L"pack.zip"),L"four.txt")<0) {
            const auto shell=ShellNames(archiveId.get(),SIGDN_PARENTRELATIVEPARSING);
            std::cout<<"ARCHIVE shell lists four.txt="<<(std::find(shell.begin(),shell.end(),L"four.txt")!=shell.end())<<std::endl;
            std::cout<<"ARCHIVE folder="<<Narrow(s.folderPath)<<" tree-folder="<<Narrow(s.inlineTreeFolder)<<" active="<<InlineTreeActive(s)
                <<" remembered="<<s.inlineTreeMemory.size()<<" rows="<<s.total<<" root="<<s.rootTotal<<std::endl;
            for(const auto& node:s.inlineTree)
                std::cout<<"  node "<<Narrow(node.path)<<" shell="<<node.shell<<" identity="<<(node.identity!=nullptr)
                    <<" watched="<<(node.registration!=nullptr)<<" request="<<node.request<<" received="<<node.received<<std::endl;
        }
        Check(ChildNamed(s,live.Row(L"pack.zip"),L"four.txt")>=0,"a change inside the expanded archive did not show");
    }
    {
        Regression::Scope scope("collapse");
        ToggleInlineFolder(s,live.Row(L"pack.zip"));
        live.Settle("collapse");
        Check(s.inlineTree.empty(),"collapsing the archive kept its nested folder expanded");
        Check(s.total==s.rootTotal,"the archive's items stayed after collapsing it");
    }
    {
        Regression::Scope scope("parity with the archive opened directly");
        Expand(live,live.Row(L"pack.zip"),"the archive did not list again");
        const auto inside=ChildNames(s,live.Row(L"pack.zip"));
        Live open(zip,int(inside.size()));
        open.Settle("the archive opened directly did not list");
        std::vector<std::wstring> own;
        for(const auto& e:open.state.entries) own.push_back(EntryLabel(e));
        Check(Sorted(inside)==Sorted(own),"the expanded archive lists differently from the archive opened directly");
    }
    std::cout<<"PASS: an archive expands in place with the Shell's items, nests, keeps identities, answers hover, follows changes and matches the archive opened directly\n";
}

// The same folder shown in two places (inside an expanded folder and inside a
// library) is two independent rows: expanding one never expands, turns the
// arrow of or keeps the busy indicator on the other; each place lists its own
// items; selection stays with the place it was made in.
static void TestInlineDirsLiveNamespaceSameItemTwice(const std::wstring& fixture) {
    using namespace InlineNamespace;
    const auto root=MakeTree(fixture,L"live-ns-twice");
    const auto alpha=JoinPath(root,L"alpha");
    {
        ComPtr<IShellLibrary> library; ComPtr<IShellItem> folder,into,saved;
        Check(SUCCEEDED(SHCreateLibrary(IID_PPV_ARGS(&library))) &&
            SUCCEEDED(SHCreateItemFromParsingName(alpha.c_str(),nullptr,IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(library->AddFolder(folder.Get())) &&
            SUCCEEDED(SHCreateItemFromParsingName(root.c_str(),nullptr,IID_PPV_ARGS(&into))) &&
            SUCCEEDED(library->Save(into.Get(),L"lib",LSF_FAILIFTHERE,&saved)),"a private library in the fixture");
    }
    ModifierFixture::Session modifiers;
    Live live(root,-1); // Count from Explorer (it lists the archive too).
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    const auto libraryRow=[&] {
        for(int i=0;i<s.total;++i)
            if(!s.entries[size_t(i)].treeDepth && s.entries[size_t(i)].path.ends_with(L".library-ms")) return i;
        return -1;
    };
    Check(libraryRow()>=0 && InlineTreeExpandable(s.entries[size_t(libraryRow())]),"PRECONDITION: the library is listed and expandable");
    // A library lists its folders' contents merged: alpha's items show inside
    // the library and inside alpha itself. alpha\sub is the item in two places.
    live.Open(L"alpha");
    Expand(live,libraryRow(),"the library did not list");
    const auto placedSub=[&] {return ChildNamed(s,libraryRow(),L"sub");};
    const auto rootSub=[&] {return ChildNamed(s,live.Row(L"alpha"),L"sub");};
    if(placedSub()<0) for(const auto& n:ChildNames(s,libraryRow())) std::cout<<"  library lists "<<Narrow(n)<<std::endl;
    Check(placedSub()>=0 && rootSub()>=0 && s.entries[size_t(placedSub())].path==s.entries[size_t(rootSub())].path,
        "PRECONDITION: alpha/sub shows inside the library and inside alpha");
    LARGE_INTEGER later{}; QueryPerformanceCounter(&later); later.QuadPart+=LONGLONG(s.qpcFrequency*10.);
    {
        Regression::Scope scope("expand inside the library");
        Expand(live,placedSub(),"sub inside the library did not list");
        Check(s.entries[size_t(placedSub())].treeExpanded && !s.entries[size_t(rootSub())].treeExpanded,
            "expanding sub inside the library expanded the other sub");
        Check(ChildNamed(s,placedSub(),L"deep.txt")>=0,"sub inside the library did not show its items");
        Check(std::all_of(s.inlineTree.begin(),s.inlineTree.end(),[](const auto& node) {return node.loaded;}),
            "a listing never reached its node (busy indicator stuck)");
        Check(InlineTreeChevronTurn(s,rootSub(),s.entries[size_t(rootSub())].path,false,later)==0.f &&
            InlineTreeChevronTurn(s,placedSub(),s.entries[size_t(placedSub())].path,true,later)==1.f,
            "the other sub's arrow turned");
        Check(!InlineTreeSpinnerFor(s,rootSub(),s.entries[size_t(rootSub())].path),"the other sub shows a busy indicator");
        Check(InlineTreeLastExpandedRow(s)==placedSub(),"the folder expanded last is the other sub");
    }
    {
        Regression::Scope scope("both expanded, then one collapsed");
        Expand(live,rootSub(),"sub inside alpha did not list");
        Check(ChildNamed(s,rootSub(),L"deep.txt")>=0 && ChildNamed(s,placedSub(),L"deep.txt")>=0,"each sub lists its own items");
        // Select deep.txt inside alpha's sub, then rebuild the rows.
        SelectWithModifiers(s,ChildNamed(s,rootSub(),L"deep.txt"),false,false);
        RegraftInlineTree(s,true); StopRowTransition(s);
        const int selected=ChildNamed(s,rootSub(),L"deep.txt"), other=ChildNamed(s,placedSub(),L"deep.txt");
        Check(s.selectedFlags[size_t(selected)] && !s.selectedFlags[size_t(other)] && s.selected==selected,
            "after a rebuild the selection moved to the same item in the other place");
        Expand(live,placedSub(),"collapse sub inside the library");
        Check(!s.entries[size_t(placedSub())].treeExpanded && s.entries[size_t(rootSub())].treeExpanded &&
            ChildNamed(s,rootSub(),L"deep.txt")>=0,"collapsing one sub collapsed the other");
    }
    // (CheckConsistent assumes each path shows once; here one shows twice by design.)
    Check(s.total==int(s.entries.size()) && s.selectedFlags.size()==s.entries.size(),"rows, total and selection flags disagree");
    std::cout<<"PASS: the same folder in two places expands, turns, loads and keeps its selection independently\n";
}

// Dropping onto an archive is the same wherever it shows: at the top level,
// inside an expanded folder, and onto an item inside the expanded archive
// (which drops into the archive). Explorer's own drop targets answer.
static void TestInlineDirsLiveNamespaceDropTargets(const std::wstring& fixture) {
    using namespace InlineNamespace;
    const auto root=MakeTree(fixture,L"live-ns-drop");
    WriteZip(JoinPath(root,L"pack.zip"),{{"one.txt","1"}});
    WriteZip(JoinPath(JoinPath(root,L"alpha"),L"inner.zip"),{{"two.txt","2"}});
    ModifierFixture::Session modifiers;
    Live live(root,-1); // Count from Explorer (it lists the archive too).
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    InitializeShellDragDrop(s);
    Check(s.shellOleInitialized,"PRECONDITION: drag and drop unavailable");
    ArchiveRow(live,L"pack.zip");
    live.Open(L"alpha");
    Expand(live,live.Row(L"pack.zip"),"the archive did not list");
    ComPtr<IShellItem> source; ComPtr<IDataObject> data;
    Check(SUCCEEDED(SHCreateItemFromParsingName(live.Path(L"zeta.txt").c_str(),nullptr,IID_PPV_ARGS(&source))) &&
        SUCCEEDED(source->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&data))),"a dragged fixture file");
    ComPtr<IDropTarget> bridge; bridge.Attach(new ShellDropBridge(s.hwnd));
    const auto effectAt=[&](int row) {
        const auto visual=LayoutRowVisual(s,row,1.f);
        const auto item=LayoutItem(s,visual);
        POINT p=ClientX(s,(item.text.left+item.text.right)*.5f,visual.top+visual.height*.5f);
        ClientToScreen(s.hwnd,&p);
        DWORD effect=DROPEFFECT_COPY|DROPEFFECT_MOVE;
        Check(SUCCEEDED(bridge->DragEnter(data.Get(),MK_LBUTTON,POINTL{p.x,p.y},&effect)),"drag enter");
        effect=DROPEFFECT_COPY|DROPEFFECT_MOVE;
        Check(SUCCEEDED(bridge->DragOver(MK_LBUTTON,POINTL{p.x,p.y},&effect)),"drag over");
        bridge->DragLeave();
        return effect;
    };
    const int top=live.Row(L"pack.zip"), nested=live.Row(L"alpha\\inner.zip");
    Check(nested>=0,"PRECONDITION: the archive inside alpha is shown");
    const int inside=ChildNamed(s,top,L"one.txt");
    Check(inside>=0,"PRECONDITION: the archive's item is shown");
    const DWORD atTop=effectAt(top), atNested=effectAt(nested), atItem=effectAt(inside);
    std::cout<<"PROFILE drop effects top="<<atTop<<" nested="<<atNested<<" item="<<atItem<<std::endl;
    Check(atTop!=DROPEFFECT_NONE,"PRECONDITION: Explorer accepts drops onto an archive");
    Check(atNested==atTop,"an archive inside an expanded folder takes drops differently from one at the top level");
    Check(atItem!=DROPEFFECT_NONE,"an item inside an expanded archive does not take drops into the archive");
    std::cout<<"PASS: archives take drops the same at the top level, inside expanded folders and through their items\n";
}

// Uncontended timing: listing an archive expanded inline costs about what the
// same archive costs opened directly (both through the mod's own lanes).
static void TestInlineDirsLiveNamespaceTiming(const std::wstring& fixture) {
    using namespace InlineNamespace;
    Regression::Claim(Regression::QuietCpu,"uncontended archive listing timings");
    const auto root=MakeTree(fixture,L"live-ns-timing");
    std::vector<std::pair<std::string,std::string>> files;
    for(int i=0;i<2000;++i) files.emplace_back("item"+std::to_string(i)+".txt",std::to_string(i));
    const auto zip=JoinPath(root,L"big.zip");
    WriteZip(zip,files);
    const auto ms=[](LARGE_INTEGER from) {
        LARGE_INTEGER now{},frequency{}; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&frequency);
        return 1000.*double(now.QuadPart-from.QuadPart)/double(frequency.QuadPart);
    };
    std::vector<double> inlineTimes,directTimes;
    {
        Live live(root,-1); // Count from Explorer (it lists the archive too).
        ArchiveRow(live,L"big.zip");
        for(int pass=0;pass<3;++pass) {
            LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
            Expand(live,live.Row(L"big.zip"),"the archive did not list");
            inlineTimes.push_back(ms(started));
            Check(ChildRows(live.state,live.Row(L"big.zip")).size()==files.size(),"the archive did not list every item");
            ToggleInlineFolder(live.state,live.Row(L"big.zip")); live.Settle("collapse");
        }
    }
    for(int pass=0;pass<3;++pass) {
        LARGE_INTEGER started{}; QueryPerformanceCounter(&started);
        Live open(zip,int(files.size()));
        open.Settle("the archive opened directly did not list");
        directTimes.push_back(ms(started));
    }
    std::sort(inlineTimes.begin(),inlineTimes.end()); std::sort(directTimes.begin(),directTimes.end());
    std::cout<<"PROFILE archive-listing inline-ms="<<inlineTimes[1]<<" direct-ms="<<directTimes[1]<<std::endl;
    // Opening includes the browser's own navigation; expanding must not cost more.
    Check(inlineTimes[1]<=1.5*directTimes[1],"expanding an archive costs more than opening it");
    std::cout<<"PASS: an archive lists inline in about the time it takes to open it\n";
}
// A library's view (as Libraries > Desktop is) lists its locations' items by
// the Shell's display names, which hide a shortcut's .lnk. Renaming one
// renames that item (its own identity), as Explorer does; a single rename
// once parsed the display name and failed with "file not found", and a batch
// rename took the extension from it. A private library saved in the fixture.
static void TestLibraryLocationRenameShortcut(const std::wstring& fixture) {
    using namespace InlineNamespace;
    const auto root=JoinPath(fixture,L"library-rename");
    InlineDirs::MakeFolder(root);
    const auto location=JoinPath(root,L"location");
    InlineDirs::MakeFolder(location);
    const auto target=JoinPath(location,L"target.txt");
    InlineDirs::MakeFile(target);
    const auto makeShortcut=[&](const wchar_t* name) {
        ComPtr<IShellLinkW> link; ComPtr<IPersistFile> file;
        Check(SUCCEEDED(CoCreateInstance(CLSID_ShellLink,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&link))) &&
            SUCCEEDED(link->SetPath(target.c_str())) && SUCCEEDED(link.As(&file)) &&
            SUCCEEDED(file->Save(JoinPath(location,name).c_str(),TRUE)),"a private shortcut");
    };
    makeShortcut(L"one.txt - Shortcut.lnk");
    makeShortcut(L"two.txt - Shortcut.lnk");
    makeShortcut(L"three.txt - Shortcut.lnk");
    OwnedPidl library;
    {
        ComPtr<IShellLibrary> created; ComPtr<IShellItem> folder,into,saved;
        Check(SUCCEEDED(SHCreateLibrary(IID_PPV_ARGS(&created))) &&
            SUCCEEDED(SHCreateItemFromParsingName(location.c_str(),nullptr,IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(created->AddFolder(folder.Get())) &&
            SUCCEEDED(SHCreateItemFromParsingName(root.c_str(),nullptr,IID_PPV_ARGS(&into))) &&
            SUCCEEDED(created->Save(into.Get(),L"lib",LSF_FAILIFTHERE,&saved)),"a private library in the fixture");
        PIDLIST_ABSOLUTE raw=nullptr;
        Check(SUCCEEDED(SHGetIDListFromObject(saved.Get(),&raw)) && raw,"the library's identity");
        library.reset(raw);
    }
    ModifierFixture::Session modifiers;
    Live live(root,-1);
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    live.host.NavigateIdentity(library.get(),4);
    live.Settle("the library did not list");
    live.root=location; // Rows are the location's items.
    const int one=live.Row(L"one.txt - Shortcut.lnk");
    Check(one>=0 && s.entries[size_t(one)].shellIdentity,"PRECONDITION: the library's rows are not the Shell's own items");
    Check(_wcsicmp(s.entries[size_t(one)].name.c_str(),L"one.txt - Shortcut.lnk")!=0,
        "PRECONDITION: the row's name is its file name (the case renamed by parsing it)");
    RenameSet(live,{L"one.txt - Shortcut.lnk"},RenameText(live.Path(L"one.txt - Shortcut.lnk"),L"single.lnk").c_str());
    Check(std::filesystem::exists(JoinPath(location,L"single.lnk")) &&
        !std::filesystem::exists(JoinPath(location,L"one.txt - Shortcut.lnk")),
        "a shortcut shown in a library was not renamed");
    // The mod's own batch rename (items inside an expanded folder): each
    // keeps its own extension (.lnk), not one from its display name. The
    // library expanded inline from its parent folder.
    live.host.Navigate(root,-1);
    live.Settle("the fixture folder did not list");
    live.root=root;
    int libraryRow=-1;
    for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].path.ends_with(L".library-ms")) libraryRow=i;
    Check(libraryRow>=0 && InlineTreeExpandable(s.entries[size_t(libraryRow)]),"PRECONDITION: the library is listed and expandable");
    Expand(live,libraryRow,"the library did not list inline");
    RenameSet(live,{L"location\\two.txt - Shortcut.lnk",L"location\\three.txt - Shortcut.lnk"},L"batch");
    std::vector<std::wstring> names;
    for(const auto& item:std::filesystem::directory_iterator(location)) names.push_back(item.path().filename().wstring());
    std::sort(names.begin(),names.end());
    const std::vector<std::wstring> expected{L"batch (1).lnk",L"batch (2).lnk",L"single.lnk",L"target.txt"};
    if(names!=expected) for(const auto& n:names) std::wcout<<L"CASE on disk: "<<n<<std::endl;
    Check(names==expected,"a batch rename of shortcuts shown in a library named them wrongly");
    std::cout<<"PASS: shortcuts shown in a library rename by their own identity, keeping .lnk\n";
}
