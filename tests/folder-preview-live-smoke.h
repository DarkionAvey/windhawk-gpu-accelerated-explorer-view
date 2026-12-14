// Folder previews in a live view where folder sizes are also shown (Tiles):
// a change inside a listed folder goes to the item queue (sizes), whose
// flush renews that folder's preview. A burst past the queue's bound forgets
// which rows changed; every folder's preview is then stale too, as for a
// burst of preview changes alone.
static void TestFolderPreviewItemOverflow(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"preview-item-overflow");
    InlineDirs::MakeFolder(root);
    constexpr int kFolders = int(kMaxCoalescedShellItems) + 4;
    std::vector<std::wstring> folders;
    for (int i = 0; i < kFolders; ++i) {
        wchar_t name[16]; swprintf_s(name, L"album%02d", i);
        folders.push_back(JoinPath(root, name));
        InlineDirs::MakeFolder(folders.back());
    }
    Live live(root, kFolders);
    auto& s = live.state;
    ApplyViewLayout(s, {FVM_TILE, 48}, false, true);
    FinishColumnTransition(s); StopRowTransition(s);
    live.Settle("the Tiles view did not settle"); // The folder's change watch is in place.
    Check(FolderSizesUsed(s) && MakeIconKeyContext(s).folderPreviews,
        "PRECONDITION: Tiles do not show both folder sizes and folder previews");
    // Each folder's preview as resolved artwork (what an extraction leaves).
    for (const auto& folder : folders) {
        auto& record = s.icons[FolderPreviewKey(folder)];
        record.resolved = true; record.needsRefresh = false; record.pending = false;
    }
    // A file made inside every folder; the Shell reports each creation.
    for (const auto& folder : folders) {
        const auto file = JoinPath(folder, L"new.txt");
        InlineDirs::MakeFile(file);
        // One report at a time (SHCNF_FLUSH): the Shell merges a burst of
        // reports into one folder refresh.
        SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW | SHCNF_FLUSH, file.c_str(), nullptr);
        live.Pump();
    }
    // The mod's own record of the burst (each report was received above):
    // past the bound of the item queue.
    Check(s.shellItemOverflow,
        "PRECONDITION: the changes inside the folders did not overflow the item queue");
    Check(!s.shellPreviewOverflow && s.shellPreviewFolders.empty(),
        "PRECONDITION: the changes went to the preview queue (folder sizes not shown)");
    FlushShellChangeHints(s, GetTickCount64() + kShellVisualCoalesceMs + 1);
    int current = 0;
    for (const auto& folder : folders) {
        const auto record = s.icons.find(FolderPreviewKey(folder));
        if (record != s.icons.end() && record->second.resolved && !record->second.needsRefresh) ++current;
    }
    if (current) std::cout << "CASE previews left current: " << current << " of " << kFolders << std::endl;
    Check(!current, "a burst of changes inside folders left their previews current");
    std::cout << "PASS: a burst of changes inside folders marks every folder preview stale, with folder sizes shown\n";
}

