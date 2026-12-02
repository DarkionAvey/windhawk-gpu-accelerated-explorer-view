// Opening a folder from Home (or any cold view): Explorer builds a classic
// view and shows its file list before painting it, often while its own
// navigation holds the thread. Through the production paint/show hook and real
// window messages:
//  - no Shell call from inside that paint/show reaches Explorer's process-wide
//    ShellWindows registry (whose entries are other threads' objects: the
//    cross-thread wait behind an Explorer hang with Home content mods);
//  - the file list is collapsed as it is shown, so no native frame appears;
//  - the view's own host stays visible (no black) until the overlay's first
//    frame, and the overlay is shown exactly when that host is hidden.
namespace ColdViewSwitch {
// The tab's own browser, as Explorer's tab window hands it over (WM_USER+7):
// it answers for its window and active view only.
class Browser final : public IShellBrowser {
    LONG refs_ = 1;
public:
    HWND window = nullptr;
    ComPtr<IShellView> view;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_IOleWindow && iid != IID_IShellBrowser) return E_NOINTERFACE;
        *out = static_cast<IShellBrowser*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ULONG(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override { const LONG left = InterlockedDecrement(&refs_); if (!left) delete this; return ULONG(left); }
    HRESULT STDMETHODCALLTYPE GetWindow(HWND* out) override { *out = window; return S_OK; }
    HRESULT STDMETHODCALLTYPE QueryActiveShellView(IShellView** out) override {
        *out = view.Get(); if (*out) (*out)->AddRef(); return *out ? S_OK : E_FAIL;
    }
#define UNUSED_BROWSER(name, ...) HRESULT STDMETHODCALLTYPE name(__VA_ARGS__) override { return E_NOTIMPL; }
    UNUSED_BROWSER(ContextSensitiveHelp, BOOL)
    UNUSED_BROWSER(InsertMenusSB, HMENU, LPOLEMENUGROUPWIDTHS)
    UNUSED_BROWSER(SetMenuSB, HMENU, HOLEMENU, HWND)
    UNUSED_BROWSER(RemoveMenusSB, HMENU)
    UNUSED_BROWSER(SetStatusTextSB, LPCWSTR)
    UNUSED_BROWSER(EnableModelessSB, BOOL)
    UNUSED_BROWSER(TranslateAcceleratorSB, MSG*, WORD)
    UNUSED_BROWSER(BrowseObject, PCUIDLIST_RELATIVE, UINT)
    UNUSED_BROWSER(GetViewStateStream, DWORD, IStream**)
    UNUSED_BROWSER(GetControlWindow, UINT, HWND*)
    UNUSED_BROWSER(SendControlMsg, UINT, UINT, WPARAM, LPARAM, LRESULT*)
    UNUSED_BROWSER(OnViewWindowActive, IShellView*)
    UNUSED_BROWSER(SetToolbarItems, LPTBBUTTONSB, UINT, UINT)
#undef UNUSED_BROWSER
};
// The active view: the fixture folder view, plus IShellView for its window.
class ShellView final : public AttachmentFolderView, public IShellView {
public:
    HWND window = nullptr;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        if (iid == IID_IShellView || iid == IID_IOleWindow) { *out = static_cast<IShellView*>(this); AddRef(); return S_OK; }
        return AttachmentFolderView::QueryInterface(iid, out);
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return AttachmentFolderView::AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return AttachmentFolderView::Release(); }
    HRESULT STDMETHODCALLTYPE GetWindow(HWND* out) override { *out = window; return S_OK; }
#define UNUSED_VIEW(name, ...) HRESULT STDMETHODCALLTYPE name(__VA_ARGS__) override { return E_NOTIMPL; }
    UNUSED_VIEW(ContextSensitiveHelp, BOOL)
    UNUSED_VIEW(TranslateAccelerator, MSG*)
    UNUSED_VIEW(EnableModeless, BOOL)
    UNUSED_VIEW(UIActivate, UINT)
    UNUSED_VIEW(Refresh)
    UNUSED_VIEW(CreateViewWindow, IShellView*, LPCFOLDERSETTINGS, IShellBrowser*, RECT*, HWND*)
    UNUSED_VIEW(DestroyViewWindow)
    UNUSED_VIEW(GetCurrentInfo, LPFOLDERSETTINGS)
    UNUSED_VIEW(AddPropertySheetPages, DWORD, LPFNSVADDPROPSHEETPAGE, LPARAM)
    UNUSED_VIEW(SaveViewState)
    UNUSED_VIEW(SelectItem, PCUITEMID_CHILD, SVSIF)
    UNUSED_VIEW(GetItemObject, UINT, REFIID, void**)
#undef UNUSED_VIEW
};
inline thread_local Browser* tabBrowser = nullptr;
inline thread_local unsigned visibleListPaints = 0;
// The frame is the tab here (no tab band): it answers CWM_GETISHELLBROWSER.
inline LRESULT CALLBACK FrameProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_USER + 7) return reinterpret_cast<LRESULT>(static_cast<IShellBrowser*>(tabBrowser));
    return DefWindowProcW(hwnd, msg, wp, lp);
}
// A file list paints its items: counted whenever it paints at a real size.
inline LRESULT CALLBACK ListProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        RECT client{}; GetClientRect(hwnd, &client);
        if (IsWindowVisible(hwnd) && client.right > 0 && client.bottom > 0) ++visibleListPaints;
        PAINTSTRUCT paint{}; BeginPaint(hwnd, &paint); EndPaint(hwnd, &paint);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
