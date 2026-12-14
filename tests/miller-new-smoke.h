// New, its rename box and Copy as path for the Miller column in use (1.1.39),
// against a genuine private ExplorerBrowser and the real Shell New menu.
// Hooks are not installed in the regression process: their production
// bodies are called with Windows' own objects in the hooked function's place
// (the Shell New menu's Initialize, Explorer's SelectAndEditItem). The
// command bar adapter is the one substitute: Windows.UI.FileExplorer has no
// object a test can create, so a real COM object stands in for it and the
// call it receives is counted.
namespace MillerNew {
// The path of a folder ID (file-system folders only).
inline std::wstring PathOf(PCIDLIST_ABSOLUTE id) {
    wchar_t path[MAX_PATH]{};
    return id && SHGetPathFromIDListW(id, path) ? std::wstring(path) : std::wstring();
}
inline OwnedPidl ParseFolder(const std::wstring& path) {
    PIDLIST_ABSOLUTE raw = nullptr;
    Check(SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &raw, 0, nullptr)) && raw, "PRECONDITION: folder ID");
    return OwnedPidl(raw);
}
inline bool SamePath(const std::wstring& a, const std::wstring& b) { return !_wcsicmp(a.c_str(), b.c_str()); }
// The Shell's own New menu, made and initialized as shell32 makes it for the
// command bar (CreateAndInitializeNewMenu: the window's folder), through the
// production Initialize detour, then New > Folder without UI.
inline void NewFolderFor(PCIDLIST_ABSOLUTE windowFolder) {
    ComPtr<IShellExtInit> init; ComPtr<IContextMenu> menu;
    Check(SUCCEEDED(CoCreateInstance(CLSID_NewMenu, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&init))), "Shell New menu");
    Check(SUCCEEDED(NewMenuInitializeHook(init.Get(), windowFolder, nullptr, nullptr)) && SUCCEEDED(init.As(&menu)),
        "Shell New menu initialization");
    const HMENU popup = CreatePopupMenu();
    const HRESULT items = menu->QueryContextMenu(popup, 0, 1, 0x7FFF, CMF_NORMAL);
    CMINVOKECOMMANDINFOEX invoke{sizeof(invoke)};
    invoke.fMask = CMIC_MASK_UNICODE | CMIC_MASK_FLAG_NO_UI; invoke.nShow = SW_SHOWNORMAL;
    invoke.lpVerb = CMDSTR_NEWFOLDERA; invoke.lpVerbW = CMDSTR_NEWFOLDERW;
    const HRESULT made = SUCCEEDED(items) ? menu->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&invoke)) : items;
    DestroyMenu(popup);
    Check(SUCCEEDED(made), "New > Folder");
}
// The production Initialize detour reaches the Shell's own Initialize.
struct NewMenuOriginal {
    NewMenuInitialize_t previous = g_newMenuInitializeOriginal;
    NewMenuOriginal() {
        void* const initialize = NewMenuInitializeAddress();
        Check(initialize != nullptr, "PRECONDITION: Shell New menu object");
        g_newMenuInitializeOriginal = reinterpret_cast<NewMenuInitialize_t>(initialize);
    }
    ~NewMenuOriginal() { g_newMenuInitializeOriginal = previous; }
};
} // namespace MillerNew

// New follows the Miller column in use: the folder answered for column 0's
// folder is the active column's (and none while column 0 is in use, or for
// another folder), the tab keeps one copy of each folder it gives, and the
// Shell's New menu initialized with the window's folder creates in that column.
static void TestMillerNewTarget(const std::wstring& fixture) {
    using namespace MillerNew;
    MillerMenu::Strip strip(fixture, L"miller-new-target");
    auto& s = strip.s;
    NewMenuOriginal original;
    const auto root = ParseFolder(strip.live.root);
    const auto alpha = strip.Path(L"alpha");
    {
        Regression::Scope scope("column 0 in use");
        ActivateMillerColumn(s, 0);
        Check(!MillerNewFolderFor(root.get(), L"test"), "New was redirected while the first column is in use");
        const auto inRoot = NewItemFixture::Children(strip.live.root), inAlpha = NewItemFixture::Children(alpha);
        NewFolderFor(root.get());
        Check(!NewItemFixture::NewChild(inRoot, strip.live.root).empty(), "New did not create in the first column's folder");
        Check(NewItemFixture::Children(alpha) == inAlpha, "New created in a later column while the first is in use");
    }
    {
        Regression::Scope scope("column 1 in use");
        ActivateMillerColumn(s, 1);
        const SharedPidl first = MillerNewFolderFor(root.get(), L"test");
        Check(SamePath(PathOf(first.get()), alpha), "New was not given the active column's folder");
        const SharedPidl again = MillerNewFolderFor(root.get(), L"test");
        Check(again.get() == first.get() && s.newMenuFolders.size() == 1, "the tab did not keep one copy of the folder it gave");
        const auto inRoot = NewItemFixture::Children(strip.live.root), inAlpha = NewItemFixture::Children(alpha);
        NewFolderFor(root.get());
        Check(!NewItemFixture::NewChild(inAlpha, alpha).empty(), "New did not create in the active column's folder");
        Check(NewItemFixture::Children(strip.live.root) == inRoot, "New created in the first column's folder");
        const auto alphaId = ParseFolder(alpha);
        Check(!MillerNewFolderFor(alphaId.get(), L"test"), "a folder other than the first column's was redirected");
    }
    std::cout << "PASS: New is made in the Miller column in use, and in the first column while it is in use\n";
}

