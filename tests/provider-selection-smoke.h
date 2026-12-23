// Real Shell providers and a private offscreen ExplorerBrowser. No user files,
// foreground changes, clipboard access, popup tracking or invoked file verbs.
namespace ProviderSelectionFixture {
struct Member { std::string name, body; DWORD crc = 0, offset = 0; };
std::string ZipBytes(std::vector<Member> members) {
    std::vector<BYTE> bytes;
    const auto word = [&](unsigned value) { bytes.push_back(BYTE(value)); bytes.push_back(BYTE(value >> 8)); };
    const auto dword = [&](DWORD value) { word(value & 0xffff); word(value >> 16); };
    const auto text = [&](const std::string& value) { bytes.insert(bytes.end(), value.begin(), value.end()); };
    for (auto& member : members) {
        DWORD crc = ~0u;
        for (unsigned char byte : member.body) {
            crc ^= byte;
            for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1)));
        }
        member.crc = ~crc; member.offset = static_cast<DWORD>(bytes.size());
        dword(0x04034b50); word(20); word(0x800); word(0); word(0); word(0x5021);
        dword(member.crc); dword(static_cast<DWORD>(member.body.size())); dword(static_cast<DWORD>(member.body.size()));
        word(static_cast<unsigned>(member.name.size())); word(0); text(member.name); text(member.body);
    }
    const DWORD central = static_cast<DWORD>(bytes.size());
    for (const auto& member : members) {
        dword(0x02014b50); word(20); word(20); word(0x800); word(0); word(0); word(0x5021);
        dword(member.crc); dword(static_cast<DWORD>(member.body.size())); dword(static_cast<DWORD>(member.body.size()));
        word(static_cast<unsigned>(member.name.size())); word(0); word(0); word(0); word(0);
        dword(member.name.ends_with('/') ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_ARCHIVE);
        dword(member.offset); text(member.name);
    }
    const DWORD centralSize = static_cast<DWORD>(bytes.size()) - central;
    dword(0x06054b50); word(0); word(0); word(static_cast<unsigned>(members.size()));
    word(static_cast<unsigned>(members.size())); dword(centralSize); dword(central); word(0);
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}
void WriteZip(const std::filesystem::path& path, const std::string& bytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, 0, nullptr);
    DWORD written = 0;
    Check(file != INVALID_HANDLE_VALUE, "private archive creation");
    const bool ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
    Check(ok && written == bytes.size(), "private archive bytes");
}
void Zip(const std::filesystem::path& path) {
    std::vector<Member> members;
    for (int i = 0; i < 96; ++i) members.push_back({"file-" + std::to_string(i) + ".txt", "private archive fixture"});
    members.push_back({"one/", ""}); members.push_back({"one/duplicate.txt", "one"});
    members.push_back({"two/", ""}); members.push_back({"two/duplicate.txt", "two"});
    members.push_back({"caf\xc3\xa9.txt", "unicode"});
    WriteZip(path, ZipBytes(std::move(members)));
}

void DiskAndAlias(const std::filesystem::path& target, const std::filesystem::path& alias) {
    std::filesystem::create_directory(target);
    const auto write = [](const std::filesystem::path& path, const std::string& contents) {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, 0, nullptr);
        Check(file != INVALID_HANDLE_VALUE, "private provider file");
        DWORD written = 0;
        const bool ok = WriteFile(file, contents.data(), static_cast<DWORD>(contents.size()), &written, nullptr);
        CloseHandle(file);
        Check(ok && written == contents.size(), "private provider bytes");
    };
    for (int i = 0; i < 96; ++i) write(target / (L"file-" + std::to_wstring(i) + L".txt"), "private disk fixture");
    write(target / L"caf\u00e9.txt", "unicode");
    for (const auto* name : {L"one", L"two"}) {
        std::filesystem::create_directory(target / name);
        write(target / name / L"duplicate.txt", "duplicate");
    }
    std::filesystem::create_directory(alias);
    write(alias / L"desktop.ini", "[.ShellClassInfo]\r\nCLSID2={0AFACED1-E828-11D1-9187-B532F1E9575D}\r\nFlags=2\r\n");
    Check(SetFileAttributesW((alias / L"desktop.ini").c_str(), FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM),
        "private delegated provider configuration");
    ComPtr<IShellLinkW> link; ComPtr<IPersistFile> persist;
    Check(SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) &&
        SUCCEEDED(link->SetPath(target.c_str())) && SUCCEEDED(link.As(&persist)) &&
        SUCCEEDED(persist->Save((alias / L"target.lnk").c_str(), TRUE)) &&
        SetFileAttributesW(alias.c_str(), FILE_ATTRIBUTE_READONLY), "private delegated provider target");
}

