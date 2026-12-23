// Asks the mod under test to draw items of a private folder with a theme, and
// reads back what Windows composes for the window. The test supplies settings
// (through the Windhawk settings host), files, and input (through the
// production dispatch hook and the native Shell view); nothing in the mod is
// set or called by hand. Frames come from Windows.Graphics.Capture, so every
// DirectComposition layer the mod presents is judged as the user sees it.
#pragma once
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
namespace ThemeRender {

// Not declared by every SDK flavor: the documented interop interfaces.
struct __declspec(uuid("3628E81B-3CAC-4C60-B7F4-23CE0E0C3356")) ICaptureItemInterop : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE CreateForWindow(HWND window, REFIID iid, void** result) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateForMonitor(HMONITOR monitor, REFIID iid, void** result) = 0;
};
struct __declspec(uuid("A9B3D012-3DF2-4EE3-B8D1-8695F457D3C1")) IDxgiInterfaceAccess : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetInterface(REFIID iid, void** result) = 0;
};
inline constexpr GUID kCaptureItemInterop{0x3628E81B, 0x3CAC, 0x4C60, {0xB7, 0xF4, 0x23, 0xCE, 0x0E, 0x0C, 0x33, 0x56}};
inline constexpr GUID kDxgiInterfaceAccess{0xA9B3D012, 0x3DF2, 0x4EE3, {0xB8, 0xD1, 0x86, 0x95, 0xF4, 0x57, 0xD3, 0xC1}};
extern "C" HRESULT WINAPI CreateDirect3D11DeviceFromDXGIDevice(IDXGIDevice* device, IInspectable** result);

struct Frame {
    UINT width = 0, height = 0;
    std::vector<DWORD> pixels; // 0xAARRGGBB, top-down.
    DWORD At(int x, int y) const {
        if (x < 0 || y < 0 || UINT(x) >= width || UINT(y) >= height) return 0;
        return pixels[size_t(y) * width + x];
    }
};

// One composed frame of `window`, as DWM shows it.
inline Frame Capture(HWND window) {
    namespace capture = winrt::Windows::Graphics::Capture;
    namespace direct3d = winrt::Windows::Graphics::DirectX::Direct3D11;
    Check(capture::GraphicsCaptureSession::IsSupported(), "PREREQUISITE: Windows.Graphics.Capture is unavailable");
    ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> context;
    Check(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)), "PREREQUISITE: capture Direct3D device");
    ComPtr<IDXGIDevice> dxgi; Check(SUCCEEDED(device.As(&dxgi)), "capture DXGI device");
    winrt::com_ptr<IInspectable> inspectable;
    Check(SUCCEEDED(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), inspectable.put())), "capture WinRT device");
    const auto winrtDevice = inspectable.as<direct3d::IDirect3DDevice>();
    static constexpr wchar_t itemClass[] = L"Windows.Graphics.Capture.GraphicsCaptureItem";
    HSTRING_HEADER header{}; HSTRING className = nullptr;
    ComPtr<ICaptureItemInterop> factory;
    Check(SUCCEEDED(WindowsCreateStringReference(itemClass, ARRAYSIZE(itemClass) - 1, &header, &className)) &&
        SUCCEEDED(RoGetActivationFactory(className, kCaptureItemInterop, reinterpret_cast<void**>(factory.GetAddressOf()))), "capture item factory");
    // IGraphicsCaptureItem's interface identifier.
    static constexpr GUID itemInterface{0x79C3F95B, 0x31F7, 0x4EC2, {0xA4, 0x64, 0x63, 0x2E, 0xF5, 0xD3, 0x07, 0x60}};
    capture::GraphicsCaptureItem item{nullptr};
    Check(SUCCEEDED(factory->CreateForWindow(window, itemInterface, winrt::put_abi(item))),
        "PREREQUISITE: the private frame window cannot be captured");
    const auto size = item.Size();
    Check(size.Width > 0 && size.Height > 0, "PREREQUISITE: the captured window has no composed area");
    auto pool = capture::Direct3D11CaptureFramePool::CreateFreeThreaded(winrtDevice,
        winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized, 1, size);
    HANDLE arrived = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    capture::Direct3D11CaptureFrame captured{nullptr};
    std::mutex lock;
    pool.FrameArrived([&](const capture::Direct3D11CaptureFramePool& sender, auto&&) {
        std::lock_guard guard(lock);
        if (!captured) { captured = sender.TryGetNextFrame(); SetEvent(arrived); }
    });
    auto session = pool.CreateCaptureSession(item);
    // The frame alone, without the mouse pointer or a highlight border on screen.
    try { session.IsCursorCaptureEnabled(false); } catch (const winrt::hresult_error&) {}
    try { session.IsBorderRequired(false); } catch (const winrt::hresult_error&) {}
    session.StartCapture();
    // DWM delivers the window's current composition as the first frame.
    const DWORD waited = WaitForSingleObject(arrived, 10000);
    session.Close(); pool.Close(); CloseHandle(arrived);
    Check(waited == WAIT_OBJECT_0 && captured, "PREREQUISITE: DWM delivered no frame of the private window");
    ComPtr<ID3D11Texture2D> texture;
    {
        ComPtr<IDxgiInterfaceAccess> access;
        Check(SUCCEEDED(static_cast<IUnknown*>(winrt::get_abi(captured.Surface()))->QueryInterface(
            kDxgiInterfaceAccess, reinterpret_cast<void**>(access.GetAddressOf()))), "captured frame surface");
        Check(SUCCEEDED(access->GetInterface(IID_PPV_ARGS(&texture))), "captured frame texture");
    }
    D3D11_TEXTURE2D_DESC desc{}; texture->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.MiscFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    Check(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)), "capture staging texture");
    context->CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    Check(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)), "capture readback");
    Frame frame; frame.width = desc.Width; frame.height = desc.Height;
    frame.pixels.resize(size_t(desc.Width) * desc.Height);
    for (UINT y = 0; y < desc.Height; ++y)
        std::memcpy(frame.pixels.data() + size_t(y) * desc.Width,
            static_cast<const BYTE*>(mapped.pData) + size_t(y) * mapped.RowPitch, desc.Width * 4);
    context->Unmap(staging.Get(), 0);
    captured.Close();
    return frame;
}


