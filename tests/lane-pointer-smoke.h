// While a navigation holds Explorer's thread, the presentation lane shows the
// hover under the pointer from the cursor (TrackLanePointer), and Explorer's
// thread continues from the lane's hover when it takes over. Runs on a private
// desktop: the lane's occlusion test reads real window Z order, which other
// processes' windows must not share. The cursor and buttons are this thread's
// PointerFixture, never the user's.
namespace LanePointerTest {
POINT RowCenter(ViewState& state, int row) {
    return POINT{LONG((ListStartX(state) + ListEndX(state)) * .5f),
        LONG(state.headerPx + DocumentRowTop(state, row) + DisplayRowHeight(state, row) * .5f)};
}
template<class Body> void OnPrivateDesktop(const wchar_t* label, Body body) {
    // SetThreadDesktop requires a thread without windows: use a fresh one.
    std::exception_ptr failure;
    std::thread([&] {
        try {
            const std::wstring name = std::wstring(L"gpu-overlay-") + label + L"-" + std::to_wstring(GetCurrentProcessId());
            HDESK desktop = CreateDesktopW(name.c_str(), nullptr, nullptr, 0, GENERIC_ALL, nullptr);
            Check(desktop && SetThreadDesktop(desktop), "private lane pointer desktop");
            {
                WorkerComApartment apartment;
                StyleFixture::Session style;
                TouchFixture::Session touch;
                ModifierFixture::Session modifiers;
                PointerFixture::Session pointer;
                PointerFixture::held = false;
                const bool animate = g_animateHover.exchange(true);
                Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                    reinterpret_cast<IUnknown**>(g_writeFactory.ReleaseAndGetAddressOf()))), "lane pointer fonts");
                struct Restore { bool animate; ~Restore() { g_animateHover = animate; g_writeFactory.Reset(); } } restore{animate};
                body();
            }
            CloseDesktop(desktop);
        } catch (...) { failure = std::current_exception(); }
    }).join();
    if (failure) std::rethrow_exception(failure);
}
}

// The lane follows the cursor over its own overlay with no message reaching
// it: rows, the scrollbar side, leaving, a window covering it, a held button
// (a press or drag the owner arbitrates) and a hover hidden by typing.
static void TestLanePointerFollowsCursor() {
    using namespace LanePointerTest;
    OnPrivateDesktop(L"lane-pointer", [] {
        PresentationFixture::Tab tab(L"lane pointer", 12);
        auto& lane = tab.state; lane.presentationOnly = true;
        GetClientRect(lane.hwnd, &lane.presentationClient); // The model's client, as the owner sends it.
        PresentationLane probe; probe.hwnd = lane.hwnd;
        const auto at = [&](int row) { PointerFixture::At(lane.hwnd, RowCenter(lane, row)); };
        at(1);
        Check(TrackLanePointer(lane, probe) && lane.hovered == 1, "the lane did not hover the row under the cursor");
        Check(!TrackLanePointer(lane, probe), "an unchanged cursor changed the lane's hover");
        at(4);
        Check(TrackLanePointer(lane, probe) && lane.hovered == 4 && lane.hoverToRow == 4.f && lane.hoverAnimationActive,
            "the lane's hover did not slide to the next row");
        // A held button: the owner's press or drag decides, the hover stays.
        PointerFixture::held = true; at(6);
        Check(!TrackLanePointer(lane, probe) && lane.hovered == 4, "the lane moved the hover during a press");
        PointerFixture::held = false;
        // A window over the overlay at the cursor hides it from the pointer.
        RECT overlay{}; GetWindowRect(lane.hwnd, &overlay);
        const HWND cover = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"STATIC", L"cover",
            WS_POPUP, overlay.left, overlay.top, overlay.right - overlay.left, overlay.bottom - overlay.top,
            nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        Check(cover != nullptr, "covering window");
        ShowWindow(cover, SW_SHOWNOACTIVATE);
        Check(TrackLanePointer(lane, probe) && lane.hovered == -1, "the lane hovered under a covering window");
        DestroyWindow(cover);
        Check(TrackLanePointer(lane, probe) && lane.hovered == 6, "the lane did not hover once uncovered");
        // Outside the overlay.
        PointerFixture::screen = POINT{overlay.right + 50, overlay.bottom + 50};
        Check(TrackLanePointer(lane, probe) && lane.hovered == -1, "the lane kept the hover outside its overlay");
        // Typing hid the hover with the cursor here: it stays hidden until it moves.
        at(2);
        { std::lock_guard lock(probe.mutex); probe.keyboardHoverAt = PointerFixture::screen; }
        Check(!TrackLanePointer(lane, probe) && lane.hovered == -1, "the lane showed a hover typing hid");
        at(3);
        Check(TrackLanePointer(lane, probe) && lane.hovered == 3, "the lane's hover did not return when the cursor moved");
        Check(!probe.keyboardHoverAt, "the lifted keyboard hide was kept");
    });
    std::cout << "PASS: the presentation lane follows the cursor over its overlay; covered, outside, a held button and a typing-hidden hover are respected\n";
}

