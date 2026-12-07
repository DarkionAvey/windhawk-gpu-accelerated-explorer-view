// Folder content previews and Explorer's "Always show icons, never
// thumbnails". Private fixture folders; the Shell setting is substituted
// with StyleFixture and never changed.
namespace FolderPreviewFixture {
// One opaque 64x64 red bitmap: the folder preview must show this colour.
inline void WriteRedBitmap(const std::wstring& path) {
    constexpr int side = 64;
    BITMAPFILEHEADER file{}; BITMAPINFOHEADER info{};
    info.biSize = sizeof(info); info.biWidth = side; info.biHeight = side;
    info.biPlanes = 1; info.biBitCount = 24;
    std::vector<BYTE> pixels(size_t(side) * side * 3);
    for (size_t i = 0; i < pixels.size(); i += 3) { pixels[i] = 0; pixels[i + 1] = 0; pixels[i + 2] = 230; }
    file.bfType = 0x4D42; file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = DWORD(file.bfOffBits + pixels.size());
    HANDLE output = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;
    Check(output != INVALID_HANDLE_VALUE && WriteFile(output, &file, sizeof(file), &written, nullptr) &&
        WriteFile(output, &info, sizeof(info), &written, nullptr) &&
        WriteFile(output, pixels.data(), DWORD(pixels.size()), &written, nullptr), "private red bitmap");
    CloseHandle(output);
}
// Count clearly red pixels (premultiplied BGRA with full alpha).
inline size_t RedPixels(const IconPixels& pixels) {
    size_t red = 0;
    for (UINT y = 0; y < pixels.height; ++y) for (UINT x = 0; x < pixels.width; ++x) {
        const BYTE* p = pixels.data.data() + size_t(y) * pixels.stride + x * 4;
        if (p[3] > 200 && p[2] > 180 && p[1] < 80 && p[0] < 80) ++red;
    }
    return red;
}
inline Entry FolderEntry(const std::wstring& path) {
    Entry entry; entry.path = path; entry.folder = true;
    entry.name = std::filesystem::path(path).filename().wstring();
    return entry;
}
}

// The Shell composes a folder's content preview; an empty folder keeps its
// own icon. "Always show icons" draws the plain folder for both.
static void TestFolderPreviewArtwork(const std::wstring& fixture) {
    using namespace FolderPreviewFixture;
    const auto photos = JoinPath(fixture, L"photos"), empty = JoinPath(fixture, L"empty");
    Check(CreateDirectoryW(photos.c_str(), nullptr) && CreateDirectoryW(empty.c_str(), nullptr), "private folders");
    WriteRedBitmap(JoinPath(photos, L"red.bmp"));
    StyleFixture::Session style;
    for (const bool iconsOnly : {false, true}) {
        Regression::Scope scope(iconsOnly ? "iconsOnly=1" : "iconsOnly=0");
        StyleFixture::iconsOnly = iconsOnly;
        ViewState state;
        state.hwnd = IconTestWindow(); state.background->hwnd = state.hwnd;
        state.visible = state.inScope = state.detailsViewActive = true;
        state.clickPolicy = ReadShellClickPolicy();
        Check(state.clickPolicy.iconsOnly == iconsOnly, "PRECONDITION: substituted Explorer icons-only setting");
        state.gridView = true; state.layoutNativeMode = FVM_ICON;
        state.iconPx = 96.f; state.rowPx = 140.f; state.itemsPerRow = 2;
        state.entries = {FolderEntry(photos), FolderEntry(empty)}; state.total = 2;
        RequestVisibleIcons(state);
        const auto record = [&](int row) -> IconRecord* {
            std::wstring lookup; bool attributes = false;
            return FindIconRecord(state, IconKey(state, state.entries[size_t(row)], lookup, attributes));
        };
        // Wait only for the mod's completion: both results received.
        Eventually([&] {
            ReceiveIcons(state);
            for (int row : {0, 1}) { auto* r = record(row); if (!r || r->pending || !r->resolved) return false; }
            return true;
        });
        for (int row : {0, 1}) {
            auto* r = record(row);
            Check(r && r->pixels.Ready() && IconAlphaBounds(r->pixels).right > 0, "a folder drew no artwork");
            Check(!r->pixels.thumbnailWidth, "folder artwork was decorated as a photo thumbnail");
        }
        const size_t red = RedPixels(record(0)->pixels);
        std::cout << "PROFILE: folder-preview iconsOnly=" << iconsOnly << " redPixels=" << red
                  << " side=" << record(0)->pixels.width << "\n";
        if (iconsOnly) Check(red == 0, "Always show icons still drew the folder's content preview");
        else Check(red > 0, "the folder did not show its content preview");
        Check(RedPixels(record(1)->pixels) == 0, "an empty folder showed another folder's preview");
    }
    std::cout << "PASS: folders show the Shell's content preview, empty folders their icon, and icons-only shows icons\n";
}