// ---- Colors, judged independently of the mod ----------------------------

inline int Channel(DWORD pixel, int shift) { return int((pixel >> shift) & 255); }
inline COLORREF Rgb(DWORD pixel) { return RGB(Channel(pixel, 16), Channel(pixel, 8), Channel(pixel, 0)); }
inline std::string Hex(COLORREF color) {
    char text[16]; std::snprintf(text, sizeof(text), "#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
    return text;
}
// Euclidean distance in 8-bit channel units.
inline double Distance(COLORREF a, COLORREF b) {
    const double r = GetRValue(a) - GetRValue(b), g = GetGValue(a) - GetGValue(b), bl = GetBValue(a) - GetBValue(b);
    return std::sqrt(r * r + g * g + bl * bl);
}
// `over` at `alpha` (0..1) on `under`, as Direct2D blends premultiplied sRGB.
inline COLORREF Blend(COLORREF under, COLORREF over, double alpha) {
    const auto mix = [&](int u, int o) { return int(std::lround(u + (o - u) * alpha)); };
    return RGB(mix(GetRValue(under), GetRValue(over)), mix(GetGValue(under), GetGValue(over)), mix(GetBValue(under), GetBValue(over)));
}
// Distance from `pixel` to the nearest mix of `a` and `b` (what antialiasing between them yields).
inline double BlendDistance(COLORREF pixel, COLORREF a, COLORREF b) {
    const double p[3]{double(GetRValue(pixel)), double(GetGValue(pixel)), double(GetBValue(pixel))};
    const double from[3]{double(GetRValue(a)), double(GetGValue(a)), double(GetBValue(a))};
    const double to[3]{double(GetRValue(b)), double(GetGValue(b)), double(GetBValue(b))};
    double along = 0, length = 0;
    for (int i = 0; i < 3; ++i) { along += (p[i] - from[i]) * (to[i] - from[i]); length += (to[i] - from[i]) * (to[i] - from[i]); }
    const double t = length > 0 ? std::clamp(along / length, 0., 1.) : 0.;
    double distance = 0;
    for (int i = 0; i < 3; ++i) { const double d = p[i] - (from[i] + (to[i] - from[i]) * t); distance += d * d; }
    return std::sqrt(distance);
}
// APCA-W3 0.0.98G-4g lightness contrast (the public reference constants),
// written here apart from the mod: positive is dark text on a light surface.
inline double Apca(COLORREF text, COLORREF surface) {
    const auto screen = [](COLORREF c) {
        double y = .2126729 * std::pow(GetRValue(c) / 255., 2.4) + .7151522 * std::pow(GetGValue(c) / 255., 2.4) +
            .0721750 * std::pow(GetBValue(c) / 255., 2.4);
        return y < .022 ? y + std::pow(.022 - y, 1.414) : y;
    };
    const double t = screen(text), s = screen(surface);
    if (std::abs(s - t) < .0005) return 0.;
    const double sapc = s > t ? (std::pow(s, .56) - std::pow(t, .57)) * 1.14 : (std::pow(s, .65) - std::pow(t, .62)) * 1.14;
    return std::abs(sapc) < .1 ? 0. : (sapc > 0 ? sapc - .027 : sapc + .027) * 100.;
}
// Black or white, whichever reads better on an opaque surface.
inline COLORREF ReadableOn(COLORREF surface) {
    return std::abs(Apca(RGB(255, 255, 255), surface)) >= std::abs(Apca(RGB(0, 0, 0), surface)) ? RGB(255, 255, 255) : RGB(0, 0, 0);
}

// ---- Frames ---------------------------------------------------------------

inline COLORREF ColorAt(const Frame& frame, int x, int y) { return Rgb(frame.At(x, y)); }
inline int Width(const RECT& r) { return r.right - r.left; }
inline int Height(const RECT& r) { return r.bottom - r.top; }
inline std::string Text(const RECT& r) {
    return std::to_string(r.left) + "," + std::to_string(r.top) + " " + std::to_string(Width(r)) + "x" + std::to_string(Height(r));
}
// The most common color of a region.
inline COLORREF Majority(const Frame& frame, const RECT& r) {
    std::unordered_map<COLORREF, unsigned> counts;
    for (int y = r.top; y < r.bottom; ++y) for (int x = r.left; x < r.right; ++x) ++counts[ColorAt(frame, x, y)];
    COLORREF best = 0; unsigned most = 0;
    for (const auto& [color, count] : counts) if (count > most) { most = count; best = color; }
    return best;
}
// The bounds of the pixels that differ between two frames inside `area`
// (empty when nothing differs).
inline RECT Changed(const Frame& before, const Frame& after, const RECT& area) {
    RECT bounds{area.right, area.bottom, area.left, area.top};
    for (int y = area.top; y < area.bottom; ++y) for (int x = area.left; x < area.right; ++x)
        if (ColorAt(before, x, y) != ColorAt(after, x, y))
            bounds = {std::min(bounds.left, LONG(x)), std::min(bounds.top, LONG(y)),
                std::max(bounds.right, LONG(x + 1)), std::max(bounds.bottom, LONG(y + 1))};
    return bounds.right > bounds.left ? bounds : RECT{};
}
// Pixels that differ anywhere outside every rectangle of `allowed`.
inline unsigned ChangedOutside(const Frame& before, const Frame& after, const std::vector<RECT>& allowed) {
    unsigned count = 0;
    for (int y = 0; y < int(after.height); ++y) for (int x = 0; x < int(after.width); ++x) {
        bool inside = false;
        for (const auto& r : allowed) inside |= x >= r.left && x < r.right && y >= r.top && y < r.bottom;
        count += !inside && ColorAt(before, x, y) != ColorAt(after, x, y);
    }
    return count;
}
// An area judged pixel by pixel: a rectangle, optionally with rounded corners
// (pixels whose centers lie inside the rounding count).
struct Shape {
    RECT bounds{};
    double radius = 0;
    Shape(const RECT& r, double cornerRadius = 0) : bounds(r), radius(cornerRadius) {}
    unsigned Pixels() const;
    bool Contains(int x, int y) const {
        if (x < bounds.left || x >= bounds.right || y < bounds.top || y >= bounds.bottom) return false;
        const double r = std::min({radius, (bounds.right - bounds.left) / 2., (bounds.bottom - bounds.top) / 2.});
        const double px = x + .5, py = y + .5;
        const double cx = std::clamp(px, bounds.left + r, bounds.right - r), cy = std::clamp(py, bounds.top + r, bounds.bottom - r);
        return (px - cx) * (px - cx) + (py - cy) * (py - cy) <= r * r;
    }
    template<class Visit> void ForEach(Visit&& visit) const {
        for (int y = bounds.top; y < bounds.bottom; ++y) for (int x = bounds.left; x < bounds.right; ++x)
            if (Contains(x, y)) visit(x, y);
    }
};
inline unsigned Shape::Pixels() const { unsigned n = 0; ForEach([&](int, int) { ++n; }); return n; }
// Pixels of an area that are no mix of `a` and `b` (tolerance in channel units).
struct Foreign { unsigned count = 0; COLORREF worst = 0; double distance = 0; };
inline Foreign NotBlendOf(const Frame& frame, const Shape& area, COLORREF a, COLORREF b, double tolerance = 8.) {
    Foreign result;
    area.ForEach([&](int x, int y) {
        const double d = BlendDistance(ColorAt(frame, x, y), a, b);
        if (d > tolerance) { ++result.count; if (d > result.distance) { result.distance = d; result.worst = ColorAt(frame, x, y); } }
    });
    return result;
}
inline unsigned Near(const Frame& frame, const Shape& area, COLORREF color, double tolerance = 8.) {
    unsigned count = 0;
    area.ForEach([&](int x, int y) { count += Distance(ColorAt(frame, x, y), color) <= tolerance; });
    return count;
}
inline RECT Inset(const RECT& r, int x, int y) { return {r.left + x, r.top + y, r.right - x, r.bottom - y}; }

// Diagnostics: a frame as a 32-bit BMP when THEME_RENDER_DUMP names a directory.
inline void Dump(const Frame& frame, const std::string& name) {
    char directory[MAX_PATH]{};
    if (!GetEnvironmentVariableA("THEME_RENDER_DUMP", directory, MAX_PATH)) return;
    std::ofstream out(std::string(directory) + "\\" + name + ".bmp", std::ios::binary);
    BITMAPINFOHEADER info{sizeof(info), LONG(frame.width), -LONG(frame.height), 1, 32, BI_RGB};
    BITMAPFILEHEADER file{0x4D42, DWORD(sizeof(file) + sizeof(info) + frame.pixels.size() * 4), 0, 0,
        DWORD(sizeof(file) + sizeof(info))};
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    out.write(reinterpret_cast<const char*>(frame.pixels.data()), std::streamsize(frame.pixels.size() * 4));
}

// ---- Scenes ---------------------------------------------------------------

// What a scene asks for. Settings are Windhawk option keys and values.
struct Scene {
    std::wstring name;                       // The private folder's name.
    std::vector<std::wstring> files;         // Created empty; listed in name order. "Folder\\item" creates the folder too.
    struct Image { std::wstring file; UINT width, height; COLORREF color; };
    std::vector<Image> images;               // Opaque one-color PNGs: Windows' own thumbnails show their color.
    std::wstring location;                   // Instead of a private folder: a Shell location to open, read only.
    std::wstring theme;                      // The `theme` setting's XML.
    std::vector<std::pair<std::wstring, std::wstring>> settings;
    UINT mode = FVM_DETAILS; int iconSize = 16;
    UINT dpi = 96;                           // The DPI the view renders at, whatever the monitor's.
    COLORREF accent = RGB(0x00, 0xB7, 0xC3); // The Windows accent.
    bool dark = false;
    bool checkboxes = false;                 // Folder Options' "Use check boxes to select items".
    COLORREF Background() const { return dark ? RGB(24, 24, 24) : RGB(255, 255, 255); }
    COLORREF TextColor() const { return dark ? RGB(240, 240, 240) : RGB(0, 0, 0); }
};
// Settings of a plain list scene: the theme draws the rows, at the options' default
// selection, hover and selected-hover opacities (judged as those blends over the view).
// Impact gives text thick glyph cores (and exercises a configured face).
constexpr double kSelectionOpacity = .6, kHoverOpacity = .5, kSelectedHoverOpacity = 1.;
inline std::vector<std::pair<std::wstring, std::wstring>> ListSettings() {
    return {{L"Appearance.fontFamily", L"Impact"}, {L"Appearance.zebraStripes", L"false"},
        {L"Appearance.listThumbnails", L"false"}, {L"Selection.selectionOpacity", L"60"},
        {L"Selection.selectionRadius", L"0"}, {L"Hover.hoverOpacity", L"50"}, {L"Hover.hoverSelectedOpacity", L"100"},
        {L"Hover.animateHover", L"false"}};
}
// A theme document with animations at their rest state (the user's own scale
// variable; 0 disables them) around the given elements.
inline std::wstring ThemeDocument(const std::wstring& elements) {
    return L"<theme><variables global-animation-duration-scale=\"0\"/>" + elements + L"</theme>";
}

// Dark mode as Explorer takes it on: the process prefers dark (uxtheme
// SetPreferredAppMode, ordinal 135; this test process only), every host window
// allows it (AllowDarkModeForWindow, ordinal 133) and the items view uses its
// dark theme class, then the windows hear WM_THEMECHANGED.
inline void OptIntoDark(HWND root) {
    const HMODULE theme = GetModuleHandleW(L"uxtheme.dll");
    Check(theme, "PREREQUISITE: uxtheme is not loaded");
    using Prefer = int(WINAPI*)(int);
    using Allow = bool(WINAPI*)(HWND, bool);
    const auto prefer = reinterpret_cast<Prefer>(GetProcAddress(theme, MAKEINTRESOURCEA(135)));
    const auto allow = reinterpret_cast<Allow>(GetProcAddress(theme, MAKEINTRESOURCEA(133)));
    Check(prefer && allow, "PREREQUISITE: uxtheme has no dark-mode entry points");
    prefer(2); // ForceDark.
    const auto opt = [&](HWND hwnd) {
        allow(hwnd, true);
        wchar_t name[64]{};
        GetClassNameW(hwnd, name, 64);
        if (!wcscmp(name, L"DirectUIHWND")) SetWindowTheme(hwnd, L"DarkMode_ItemsView", nullptr);
        else if (!wcscmp(name, L"SysHeader32") || !wcscmp(name, L"ScrollBar")) SetWindowTheme(hwnd, L"DarkMode_Explorer", nullptr);
        SendMessageW(hwnd, WM_THEMECHANGED, 0, 0);
    };
    opt(root);
    EnumChildWindows(root, [](HWND hwnd, LPARAM context) { (*reinterpret_cast<decltype(opt)*>(context))(hwnd); return TRUE; },
        LPARAM(&opt));
}

// An opaque PNG of one color, written with Windows' imaging component.
inline void WriteImage(const std::filesystem::path& path, const Scene::Image& image) {
    ComPtr<IWICImagingFactory> factory; ComPtr<IWICStream> stream; ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    Check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame, nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(image.width, image.height)), "scene image encoder");
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    Check(SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR, "scene image format");
    const UINT stride = (image.width * 3 + 3) & ~3u;
    std::vector<BYTE> pixels(size_t(stride) * image.height);
    for (UINT y = 0; y < image.height; ++y) for (UINT x = 0; x < image.width; ++x) {
        BYTE* p = pixels.data() + size_t(y) * stride + size_t(x) * 3;
        p[0] = GetBValue(image.color); p[1] = GetGValue(image.color); p[2] = GetRValue(image.color);
    }
    Check(SUCCEEDED(frame->WritePixels(image.height, stride, UINT(pixels.size()), pixels.data())) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()), "scene image pixels");
}