// While a later column's own menu is open, New answers for that column (not
// the active one), on the tab's thread and on a thread-pool thread (Windows
// 11's menu fetches New's details there); the view answers its folder as that
// column's. Once the menu closes, the next answer is the active column's and
// the other thread gets none.
static void TestMillerNewColumnMenu(const std::wstring& fixture) {
    using namespace MillerNew;
    MillerMenu::Strip strip(fixture, L"miller-new-menu", true);
    auto& s = strip.s;
    const auto root = ParseFolder(strip.live.root);
    const auto alpha = strip.Path(L"alpha"), sub = strip.Path(L"alpha\\sub");
    ActivateMillerColumn(s, 2);
    const auto onPool = [&] {
        std::wstring answer;
        std::thread worker([&] {
            const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            answer = PathOf(MillerNewFolderFor(root.get(), L"test").get());
            if (SUCCEEDED(com)) CoUninitialize();
        });
        worker.join();
        return answer;
    };
    POINT screen = strip.Point(1, nullptr);
    Check(MapUiPoint(s.hwnd, nullptr, screen), "PRECONDITION: map the point to the screen");
    std::wstring menuAnswer, viewAnswer, poolAnswer;
    // The attach's binding of the native view to its overlay.
    BindNativeViewInput(s.nativeHwnd, s.hwnd);
    struct Unbind { HWND native, overlay; ~Unbind() { UnbindNativeViewInput(native, overlay); } }
        unbind{s.nativeHwnd, s.hwnd};
    {
        ComPtr<IShellView> shell; HWND native = nullptr;
        Check(s.folderView && SUCCEEDED(s.folderView.As(&shell)) && SUCCEEDED(shell->GetWindow(&native)) &&
            native == s.nativeHwnd, "PRECONDITION: the tab's folder view is not its native view");
        Check(State(reinterpret_cast<HWND>(GetPropW(native, kOverlayProperty))) == &s,
            "PRECONDITION: the native view does not name its overlay");
        Check(s.visible && s.inScope, "PRECONDITION: the tab is not shown in scope");
        Check(NativeViewTab(s.folderView.Get()) == &s, "PRECONDITION: the view is not resolved to its tab");
    }
    {
        MenuFixture::Session menu(s.hwnd);
        MenuFixture::during = [&] {
            menuAnswer = PathOf(MillerNewFolderFor(root.get(), L"test").get());
            ComPtr<IFolderView> view; ComPtr<IPersistFolder2> folder; PIDLIST_ABSOLUTE current = nullptr;
            if (SUCCEEDED(s.folderView.As(&view)) &&
                ColumnMenuViewFolder(view.Get(), IID_PPV_ARGS(&folder)) == S_OK && folder &&
                SUCCEEDED(folder->GetCurFolder(&current))) {
                viewAnswer = PathOf(current); CoTaskMemFree(current);
            }
            poolAnswer = onPool();
        };
        OverlayProc(s.hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(s.hwnd), MAKELPARAM(screen.x, screen.y));
        Check(MenuFixture::calls == 1, "PRECONDITION: the column's menu was not requested");
        EndColumnMenu();
    }
    // Audit #9: the record for other threads ends with the menu, not with the
    // tab's next lookup (none has happened yet).
    const auto closedAnswer = onPool();
    Check(SamePath(menuAnswer, alpha), "New did not answer for the column whose menu is open");
    Check(closedAnswer.empty(), "another thread got the closed menu's column before the tab asked again");
    Check(SamePath(viewAnswer, alpha), "the view did not answer its folder as the open menu's column");
    Check(SamePath(poolAnswer, alpha), "the menu's thread-pool thread did not get the open menu's column");
    ComPtr<IFolderView> view; ComPtr<IUnknown> unused;
    Check(SUCCEEDED(s.folderView.As(&view)) && ColumnMenuViewFolder(view.Get(), IID_PPV_ARGS(&unused)) == S_FALSE,
        "the view kept answering the column's folder after its menu closed");
    Check(SamePath(PathOf(MillerNewFolderFor(root.get(), L"test").get()), sub), "New did not return to the active column");
    Check(onPool().empty(), "another thread kept the closed menu's column");
    std::cout << "PASS: an open column menu decides New on the tab's thread and the menu's thread-pool thread, until it closes\n";
}

// Audit #4: Windows 11's menu returns from its presenter while it is still
// shown. The column's folder is given only while that menu's own window is
// visible: after Escape hides it, a dialog of the same frame (Folder Options,
// the "..." menu) gets the view's own folder. The presenter is the one
// stand-in: it shows a real popup of the frame, as the WinUI host does.
namespace MillerMenuWindow {
inline HWND frame = nullptr, shown = nullptr;
inline HWND Popup() {
    const HWND popup = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP,
        -32000, -32000, 200, 200, frame, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(popup != nullptr, "PRECONDITION: popup window");
    ShowWindow(popup, SW_SHOWNA);
    return popup;
}
inline bool Present(void*, HMENU, int, GUID, GUID, GUID) { shown = Popup(); return true; }
} // namespace MillerMenuWindow
static void TestMillerColumnMenuWindow(const std::wstring& fixture) {
    using namespace MillerNew;
    MillerMenu::Strip strip(fixture, L"miller-menu-window", true);
    auto& s = strip.s;
    const auto alpha = strip.Path(L"alpha");
    ActivateMillerColumn(s, 2);
    POINT screen = strip.Point(1, nullptr);
    Check(MapUiPoint(s.hwnd, nullptr, screen), "PRECONDITION: map the point to the screen");
    BindNativeViewInput(s.nativeHwnd, s.hwnd);
    struct Unbind { HWND native, overlay; ~Unbind() { UnbindNativeViewInput(native, overlay); } }
        unbind{s.nativeHwnd, s.hwnd};
    MillerMenuWindow::frame = s.frameHwnd;
    struct Presenter { InvokeMenuPresenter_t previous = std::exchange(g_invokeMenuPresenterOriginal, &MillerMenuWindow::Present);
        ~Presenter() { g_invokeMenuPresenterOriginal = previous; } } presenter;
    // The folder the view gives now, as its GetFolder answers it.
    const auto answer = [&] {
        ComPtr<IFolderView> view; ComPtr<IPersistFolder2> folder; PIDLIST_ABSOLUTE current = nullptr;
        std::wstring path;
        if (SUCCEEDED(s.folderView.As(&view)) && ColumnMenuViewFolder(view.Get(), IID_PPV_ARGS(&folder)) == S_OK &&
            folder && SUCCEEDED(folder->GetCurFolder(&current))) { path = PathOf(current); CoTaskMemFree(current); }
        return path;
    };
    MenuFixture::Session menu(s.hwnd);
    MenuFixture::during = [&] {
        // DefView's popup step names the menu, then the presenter shows it.
        ComPtr<IContextMenu> items; ComPtr<IShellView> shell;
        Check(SUCCEEDED(s.folderView.As(&shell)) && SUCCEEDED(shell->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&items))), "PRECONDITION: the view's menu");
        NoteColumnMenuPopup(items.Get());
        InvokeMenuPresenterHook(nullptr, nullptr, 0, {}, {}, {});
    };
    OverlayProc(s.hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(s.hwnd), MAKELPARAM(screen.x, screen.y));
    Check(MenuFixture::calls == 1 && MillerMenuWindow::shown, "PRECONDITION: the column's menu was not shown");
    // The menu feedback step sees the menu's popup.
    NoteColumnMenuWindow(s, MillerMenuWindow::shown);
    const std::wstring open = answer();
    ShowWindow(MillerMenuWindow::shown, SW_HIDE); // Escape.
    const HWND dialog = MillerMenuWindow::Popup();
    const std::wstring afterEscape = answer();
    // Another program part's classic menu on this thread (the system's menu
    // window class), shown after the column's menu closed (audit 1.1.40 #7).
    const HWND classic = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"#32768", L"", WS_POPUP,
        -32000, -32000, 100, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(classic != nullptr, "PRECONDITION: a classic menu window");
    ShowWindow(classic, SW_SHOWNA);
    const std::wstring afterClassic = answer();
    DestroyWindow(classic);
    DestroyWindow(dialog); DestroyWindow(MillerMenuWindow::shown);
    EndColumnMenu();
    if (!SamePath(open, alpha) || !afterEscape.empty())
        std::cout << "CASE open=" << Regression::Narrow(open) << " after Escape with a dialog=" << Regression::Narrow(afterEscape) << std::endl;
    Check(SamePath(open, alpha), "PRECONDITION: the shown column menu did not give its column's folder");
    Check(afterEscape.empty(), "after Escape, another popup of the window got the column's folder");
    Check(afterClassic.empty(), "after Escape, an unrelated classic menu got the column's folder");
    std::cout << "PASS: only the column menu's own window keeps the column's folder\n";
}

