#pragma once
// 1.1.31: column listings prepared by the tree lane, the open folder's
// refresh while a column is bound, repeated Shell reports during a column's
// row motion, and the column menu's folder part under a namespace root.

namespace MillerRefresh {
// The mod's own completion state, keeping the row motion it started
// (Live::Settle ends motion, which these checks inspect).
inline void Settle(MillerMenu::Strip& strip,const char* what) {
    Check(Eventually([&] { strip.live.Pump(); ReceiveDirectoryResults(strip.s); ReceiveInlineTreeResults(strip.s);
        return strip.live.Idle(); },30000),what);
}
inline void ShellDelete(const std::wstring& path) {
    ComPtr<IShellItem> item; ComPtr<IFileOperation> operation;
    Check(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item))) &&
        SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
        SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) && SUCCEEDED(operation->DeleteItem(item.Get(),nullptr)) &&
        SUCCEEDED(operation->PerformOperations()),"PRECONDITION: the Shell did not delete the fixture file");
}
inline void ShellRename(const std::wstring& path,const wchar_t* name) {
    ComPtr<IShellItem> item; ComPtr<IFileOperation> operation;
    Check(SUCCEEDED(SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item))) &&
        SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
        SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) && SUCCEEDED(operation->RenameItem(item.Get(),name,nullptr)) &&
        SUCCEEDED(operation->PerformOperations()),"PRECONDITION: the Shell did not rename the fixture file");
}
// Waits for the Shell's own report of the change to reach the strip.
inline void Delivered(MillerMenu::Strip& strip) {
    const unsigned hints=strip.live.host.shellHints;
    SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
    Check(Eventually([&] { strip.live.Pump(); return strip.live.host.shellHints>hints; },30000),"the Shell's report never arrived");
}
inline bool Under(const std::wstring& path,const std::wstring& folder) {
    return path.size()>folder.size() && !_wcsnicmp(path.c_str(),folder.c_str(),folder.size()) && path[folder.size()]==L'\\';
}
inline std::set<std::wstring> FolderNames(const std::wstring& folder) {
    std::set<std::wstring> names;
    for(const auto& entry:std::filesystem::directory_iterator(folder)) names.insert(entry.path().filename().wstring());
    return names;
}
}

// A later column's rows are the tree lane's prepared listing: the column
// shares that snapshot and its path index (no copy on Explorer's thread),
// holds exactly the folder's items at its own depth, and after a change its
// rows and lookups follow the new names.
static void TestMillerColumnPreparedListing(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-prepared");
    auto& s=strip.s;
    const auto alpha=strip.Path(L"alpha");
    const auto check=[&](const char* stage) {
        Regression::Scope scope(stage);
        const auto* node=FindInlineTreeNode(s,alpha);
        Check(node && node->loaded,"PRECONDITION: the column's folder is not listed");
        ColumnBinding bound(s,1,true);
        Check(bound.Active(),"PRECONDITION: the column did not bind");
        const auto expected=MillerRefresh::FolderNames(alpha);
        std::set<std::wstring> shown;
        for(int i=0;i<s.total;++i) {
            const auto& row=s.entries[size_t(i)];
            shown.insert(row.name);
            Check(row.treeDepth==1 && !row.treeExpanded,"a column row is not laid out at its column's depth");
            Check(MillerListRow(s,row.path)==i,"the column's path index does not find its own row");
        }
        Check(shown==expected,"the column does not hold exactly its folder's items");
        Check(node->presented && node->childPathIndex,"the tree lane prepared no listing for the column");
        Check(s.presentationEntries.get()==node->presented.get(),"the column copied its rows instead of sharing the lane's snapshot");
        Check(node->presented->size()==size_t(s.total) && node->childPathIndex->size()==size_t(s.total),
            "the prepared listing does not match the column's rows");
        for(int i=0;i<s.total;++i)
            Check((*node->presented)[size_t(i)].path==s.entries[size_t(i)].path,"the shared snapshot's order is not the column's");
    };
    check("first listing");
    MillerRefresh::ShellRename(strip.Path(L"alpha\\b.txt"),L"renamed.txt");
    MillerRefresh::Delivered(strip);
    strip.live.Settle("the strip did not settle after the rename");
    check("after rename");
    {
        ColumnBinding bound(s,1,true);
        Check(MillerListRow(s,strip.Path(L"alpha\\b.txt"))<0,"the column's index still finds the old name");
        Check(MillerListRow(s,strip.Path(L"alpha\\renamed.txt"))>=0,"the column's index does not find the new name");
    }
    std::cout<<"PASS: a later column shares the lane's prepared rows and index and follows changes\n";
}