// A scene opened in a genuine ExplorerBrowser with the production overlay,
// in physical pixels at the scene's DPI.
struct Session {
    DPI_AWARENESS_CONTEXT awareness = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    StyleFixture::Session style;
    FocusFixture::Session focus{nullptr, nullptr};
    ModifierFixture::Session modifiers;
    PointerFixture::Session pointer; // The user's real mouse never reaches the scene:
    HoverTrackFixture::Session tracking; // leave and hover tracking follow the scene's cursor.
    OptionEffects::Settings settings;
    std::optional<OptionEffects::LiveExplorer> live;
    std::optional<TickClockFixture::Hold> ticks;
    struct BrushDeleter { void operator()(HBRUSH b) const { DeleteObject(b); } };
    std::unique_ptr<std::remove_pointer_t<HBRUSH>, BrushDeleter> background;
    decltype(g_dispatchOriginal) savedDispatch = g_dispatchOriginal;
    Scene scene;
    Session(const std::wstring& fixture, const Scene& description) : scene(description) {
        Check(SUCCEEDED(OleInitialize(nullptr)), "theme render STA");
        if (!g_writeFactory) Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(g_writeFactory.GetAddressOf()))), "theme render fonts");
        StyleFixture::dpi = scene.dpi;
        const auto color = [](COLORREF c) { return ABI::Windows::UI::Color{255, GetRValue(c), GetGValue(c), GetBValue(c)}; };
        StyleFixture::appAccent = color(scene.accent);
        // The tab's palette lane reads the accent off this thread: it gets the scene's too.
        StyleFixture::paletteOwner = GetCurrentThreadId(); StyleFixture::workerAccent = scene.accent;
        StyleFixture::appBg = color(scene.Background()); StyleFixture::appFg = color(scene.TextColor());
        StyleFixture::window = scene.Background(); StyleFixture::text = scene.TextColor();
        StyleFixture::checkSelect = scene.checkboxes;
        // Windows' own tooltip and caption fonts (the fixture stands in for the theme APIs, not their fonts).
        {
            StyleFixture::enabled = false;
            if (const HTHEME tooltip = OpenThemeData(nullptr, L"Tooltip")) {
                LOGFONTW font{};
                if (SUCCEEDED(GetThemeFont(tooltip, nullptr, TTP_STANDARD, 0, TMT_FONT, &font))) StyleFixture::themeFont = font;
                CloseThemeData(tooltip);
            }
            NONCLIENTMETRICSW metrics{sizeof(metrics)};
            if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0, scene.dpi))
                StyleFixture::systemFont = metrics.lfMessageFont;
            StyleFixture::enabled = true;
        }
        const auto folder = std::filesystem::path(fixture) / (L"theme-render-" + scene.name);
        std::filesystem::create_directories(folder);
        for (const auto& file : scene.files) {
            std::filesystem::create_directories((folder / file).parent_path()); // "Folder\\item": an item in a subfolder.
            std::ofstream(folder / file) << "private";
        }
        for (const auto& image : scene.images) WriteImage(folder / image.file, image);
        // As Windhawk does: the stored settings change, then the mod is told on its own thread.
        settings.Set(L"theme", scene.theme);
        for (const auto& [key, value] : scene.settings) settings.Set(key, value);
        OptionEffects::ChangeSettingsFromWindhawkThread();
        // No button held, the cursor off every monitor: nothing is hovered unless the scene asks.
        PointerFixture::held = false; PointerFixture::screen = {-32000, -32000};
        live.emplace(scene.location.empty() ? folder.wstring() : scene.location, scene.mode, scene.iconSize, true);
        // DWM composes only windows on a monitor. Behind every other window,
        // transparent to input and never activated: captured, not seen or used.
        SetWindowLongPtrW(live->frame, GWL_EXSTYLE, GetWindowLongPtrW(live->frame, GWL_EXSTYLE) | WS_EX_TRANSPARENT);
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &monitor);
        SetWindowPos(live->frame, HWND_BOTTOM, monitor.rcWork.left, monitor.rcWork.top, 0, 0,
            SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        FocusFixture::owner = FocusFixture::foreground = live->frame; FocusFixture::focus = live->native;
        if (scene.dark) OptIntoDark(live->frame);
        // Explorer's own windows paint the app background behind the list; so do the
        // host's, the ExplorerBrowser control (which Explorer itself does not have) included.
        background.reset(CreateSolidBrush(scene.Background()));
        for (HWND host : {live->frame, live->tab, FindWindowExW(live->tab, nullptr, L"ExplorerBrowserControl", nullptr)}) {
            if (!host) continue;
            SetClassLongPtrW(host, GCLP_HBRBACKGROUND, LONG_PTR(background.get()));
            RedrawWindow(host, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
        g_dispatchOriginal = ::DispatchMessageW; // Windhawk's hook forwards to the system dispatcher.
        Present("the scene did not present on screen");
    }
    ~Session() {
        ticks.reset(); live.reset(); g_dispatchOriginal = savedDispatch;
        StyleFixture::paletteOwner = 0;
        SetThreadDpiAwarenessContext(awareness);
    }
    ViewState& View() { return *live->state; }
    // The mod's acknowledgement that its latest submitted frame was presented.
    void Present(const char* what) {
        Check(Eventually([&] { live->Pump(); return live->Presented(); }, 30000), what);
    }
    void Settled(const char* what, unsigned long long since) { live->Settle(what, since); Present(what); }
    // Waits for the mod's own completion state `done` (work it does by itself), then its frame.
    template<class Done> void Await(Done&& done, const char* what) {
        const auto since = View().presentationSequence;
        Check(Eventually([&] { live->Pump(); return done(); }, 30000), what);
        Settled(what, since);
    }
    // A new theme, as Windhawk delivers a settings change.
    void SetTheme(const std::wstring& theme) {
        const auto since = View().presentationSequence;
        settings.Set(L"theme", theme);
        OptionEffects::ChangeSettingsFromWindhawkThread();
        Settled("the theme change did not present", since);
    }
    // Every listed item's icon (or thumbnail) delivered: icons are
    // asked for when a frame draws, so a frame can present before they arrive.
    void AwaitIcons(const char* what) {
        Await([&] {
            auto& state = View();
            for (const auto& entry : state.entries) {
                std::wstring lookup; bool attributes = false;
                const auto* record = FindIconRecord(state, IconKey(MakeIconKeyContext(state), entry, lookup, attributes));
                if (!record || record->pending || !(record->resolved || record->pixels.Ready())) return false;
            }
            return true;
        }, what);
    }
    // User options changed, as Windhawk delivers a settings change.
    void SetSettings(const std::vector<std::pair<std::wstring, std::wstring>>& changes) {
        const auto since = View().presentationSequence;
        for (const auto& [key, value] : changes) settings.Set(key, value);
        OptionEffects::ChangeSettingsFromWindhawkThread();
        Settled("the settings change did not present", since);
    }
    int Index(const std::wstring& file) {
        const auto& s = View();
        for (size_t i = 0; i < s.entries.size(); ++i) if (s.entries[i].name == file) return int(i);
        Check(false, "a scene file is not in the view");
        return -1;
    }
    // Selects files in the native Shell view (none: clears the selection), as
    // Explorer's own view selects; the mod mirrors it as it mirrors any selection.
    void Select(const std::vector<std::wstring>& files) {
        ComPtr<IShellView> view; Check(SUCCEEDED(live->folderView.As(&view)), "scene native view");
        const auto since = View().presentationSequence;
        if (files.empty()) Check(SUCCEEDED(view->SelectItem(nullptr, SVSI_DESELECTOTHERS)), "native deselection");
        for (size_t i = 0; i < files.size(); ++i) {
            PIDLIST_ABSOLUTE raw = nullptr;
            const auto path = (std::filesystem::path(live->path) / files[i]).wstring();
            Check(SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &raw, 0, nullptr)), "scene item identity");
            OwnedPidl item(raw);
            const UINT flags = SVSI_SELECT | (i ? 0 : SVSI_DESELECTOTHERS | SVSI_FOCUSED);
            Check(SUCCEEDED(view->SelectItem(ILFindLastID(item.get()), flags)), "native selection");
        }
        // The mod's own completion state: exactly these files selected.
        std::vector<int> wanted; for (const auto& file : files) wanted.push_back(Index(file));
        const auto mirrored = [&] {
            const auto& flags = View().selectedFlags;
            const size_t count = size_t(std::count_if(flags.begin(), flags.end(), [](unsigned char v) { return v != 0; }));
            for (int i : wanted) if (size_t(i) >= flags.size() || !static_cast<unsigned char>(flags.begin()[i])) return false;
            return count == wanted.size();
        };
        Check(Eventually([&] { live->Pump(); return mirrored(); }, 30000), "the mod did not mirror the native selection");
        Settled("the selection did not present", since);
    }
    // A captured frame starts at the window's visible bounds (Windows.Graphics.Capture
    // reads DWM's extended frame bounds), on screen.
    POINT FrameOrigin() {
        RECT bounds{};
        if (FAILED(DwmGetWindowAttribute(live->frame, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds))))
            GetWindowRect(live->frame, &bounds);
        return {bounds.left, bounds.top};
    }
    // A frame point as the overlay's client point.
    POINT ToOverlay(POINT p) {
        const POINT origin = FrameOrigin();
        POINT client{origin.x + p.x, origin.y + p.y};
        ScreenToClient(live->overlay, &client);
        return client;
    }
    // Moves the cursor over a frame point, delivered as Windows delivers a move:
    // the cursor position, then WM_MOUSEMOVE through the dispatch hook.
    // A held button (Press) is reported with the move, as Windows does; `moved`
    // is the mod's own state that the move reached.
    template<class Moved> void Move(POINT framePoint, Moved&& moved, const char* what) {
        const POINT client = ToOverlay(framePoint);
        PointerFixture::At(live->overlay, client);
        const auto since = View().presentationSequence;
        MSG move{}; move.hwnd = live->overlay; move.message = WM_MOUSEMOVE; move.lParam = MAKELPARAM(client.x, client.y);
        move.wParam = PointerFixture::held ? MK_LBUTTON : 0;
        move.pt = PointerFixture::screen;
        DispatchHook(&move);
        Check(Eventually([&] { live->Pump(); return moved(); }, 30000), what);
        Settled(what, since);
    }
    void Hover(POINT framePoint, const std::wstring& file) {
        const int index = Index(file);
        Move(framePoint, [&] { return View().hovered == index; }, "the mod did not hover the item");
    }
    // Presses the left button at a frame point and holds it, as Windows delivers
    // a press: the button down, then WM_LBUTTONDOWN through the dispatch hook.
    // `pressed` is the mod's own state that the press reached.
    template<class Pressed> void Press(POINT framePoint, Pressed&& pressed) {
        const POINT client = ToOverlay(framePoint);
        PointerFixture::At(live->overlay, client);
        PointerFixture::held = true;
        const auto since = View().presentationSequence;
        MSG down{}; down.hwnd = live->overlay; down.message = WM_LBUTTONDOWN; down.wParam = MK_LBUTTON;
        down.lParam = MAKELPARAM(client.x, client.y); down.pt = PointerFixture::screen;
        DispatchHook(&down);
        Check(Eventually([&] { live->Pump(); return pressed(); }, 30000), "the mod did not take the press");
        Settled("the press did not present", since);
    }
    // Releases a held press at a frame point (Press first): a click.
    template<class Released> void Release(POINT framePoint, Released&& released) {
        const POINT client = ToOverlay(framePoint);
        PointerFixture::At(live->overlay, client);
        PointerFixture::held = false;
        const auto since = View().presentationSequence;
        MSG up{}; up.hwnd = live->overlay; up.message = WM_LBUTTONUP;
        up.lParam = MAKELPARAM(client.x, client.y); up.pt = PointerFixture::screen;
        DispatchHook(&up);
        Check(Eventually([&] { live->Pump(); return released(); }, 30000), "the mod did not take the release");
        Settled("the release did not present", since);
    }
    // Groups the view as Explorer's Group by menu does, through the native view;
    // the mod follows it as it follows any grouping. `groups` is the expected count.
    void GroupBy(const PROPERTYKEY& key, size_t groups) {
        const auto since = View().presentationSequence;
        Check(SUCCEEDED(live->folderView->SetGroupBy(key, TRUE)), "PRECONDITION: Explorer refused the grouping");
        const bool followed = Eventually([&] { live->Pump(); return View().sections.size() == groups; }, 30000);
        if (!followed) std::cout << "grouping=" << View().grouping.enabled << " sections=" << View().sections.size() << " visible=" << View().visible
            << " inScope=" << View().inScope << " loaded=" << View().loaded << " optimistic=" << bool(View().optimisticStartedAt) << "\n";
        Check(followed, "the mod did not follow the grouping");
        Settled("the grouping did not present", since);
    }    // Abandons a held press as Windows does when another window takes the
    // mouse: capture is released, and the press commits nothing.
    void CancelPress() {
        const auto since = View().presentationSequence;
        ReleaseCapture();
        PointerFixture::held = false;
        live->Pump();
        Settled("the cancelled press did not present", since);
    }
    // The cursor rests where Move left it: Windows posts WM_MOUSEHOVER once the
    // hover time passes, if the view armed hover tracking (TrackMouseEvent).
    // `done` is the mod's own state the rest reached.
    template<class Done> void Rest(Done&& done, const char* what) {
        Check((HoverTrackFixture::armed & TME_HOVER) && HoverTrackFixture::window == live->overlay,
            "PRECONDITION: the view did not ask Windows for hover tracking");
        HoverTrackFixture::Fired();
        POINT client = PointerFixture::screen;
        ScreenToClient(live->overlay, &client);
        MSG hover{}; hover.hwnd = live->overlay; hover.message = WM_MOUSEHOVER; hover.lParam = MAKELPARAM(client.x, client.y);
        hover.pt = PointerFixture::screen;
        const auto since = View().presentationSequence;
        DispatchHook(&hover);
        Check(Eventually([&] { live->Pump(); return done(); }, 30000), what);
        Settled(what, since);
    }
    // Presses a key that types nothing (an arrow), as Explorer's message loop
    // delivers it through the mod's dispatch hook. `done` is the mod's own state it reached.
    template<class Done> void Key(UINT vk, Done&& done, const char* what) {
        const bool extended = vk >= VK_PRIOR && vk <= VK_DOWN;
        MSG key{}; key.hwnd = live->native; key.message = WM_KEYDOWN; key.wParam = vk;
        key.lParam = 1 | (LPARAM(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC)) << 16) | (extended ? LPARAM(1) << 24 : 0);
        const auto since = View().presentationSequence;
        DispatchHook(&key);
        Check(Eventually([&] { live->Pump(); return done(); }, 30000), what);
        Settled(what, since);
    }
    // Types text into the view, as Explorer's message loop delivers it: each key
    // translated by Windows, then passed through the mod's dispatch hook. The
    // mod's millisecond clock is held from the first key, so the typed prefix
    // stays until the scene ends instead of expiring in real time.
    void Type(const std::wstring& text) {
        if (!ticks) ticks.emplace();
        for (const wchar_t c : text) {
            const SHORT scan = VkKeyScanW(c);
            Check(scan != -1 && !(HIBYTE(scan) & ~1), "scene text needs a plain or shifted key");
            MSG key{}; key.hwnd = live->native; key.message = WM_KEYDOWN; key.wParam = LOBYTE(scan);
            key.lParam = 1 | (LPARAM(MapVirtualKeyW(LOBYTE(scan), MAPVK_VK_TO_VSC)) << 16);
            ModifierFixture::Translate(&key);
            DispatchHook(&key);
            MSG character{};
            Check(PeekMessageW(&character, live->native, WM_CHAR, WM_CHAR, PM_REMOVE) && character.wParam == WPARAM(c),
                "Windows did not translate the scene key");
            const auto since = View().presentationSequence;
            DispatchHook(&character);
            Check(Eventually([&] { live->Pump(); return !View().typeSearchWaiting; }, 30000), "typing did not complete");
            Settled("typing did not present", since);
        }
    }
    Frame Capture(const char* dumpName = nullptr) {
        live->Pump();
        auto frame = ThemeRender::Capture(live->frame);
        if (dumpName) Dump(frame, Regression::Narrow(scene.name) + "-" + dumpName);
        return frame;
    }
    // The overlay's area in frame coordinates.
    RECT ViewArea() {
        RECT r{}; GetClientRect(live->overlay, &r); MapWindowPoints(live->overlay, nullptr, reinterpret_cast<POINT*>(&r), 2);
        const POINT origin = FrameOrigin();
        OffsetRect(&r, -origin.x, -origin.y);
        return r;
    }
    // Each file's row, found in the frame itself, whatever draws the selection:
    // with every file selected, a row is a run of lines down the view where most
    // of the width differs from the unselected view, apart from its neighbors.
    std::vector<RECT> LocateRows() {
        Select({});
        const auto plain = Capture("rows-unselected");
        Select(scene.files);
        const auto frame = Capture("rows-selected");
        const RECT area = ViewArea();
        std::vector<RECT> rows;
        for (int y = area.top; y < area.bottom; ++y) {
            int first = -1, last = -1, count = 0;
            for (int x = area.left; x < area.right; ++x)
                if (ColorAt(frame, x, y) != ColorAt(plain, x, y)) { ++count; if (first < 0) first = x; last = x; }
            const bool band = count > Width(area) / 2;
            if (band && !rows.empty() && rows.back().bottom == y) {
                rows.back().bottom = y + 1;
                rows.back().left = std::min(rows.back().left, LONG(first)); rows.back().right = std::max(rows.back().right, LONG(last + 1));
            } else if (band) rows.push_back({first, y, last + 1, y + 1});
        }
        Check(rows.size() == scene.files.size(), "the selected rows are not one band of selection each");
        Select({});
        return rows;
    }
};

}