// CDefView's popup call for a column's menu shows a classic menu inside the
// call (the classic menu in use, or Show more options) and the user cancels
// it: a real TrackPopupMenuEx menu, closed by EndMenu once Windows' menu loop
// idles (WM_ENTERIDLE). The column's menu is then over (audit 1.1.40 #6, #8):
// no later request, popup or classic menu of the thread gets its folder.
namespace MillerClassicPopup {
inline HWND visibleClassic = nullptr;
inline LRESULT CALLBACK Owner(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_ENTERIDLE && wParam == MSGF_MENU) {
        visibleClassic = FindWindowW(L"#32768", nullptr);
        EndMenu(); // The user's Escape.
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}
// Explorer's popup step, substituted: its classic menu, cancelled.
inline HRESULT ShowCancelled(void*, IUnknown*, UINT, POINT point, int) {
    static const ATOM atom = [] {
        WNDCLASSW wc{}; wc.lpfnWndProc = Owner; wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"MillerClassicPopupOwner"; return RegisterClassW(&wc);
    }();
    Check(atom != 0, "PRECONDITION: classic menu owner class");
    const HWND owner = CreateWindowExW(WS_EX_TOOLWINDOW, L"MillerClassicPopupOwner", L"", WS_POPUP,
        -32000, -32000, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    HMENU popup = CreatePopupMenu();
    AppendMenuW(popup, MF_STRING, 1, L"item");
    const BOOL chosen = TrackPopupMenuEx(popup, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, owner, nullptr);
    DestroyMenu(popup); DestroyWindow(owner);
    Check(!chosen && visibleClassic, "PRECONDITION: the classic menu was not shown and cancelled");
    return S_OK;
}
} // namespace MillerClassicPopup
static void TestMillerColumnClassicPopup(const std::wstring& fixture, bool showMoreOptions) {
    using namespace MillerNew;
    MillerMenu::Strip strip(fixture, showMoreOptions ? L"miller-classic-more" : L"miller-classic-direct", true);
    auto& s = strip.s;
    ActivateMillerColumn(s, 2);
    POINT screen = strip.Point(1, nullptr);
    Check(MapUiPoint(s.hwnd, nullptr, screen), "PRECONDITION: map the point to the screen");
    BindNativeViewInput(s.nativeHwnd, s.hwnd);
    struct Unbind { HWND native, overlay; ~Unbind() { UnbindNativeViewInput(native, overlay); } }
        unbind{s.nativeHwnd, s.hwnd};
    MillerMenuWindow::frame = s.frameHwnd;
    struct Presenter { InvokeMenuPresenter_t previous = std::exchange(g_invokeMenuPresenterOriginal, &MillerMenuWindow::Present);
        ~Presenter() { g_invokeMenuPresenterOriginal = previous; } } presenter;
    struct Popup { DefViewPopup_t previous = std::exchange(g_defViewPopupOriginal, &MillerClassicPopup::ShowCancelled);
        ~Popup() { g_defViewPopupOriginal = previous; } } popupStep;
    MillerClassicPopup::visibleClassic = nullptr;
    const auto answer = [&] {
        ComPtr<IFolderView> view; ComPtr<IPersistFolder2> folder; PIDLIST_ABSOLUTE current = nullptr;
        std::wstring path;
        if (SUCCEEDED(s.folderView.As(&view)) && ColumnMenuViewFolder(view.Get(), IID_PPV_ARGS(&folder)) == S_OK &&
            folder && SUCCEEDED(folder->GetCurFolder(&current))) { path = PathOf(current); CoTaskMemFree(current); }
        return path;
    };
    ComPtr<IContextMenu> items; ComPtr<IShellView> shell;
    Check(SUCCEEDED(s.folderView.As(&shell)) && SUCCEEDED(shell->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&items))),
        "PRECONDITION: the view's menu");
    MenuFixture::Session menu(s.hwnd);
    std::wstring during;
    MenuFixture::during = [&] {
        if (showMoreOptions) {
            // Windows 11's menu is shown; the popup step after Show more
            // options comes later, from that menu.
            NoteColumnMenuPopup(items.Get());
            InvokeMenuPresenterHook(nullptr, nullptr, 0, {}, {}, {});
        } else {
            // The classic menu in use: CDefView's popup step shows it directly.
            DefViewPopupHook(nullptr, items.Get(), 0, screen, 0);
        }
    };
    OverlayProc(s.hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(s.hwnd), MAKELPARAM(screen.x, screen.y));
    Check(MenuFixture::calls == 1, "PRECONDITION: the column's menu was not requested");
    if (showMoreOptions) {
        Check(MillerMenuWindow::shown && ColumnMenuOwner() == &s, "PRECONDITION: Windows 11's column menu was not shown");
        NoteColumnMenuWindow(s, MillerMenuWindow::shown);
        ShowWindow(MillerMenuWindow::shown, SW_HIDE); // Show more options closes it.
        // Windows 11's menu has the view build its classic menu
        // (ColumnMenuClassicRequest, from that menu's module): then the
        // popup step shows it.
        t_columnMenu.classic = t_columnMenu.repost = true;
        during = answer();
        DefViewPopupHook(nullptr, items.Get(), 0, screen, 0);
    }
    const bool recordEnded = ColumnMenuOwner() == nullptr;
    const std::wstring afterCancel = answer();
    // An unrelated classic menu of the thread afterwards (a header menu).
    const HWND classic = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"#32768", L"", WS_POPUP,
        -32000, -32000, 100, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(classic != nullptr, "PRECONDITION: a classic menu window");
    ShowWindow(classic, SW_SHOWNA);
    const std::wstring afterClassic = answer();
    DestroyWindow(classic);
    if (MillerMenuWindow::shown) { DestroyWindow(MillerMenuWindow::shown); MillerMenuWindow::shown = nullptr; }
    EndColumnMenu();
    if (showMoreOptions) Check(SamePath(during, strip.Path(L"alpha")), "PRECONDITION: Show more options did not build as the column's menu");
    Check(recordEnded, "the column's menu was still open after its classic menu was cancelled");
    Check(afterCancel.empty(), "after the classic menu was cancelled, the view still answered with the column's folder");
    Check(afterClassic.empty(), "an unrelated classic menu got the column's folder");
    std::cout << "PASS: a cancelled classic column menu ends the column's menu\n";
}