struct Browser {
    StyleFixture::DoubleClickPin doubleClick; // Before the view reads its click policy.
    ViewState state;
    HWND frame = nullptr;
    ComPtr<IExplorerBrowser> browser;
    NativeViewportEvents* sink = nullptr;
    DWORD cookie = 0;
    unsigned shellHints = 0;
    bool registered = false;
    bool returning = false;
    explicit Browser(bool travelLog = false, bool listViewGroups = false) {
        if (travelLog) {
            WNDCLASSW cls{}; cls.hInstance=GetModuleHandleW(nullptr); cls.lpfnWndProc=DefWindowProcW;
            cls.lpszClassName=L"CabinetWClass"; RegisterClassW(&cls);
        }
        frame = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, travelLog ? L"CabinetWClass" : L"STATIC", L"private provider selection",
            WS_POPUP | WS_VISIBLE, -32000, -32000, 1000, 700, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        state.hwnd = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 1000, 700,
            frame, nullptr, GetModuleHandleW(nullptr), nullptr);
        Check(frame && state.hwnd, "provider selection windows");
        state.frameHwnd = state.activeTabHost = frame; state.background->hwnd = state.hwnd;
        state.visible = state.inScope = state.detailsViewActive = true;
        state.firstContentSubmittedAt = 1; state.deferColumnProviders = false;
        SetWindowLongPtrW(state.hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&state));
        if (travelLog) { RegisterTabOverlay(frame,frame,state.hwnd); registered=true; }
        Check(SetWindowSubclass(state.hwnd, +[](HWND hwnd, UINT message, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR data)->LRESULT {
            if (message==kMsgNativeCatalog || message==kMsgReleaseShellNotify || message==kMsgThisPcRows ||
                message==kMsgTreeFoldersChanged || message==kMsgNativeSelectionChanged ||
                // Posted once until it is handled: lost here (a Shell call that runs its own
                // message loop dispatches it), the folder would never be listed again.
                message==kMsgFlushDirectoryChanges) return OverlayProc(hwnd,message,wp,lp);
            if (message == kMsgShellItemCreated) {
                ++reinterpret_cast<Browser*>(data)->shellHints;
                return OverlayProc(hwnd, message, wp, lp);
            }
            return DefSubclassProc(hwnd, message, wp, lp);
        }, 1, reinterpret_cast<DWORD_PTR>(this)), "provider Shell notification receiver");
        Check(SUCCEEDED(CoCreateInstance(CLSID_ExplorerBrowser, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&browser))), "provider ExplorerBrowser");
        if (listViewGroups) {
            ComPtr<IFolderViewOptions> options;
            Check(SUCCEEDED(browser.As(&options)) &&
                SUCCEEDED(options->SetFolderViewOptions(FVO_VISTALAYOUT, FVO_VISTALAYOUT)),
                "request native list-view group inspection");
        }
        RECT bounds{0, 0, 1000, 700}; FOLDERSETTINGS settings{FVM_DETAILS, FWF_NOBROWSERVIEWSTATE};
        Check(SUCCEEDED(browser->Initialize(frame, &bounds, &settings)), "provider browser initialization");
        browser->SetOptions(EBO_NOBORDER | (travelLog ? EBO_NONE : EBO_NOTRAVELLOG));
        sink = new NativeViewportEvents(state, true, true);
        Check(SUCCEEDED(browser->Advise(sink, &cookie)), "provider browser events");
    }
    void Pump() {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            // The overlay's own continuations, as its window receives them in
            // Explorer (a listing's arrival also releases a clicked folder).
            if (message.hwnd == state.hwnd && (message.message == kMsgPreparedSelection ||
                message.message == kMsgFlushDirectoryChanges || message.message == kMsgNativeCatalog ||
                message.message == kMsgDirectoryReady)) {
                OverlayProc(state.hwnd, message.message, message.wParam, message.lParam);
            }
            else { TranslateMessage(&message); DispatchMessageW(&message); }
        }
    }
    void Navigate(const std::wstring& path, int expected) {
        PIDLIST_ABSOLUTE raw = nullptr;
        Check(SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &raw, 0, nullptr)), "provider navigation PIDL");
        OwnedPidl identity(raw);
        NavigateIdentity(identity.get(), expected);
    }
    void NavigateIdentity(PCIDLIST_ABSOLUTE identity, int expected) {
        sink->navigationComplete = false;
        Check(SUCCEEDED(browser->BrowseToIDList(identity, SBSP_ABSOLUTE)), "provider browser navigation");
        Bind(expected);
    }
    void Bind(int expected) {
        int actual=-1;
        Check(Eventually([&] {
            Pump(); int count = -1;
            const bool ready=sink->navigationComplete && sink->view &&
                SUCCEEDED(sink->view->ItemCount(SVGIO_ALLVIEW, &count)) && (expected<0 ? count>0 : count == expected);
            if (ready) actual=count;
            return ready;
        }, 30000), "provider native model population");
        if (expected<0) expected=actual;
        state.folderView = sink->view;
        state.columnManager.Reset(); state.folderView.As(&state.columnManager);
        browser.As(&state.shellBrowser);
        ComPtr<IServiceProvider> services;
        if (!state.shellBrowser && SUCCEEDED(state.folderView.As(&services)))
            services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&state.shellBrowser));
        ComPtr<IObjectWithSite> site;
        if (!state.shellBrowser && SUCCEEDED(state.folderView.As(&site)))
            site->GetSite(IID_PPV_ARGS(&state.shellBrowser));
        if (!state.shellBrowser && SUCCEEDED(browser.As(&services)))
            services->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&state.shellBrowser));
        Check(bool(state.shellBrowser), "provider native browser site");
        std::wstring location;
        ComPtr<IShellFolder> folder;
        Check(GetFolderPath(state.folderView.Get(), location, folder) && IsSupportedLocation(location),
            "native provider destination was rejected as an unsupported location");
        ClearOptimisticNavigation(state); // The real native completion above confirms this binding.
        // `returning`: the navigation is a Back/Up return into an ancestor,
        // so the child it came from is revealed (off for every other test).
        const bool thisPc = IsThisPcLocation(location);
        if (state.thisPcGpu && !thisPc) LeaveThisPcView(state); // As the overlay's attach leaves This PC.
        state.thisPcGpu = thisPc; // As the overlay's attach sets it.
        ResetForNewDirectory(state, location, folder, returning, state.activeTabHost);
        state.deferColumnProviders = false; UpdateMetrics(state);
        if (state.thisPcGpu) {
            // This PC lists no directory: its rows are the projection of
            // Explorer's own items (native rows), complete once received.
            QueueNativeRows(state); // As the overlay's attach does for This PC (RefreshThisPcRows).
            const bool settled=Eventually([&] {
                Pump(); ReceiveDirectoryResults(state);
                return state.nativeRowsComplete && state.loaded && !state.directoryPending &&
                    !state.watchedChangePending && state.rootTotal == expected;
            }, 30000);
            if (!settled) std::cout<<"THIS PC MODEL expected="<<expected<<" rows="<<state.rootTotal<<" native="<<state.nativeRowsComplete
                <<" loaded="<<state.loaded<<" pending="<<state.directoryPending<<" queued="<<state.nativeRowsMessageQueued
                <<" rowsPending="<<state.nativeRowsPending<<" details="<<state.detailsViewActive<<" visible="<<state.visible
                <<" initialMode="<<state.initialModePending<<" thisPc="<<state.thisPcGpu<<" error="<<state.enumerationError<<std::endl;
            Check(settled, "This PC's rows did not settle after navigation");
            return;
        }
        auto result = WaitForComplete(*state.background, state.directoryToken);
        if (result.error!=ERROR_SUCCESS || result.entries.size()!=size_t(expected))
            std::cout<<"PROVIDER MODEL expected="<<expected<<" rows="<<result.entries.size()<<" error="<<result.error
                <<" catalog="<<state.nativeCatalogCount<<" namespace="<<bool(result.namespaceIdentities)<<std::endl;
        Check(result.error == ERROR_SUCCESS && result.entries.size() == size_t(expected), "provider GPU model population");
        PublishDirectoryResult(*state.background, std::move(result)); ReceiveDirectoryResults(state);
        const bool ready = Eventually([&] {
            Pump(); ReceiveDirectoryResults(state);
            return state.directoryWatch && !state.directoryPending && !state.namespaceCheckPending &&
                // The folder's own rows; reopened inline folders add their children.
                !state.watchedChangePending && state.loaded && state.rootTotal == expected;
        }, 30000);
        if (!ready) std::cout<<"PROVIDER SETTLE watch="<<bool(state.directoryWatch)<<" pending="<<state.directoryPending
            <<" namespaceCheck="<<state.namespaceCheckPending<<" watchedChange="<<state.watchedChangePending
            <<" loaded="<<state.loaded<<" rows="<<state.rootTotal<<"/"<<expected<<std::endl;
        Check(ready, "provider watch/model did not settle after navigation");
    }
    ~Browser() {
        CancelNativeCatalog(state);
        CancelNativeSelectionPreparation(state); CloseDirectoryWatch(state);
        UnregisterAnimationWindow(state.hwnd);
        state.validatedFolderStamp.reset();
        RestoreNativeContent(state); state.folderView.Reset(); state.folder.Reset(); state.shellBrowser.Reset();
        if (browser) { browser->Unadvise(cookie); browser->Destroy(); }
        if (sink) { sink->view.Reset(); sink->Release(); }
        browser.Reset(); Stop(state.background);
        // As the overlay's WM_NCDESTROY does: the state is detached first, then
        // releases posted to it are released before its queue goes with the
        // window. A release can deliver pending Shell reports to the window;
        // they must not reach this state, whose lane has stopped.
        SetWindowLongPtrW(state.hwnd, GWLP_USERDATA, 0);
        if (registered) UnregisterTabOverlay(frame,frame,state.hwnd);
        for (MSG pending{}; PeekMessageW(&pending,state.hwnd,kMsgReleaseShellNotify,kMsgReleaseShellNotify,PM_REMOVE);)
            SHChangeNotifyDeregister(static_cast<ULONG>(pending.wParam));
        DestroyWindow(frame);
    }
};
}

