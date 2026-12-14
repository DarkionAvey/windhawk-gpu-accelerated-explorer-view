// New in a folder's own right-click menu under a top level that Windows gives
// no New (This PC) or fewer New items (a drive's root: Folder only). Windows
// 11's menu asks about the tab's open folder; the mod answers with the
// right-clicked one. Windows.UI.FileExplorer's menu cannot be shown here: the
// test asks the two hooked questions as the log of a real menu shows them
// (inside the popup call, after it returned, and on a thread-pool thread).
// The folder to list is answered by the Shell's real New menu.
namespace FolderNewMenuTest {
using MillerNew::ParseFolder;
using MillerNew::PathOf;
using MillerNew::SamePath;
inline thread_local std::wstring stateFolder, listFolder;
// Where Windows' own functions are called: they record the folder they get.
inline bool State(PCIDLIST_ABSOLUTE folder) { stateFolder = PathOf(folder); return stateFolder.empty(); }
inline HRESULT List(PCIDLIST_ABSOLUTE folder, REFIID, void**) { listFolder = PathOf(folder); return S_OK; }
struct Originals {
    TargetReadOnly_t state = std::exchange(g_targetReadOnlyOriginal, &State);
    NewItemSubCommandsCreate_t list = std::exchange(g_newItemSubCommandsCreateOriginal, &List);
    DefViewPopup_t popup = g_defViewPopupOriginal;
    ~Originals() {
        g_targetReadOnlyOriginal = state; g_newItemSubCommandsCreateOriginal = list; g_defViewPopupOriginal = popup;
    }
};
// How many items the Shell's New menu has for a folder.
inline int NewItems(const std::wstring& path) {
    const auto folder = ParseFolder(path);
    ComPtr<IShellExtInit> init; ComPtr<IContextMenu> menu; ComPtr<IContextMenu2> fill;
    Check(SUCCEEDED(CoCreateInstance(CLSID_NewMenu, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&init))) &&
        SUCCEEDED(init->Initialize(folder.get(), nullptr, nullptr)) && SUCCEEDED(init.As(&menu)) &&
        SUCCEEDED(init.As(&fill)), "PRECONDITION: the Shell's New menu");
    const HMENU popup = CreatePopupMenu();
    Check(SUCCEEDED(menu->QueryContextMenu(popup, 0, 1, 0x7FFF, CMF_NORMAL)), "PRECONDITION: the Shell's New menu items");
    const HMENU items = GetSubMenu(popup, 0);
    Check(items != nullptr, "PRECONDITION: the Shell's New submenu");
    fill->HandleMenuMsg(WM_INITMENUPOPUP, reinterpret_cast<WPARAM>(items), 0);
    const int count = GetMenuItemCount(items);
    DestroyMenu(popup);
    return count;
}
struct Answer { bool disabled = true; std::wstring state, list; };
inline Answer Ask(PCIDLIST_ABSOLUTE open) {
    Answer answer;
    stateFolder.clear(); listFolder.clear();
    answer.disabled = TargetReadOnlyHook(open);
    void* unused = nullptr;
    NewItemSubCommandsCreateHook(open, IID_IUnknown, &unused);
    answer.state = stateFolder; answer.list = listFolder;
    return answer;
}
inline Answer AskOnPool(PCIDLIST_ABSOLUTE open) {
    Answer answer;
    std::thread worker([&] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        answer = Ask(open);
        if (SUCCEEDED(com)) CoUninitialize();
    });
    worker.join();
    return answer;
}
// Right-clicks `target` (row `row` of `column`) with `open` as the tab's open
// folder, and checks New before, during and after its menu.
inline void CheckNew(ViewState& s, size_t column, int row, const std::wstring& target, PCIDLIST_ABSOLUTE open, bool thisPc) {
    Originals originals;
    struct NativeMenu { bool previous = g_inlineNativeMenu.exchange(true); ~NativeMenu() { g_inlineNativeMenu = previous; } } nativeMenu;
    Check(!OpenFolderItemMenu(), "PRECONDITION: an item menu is open");
    const Answer before = Ask(open);
    if (!column) Check(before.disabled == thisPc && SamePath(before.state, PathOf(open)),
        "without an open item menu, New does not follow the open folder");
    // The right-click: Explorer's view asks for the item menu.
    {
        ColumnBinding bound(s, column, true);
        s.selectedFlags.assign(size_t(s.total), 0);
        s.selectedFlags[size_t(row)] = 1; s.selected = row;
    }
    AwaitSelectionIdentities(s);
    ComPtr<IShellView> view;
    Check(SUCCEEDED(s.folderView.As(&view)), "PRECONDITION: Explorer's view");
    static thread_local Answer inside; static thread_local PCIDLIST_ABSOLUTE asked;
    static thread_local ComPtr<IContextMenu> shown;
    inside = {}; asked = open; shown.Reset();
    struct Clear { ~Clear() { shown.Reset(); asked = nullptr; } } clear;
    g_defViewPopupOriginal = +[](void*, IUnknown* menu, UINT, POINT, int) -> HRESULT {
        if (menu) menu->QueryInterface(IID_PPV_ARGS(&shown));
        inside = Ask(asked);
        return S_OK;
    };
    {
        MenuFixture::Session menu(s.nativeHwnd);
        MenuFixture::during = [&] {
            ComPtr<IContextMenu> items;
            Check(InlineMenuOwner(view.Get()) == &s && SUCCEEDED(InlineSelectionViewObject(s, IID_PPV_ARGS(&items))),
                "PRECONDITION: the folder's item menu");
            IUnknown_SetSite(items.Get(), s.folderView.Get());
            DefViewPopupHook(view.Get(), items.Get(), 0, {}, 0);
        };
        ColumnBinding bound(s, column, true); // As the clicked list's request.
        const bool sent = NativeContextMenu(s, {}, false);
        Check(sent && MenuFixture::calls == 1 && shown, "PRECONDITION: the item menu was not requested");
    }
    const auto follows = [&](const Answer& answer) {
        return !answer.disabled && SamePath(answer.state, target) && SamePath(answer.list, target);
    };
    Check(follows(inside), "New is not the right-clicked folder's while its menu is built");
    // Windows 11's menu stays open after the call, with the keyboard focus.
    MillerMenuWindow::frame = s.frameHwnd;
    const HWND popup = MillerMenuWindow::Popup();
    struct Destroy { HWND hwnd; ~Destroy() { DestroyWindow(hwnd); } } destroy{popup};
    FocusFixture::Set(popup);
    RefreshNativeContextMenuFeedback(s);
    Check(s.nativeContextMenuFocus == popup, "PRECONDITION: the menu's session did not take its focus");
    const Answer during = Ask(open);
    Check(follows(during), "New is not the right-clicked folder's while its menu is open");
    Check(follows(AskOnPool(open)), "New is not the right-clicked folder's on the menu's own thread");
    Check(NewItems(during.list) == NewItems(target), "New does not have the items of the right-clicked folder");
    {
        // The command bar's New belongs to the open folder, also now.
        const bool evaluates = std::exchange(t_commandBarEvaluates, true);
        const Answer bar = Ask(open);
        t_commandBarEvaluates = evaluates;
        Check(bar.disabled == before.disabled && SamePath(bar.state, before.state), "the open item menu changed the command bar's New");
    }
    // The menu closes: the list has the focus again.
    ShowWindow(popup, SW_HIDE);
    FocusFixture::Set(s.hwnd);
    RefreshNativeContextMenuFeedback(s);
    const Answer after = Ask(open);
    Check(after.disabled == before.disabled && SamePath(after.state, before.state) && SamePath(after.list, before.list),
        "New kept the right-clicked folder after its menu closed");
    // Another thread knows no tab: without a menu, Windows' own folder stays.
    Check(SamePath(AskOnPool(open).list, PathOf(open)), "another thread kept the right-clicked folder after its menu closed");
    std::cout << "CASE New items for the folder: " << NewItems(target) << "\n";
}
} // namespace FolderNewMenuTest