// A steady stream of item changes (the Shell's own reports, one at a time)
// does not postpone its batch: the batch is handled one coalescing window
// after its first hint, however many hints joined it since.
static void TestShellHintStreamFlushes(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"shell-hint-stream");
    InlineDirs::MakeFolder(root);
    const auto first = JoinPath(root, L"first.txt"), second = JoinPath(root, L"second.txt");
    InlineDirs::MakeFile(first); InlineDirs::MakeFile(second);
    Live live(root, 2);
    auto& s = live.state;
    live.Settle("the folder did not settle");
    FlushShellChangeHints(s, GetTickCount64() + kShellVisualCoalesceMs); // Nothing left from listing.
    // The overlay's idle timer flushes too: it is stopped, so the batch is
    // handled only by the call judged below, at the first hint's deadline.
    KillTimer(s.hwnd, kTimerId);
    // One report, delivered (SHCNF_FLUSH) and received here.
    const auto report = [&](const std::wstring& file) {
        const unsigned before = live.host.shellHints;
        SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW | SHCNF_FLUSH, file.c_str(), nullptr);
        Check(Eventually([&] { live.Pump(); return live.host.shellHints > before; }, 30000),
            "PRECONDITION: the Shell's item report never arrived");
    };
    report(first);
    Check(!s.shellUpdatedItems.empty(), "PRECONDITION: the item report was not queued");
    const ULONGLONG started = s.shellVisualChangeAt;
    // More changes keep arriving after the first one, until the clock has
    // moved on (the stream is still running when the batch is due).
    do report(second); while (GetTickCount64() == started);
    report(second);
    const auto queued = s.shellUpdatedItems.size();
    FlushShellChangeHints(s, started + kShellVisualCoalesceMs);
    if (!s.shellUpdatedItems.empty())
        std::cout << "CASE batch held: queued=" << queued << " deadline moved by "
            << (s.shellVisualChangeAt - started) << " ms" << std::endl;
    Check(s.shellUpdatedItems.empty(), "a stream of changes postponed its batch past the first hint's window");
    std::cout << "PASS: a stream of Shell item changes is handled one window after its first change\n";
}

// Two view steps in a row, before Explorer's notice of the first one reaches
// the view (two Ctrl+wheel detents handled back to back): each step starts
// from the view Explorer has now, so the view moves two places in Explorer's
// order (Details -> Tiles -> Content), not one.
static void TestViewStepsFromExplorerView(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"view-steps");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFile(JoinPath(root, L"a.txt"));
    Live live(root, 1);
    auto& s = live.state;
    live.Settle("the folder did not settle");
    ComPtr<IFolderView2> view = s.folderView;
    Check(view && SUCCEEDED(view->SetCurrentViewMode(FVM_DETAILS)), "PRECONDITION: Explorer's view did not take Details");
    live.Settle("the Details view did not settle");
    const auto shown = [&] { UINT mode = 0; int size = 0; view->GetViewModeAndIconSize(reinterpret_cast<FOLDERVIEWMODE*>(&mode), &size); return mode; };
    Check(shown() == FVM_DETAILS, "PRECONDITION: Explorer's view is not Details");
    // Away and back: the folder's cached view pins its mode, as Explorer's
    // own view is pinned once its first content is shown.
    const auto other = JoinPath(fixture, L"view-steps-other");
    InlineDirs::MakeFolder(other);
    live.host.Navigate(other, 0);
    live.Settle("the other folder did not settle");
    live.host.Navigate(root, 1);
    live.Settle("the folder did not settle on return");
    view = s.folderView;
    Check(view && shown() == FVM_DETAILS, "PRECONDITION: Explorer's view is not Details on return");
    StepViewMode(s, -1);
    const UINT first = shown();
    StepViewMode(s, -1);
    const UINT second = shown();
    if (first != FVM_TILE || second != FVM_CONTENT)
        std::cout << "CASE after one step=" << first << " after two=" << second
            << " (Tiles=" << FVM_TILE << " Content=" << FVM_CONTENT << ")" << std::endl;
    Check(first == FVM_TILE, "PRECONDITION: one step from Details did not go to Tiles");
    Check(second == FVM_CONTENT, "a second step started from the view before the first step");
    live.Settle("the stepped view did not settle");
    std::cout << "PASS: back-to-back view steps each start from Explorer's current view\n";
}