// Intentional read-only OS integration probe. The browser and selection are
// private; locate the Shell root through Windows rather than a user path.
static void TestNativeCatalogSelection() {
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    PIDLIST_ABSOLUTE raw=nullptr;
    Check(SUCCEEDED(SHGetSpecialFolderLocation(nullptr,CSIDL_DESKTOP,&raw)),"native catalog root");
    OwnedPidl root(raw);
    host.NavigateIdentity(root.get(),-1);
    Check(state.nativeCatalogCount==state.total && state.namespaceIdentities,
        "provider snapshot did not use the native catalog");
    ComPtr<IEnumIDList> items;
    Check(SUCCEEDED(state.folderView->Items(SVGIO_ALLVIEW,IID_PPV_ARGS(&items))),"native catalog enumeration");
    size_t seen=0, virtualItems=0;
    for (;;) {
        PITEMID_CHILD child=nullptr; ULONG fetched=0;
        if (items->Next(1,&child,&fetched)!=S_OK) break;
        OwnedPidl owned(child); ++seen;
        int row=-1;
        for (size_t i=0;i<state.entries.size();++i)
            if (state.entries[i].shellChild && ILIsEqual(child,state.entries[i].shellChild.get())) { row=int(i); break; }
        Check(row>=0,"native catalog item missing from GPU provider snapshot");
        SFGAOF attributes=SFGAO_FILESYSTEM;
        PCUITEMID_CHILD one[]={child};
        if (FAILED(state.folder->GetAttributesOf(1,one,&attributes)) || (attributes&SFGAO_FILESYSTEM)) continue;
        ++virtualItems;
        state.selectedFlags.Fill(0); state.selectedFlags[size_t(row)]=1;
        state.selected=state.anchor=row;
        Check(SyncNativeSelection(state),"native virtual item rejected by GPU selection");
        PidlSelection expected; expected.children.push_back(child);
        Check(VerifyNativeSelection(state,expected),"GPU virtual selection differs from native identity");
        Check(ClearNativeSelection(state),"native catalog deselection");
        Check(SUCCEEDED(state.folderView->SelectAndPositionItems(1,one,nullptr,SVSI_SELECT|SVSI_FOCUSED|SVSI_NOTAKEFOCUS)),
            "external virtual selection");
        Check(CaptureNativeSelection(state,true),"virtual native selection capture");
        WaitForPreparedSelection(state);
        Check(state.selectedFlags[size_t(row)] && !state.nativeSelectionUnsafe && !state.nativeSelectionRecoveryPending,
            "native virtual selection did not import into GPU checkbox");
    }
    Check(seen==state.entries.size(),"GPU snapshot contains items excluded by the native view");
    std::cout<<"PASS: read-only Shell root catalog equality and bidirectional selection of "<<virtualItems
        <<" virtual items; private ExplorerBrowser, no name/GUID exceptions\n";
}

