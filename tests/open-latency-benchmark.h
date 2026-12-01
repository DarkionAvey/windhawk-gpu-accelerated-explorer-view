// Click-to-folder benchmark against a real ExplorerBrowser. Compiles against
// any mod version (production entry points only), so the same entry measures
// the published source and a draft. It prints PROFILE lines and asserts only
// that every click arrived at its folder: timings are not pass/fail.
//   rows:     the click until the clicked folder's rows are in the GPU model
//             (painted on the next frame);
//   explorer: the click until Explorer's view has navigated there.
// Explorer's navigation is bound as AttachView does in Explorer (Bind), as
// soon as it completes. Offscreen component timings, not displayed frames.
static void TestOpenLatencyBenchmark(const std::wstring& fixture) {
    const auto root = std::filesystem::path(fixture) / L"open-latency-benchmark";
    constexpr int kFolders = 8, kFiles = 400;
    for (int i = 0; i < kFolders; ++i) {
        const auto folder = root / (L"folder-" + std::to_wstring(i));
        std::filesystem::create_directories(folder);
        for (int f = 0; f < kFiles; ++f) {
            HANDLE file = CreateFileW((folder / (L"item-" + std::to_wstring((f * 7919) % kFiles) + L".bin")).c_str(),
                GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            Check(file != INVALID_HANDLE_VALUE, "benchmark fixture file");
            CloseHandle(file);
        }
    }
    std::vector<double> coldRows, coldExplorer, warmRows, warmExplorer;
    {
        ProviderSelectionFixture::Browser host(true);
        auto& state = host.state;
        FocusFixture::Session focus(host.frame, state.hwnd);
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        const auto now = [] { LARGE_INTEGER at{}; QueryPerformanceCounter(&at); return at.QuadPart; };
        const auto pump = [&] {
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.hwnd == state.hwnd && (message.message == kMsgDirectoryReady ||
                        message.message == kMsgPreparedSelection || message.message == kMsgFlushDirectoryChanges ||
                        message.message == kMsgNativeCatalog))
                    OverlayProc(state.hwnd, message.message, message.wParam, message.lParam);
                else { TranslateMessage(&message); DispatchMessageW(&message); }
            }
        };
        const auto click = [&](int index, std::vector<double>& rowsMs, std::vector<double>& explorerMs) {
            host.Navigate(root.wstring(), kFolders);
            ComPtr<IShellView> view;
            Check(SUCCEEDED(state.folderView.As(&view)) && SUCCEEDED(view->GetWindow(&state.nativeHwnd)), "benchmark native view");
            const auto destination = (root / (L"folder-" + std::to_wstring(index))).wstring();
            int row = -1;
            for (int i = 0; i < state.total; ++i) if (state.entries[size_t(i)].path == destination) row = i;
            Check(row >= 0, "benchmark row");
            host.sink->navigationComplete = false;
            const auto start = now();
            LONGLONG rowsAt = 0, explorerAt = 0;
            Open(state, row);
            const bool arrived = Eventually([&] {
                pump();
                if (!rowsAt && state.folderPath == destination && state.total == kFiles) rowsAt = now();
                if (!explorerAt && host.sink->navigationComplete) {
                    explorerAt = now();
                    host.Bind(kFiles); // Explorer's view confirmed: bind it as AttachView does.
                    if (!rowsAt && state.folderPath == destination && state.total == kFiles) rowsAt = now();
                }
                return rowsAt && explorerAt;
            }, 30000);
            Check(arrived, "a benchmark click did not arrive at its folder");
            rowsMs.push_back(1000.0 * double(rowsAt - start) / double(frequency.QuadPart));
            explorerMs.push_back(1000.0 * double(explorerAt - start) / double(frequency.QuadPart));
        };
        for (int i = 0; i < kFolders; ++i) click(i, coldRows, coldExplorer);
        for (int i = 0; i < kFolders; ++i) click(i, warmRows, warmExplorer);
    }
    const auto median = [](std::vector<double> values) {
        std::sort(values.begin(), values.end());
        return values.size() % 2 ? values[values.size() / 2] : (values[values.size() / 2 - 1] + values[values.size() / 2]) / 2;
    };
    std::cout << std::fixed << std::setprecision(1)
        << "PROFILE: open-latency first-visit rows=" << median(coldRows) << " ms explorer=" << median(coldExplorer) << " ms\n"
        << "PROFILE: open-latency revisit rows=" << median(warmRows) << " ms explorer=" << median(warmExplorer) << " ms\n";
    for (size_t i = 0; i < coldRows.size(); ++i)
        std::cout << "SAMPLE: first-visit rows=" << coldRows[i] << " explorer=" << coldExplorer[i]
            << " revisit rows=" << warmRows[i] << " explorer=" << warmExplorer[i] << "\n";
    Check(ReleasePrivateFixture(root), "open latency benchmark cleanup did not settle");
    std::cout << "PASS: " << kFolders * 2 << " clicks arrived at their folders\n";
}