// The open folder's refresh can start while a later column is bound (a Shell
// report arriving during that column's work). Its viewport, order and motion
// baseline are the first column's own rows: no row of the bound column shows
// up in what the first column animates from, and the bound column keeps its rows.
static void TestMillerRootRefreshWhileBound(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-root-bound");
    auto& s=strip.s;
    const auto alpha=strip.Path(L"alpha");
    size_t columnRows=0;
    unsigned long long token=0;
    {
        ColumnBinding bound(s,1,true);
        Check(bound.Active() && s.total>0,"PRECONDITION: the later column did not bind");
        columnRows=size_t(s.total);
        // The production refresh, as the Shell change handler starts it.
        const auto before=s.directoryToken;
        QueueDirectoryRefresh(s,false,true);
        token=s.directoryToken;
        Check(token!=before,"the first column's refresh was not requested while a column was bound");
    }
    // The request's own result, before anything else can replace it: the
    // worker's completion (the mod's own state), read without pumping.
    std::vector<CapturedRow> captured;
    bool found=false,listed=false;
    Check(Eventually([&] {
        ExclusiveSrwLock lock(s.background->directoryLock);
        for(auto& result:s.background->directoryResults)
            if(result.hwnd==s.hwnd && result.token==token && (result.kind==DirectoryResult::Complete || result.kind==DirectoryResult::Preview)) {
                captured=result.oldViewport; found=true;
                listed=std::any_of(result.entries.begin(),result.entries.end(),
                    [&](const Entry& e) { return MillerRefresh::Under(e.path,alpha); });
            }
        return found;
    },5000),"the first column's refresh produced no result (a request built from the bound column's state)");
    // What it listed: the open folder, never the bound column's.
    Check(!listed,"the first column's refresh listed the bound column's folder");
    Check(!captured.empty(),"PRECONDITION: the refresh captured no viewport to animate from");
    for(const auto& row:captured)
        Check(!MillerRefresh::Under(row.entry.path,alpha),"the first column's refresh captured the bound column's rows");
    strip.live.Settle("the first column's refresh did not complete");
    for(const auto& e:s.entries)
        Check(!MillerRefresh::Under(e.path,alpha),"the first column took the bound column's rows");
    Check(s.miller.columns.size()==2,"the later column closed");
    {
        ColumnBinding bound(s,1,true);
        Check(size_t(s.total)==columnRows && MillerListRow(s,strip.Path(L"alpha\\a.txt"))>=0,"the bound column lost its rows");
    }
    std::cout<<"PASS: the open folder's refresh started while a column is bound captures the first column's own rows\n";
}

// A deleted file's removal animates once: the Shell's repeated report for the
// same change re-lists the column with the same rows, and the running motion
// (the deleted row's ghost included) carries on instead of starting again.
static void TestMillerRepeatedReportKeepsMotion(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-repeat-report");
    auto& s=strip.s;
    const auto victim=strip.Path(L"alpha\\a.txt");
    MillerRefresh::ShellDelete(victim);
    MillerRefresh::Delivered(strip);
    MillerRefresh::Settle(strip,"the column did not apply the delete");
    decltype(s.rowSceneRevision) revision{};
    {
        ColumnBinding bound(s,1,true);
        Check(MillerListRow(s,victim)<0,"PRECONDITION: the column did not drop the deleted file");
        Check(s.rowTransitionActive,"PRECONDITION: the delete started no motion in the column");
        Check(std::any_of(s.disappearingRows.begin(),s.disappearingRows.end(),
            [&](const CapturedRow& r) { return !_wcsicmp(r.entry.path.c_str(),victim.c_str()); }),
            "the deleted row's ghost was dropped mid-motion (a repeated Shell report restarted it)");
        revision=s.rowSceneRevision;
    }
    const auto* node=FindInlineTreeNode(s,strip.Path(L"alpha"));
    Check(node!=nullptr,"PRECONDITION: alpha is not open");
    const auto request=node->request;
    // The report Windows repeats for the change (the Recycle Bin's, a second
    // watcher's): delivered through the Shell, as the first one was.
    const unsigned hints=strip.live.host.shellHints;
    SHChangeNotify(SHCNE_DELETE,SHCNF_PATHW|SHCNF_FLUSH,victim.c_str(),nullptr);
    Check(Eventually([&] { strip.live.Pump(); return strip.live.host.shellHints>hints; },30000),"the repeated report never arrived");
    MillerRefresh::Settle(strip,"the column did not settle after the repeated report");
    // Listed again (the rows it finds are the same).
    Check(node->request!=request && node->received==node->request,"PRECONDITION: the repeated report did not list the column again");
    ColumnBinding bound(s,1,true);
    Check(s.rowTransitionActive && s.rowSceneRevision==revision,"the repeated report started the column's motion again");
    Check(std::any_of(s.disappearingRows.begin(),s.disappearingRows.end(),
        [&](const CapturedRow& r) { return !_wcsicmp(r.entry.path.c_str(),victim.c_str()); }),
        "the deleted row's ghost was dropped mid-motion");
    std::cout<<"PASS: a repeated Shell report keeps a column's running removal motion\n";
}