// "Zoom smoothly": a pinch that starts at the smallest size and goes further
// in bounces as at Content (the view scales down a little, the size stays),
// and turning the pinch out leaves the bounce before the size grows again.
// A pinch that only arrives at the smallest size stops there, no bounce.
static void TestZoomMinimumEdgeBand(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"zoom-minimum-band");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFile(JoinPath(root, L"a.txt"));
    struct Smooth { bool previous = g_zoomChangesView.exchange(false); ~Smooth() { g_zoomChangesView = previous; } } smooth;
    Live live(root, 1);
    auto& s = live.state;
    live.Settle("the folder did not settle");
    const double minimum = NativeIconGrid(s) ? 16. : 24.; // Explorer's Small icons / the smallest row.
    // A pinch from above that reaches the smallest size: it stops, no bounce.
    ApplyRowHeight(s, minimum + 8.);
    // Each pinch is one touchpad contact: DirectManipulation's own statuses
    // (1 = new contact, 0 = ready again) start and end it.
    ApplyManipulationStatus(s, 1);
    ApplyManipulationPinch(s, -1.f);
    Check(ZoomHeight96(s) == int(minimum), "PRECONDITION: the pinch did not reach the smallest size");
    const bool arrivedBounced = s.viewStepEdgeBand;
    ApplyManipulationStatus(s, 0);
    ApplyManipulationStatus(s, 1);
    // A new pinch from the smallest size, further in: it bounces.
    ApplyManipulationPinch(s, -.2f);
    const bool bounced = s.viewStepEdgeBand && s.viewStepEdgeFactor < 1.f && ZoomHeight96(s) == int(minimum);
    // Out again, past where it started: the bounce ends first, then the size grows.
    ApplyManipulationPinch(s, .5f);
    const bool released = !s.viewStepEdgeBand && ZoomHeight96(s) > int(minimum);
    ApplyManipulationStatus(s, 0);
    if (arrivedBounced || !bounced || !released)
        std::cout << "CASE arrived bounced=" << arrivedBounced << " bounced=" << bounced
            << " released=" << released << " height=" << ZoomHeight96(s) << std::endl;
    Check(!arrivedBounced, "a pinch that arrived at the smallest size bounced");
    Check(bounced, "a pinch from the smallest size further in did not bounce");
    Check(released, "pinching back out did not end the bounce and zoom out");
    std::cout << "PASS: pinching past the smallest zoom size bounces, as at Content\n";
}

// The same past the largest size (list rows stop at 96): a new pinch from it,
// further out, scales the view up a little; the size stays.
static void TestZoomMaximumEdgeBand(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"zoom-maximum-band");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFile(JoinPath(root, L"a.txt"));
    struct Smooth { bool previous = g_zoomChangesView.exchange(false); ~Smooth() { g_zoomChangesView = previous; } } smooth;
    Live live(root, 1);
    auto& s = live.state;
    live.Settle("the folder did not settle");
    ComPtr<IFolderView2> view = s.folderView;
    Check(view && SUCCEEDED(view->SetCurrentViewMode(FVM_DETAILS)), "PRECONDITION: Explorer's view did not take Details");
    live.Settle("the Details view did not settle");
    Check(!s.gridView, "PRECONDITION: Details is not a list layout");
    constexpr int maximum = 96; // The largest list row (96-DPI).
    ApplyRowHeight(s, maximum - 8.);
    ApplyManipulationStatus(s, 1);
    ApplyManipulationPinch(s, 1.f);
    Check(ZoomHeight96(s) == maximum, "PRECONDITION: the pinch did not reach the largest size");
    const bool arrivedBounced = s.viewStepEdgeBand;
    ApplyManipulationStatus(s, 0);
    ApplyManipulationStatus(s, 1);
    ApplyManipulationPinch(s, .2f);
    const bool bounced = s.viewStepEdgeBand && s.viewStepEdgeFactor > 1.f && ZoomHeight96(s) == maximum;
    ApplyManipulationPinch(s, -.5f);
    const bool released = !s.viewStepEdgeBand && ZoomHeight96(s) < maximum;
    ApplyManipulationStatus(s, 0);
    if (arrivedBounced || !bounced || !released)
        std::cout << "CASE arrived bounced=" << arrivedBounced << " bounced=" << bounced << " factor="
            << s.viewStepEdgeFactor << " released=" << released << " height=" << ZoomHeight96(s) << std::endl;
    Check(!arrivedBounced, "a pinch that arrived at the largest size bounced");
    Check(bounced, "a pinch from the largest size further out did not grow the view");
    Check(released, "pinching back in did not end the bounce and zoom in");
    std::cout << "PASS: pinching past the largest zoom size bounces outward\n";
}

