// The view's paint announcement (DShellFolderViewEvents DISPID_VIEWPAINTDONE).
// Explorer's command bar leaves its start-up command set only on this event;
// the hidden native view never paints, so the mod announces it for the view.
// Real read-only ExplorerBrowser controls in this test process.
namespace ViewPaintDone {

// Counts the view's events as any listener of the view (the command bar's
// adapter is one) receives them.
class Listener final : public IDispatch {
    ULONG refs = 1;
public:
    unsigned painted = 0, other = 0;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_IDispatch && iid != DIID_DShellFolderViewEvents) return E_NOINTERFACE;
        *out = static_cast<IDispatch*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto n = --refs; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE GetTypeInfoCount(UINT* count) override { *count = 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetTypeInfo(UINT, LCID, ITypeInfo**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetIDsOfNames(REFIID, LPOLESTR*, UINT, LCID, DISPID*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE Invoke(DISPID id, REFIID, LCID, WORD, DISPPARAMS*, VARIANT*, EXCEPINFO*, UINT*) override {
        if (id == DISPID_VIEWPAINTDONE) ++painted; else ++other;
        return S_OK;
    }
};

// A listener connected to a view's own automation object, as the command bar's is.
struct Connection {
    ComPtr<IConnectionPoint> point;
    Listener* listener = new Listener;
    DWORD cookie = 0;
    explicit Connection(IUnknown* view) {
        ComPtr<IShellView> shell;
        ComPtr<IDispatch> automation;
        ComPtr<IConnectionPointContainer> points;
        Check(view && SUCCEEDED(view->QueryInterface(IID_PPV_ARGS(&shell))) &&
            SUCCEEDED(shell->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&automation))) && SUCCEEDED(automation.As(&points)) &&
            SUCCEEDED(points->FindConnectionPoint(DIID_DShellFolderViewEvents, &point)) &&
            SUCCEEDED(point->Advise(listener, &cookie)) && cookie, "connect a listener to the view's events");
    }
    ~Connection() { if (point && cookie) point->Unadvise(cookie); listener->Release(); }
};

// Explorer's own view announces its paint with this event. If Windows stops
// raising it (or gives it another number), the mod's announcement no longer
// matches what Explorer's listeners wait for: this test then fails.
class ViewEvents final : public IExplorerBrowserEvents {
    ULONG refs = 1;
public:
    std::unique_ptr<Connection> connection;
    HWND native = nullptr;
    bool complete = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
        *out = nullptr;
        if (iid != IID_IUnknown && iid != IID_IExplorerBrowserEvents) return E_NOINTERFACE;
        *out = static_cast<IExplorerBrowserEvents*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override { const auto n = --refs; if (!n) delete this; return n; }
    HRESULT STDMETHODCALLTYPE OnNavigationPending(PCIDLIST_ABSOLUTE) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE OnNavigationComplete(PCIDLIST_ABSOLUTE) override { complete = true; return S_OK; }
    HRESULT STDMETHODCALLTYPE OnNavigationFailed(PCIDLIST_ABSOLUTE) override { return S_OK; }
    // Before the view is shown, so its first paint is observed.
    HRESULT STDMETHODCALLTYPE OnViewCreated(IShellView* view) override {
        connection = std::make_unique<Connection>(view);
        view->GetWindow(&native);
        return S_OK;
    }
};

} // namespace ViewPaintDone