struct Fixture {
    HWND frame = nullptr;
    HHOOK hook = nullptr;
    ComPtr<IShellFolder> folder;
    Fixture(const std::wstring& directory) {
        Check(SUCCEEDED(OleInitialize(nullptr)) && PrepareTextRuntime(), "cold view runtime");
        if (!g_writeFactory)
            Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))), "cold view fonts");
        if (!g_bootstrapAttachMessage)
            g_bootstrapAttachMessage = RegisterWindowMessageW(L"Windhawk.ExplorerGPUListOverlay.ColdAttach.v1");
        WNDCLASSW cls{}; cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpfnWndProc = FrameProc; cls.lpszClassName = L"CabinetWClass"; RegisterClassW(&cls);
        cls.lpfnWndProc = DefWindowProcW;
        for (const auto* name : {L"CtrlNotifySink", L"SHELLDLL_DefView"}) { cls.lpszClassName = name; RegisterClassW(&cls); }
        cls.lpfnWndProc = ListProc; cls.lpszClassName = L"DirectUIHWND"; RegisterClassW(&cls);
        cls.lpfnWndProc = OverlayProc; cls.lpszClassName = kOverlayClass; RegisterClassW(&cls);
        frame = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"CabinetWClass", L"cold view switch",
            WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, -32000, -32000, 640, 480, nullptr, nullptr, cls.hInstance, nullptr);
        Check(frame != nullptr, "cold view frame");
        ComPtr<IShellItem> item;
        Check(SUCCEEDED(SHCreateItemFromParsingName(directory.c_str(), nullptr, IID_PPV_ARGS(&item))) &&
            SUCCEEDED(item->BindToHandler(nullptr, BHID_SFObject, IID_PPV_ARGS(&folder))), "cold view folder");
        // The production hook, on this thread, as the cold-attach observer installs it.
        hook = SetWindowsHookExW(WH_CALLWNDPROC, ColdAttachPaintHook, nullptr, GetCurrentThreadId());
        Check(hook != nullptr, "cold view paint hook");
    }
    ~Fixture() {
        if (hook) UnhookWindowsHookEx(hook);
        tabBrowser = nullptr;
        if (IsWindow(frame)) DestroyWindow(frame);
        StopTabVisibilityObserver();
        folder.Reset();
        OleUninitialize();
    }
    // A view as Explorer creates it: host > SHELLDLL_DefView > list, the list
    // still hidden. Home has no list (its WinUI content lives in the view).
    struct View { HWND host = nullptr, view = nullptr, list = nullptr; };
    View Create(bool list) {
        View v;
        v.host = CreateWindowExW(0, L"CtrlNotifySink", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
            0, 0, 640, 480, frame, nullptr, GetModuleHandleW(nullptr), nullptr);
        v.view = CreateWindowExW(0, L"SHELLDLL_DefView", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN,
            0, 0, 640, 480, v.host, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (list) v.list = CreateWindowExW(0, L"DirectUIHWND", L"", WS_CHILD, 0, 0, 640, 480, v.view, nullptr,
            GetModuleHandleW(nullptr), nullptr);
        Check(v.host && v.view && (!list || v.list), "cold view hierarchy");
        return v;
    }
    void Pump() {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            // The queued cold wake would run the full discovery against the
            // real ShellWindows registry: never in a test (checked separately).
            if (message.message == g_bootstrapAttachMessage) continue;
            TranslateMessage(&message); DispatchMessageW(&message);
        }
    }
};
}

