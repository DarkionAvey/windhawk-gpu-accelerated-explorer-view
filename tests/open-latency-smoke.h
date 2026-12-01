// Click-to-folder latency. A clicked local folder is shown from its own
// listing before Explorer's default action navigates, in the order Explorer's
// view will give it: its saved view state, else its folder type's default.
// Saved state is fed through ViewStateFixture in the exact bytes and types
// Explorer writes (the user's classes hive is never written); defaults are
// compared with Explorer's own view of a folder it has no state for.
namespace OpenLatency {
inline void File(const std::filesystem::path& path, size_t bytes, int ageDays) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    Check(file != INVALID_HANDLE_VALUE, "open latency fixture file");
    const std::string data(bytes, 'x'); DWORD written = 0;
    WriteFile(file, data.data(), DWORD(data.size()), &written, nullptr);
    FILETIME now{}; GetSystemTimeAsFileTime(&now);
    ULARGE_INTEGER at{}; at.LowPart = now.dwLowDateTime; at.HighPart = now.dwHighDateTime;
    at.QuadPart -= ULONGLONG(ageDays) * 24ull * 3600ull * 10000000ull;
    const FILETIME stamp{at.LowPart, at.HighPart};
    SetFileTime(file, &stamp, &stamp, &stamp);
    CloseHandle(file);
}
// Names, sizes and dates disagree, so every sort key gives a different order.
inline void MakeFixtureFolder(const std::filesystem::path& path) {
    std::filesystem::create_directories(path);
    File(path / L"beta.bin", 3000, 9); File(path / L"alpha.bin", 10, 1);
    File(path / L"gamma.dat", 700, 30); File(path / L"delta.txt", 50000, 4);
    std::filesystem::create_directory(path / L"zeta folder");
}
// Explorer's own report of a view's order.
inline void ExplorerOrder(IFolderView2* view, SortSpec& sort, ShellGroupSpec& grouping) {
    int count = 0;
    Check(SUCCEEDED(view->GetSortColumnCount(&count)) && count > 0, "Explorer sort column count");
    std::vector<SORTCOLUMN> columns(size_t(count), SORTCOLUMN{});
    Check(SUCCEEDED(view->GetSortColumns(columns.data(), count)), "Explorer sort columns");
    Check(SortFromColumns(columns, sort), "Explorer reported no sort key");
    grouping = ShellGroupSpec{};
    PROPERTYKEY key{}; BOOL ascending = TRUE;
    if (view->GetGroupBy(&key, &ascending) == S_OK && !IsEqualGUID(key.fmtid, GUID_NULL))
        grouping = ShellGroupSpec{key, ascending, true};
}
inline std::string Describe(const SortSpec& sort, const ShellGroupSpec& grouping) {
    char text[200];
    snprintf(text, sizeof(text), "sort=%08lX/%lu %s columns=%zu group=%d %08lX/%lu %s", sort.key.fmtid.Data1,
        sort.key.pid, sort.direction == SORT_DESCENDING ? "desc" : "asc", sort.secondary.size() + 1, grouping.enabled,
        grouping.key.fmtid.Data1, grouping.key.pid, grouping.ascending ? "asc" : "desc");
    return text;
}
// Explorer's identity of a child: its folder's own identity plus the child.
inline SharedPidl Child(ViewState& state, const std::wstring& name) {
    PIDLIST_ABSOLUTE parent = nullptr; PIDLIST_RELATIVE child = nullptr;
    std::wstring text = name;
    Check(SUCCEEDED(SHGetIDListFromObject(state.folder.Get(), &parent)) &&
        SUCCEEDED(state.folder->ParseDisplayName(nullptr, nullptr, text.data(), nullptr, &child, nullptr)),
        "open latency child identity");
    SharedPidl combined(ILCombine(parent, child), TaskMemDeleter{});
    CoTaskMemFree(parent); CoTaskMemFree(child);
    return combined;
}
inline int Row(ViewState& state, const std::wstring& name) {
    for (int i = 0; i < state.total; ++i) if (state.entries[size_t(i)].name == name) return i;
    Check(false, "open latency fixture row missing"); return -1;
}
inline std::vector<std::wstring> Names(const ViewState& state) {
    std::vector<std::wstring> names;
    for (int i = 0; i < state.total; ++i) names.push_back(state.entries[size_t(i)].name);
    return names;
}
// The browser's DefView is the native view the click targets, as in Explorer.
inline void BindNativeWindow(ProviderSelectionFixture::Browser& host) {
    ComPtr<IShellView> view;
    Check(SUCCEEDED(host.state.folderView.As(&view)) && SUCCEEDED(view->GetWindow(&host.state.nativeHwnd)) &&
        IsWindow(host.state.nativeHwnd), "Explorer view window");
}
// The production overlay's own continuations reach OverlayProc, as they do
// on the overlay window in Explorer.
inline void Pump(ProviderSelectionFixture::Browser& host) {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.hwnd == host.state.hwnd && (message.message == kMsgDirectoryReady ||
                message.message == kMsgPreparedSelection || message.message == kMsgFlushDirectoryChanges ||
                message.message == kMsgNativeCatalog))
            OverlayProc(host.state.hwnd, message.message, message.wParam, message.lParam);
        else { TranslateMessage(&message); DispatchMessageW(&message); }
    }
}
// Clicks `name` in `root` and observes the instant Explorer is asked for the
// default action. `forward`: Explorer's own view then performs it (a real
// ExplorerBrowser navigation); otherwise the request is only captured.
inline ComPtr<ProviderNavigationFixture::View> Click(ProviderSelectionFixture::Browser& host,
        const std::filesystem::path& root, int rows, const wchar_t* name, bool forward,
        std::function<void(ViewState&)> atInvoke, bool pump = true) {
    auto& state = host.state;
    host.Navigate(root.wstring(), rows);
    BindNativeWindow(host);
    ComPtr<ProviderNavigationFixture::View> view;
    view.Attach(new ProviderNavigationFixture::View(state.folderView.Get()));
    view->window = state.nativeHwnd;
    view->forward = forward;
    view->atInvoke = [&state, atInvoke] { if (atInvoke) atInvoke(state); };
    state.folderView = view;
    host.sink->navigationComplete = false;
    Open(state, Row(state, name));
    // The mod's own completion: the selection lane and any early listing.
    if (pump) Check(Eventually([&] { Pump(host); return !state.pendingNativeSelection && !state.earlyOpen; }, 30000),
        "the click did not complete");
    return view;
}
}

