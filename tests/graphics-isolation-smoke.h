// Two tabs' independent graphics devices, then the presentation tests that
// share their frame. Kept apart from background-regression.cpp so a sharded
// build parses these tests' headers only where this test is built.
#pragma once
static void TestGraphicsIsolation(const std::wstring& fixture) {
    WorkerComApartment apartment;
    TestScrollbarPressRouting();
    Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))), "DirectWrite setup");
    HWND frame = CreateWindowExW(0, L"STATIC", L"hidden-graphics-frame", 0,
        0, 0, 400, 400, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ViewState a, b;
    for (ViewState* state : {&a, &b}) {
        state->hwnd = CreateWindowExW(0, L"STATIC", L"hidden-gpu", WS_CHILD,
            0, 0, 400, 400, frame, nullptr, GetModuleHandleW(nullptr), nullptr);
        state->nativeHwnd = state->hwnd;
        state->frameHwnd = state->activeTabHost = frame;
        state->fontPx = 16;
        state->rowPx = 34;
    }
    LARGE_INTEGER profileFrequency{}, profileStart{}, profileFirst{}, profileSecond{};
    QueryPerformanceFrequency(&profileFrequency);
    QueryPerformanceCounter(&profileStart);
    const bool firstReady = EnsureTarget(a);
    QueryPerformanceCounter(&profileFirst);
    const bool secondReady = EnsureTarget(b);
    QueryPerformanceCounter(&profileSecond);
    std::cout << "PROFILE: GPU target setup first=" <<
        1000.0 * (profileFirst.QuadPart - profileStart.QuadPart) / profileFrequency.QuadPart <<
        " ms next-tab=" << 1000.0 * (profileSecond.QuadPart - profileFirst.QuadPart) /
        profileFrequency.QuadPart << " ms (standalone process)\n";
    if(!firstReady || !secondReady)
        std::cerr<<"GRAPHICS PRECONDITION first=0x"<<std::hex<<static_cast<unsigned>(a.graphicsFailure)
            <<" stage="<<a.graphicsFailureStage<<" second=0x"<<static_cast<unsigned>(b.graphicsFailure)
            <<" stage="<<b.graphicsFailureStage<<std::dec<<"\n";
    Check(firstReady && secondReady,"PRECONDITION: graphics suite requires two usable D3D/D2D/DComp targets");
    {
        Check(a.d3d.Get() != b.d3d.Get() && a.d2dDevice.Get() != b.d2dDevice.Get() &&
              a.composition.Get() != b.composition.Get(), "graphics devices shared between overlays");
        const auto deviceB = b.d3d.Get();
        a.textFormat.Reset();
        const auto targetA = a.target.Get();
        Check(EnsureTarget(a) && a.target.Get() == targetA, "font reset recreated GPU target");
        DropTarget(a);
        Check(b.d3d.Get() == deviceB && b.target && b.graphicsReady,
              "dropping one overlay affected another graphics device");
        Check(EnsureTarget(a) && a.d3d.Get() != b.d3d.Get(), "tab-local graphics recovery");
        ViewState failed;
        failed.hwnd=CreateWindowExW(0,L"STATIC",L"GPU init failure",WS_CHILD,
            0,0,400,400,frame,nullptr,GetModuleHandleW(nullptr),nullptr);
        Check(failed.hwnd!=nullptr,"GPU init failure window");
        failed.frameHwnd=frame; failed.nativeHwnd=failed.hwnd;
        AuditFixture::failComposition=true;
        const bool unexpected=EnsureTarget(failed);
        AuditFixture::failComposition=false;
        Check(!unexpected && !failed.d3d && !failed.dxgiDevice && !failed.dxgiFactory &&
            !failed.d2dFactory && !failed.d2dDevice && !failed.composition && !failed.target &&
            !failed.graphicsInitializing,"partial GPU initialization retained device resources after failure");
        Check(EnsureTarget(failed) && failed.graphicsReady && b.d3d.Get()==deviceB,
            "failed GPU initialization did not recover independently on retry");
        DropTarget(failed);
        DestroyWindow(failed.hwnd);
        a.loaded = true;
        QueueFeatureInitialization(a);
        Check(!a.featureInitializationQueued && a.featureInitializationStep == 0,
              "optional startup services ran before the first content submission");
        Check(Eventually([&] {
            Paint(a);
            return !a.presentPending;
        }), "nonblocking graphics submission retry");
        Check(!a.deferColumnProviders && a.graphicsReady,
              "column providers were not released after first content submission");
        Check(a.firstContentSubmittedAt && a.featureInitializationQueued &&
              a.featureInitializationStep == 0,
              "first submission did not queue optional services independently of painting");
        std::cout << "PASS: independent graphics devices, font-only refresh, and isolated target recovery\n";
        TestKeyboardPresentation(a);
        TestZoomPresentation(a, b);
        ProfileAnimatedText(a);
        TestTextRaster(a);
        TestResizePresentation(frame,fixture);
        TestResizeText(frame);
        TestAppearanceRefinements(frame, fixture);
        TestHighlightLayering(frame);
        TestZoomHeaderLayering(frame);
        TestItemOpacityTransitions(frame, fixture);
        TestColdTextDrawing(frame);
        TestColumnViewTransition(frame);
        TestColumnFitComposition(frame);
        TestInlineDriveBars(frame);
        TestRowComposition<ViewState>(frame);
        TestStickyGroupHeaders(frame);
        TestIconGrid(frame, fixture);
        TestLiveSorting(frame, fixture);
        TestRecycleIdentities(frame, fixture);
        TestColumnEntrance(frame);
        TestBatchedDeletion(a, fixture);
        TestIconUploadBatches();
        TestColdScrollDelivery();
        TestSampledPointer();
    }
    DropTarget(a);
    DropTarget(b);
    g_writeFactory.Reset();
    DestroyWindow(frame);
    // This fixture now also starts an actual presentation lane. Drain its
    // shared scheduler before subsequent fixtures exercise scheduler startup.
    ShutDownFrames(); g_frameStopping=false;
}