// A column's empty-space menu inside a view of a namespace root (This PC):
// the root folder's menu factory gives the column's folder part, the same
// menu the column's folder makes itself, and answers its own requests
// unchanged otherwise.
static void TestMillerMenuNamespaceRootPart(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-root-part");
    auto& s=strip.s;
    // This PC's classes are hooked (CRegFolder over CDrivesFolder).
    size_t reg=std::size(kColumnHostFolders),drives=reg;
    for(size_t i=0;i<std::size(kColumnHostFolders);++i) {
        if(wcsstr(kColumnHostFolders[i],L" CRegFolder::")) reg=i;
        if(wcsstr(kColumnHostFolders[i],L" CDrivesFolder::")) drives=i;
    }
    Check(reg<std::size(kColumnHostFolders) && drives<std::size(kColumnHostFolders),"This PC's menu factories are not hooked");
    // Read-only OS probe: This PC's folder object, found through Windows.
    ComPtr<IShellFolder> desktop,thisPc,column;
    PIDLIST_ABSOLUTE computer=nullptr;
    Check(SUCCEEDED(SHGetDesktopFolder(&desktop)) && SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder,0,nullptr,&computer)) &&
        SUCCEEDED(desktop->BindToObject(computer,nullptr,IID_PPV_ARGS(&thisPc))),"PRECONDITION: This PC's folder");
    CoTaskMemFree(computer);
    SharedPidl folder;
    {
        ColumnBinding bound(s,1,true);
        folder=MillerPaneIdentity(s);
    }
    Check(folder && SUCCEEDED(SHBindToObject(nullptr,folder.get(),nullptr,IID_PPV_ARGS(&column))),"PRECONDITION: the column's folder");
    const auto verbsOf=[](IShellFolder* f) {
        ComPtr<IContextMenu> menu;
        Check(SUCCEEDED(f->CreateViewObject(nullptr,IID_PPV_ARGS(&menu))) && menu,"PRECONDITION: a folder's background menu");
        auto verbs=InlineLive::MenuVerbs(menu.Get());
        std::sort(verbs.begin(),verbs.end());
        return verbs;
    };
    const auto expected=verbsOf(column.Get()),rootOwn=verbsOf(thisPc.Get());
    Check(expected!=rootOwn,"PRECONDITION: This PC's menu is not told apart from the column folder's");
    // The factory the hook stands in for: This PC's own (its vtable's
    // CreateViewObject, slot 8 of IShellFolder).
    auto& original=g_folderCreateViewObjectOriginals[reg];
    const auto previous=original;
    original=reinterpret_cast<FolderCreateViewObject_t>((*reinterpret_cast<void***>(thisPc.Get()))[8]);
    const auto through=[&](bool wanted) {
        ColumnMenu menu;
        menu.owner=s.hwnd; menu.lifetime=s.lifetimeToken; menu.token=s.token; menu.folder=folder;
        EndColumnMenu(); t_columnMenu=std::move(menu);
        ++t_columnMenuBuild;
        t_columnFolderPartWanted=wanted; t_columnFolderPartGiven=false;
        ComPtr<IContextMenu> part;
        void* out=nullptr;
        HRESULT made=E_FAIL; // The hook installed for This PC's class.
        [&]<size_t... I>(std::index_sequence<I...>) {
            ((I==reg ? (made=FolderMenuCreateHook<I>(thisPc.Get(),nullptr,IID_IContextMenu,&out),0) : 0),...);
        }(std::make_index_sequence<std::size(kColumnHostFolders)>{});
        --t_columnMenuBuild;
        const bool given=t_columnFolderPartGiven;
        t_columnFolderPartWanted=t_columnFolderPartGiven=false;
        EndColumnMenu();
        part.Attach(static_cast<IContextMenu*>(out));
        Check(SUCCEEDED(made) && part,"the root's menu factory gave no menu");
        auto verbs=InlineLive::MenuVerbs(part.Get());
        std::sort(verbs.begin(),verbs.end());
        return std::pair{given,verbs};
    };
    const auto [given,columnPart]=through(true);
    const auto [ownGiven,ownPart]=through(false);
    original=previous;
    // Handlers registered by installed apps join a folder's menu once loaded
    // (verbs named by CLSID), so the column's part holds the folder's own
    // verbs and none that only This PC's menu has.
    const auto has=[](const std::vector<std::wstring>& verbs,const std::wstring& verb) {
        return std::find(verbs.begin(),verbs.end(),verb)!=verbs.end();
    };
    const bool columnOwn=std::all_of(expected.begin(),expected.end(),[&](const auto& v) { return has(columnPart,v); }) &&
        std::none_of(rootOwn.begin(),rootOwn.end(),[&](const auto& v) { return !has(expected,v) && has(columnPart,v); });
    if(!given || !columnOwn || ownGiven || ownPart!=rootOwn) {
        const auto dump=[](const char* what,const std::vector<std::wstring>& verbs) {
            std::cout<<what<<":"; for(const auto& v:verbs) std::wcout<<L" "<<v; std::cout<<std::endl;
        };
        std::cout<<"GIVEN column="<<given<<" own="<<ownGiven<<std::endl;
        dump("EXPECTED",expected); dump("COLUMN",columnPart); dump("ROOT",rootOwn); dump("OWN",ownPart);
    }
    Check(given && columnOwn,"a column's menu under This PC did not get the column folder's part");
    Check(!ownGiven && ownPart==rootOwn,"This PC's own menu request was changed");
    std::cout<<"PASS: under This PC a column's empty-space menu carries its own folder's part\n";
}
