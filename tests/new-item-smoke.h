// New items and their rename (1.1.23), against a genuine private
// ExplorerBrowser and the real Shell New menu: New in a folder's own menu
// creates inside that folder (top level and inside an expanded folder),
// Explorer's request to rename an item (CDefView::SelectAndEditItem) opens a
// visible rename box on its row once it exists, also when the item appears
// later or unreported, and renaming an expanded folder keeps its expansion
// without the nested rows animating as insertions.
namespace NewItemFixture {
// Stand-in for the Windhawk symbol hook on CDefView::SelectAndEditItem: the
// production detour patched into the view's INewMenuClient vtable, which the
// Shell's New menu (and Send to > zip) call to rename their new item.
struct EditRequestHook {
    std::vector<void**> slots;
    void* original = nullptr;
    DefViewSelectAndEdit_t previous = g_defViewSelectAndEditOriginal;
    ComPtr<INewMenuClient> client;
    HWND native = nullptr;
    explicit EditRequestHook(ViewState& state) {
        IUnknown* view = state.folderView.Get();
        // The overlay's attachment to Explorer's view window, as production
        // records it on attach (the hook finds its tab through it).
        ComPtr<IShellView> shellView;
        Check(view && SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&shellView))) && SUCCEEDED(shellView->GetWindow(&native)) &&
            native == state.nativeHwnd && SetPropW(native, kOverlayProperty, state.hwnd), "the view window's overlay");
        Check(view && SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&client))), "the view's INewMenuClient");
        original = (*reinterpret_cast<void***>(client.Get()))[4]; // SelectAndEditItem
        Check(original != reinterpret_cast<void*>(&DefViewSelectAndEditHook), "the view's vtable is already patched");
        // A function hook catches every caller: patch every table entry in the
        // implementing module that dispatches to it, not only this interface's.
        HMODULE owner = nullptr;
        Check(GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            static_cast<LPCWSTR>(original), &owner), "SelectAndEditItem module");
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(owner);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const BYTE*>(owner) + dos->e_lfanew);
        const auto* section = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
            if (section->Characteristics & IMAGE_SCN_MEM_EXECUTE) continue;
            auto* begin = reinterpret_cast<void**>(reinterpret_cast<BYTE*>(owner) + section->VirtualAddress);
            const size_t count = section->Misc.VirtualSize / sizeof(void*);
            for (size_t k = 0; k < count; ++k) if (begin[k] == original) slots.push_back(begin + k);
        }
        std::cout << "EDIT REQUEST stand-in patches " << slots.size() << " table entries" << std::endl;
        Check(!slots.empty(), "SelectAndEditItem table entries");
        g_defViewSelectAndEditOriginal = reinterpret_cast<DefViewSelectAndEdit_t>(original);
        Patch(reinterpret_cast<void*>(&DefViewSelectAndEditHook));
    }
    ~EditRequestHook() { Patch(original); g_defViewSelectAndEditOriginal = previous; RemovePropW(native, kOverlayProperty); }
    void Patch(void* value) {
        for (void** slot : slots) {
            DWORD old = 0; VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old);
            *slot = value; VirtualProtect(slot, sizeof(void*), old, &old);
        }
    }
    // Explorer's own request, as Send to > zip makes it: the item's absolute
    // ID, possibly before the item exists.
    void Request(const std::wstring& path) {
        PIDLIST_ABSOLUTE raw = SHSimpleIDListFromPath(path.c_str());
        Check(raw != nullptr, "the requested item's ID");
        OwnedPidl item(raw);
        // Explorer's own delayed edit may fail for an item not there yet; the
        // request itself is what the mod observes.
        client->SelectAndEditItem(item.get(), NMCSAEI_SELECT | NMCSAEI_EDIT);
    }
};
// The items directly inside a folder on disk.
std::vector<std::wstring> Children(const std::wstring& folder) {
    std::vector<std::wstring> names;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) names.push_back(entry.path().filename().wstring());
    std::sort(names.begin(), names.end());
    return names;
}
std::wstring NewChild(const std::vector<std::wstring>& before, const std::wstring& folder) {
    std::wstring added;
    for (const auto& name : Children(folder))
        if (!std::binary_search(before.begin(), before.end(), name)) {
            Check(added.empty(), "more than one item was created");
            added = JoinPath(folder, name);
        }
    return added;
}
// The mod's own completion state for a created item's rename: no request or
// pending item left, and every listing it started has arrived.
bool CreationSettled(InlineLive::Live& live) {
    auto& s = live.state;
    return live.Idle() && s.expectedEditPath.empty() && s.pendingCreatedItemPath.empty();
}
// Live::Settle with the overlay's own timers delivered, as on its window
// (a refresh deferred while the rename box was open resumes on them).
void SettleOverlay(InlineLive::Live& live, const char* what) {
    auto& s = live.state;
    Check(Eventually([&] {
        for (MSG m{}; PeekMessageW(&m, s.hwnd, WM_TIMER, WM_TIMER, PM_REMOVE);) OverlayProc(s.hwnd, m.message, m.wParam, m.lParam);
        live.Pump(); ReceiveDirectoryResults(s); ReceiveInlineTreeResults(s);
        return live.Idle();
    }, 30000), what);
    StopRowTransition(s);
}
void SettleCreation(InlineLive::Live& live, const char* what) {
    auto& s = live.state;
    Check(Eventually([&] {
        // The overlay's own timers (the created-item retry) reach OverlayProc,
        // as on the real overlay window.
        for (MSG m{}; PeekMessageW(&m, s.hwnd, WM_TIMER, WM_TIMER, PM_REMOVE);) OverlayProc(s.hwnd, m.message, m.wParam, m.lParam);
        live.Pump(); ReceiveDirectoryResults(s); ReceiveInlineTreeResults(s);
        return CreationSettled(live) || s.rename.editor;
    }, 30000), what);
    StopRowTransition(s);
}
// Rows inside expanded folders that animated in or out (a stable nested
// structure animates none of them for a rename).
struct NestedMotion {
    std::set<std::wstring> entered, left;
    void Record(const ViewState& s) {
        if (!s.rowTransitionActive) return;
        for (size_t k = 0; k < s.rowMotion.size(); ++k) {
            const size_t row = size_t(s.rowMotionFirst) + k;
            if (s.rowMotion[k].entering && row < s.entries.size() && s.entries[row].treeDepth > 0)
                entered.insert(s.entries[row].path);
        }
        for (const auto& row : s.disappearingRows)
            if (row.entry.treeDepth > 0) left.insert(row.entry.path);
    }
    void Settle(InlineLive::Live& live, const char* what) {
        auto& s = live.state;
        Check(Eventually([&] {
            live.Pump(); ReceiveDirectoryResults(s); Record(s); ReceiveInlineTreeResults(s); Record(s);
            return live.Idle();
        }, 30000), what);
        StopRowTransition(s);
    }
    void Report(const char* what) const {
        for (const auto& path : entered) std::wcout << L"  entered: " << path << std::endl;
        for (const auto& path : left) std::wcout << L"  left: " << path << std::endl;
        Check(entered.empty() && left.empty(), what);
    }
};
// What the mod is still waiting for (printed before a settle that may fail).
void Report(InlineLive::Live& live) {
    live.Pump(); ReceiveDirectoryResults(live.state); ReceiveInlineTreeResults(live.state);
    auto& s = live.state;
    std::wcout << L"  state loaded=" << s.loaded << L" pending=" << s.directoryPending << L" watched=" << s.watchedChangePending
        << L" editor=" << (s.rename.editor != nullptr) << L" expected=" << s.expectedEditPath << L" created=" << s.pendingCreatedItemPath << std::endl;
    for (const auto& node : s.inlineTree)
        std::wcout << L"  node " << node.path << L" loaded=" << node.loaded << L" request=" << node.request << L" received=" << node.received << std::endl;
}
} // namespace NewItemFixture