// A change of the column in use calls the window's command bar again (it
// evaluates New only on navigation), once per change, with the column it
// describes; the adapter is recorded for every tab of its thread.
static void TestMillerNewCommandBar(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture, L"miller-new-bar");
    auto& s = strip.s;
    static thread_local std::vector<void*> calls;
    calls.clear();
    const auto previous = std::exchange(g_commandBarNavigatedOriginal, +[](void* adapter) -> HRESULT {
        calls.push_back(adapter); return S_OK;
    });
    struct Restore {
        CommandBarNavigated_t previous; ViewState& s;
        ~Restore() { g_commandBarNavigatedOriginal = previous; s.commandBar.Reset(); s.commandBarThis = nullptr; }
    } restore{previous, s};
    ComPtr<IBindCtx> adapter;
    Check(SUCCEEDED(CreateBindCtx(0, &adapter)), "PRECONDITION: a COM object for the adapter");
    ComPtr<IUnknown> identity; adapter.As(&identity);
    Check(SUCCEEDED(CommandBarNavigatedHook(adapter.Get())) && calls.size() == 1, "the navigation did not reach the command bar");
    Check(s.commandBar.Get() == identity.Get() && s.commandBarThis == adapter.Get(), "the tab did not record its window's command bar");
    ActivateMillerColumn(s, 0);
    strip.live.Pump();
    calls.clear();
    const auto change = [&](int column, const std::wstring& folder, size_t expected, const char* what) {
        ActivateMillerColumn(s, column);
        strip.live.Pump();
        Check(calls.size() == expected && (calls.empty() || calls.back() == adapter.Get()), what);
        Check(!_wcsicmp(s.commandColumnFolder.c_str(), folder.c_str()), "the notice described another column");
    };
    change(1, strip.Path(L"alpha"), 1, "a later column in use did not call the command bar again");
    change(1, strip.Path(L"alpha"), 1, "the same column called the command bar again");
    change(0, L"", 2, "the first column in use did not call the command bar again");
    std::cout << "PASS: each change of the Miller column in use calls the window's command bar once\n";
}