// A folder inside expanded folders (Details), with This PC or a drive open.
static void TestFolderNewMenuFollowsItem(const std::wstring& fixture, bool fromThisPc) {
    using namespace FolderNewMenuTest;
    const auto root = InlineLive::MakeTree(fixture, fromThisPc ? L"new-from-this-pc" : L"new-from-drive");
    wchar_t longPath[MAX_PATH * 2]{};
    Check(GetLongPathNameW(root.c_str(), longPath, ARRAYSIZE(longPath)) > 0, "PRECONDITION: the fixture's long path");
    const std::wstring folder = longPath, drive = folder.substr(0, 3);
    const std::wstring top = fromThisPc ? MillerNew::ThisPcParsingName() : drive;
    InlineLive::Live live(top, -1);
    auto& s = live.state;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    if (fromThisPc) InlineNamespace::Expand(live, SpecialLocation::RowAt(s, drive), "the drive did not list");
    // The way to the fixture, to the first folder that Windows hides: real
    // folders are only read here.
    std::wstring target;
    int row = -1;
    for (size_t at = 3; at < folder.size();) {
        const size_t slash = folder.find(L'\\', at);
        const std::wstring next = folder.substr(0, slash);
        const int listed = SpecialLocation::RowAt(s, next);
        if (listed < 0) break;
        if (row >= 0) {
            target = next; row = listed;
            if (s.entries[size_t(row)].treeDepth > 1) break;
        } else { target = next; row = listed; }
        if (slash == std::wstring::npos) break;
        InlineNamespace::Expand(live, row, "a folder on the way to the fixture did not list");
        at = slash + 1;
    }
    row = SpecialLocation::RowAt(s, target);
    Check(row >= 0 && s.entries[size_t(row)].treeDepth > 0, "PRECONDITION: no folder inside an expanded one");
    CheckNew(s, 0, row, target, ParseFolder(top).get(), fromThisPc);
    std::cout << "PASS: New in an expanded folder's menu is that folder's with " << (fromThisPc ? "This PC" : "a drive")
              << " open, until the menu closes\n";
}

// The same for a folder in a later Miller column, with This PC open.
static void TestFolderNewMenuMillerColumn(const std::wstring& fixture) {
    MillerNew::ThisPcStrip strip(fixture, L"new-from-column");
    auto& s = *strip.state;
    FocusFixture::Session focus(strip.live->host.frame, s.hwnd);
    ActivateMillerColumn(s, 0);
    const auto open = FolderNewMenuTest::ParseFolder(MillerNew::ThisPcParsingName());
    const int row = strip.RowIn(1, strip.onTheWay);
    // Its right-click makes its column the one in use (Select).
    ActivateMillerColumn(s, 1);
    const std::wstring column = FolderNewMenuTest::PathOf(NewTargetFolder(open.get(), L"test").get());
    Check(FolderNewMenuTest::SamePath(column, strip.drive), "PRECONDITION: New does not follow the column in use");
    FolderNewMenuTest::CheckNew(s, 1, row, strip.onTheWay, open.get(), true);
    std::cout << "PASS: New in the menu of a folder in a Miller column is that folder's, then the column's again\n";
}
