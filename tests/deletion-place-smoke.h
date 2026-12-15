#pragma once
// Where Up and Down continue after the current item is deleted inside an
// expanded folder or a Miller column: beside the place it had, as in the open
// folder. The items are really deleted; the keys go through the view's own
// keyboard command.

namespace DeletionPlace {
using InlineLive::Live;
using InlineLive::MakeFile;
using InlineLive::MakeFolder;

inline void Delete(const std::wstring& path) { Check(DeleteFileW(path.c_str()),"PRECONDITION: delete the file"); }
// root: "a folder" (f1..f5, "inner" with one file), "b.txt", "c.txt".
inline std::wstring Make(const std::wstring& fixture,const wchar_t* name) {
    const auto root=JoinPath(fixture,name),folder=JoinPath(root,L"a folder"),inner=JoinPath(folder,L"inner");
    for(const auto& made:{root,folder,inner}) MakeFolder(made);
    for(const auto* file:{L"f1.txt",L"f2.txt",L"f3.txt",L"f4.txt",L"f5.txt",L"inner\\only.txt"}) MakeFile(JoinPath(folder,file));
    for(const auto* file:{L"b.txt",L"c.txt"}) MakeFile(JoinPath(root,file));
    return root;
}
inline std::wstring Selected(const ViewState& s) {
    return s.selected>=0 && size_t(s.selected)<s.entries.size() ? std::wstring(PathFindFileNameW(s.entries[size_t(s.selected)].path.c_str())) : L"(none)";
}
inline void Expect(const ViewState& s,const wchar_t* name,const char* what) {
    if(Selected(s)!=name) std::cout<<"SELECTED "<<Regression::Narrow(Selected(s))<<" expected "<<Regression::Narrow(name)<<std::endl;
    Check(Selected(s)==name,what);
}
} // namespace DeletionPlace

static void TestDeletionPlaceInline(const std::wstring& fixture,bool grouped) {
    using namespace DeletionPlace;
    const auto root=Make(fixture,grouped ? L"deletion-place-grouped" : L"deletion-place");
    Live live(root,3);
    auto& s=live.state;
    live.Open(L"a folder"); live.Open(L"a folder\\inner");
    if(grouped) {
        Check(SUCCEEDED(s.folderView->SetGroupBy(PKEY_ItemTypeText,TRUE)),"PRECONDITION: Explorer refused the grouping");
        ReconcileShellGrouping(s,true); live.Settle("the grouping did not list");
        Check(!s.sections.empty(),"PRECONDITION: the list is not grouped");
    }
    const auto at=[&](const wchar_t* name) { return live.Path(std::wstring(L"a folder\\")+name); };
    // Deletes `items` with the last one current, presses a key, puts them back.
    const auto step=[&](const char* what,std::initializer_list<const wchar_t*> items,UINT key,const wchar_t* next) {
        Regression::Scope scope(what);
        live.SelectOnly(items);
        const std::wstring last=*(items.end()-1);
        s.selected=live.Row(last);
        live.Changed([] {});
        for(const auto* item:items) Delete(live.Path(item));
        live.Changed();
        NavigateKeyboardSelection(s,key,false,false);
        Expect(s,next,"the key did not go to the item beside the deleted one");
        for(const auto* item:items) MakeFile(live.Path(item));
        live.Changed();
        live.CheckConsistent(what);
    };
    step("Down in the middle",{L"a folder\\f3.txt"},VK_DOWN,L"f4.txt");
    step("Up in the middle",{L"a folder\\f3.txt"},VK_UP,L"f2.txt");
    step("Up at the first file",{L"a folder\\f1.txt"},VK_UP,L"only.txt");
    step("Up at the last file",{L"a folder\\f5.txt"},VK_UP,L"f4.txt");
    if(!grouped) step("Down at the last file",{L"a folder\\f5.txt"},VK_DOWN,L"b.txt");
    step("several together, Down",{L"a folder\\f2.txt",L"a folder\\f3.txt",L"a folder\\f4.txt"},VK_DOWN,L"f5.txt");
    step("several together, Up",{L"a folder\\f2.txt",L"a folder\\f3.txt",L"a folder\\f4.txt"},VK_UP,L"f1.txt");
    step("several apart",{L"a folder\\f4.txt",L"a folder\\f2.txt"},VK_DOWN,L"f3.txt");
    step("the only item, Up",{L"a folder\\inner\\only.txt"},VK_UP,L"inner");
    step("the only item, Down",{L"a folder\\inner\\only.txt"},VK_DOWN,L"f1.txt");
    if(!grouped) step("an item of the open folder",{L"b.txt"},VK_DOWN,L"c.txt");
    // Later changes around the place move it along; the item back is the place.
    live.SelectOnly({L"a folder\\f3.txt"});
    Delete(at(L"f3.txt")); live.Changed();
    Delete(at(L"f4.txt")); MakeFile(at(L"f0.txt")); MakeFile(live.Path(L"a.txt")); live.Changed();
    Check(s.selected<0,"a change elsewhere selected an item");
    NavigateKeyboardSelection(s,VK_DOWN,false,false);
    Expect(s,L"f5.txt","later changes moved the deleted item's place");
    live.SelectOnly({L"a folder\\f2.txt"});
    Delete(at(L"f2.txt")); live.Changed();
    MakeFile(at(L"f2.txt")); MakeFile(live.Path(L"a2.txt")); live.Changed();
    NavigateKeyboardSelection(s,VK_UP,false,false);
    Expect(s,L"f1.txt","after the item came back, Up did not start from it");
    // The folder around it deleted too; a collapse still gives the folder.
    live.SelectOnly({L"a folder\\inner\\only.txt"});
    Delete(at(L"inner\\only.txt"));
    Check(RemoveDirectoryW(at(L"inner").c_str()),"PRECONDITION: delete the folder");
    live.Changed();
    NavigateKeyboardSelection(s,VK_DOWN,false,false);
    Expect(s,L"f0.txt","deleting the folder around the item lost its place");
    live.SelectOnly({L"a folder\\f5.txt"});
    ToggleInlineFolder(s,live.Row(L"a folder")); live.Changed();
    Expect(s,L"a folder","collapsing a folder did not make it the current item");
    std::cout<<"PASS: "<<(grouped ? "grouped: " : "")<<"Up and Down continue beside an item deleted in an expanded folder\n";
}