static void TestRejectedProviderSelection(const std::filesystem::path& target) {
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    host.Navigate(target.wstring(),99);
    CloseDirectoryWatch(state); // Hold the last displayed snapshot while the real native model changes.
    std::vector<int> files;
    for (size_t i=0;i<state.entries.size() && files.size()<4;++i)
        if (!state.entries[i].folder) files.push_back(int(i));
    Check(files.size()==4,"stale private file fixture");
    const int stale=files[0], first=files[1], second=files[2], extra=files[3];
    state.selectedFlags.Fill(0); state.selectedFlags[size_t(first)]=state.selectedFlags[size_t(second)]=1;
    state.selected=state.anchor=second;
    Check(SyncNativeSelection(state),"prior valid selection");
    Check(DeleteFileW(state.entries[size_t(stale)].path.c_str()),"remove private stale item");
    // DefView's shared notification broker is not this fixture's completion
    // signal. Refresh the actual native model, keeping the GPU snapshot stale.
    ComPtr<IShellView> refreshed;
    Check(SUCCEEDED(state.folderView.As(&refreshed)) && SUCCEEDED(refreshed->Refresh()),
        "refresh native membership after private removal");
    Check(Eventually([&] {
        host.Pump(); int count=-1;
        return SUCCEEDED(state.folderView->ItemCount(SVGIO_ALLVIEW,&count)) && count==98;
    },30000),"native removal of private stale item");
    state.selectedFlags.Fill(0); state.selectedFlags[size_t(first)]=state.selectedFlags[size_t(second)]=1;
    state.selected=state.anchor=second;
    Check(SyncNativeSelection(state),"valid group after native removal settled");
    const auto verify=[&](size_t count) {
        int actual=-1; state.folderView->ItemCount(SVGIO_SELECTION,&actual);
        if (actual!=int(count) || state.nativeSelectionRecoveryPending || state.nativeSelectionUnsafe || state.selectedFlags[size_t(stale)])
            std::cout<<"REJECT expected="<<count<<" native="<<actual<<" gpu="<<std::count(state.selectedFlags.begin(),state.selectedFlags.end(),1)
                <<" unsafe="<<state.nativeSelectionUnsafe<<" recovery="<<state.nativeSelectionRecoveryPending<<" stale="<<int(state.selectedFlags[size_t(stale)])
                <<" rows="<<state.total<<" pending="<<state.directoryPending<<std::endl;
        Check(actual==int(count) && !state.nativeSelectionRecoveryPending && !state.nativeSelectionUnsafe &&
            !state.selectedFlags[size_t(stale)],"invalid item cleared valid selections or remained checked");
        int focused=-1; PITEMID_CHILD focusedChild=nullptr, gpuChild=nullptr;
        Check(SUCCEEDED(state.folderView->GetFocusedItem(&focused)) &&
            SUCCEEDED(state.folderView->Item(focused,&focusedChild)) &&
            SUCCEEDED(EntryChildPidl(state,state.entries[size_t(state.selected)],&gpuChild)),"focus after rejecting stale item");
        OwnedPidl nativeFocus(focusedChild), gpuFocus(gpuChild);
        Check(ILIsEqual(nativeFocus.get(),gpuFocus.get()),"rejected target left native and GPU caret on different items");
        for (size_t i=0;i<state.entries.size();++i) if (state.selectedFlags[i]) {
            OwnedPidl child; PITEMID_CHILD item=nullptr;
            Check(SUCCEEDED(EntryChildPidl(state,state.entries[i],&item)),"valid private selection identity");
            child.reset(item); DWORD flags=0;
            Check(SUCCEEDED(state.folderView->GetSelectionState(item,&flags)) && (flags&SVSI_SELECT),
                "valid GPU selection missing from native view after rejection");
        }
    };
    // A plain rejected click must also retain the preceding valid group.
    state.selectedFlags.Fill(0); state.selectedFlags[size_t(stale)]=1;
    state.selected=state.anchor=stale;
    Check(SyncNativeSelection(state),"reject stale single target"); verify(2);
    Check(state.selectedFlags[size_t(first)] && state.selectedFlags[size_t(second)],"plain rejection lost preceding group");
    state.selectedFlags[size_t(stale)]=state.selectedFlags[size_t(extra)]=1;
    state.selected=state.anchor=stale;
    Check(SyncNativeSelection(state),"reject stale additive target"); verify(3);
    state.selectedFlags.Fill(0);
    for (size_t i=0;i<70;++i) state.selectedFlags[i]=1;
    state.selected=state.anchor=stale;
    Check(SyncNativeSelection(state) && state.pendingNativeSelection,"prepare stale bulk target");
    int before=-1; state.folderView->ItemCount(SVGIO_SELECTION,&before);
    Check(before==0,"native commands could still target the preceding set during bulk preparation");
    WaitForPreparedSelection(state); verify(69);
    std::cout<<"PASS: real private-file removal rejects only stale single/additive/bulk targets and clears prior native selection before preparation\n";
}

