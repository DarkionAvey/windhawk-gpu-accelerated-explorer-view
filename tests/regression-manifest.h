// The single list of regressions. Each entry runs in its own process; see
// tests/README.md "Writing a regression" and regression-registry.h.
//
//   REGRESSION("kebab-name", PARALLEL, TestSomething(fixture))
//   REGRESSION("kebab-name", SERIAL(Regression::QuietCpu), TestBenchmark(fixture))
//   FOCUSED(...)  same, but only run on request (diagnostic probes).
//
// `fixture` is this process's private directory of file0.txt..file511.txt.
// PARALLEL is the expected declaration. SERIAL is accepted only when the test
// really uses a listed machine-wide resource; the harness verifies the claim.
#pragma once
#define PARALLEL 0u
#define SERIAL(resources) (static_cast<unsigned>(resources))
// A build can be split into REGRESSION_SHARDS executables compiled in
// parallel (run-regressions.ps1 does). Each entry belongs to one shard by its
// position; in the others its body is a discarded statement, so its test
// functions are never generated there. One build (the default) has them all.
#ifndef REGRESSION_SHARDS
#define REGRESSION_SHARDS 1
#define REGRESSION_SHARD 0
#endif
namespace Regression { constexpr bool InShard(unsigned index) { return index % REGRESSION_SHARDS == REGRESSION_SHARD; } }
#define REGRESSION_ENTRY(index, gate, name, concurrency, ...) {L"" name, concurrency, gate, \
    [](const std::wstring& fixture) { (void)fixture; if constexpr (Regression::InShard(index)) { __VA_ARGS__; } }, \
    nullptr, Regression::InShard(index)}
#define REGRESSION(name, concurrency, ...) REGRESSION_ENTRY(__COUNTER__, Regression::Gate::Release, name, concurrency, __VA_ARGS__)
// Focused entries are in every shard: release tests launch some of them as
// child processes of their own executable (private-desktop cores).
#define FOCUSED(name, concurrency, ...) REGRESSION_ENTRY(REGRESSION_SHARD, Regression::Gate::Focused, name, concurrency, __VA_ARGS__)

namespace RegressionManifest {
// Private offscreen frame for probes that draw into a caller-owned window.
template<class Body> void WithFrame(const wchar_t* title, int width, int height, Body body) {
    Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.ReleaseAndGetAddressOf()))),"probe fonts");
    HWND frame=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",title,
        WS_POPUP,-32000,-32000,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(frame!=nullptr,"probe frame");
    body(frame);
    DestroyWindow(frame); g_writeFactory.Reset();
}
inline void FilesystemScope() {
    // These are identities only; no real volume/share is accessed.
    Check(IsTargetPath(L"Q:\\") && IsTargetPath(L"q:/ordinary/folder") &&
          IsTargetPath(L"Q:\\Windows.old") && IsTargetPath(L"\\\\scope-fixture\\share\\folder") &&
          !IsTargetPath(L"Q:relative") && !IsTargetPath(L"relative\\folder") &&
          !IsTargetPath(L"shell:unsupported") && !IsTargetPath(L""),
          "all-folder filesystem scope rejected a drive/share or accepted a non-filesystem identity");
    Check(IsSupportedLocation(kThisPcLocation) && IsSupportedLocation(kRecycleBinLocation) &&
          !IsSupportedLocation(kUnsupportedShellLocation),"filesystem scope changed supported namespace fallbacks");
    std::cout<<"PASS: filesystem scope accepts drive/share identities and rejects relative/unsupported locations\n";
}
inline void LiveSort(const std::wstring& fixture) {
    HWND frame=CreateWindowExW(0,L"STATIC",L"hidden-live-sort-frame",0,
        0,0,640,480,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(frame!=nullptr,"live sort frame");
    TestLiveSorting(frame,fixture);
    DestroyWindow(frame);
}
inline void RowComposition() {
    WorkerComApartment apartment;
    Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))),"row compositor fonts");
    HWND frame=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,L"STATIC",L"private row fixture",
        WS_POPUP|WS_VISIBLE,-32000,-32000,800,480,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    Check(frame!=nullptr,"row compositor frame");
    TestRowComposition<ViewState>(frame); DestroyWindow(frame); g_writeFactory.Reset();
}
inline void MarqueeSelection(const std::wstring& fixture) {
    WNDCLASSW cls{}; cls.hInstance=GetModuleHandleW(nullptr); cls.lpfnWndProc=DefWindowProcW;
    cls.lpszClassName=L"CabinetWClass"; RegisterClassW(&cls);
    TestMarqueeSelection(fixture);
}
// Every schema option names a release test that asserts its effect.
void CheckOptionCoverage();
}