namespace MillerNew {
// This PC's parsing name, from its own Shell ID (FOLDERID_ComputerFolder).
inline std::wstring ThisPcParsingName() {
    PIDLIST_ABSOLUTE computer = nullptr;
    Check(SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder, 0, nullptr, &computer)) && computer,
        "PRECONDITION: This PC");
    OwnedPidl computerId(computer);
    PWSTR parsing = nullptr;
    Check(SUCCEEDED(SHGetNameFromIDList(computer, SIGDN_DESKTOPABSOLUTEPARSING, &parsing)) && parsing,
        "PRECONDITION: This PC's parsing name");
    const std::wstring name = parsing; CoTaskMemFree(parsing);
    return name;
}
// A read-only Shell probe: This PC in Miller columns, grouped by type as
// Explorer shows it ("Devices and drives"), and the fixture's drive open as
// column 1. Its row `onTheWay` (the first folder on the way to the fixture)
// exists; nothing is written outside the fixture.
struct ThisPcStrip {
    OptionEffects::Settings settings;
    std::wstring folder, drive, onTheWay;
    std::unique_ptr<InlineLive::Live> live;
    ViewState* state = nullptr;
    ThisPcStrip(const std::wstring& fixture, const wchar_t* name) {
        using namespace InlineLive;
        settings.Set(L"Columns.millerColumns", L"1");
        const auto root = MakeTree(fixture, name);
        wchar_t longPath[MAX_PATH * 2]{};
        Check(GetLongPathNameW(root.c_str(), longPath, ARRAYSIZE(longPath)) > 0, "PRECONDITION: the fixture's long path");
        folder = longPath;
        drive = folder.substr(0, 3);
        const size_t slash = folder.find(L'\\', 3);
        onTheWay = folder.substr(0, slash == std::wstring::npos ? folder.size() : slash);
        live = std::make_unique<Live>(ThisPcParsingName(), -1);
        state = &live->state;
        auto& s = *state;
        Check(s.thisPcGpu, "PRECONDITION: This PC did not open as This PC");
        FOLDERSETTINGS list{FVM_LIST, FWF_NOBROWSERVIEWSTATE};
        Check(SUCCEEDED(live->host.browser->SetFolderSettings(&list)) && s.folderView &&
            SUCCEEDED(s.folderView->SetCurrentViewMode(FVM_LIST)), "PRECONDITION: This PC's view takes List");
        Check(SUCCEEDED(s.folderView->SetGroupBy(PKEY_ItemTypeText, TRUE)), "PRECONDITION: This PC's view groups by type");
        RefreshNativeViewMode(s, true); ApplyNativePresentation(s); FinishColumnTransition(s); StopRowTransition(s);
        Check(MillerLayout(s), "PRECONDITION: List did not present Miller columns in This PC");
        ReconcileShellGrouping(s, true);
        Check(s.grouping.enabled, "PRECONDITION: the mod did not take This PC's grouping");
        RefreshThisPcRows(s, false); // Its rows in their groups, as the mod's next frame lists them.
        const int row = RowIn(0, drive);
        Check(row >= 0, "PRECONDITION: the fixture's drive is not listed in This PC");
        OpenMillerFolder(s, 0, row); live->Settle("the drive's column did not list");
        Check(RowIn(1, onTheWay) >= 0, "PRECONDITION: the first folder on the way to the fixture is not listed");
    }
    int RowIn(size_t column, const std::wstring& path) {
        auto& s = *state;
        ColumnBinding bound(s, column, true);
        for (int i = 0; i < s.total && size_t(i) < s.entries.size(); ++i)
            if (!_wcsicmp(s.entries[size_t(i)].path.c_str(), path.c_str())) return i;
        return -1;
    }
};
}

// The rename box in a later column stays open when the first column is listed
// again with other rows (This PC, a drive or Users is, when an item is made
// deeper down). A read-only Shell probe: the box opens on a row that exists
// and is cancelled.
static void TestMillerNewRenameKeepsOnFirstColumnListing(const std::wstring& fixture) {
    MillerNew::ThisPcStrip strip(fixture, L"miller-new-rename");
    auto& s = *strip.state;
    auto& live = *strip.live;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    NewItemFixture::EditRequestHook edits(s);
    ActivateMillerColumn(s, 1);
    edits.Request(strip.onTheWay);
    NewItemFixture::SettleCreation(live, "the rename box never opened");
    Check(s.rename.editor && s.rename.column == 1, "PRECONDITION: the rename box did not open in the drive's column");
    const HWND editor = s.rename.editor;
    const int index = s.rename.index;
    // This PC's rows are listed again with other groups: Explorer's view
    // stops grouping This PC, and the mod takes that, as a Group by change does.
    const unsigned long long shown = [&] { StripScope column0(s); return s.displayedOrderHash; }();
    Check(SUCCEEDED(s.folderView->SetGroupBy(PKEY_Null, TRUE)), "PRECONDITION: This PC's view stops grouping");
    Check(ReconcileShellGrouping(s, true), "PRECONDITION: the mod did not take This PC's new grouping");
    // The mod lists them again from its own rows (thisPcRowsDirty), as its next frame does.
    Check(s.thisPcRowsDirty, "PRECONDITION: This PC's rows were not marked to be listed again");
    RefreshThisPcRows(s, false);
    Check([&] { StripScope column0(s); return s.displayedOrderHash != shown; }(),
        "PRECONDITION: This PC was not listed again with other rows");
    Check(s.rename.editor == editor && s.rename.column == 1 && s.rename.index == index,
        "the first column's listing closed the rename box of a later column");
    CancelRename(s);
    std::cout << "PASS: a later column's rename box stays open while This PC is listed again\n";
}