static void TestProviderSelection(const std::wstring& fixture) {
    ModifierFixture::Session modifiers;
    const auto root = std::filesystem::path(fixture) / L"provider-selection";
    std::filesystem::create_directory(root);
    {
        ComPtr<IShellFolder> folder;
        ComPtr<IShellItem> item;
        Check(SUCCEEDED(BindDirectoryProvider(root.wstring(),folder,nullptr,&item)) && item,
            "provider binding did not retain its Shell item");
        Check(_wcsicmp(DirectoryProviderPath(item.Get(),{}).c_str(),root.c_str())==0 &&
            PlainFilesystemProvider(folder.Get(),item.Get(),root.wstring()),
            "private filesystem provider path differs from its directory");
        Check(DirectoryProviderPath(nullptr,root.wstring())==root.wstring(),
            "unavailable provider item lost the watch path fallback");
    }
    const auto archive = root / L"private.zip";
    const auto target = root / L"target";
    const auto alias = root / L"alias";
    ProviderSelectionFixture::Zip(archive);
    ProviderSelectionFixture::DiskAndAlias(target, alias);
    for (const auto& path : {archive, alias, target}) {
        ProviderSelectionFixture::Browser host;
        auto& state = host.state;
        FocusFixture::Session focus(host.frame, state.hwnd);
        host.Navigate(path.wstring(), 99);
        PIDLIST_ABSOLUTE boundRoot=nullptr;
        Check(SUCCEEDED(SHGetIDListFromObject(state.folder.Get(),&boundRoot)) && boundRoot,
            "native provider root capture");
        OwnedPidl nativeRoot(boundRoot);
        Check(state.directoryFolderIdentity && PidlBytesEqual(nativeRoot.get(),state.directoryFolderIdentity.get()),
            "directory/watch/selection workers did not retain their native provider binding");
        const bool provider = path != target;
        Check(bool(state.namespaceIdentities) == provider &&
            bool(state.entries.front().shellIdentity) == provider, "provider row identity authority");
        const auto generation = state.directoryToken;
        const auto await = [&] {
            Check(Eventually([&] { host.Pump(); return !state.pendingNativeSelection; }, 30000),
                "provider selection preparation stalled");
        };
        const auto verify = [&](const std::vector<int>& rows) {
            int count = -1; state.folderView->ItemCount(SVGIO_SELECTION, &count);
            Check(count == int(rows.size()) && !state.nativeSelectionUnsafe && !state.nativeSelectionRecoveryPending &&
                !state.nativeSelectionImportPending && !state.directoryPending && state.directoryToken == generation,
                "provider selection echo became unsafe or refreshed the item list");
            for (int i = 0; i < state.total; ++i)
                Check(bool(state.selectedFlags[i]) == (std::find(rows.begin(), rows.end(), i) != rows.end()),
                    "provider native echo selected a different GPU item");
            if (!rows.empty()) Check(state.selected == rows.back(), "provider focused child did not map to its GPU row");
        };
        const auto echo = [&](const std::vector<int>& rows) {
            const bool captured = CaptureNativeSelection(state, true);
            if (!captured) {
                int actual = -1; state.folderView->ItemCount(SVGIO_SELECTION, &actual);
                std::cout << "PROVIDER CAPTURE kind=" << (path == archive ? "archive" : provider ? "delegated" : "ordinary")
                    << " expected=" << rows.size() << " actual=" << actual << " mode=" << state.layoutNativeMode
                    << " unsafe=" << state.nativeSelectionUnsafe << " recovery=" << state.nativeSelectionRecoveryPending
                    << " restore=" << NativeSelectionRestorePending(state) << " command=" << state.nativeFileCommandDepth
                    << " pending=" << state.pendingNativeSelection << std::endl;
            }
            Check(captured, "provider selection echo capture failed"); await(); verify(rows);
        };
        const auto commit = [&](const std::vector<int>& rows) {
            state.selectedFlags.Fill(0);
            for (int row : rows) state.selectedFlags[row] = 1;
            state.selected = state.anchor = rows.empty() ? -1 : rows.back();
            Check(SyncNativeSelection(state), "provider GPU-to-native selection failed"); await();
            echo(rows);
        };
        const auto menu = [&](int row) {
            MenuFixture::Session tracking(state.hwnd);
            RECT bounds{}; GetWindowRect(state.hwnd, &bounds);
            const POINT point{bounds.left, bounds.bottom};
            ContextMenu(state, row, point); await();
            if (MenuFixture::calls != 1 || MenuFixture::target != state.nativeHwnd || state.nativeSelectionRecoveryPending)
                std::cout << "PROVIDER MENU kind=" << (path == archive ? "archive" : provider ? "delegated" : "ordinary")
                    << " row=" << row << " selected=" << std::count(state.selectedFlags.begin(), state.selectedFlags.end(), 1)
                    << " mode=" << state.layoutNativeMode << " calls=" << MenuFixture::calls << " items=" << MenuFixture::items
                    << " unsafe=" << state.nativeSelectionUnsafe << " pending=" << state.pendingNativeSelection
                    << " recovery=" << state.nativeSelectionRecoveryPending << std::endl;
            Check(MenuFixture::calls == 1 && MenuFixture::target == state.nativeHwnd &&
                MenuFixture::source == reinterpret_cast<WPARAM>(state.nativeHwnd) &&
                MenuFixture::menuPoint.x == point.x && MenuFixture::menuPoint.y == point.y &&
                !state.nativeSelectionRecoveryPending,
                "context-menu request did not reach the selected native view with its mouse position");
        };
        const auto external = [&](const std::vector<int>& rows) {
            Check(ClearNativeSelection(state), "provider external deselection");
            for (int row : rows) {
                OwnedPidl child;
                PITEMID_CHILD raw = nullptr;
                Check(SUCCEEDED(EntryChildPidl(state, state.entries[row], &raw)) && raw, "external provider child");
                child.reset(raw);
                PCUITEMID_CHILD children[]{child.get()};
                Check(SUCCEEDED(state.folderView->SelectAndPositionItems(1, children, nullptr,
                    SVSI_SELECT | SVSI_FOCUSED | SVSI_NOTAKEFOCUS)), "external provider selection");
            }
            echo(rows);
        };
        int unicode = -1, folder = -1;
        for (int i = 0; i < state.total; ++i) {
            if (state.entries[i].name.starts_with(L"caf")) unicode = i;
            if (state.entries[i].folder) folder = i;
        }
        Check(unicode >= 0 && folder >= 0, "provider Unicode/folder fixtures");
        for (const auto mode : {FVM_DETAILS, FVM_LIST, FVM_ICON}) {
            Check(SUCCEEDED(state.folderView->SetViewModeAndIconSize(mode, 48)), "provider native view mode");
            host.Pump();
            state.rtlLayout = mode == FVM_LIST;
            state.gridView = mode == FVM_ICON; state.columnsView = mode == FVM_DETAILS;
            state.layoutNativeMode = mode; UpdateMetrics(state);
            commit({0}); menu(0);
            modifiers.keys[VK_SHIFT] = 0x80; menu(0); modifiers.keys[VK_SHIFT] = 0;
            for (int repeat = 0; repeat < 3; ++repeat) echo({0});
            if (provider) {
                Check(CaptureNativeSelection(state, true) && state.pendingNativeSelection,
                    "provider context menu preparation fixture");
                MenuFixture::Session tracking(state.hwnd);
                modifiers.keys[VK_SHIFT] = 0x80;
                ContextMenu(state, 0, POINT{-123, 456});
                Check(!MenuFixture::calls && state.pendingSelectionContextMenu,
                    "pending native selection opened a stale menu");
                modifiers.keys[VK_SHIFT] = 0; await();
                Check(MenuFixture::calls == 1 && MenuFixture::target == state.nativeHwnd &&
                    MenuFixture::menuPoint.x == -123 && MenuFixture::menuPoint.y == 456,
                    "deferred native menu lost its selection/position or emulated a released modifier");
                verify({0});
            }
            commit({unicode}); menu(unicode);
            commit({folder}); menu(folder);
            commit({0, 1}); menu(1);
            external({2, 3}); menu(3);
            std::vector<int> bulk, changed;
            for (int i = 0; i < 70; ++i) { bulk.push_back(i); changed.push_back(i + 20); }
            commit(bulk); menu(bulk.back());
            external(changed); menu(changed.back());
            external({});
            for (bool shift : {false, true}) {
                modifiers.keys[VK_SHIFT] = shift ? 0x80 : 0;
                MenuFixture::Session tracking(state.hwnd);
                BackgroundContextMenu(state, POINT{0, 0});
                Check(MenuFixture::calls == 1 && MenuFixture::target == state.nativeHwnd,
                    "folder background request bypassed the native window handler");
            }
            modifiers.keys[VK_SHIFT] = 0;
        }
        std::cout << "PROVIDER SELECTION kind=" << (path == archive ? "archive" : provider ? "delegated filesystem" : "ordinary filesystem")
            << " rows=" << state.total << " modes=Details/List/grid single/multiple/70-item external/echo/menu passed\n";
    }
    TestNativeCatalogSelection();
    TestRejectedProviderSelection(target);
    SetFileAttributesW(alias.c_str(), FILE_ATTRIBUTE_NORMAL);
    SetFileAttributesW((alias / L"desktop.ini").c_str(), FILE_ATTRIBUTE_NORMAL);
    Check(std::filesystem::weakly_canonical(root).parent_path() ==
        std::filesystem::weakly_canonical(std::filesystem::path(fixture)), "provider cleanup escaped its private fixture");
    Check(ReleasePrivateFixture(root), "provider selection fixture cleanup did not settle");
    std::cout << "PASS: real provider and filesystem selection/focus, repeated echoes, external selection, Unicode, folders, bulk groups and GPU context menus; no popup or commands\n";
}