// A file-system folder is the only item New is added for: a file, a zip
// (a folder that is also a file), several items or none get no New.
static void TestNewItemFolderRule(const std::wstring& fixture) {
    const auto root = InlineLive::MakeTree(fixture, L"new-item-rule");
    const auto zip = JoinPath(root, L"pack.zip");
    {
        // An empty zip archive: its end-of-central-directory record.
        const BYTE empty[22]{0x50, 0x4B, 0x05, 0x06};
        HANDLE file = CreateFileW(zip.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        DWORD written = 0;
        Check(file != INVALID_HANDLE_VALUE && WriteFile(file, empty, sizeof(empty), &written, nullptr), "private zip");
        CloseHandle(file);
    }
    const auto array = [&](std::initializer_list<std::wstring> relatives) {
        std::vector<OwnedPidl> owned; std::vector<PCIDLIST_ABSOLUTE> ids;
        for (const auto& relative : relatives) {
            PIDLIST_ABSOLUTE raw = nullptr;
            Check(SUCCEEDED(SHParseDisplayName(JoinPath(root, relative).c_str(), nullptr, &raw, 0, nullptr)), "rule item");
            owned.emplace_back(raw); ids.push_back(raw);
        }
        ComPtr<IShellItemArray> items;
        Check(SUCCEEDED(SHCreateShellItemArrayFromIDLists(UINT(ids.size()), ids.data(), &items)), "rule array");
        return items;
    };
    Check(bool(SingleFolderItem(array({L"alpha"}).Get())), "a folder was not given New");
    Check(bool(SingleFolderItem(array({L"alpha\\sub"}).Get())), "a folder inside a folder was not given New");
    Check(!SingleFolderItem(array({L"zeta.txt"}).Get()), "a file was given New");
    Check(!SingleFolderItem(array({L"pack.zip"}).Get()), "a zip archive was given New");
    Check(!SingleFolderItem(array({L"alpha", L"gamma"}).Get()), "two folders were given New");
    Check(!SingleFolderItem(nullptr), "no selection was given New");
    std::cout << "PASS: New is added only for one file-system folder, never a file, zip or several items\n";
}

// New in a folder's own menu (KDE Dolphin's convention) creates inside that
// folder, collapsed or inside an expanded folder: the folder is expanded and
// the new item's rename box is shown on its row. A file's menu gains no New.
// The menu Explorer would show is captured instead of tracked (offscreen).
static void TestNewItemFolderMenu(const std::wstring& fixture, bool nested) {
    using namespace InlineLive;
    using namespace NewItemFixture;
    const auto root = MakeTree(fixture, nested ? L"new-item-menu-nested" : L"new-item-menu");
    Live live(root, 4);
    auto& s = live.state;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    EditRequestHook edits(s);
    if (nested) live.Open(L"gamma");
    const std::wstring target = nested ? L"gamma\\inner" : L"beta";
    Check(!FindInlineTreeNode(s, live.Path(target)), "the target folder starts collapsed");
    // Stand-in for Explorer's popup: the menu the production hook passes on.
    static thread_local ComPtr<IContextMenu> shown;
    const auto popup = std::exchange(g_defViewPopupOriginal, +[](void*, IUnknown* menu, UINT, POINT, int) -> HRESULT {
        shown.Reset(); if (menu) menu->QueryInterface(IID_PPV_ARGS(&shown)); return S_OK; });
    struct Restore { decltype(popup) value; ~Restore() { g_defViewPopupOriginal = value; shown.Reset(); } } restore{popup};
    // The view the hook is called on: Explorer's own, bound to the tab.
    ComPtr<IShellView> defView;
    Check(SUCCEEDED(s.folderView.As(&defView)), "Explorer's view");
    const auto itemMenu = [&](const std::wstring& relative) {
        live.SelectOnly({relative.c_str()});
        Check(SyncNativeSelection(s), "menu selection");
        AwaitSelectionIdentities(s);
        ComPtr<IContextMenu> menu;
        if (s.entries[size_t(live.Row(relative))].treeDepth) {
            // Explorer builds the menu inside the mod's request for this tab.
            const InlineMenuRequest previous = t_inlineMenuRequest;
            t_inlineMenuRequest = InlineMenuRequest{s.hwnd, s.lifetimeToken};
            Check(InlineMenuOwner(defView.Get()) == &s && SUCCEEDED(InlineSelectionViewObject(s, IID_PPV_ARGS(&menu))),
                "nested item menu");
            t_inlineMenuRequest = previous;
        } else {
            ComPtr<IShellView> view;
            Check(SUCCEEDED(s.folderView.As(&view)) &&
                SUCCEEDED(view->GetItemObject(SVGIO_SELECTION, IID_PPV_ARGS(&menu))), "Explorer's item menu");
        }
        IUnknown_SetSite(menu.Get(), s.folderView.Get());
        Check(SUCCEEDED(DefViewPopupHook(defView.Get(), menu.Get(), 0, {}, 0)) && shown, "the item menu was not shown");
        return std::pair{menu, shown};
    };
    {
        const auto [menu, presented] = itemMenu(nested ? L"gamma\\c.txt" : L"zeta.txt");
        Check(presented.Get() == menu.Get(), "a file's menu gained New");
    }
    const auto [menu, presented] = itemMenu(target);
    Check(presented.Get() != menu.Get(), "the folder's menu did not gain New");
    const HMENU items = CreatePopupMenu();
    Check(SUCCEEDED(presented->QueryContextMenu(items, 0, 1, 0x7FFF, CMF_NORMAL)), "folder menu items");
    // Its New > Folder, by Explorer's verb, as the menu's New entry runs it.
    const auto open = Children(root), inside = Children(live.Path(target));
    CMINVOKECOMMANDINFOEX invoke{sizeof(invoke)};
    invoke.fMask = CMIC_MASK_UNICODE; invoke.hwnd = live.host.frame; invoke.nShow = SW_SHOWNORMAL;
    invoke.lpVerb = CMDSTR_NEWFOLDERA; invoke.lpVerbW = CMDSTR_NEWFOLDERW;
    const HRESULT created = presented->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&invoke));
    DestroyMenu(items);
    Check(SUCCEEDED(created), "the folder menu's New > Folder");
    Check(Children(root) == open, "New in a folder's menu created beside the folder");
    const auto item = NewChild(inside, live.Path(target));
    Check(!item.empty(), "New in a folder's menu created nothing inside it");
    SettleCreation(live, "the created item's rename never opened");
    Check(FindInlineTreeNode(s, live.Path(target)) != nullptr, "the target folder was not expanded for its new item");
    ShellRenameFixture::CheckRenameBoxShown(s, item, "folder New rename box");
    Check(s.entries[size_t(s.rename.index)].treeDepth == (nested ? 2 : 1), "the rename box is not on the nested row");
    CancelRename(s);
    // Explorer populates a menu again for its default command only (no New):
    // that population's commands never reach the New menu added before.
    {
        const HMENU defaults = CreatePopupMenu();
        Check(SUCCEEDED(presented->QueryContextMenu(defaults, 0, 1, 0x7FFF, CMF_DEFAULTONLY)), "default-only population");
        const auto before = Children(live.Path(target));
        const HRESULT again = presented->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&invoke));
        DestroyMenu(defaults);
        Check(FAILED(again) && Children(live.Path(target)) == before,
            "a default-only population still ran New from the previous population");
    }
    std::cout << "PASS: New in a folder's menu" << (nested ? " (inside an expanded folder)" : "")
              << " creates inside it, expands it and shows the rename box on the new row; a default-only population has no New\n";
}