// While a later column's menu is built, Explorer's view answers with that
// column's arrangement (for the menu's Sort by and Group by). The mod's own
// reads of the view's grouping (and sort) then must not give column 0 the
// column's arrangement (New made from that menu made This PC lose its
// groups, and then get them back when the menu closed).
static void TestMillerColumnMenuKeepsFirstColumnArrangement(const std::wstring& fixture) {
    // Explorer's menus for the columns, as when their shell32 symbols were
    // found (InstallInlineNativeMenu, InstallColumnNativeMenu). The symbol
    // hooks themselves are not installed here: the view gives its own answer.
    struct Route {
        bool item = g_inlineNativeMenu.exchange(true), column = g_columnNativeMenu.exchange(true);
        ~Route() { g_inlineNativeMenu = item; g_columnNativeMenu = column; EndColumnMenu(); }
    } route;
    MillerNew::ThisPcStrip strip(fixture, L"miller-menu-arrangement");
    auto& s = *strip.state;
    FocusFixture::Session focus(strip.live->host.frame, s.hwnd);
    ActivateMillerColumn(s, 1);
    {
        ColumnBinding column(s, 1, true);
        Check(!s.grouping.enabled, "PRECONDITION: the drive's column is grouped");
    }
    POINT screen{};
    {
        ColumnBinding column(s, 1, true);
        RECT client{}; GetClientRect(s.hwnd, &client);
        screen = {LONG(MillerColumnOriginX(s, size_t(1))) + 8, (client.top + client.bottom) / 2};
        Check(ClientToScreen(s.hwnd, &screen), "PRECONDITION: map the point to the screen");
    }
    bool menuActive = false, grouped = false, groupRead = true, sortRead = true;
    {
        MenuFixture::Session menu(s.hwnd);
        MenuFixture::during = [&] {
            menuActive = ColumnMenuActive();
            StripScope column0(s);
            ShellGroupSpec grouping; SortSpec sort;
            groupRead = TryReadShellGrouping(s, grouping);
            sortRead = ReadShellSort(s, sort);
            ReconcileShellGrouping(s, true);
            grouped = s.grouping.enabled;
        };
        OverlayProc(s.hwnd, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(s.hwnd), MAKELPARAM(screen.x, screen.y));
        Check(MenuFixture::calls == 1, "PRECONDITION: the column's menu was not requested");
        EndColumnMenu();
    }
    Check(menuActive, "PRECONDITION: the column's menu was not being built");
    Check(!groupRead && !sortRead, "the view's arrangement was read while it answered for a later column's menu");
    Check(grouped, "a later column's menu gave This PC that column's grouping");
    std::cout << "PASS: a later column's menu leaves the first column's grouping as it is\n";
}// Ctrl+Shift+C (Copy as path) acts on the selection the mod shows: a later
// column's selection, which Explorer's list does not hold, and the first
// column's, through Explorer's view. The Shell writes the real clipboard.
static void TestMillerCopyAsPath(const std::wstring& fixture) {
    Regression::Claim(Regression::Clipboard, "the Shell's Copy as path command");
    const HRESULT ole = OleInitialize(nullptr);
    Check(SUCCEEDED(ole), "OLE for the clipboard command");
    struct Ole { ~Ole() { OleUninitialize(); } } oleScope;
    MillerMenu::Strip strip(fixture, L"miller-copy-path");
    auto& s = strip.s;
    FocusFixture::Session focus(strip.live.host.frame, s.hwnd);
    ModifierFixture::Session modifiers;
    // The harness substitutes OpenClipboard/CloseClipboard; the Shell's clipboard needs user32's own.
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    const auto realOpen = reinterpret_cast<BOOL(WINAPI*)(HWND)>(GetProcAddress(user32, "OpenClipboard"));
    const auto realClose = reinterpret_cast<BOOL(WINAPI*)()>(GetProcAddress(user32, "CloseClipboard"));
    Check(realOpen && realClose, "user32's clipboard functions");
    // PRECONDITION: a clipboard reader (clipboard history) has closed it again;
    // it reads after every change, ours and the Shell's.
    const auto awaitFree = [&] {
        const ULONGLONG since = GetTickCount64();
        bool free = false;
        while (!(free = realOpen(nullptr) != FALSE) && GetTickCount64() - since < 5000) Sleep(1);
        if (free) realClose();
        Check(free, "PRECONDITION: another program kept the clipboard open");
    };
    const auto text = [&] {
        awaitFree();
        ComPtr<IDataObject> held;
        FORMATETC format{CF_UNICODETEXT, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM medium{};
        std::wstring value;
        if (SUCCEEDED(OleGetClipboard(&held)) && held && SUCCEEDED(held->GetData(&format, &medium))) {
            value = static_cast<const wchar_t*>(GlobalLock(medium.hGlobal));
            GlobalUnlock(medium.hGlobal); ReleaseStgMedium(&medium);
        }
        while (!value.empty() && (value.back() == L'\n' || value.back() == L'\r')) value.pop_back();
        if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"') value = value.substr(1, value.size() - 2);
        return value;
    };
    const auto press = [&](WPARAM key, bool shift) {
        modifiers.keys[VK_CONTROL] = 0x80; modifiers.keys[VK_SHIFT] = shift ? 0x80 : 0;
        MSG msg{s.hwnd, WM_KEYDOWN, key, 1}; msg.time = GetTickCount();
        const bool fileKey = IsNativeFileKey(msg);
        const bool handled = fileKey && HandleNativeFileKey(msg, &s);
        modifiers.keys[VK_CONTROL] = modifiers.keys[VK_SHIFT] = 0;
        return std::pair{fileKey, handled};
    };
    Check(!press('X', true).first, "Ctrl+Shift+X was taken for a file command");
    for (const auto& [column, name, relative] : {std::tuple{size_t(1), L"a.txt", L"alpha\\a.txt"},
             std::tuple{size_t(0), L"zeta.txt", L"zeta.txt"}}) {
        Regression::Scope scope(column ? "later column" : "first column");
        strip.Select(column, {name});
        if (!column) Check(SyncNativeSelection(s), "PRECONDITION: Explorer's list holds the selection");
        AwaitSelectionIdentities(s);
        awaitFree();
        Check(SUCCEEDED(OleSetClipboard(nullptr)) && realOpen(nullptr) && EmptyClipboard() && realClose(),
            "PRECONDITION: empty the clipboard");
        awaitFree();
        const auto [fileKey, handled] = press('C', true);
        Check(fileKey && handled, "Ctrl+Shift+C was not handled as a file command");
        const auto copied = text();
        if (!MillerNew::SamePath(copied, strip.Path(relative))) std::wcout << L"COPIED " << copied << std::endl;
        Check(MillerNew::SamePath(copied, strip.Path(relative)), "Copy as path did not copy the selected item's path");
    }
    std::cout << "PASS: Ctrl+Shift+C copies the path of the selection shown, in a later column and in the first\n";
}

// File commands act on the selection Explorer's status bar shows. Shift+Delete
// through the real key route (HandleNativeFileKey), on private fixture files.
// A dialog the Shell shows on the way is accepted; its owner sees its modal loop.
namespace MillerShownSelection {
struct AcceptShellDialog {
    HWND frame;
    static LRESULT CALLBACK Owner(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
        if (message == WM_ENTERIDLE && wp == MSGF_DIALOGBOX && lp)
            PostMessageW(reinterpret_cast<HWND>(lp), WM_COMMAND, IDYES, 0);
        return DefSubclassProc(hwnd, message, wp, lp);
    }
    // The test view is a STATIC window. The dialog's own message loop
    // dispatches the view's queued work to it; in Explorer the view's window
    // procedure is the mod's, so it is passed on there, as InlineLive::Pump does.
    HWND view;
    static LRESULT CALLBACK View(HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
        if (message == kMsgPreparedSelection || message == kMsgFlushDirectoryChanges || message == kMsgNativeCatalog ||
            message == kMsgInlineTreeReady || message == kMsgAdoptNativeSelectAll || message == kMsgInlineTreeReopen ||
            message == kMsgInlineSelectionNotice || message == kMsgReleaseShellNotify || message == kMsgDirectoryReady ||
            message == kMsgInlineSelectionRename || message == kMsgPaletteReady)
            return OverlayProc(hwnd, message, wp, lp);
        return DefSubclassProc(hwnd, message, wp, lp);
    }
    AcceptShellDialog(HWND owner, HWND overlay) : frame(owner), view(overlay) {
        Check(SetWindowSubclass(frame, Owner, 11, 0) && SetWindowSubclass(view, View, 12, 0),
            "PRECONDITION: the Shell dialog observer");
    }
    ~AcceptShellDialog() { RemoveWindowSubclass(frame, Owner, 11); RemoveWindowSubclass(view, View, 12); }
};
inline bool ShiftDelete(ViewState& s, HWND frame) {
    ModifierFixture::Session modifiers;
    modifiers.keys[VK_SHIFT] = 0x80;
    FocusFixture::focus = s.hwnd;
    AcceptShellDialog dialog(frame, s.hwnd);
    static DWORD time = GetTickCount(); // Each press is a new input.
    MSG msg{s.hwnd, WM_KEYDOWN, VK_DELETE, 1}; msg.time = ++time;
    return IsNativeFileKey(msg) && HandleNativeFileKey(msg, &s);
}
} // namespace MillerShownSelection

// New made in a column that is not the last one (Explorer's own New > Folder
// of column 0's view) while a later column holds a selection: the new item's
// column becomes the column in use, so Delete removes the new item, not the
// later column's selection.
static void TestMillerNewItemTakesColumn(const std::wstring& fixture) {
    using namespace NewItemFixture;
    MillerMenu::Strip strip(fixture, L"miller-new-takes-column", true);
    auto& s = strip.s;
    FocusFixture::Session focus(strip.live.host.frame, s.hwnd);
    EditRequestHook edits(s);
    strip.Select(2, {L"deep.txt"});
    Check(s.miller.focus == 2, "PRECONDITION: the last column is not in use");
    // Explorer's empty-space menu of its own view (column 0): New > Folder.
    ComPtr<IShellView> view;
    ComPtr<IContextMenu> menu;
    Check(SUCCEEDED(s.folderView.As(&view)) &&
        SUCCEEDED(view->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&menu))) && menu, "PRECONDITION: Explorer's folder menu");
    IUnknown_SetSite(menu.Get(), s.folderView.Get());
    const HMENU items = CreatePopupMenu();
    Check(SUCCEEDED(menu->QueryContextMenu(items, 0, 1, 0x7FFF, CMF_NORMAL)), "PRECONDITION: folder menu items");
    const auto before = Children(strip.live.root);
    CMINVOKECOMMANDINFOEX invoke{sizeof(invoke)};
    invoke.fMask = CMIC_MASK_UNICODE; invoke.hwnd = strip.live.host.frame; invoke.nShow = SW_SHOWNORMAL;
    invoke.lpVerb = CMDSTR_NEWFOLDERA; invoke.lpVerbW = CMDSTR_NEWFOLDERW;
    const HRESULT created = menu->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&invoke));
    DestroyMenu(items);
    IUnknown_SetSite(menu.Get(), nullptr);
    Check(SUCCEEDED(created), "PRECONDITION: Explorer's New > Folder");
    const auto item = NewChild(before, strip.live.root);
    Check(!item.empty(), "PRECONDITION: New > Folder created nothing");
    SettleCreation(strip.live, "the created item's rename never opened");
    Check(s.rename.editor && s.rename.column == 0, "PRECONDITION: the rename box did not open in the first column");
    std::cout << "FOCUS after New: column " << s.miller.focus << std::endl;
    Check(s.miller.focus == 0, "the new item's column did not become the column in use");
    {
        ColumnBinding later(s, 2, true);
        Check(!s.selectedFlags.Count(0, s.selectedFlags.size()), "the column left kept its selection");
    }
    CancelRename(s);
    Check(MillerShownSelection::ShiftDelete(s, strip.live.host.frame), "PRECONDITION: Shift+Delete was not handled");
    Check(std::filesystem::exists(strip.Path(L"alpha/sub/deep.txt")),
        "Delete removed the later column's selection instead of the new item");
    Check(!std::filesystem::exists(item), "Delete did not remove the new item");
    std::cout << "PASS: New in an earlier column makes it the column in use; Delete removes the new item only\n";
}