// A server's share list (\\localhost) through the Shell's own network folder.
// That folder cannot compare its items (CompareIDs answers E_NOTIMPL), so
// Explorer's view never found a share by its ID: a double-click opened
// nothing and a right-click showed the background menu. Needs a share on
// this machine; with none it reports so and checks nothing.
static void TestNetworkShareOpens(const std::wstring&) {
    ProviderSelectionFixture::Browser host{true};
    auto& s=host.state;
    PIDLIST_ABSOLUTE raw=nullptr;
    if(FAILED(SHParseDisplayName(L"\\\\localhost",nullptr,&raw,0,nullptr))) { std::cout<<"PASS: no network folder\n"; return; }
    OwnedPidl server(raw);
    host.NavigateIdentity(server.get(),-1);
    int share=-1;
    for(int i=0;i<s.total && share<0;++i) if(s.entries[size_t(i)].folder) share=i;
    if(share<0) { std::cout<<"PASS: no share on this machine\n"; return; }
    PITEMID_CHILD child=nullptr;
    Check(SUCCEEDED(EntryChildPidl(s,s.entries[size_t(share)],&child)) && child,"share row has no Shell item");
    OwnedPidl owned(child);
    STRRET name{}; wchar_t expected[MAX_PATH]{};
    Check(SUCCEEDED(s.folder->GetDisplayNameOf(child,SHGDN_FORPARSING,&name)) &&
        SUCCEEDED(StrRetToBufW(&name,child,expected,ARRAYSIZE(expected))),"share parsing name");
    ComPtr<IShellView> view;
    Check(SUCCEEDED(s.folderView.As(&view)) && SUCCEEDED(view->GetWindow(&s.nativeHwnd)),"share list native view");
    // The click's selection reaches Explorer's view (the right-click menu
    // and the default command act on it).
    Select(s,share,false);
    Check(SyncNativeSelection(s),"the share's selection was not applied to Explorer's view");
    int selected=0;
    Check(SUCCEEDED(s.folderView->ItemCount(SVGIO_SELECTION,&selected)) && selected==1,
        "Explorer's view did not select the clicked share");
    // Double-click: Explorer's default command opens the share.
    host.sink->navigationComplete=false;
    Open(s,share);
    Check(Eventually([&]{host.Pump(); return host.sink->navigationComplete;},30000),"double-click did not open the share");
    std::wstring location; ComPtr<IShellFolder> folder;
    Check(GetFolderPath(host.sink->view.Get(),location,folder),"opened share location");
    PIDLIST_ABSOLUTE opened=nullptr; wchar_t* parsed=nullptr;
    ComPtr<IPersistFolder2> persist;
    const bool read=SUCCEEDED(folder.As(&persist)) && SUCCEEDED(persist->GetCurFolder(&opened)) &&
        SUCCEEDED(SHGetNameFromIDList(opened,SIGDN_DESKTOPABSOLUTEPARSING,&parsed));
    const bool arrived=read && !_wcsicmp(parsed,expected);
    CoTaskMemFree(parsed); CoTaskMemFree(opened);
    Check(arrived,"double-click opened another folder than the share");
    std::cout<<"PASS: network share opens\n";
}