// Windows 11's menu runs New as CNewItemSubCommand::Invoke(items), which then
// initializes a Shell New menu with the window's folder. Within that Invoke
// the production hooks give the New menu the invoked folder; outside it, and
// for a file, the New menu keeps the folder it was given.
static void TestNewItemInvokeTarget(const std::wstring& fixture) {
    using namespace NewItemFixture;
    const auto root = InlineLive::MakeTree(fixture, L"new-item-invoke");
    void* const initialize = NewMenuInitializeAddress();
    Check(initialize != nullptr, "PRECONDITION: Shell New menu object");
    const auto previousInit = std::exchange(g_newMenuInitializeOriginal, reinterpret_cast<NewMenuInitialize_t>(initialize));
    static thread_local OwnedPidl window;
    // Stand-in for CNewItemSubCommand::Invoke: CreateAndInitializeNewMenu with
    // the window's folder (the production Initialize detour), then New > Folder.
    const auto previousInvoke = std::exchange(g_newItemInvokeOriginal, +[](void*, IShellItemArray*, IBindCtx*) -> HRESULT {
        ComPtr<IShellExtInit> init; ComPtr<IContextMenu> menu;
        HRESULT hr = CoCreateInstance(CLSID_NewMenu, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&init));
        if (SUCCEEDED(hr)) hr = NewMenuInitializeHook(init.Get(), window.get(), nullptr, nullptr);
        if (SUCCEEDED(hr)) hr = init.As(&menu);
        const HMENU popup = CreatePopupMenu();
        if (SUCCEEDED(hr)) hr = menu->QueryContextMenu(popup, 0, 1, 0x7FFF, CMF_NORMAL);
        CMINVOKECOMMANDINFOEX invoke{sizeof(invoke)};
        invoke.fMask = CMIC_MASK_UNICODE | CMIC_MASK_FLAG_NO_UI; invoke.nShow = SW_SHOWNORMAL;
        invoke.lpVerb = CMDSTR_NEWFOLDERA; invoke.lpVerbW = CMDSTR_NEWFOLDERW;
        if (SUCCEEDED(hr)) hr = menu->InvokeCommand(reinterpret_cast<LPCMINVOKECOMMANDINFO>(&invoke));
        DestroyMenu(popup);
        return hr;
    });
    struct Restore {
        decltype(previousInit) a; decltype(previousInvoke) b;
        ~Restore() { g_newMenuInitializeOriginal = a; g_newItemInvokeOriginal = b; window.reset(); }
    } restore{previousInit, previousInvoke};
    PIDLIST_ABSOLUTE raw = nullptr;
    Check(SUCCEEDED(SHParseDisplayName(root.c_str(), nullptr, &raw, 0, nullptr)), "window folder ID");
    window.reset(raw);
    const auto invokeOn = [&](const std::wstring& relative) {
        PIDLIST_ABSOLUTE id = nullptr;
        Check(SUCCEEDED(SHParseDisplayName(JoinPath(root, relative).c_str(), nullptr, &id, 0, nullptr)), "invoked item ID");
        OwnedPidl owned(id);
        PCIDLIST_ABSOLUTE ids[]{id};
        ComPtr<IShellItemArray> items;
        Check(SUCCEEDED(SHCreateShellItemArrayFromIDLists(1, ids, &items)), "invoked items");
        Check(SUCCEEDED(NewItemInvokeHook(nullptr, items.Get(), nullptr)), "New entry");
        Check(t_newMenuFolder == nullptr, "the invoked folder outlived its Invoke");
    };
    for (const auto& [relative, expected] : {std::pair{std::wstring(L"alpha"), std::wstring(L"alpha")},
             std::pair{std::wstring(L"alpha\\sub"), std::wstring(L"alpha\\sub")},
             std::pair{std::wstring(L"zeta.txt"), std::wstring()}}) {
        Regression::Scope scope(std::string(relative.begin(), relative.end()));
        const auto into = expected.empty() ? root : JoinPath(root, expected);
        const auto before = Children(into);
        const auto openBefore = Children(root);
        invokeOn(relative);
        Check(!NewChild(before, into).empty(), "New did not create in the invoked folder (or, for a file, the window's)");
        if (!expected.empty()) Check(Children(root) == openBefore, "New created in the window's folder");
    }
    std::cout << "PASS: Windows 11's New entry creates in the folder it was invoked on, and in the window's folder for a file\n";
}

