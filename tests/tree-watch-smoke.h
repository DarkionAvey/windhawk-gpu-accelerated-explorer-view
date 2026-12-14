#pragma once
// Expanded folders and Miller columns follow every change on disk. The changes
// are real file operations; no test here sends a report of its own.

namespace TreeWatchFixture {
using InlineLive::Live;
using InlineLive::MakeFile;
using InlineLive::MakeFolder;

// Where Windows' change reports come from a program or the Shell: "deaf" ends
// the tab's own subscription to them, as when none arrives.
inline void Deafen(ViewState& s) {
    Check(s.directoryWatch && s.directoryWatch->registration,"PRECONDITION: the tab has no Shell registration to end");
    Check(SHChangeNotifyDeregister(std::exchange(s.directoryWatch->registration,0)),"PRECONDITION: end the Shell registration");
}
// What the disk holds in each shown expanded folder is what the view shows.
inline void CheckLikeDisk(Live& live,const char* what) {
    Regression::Scope scope(what);
    for(const auto& node:live.state.inlineTree) {
        std::set<std::wstring> disk,shown;
        for(const auto& item:std::filesystem::directory_iterator(node.path)) disk.insert(item.path().wstring());
        for(const auto& row:live.state.entries)
            if(row.treeDepth && InlineTreeParent(row.path)==node.path) shown.insert(row.path);
        if(disk!=shown) {
            std::wcout<<L"FOLDER "<<node.path<<std::endl;
            for(const auto& path:disk) if(!shown.contains(path)) std::wcout<<L"  not shown "<<path<<std::endl;
            for(const auto& path:shown) if(!disk.contains(path)) std::wcout<<L"  stale "<<path<<std::endl;
        }
        Check(disk==shown,"an expanded folder does not show what the disk holds");
    }
    live.CheckConsistent(what);
}
inline void Grow(const std::wstring& path,DWORD bytes) {
    const HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Check(file!=INVALID_HANDLE_VALUE,"PRECONDITION: open the file to grow");
    const std::string data(bytes,'x'); DWORD written=0;
    Check(WriteFile(file,data.data(),bytes,&written,nullptr) && written==bytes,"PRECONDITION: grow the file");
    CloseHandle(file);
}
inline void Move(const std::wstring& from,const std::wstring& to) {
    Check(MoveFileW(from.c_str(),to.c_str()),"PRECONDITION: the item was not renamed or moved on disk");
}
// A junction, as `mklink /J` makes it.
inline void MakeJunction(const std::wstring& link,const std::wstring& target) {
    MakeFolder(link);
    const HANDLE folder=CreateFileW(link.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    Check(folder!=INVALID_HANDLE_VALUE,"PRECONDITION: open the junction's folder");
    const std::wstring substitute=L"\\??\\"+target;
    struct Header { ULONG tag; USHORT length,reserved,substituteAt,substituteSize,printAt,printSize; };
    const size_t names=(substitute.size()+target.size()+2)*sizeof(wchar_t);
    std::vector<BYTE> data(sizeof(Header)+names);
    Header header{IO_REPARSE_TAG_MOUNT_POINT,USHORT(8+names),0,0,USHORT(substitute.size()*sizeof(wchar_t)),
        USHORT((substitute.size()+1)*sizeof(wchar_t)),USHORT(target.size()*sizeof(wchar_t))};
    static_assert(sizeof(Header)==16);
    memcpy(data.data(),&header,sizeof header);
    memcpy(data.data()+sizeof header,substitute.c_str(),(substitute.size()+1)*sizeof(wchar_t));
    memcpy(data.data()+sizeof header+(substitute.size()+1)*sizeof(wchar_t),target.c_str(),(target.size()+1)*sizeof(wchar_t));
    DWORD bytes=0;
    const bool made=DeviceIoControl(folder,FSCTL_SET_REPARSE_POINT,data.data(),DWORD(data.size()),nullptr,0,&bytes,nullptr);
    CloseHandle(folder);
    Check(made,"PRECONDITION: the junction was not made");
}
} // namespace TreeWatchFixture

// Every kind of change, in a folder ten levels down, in another branch and in
// between: each shows, whether Windows reports it or not.
static void TestTreeWatchEveryChange(const std::wstring& fixture,bool reports) {
    using namespace TreeWatchFixture;
    const auto root=InlineLive::MakeTree(fixture,reports ? L"tree-watch-reported" : L"tree-watch-unreported");
    std::wstring deep=L"alpha\\sub";
    std::vector<std::wstring> levels{L"alpha",deep};
    for(int level=3;level<=10;++level) {
        deep+=L"\\level"+std::to_wstring(level);
        MakeFolder(JoinPath(root,deep));
        levels.push_back(deep);
    }
    MakeFile(JoinPath(root,deep+L"\\kept.txt"));
    Live live(root,4);
    auto& s=live.state;
    for(const auto& level:levels) live.Open(level);
    live.Open(L"gamma"); live.Open(L"gamma\\inner");
    live.Changed();
    if(!reports) Deafen(s);
    const auto at=[&](const std::wstring& relative) { return live.Path(relative); };
    const auto step=[&](const char* what,auto change) {
        Regression::Scope scope(what);
        change();
        live.Changed();
        CheckLikeDisk(live,what);
    };
    step("a file made ten levels down",[&] { MakeFile(at(deep+L"\\new.txt")); });
    step("a folder made",[&] { MakeFolder(at(deep+L"\\New folder")); });
    step("a file renamed",[&] { Move(at(deep+L"\\new.txt"),at(deep+L"\\renamed.txt")); });
    step("a folder renamed",[&] { Move(at(deep+L"\\New folder"),at(deep+L"\\Named folder")); });
    step("a file deleted",[&] { Check(DeleteFileW(at(deep+L"\\renamed.txt").c_str()),"delete"); });
    step("a folder deleted",[&] { Check(RemoveDirectoryW(at(deep+L"\\Named folder").c_str()),"delete folder"); });
    step("changes in two branches and between them",[&] {
        MakeFile(at(deep+L"\\x.txt")); MakeFile(at(L"gamma\\inner\\y.txt")); MakeFile(at(L"alpha\\z.txt"));
    });
    step("a file moved to another branch",[&] { Move(at(deep+L"\\x.txt"),at(L"gamma\\inner\\x.txt")); });
    step("a file replaced by a save",[&] {
        MakeFile(at(L"gamma\\c.tmp"));
        Check(MoveFileExW(at(L"gamma\\c.tmp").c_str(),at(L"gamma\\c.txt").c_str(),MOVEFILE_REPLACE_EXISTING),"replace");
    });
    step("many changes at once",[&] {
        const std::wstring name(40,L'n');
        for(int i=0;i<1500;++i) MakeFile(at(deep+L"\\"+name+std::to_wstring(i)));
        for(int i=0;i<1499;++i) Check(DeleteFileW(at(deep+L"\\"+name+std::to_wstring(i)).c_str()),"delete one of many");
    });
    step("a file grown",[&] { Grow(at(deep+L"\\kept.txt"),5000); });
    Check(s.entries[size_t(live.Row(deep+L"\\kept.txt"))].byteSize==5000,"the grown file kept its old size");
    // A folder between the open folder and the expanded ones: the watch does
    // not hold it, and everything in it stays expanded under its new name.
    live.SelectOnly({(deep+L"\\kept.txt").c_str()});
    step("an expanded folder renamed above the others",[&] { Move(at(L"alpha"),at(L"alpha renamed")); });
    const auto moved=L"alpha renamed"+deep.substr(5);
    Check(FindInlineTreeNode(s,at(moved)) && live.Row(moved+L"\\kept.txt")>=0,"a folder inside the renamed folder collapsed");
    Check(s.selected==live.Row(moved+L"\\kept.txt"),"the selected item lost its selection when a folder above it was renamed");
    step("a file made after that rename",[&] { MakeFile(at(moved+L"\\later.txt")); });
    step("an expanded folder deleted with its contents",[&] { std::filesystem::remove_all(at(L"gamma")); });
    Check(!FindInlineTreeNode(s,at(L"gamma")) && !FindInlineTreeNode(s,at(L"gamma\\inner")) && live.Row(L"gamma")<0,
        "a deleted expanded folder stayed");
    std::cout<<"PASS: every kind of change in expanded folders shows "<<(reports ? "with" : "without")<<" Windows' reports\n";
}

// The same through the Shell, as Explorer does it: New, rename, delete to the
// Recycle Bin, move, then Undo of nothing else: the file system decides.
static void TestTreeWatchShellOperations(const std::wstring& fixture) {
    using namespace TreeWatchFixture;
    const auto root=InlineLive::MakeTree(fixture,L"tree-watch-shell");
    Live live(root,4);
    live.Open(L"alpha"); live.Open(L"alpha\\sub"); live.Open(L"gamma");
    live.Changed();
    Regression::Claim(Regression::RecycleBin,"the Shell's delete recycles the fixture items");
    struct Purge { std::wstring root; ~Purge() { try { RecycledFixtureItems(root,true); } catch(...) {} } } purge{root};
    const auto item=[&](const std::wstring& relative) {
        ComPtr<IShellItem> found;
        Check(SUCCEEDED(SHCreateItemFromParsingName(live.Path(relative).c_str(),nullptr,IID_PPV_ARGS(&found))),"PRECONDITION: Shell item");
        return found;
    };
    const auto perform=[&](const char* what,DWORD flags,auto queue) {
        ComPtr<IFileOperation> operation;
        Check(SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI|flags)) && SUCCEEDED(queue(operation.Get())) &&
            SUCCEEDED(operation->PerformOperations()),"PRECONDITION: the Shell did not perform the operation");
        live.Changed();
        CheckLikeDisk(live,what);
    };
    perform("New folder",0,[&](IFileOperation* op) {
        return op->NewItem(item(L"alpha\\sub").Get(),FILE_ATTRIBUTE_DIRECTORY,L"New folder",nullptr,nullptr); });
    perform("rename",0,[&](IFileOperation* op) { return op->RenameItem(item(L"alpha\\sub\\deep.txt").Get(),L"deeper.txt",nullptr); });
    perform("delete a folder to the Recycle Bin",FOFX_RECYCLEONDELETE,[&](IFileOperation* op) {
        return op->DeleteItem(item(L"alpha\\sub\\New folder").Get(),nullptr); });
    Check(RecycledFixtureItems(root,false)==1,"PRECONDITION: the folder did not go to the Recycle Bin");
    perform("delete a file to the Recycle Bin",FOFX_RECYCLEONDELETE,[&](IFileOperation* op) {
        return op->DeleteItem(item(L"alpha\\a.txt").Get(),nullptr); });
    perform("move",0,[&](IFileOperation* op) {
        return op->MoveItem(item(L"alpha\\b.txt").Get(),item(L"gamma").Get(),nullptr,nullptr); });
    perform("delete an expanded folder to the Recycle Bin",FOFX_RECYCLEONDELETE,[&](IFileOperation* op) {
        return op->DeleteItem(item(L"alpha\\sub").Get(),nullptr); });
    Check(!FindInlineTreeNode(live.state,live.Path(L"alpha\\sub")),"a recycled expanded folder stayed expanded");
    std::cout<<"PASS: New, rename, delete to the Recycle Bin and move in expanded folders leave no stale row\n";
}