// 1. The hang: nothing inside the paint/show reaches ShellWindows.
static void TestColdViewNoCrossThreadScan(const std::wstring& directory) {
    using namespace ColdViewSwitch;
    Fixture fixture(directory);
    FocusFixture::Session focus(fixture.frame, nullptr);
    ShellWindowsFixture::requests = 0;
    // Home: its content paints in the view window; nothing is scanned there.
    auto home = fixture.Create(false);
    ::InvalidateRect(home.view, nullptr, FALSE); UpdateWindow(home.view);
    Check(!OverlayForTab(fixture.frame), "Home acquired an overlay inside its paint");
    ShowWindow(home.host, SW_HIDE);
    // A classic view whose tab cannot hand over its browser yet: the list's
    // show and first paint attempt nothing cross-thread and queue the scan.
    auto unresolved = fixture.Create(true);
    ShowWindow(unresolved.list, SW_SHOW);
    UpdateWindow(unresolved.list);
    MSG wake{};
    const bool queued = PeekMessageW(&wake, fixture.frame, g_bootstrapAttachMessage, g_bootstrapAttachMessage, PM_REMOVE);
    Check(ShellWindowsFixture::requests == 0,
        "the show/paint hook reached Explorer's ShellWindows registry (cross-thread calls inside a paint)");
    Check(queued && !OverlayForTab(fixture.frame), "an unresolved view did not queue its discovery after the paint");
    std::cout << "PASS: cold attach inside a list's show/paint uses only the tab's own browser; Home is not scanned; an unresolved view queues its discovery\n";
}

// 2. Native flash: the list is collapsed as Explorer shows it, before any paint.
static void TestColdViewNoNativeFrame(const std::wstring& directory) {
    using namespace ColdViewSwitch;
    Fixture fixture(directory);
    FocusFixture::Session focus(fixture.frame, nullptr);
    auto view = fixture.Create(true);
    ComPtr<ShellView> shellView; shellView.Attach(new ShellView);
    shellView->folder = fixture.folder;
    shellView->window = view.view;
    auto* browser = new Browser; browser->window = fixture.frame; browser->view = shellView;
    tabBrowser = browser;
    visibleListPaints = 0;
    ShellWindowsFixture::requests = 0;
    ShowWindow(view.list, SW_SHOW); // Explorer reveals the new view's list.
    auto* state = State(OverlayForTab(fixture.frame));
    Check(state && state->nativeHwnd == view.view, "the overlay did not attach as the file list was shown");
    Check(ZeroSizedNativeViewport(view.list, {0, 0, 640, 480}), "the file list kept its area after its show");
    fixture.Pump();
    Check(visibleListPaints == 0, "the native file list painted its items before the overlay");
    Check(ShellWindowsFixture::requests == 0, "the show-time attach reached ShellWindows");
    tabBrowser = nullptr; browser->Release();
    std::cout << "PASS: Explorer's list show attaches the overlay and collapses the list before any native paint\n";
}

// 3. Black: the view's own host stays visible until the overlay has a frame,
// and the overlay appears exactly when the host is hidden.
static void TestColdViewNoBlackGap(const std::wstring& directory) {
    using namespace ColdViewSwitch;
    Fixture fixture(directory);
    FocusFixture::Session focus(fixture.frame, nullptr);
    auto view = fixture.Create(true);
    ComPtr<ShellView> shellView; shellView.Attach(new ShellView);
    shellView->folder = fixture.folder;
    shellView->window = view.view;
    auto* browser = new Browser; browser->window = fixture.frame; browser->view = shellView;
    tabBrowser = browser;
    ShowWindow(view.list, SW_SHOW);
    auto* state = State(OverlayForTab(fixture.frame));
    Check(state, "cold view did not attach");
    const HWND host = FolderContentHost(view.view);
    Check(host && IsWindowVisible(host) && !PresentationVisible(*state),
        "before its first frame the overlay was shown or the view's host was hidden (black gap)");
    // The mod's own completion: its first frame reaches the surface.
    bool overlap = true;
    Check(Eventually([&] {
        fixture.Pump();
        // At every observation one of the two covers the view, never neither.
        overlap &= PresentationVisible(*state) || IsWindowVisible(host);
        return state->firstFramePresented;
    }, 30000), "the overlay never presented its first frame");
    Check(overlap, "the view area had neither the host nor the overlay visible");
    Check(PresentationVisible(*state) && !IsWindowVisible(host),
        "after its first frame the overlay was hidden or the native host stayed visible");
    tabBrowser = nullptr; browser->Release();
    std::cout << "PASS: the view's host covers the area until the overlay's first frame, then the overlay replaces it\n";
}