// Ctrl+wheel, through the overlay's own wheel handler: the detent that arrives
// at a limit stops; the next one past it pulses (no held band, size kept).
static void TestZoomWheelEdgePulse(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"zoom-wheel-pulse");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFile(JoinPath(root, L"a.txt"));
    struct Smooth { bool previous = g_zoomChangesView.exchange(false); ~Smooth() { g_zoomChangesView = previous; } } smooth;
    Live live(root, 1);
    auto& s = live.state;
    live.Settle("the folder did not settle");
    ComPtr<IFolderView2> view = s.folderView;
    Check(view && SUCCEEDED(view->SetCurrentViewMode(FVM_DETAILS)), "PRECONDITION: Explorer's view did not take Details");
    live.Settle("the Details view did not settle");
    Check(!s.gridView, "PRECONDITION: Details is not a list layout");
    const auto wheel = [&](int notches) {
        OverlayProc(s.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(MK_CONTROL, WORD(short(notches * WHEEL_DELTA))), 0);
    };
    struct Case { int start, notch, limit; bool grows; };
    for (const Case c : {Case{26, -1, 24, false}, Case{94, 1, 96, true}}) {
        ApplyRowHeight(s, c.start);
        const uint32_t before = s.viewStepEdgePulse;
        wheel(c.notch);
        Check(ZoomHeight96(s) == c.limit, "PRECONDITION: the detent did not reach the limit");
        const bool arrivedPulsed = s.viewStepEdgePulse != before;
        wheel(c.notch);
        const bool pulsed = s.viewStepEdgePulse == before + 1 && !s.viewStepEdgeBand &&
            (c.grows ? s.viewStepEdgePulseFactor > 1.f : s.viewStepEdgePulseFactor < 1.f) && ZoomHeight96(s) == c.limit;
        if (arrivedPulsed || !pulsed)
            std::cout << "CASE limit=" << c.limit << " arrived pulsed=" << arrivedPulsed << " pulses="
                << s.viewStepEdgePulse - before << " factor=" << s.viewStepEdgePulseFactor
                << " height=" << ZoomHeight96(s) << std::endl;
        Check(!arrivedPulsed, "a wheel detent that arrived at a zoom limit bounced");
        Check(pulsed, "a wheel detent past a zoom limit did not bounce");
        // The rest of a flick: detents that arrive while the bounce runs (no
        // time passes here) keep it running; none starts it again.
        for (int i = 0; i < 4; ++i) wheel(c.notch);
        Check(s.viewStepEdgePulse == before + 1, "further wheel detents restarted the running bounce");
    }
    std::cout << "PASS: Ctrl+wheel past a zoom limit bounces by itself\n";
}