// Two selections on screen: a later column in use with its selection, while
// Explorer's own view (column 0) holds another item (selected through the
// view's own SelectItem). A file command does not run on either one.
static void TestMillerFileCommandSelectionsDisagree(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture, L"miller-selection-disagree", true);
    auto& s = strip.s;
    FocusFixture::Session focus(strip.live.host.frame, s.hwnd);
    strip.Select(2, {L"deep.txt"});
    int zeta = -1;
    for (int i = 0, count = 0; SUCCEEDED(s.folderView->ItemCount(SVGIO_ALLVIEW, &count)) && i < count; ++i) {
        PITEMID_CHILD child = nullptr;
        if (FAILED(s.folderView->Item(i, &child))) continue;
        OwnedPidl owned(child);
        if (NativeChildName(s.folder.Get(), owned.get()) == L"zeta.txt") { zeta = i; break; }
    }
    Check(zeta >= 0 && SUCCEEDED(s.folderView->SelectItem(zeta, SVSI_SELECT | SVSI_DESELECTOTHERS)),
        "PRECONDITION: Explorer's view selects zeta.txt");
    int native = 0;
    Check(SUCCEEDED(s.folderView->ItemCount(SVGIO_SELECTION, &native)) && native == 1,
        "PRECONDITION: Explorer's view holds one item");
    Check(s.miller.focus == 2, "PRECONDITION: the last column is not in use");
    Check(MillerShownSelection::ShiftDelete(s, strip.live.host.frame), "the refused Delete was passed on to Explorer");
    Check(std::filesystem::exists(strip.Path(L"alpha/sub/deep.txt")),
        "Delete ran on the column's selection while Explorer's view held another item");
    Check(std::filesystem::exists(strip.Path(L"zeta.txt")), "Delete ran on Explorer's view's selection");
    // Once both agree (Explorer's view lets its item go), the same key deletes.
    Check(SUCCEEDED(s.folderView->SelectItem(zeta, SVSI_DESELECT)), "PRECONDITION: Explorer's view lets zeta.txt go");
    AwaitSelectionIdentities(s);
    Check(MillerShownSelection::ShiftDelete(s, strip.live.host.frame), "PRECONDITION: Shift+Delete was not handled");
    Check(!std::filesystem::exists(strip.Path(L"alpha/sub/deep.txt")), "Delete did not run once both selections agreed");
    std::cout << "PASS: a file command does not run while Explorer's view and the column in use hold different selections\n";
}