// A folder reached through a junction is elsewhere on the disk: it and the
// folders expanded in it are followed all the same.
static void TestTreeWatchJunction(const std::wstring& fixture) {
    using namespace TreeWatchFixture;
    const auto root=InlineLive::MakeTree(fixture,L"tree-watch-link");
    const auto elsewhere=JoinPath(fixture,L"tree-watch-elsewhere");
    MakeFolder(elsewhere); MakeFolder(JoinPath(elsewhere,L"inside"));
    MakeJunction(JoinPath(root,L"link"),elsewhere);
    Live live(root,5);
    live.Open(L"alpha"); live.Open(L"link"); live.Open(L"link\\inside");
    live.Changed();
    Deafen(live.state);
    MakeFile(JoinPath(elsewhere,L"one.txt"));
    MakeFile(JoinPath(elsewhere,L"inside\\two.txt"));
    MakeFile(live.Path(L"alpha\\three.txt"));
    live.Changed();
    CheckLikeDisk(live,"after changes behind a junction");
    Check(live.Row(L"link\\inside\\two.txt")>=0,"a change behind a junction did not show");
    std::cout<<"PASS: folders expanded through a junction follow the disk\n";
}

// Miller columns: each column shows what its folder holds after changes by
// other programs, and a column whose folder is deleted closes.
static void TestTreeWatchMiller(const std::wstring& fixture) {
    using namespace TreeWatchFixture;
    MillerMenu::Strip strip(fixture,L"tree-watch-miller",true);
    auto& s=strip.s;
    strip.live.Changed();
    Deafen(s);
    const auto check=[&](const char* what) {
        strip.live.Changed();
        Regression::Scope scope(what);
        for(size_t column=1;column<s.miller.columns.size();++column) {
            ColumnBinding bound(s,column,true);
            std::set<std::wstring> disk,shown;
            for(const auto& item:std::filesystem::directory_iterator(ListedFolderPath(s))) disk.insert(item.path().wstring());
            for(int i=0;i<s.total;++i) shown.insert(s.entries[size_t(i)].path);
            Check(disk==shown,"a column does not show what the disk holds");
        }
    };
    MakeFile(strip.Path(L"alpha\\sub\\new.txt")); MakeFolder(strip.Path(L"alpha\\New folder"));
    check("items made");
    Move(strip.Path(L"alpha\\sub\\new.txt"),strip.Path(L"alpha\\sub\\renamed.txt"));
    Move(strip.Path(L"alpha\\New folder"),strip.Path(L"alpha\\Named"));
    check("items renamed");
    Check(DeleteFileW(strip.Path(L"alpha\\sub\\renamed.txt").c_str()) && RemoveDirectoryW(strip.Path(L"alpha\\Named").c_str()),"delete");
    check("items deleted");
    Check(s.miller.columns.size()==3,"PRECONDITION: both columns are open");
    std::filesystem::remove_all(strip.Path(L"alpha\\sub"));
    check("an open column's folder deleted");
    Check(s.miller.columns.size()==2,"the column of a deleted folder stayed open");
    std::cout<<"PASS: Miller columns show every change on disk\n";
}