// "Change the view": Ctrl+wheel further in at Content bounces, as a pinch does.
static void TestViewStepWheelContentPulse(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"view-step-wheel-pulse");
    InlineDirs::MakeFolder(root);
    InlineDirs::MakeFile(JoinPath(root, L"a.txt"));
    struct Steps { bool previous = g_zoomChangesView.exchange(true); ~Steps() { g_zoomChangesView = previous; } } steps;
    Live live(root, 1);
    auto& s = live.state;
    live.Settle("the folder did not settle");
    ComPtr<IFolderView2> view = s.folderView;
    Check(view && SUCCEEDED(view->SetCurrentViewMode(FVM_CONTENT)), "PRECONDITION: Explorer's view did not take Content");
    live.Settle("the Content view did not settle");
    // The private browser has no DefView event sink: lay out Explorer's view
    // as the live fixture lays out Details when it opens.
    FolderViewMode observed;
    Check(ReadNativeViewMode(s, observed) && observed.mode == FVM_CONTENT, "PRECONDITION: Explorer's view is not Content");
    ApplyViewLayout(s, observed, false); s.cachedNativeMode = observed.mode;
    UpdateMetrics(s);
    if (s.cachedNativeMode != FVM_CONTENT || !ContentLayout(s))
        std::cout << "CASE cached=" << s.cachedNativeMode << " layout=" << s.layoutNativeMode
            << " grid=" << s.gridView << std::endl;
    Check(s.cachedNativeMode == FVM_CONTENT && ContentLayout(s), "PRECONDITION: the Content view is not drawn");
    const uint32_t before = s.viewStepEdgePulse;
    OverlayProc(s.hwnd, WM_MOUSEWHEEL, MAKEWPARAM(MK_CONTROL, WORD(short(-WHEEL_DELTA))), 0);
    UINT mode = 0; int size = 0;
    view->GetViewModeAndIconSize(reinterpret_cast<FOLDERVIEWMODE*>(&mode), &size);
    const bool pulsed = s.viewStepEdgePulse == before + 1 && s.viewStepEdgePulseFactor < 1.f;
    if (!pulsed || mode != FVM_CONTENT)
        std::cout << "CASE pulses=" << s.viewStepEdgePulse - before << " factor=" << s.viewStepEdgePulseFactor
            << " mode=" << mode << std::endl;
    Check(mode == FVM_CONTENT, "the detent past Content changed Explorer's view");
    Check(pulsed, "Ctrl+wheel further in at Content did not bounce");
    std::cout << "PASS: Ctrl+wheel past Content bounces\n";
}

// Audit #13: a change inside a folder while the view shows no folder
// previews (Details) still makes that folder's cached preview stale, so
// returning to Large icons shows its new content, not the old artwork.
static void TestFolderPreviewStaleAcrossModes(const std::wstring& fixture) {
    using namespace InlineLive;
    const auto root = JoinPath(fixture, L"preview-across-modes");
    InlineDirs::MakeFolder(root);
    const auto album = JoinPath(root, L"album");
    InlineDirs::MakeFolder(album);
    Live live(root, 1);
    auto& s = live.state;
    ApplyViewLayout(s, {FVM_ICON, 96}, false, true);
    FinishColumnTransition(s); StopRowTransition(s);
    live.Settle("Large icons did not settle");
    Check(MakeIconKeyContext(s).folderPreviews, "PRECONDITION: Large icons do not show folder previews");
    // The preview as resolved artwork (what an extraction leaves).
    auto& record = s.icons[FolderPreviewKey(album)];
    record.resolved = true; record.needsRefresh = false; record.pending = false;
    ApplyViewLayout(s, {FVM_DETAILS, 16}, false, true);
    FinishColumnTransition(s); StopRowTransition(s);
    live.Settle("Details did not settle");
    Check(!MakeIconKeyContext(s).folderPreviews, "PRECONDITION: Details show folder previews");
    Check(!FolderSizesUsed(s), "PRECONDITION: Details here show folder sizes");
    const auto file = JoinPath(album, L"new.txt");
    InlineDirs::MakeFile(file);
    const unsigned before = live.host.shellHints;
    SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW | SHCNF_FLUSH, file.c_str(), nullptr);
    Check(Eventually([&] { live.Pump(); return live.host.shellHints > before; }, 30000),
        "PRECONDITION: the Shell's report never arrived");
    FlushShellChangeHints(s, GetTickCount64() + kShellVisualCoalesceMs + 1);
    ApplyViewLayout(s, {FVM_ICON, 96}, false, true);
    FinishColumnTransition(s); StopRowTransition(s);
    const auto now = s.icons.find(FolderPreviewKey(album));
    const bool current = now != s.icons.end() && now->second.resolved && !now->second.needsRefresh;
    Check(!current, "a change inside a folder made in Details left its cached preview current");
    std::cout << "PASS: a change inside a folder in a view without previews still renews its preview\n";
}