// Explorer asks the view to rename an item it creates (every New route, and
// Send to > Compressed folder about a second before the zip exists). The
// rename box opens on the item's row once it exists: reported later by the
// Shell, or already there but unreported (a zip written inside an expanded
// folder), at top level and inside an expanded folder alike.
static void TestNewItemEditRequest(const std::wstring& fixture, bool nested) {
    using namespace InlineLive;
    using namespace NewItemFixture;
    const auto root = MakeTree(fixture, nested ? L"new-item-request-nested" : L"new-item-request");
    Live live(root, 4);
    auto& s = live.state;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    EditRequestHook edits(s);
    if (nested) live.Open(L"alpha");
    const std::wstring folder = nested ? live.Path(L"alpha") : root;
    // Reported later: the request comes first, then the Shell's report.
    {
        Regression::Scope scope("reported later");
        const auto item = JoinPath(folder, L"later.zip");
        edits.Request(item);
        Check(!s.rename.editor && !_wcsicmp(s.expectedEditPath.c_str(), item.c_str()),
            "the request for an item that does not exist yet was not kept");
        HANDLE file = CreateFileW(item.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        Check(file != INVALID_HANDLE_VALUE, "late item"); CloseHandle(file);
        Notify(SHCNE_CREATE, item);
        SettleCreation(live, "the late item's rename never opened");
        ShellRenameFixture::CheckRenameBoxShown(s, item, "late item rename box");
        CancelRename(s); FocusFixture::focus = s.hwnd; // Back to the list, as closing the box does.
        SettleOverlay(live, "after the late item");
    }
    // Unreported: written without the Shell, then requested.
    {
        Regression::Scope scope("unreported");
        const auto item = JoinPath(folder, L"quiet.zip");
        HANDLE file = CreateFileW(item.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        Check(file != INVALID_HANDLE_VALUE, "quiet item"); CloseHandle(file);
        edits.Request(item);
        SettleCreation(live, "the unreported item's rename never opened");
        ShellRenameFixture::CheckRenameBoxShown(s, item, "unreported item rename box");
        Check(s.entries[size_t(s.rename.index)].treeDepth == (nested ? 1 : 0), "the rename box is on the wrong level");
        CancelRename(s); FocusFixture::focus = s.hwnd; // Back to the list, as closing the box does.
        SettleOverlay(live, "after the unreported item");
    }
    // Input before the item exists cancels the request (the user moved on).
    {
        Regression::Scope scope("cancelled");
        const auto item = JoinPath(folder, L"never.zip");
        edits.Request(item);
        Check(!s.expectedEditPath.empty(), "the request was not kept");
        OverlayProc(s.hwnd, WM_KEYDOWN, VK_ESCAPE, 0);
        Check(s.expectedEditPath.empty(), "a key before the item existed did not cancel its rename");
        HANDLE file = CreateFileW(item.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
        Check(file != INVALID_HANDLE_VALUE, "cancelled item"); CloseHandle(file);
        const unsigned hints = live.host.shellHints;
        Notify(SHCNE_CREATE, item);
        if (nested) live.Flush({L"alpha"}); // The expanded folder lists the item on its refresh report.
        else {
            // The creation report itself, delivered (SHCNF_FLUSH) and received
            // here. No refresh of the open folder: Explorer's own view, closed
            // right after this test, keeps a directory handle on a folder it
            // was told to refresh (docs/1.1.26-new-item-handle.md).
            Check(Eventually([&] { live.Pump(); return live.host.shellHints > hints; }, 30000),
                "the Shell's creation report never arrived");
        }
        SettleOverlay(live, "after the cancelled item");
        Check(!s.rename.editor, "a cancelled request still opened the rename box");
    }
    std::cout << "PASS: Explorer's rename request" << (nested ? " inside an expanded folder" : "")
              << " shows the rename box once its item exists, reported later or not at all; input cancels it\n";
}

// Renaming an expanded folder (with the rename box, or by another program
// through the Shell) keeps it and its expanded folders expanded under the new
// name, as Dolphin does; its nested rows are the same rows, so none of them
// animates in or out. A folder moved away is forgotten with its descendants.
static void TestInlineDirsLiveRenameExpanded(const std::wstring& fixture) {
    using namespace InlineLive;
    using namespace NewItemFixture;
    const auto root = MakeTree(fixture, L"live-rename-expanded");
    Live live(root, 4);
    auto& s = live.state;
    FocusFixture::Session focus(live.host.frame, s.hwnd);
    live.Open(L"alpha"); live.Open(L"alpha\\sub"); live.Open(L"gamma"); live.Open(L"gamma\\inner");
    const auto kept = [&](const std::wstring& folder, std::initializer_list<const wchar_t*> rows) {
        if (!FindInlineTreeNode(s, live.Path(folder))) {
            for (const auto& node : s.inlineTree) std::wcout << L"  node: " << node.path << std::endl;
            for (const auto& e : s.entries) std::wcout << L"  row " << e.treeDepth << L": " << e.path << std::endl;
        }
        Check(FindInlineTreeNode(s, live.Path(folder)) != nullptr, "the renamed folder collapsed");
        for (const auto* row : rows) Check(live.Row(row) >= 0, "a row of the renamed folder is missing");
        live.CheckConsistent("after a rename");
    };
    // With the rename box: a top-level folder and a folder inside it.
    for (const auto& [from, to, rows] : {
             std::tuple{std::wstring(L"alpha\\sub"), std::wstring(L"alpha\\sub2"),
                 std::vector<const wchar_t*>{L"alpha\\sub2\\deep.txt"}},
             std::tuple{std::wstring(L"alpha"), std::wstring(L"alpha2"),
                 std::vector<const wchar_t*>{L"alpha2\\a.txt", L"alpha2\\sub2", L"alpha2\\sub2\\deep.txt"}}}) {
        Regression::Scope scope(std::string(from.begin(), from.end()));
        live.SelectOnly({from.c_str()});
        Check(SyncNativeSelection(s), "rename selection");
        BeginRename(s, live.Row(from));
        ShellRenameFixture::CheckRenameBoxShown(s, live.Path(from), "expanded folder rename box");
        const size_t slash = to.find_last_of(L'\\');
        SetWindowTextW(s.rename.editor, (slash == std::wstring::npos ? to : to.substr(slash + 1)).c_str());
        NestedMotion motion;
        FinishRename(s, true);
        motion.Record(s);
        live.Flush({L"", slash == std::wstring::npos ? std::wstring() : to.substr(0, slash)});
        motion.Settle(live, "the committed rename did not settle");
        Check(std::filesystem::is_directory(live.Path(to)), "the folder was not renamed");
        Check(!FindInlineTreeNode(s, live.Path(from)), "the old name stayed expanded");
        for (const auto* row : rows) Check(live.Row(row) >= 0, "a row of the renamed folder is missing");
        Check(FindInlineTreeNode(s, live.Path(to)) != nullptr, "the renamed folder collapsed");
        live.CheckConsistent("after the committed rename");
        motion.Report("nested rows animated as insertions or removals after the rename");
    }
    // Through the Shell (another window, a program).
    {
        Regression::Scope scope("Shell rename");
        ComPtr<IFileOperation> operation; ComPtr<IShellItem> item;
        Check(SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation))) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) &&
            SUCCEEDED(SHCreateItemFromParsingName(live.Path(L"gamma").c_str(), nullptr, IID_PPV_ARGS(&item))) &&
            SUCCEEDED(operation->RenameItem(item.Get(), L"gamma2", nullptr)) && SUCCEEDED(operation->PerformOperations()),
            "Shell rename");
        NestedMotion motion;
        // The Shell's rename report, delivered now (FLUSH) before judging.
        Notify(SHCNE_RENAMEFOLDER, live.Path(L"gamma"), live.Path(L"gamma2"));
        live.Flush({L"", L"gamma2"});
        motion.Settle(live, "the Shell rename did not settle");
        kept(L"gamma2", {L"gamma2\\c.txt", L"gamma2\\inner", L"gamma2\\inner\\i.txt"});
        Check(FindInlineTreeNode(s, live.Path(L"gamma2\\inner")) != nullptr, "a folder inside the renamed folder collapsed");
        Check(!FindInlineTreeNode(s, live.Path(L"gamma")), "the old name stayed expanded");
        motion.Report("nested rows animated as insertions or removals after the Shell rename");
    }
    // Moved away: forgotten with everything below it.
    {
        Regression::Scope scope("moved away");
        ComPtr<IFileOperation> operation; ComPtr<IShellItem> item, into;
        Check(SUCCEEDED(CoCreateInstance(CLSID_FileOperation, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&operation))) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) &&
            SUCCEEDED(SHCreateItemFromParsingName(live.Path(L"gamma2").c_str(), nullptr, IID_PPV_ARGS(&item))) &&
            SUCCEEDED(SHCreateItemFromParsingName(live.Path(L"beta").c_str(), nullptr, IID_PPV_ARGS(&into))) &&
            SUCCEEDED(operation->MoveItem(item.Get(), into.Get(), nullptr, nullptr)) &&
            SUCCEEDED(operation->PerformOperations()), "Shell move");
        Notify(SHCNE_RENAMEFOLDER, live.Path(L"gamma2"), live.Path(L"beta\\gamma2"));
        live.Flush({L"", L"beta"});
        live.Settle("the move did not settle");
        Check(!FindInlineTreeNode(s, live.Path(L"gamma2")) && !FindInlineTreeNode(s, live.Path(L"gamma2\\inner")),
            "a folder moved away stayed expanded");
        Check(live.Row(L"gamma2") < 0 && live.Row(L"gamma2\\c.txt") < 0, "a moved folder's rows stayed");
        live.CheckConsistent("after the move");
    }
    std::cout << "PASS: renaming an expanded folder (rename box or Shell) keeps it and its folders expanded, "
        "with no nested row animating in or out; a folder moved away is forgotten\n";
}