// Issue 56: the mod's listing can hold a file Explorer's view has not listed
// (a file made on an SSHFS mount sends no change report). A real file is made
// after both listed the folder, and only the mod rescans before the click.
// Clicking its row must select it in Explorer's view too: the view re-lists
// its folder once (as F5 does) and the selection is applied when the view
// reports the listing done.
static void TestUnlistedNativeSelection(const std::wstring& fixture) {
    const auto root=JoinPath(fixture,L"unlisted-native-selection");
    std::filesystem::create_directory(root);
    const auto make=[](const std::wstring& path) {
        HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
            nullptr,CREATE_NEW,0,nullptr);
        Check(file!=INVALID_HANDLE_VALUE,"unlisted selection fixture file"); CloseHandle(file);
    };
    make(JoinPath(root,L"existing.txt"));
    ProviderSelectionFixture::Browser host;
    auto& state=host.state;
    FocusFixture::Session focus(host.frame,state.hwnd);
    host.Navigate(root,1);
    ComPtr<IShellView> shellView;
    Check(SUCCEEDED(state.folderView.As(&shellView)) && SUCCEEDED(shellView->GetWindow(&state.nativeHwnd)),"native view window");
    Check(AttachShellSelectionEvents(state,nullptr) && state.selectionEventCookie,"Explorer's view events");
    const auto created=JoinPath(root,L"remote.txt");
    make(created);
    // Only the mod's own rescan lists the file; nothing is pumped, so
    // Explorer's view still holds its old item set.
    QueueDirectoryRefresh(state,true);
    auto result=WaitForComplete(*state.background,state.directoryToken);
    PublishDirectoryResult(*state.background,std::move(result));
    ReceiveDirectoryResults(state);
    StopRowTransition(state);
    const int row=GpuRowForNativePath(state,created);
    int nativeItems=-1;
    state.folderView->ItemCount(SVGIO_ALLVIEW,&nativeItems);
    Check(row>=0 && state.rootTotal==2,"the mod's rescan did not list the new file");
    Check(nativeItems==1,"precondition: Explorer's view already listed the new file");
    SelectWithModifiers(state,row,false,false);
    // Completion, not time: the overlay's own messages (Explorer's view
    // events included) until the mod has no selection or listing work left.
    const auto pump=[&] {
        for(MSG m{}; PeekMessageW(&m,nullptr,0,0,PM_REMOVE);) {
            if(m.hwnd==state.hwnd && m.message>=WM_APP) OverlayProc(m.hwnd,m.message,m.wParam,m.lParam);
            else { TranslateMessage(&m); DispatchMessageW(&m); }
        }
        ReceiveDirectoryResults(state);
    };
    const auto idle=[&] {
        return !state.nativeSelectionRefreshPending && !state.pendingNativeSelection &&
            !state.nativeSelectionImportPending && !state.nativeSelectionAwaitingRefresh &&
            !state.nativeSelectionRecoveryPending && !state.directoryPending && !state.watchedChangePending;
    };
    Check(Eventually([&] { pump(); return idle(); },30000),"the selection work did not settle");
    const int now=GpuRowForNativePath(state,created);
    int nativeSelected=-1;
    state.folderView->ItemCount(SVGIO_SELECTION,&nativeSelected);
    Check(now>=0 && state.selectedFlags[size_t(now)] && state.selected==now,"the clicked new row lost its selection");
    Check(nativeSelected==1 && !state.nativeSelectionLagging,"Explorer's view does not hold the clicked new file");
    ComPtr<IShellItemArray> items; ComPtr<IShellItem> item; PWSTR path=nullptr;
    Check(SUCCEEDED(state.folderView->GetSelection(FALSE,&items)) && items &&
        SUCCEEDED(items->GetItemAt(0,&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path)),
        "native selection identity");
    const bool same=!_wcsicmp(path,created.c_str()); CoTaskMemFree(path);
    Check(same,"Explorer selected a different file than the clicked row");
    std::cout<<"PASS: unlisted native selection\n";
}