static void TestSortForecast(const std::wstring& fixture) {
    using namespace OpenLatency;
    const auto root = std::filesystem::path(fixture) / L"sort-forecast";
    for (const auto* name : {L"saved", L"plain", L"typed", L"broken", L"learned"}) MakeFixtureFolder(root / name);
    {
        StyleFixture::DoubleClickPin pin;
        ProviderSelectionFixture::Browser host; // Loads no saved state: Explorer's own defaults.
        host.Navigate(root.wstring(), 5);
        PIDLIST_ABSOLUTE rawRoot = nullptr;
        Check(SUCCEEDED(SHGetIDListFromObject(host.state.folder.Get(), &rawRoot)), "forecast root identity");
        const SharedPidl rootIdentity(rawRoot, TaskMemDeleter{});
        const auto saved = Child(host.state, L"saved"), plain = Child(host.state, L"plain"),
            typed = Child(host.state, L"typed"), broken = Child(host.state, L"broken"),
            learned = Child(host.state, L"learned");
        ViewStateFixture::Session bags;
        SortForecast::Release();
        SortSpec predicted, explorer; ShellGroupSpec predictedGroup, explorerGroup; GUID type{};
        const auto agree = [&](const char* what) {
            const bool same = SameSort(predicted, explorer) && SameShellGroup(predictedGroup, explorerGroup);
            if (!same) std::cout << "FORECAST " << what << " predicted " << Describe(predicted, predictedGroup)
                << " explorer " << Describe(explorer, explorerGroup) << std::endl;
            return same;
        };
        // Saved state, in the bytes Explorer wrote for a Downloads folder:
        // a 16-byte header, one column, System.DateModified, direction -1;
        // grouped (GroupView -1) by System.DateModified, descending (-1).
        constexpr const wchar_t* kDownloads = L"Shell\\{885A186E-A440-4ADA-812B-DB871B942259}";
        bags.Text(saved.get(), L"Shell", L"SniffedFolderType", L"Downloads");
        bags.Bytes(saved.get(), kDownloads, L"Sort", {0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0, 1,0,0,0,
            0x30,0xf1,0x25,0xb7, 0xef,0x47, 0x1a,0x10, 0xa5,0xf1,0x02,0x60,0x8c,0x9e,0xeb,0xac, 0x0e,0,0,0,
            0xff,0xff,0xff,0xff});
        bags.Number(saved.get(), kDownloads, L"GroupView", 0xFFFFFFFF);
        bags.Text(saved.get(), kDownloads, L"GroupByKey:FMTID", L"{B725F130-47EF-101A-A5F1-02608C9EEBAC}");
        bags.Number(saved.get(), kDownloads, L"GroupByKey:PID", 14);
        bags.Number(saved.get(), kDownloads, L"GroupByDirection", 0xFFFFFFFF);
        LARGE_INTEGER frequency{}, begin{}, end{}; QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&begin);
        const auto source = SortForecast::Predict(saved.get(), predicted, predictedGroup, type);
        QueryPerformanceCounter(&end);
        std::cout << "PROFILE: forecast (catalog cold) "
            << 1000.0 * double(end.QuadPart - begin.QuadPart) / double(frequency.QuadPart) << " ms\n";
        QueryPerformanceCounter(&begin);
        for (int i = 0; i < 100; ++i) SortForecast::Predict(saved.get(), predicted, predictedGroup, type);
        QueryPerformanceCounter(&end);
        std::cout << "PROFILE: forecast (warm) "
            << 10.0 * double(end.QuadPart - begin.QuadPart) / double(frequency.QuadPart) << " ms\n";
        Check(source == ViewState::SortSource::Saved &&
            SameProperty(predicted.key, PKEY_DateModified) && predicted.direction == SORT_DESCENDING &&
            predicted.secondary.empty() && predictedGroup.enabled &&
            SameProperty(predictedGroup.key, PKEY_DateModified) && !predictedGroup.ascending,
            "Explorer's saved Downloads state was not read as Date modified, newest first, grouped by date");
        // No saved state: the folder type's default, compared with the order
        // Explorer's own view gives the same folder.
        Check(SortForecast::Predict(plain.get(), predicted, predictedGroup, type) == ViewState::SortSource::TypeDefault,
            "a folder without state claimed saved state");
        host.NavigateIdentity(plain.get(), 5);
        ExplorerOrder(host.state.folderView.Get(), explorer, explorerGroup);
        Check(agree("plain"), "forecast differs from the default order Explorer gave the folder");
        // A recorded type without its own sort uses that type's registered view.
        bags.Text(typed.get(), L"Shell", L"SniffedFolderType", L"Documents");
        Check(SortForecast::Predict(typed.get(), predicted, predictedGroup, type) == ViewState::SortSource::TypeDefault &&
            IsEqualGUID(type, GUID{0x7d49d726,0x3c21,0x4f05,{0x99,0xaa,0xfd,0xc2,0xc9,0x47,0x46,0x56}}),
            "a recorded Documents folder type was not recognized");
        // Damaged saved state is not trusted; the type default stands in.
        bags.Bytes(broken.get(), L"Shell\\{5C4F28B5-F869-4E84-8E60-F11DB97C5CC7}", L"Sort", std::vector<BYTE>(23, 0xAB));
        Check(SortForecast::Predict(broken.get(), predicted, predictedGroup, type) == ViewState::SortSource::TypeDefault,
            "a damaged saved sort was used");
        // An order Explorer confirmed for the type becomes the expectation.
        SortSpec size; size.key = PKEY_Size; size.kind = SortKind::Size; size.explicitOrder = true;
        size.placement = g_folderPlacement.load();
        SortForecast::Learn(SortForecast::kGenericType, size, ShellGroupSpec{});
        Check(SortForecast::Predict(learned.get(), predicted, predictedGroup, type) == ViewState::SortSource::Learned &&
            SameSort(predicted, size) && !predictedGroup.enabled, "a confirmed type order was not reused");
        SortForecast::Release();
        host.NavigateIdentity(rootIdentity.get(), 5);
    }
    Check(ReleasePrivateFixture(root), "sort forecast fixture cleanup did not settle");
    std::cout << "PASS: Explorer's saved bytes decode to its order; type defaults match Explorer's own view; damaged state falls back; confirmed type orders are reused\n";
}