// A tree rebuild keeps what the user holds: the row at the top of the view
// stays where it is on screen when rows appear above it (an expanded folder
// above the view lists a new item), and the Shift range anchor inside a
// folder stays on its item when another folder opens.
static void TestInlineDirsLiveRebuildKeepsPlace(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"live-rebuild-place");
    MakeFolder(root);
    MakeFolder(JoinPath(root, L"aa"));
    for (int i = 0; i < 30; ++i) MakeFile(JoinPath(JoinPath(root, L"aa"), L"inner" + std::to_wstring(100 + i) + L".txt"));
    MakeFolder(JoinPath(root, L"ab"));
    MakeFile(JoinPath(JoinPath(root, L"ab"), L"x.txt"));
    for (int i = 0; i < 60; ++i) MakeFile(JoinPath(root, L"zz" + std::to_wstring(100 + i) + L".txt"));
    Live live(root, 62);
    auto& s = live.state;
    live.Open(L"aa");
    // Range anchor on a nested item, then another folder opens below it.
    if (live.Row(L"aa\\inner105.txt") < 0)
        for (const auto& e : s.entries) std::wcout << L"  row " << e.treeDepth << L" " << e.name << std::endl;
    live.SelectOnly({L"aa\\inner105.txt"});
    s.anchor = live.Row(L"aa\\inner105.txt");
    live.Open(L"ab");
    Check(s.anchor == live.Row(L"aa\\inner105.txt"), "the range anchor left its nested item when a folder opened");
    // Scroll so a top-level file is the top row, then add an item above it.
    const int top = live.Row(L"zz130.txt");
    s.scrollNow = s.scrollTarget = DocumentRowTop(s, top); ClampScroll(s);
    const float before = DocumentRowTop(s, top) - s.scrollNow;
    MakeFile(JoinPath(JoinPath(root, L"aa"), L"inner099.txt"));
    Notify(SHCNE_CREATE, live.Path(L"aa\\inner099.txt"));
    live.Flush({L"aa"});
    live.Settle("the expanded folder's new item did not list");
    Check(live.Row(L"aa\\inner099.txt") >= 0, "the new item above the view was not listed");
    const float after = DocumentRowTop(s, live.Row(L"zz130.txt")) - s.scrollNow;
    std::cout << "REBUILD top row offset before=" << before << " after=" << after << std::endl;
    Check(std::fabs(after - before) < .5f, "rows added above the view shifted what the user was looking at");
    std::cout << "PASS: a tree rebuild keeps the top row on screen and the range anchor on its nested item\n";
}