// The same count, other items: with expanded folders the selection holds
// zeta.txt and alpha/a.txt, and Explorer's view (its own SelectItem) holds
// gamma instead of zeta.txt. Each holds one item of the open folder, so only
// the items themselves differ. A file command does not run.
static void TestInlineFileCommandSameCountOtherItems(const std::wstring& fixture) {
    InlineLive::Live live(InlineLive::MakeTree(fixture, L"inline-selection-other-items"), 4);
    auto& s = live.state;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    live.Open(L"alpha");
    live.SelectOnly({L"zeta.txt", L"alpha\\a.txt"});
    Check(SyncNativeSelection(s), "PRECONDITION: Explorer's view holds zeta.txt");
    const auto nativeIndex = [&](const wchar_t* name) {
        for (int i = 0, count = 0; SUCCEEDED(s.folderView->ItemCount(SVGIO_ALLVIEW, &count)) && i < count; ++i) {
            PITEMID_CHILD child = nullptr;
            if (FAILED(s.folderView->Item(i, &child))) continue;
            OwnedPidl owned(child);
            if (NativeChildName(s.folder.Get(), owned.get()) == name) return i;
        }
        return -1;
    };
    const int gamma = nativeIndex(L"gamma"), zeta = nativeIndex(L"zeta.txt");
    Check(gamma >= 0 && zeta >= 0 && SUCCEEDED(s.folderView->SelectItem(gamma, SVSI_SELECT | SVSI_DESELECTOTHERS)),
        "PRECONDITION: Explorer's view selects gamma instead");
    int native = 0;
    Check(SUCCEEDED(s.folderView->ItemCount(SVGIO_SELECTION, &native)) && native == 1,
        "PRECONDITION: Explorer's view holds one item, as the selection's open-folder part");
    Check(MillerShownSelection::ShiftDelete(s, live.host.frame), "the refused Delete was passed on to Explorer");
    std::cout << "KEPT zeta.txt=" << std::filesystem::exists(live.Path(L"zeta.txt")) << " alpha/a.txt=" << std::filesystem::exists(live.Path(L"alpha/a.txt")) << " gamma=" << std::filesystem::exists(live.Path(L"gamma")) << std::endl;
    for (const auto* kept : {L"zeta.txt", L"alpha/a.txt", L"gamma"})
        Check(std::filesystem::exists(live.Path(kept)), "Delete ran while Explorer's view held other items of the same count");
    // Once both hold the same items, the same key deletes the selection.
    Check(SUCCEEDED(s.folderView->SelectItem(zeta, SVSI_SELECT | SVSI_DESELECTOTHERS)),
        "PRECONDITION: Explorer's view selects zeta.txt again");
    AwaitSelectionIdentities(s);
    Check(MillerShownSelection::ShiftDelete(s, live.host.frame), "PRECONDITION: Shift+Delete was not handled");
    Check(!std::filesystem::exists(live.Path(L"zeta.txt")) && !std::filesystem::exists(live.Path(L"alpha/a.txt")),
        "Delete did not run once both held the same items");
    Check(std::filesystem::exists(live.Path(L"gamma")), "Delete removed an item that was not selected");
    std::cout << "PASS: a file command does not run while Explorer's view holds other items of the same count\n";
}

// A later column whose folder can no longer be named (moved away, an offline
// share) gets no New. New once fell back to the first column's folder and
// created the item there, in a folder the user was not working in. The
// Shell's own New menu, initialized as shell32 does for the command bar.
static void TestMillerNewUnresolvedColumn(const std::wstring& fixture) {
    using namespace MillerNew;
    MillerMenu::Strip strip(fixture, L"miller-new-unresolved");
    auto& s = strip.s;
    NewMenuOriginal original;
    const auto root = ParseFolder(strip.live.root);
    const auto alpha = strip.Path(L"alpha");
    ActivateMillerColumn(s, 1);
    {
        ColumnBinding bound(s, 1, true);
        Check(s.boundPane && SamePath(s.boundPane->folder, alpha), "PRECONDITION: column 1 is not alpha");
        Check(!s.boundPane->identity, "PRECONDITION: column 1 carries a Shell ID (resolved without its path)");
    }
    // The folder leaves its path; its column has not been told yet.
    Check(MoveFileW(alpha.c_str(), (alpha + L"-moved").c_str()), "PRECONDITION: move alpha away");
    const auto inRoot = NewItemFixture::Children(strip.live.root);
    ComPtr<IShellExtInit> init; ComPtr<IContextMenu> menu;
    Check(SUCCEEDED(CoCreateInstance(CLSID_NewMenu, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&init))), "Shell New menu");
    if (SUCCEEDED(NewMenuInitializeHook(init.Get(), root.get(), nullptr, nullptr)) && SUCCEEDED(init.As(&menu))) {
        const HMENU popup = CreatePopupMenu();
        if (SUCCEEDED(menu->QueryContextMenu(popup, 0, 1, 0x7FFF, CMF_NORMAL))) {
            CMINVOKECOMMANDINFOEX invoke{sizeof(invoke)};
            invoke.fMask = CMIC_MASK_UNICODE | CMIC_MASK_FLAG_NO_UI; invoke.nShow = SW_SHOWNORMAL;
            invoke.lpVerb = CMDSTR_NEWFOLDERA; invoke.lpVerbW = CMDSTR_NEWFOLDERW;
            menu->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&invoke));
        }
        DestroyMenu(popup);
    }
    const auto made = NewItemFixture::NewChild(inRoot, strip.live.root);
    if (!made.empty()) std::wcout << L"CASE created in the first column: " << made << std::endl;
    Check(made.empty(), "New for an unresolved column created the item in the first column's folder");
    std::cout << "PASS: New for a column whose folder cannot be named creates nothing elsewhere\n";
}