static void TestEarlyOpen(const std::wstring& fixture) {
    using namespace OpenLatency;
    const auto root = std::filesystem::path(fixture) / L"early-open";
    for (const auto* name : {L"first", L"second"}) MakeFixtureFolder(root / name);
    ProviderSelectionFixture::WriteZip(root / L"archive.zip", ProviderSelectionFixture::ZipBytes({{"inside/", ""}, {"inside/a.txt", "a"}}));
    constexpr int kRootRows = 3, kFolderRows = 5;
    {
    ModifierFixture::Session keyboard;
    ProviderSelectionFixture::Browser host(true);
    auto& state = host.state;
    FocusFixture::Session focus(host.frame, state.hwnd);
    // A local folder: its rows are listed and shown before Explorer is asked
    // to navigate; Explorer's navigation then lands on that folder with the
    // order the early rows already had.
    std::vector<std::wstring> early;
    SortSpec earlySort;
    bool shownEarly = false;
    auto view = Click(host, root, kRootRows, L"first", true, [&](ViewState& s) {
        shownEarly = s.optimisticStartedAt && s.folderPath == (root / L"first").wstring() && s.total == kFolderRows;
        if (!shownEarly) std::wcout << L"EARLY optimistic=" << (s.optimisticStartedAt != 0) << L" folder=" << s.folderPath
            << L" rows=" << s.total << L" candidate-native=" << IsWindow(s.nativeHwnd) << L" available="
            << NativeViewAvailable(s.nativeHwnd) << L" visible=" << IsWindowVisible(s.hwnd)
            << L" candidate=" << EarlyOpenCandidate(s, Row(s, L"first")) << L" owns=" << TabOwnsActiveView(s)
            << L" inScope=" << s.inScope << L" stateVisible=" << s.visible << std::endl;
        early = Names(s); earlySort = s.sort;
    });
    Check(view->activations == 1, "the click did not run Explorer's default action exactly once");
    Check(shownEarly, "Explorer was asked to navigate before the clicked folder's rows were shown");
    host.Bind(kFolderRows); // Explorer's navigation completed; the overlay binds its view.
    SortSpec explorer; ShellGroupSpec explorerGroup;
    ExplorerOrder(state.folderView.Get(), explorer, explorerGroup);
    Check(SameSort(earlySort, explorer), "early rows were not in the order Explorer's view chose");
    Check(early == Names(state), "rows moved when Explorer's view confirmed the folder");
    // New input while a cold folder is still listing hands Explorer the click.
    view = Click(host, root, kRootRows, L"second", true, {}, false);
    Check(Eventually([&] { host.Pump(); return !state.pendingNativeSelection; }, 30000), "selection lane stalled");
    if (state.earlyOpen) {
        Check(!view->activations, "a cold click did not wait for its rows");
        OverlayProc(state.hwnd, WM_KEYDOWN, VK_DOWN, 0);
        Check(view->activations == 1 && !state.earlyOpen, "new input did not release the waiting click");
    } else Check(view->activations == 1, "the click never reached Explorer");
    host.Bind(kFolderRows);
    // Archives and modified clicks keep Explorer's path: no early display.
    // Their default actions are captured, so no other window or app opens.
    bool archiveEarly = true;
    view = Click(host, root, kRootRows, L"archive.zip", false, [&](ViewState& s) { archiveEarly = s.optimisticStartedAt; });
    Check(view->activations == 1 && !archiveEarly, "an archive was shown before Explorer opened it");
    keyboard.keys[VK_CONTROL] = 0x80;
    bool modifiedEarly = true;
    view = Click(host, root, kRootRows, L"first", false, [&](ViewState& s) { modifiedEarly = s.optimisticStartedAt; });
    keyboard.keys[VK_CONTROL] = 0;
    Check(view->activations == 1 && !modifiedEarly, "a Ctrl+click was shown as an in-place navigation");
    }
    Check(ReleasePrivateFixture(root), "early open fixture cleanup did not settle");
    std::cout << "PASS: clicked local folders show their rows, in Explorer's order, before Explorer navigates; input releases a waiting click; archives and modified clicks keep Explorer's path\n";
}