static const Regression::Test kRegressions[] = {
    // Foundation and option bindings.
    // First: it checks Windows' own bulk rename, so a stale Explorer stops the
    // run before anything else is spent on it.
    REGRESSION("native-multiple-rename", PARALLEL, TestNativeMultipleRename(fixture)),
    REGRESSION("filesystem-scope", PARALLEL, RegressionManifest::FilesystemScope()),
    REGRESSION("shell-property-sort-report", PARALLEL, TestShellPropertySortReport()),
    REGRESSION("render-quality", PARALLEL, TestRenderQuality()),
    REGRESSION("toggle-repaint", PARALLEL, TestToggleRepaint()),
    REGRESSION("pixel-snapping", PARALLEL, TestPixelSnapping()),
    REGRESSION("lifetime-races", PARALLEL, TestLifetimeRaces()),
    REGRESSION("dispatch-state-retirement", PARALLEL, TestDispatchStateRetirement()),
    REGRESSION("frame-hook-release", PARALLEL, TestFrameHookRelease()),
    REGRESSION("status-button-layout", PARALLEL, TestStatusButtonLayout()),
    REGRESSION("user-options", PARALLEL, TestUserOptions()),
    REGRESSION("option-coverage", PARALLEL, RegressionManifest::CheckOptionCoverage()),
    REGRESSION("theme-parser-xml", PARALLEL, TestThemeParserXml()),
    REGRESSION("theme-parser-values", PARALLEL, TestThemeParserValues()),
    REGRESSION("theme-parser-settings", PARALLEL, TestThemeParserSettings()),
    REGRESSION("theme-parser-recovery", PARALLEL, TestThemeParserRecovery()),
    REGRESSION("theme-column-header", PARALLEL, TestThemedColumnHeader()),
    REGRESSION("theme-group-heading", PARALLEL, TestThemedGroupHeading()),
    REGRESSION("theme-thumbnail", PARALLEL, TestThemedThumbnail()),
    REGRESSION("theme-drag-thumbnail", PARALLEL, TestThemedDragThumbnail()),
    REGRESSION("theme-highlight-base", PARALLEL,
        TestThemedHighlight(Theme::Highlight::Selected,true);
        TestThemedHighlight(Theme::Highlight::Hover,true);
        TestThemedHighlight(Theme::Highlight::SelectedHover,true)),
    REGRESSION("theme-selection", PARALLEL, TestThemedHighlight(Theme::Highlight::Selected)),
    REGRESSION("theme-hover", PARALLEL, TestThemedHighlight(Theme::Highlight::Hover)),
    REGRESSION("theme-selected-hover", PARALLEL, TestThemedHighlight(Theme::Highlight::SelectedHover)),
    REGRESSION("theme-tooltip", PARALLEL, TestThemedTooltip()),
    REGRESSION("theme-tooltip-antialiasing", PARALLEL, TestThemedTooltipAntialiasing()),
    REGRESSION("theme-scrollbar-thumb", PARALLEL, TestThemedScrollbar(true)),
    REGRESSION("theme-scrollbar-track", PARALLEL, TestThemedScrollbar(false)),
    REGRESSION("theme-checkbox-states", PARALLEL, TestThemeCheckboxStates()),
    REGRESSION("theme-checkbox-pixels", PARALLEL, TestThemedCheckboxPixels()),
    REGRESSION("theme-checkbox-checkmark-cache", PARALLEL, TestThemedCheckboxCheckmarkCache()),
    REGRESSION("theme-group-badge", PARALLEL, TestThemedAccentSurface(true)),
    REGRESSION("theme-swipe-indicator", PARALLEL, TestThemedAccentSurface(false)),
    REGRESSION("theme-swipe-composition", PARALLEL, TestThemedSwipeComposition()),
    REGRESSION("theme-marquee", PARALLEL, TestThemedMarquee()),
    REGRESSION("theme-branch-lines", PARALLEL, TestThemedBranchLines()),
    REGRESSION("theme-storage-heights", PARALLEL, TestThemedStorageHeights()),
    REGRESSION("theme-storage-scale", PARALLEL, TestThemeStorageScale()),
    REGRESSION("theme-storage-fill", PARALLEL, TestThemedStoragePaint(true)),
    REGRESSION("theme-storage-track", PARALLEL, TestThemedStoragePaint(false)),
    REGRESSION("option-effects-list", PARALLEL, OptionEffects::TestListLayouts(fixture)),
    REGRESSION("native-grid-caption-font", PARALLEL, OptionEffects::TestNativeGridCaptionFont(fixture)),
    REGRESSION("native-grid-column-count", PARALLEL, OptionEffects::TestNativeGridColumns(fixture)),
    REGRESSION("option-effects-grid", PARALLEL, OptionEffects::TestGridLayouts(fixture)),
    REGRESSION("option-effects-zoom", PARALLEL, OptionEffects::TestZoomInputs(fixture)),
    REGRESSION("dpi-scaled-geometry", PARALLEL, OptionEffects::TestDpiScaledGeometry(fixture)),
    REGRESSION("option-effects-appearance", PARALLEL, OptionEffects::TestAppearance(fixture)),
    REGRESSION("option-live-sweep-details", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_DETAILS,16}},L"details",false)),
    REGRESSION("option-live-sweep-details-startup-1", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_DETAILS,16}},L"details",true,true,0,3)),
    REGRESSION("option-live-sweep-details-startup-2", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_DETAILS,16}},L"details",true,true,1,3)),
    REGRESSION("option-live-sweep-details-startup-3", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_DETAILS,16}},L"details",true,true,2,3)),
    REGRESSION("option-live-sweep-list", PARALLEL, OptionEffects::TestLiveSweep(fixture,{{FVM_LIST,16}},L"list",false)),
    // One view mode per entry, and the live sweep apart from the startup sweep
    // (as Details), keeps each well inside the fixed limit under a full -Jobs run.
    REGRESSION("option-live-sweep-small-icons", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_SMALLICON,16}},L"small-icons",false)),
    REGRESSION("option-live-sweep-small-icons-startup-1", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_SMALLICON,16}},L"small-icons",true,true,0,3)),
    REGRESSION("option-live-sweep-small-icons-startup-2", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_SMALLICON,16}},L"small-icons",true,true,1,3)),
    REGRESSION("option-live-sweep-small-icons-startup-3", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_SMALLICON,16}},L"small-icons",true,true,2,3)),
    REGRESSION("option-live-sweep-medium-icons", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,48}},L"medium-icons",false)),
    REGRESSION("option-live-sweep-medium-icons-startup-1", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,48}},L"medium-icons",true,true,0,3)),
    REGRESSION("option-live-sweep-medium-icons-startup-2", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,48}},L"medium-icons",true,true,1,3)),
    REGRESSION("option-live-sweep-medium-icons-startup-3", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,48}},L"medium-icons",true,true,2,3)),
    REGRESSION("option-live-sweep-large-icons", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,96}},L"large-icons",false)),
    REGRESSION("option-live-sweep-large-icons-startup-1", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,96}},L"large-icons",true,true,0,3)),
    REGRESSION("option-live-sweep-large-icons-startup-2", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,96}},L"large-icons",true,true,1,3)),
    REGRESSION("option-live-sweep-large-icons-startup-3", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_ICON,96}},L"large-icons",true,true,2,3)),
    REGRESSION("option-live-sweep-tiles", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_TILE,48}},L"tiles",false)),
    REGRESSION("option-live-sweep-tiles-startup-1", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_TILE,48}},L"tiles",true,true,0,3)),
    REGRESSION("option-live-sweep-tiles-startup-2", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_TILE,48}},L"tiles",true,true,1,3)),
    REGRESSION("option-live-sweep-tiles-startup-3", PARALLEL,
        OptionEffects::TestLiveSweep(fixture,{{FVM_TILE,48}},L"tiles",true,true,2,3)),
    // Touch, gestures and drag.
    REGRESSION("touch-input", PARALLEL, TestTouchInput(fixture)),
    REGRESSION("touch-smoothing", PARALLEL, TestTouchSmoothing()),
    REGRESSION("single-click-hover", PARALLEL, TestSingleClickHover()),
    REGRESSION("drag-preview", PARALLEL, TestDragPreview(fixture)),
    REGRESSION("edge-autoscroll-zones", PARALLEL, TestEdgeAutoscrollZones(fixture)),
    REGRESSION("edge-autoscroll-rate", PARALLEL, TestEdgeAutoscrollRate(fixture)),
    REGRESSION("drag-pile-thumbnail-corners", PARALLEL, TestDragPileThumbnailCorners()),
    REGRESSION("drag-pile-count-badge", PARALLEL, TestDragPileCountBadge()),
    REGRESSION("drag-pile-symbol-smoothing", PARALLEL, TestDragPileSymbolSmoothing()),
    REGRESSION("overlay-stack-filter", PARALLEL, TestOverlayStackFilter()),
    REGRESSION("compositor-wait-errors", PARALLEL, TestCompositorWaitErrors()),
    REGRESSION("empty-frame-summary", PARALLEL, TestEmptyFrameSummary()),
    REGRESSION("drag-count-locale", PARALLEL, TestDragCountLocale()),
    REGRESSION("drag-preview-lifecycle", PARALLEL, TestDragPreviewLifecycle(fixture)),
    REGRESSION("additional-gestures", PARALLEL, TestAdditionalGestures(fixture)),
    REGRESSION("selection-checkboxes", PARALLEL, TestSelectionCheckboxes(fixture)),
    // Expandable folders in Details view (inline dirs).
    REGRESSION("inline-dirs-expand-collapse", PARALLEL, TestInlineDirsExpandCollapse(fixture)),
    REGRESSION("inline-dirs-grouped", PARALLEL, TestInlineDirsGrouped(fixture)),
    REGRESSION("inline-dirs-layout-switch", PARALLEL, TestInlineDirsLayoutSwitch(fixture)),
    REGRESSION("inline-dirs-access-denied", PARALLEL, TestInlineDirsAccessDenied(fixture)),
    REGRESSION("inline-dirs-leading-gap-96", PARALLEL, TestInlineDirsLeadingGap(fixture, 96)),
    REGRESSION("inline-dirs-leading-gap-144", PARALLEL, TestInlineDirsLeadingGap(fixture, 144)),
    REGRESSION("inline-dirs-keyboard", PARALLEL, TestInlineDirsKeyboard(fixture)),
    REGRESSION("details-metadata-middle-ellipsis", PARALLEL, TestDetailsMetadataMiddleEllipsis(fixture)),
    REGRESSION("inline-dirs-live-native-selection", PARALLEL, TestInlineDirsLiveNativeSelection(fixture)),
    REGRESSION("inline-dirs-live-shell-objects", PARALLEL, TestInlineDirsLiveShellObjects(fixture)),
    REGRESSION("inline-dirs-live-delete", SERIAL(Regression::RecycleBin), TestInlineDirsLiveDelete(fixture)),
    REGRESSION("inline-dirs-live-outside-changes", PARALLEL, TestInlineDirsLiveOutsideChanges(fixture)),
    REGRESSION("inline-dirs-live-drop", PARALLEL, TestInlineDirsLiveDrop(fixture)),
    REGRESSION("inline-dirs-live-return", PARALLEL, TestInlineDirsLiveReturn(fixture)),
    REGRESSION("inline-dirs-live-native-handoff", PARALLEL, TestInlineDirsLiveNativeHandoff(fixture)),
    REGRESSION("inline-dirs-live-guide-tip", PARALLEL, TestInlineDirsLiveGuideTip(fixture)),
    REGRESSION("inline-dirs-live-stress", PARALLEL, TestInlineDirsLiveStress(fixture)),
    REGRESSION("inline-dirs-live-rename", PARALLEL, TestInlineDirsLiveRename(fixture)),
    REGRESSION("inline-dirs-live-rename-sets", PARALLEL, TestInlineDirsLiveRenameSets(fixture)),
    REGRESSION("inline-dirs-live-rename-failure", PARALLEL, TestInlineDirsLiveRenameFailure(fixture)),
    REGRESSION("inline-dirs-live-rename-edited-removed", PARALLEL, TestInlineDirsLiveRenameEditedItemRemoved(fixture)),
    REGRESSION("inline-dirs-live-selection-objects", PARALLEL, TestInlineDirsLiveSelectionObjects(fixture)),
    REGRESSION("inline-dirs-live-menu-view-owner", PARALLEL, TestInlineDirsLiveMenuViewOwner(fixture)),
    REGRESSION("inline-dirs-live-selection-notice", PARALLEL, TestInlineDirsLiveSelectionNotice(fixture)),
    REGRESSION("inline-dirs-live-select-all-notice", PARALLEL, TestInlineDirsLiveSelectAllNotice(fixture)),
    REGRESSION("inline-dirs-live-delete-immediate", PARALLEL, TestInlineDirsLiveDeleteImmediate(fixture)),
    REGRESSION("inline-dirs-live-folder-refresh", PARALLEL, TestInlineDirsLiveFolderRefresh(fixture)),
    REGRESSION("inline-dirs-live-rename-bridge-target", PARALLEL, TestInlineDirsLiveRenameBridgeTarget(fixture)),
    REGRESSION("inline-dirs-live-parity-presentation", PARALLEL, TestInlineDirsLiveParityPresentation(fixture)),
    REGRESSION("inline-dirs-live-parity-keyboard", PARALLEL, TestInlineDirsLiveParityKeyboard(fixture)),
    REGRESSION("inline-dirs-live-parity-click-rename", PARALLEL, TestInlineDirsLiveParityClickRename(fixture)),
    REGRESSION("inline-dirs-live-clipboard-commands", SERIAL(Regression::Clipboard), TestInlineDirsLiveClipboardCommands(fixture)),
    REGRESSION("inline-dirs-live-parity-checkboxes", PARALLEL, TestInlineDirsLiveParityCheckboxes(fixture)),
    REGRESSION("inline-dirs-live-parity-item-tips", PARALLEL, TestInlineDirsLiveParityItemTips(fixture)),
    REGRESSION("inline-dirs-touch-type-search", PARALLEL, TestInlineDirsTouchAndTypeSearch(fixture)),
    REGRESSION("inline-dirs-live-parity-open", PARALLEL, TestInlineDirsLiveParityOpen(fixture)),
    REGRESSION("inline-dirs-live-parity-mouse", PARALLEL, TestInlineDirsLiveParityMouseSelection(fixture)),
    REGRESSION("inline-dirs-live-parity-marquee", PARALLEL, TestInlineDirsLiveParityMarquee(fixture)),
    REGRESSION("inline-dirs-live-parity-drag-out", PARALLEL, TestInlineDirsLiveParityDragOut(fixture)),
    REGRESSION("inline-dirs-live-parity-file-keys", PARALLEL, TestInlineDirsLiveParityFileKeys(fixture)),
    // Focused until Undo's invocation from the test host is understood (docs/1.1.21-inline-parity-gaps.md).
    FOCUSED("inline-dirs-live-parity-undo", PARALLEL, TestInlineDirsLiveParityUndo(fixture)),
    REGRESSION("inline-dirs-live-parity-properties", PARALLEL, TestInlineDirsLiveParityProperties(fixture)),
    FOCUSED("inline-dirs-live-parity-properties-core", PARALLEL, TestInlineDirsLiveParityPropertiesCore(fixture)),
    REGRESSION("inline-dirs-live-parity-middle-click", PARALLEL, TestInlineDirsLiveParityMiddleClick(fixture)),
    REGRESSION("inline-dirs-live-parity-touch", PARALLEL, TestInlineDirsLiveParityTouch(fixture)),
    REGRESSION("inline-dirs-live-parity-zoom", PARALLEL, TestInlineDirsLiveParityZoom(fixture)),
    REGRESSION("inline-dirs-live-provider-sort", PARALLEL, TestInlineDirsLiveProviderSort(fixture)),
    REGRESSION("inline-dirs-live-newest-first", PARALLEL, TestInlineDirsLiveNewestFirst(fixture)),
    REGRESSION("inline-dirs-live-cancel-sort", PARALLEL, TestInlineDirsLiveCancelSort(fixture)),
    REGRESSION("inline-dirs-live-size-record", PARALLEL, TestInlineDirsLiveSizeRecord(fixture)),
    REGRESSION("inline-dirs-live-sort-reveal", PARALLEL, TestInlineDirsLiveSortReveal(fixture)),
    REGRESSION("inline-dirs-live-arrow-seed", PARALLEL, TestInlineDirsLiveArrowSeed(fixture)),
    REGRESSION("inline-dirs-live-toggle-target", PARALLEL, TestInlineDirsLiveToggleTarget(fixture)),
    REGRESSION("inline-dirs-live-fresh-metadata", PARALLEL, TestInlineDirsLiveFreshMetadata(fixture)),
    REGRESSION("inline-dirs-live-no-duplicate-relist", PARALLEL, TestInlineDirsLiveNoDuplicateRelist(fixture)),
    REGRESSION("inline-dirs-live-unchanged-commit", PARALLEL, TestInlineDirsLiveUnchangedCommit(fixture)),
    REGRESSION("inline-dirs-live-caret-anchor", PARALLEL, TestInlineDirsLiveCaretAnchor(fixture)),
    REGRESSION("inline-dirs-live-sort-reveal-caret", PARALLEL, TestInlineDirsLiveSortRevealCaret(fixture)),
    REGRESSION("inline-dirs-live-reexpand-selection", PARALLEL, TestInlineDirsLiveReexpandSelection(fixture)),
    REGRESSION("inline-dirs-live-sort-timing", SERIAL(Regression::QuietCpu), TestInlineDirsLiveSortTiming(fixture)),
    REGRESSION("inline-dirs-grouped-heading-push", PARALLEL, TestInlineDirsGroupedHeadingPush(fixture)),
    REGRESSION("inline-dirs-stripe-motion", PARALLEL, TestInlineDirsStripeMotion(fixture,false)),
    REGRESSION("inline-dirs-stripe-motion-grouped", PARALLEL, TestInlineDirsStripeMotion(fixture,true)),
    REGRESSION("inline-dirs-live-header-sort-instant", PARALLEL, TestInlineDirsLiveHeaderSortInstant(fixture)),
    REGRESSION("inline-dirs-live-ns-archive", PARALLEL, TestInlineDirsLiveNamespaceArchive(fixture)),
    REGRESSION("inline-dirs-live-ns-same-item-twice", PARALLEL, TestInlineDirsLiveNamespaceSameItemTwice(fixture)),
    REGRESSION("inline-dirs-live-ns-drop-targets", PARALLEL, TestInlineDirsLiveNamespaceDropTargets(fixture)),
    REGRESSION("inline-dirs-live-ns-timing", SERIAL(Regression::QuietCpu), TestInlineDirsLiveNamespaceTiming(fixture)),
    // Styles, refresh, columns and native views.
    REGRESSION("resolved-styles", PARALLEL, TestResolvedStyles()),
    REGRESSION("style-events", PARALLEL, TestStyleEvents(fixture)),
    REGRESSION("windows-accent", PARALLEL, TestWindowsAccent()),
    REGRESSION("periodic-capacity-refresh", PARALLEL, TestPeriodicCapacityRefresh(fixture)),
    REGRESSION("tab-resume-refresh", PARALLEL, TestTabResumeRefresh(fixture)),
    REGRESSION("window-resume-refresh", PARALLEL, TestWindowResumeRefresh(fixture)),
    REGRESSION("unchanged-refresh-presentation", PARALLEL, TestUnchangedRefreshPresentation()),
    REGRESSION("clipping-preflight", PARALLEL, TestClippingPreflight()),
    REGRESSION("resize-auto-refit", PARALLEL, TestResizeAutoRefit()),
    REGRESSION("column-minimum-widths", PARALLEL, TestColumnMinimumWidths()),
    REGRESSION("office-lock-filtering", PARALLEL, TestOfficeLockFiltering(fixture)),
    REGRESSION("empty-snapshot-reconciliation", PARALLEL, TestEmptySnapshotReconciliation(fixture)),
    REGRESSION("namespace-item-mutations", PARALLEL, TestNamespaceItemMutations(fixture)),
    REGRESSION("native-suppression", PARALLEL, TestNativeSuppression()),
    REGRESSION("explorer-column-bridge", PARALLEL, TestExplorerColumnBridge(fixture)),
    REGRESSION("pane-resize-presentation-details", PARALLEL, TestPaneResizePresentation(fixture,false)),
    REGRESSION("pane-resize-presentation-grid", PARALLEL, TestPaneResizePresentation(fixture,true)),
    FOCUSED("vram-tabs-4k", PARALLEL, TestVramTabs4k(fixture)),
    // Workers, images and frame production.
    REGRESSION("publication-and-epochs", PARALLEL, TestPublicationAndEpochs()),
    REGRESSION("worker-apartment", PARALLEL, TestWorkerApartment()),
    REGRESSION("worker-startup-isolation", PARALLEL, TestWorkerStartupIsolation()),
    REGRESSION("thirty-independent-tabs", PARALLEL, TestThirtyIndependentTabs(fixture)),
    REGRESSION("cold-column-catalog", PARALLEL, TestColdColumnCatalog(fixture)),
    REGRESSION("deferred-column-capture", PARALLEL, TestDeferredColumnCapture(fixture)),
    REGRESSION("snapshot-selection-restoration", PARALLEL, TestSnapshotSelectionRestoration(fixture)),
    REGRESSION("executable-icons", PARALLEL, ProfileExecutableIcons()),
    REGRESSION("icon-queue-isolation", PARALLEL, TestIconQueueIsolation()),
    REGRESSION("adaptive-image-demand", PARALLEL, TestAdaptiveImageDemand()),
    REGRESSION("adaptive-image-pipeline", PARALLEL, TestAdaptiveImagePipeline()),
    REGRESSION("frame-budgets", PARALLEL, TestFrameBudgets()),
    REGRESSION("large-tile-backpressure", PARALLEL, TestLargeTileBackpressure()),
    REGRESSION("large-tile-sampling", PARALLEL, TestLargeTileSampling()),
    REGRESSION("dense-grid-drawing", PARALLEL, TestDenseGridDrawing()),
    REGRESSION("icon-alpha-quality", PARALLEL, TestIconAlphaQuality(fixture)),
    REGRESSION("native-icon-sizing", PARALLEL, TestNativeIconSizing(fixture)),
    REGRESSION("small-icon-artwork", PARALLEL, TestSmallIconArtwork(fixture)),
    REGRESSION("image-tiers-per-dpi", PARALLEL, TestImageTiersPerDpi()),
    REGRESSION("shell-overlays", PARALLEL, TestShellOverlays(fixture)),
    REGRESSION("pipeline-trace", PARALLEL, TestPipelineTrace()),
    REGRESSION("property-pool-isolation", PARALLEL, TestPropertyPoolIsolation(fixture)),
    REGRESSION("drive-space-refresh", PARALLEL, TestDriveSpaceRefresh(fixture)),
    REGRESSION("preview-and-layout", PARALLEL, TestPreviewAndLayout(fixture)),
    REGRESSION("preprocessing-benchmarks", SERIAL(Regression::QuietCpu), TestPreprocessingBenchmarks(fixture)),
    // Shell providers and navigation.
    REGRESSION("layout-watch-and-cache", PARALLEL, TestLayoutWatchAndCache(fixture)),
    REGRESSION("filesystem-mutation-delivery", PARALLEL, TestFilesystemMutationDelivery(fixture)),
    REGRESSION("shell-provider-contents", PARALLEL, TestShellProviderContents(fixture)),
    REGRESSION("provider-selection", PARALLEL, TestProviderSelection(fixture)),
    REGRESSION("initial-sorting", PARALLEL, TestInitialSorting(fixture)),
    REGRESSION("empty-sort-key", PARALLEL, TestEmptyShellSortKey(fixture)),
    REGRESSION("native-date-group-parity", PARALLEL, TestDateGroupParity(fixture)),
    REGRESSION("native-menu-interaction", PARALLEL, TestNativeMenuInteraction(L"filesystem")),
    REGRESSION("explorer-column-menu", PARALLEL, TestExplorerColumnMenu(fixture)),
    REGRESSION("native-menu-archive", PARALLEL, TestNativeMenuInteraction(L"archive")),
    REGRESSION("native-menu-delegated", PARALLEL, TestNativeMenuInteraction(L"delegated")),
    REGRESSION("com-view-mode-change", PARALLEL, TestComViewModeChange(fixture)),
    REGRESSION("view-events-roundtrip", PARALLEL, TestViewEventRoundTrip(fixture,false)),
    REGRESSION("view-events-this-pc-roundtrip", PARALLEL, TestViewEventRoundTrip(fixture,true)),
    REGRESSION("view-morph-96", PARALLEL, TestViewMorphGeometry(96)),
    REGRESSION("view-morph-text-anchors", PARALLEL, TestViewMorphTextAnchors()),
    REGRESSION("view-morph-144", PARALLEL, TestViewMorphGeometry(144)),
    REGRESSION("view-morph-scrollbars", PARALLEL, TestViewMorphScrollbars()),
    REGRESSION("view-morph-directory-diff", PARALLEL, TestViewMorphDirectoryDiff(fixture)),
    REGRESSION("touch-zoom-deep-grid", PARALLEL, TestDeepGridPinchMorph()),
    REGRESSION("touch-zoom-fractional-96", PARALLEL, TestFractionalTouchZoom(96)),
    REGRESSION("touch-zoom-fractional-144", PARALLEL, TestFractionalTouchZoom(144)),
    REGRESSION("sticky-group-collapse-anchor", PARALLEL, TestStickyGroupCollapseAnchor()),
    REGRESSION("cold-grouped-viewport-origin", PARALLEL, TestColdGroupedViewportOrigin(fixture)),
    REGRESSION("selection-ui-work", PARALLEL, TestSelectionUiWork(fixture)),
    REGRESSION("recycle-display-labels", PARALLEL, TestRecycleDisplayLabels(fixture)),
    REGRESSION("gallery-native-scope", PARALLEL, TestGalleryNativeScope(fixture)),
    REGRESSION("provider-navigation", PARALLEL, TestProviderNavigation(fixture)),
    REGRESSION("sort-forecast", PARALLEL, TestSortForecast(fixture)),
    REGRESSION("early-open", PARALLEL, TestEarlyOpen(fixture)),
    REGRESSION("open-latency-benchmark", PARALLEL, TestOpenLatencyBenchmark(fixture)),
    REGRESSION("paste-focus", PARALLEL, TestPasteFocus(fixture)),
    REGRESSION("shell-file-labels", PARALLEL, TestShellFileLabels(fixture)),
    REGRESSION("click-rename", PARALLEL, TestClickRename(fixture)),
    REGRESSION("rename-text-weight", PARALLEL, TestRenameTextWeight(fixture)),
    REGRESSION("rename-text-metrics", PARALLEL, TestRenameTextMetrics(fixture)),
    REGRESSION("created-item-rename", PARALLEL, TestCreatedItemRename(fixture)),
    REGRESSION("new-item-folder-rule", PARALLEL, TestNewItemFolderRule(fixture)),
    REGRESSION("new-item-folder-menu", PARALLEL, TestNewItemFolderMenu(fixture, false)),
    REGRESSION("new-item-folder-menu-nested", PARALLEL, TestNewItemFolderMenu(fixture, true)),
    REGRESSION("new-item-invoke-target", PARALLEL, TestNewItemInvokeTarget(fixture)),
    REGRESSION("new-item-edit-request", PARALLEL, TestNewItemEditRequest(fixture, false)),
    REGRESSION("new-item-edit-request-nested", PARALLEL, TestNewItemEditRequest(fixture, true)),
    REGRESSION("inline-dirs-live-rename-expanded", PARALLEL, TestInlineDirsLiveRenameExpanded(fixture)),
    REGRESSION("inline-dirs-live-rebuild-keeps-place", PARALLEL, TestInlineDirsLiveRebuildKeepsPlace(fixture)),
    REGRESSION("inline-dirs-live-expand-motion", PARALLEL, TestInlineDirsLiveExpandMotion(fixture, false)),
    REGRESSION("inline-dirs-live-expand-motion-grouped", PARALLEL, TestInlineDirsLiveExpandMotion(fixture, true)),
    REGRESSION("rename-edited-item-removed", PARALLEL, TestRenameEditedItemRemoved(fixture)),
    REGRESSION("rename-typing", PARALLEL, TestRenameTyping(fixture)),
    REGRESSION("rename-typing-nested", PARALLEL, TestRenameTyping(fixture, true)),
    REGRESSION("rename-editing-shortcuts", PARALLEL, TestRenameEditingShortcuts(fixture)),
    REGRESSION("rename-editing-shortcuts-nested", PARALLEL, TestRenameEditingShortcuts(fixture, true)),
    REGRESSION("rename-click-end", PARALLEL, TestRenameClickEnd(fixture)),
    REGRESSION("rename-click-end-nested", PARALLEL, TestRenameClickEnd(fixture, true)),
    REGRESSION("rename-vacated-surface", PARALLEL, TestRenameVacatedSurface(fixture)),
    REGRESSION("burst-row-continuity", PARALLEL, TestBurstRowContinuity(fixture)),
    REGRESSION("sort-details", PARALLEL, TestSortDetails(fixture)),
    REGRESSION("status-property", PARALLEL, TestStatusProperty(fixture)),
    REGRESSION("status-render", PARALLEL, RegressionManifest::WithFrame(L"private status frame",200,100,
        [](HWND frame) { TestStatusRender(frame); })),
    REGRESSION("shell-size-details", PARALLEL, TestShellSizeDetails(fixture)),
    REGRESSION("this-pc-drive-letter-sort", PARALLEL, TestThisPcDriveLetterSort(fixture)),
    REGRESSION("shell-column-sort", PARALLEL, TestShellColumnSort(fixture)),
    REGRESSION("shell-column-sort-archive", PARALLEL, TestShellColumnSort(fixture,true)),
    REGRESSION("shell-sort-check", PARALLEL, TestShellSortCheck(fixture)),
    REGRESSION("shell-size-truth", PARALLEL, TestShellSizeTruth(fixture)),
    REGRESSION("namespace-identity", PARALLEL, TestNamespaceIdentityStability(fixture)),
    REGRESSION("content-aside-labels", PARALLEL, TestContentAsideLabels(fixture)),
    REGRESSION("folder-scope-exact-lists", PARALLEL, TestFolderScopeExactLists(fixture)),
    REGRESSION("diagnostics-gate", PARALLEL, TestDiagnosticsGate(fixture)),
    REGRESSION("rename-failure-notice", PARALLEL, TestRenameFailureNotice(fixture)),
    REGRESSION("icon-invalidation-scope", PARALLEL, TestIconInvalidationScope(fixture)),
    REGRESSION("folder-size-use", PARALLEL, TestFolderSizeUse(fixture)),
    REGRESSION("folder-size-lanes", PARALLEL, TestFolderSizeLanes(fixture)),
    REGRESSION("in-place-replacement", PARALLEL, TestInPlaceReplacementInteraction(fixture)),
    REGRESSION("rename-ime-composition", PARALLEL, TestRenameImeComposition(fixture)),
    REGRESSION("new-menu-hook-target", PARALLEL, TestNewMenuHookTarget(fixture)),
    REGRESSION("contrast-cache-release", PARALLEL, TestContrastCacheRelease(fixture)),
    REGRESSION("rename-underlay-scale", PARALLEL, TestRenameUnderlayScale(fixture)),
    REGRESSION("native-rename-editor-discovery", PARALLEL, TestNativeRenameEditorDiscovery(fixture)),
    REGRESSION("search-highlight-cache", PARALLEL, TestSearchHighlightCache(fixture)),
    REGRESSION("rename-notice-template", PARALLEL, TestRenameNoticeTemplate(fixture)),
    REGRESSION("hook-unload-drain", PARALLEL, TestHookUnloadDrain(fixture)),
    REGRESSION("search-highlight", PARALLEL, TestSearchHighlight(fixture)),
    REGRESSION("tile-layout", PARALLEL, TestTileLayout(fixture)),
    REGRESSION("content-layout", PARALLEL, TestContentLayout(fixture)),
    REGRESSION("compact-rows", PARALLEL, TestCompactRows(fixture)),
    REGRESSION("sort-chevron-flip", PARALLEL, TestSortChevronFlip(fixture)),
    REGRESSION("thumbnail-shadow-shape", PARALLEL, TestThumbnailShadowShape(fixture)),
    REGRESSION("item-tip-typography", PARALLEL, TestItemTipTypographyAndShadow(false)),
    REGRESSION("item-tip-shadow", PARALLEL, TestItemTipTypographyAndShadow(true)),
    REGRESSION("item-tips", PARALLEL, TestItemTips(fixture)),
    REGRESSION("item-tip-relative-dates", PARALLEL, TestItemTipRelativeDates()),
    REGRESSION("cloud-item-tip", PARALLEL, TestCloudItemTip(fixture)),
    // Graphics and native view integration.
    REGRESSION("native-viewport-resize", PARALLEL, TestNativeViewportResize(fixture)),
    REGRESSION("real-native-viewport", SERIAL(Regression::RecycleBin), TestRealNativeViewport(fixture)),
    REGRESSION("native-return-routes", PARALLEL, TestNativeReturnRoutes(fixture)),
    REGRESSION("native-return-unload", PARALLEL, TestNativeReturnUnload(fixture)),
    FOCUSED("native-return-routes-core", PARALLEL, TestNativeReturnRoutesCore(fixture)),
    FOCUSED("native-return-unload-core", PARALLEL, TestNativeReturnUnloadCore(fixture)),
    REGRESSION("type-search-input", PARALLEL, TestTypeSearchInput(fixture)),
    REGRESSION("private-fixture-release", PARALLEL, TestPrivateFixtureRelease(fixture)),
    REGRESSION("native-uia-batch", PARALLEL, TestNativeUiaBatch()),
    REGRESSION("real-native-uia-pressure", PARALLEL, TestRealNativeUiaPressure(fixture)),
    REGRESSION("item-drag-hit-zones", PARALLEL, TestItemDragHitZones(fixture)),
    REGRESSION("zebra-grouped-bounded", PARALLEL, TestZebraSnapshots(fixture,true,false,false)),
    REGRESSION("zebra-grouped-empty", PARALLEL, TestZebraSnapshots(fixture,true,true,false)),
    REGRESSION("zebra-ungrouped", PARALLEL, TestZebraSnapshots(fixture,false,false,false)),
    REGRESSION("zebra-ungrouped-empty", PARALLEL, TestZebraSnapshots(fixture,false,true,false)),
    REGRESSION("zebra-disabled", PARALLEL, TestZebraSnapshots(fixture,true,true,true)),
    REGRESSION("graphics-isolation", PARALLEL, TestGraphicsIsolation(fixture)),
    REGRESSION("graphics-resource-lifecycle", PARALLEL, TestGraphicsResourceLifecycle()),
    // Presentation, rename and timing.
    REGRESSION("keyboard-arrow-headers", PARALLEL, TestKeyboardArrowSelection(true)),
    REGRESSION("keyboard-arrow-hover-seed", PARALLEL, TestKeyboardArrowSelection(false)),
    REGRESSION("presentation-owners", PARALLEL, TestPresentationOwners()),
    REGRESSION("timing-readiness", PARALLEL, TestTimingReadiness(fixture)),
    REGRESSION("mirrored-window-coordinates", PARALLEL, TestMirroredWindowCoordinates(fixture)),
    REGRESSION("rename-sizing", PARALLEL, TestRenameSizing()),
    REGRESSION("rename-appearance-user32-96", PARALLEL, TestRenameAppearance(fixture, false, 96)),
    REGRESSION("rename-appearance-user32-144", PARALLEL, TestRenameAppearance(fixture, false, 144)),
    REGRESSION("rename-appearance-user32-192", PARALLEL, TestRenameAppearance(fixture, false, 192)),
    REGRESSION("rename-appearance-comctl32-96", PARALLEL, TestRenameAppearance(fixture, true, 96)),
    REGRESSION("rename-appearance-comctl32-144", PARALLEL, TestRenameAppearance(fixture, true, 144)),
    REGRESSION("rename-appearance-comctl32-192", PARALLEL, TestRenameAppearance(fixture, true, 192)),
    REGRESSION("rename-vertical-alignment", PARALLEL, TestRenameVerticalAlignment(fixture)),
    REGRESSION("rename-handoff", PARALLEL, TestRenameHandoff(fixture)),
    REGRESSION("editor-selection-ownership", PARALLEL, TestEditorSelectionOwnership(fixture)),
    REGRESSION("rename-reorder-readiness", PARALLEL, TestRenameReorderReadiness(fixture)),
    REGRESSION("unexpected-inputs", PARALLEL, TestUnexpectedInputs(fixture)),
    // Navigation, attachment and selection.
    REGRESSION("escape-clipboard", PARALLEL, TestEscapeClipboard()),
    REGRESSION("preview-input", PARALLEL, TestPreviewInput()),
    REGRESSION("native-startup-pipeline", PARALLEL, TestNativeStartupPipeline(fixture)),
    REGRESSION("cold-attach-wake", PARALLEL, TestColdAttachWake()),
    REGRESSION("cold-attach-first-paint", PARALLEL, TestColdAttachFirstPaint(fixture)),
    REGRESSION("cold-view-no-cross-thread-scan", PARALLEL, TestColdViewNoCrossThreadScan(fixture)),
    REGRESSION("cold-view-no-native-frame", PARALLEL, TestColdViewNoNativeFrame(fixture)),
    REGRESSION("cold-view-no-black-gap", PARALLEL, TestColdViewNoBlackGap(fixture)),
    REGRESSION("background-tab-startup", PARALLEL, TestBackgroundTabStartup(fixture)),
    REGRESSION("attached-lifecycle", PARALLEL, TestAttachedLifecycle(fixture)),
    REGRESSION("type-search-prefix", PARALLEL, TestTypeSearchPrefix()),
    REGRESSION("type-search-border", PARALLEL, TestTypeSearchBorder(fixture)),
    REGRESSION("ui-feedback-audit", PARALLEL, TestUiFeedbackAudit(fixture)),
    REGRESSION("marquee-selection", PARALLEL, RegressionManifest::MarqueeSelection(fixture)),

    // Diagnostic probes, run only with --test or -Tests.
    FOCUSED("animation-continuity", PARALLEL, RegressionManifest::WithFrame(L"private continuity frame",800,480,
        [&](HWND frame) { TestColumnViewTransition(frame); TestIconGrid(frame,fixture); })),
    FOCUSED("drive-bars", PARALLEL, RegressionManifest::WithFrame(L"private drive bar frame",1000,600,
        [](HWND frame) { TestInlineDriveBars(frame); })),
    FOCUSED("dense-rows", PARALLEL, TestDenseRowPublication()),
    FOCUSED("native-viewport-cost", SERIAL(Regression::QuietCpu), TestNativeViewportCost(fixture)),
    FOCUSED("inline-dirs-spike-write-no-history", PARALLEL, TestInlineDirsSpikeWriteNoHistory(fixture)),
    FOCUSED("inline-dirs-spike-latency", SERIAL(Regression::QuietCpu), TestInlineDirsSpikeLatency(fixture)),
    FOCUSED("live-sort", PARALLEL, RegressionManifest::LiveSort(fixture)),
    FOCUSED("row-composition", PARALLEL, RegressionManifest::RowComposition()),
    FOCUSED("selection-ui-mode", PARALLEL, TestSelectionUiModeReads()),
    FOCUSED("scrollbar-input", PARALLEL, TestScrollbarPressRouting()),
    FOCUSED("gpu-memory", PARALLEL, TestGraphicsMemoryProbe()),
    FOCUSED("trace-cpu", PARALLEL, TestIdleTraceCpu()),
    FOCUSED("profile-identity-probe", PARALLEL, TestProfileIdentityProbe()),
    // Visible windows and real foreground on the user's desktop.
    FOCUSED("swipe-compositor", SERIAL(Regression::InputDesktop), TestSwipeCompositor()),
};