// Explorer's thread takes the hover over from the lane: it continues the
// lane's row and slide, never its own from before the navigation (which slid
// the highlight back). It hands over on its first pointer message after the
// navigation settled, or at once when no pointer input waits for it.
static void TestLanePointerHandover() {
    using namespace LanePointerTest;
    OnPrivateDesktop(L"lane-handover", [] {
        using namespace TouchInputTest;
        PresentationFixture::Tab tab(L"lane handover owner", 12);
        PresentationFixture::Tab laneTab(L"lane handover lane", 12);
        auto& state = tab.state;
        auto& lane = laneTab.state; lane.presentationOnly = true;
        GetClientRect(lane.hwnd, &lane.presentationClient); // The model's client, as the owner sends it.
        FocusFixture::Session focus(tab.frame, state.hwnd);
        Install(state);
        // Held before it runs: the lane thread reads the real cursor, so this
        // test publishes the lane's hover itself from its fixture cursor.
        PresentationFixture::Hold hold(state.hwnd);
        tab.Start();
        auto& presenter = *state.presenter;
        PresentationLane probe; probe.hwnd = lane.hwnd;
        const auto move = [&](int row) {
            const POINT p = RowCenter(state, row);
            OverlayProc(state.hwnd, WM_MOUSEMOVE, 0, MAKELPARAM(p.x, p.y));
        };
        Check(TabOwnsActiveView(state), "PRECONDITION: the view takes pointer hover");
        for (const bool queueEmpty : {false, true}) {
            Regression::Scope scope(queueEmpty ? "handover with no pointer input waiting" : "handover on the next move");
            ApplyPointerHit(state, RowCenter(state, 0), false); // The owner's hover before the navigation.
            ClearPointerHit(lane, false);
            // The navigation starts (BeginOptimisticNavigation's mark) and holds the owner.
            state.laneTracking = true; state.optimisticStartedAt = GetTickCount64();
            PublishLanePointerTracking(state);
            Check(presenter.pointerTracking, "the navigation did not start the lane's tracking");
            PointerFixture::At(lane.hwnd, RowCenter(lane, 1)); TrackLanePointer(lane, probe);
            PointerFixture::At(lane.hwnd, RowCenter(lane, 4)); TrackLanePointer(lane, probe);
            Check(lane.hovered == 4 && lane.hoverAnimationActive, "PRECONDITION: the lane slides to row 4");
            PublishTrackedHover(lane, presenter);
            // Still navigating: a pointer message does not end the tracking.
            move(4);
            Check(presenter.pointerTracking && state.laneTracking, "a move during the navigation ended the lane's tracking");
            ApplyPointerHit(state, RowCenter(state, 0), false);
            state.optimisticStartedAt = 0; // The navigation settled.
            if (queueEmpty) QueuePresentationModel(state);
            else move(4);
            Check(!presenter.pointerTracking && !state.laneTracking, "the owner did not take the hover over");
            if (state.hovered != 4 || state.hoverFromRow != lane.hoverFromRow ||
                state.hoverStartedQpc.QuadPart != lane.hoverStartedQpc.QuadPart)
                std::cout << "HANDOVER owner row=" << state.hovered << " from=" << state.hoverFromRow << " started="
                    << state.hoverStartedQpc.QuadPart << " lane from=" << lane.hoverFromRow << " started="
                    << lane.hoverStartedQpc.QuadPart << std::endl;
            Check(state.hovered == 4 && state.hoverFromRow == lane.hoverFromRow &&
                state.hoverStartedQpc.QuadPart == lane.hoverStartedQpc.QuadPart,
                "the owner restarted the hover from its own row instead of continuing the lane's");
        }
        hold.Release();
        SetWindowLongPtrW(state.hwnd, GWLP_USERDATA, 0);
    });
    std::cout << "PASS: Explorer's thread continues the lane's hover when it catches up, on its next move or at once\n";
}