static void TestViewPaintDoneNative(const std::wstring& directory) {
    using namespace ViewPaintDone;
    const HWND frame = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"view paint fixture",
        WS_POPUP | WS_VISIBLE, -32000, -32000, 800, 600, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Check(frame != nullptr, "view paint fixture frame");
    ComPtr<IExplorerBrowser> browser;
    Check(SUCCEEDED(CoCreateInstance(CLSID_ExplorerBrowser, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&browser))),
        "real ExplorerBrowser");
    RECT bounds{0, 0, 800, 600}; FOLDERSETTINGS settings{FVM_DETAILS, FWF_NOBROWSERVIEWSTATE};
    Check(SUCCEEDED(browser->Initialize(frame, &bounds, &settings)), "view paint browser initialize");
    browser->SetOptions(EBO_NOBORDER | EBO_NOTRAVELLOG);
    auto* events = new ViewEvents;
    DWORD cookie = 0;
    Check(SUCCEEDED(browser->Advise(events, &cookie)), "view paint browser events");
    PIDLIST_ABSOLUTE raw = nullptr;
    Check(SUCCEEDED(SHParseDisplayName(directory.c_str(), nullptr, &raw, 0, nullptr)), "view paint folder");
    OwnedPidl folder(raw);
    Check(SUCCEEDED(browser->BrowseToIDList(folder.get(), SBSP_ABSOLUTE)), "view paint navigation");
    // Pump the view's own messages: the event is raised from its paint.
    const bool painted = Eventually([&] {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&message); DispatchMessageW(&message); }
        return events->complete && events->connection && events->connection->listener->painted > 0;
    }, 10000);
    std::cout << "VIEW PAINT native painted=" << (events->connection ? events->connection->listener->painted : 0)
        << " other-events=" << (events->connection ? events->connection->listener->other : 0) << std::endl;
    Check(painted, "Explorer's view no longer raises DISPID_VIEWPAINTDONE (211) when it paints");
    events->connection.reset();
    browser->Unadvise(cookie); browser->Destroy(); events->Release();
    browser.Reset();
    DestroyWindow(frame);
}

static void TestViewPaintDoneDelivered(const std::wstring& fixture) {
    using namespace ViewPaintDone;
    const auto root = std::filesystem::path(fixture);
    const auto inner = root / L"view-paint-inner";
    std::filesystem::create_directory(inner);
    for (int i = 0; i < 3; ++i) std::ofstream(inner / (L"inner" + std::to_wstring(i) + L".txt")) << "x";
    int rootCount = 0;
    for (const auto& entry : std::filesystem::directory_iterator(root)) { (void)entry; ++rootCount; }
    ProviderSelectionFixture::Browser host;
    // The overlay receives its own announcement message, as in Explorer.
    constexpr SUBCLASSPROC receiver = +[](HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR)->LRESULT {
        if (message == kMsgViewPaintDone) return OverlayProc(hwnd, message, wp, lp);
        return DefSubclassProc(hwnd, message, wp, lp);
    };
    Check(SetWindowSubclass(host.state.hwnd, receiver, 9, 0), "view paint receiver");
    const auto deliver = [&] {
        // As at the first frame of a new window: the mod's own connection to
        // the view's events is not made yet.
        host.state.selectionEventConnection.Reset();
        SendMessageW(host.state.hwnd, kMsgViewPaintDone, WPARAM(host.state.lifetimeToken), 0);
    };
    for (const auto& folder : {root, inner}) {
        host.Navigate(folder.wstring(), folder == root ? rootCount : 3);
        Connection bar(host.state.folderView.Get());
        deliver();
        Check(bar.listener->painted == 1, "the list did not announce the hidden view's paint to the view's listeners");
        // Once per view window: later frames of the same folder do not repeat it.
        deliver();
        Check(bar.listener->painted == 1, "the view's paint was announced again for the same view");
        Check(bar.listener->other == 0, "the paint announcement raised another view event");
    }
    // A stale announcement (another lifetime) is ignored.
    host.Navigate(root.wstring(), rootCount);
    Connection bar(host.state.folderView.Get());
    host.state.selectionEventConnection.Reset();
    SendMessageW(host.state.hwnd, kMsgViewPaintDone, WPARAM(host.state.lifetimeToken + 1), 0);
    Check(bar.listener->painted == 0, "a stale paint announcement reached the view's listeners");
    RemoveWindowSubclass(host.state.hwnd, receiver, 9);
}