// Expanding a folder: its new rows unfold from under the folder's row and
// the rows below start from where they were on screen; nothing starts below
// its old place or off screen. Checked at the motion's first frame against
// the positions measured before the expansion (also with a cached listing).
static void TestInlineDirsLiveExpandMotion(const std::wstring& fixture, bool grouped) {
    using namespace InlineLive;
    const auto root = MakeTree(fixture, grouped ? L"live-expand-motion-grouped" : L"live-expand-motion");
    Live live(root, 4);
    auto& s = live.state;
    if (grouped) {
        // Grouped by type, through Explorer: headings sit between the rows.
        Check(SUCCEEDED(s.folderView->SetGroupBy(PKEY_ItemTypeText, TRUE)), "group by type");
        RefreshSortFromExplorer(s, true, true);
        live.Settled([&] { return s.grouping.enabled && !s.sections.empty(); }, "the grouped view did not settle");
    }
    for (int pass = 0; pass < 2; ++pass) {
        Regression::Scope scope(pass ? "cached listing" : "first listing");
        live.Settle("before expanding");
        std::unordered_map<std::wstring, float> before;
        for (int i = 0; i < s.total; ++i) before[s.entries[size_t(i)].path] = LayoutRowVisual(s, i, 1.f).top;
        const float folderBottom = before[live.Path(L"alpha")] + s.rowPx;
        bool wrong = false;
        const auto inspect = [&] {
            if (!s.rowTransitionActive) return;
            for (int i = 0; i < s.total; ++i) {
                const auto& e = s.entries[size_t(i)];
                const float start = LayoutRowVisual(s, i, 0.f).top;
                const auto old = before.find(e.path);
                const bool bad = old == before.end() ? std::fabs(start - folderBottom) > 1.f && start > folderBottom + 1.f
                                                     : std::fabs(start - old->second) > 1.f;
                if (bad) std::wcout << L"  start " << start << L" expected " << (old == before.end() ? folderBottom : old->second)
                                    << L" " << e.name << std::endl;
                wrong |= bad;
            }
        };
        ToggleInlineFolder(s, live.Row(L"alpha"));
        inspect();
        Check(Eventually([&] {
            live.Pump(); ReceiveDirectoryResults(s);
            bool pending = false;
            { ExclusiveSrwLock lock(s.background->directoryLock); pending = !s.background->treeResults.empty(); }
            if (pending) { ReceiveInlineTreeResults(s); inspect(); }
            return live.Idle();
        }, 30000), "the expansion did not settle");
        StopRowTransition(s);
        Check(!wrong, "an expanded folder's rows started their motion from the wrong place");
        live.Toggle(L"alpha"); live.Settle("collapse");
    }
    std::cout << "PASS: an expanded folder's rows unfold from under it and rows below start where they were\n";
}