// Explorer's "Always show icons, never thumbnails" switches every layout and
// the drag pile to icons. The mod re-reads it on the ShellState broadcast.
static void TestIconsOnlyOption(const std::wstring& fixture) {
    using namespace FolderPreviewFixture;
    Check((SystemStyleChangeMask(WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ShellState")) & kStyleInput) != 0,
        "the ShellState broadcast does not re-read Explorer's icons-only setting");
    const bool listThumbnails = g_listThumbnails.exchange(true);
    struct Restore { bool value; ~Restore() { g_listThumbnails = value; } } restore{listThumbnails};
    StyleFixture::Session style;
    Entry file; file.name = L"photo.jpg"; file.path = JoinPath(fixture, L"photo.jpg");
    const auto folder = FolderEntry(JoinPath(fixture, L"album"));
    for (const bool iconsOnly : {false, true}) for (const bool grid : {true, false}) {
        Regression::Scope scope(std::string(iconsOnly ? "iconsOnly=1" : "iconsOnly=0") + (grid ? " view=grid" : " view=list"));
        StyleFixture::iconsOnly = iconsOnly;
        ViewState state;
        state.clickPolicy = ReadShellClickPolicy();
        state.gridView = grid; state.layoutNativeMode = grid ? FVM_ICON : FVM_DETAILS; state.iconPx = 96.f;
        Check(FileThumbnails(state) == !iconsOnly, "thumbnail layout ignored Explorer's icons-only setting");
        std::wstring lookup; bool attributes = false;
        const auto fileKey = IconKey(state, file, lookup, attributes);
        Check((fileKey.find(file.path) != std::wstring::npos) == !iconsOnly,
            "a file asked for its thumbnail despite icons-only, or lost it without");
        const auto folderKey = IconKey(state, folder, lookup, attributes);
        Check(BaseIconKey(folderKey).starts_with(L"preview:") == !iconsOnly,
            "a folder asked for its content preview despite icons-only, or lost it without");
        const auto drag = DragIconKeyContext(state, 96);
        Check(drag.thumbnails == !iconsOnly && drag.folderPreviews == !iconsOnly,
            "the drag pile ignored Explorer's icons-only setting");
    }
    std::cout << "PASS: Explorer's icons-only setting turns off file thumbnails and folder previews in every layout and drag\n";
}

// A change inside a listed folder marks only that folder's preview stale. Its
// details stay; siblings keep their previews; a burst beyond the bound marks
// every preview stale.
static void TestFolderPreviewRefresh(const std::wstring& fixture) {
    using namespace FolderPreviewFixture;
    ViewState state;
    state.hwnd = IconTestWindow(); state.background->hwnd = state.hwnd;
    state.inScope = true; state.visible = false;
    state.gridView = true; state.layoutNativeMode = FVM_ICON;
    constexpr int kFolders = int(kMaxCoalescedShellItems) + 4;
    for (int i = 0; i < kFolders; ++i) {
        state.entries.push_back(FolderEntry(JoinPath(fixture, L"album" + std::to_wstring(i))));
        state.entries.back().detailsReady = true;
    }
    state.total = kFolders;
    const auto prime = [&] {
        for (const auto& entry : state.entries) {
            auto& record = state.icons[FolderPreviewKey(entry.path)];
            record.resolved = true; record.needsRefresh = false;
        }
    };
    const auto stale = [&](int row) { return state.icons.at(FolderPreviewKey(state.entries[size_t(row)].path)).needsRefresh; };
    prime();
    for (int i = 0; i < 50; ++i) QueueFolderPreviewUpdate(state, state.entries[0].path);
    Check(state.shellPreviewFolders.size() == 1, "repeated changes in one folder were not coalesced");
    FlushShellChangeHints(state, GetTickCount64() + kShellVisualCoalesceMs + 1);
    Check(stale(0), "a change inside a folder left its preview current");
    for (int row = 1; row < kFolders; ++row) Check(!stale(row), "a sibling folder's preview was marked stale");
    Check(state.entries[0].detailsReady, "a preview change re-queried the folder's details");
    QueueFolderPreviewUpdate(state, JoinPath(fixture, L"not-listed"));
    Check(state.shellPreviewFolders.empty(), "a folder that is not listed was queued");
    prime();
    for (const auto& entry : state.entries) QueueFolderPreviewUpdate(state, entry.path);
    Check(state.shellPreviewOverflow, "a burst beyond the bound was not recorded as overflow");
    FlushShellChangeHints(state, GetTickCount64() + kShellVisualCoalesceMs + 1);
    for (int row = 0; row < kFolders; ++row) Check(stale(row), "an overflow left a folder preview current");
    std::cout << "PASS: changes inside folders mark only their previews stale, coalesced and bounded\n";
}