static void TestDeletionPlaceMiller(const std::wstring& fixture) {
    using namespace DeletionPlace;
    MillerParity::MillerOn miller;
    const auto root=Make(fixture,L"deletion-place-miller"),folder=JoinPath(root,L"a folder");
    Live live(root,3);
    auto& s=live.state;
    MillerParity::PresentList(live);
    OpenMillerFolder(s,0,MillerParity::Row(s,0,L"a folder")); live.Settle("the column did not list");
    Check(s.miller.columns.size()==2,"PRECONDITION: the folder did not open as a column");
    const auto step=[&](const char* what,const wchar_t* item,UINT key,const wchar_t* next) {
        Regression::Scope scope(what);
        { ColumnBinding bound(s,1,true); Select(s,MillerListRow(s,JoinPath(folder,item)),false); }
        Delete(JoinPath(folder,item)); live.Changed();
        { ColumnBinding bound(s,1,true); NavigateKeyboardSelection(s,key,false,false);
          Expect(s,next,"the key did not go to the item beside the deleted one"); }
        MakeFile(JoinPath(folder,item)); live.Changed();
    };
    step("Down",L"f3.txt",VK_DOWN,L"f4.txt");
    step("Up",L"f3.txt",VK_UP,L"f2.txt");
    step("Up at the last",L"f5.txt",VK_UP,L"f4.txt");
    { ColumnBinding bound(s,1,true); Select(s,MillerListRow(s,JoinPath(folder,L"f3.txt")),false); }
    Delete(JoinPath(folder,L"f3.txt")); live.Changed();
    Check(s.vacantKeyboardRow<0 && s.postDeletionFocusPath.empty(),"a column's deleted item gave the first column a place");
    MakeFile(JoinPath(folder,L"f3.txt")); live.Changed();
    { ColumnBinding bound(s,1,true); NavigateKeyboardSelection(s,VK_DOWN,false,false);
      Expect(s,L"f4.txt","after the item came back, Down did not start from it"); }
    std::cout<<"PASS: Up and Down continue beside an item deleted in a Miller column\n";
}
