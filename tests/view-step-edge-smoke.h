// The view-step edge band (a pinch or Ctrl+wheel past the last view) scales
// the composition root with a transform made for that root. When the target
// is dropped and made again, the old transform goes with its root, and the
// new root gets its own transform at the band's current factor.
static void TestViewStepEdgeBandTarget(HWND frame) {
    ViewState state;
    state.hwnd = CreateWindowExW(0, L"STATIC", L"edge-band", WS_CHILD, 0, 0, 640, 480, frame,
        nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(state.hwnd != nullptr, "edge band fixture window");
    state.frameHwnd = state.activeTabHost = frame; state.nativeHwnd = state.hwnd;
    state.visible = state.inScope = state.detailsViewActive = state.loaded = true;
    UpdateRefreshRate(state);
    Check(EnsureTarget(state) && state.compositionRoot, "edge band GPU target");
    ApplyViewStepEdgeBand(state, 0.5f, nullptr);
    Check(state.viewStepEdgeBand && state.viewStepEdgeFactor < 1.f, "PRECONDITION: the edge band did not start");
    RenderViewStepEdgeBand(state);
    Check(state.viewStepEdgeScale && state.viewStepEdgeRoot == state.compositionRoot.Get() &&
        state.viewStepEdgeShown == state.viewStepEdgeFactor, "PRECONDITION: the edge band was not shown on the root");
    DropTarget(state);
    Check(!state.viewStepEdgeScale && !state.viewStepEdgeRoot && state.viewStepEdgeShown == 1.f,
        "the edge band's transform outlived its composition root");
    Check(state.viewStepEdgeBand, "dropping the target ended the band the user still holds");
    Check(EnsureTarget(state) && state.compositionRoot, "edge band GPU target made again");
    RenderViewStepEdgeBand(state);
    Check(state.viewStepEdgeScale && state.viewStepEdgeRoot == state.compositionRoot.Get() &&
        state.viewStepEdgeShown == state.viewStepEdgeFactor, "the new root did not get the band's current factor");
    ReleaseViewStepEdgeBand(state);
    UnregisterAnimationWindow(state.hwnd); DropTarget(state); DestroyWindow(state.hwnd);
    std::cout << "PASS: the edge band's transform goes with its root and a new root gets its own\n";
}

// A wheel pulse plays once on the root, out and back by itself: the shown
// factor stays at rest, and neither a later frame nor a new root replays it.
static void TestViewStepEdgePulseTarget(HWND frame) {
    ViewState state;
    state.hwnd = CreateWindowExW(0, L"STATIC", L"edge-pulse", WS_CHILD, 0, 0, 640, 480, frame,
        nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(state.hwnd != nullptr, "edge pulse fixture window");
    state.frameHwnd = state.activeTabHost = frame; state.nativeHwnd = state.hwnd;
    state.visible = state.inScope = state.detailsViewActive = state.loaded = true;
    UpdateRefreshRate(state);
    Check(EnsureTarget(state) && state.compositionRoot, "edge pulse GPU target");
    PulseViewStepEdgeBand(state, 1);
    Check(state.viewStepEdgePulse == 1 && state.viewStepEdgePulseFactor > 1.f && !state.viewStepEdgeBand,
        "PRECONDITION: the pulse was not published");
    RenderViewStepEdgeBand(state);
    if (!state.viewStepEdgeScale || state.viewStepEdgePulseShown != 1 || state.viewStepEdgeShown != 1.f)
        std::cout << "CASE transform=" << bool(state.viewStepEdgeScale) << " played=" << state.viewStepEdgePulseShown
            << " shown=" << state.viewStepEdgeShown << std::endl;
    Check(state.viewStepEdgeScale && state.viewStepEdgeRoot == state.compositionRoot.Get(),
        "the pulse made no transform on the root");
    Check(state.viewStepEdgePulseShown == 1, "the pulse was not played");
    Check(state.viewStepEdgeShown == 1.f, "the pulse did not end at rest");
    // A pulse its root never showed: the root goes away (a hidden tab), so the
    // momentary bounce is over and a later root does not play it late.
    PulseViewStepEdgeBand(state, -1);
    DropTarget(state);
    Check(state.viewStepEdgePulseShown == state.viewStepEdgePulse, "a pulse outlived the root it was for");
    UnregisterAnimationWindow(state.hwnd); DropTarget(state); DestroyWindow(state.hwnd);
    std::cout << "PASS: a wheel pulse plays once on its root\n";
}