// Historical focused flags map to manifest entries.
struct RegressionAlias { const wchar_t* flag; std::vector<const wchar_t*> tests; };
static const RegressionAlias kRegressionAliases[] = {
    {L"--shell-size", {L"shell-size-details"}}, {L"--item-tips", {L"item-tips"}},
    {L"--icon-sizing", {L"native-icon-sizing"}}, {L"--icon-alpha", {L"icon-alpha-quality"}},
    {L"--animation-continuity", {L"animation-continuity"}}, {L"--drive-bars", {L"drive-bars"}},
    {L"--dense-rows", {L"dense-rows"}}, {L"--dense-grid", {L"dense-grid-drawing"}},
    {L"--large-tiles", {L"large-tile-backpressure", L"large-tile-sampling"}},
    {L"--adaptive-images", {L"adaptive-image-demand", L"adaptive-image-pipeline"}},
    {L"--unexpected-inputs", {L"unexpected-inputs"}},
    {L"--shell-property-sort-report", {L"shell-property-sort-report", L"filesystem-mutation-delivery"}},
    {L"--render-quality", {L"render-quality", L"toggle-repaint", L"pixel-snapping"}},
    {L"--pipeline-trace", {L"pipeline-trace"}},
    {L"--frame-report", {L"frame-hook-release", L"dispatch-state-retirement", L"rename-handoff"}},
    {L"--lifetime", {L"lifetime-races", L"dispatch-state-retirement", L"frame-hook-release"}},
    {L"--namespace-mutations", {L"namespace-item-mutations", L"native-startup-pipeline"}},
    {L"--office-locks", {L"office-lock-filtering"}}, {L"--empty-snapshot", {L"empty-snapshot-reconciliation"}},
    {L"--status-buttons", {L"status-button-layout"}}, {L"--drive-refresh", {L"drive-space-refresh"}},
    {L"--smart-refresh", {L"tab-resume-refresh", L"window-resume-refresh", L"unchanged-refresh-presentation",
        L"sort-details", L"drive-space-refresh"}},
    {L"--column-minimum", {L"column-minimum-widths"}}, {L"--column-bridge", {L"explorer-column-bridge"}},
    {L"--options", {L"user-options", L"clipping-preflight", L"resize-auto-refit", L"option-effects-list",
        L"option-effects-grid", L"option-effects-zoom", L"option-effects-appearance", L"option-coverage",
        L"option-live-sweep-details", L"option-live-sweep-details-startup-1", L"option-live-sweep-details-startup-2", L"option-live-sweep-details-startup-3", L"option-live-sweep-list", L"option-live-sweep-small-icons",
        L"option-live-sweep-small-icons-startup-1", L"option-live-sweep-small-icons-startup-2", L"option-live-sweep-small-icons-startup-3", L"option-live-sweep-medium-icons",
        L"option-live-sweep-medium-icons-startup-1", L"option-live-sweep-medium-icons-startup-2", L"option-live-sweep-medium-icons-startup-3", L"option-live-sweep-large-icons",
        L"option-live-sweep-large-icons-startup-1", L"option-live-sweep-large-icons-startup-2", L"option-live-sweep-large-icons-startup-3", L"option-live-sweep-tiles", L"option-live-sweep-tiles-startup-1", L"option-live-sweep-tiles-startup-2", L"option-live-sweep-tiles-startup-3"}},
    {L"--styles", {L"resolved-styles", L"style-events", L"periodic-capacity-refresh"}},
    {L"--live-sort", {L"live-sort"}}, {L"--selection-ui", {L"selection-ui-work"}},
    {L"--selection-ui-mode", {L"selection-ui-mode"}},
    {L"--selection-ui-navigation", {L"selection-ui-work", L"provider-navigation"}},
    {L"--selection", {L"marquee-selection"}}, {L"--rtl-windows", {L"mirrored-window-coordinates"}},
    {L"--gpu-memory", {L"gpu-memory"}}, {L"--gpu-lifecycle", {L"graphics-resource-lifecycle"}},
    {L"--trace-cpu", {L"trace-cpu"}}, {L"--native-uia", {L"native-uia-batch", L"real-native-uia-pressure"}},
    {L"--native-viewport", {L"real-native-viewport", L"native-uia-batch", L"real-native-uia-pressure"}},
    {L"--profile-identity-probe", {L"profile-identity-probe"}},
    {L"--native-context-menu", {L"native-menu-interaction", L"native-menu-archive", L"native-menu-delegated"}},
    {L"--preprocessing", {L"preprocessing-benchmarks"}}, {L"--initial-sort", {L"initial-sorting"}},
    {L"--provider-selection", {L"provider-selection"}}, {L"--provider-navigation", {L"provider-navigation"}},
    {L"--paste-focus", {L"paste-focus"}}, {L"--shell-provider", {L"shell-provider-contents"}},
    {L"--filesystem", {L"shell-provider-contents", L"filesystem-mutation-delivery", L"burst-row-continuity"}},
    {L"--timing", {L"timing-readiness"}}, {L"--presentation", {L"presentation-owners"}},
    {L"--row-composition", {L"row-composition"}},
    {L"--rename", {L"rename-sizing", L"rename-appearance-user32-96", L"rename-appearance-user32-144",
        L"rename-appearance-user32-192", L"rename-appearance-comctl32-96", L"rename-appearance-comctl32-144",
        L"rename-appearance-comctl32-192", L"rename-handoff", L"editor-selection-ownership",
        L"rename-reorder-readiness", L"rename-vertical-alignment"}},
    {L"--scrollbar-input", {L"scrollbar-input"}}, {L"--swipe-compositor", {L"swipe-compositor"}},
    {L"--touch", {L"touch-input"}}, {L"--additional-gestures", {L"additional-gestures"}},
    {L"--new-tabs", {L"background-tab-startup", L"cold-attach-wake"}},
    {L"--checkboxes", {L"selection-checkboxes"}},
    {L"--graphics", {L"graphics-isolation", L"timing-readiness"}},
    {L"--navigation", {L"attached-lifecycle", L"ui-feedback-audit"}},
};

namespace RegressionManifest {
void CheckOptionCoverage() {
    std::set<std::wstring> schema,covered;
    for(const auto& option:OptionCatalog::Schema()) schema.insert(option.key);
    for(const auto& entry:OptionEffects::kCoverage) {
        Check(covered.insert(entry.key).second,"option listed twice in OptionEffects::kCoverage");
        Check(schema.contains(entry.key),"OptionEffects::kCoverage names an option that is not in the settings schema");
        const auto test=std::find_if(std::begin(kRegressions),std::end(kRegressions),
            [&](const Regression::Test& candidate) {return !wcscmp(candidate.name,entry.test);});
        Check(test!=std::end(kRegressions) && test->gate==Regression::Gate::Release,
            "option coverage names a test that is not in the release gate");
    }
    for(const auto& key:schema) if(!covered.contains(key))
        throw std::runtime_error("option "+Regression::Narrow(key)+" has no effect test in OptionEffects::kCoverage");
    // Every option must also be sweepable: the live sweep derives its values.
    for(const auto& option:OptionCatalog::Schema()) Check(OptionEffects::ProbeValues(option).size()>=2,"option without probe values");
    std::cout<<"PASS: all "<<schema.size()<<" options have release effect coverage and live-sweep probe values\n";
}
}
