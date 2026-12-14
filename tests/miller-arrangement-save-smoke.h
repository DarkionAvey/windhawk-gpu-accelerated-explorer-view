// A column's Sort by / Group by saved in its folder's view state: written as
// Explorer writes it (Sort as REG_BINARY), off Explorer's window thread, in
// the order chosen, kept when the tab closes; and read back by a later column
// of that folder. ViewStateFixture holds the bags (the user's hive is never
// written) and converts values as the real bag does.
namespace MillerArrangementSave {
using namespace MillerParity;
// Explorer's bag for a folder of type General items (the private fixture
// folders have no other type).
inline std::wstring GenericBag() {
    wchar_t id[40]{};
    StringFromGUID2(FOLDERTYPEID_Generic, id, ARRAYSIZE(id));
    return std::wstring(L"Shell\\") + id;
}
// Explorer's Sort layout: a 16-byte header, the column count, then each
// column's PROPERTYKEY and direction (1 ascending, -1 descending).
inline std::vector<BYTE> SortBytes(const std::vector<SORTCOLUMN>& columns) {
    std::vector<BYTE> bytes(16, 0);
    const DWORD count = DWORD(columns.size());
    bytes.insert(bytes.end(), reinterpret_cast<const BYTE*>(&count), reinterpret_cast<const BYTE*>(&count) + sizeof(count));
    for (const auto& column : columns) {
        bytes.insert(bytes.end(), reinterpret_cast<const BYTE*>(&column.propkey),
            reinterpret_cast<const BYTE*>(&column.propkey) + sizeof(PROPERTYKEY));
        const int direction = column.direction == SORT_DESCENDING ? -1 : 1;
        bytes.insert(bytes.end(), reinterpret_cast<const BYTE*>(&direction), reinterpret_cast<const BYTE*>(&direction) + sizeof(direction));
    }
    return bytes;
}
inline SharedPidl Identity(const std::wstring& path) {
    PIDLIST_ABSOLUTE parsed = nullptr;
    Check(SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &parsed, 0, nullptr)) && parsed,
        "PRECONDITION: the folder has no Shell identity");
    return SharedPidl(parsed, TaskMemDeleter{});
}
// The column's folder as its menu passes it (ApplyMillerSortChoice).
inline SharedPidl ColumnFolder(ViewState& s, size_t column) {
    ColumnBinding bound(s, column, true);
    const auto folder = MillerPaneIdentity(s);
    Check(bool(folder), "PRECONDITION: the column has no folder identity");
    return folder;
}
inline DWORD Number(ViewStateFixture::Session& bags, PCIDLIST_ABSOLUTE folder, const wchar_t* name) {
    VARIANT value; DWORD number = 0;
    if (bags.Stored(folder, GenericBag().c_str(), name, value) && SUCCEEDED(VariantChangeType(&value, &value, 0, VT_UI4)))
        number = value.ulVal;
    VariantClear(&value);
    return number;
}
inline std::wstring Text(ViewStateFixture::Session& bags, PCIDLIST_ABSOLUTE folder, const wchar_t* name) {
    VARIANT value; std::wstring text;
    if (bags.Stored(folder, GenericBag().c_str(), name, value) && value.vt == VT_BSTR && value.bstrVal) text = value.bstrVal;
    VariantClear(&value);
    return text;
}
inline std::wstring Fmtid(const PROPERTYKEY& key) {
    wchar_t id[40]{};
    StringFromGUID2(key.fmtid, id, ARRAYSIZE(id));
    return id;
}
// The bag holds this arrangement exactly as Explorer stores it.
inline void CheckSaved(ViewStateFixture::Session& bags, PCIDLIST_ABSOLUTE folder,
                       const std::vector<SORTCOLUMN>& sort, const PROPERTYKEY* group, bool groupAscending) {
    std::vector<BYTE> bytes;
    Check(bags.Binary(folder, GenericBag().c_str(), L"Sort", bytes), "the column's sort was not saved as binary data");
    Check(bytes == SortBytes(sort), "the saved sort does not hold the chosen columns in Explorer's layout");
    if (group) {
        Check(Number(bags, folder, L"GroupView") == 0xFFFFFFFF, "the saved grouping is not switched on");
        Check(!_wcsicmp(Text(bags, folder, L"GroupByKey:FMTID").c_str(), Fmtid(*group).c_str()) &&
            Number(bags, folder, L"GroupByKey:PID") == group->pid, "the saved grouping has another key");
        Check(Number(bags, folder, L"GroupByDirection") == (groupAscending ? 1u : 0xFFFFFFFFu),
            "the saved grouping has another direction");
    } else Check(Number(bags, folder, L"GroupView") == 0, "the grouping is still saved after Group by (None)");
}
// The folder opened as a later column of its parent in a new view, as after
// Explorer is opened again.
struct Reopened {
    Live live;
    explicit Reopened(const std::wstring& root) : live(root, ListedCount(root)) {
        PresentList(live);
        const int row = Row(live.state, 0, L"alpha");
        Check(row >= 0, "PRECONDITION: the folder is not listed in its parent's column");
        OpenMillerFolder(live.state, 0, row);
        live.Settle("the reopened column did not list");
        Check(live.state.miller.columns.size() == 2, "PRECONDITION: the folder did not open as a column");
    }
};
}

// A column's Sort by and Group by are saved as Explorer saves them, by the
// tab's names lane (not Explorer's window thread), and a later column of the
// same folder opens with them.
static void TestMillerArrangementSaved(const std::wstring& fixture) {
    using namespace MillerArrangementSave;
    ViewStateFixture::Session bags;
    Pair pair(fixture, L"miller-arrangement-saved");
    auto& s = pair.nested.state;
    const auto folder = ColumnFolder(s, 1);
    const std::vector<SORTCOLUMN> sort{{PKEY_Size, SORT_DESCENDING}, {PKEY_ItemNameDisplay, SORT_DESCENDING}};
    ShellGroupSpec grouping; grouping.enabled = true; grouping.key = PKEY_ItemTypeText; grouping.ascending = false;
    ApplyMillerArrangement(s, folder, pair.Scope(), sort, grouping);
    // The names lane saves before it lists the column again.
    pair.nested.Settle("the column's arrangement did not complete");
    CheckSaved(bags, folder.get(), sort, &PKEY_ItemTypeText, false);
    const auto writers = bags.Writers();
    Check(!writers.empty(), "PRECONDITION: nothing was written");
    Check(std::none_of(writers.begin(), writers.end(), [](DWORD id) { return id == GetCurrentThreadId(); }),
        "the arrangement was saved on Explorer's window thread");
    {
        Regression::Scope scope("reopened");
        Reopened again(pair.root);
        ColumnBinding bound(again.live.state, 1, true);
        const auto& shown = again.live.state.displayedSort;
        Check(shown.explicitOrder && SameKey(shown.key, PKEY_Size) && shown.direction == SORT_DESCENDING,
            "a later column of the folder did not open with its saved sort");
        const auto& group = again.live.state.displayedGrouping;
        Check(group.enabled && SameKey(group.key, PKEY_ItemTypeText) && !group.ascending && !again.live.state.sections.empty(),
            "a later column of the folder did not open with its saved grouping");
    }
    // Group by (None) is saved too: the folder opens ungrouped again.
    ApplyMillerArrangement(s, folder, pair.Scope(), sort, ShellGroupSpec{});
    pair.nested.Settle("the column's ungrouping did not complete");
    CheckSaved(bags, folder.get(), sort, nullptr, true);
    {
        Regression::Scope scope("reopened ungrouped");
        Reopened again(pair.root);
        ColumnBinding bound(again.live.state, 1, true);
        Check(!again.live.state.displayedGrouping.enabled && again.live.state.sections.empty(),
            "a later column of the folder opened grouped after Group by (None)");
    }
    std::cout << "PASS: a column's Sort by and Group by are saved as Explorer saves them, off its window thread, and reopen with the folder\n";
}

// Quick choices in one column are saved in the order they were made, and a
// choice made just before the tab closes is still saved.
static void TestMillerArrangementSaveOrder(const std::wstring& fixture) {
    using namespace MillerArrangementSave;
    ViewStateFixture::Session bags;
    Pair pair(fixture, L"miller-arrangement-order");
    auto& s = pair.nested.state;
    const auto folder = ColumnFolder(s, 1);
    ShellGroupSpec byType; byType.enabled = true; byType.key = PKEY_ItemTypeText; byType.ascending = true;
    const std::vector<SORTCOLUMN> size{{PKEY_Size, SORT_ASCENDING}, {PKEY_ItemNameDisplay, SORT_ASCENDING}};
    const std::vector<SORTCOLUMN> date{{PKEY_DateModified, SORT_DESCENDING}, {PKEY_ItemNameDisplay, SORT_DESCENDING}};
    const std::vector<SORTCOLUMN> name{{PKEY_ItemNameDisplay, SORT_DESCENDING}};
    // Three choices before any of them is saved.
    ApplyMillerArrangement(s, folder, pair.Scope(), size, byType);
    ApplyMillerArrangement(s, folder, pair.Scope(), date, ShellGroupSpec{});
    ApplyMillerArrangement(s, folder, pair.Scope(), name, byType);
    pair.nested.Settle("the column's arrangements did not complete");
    CheckSaved(bags, folder.get(), name, &PKEY_ItemTypeText, true);
    {
        Regression::Scope scope("closing");
        std::shared_ptr<TabBackground> work;
        {
            Reopened closing(pair.root);
            const auto closingFolder = ColumnFolder(closing.live.state, 1);
            work = closing.live.state.background;
            ApplyMillerArrangement(closing.live.state, closingFolder, closing.live.state.miller.columns[1].scope,
                date, ShellGroupSpec{});
        } // The view closes at once; its tab stops.
        work->Join(); // The tab's lanes have finished.
        CheckSaved(bags, folder.get(), date, nullptr, true);
    }
    std::cout << "PASS: a column's arrangement choices are saved in order, and the last one survives the tab closing\n";
}

// Explorer's saved grouping applies to a column even when the folder's saved
// sort is missing or cannot be read (as a sort saved by 1.1.33 and earlier:
// a string); the column then lists by name, as Explorer does.
static void TestMillerSavedGroupingWithoutSort(const std::wstring& fixture) {
    using namespace MillerArrangementSave;
    ViewStateFixture::Session bags;
    const auto root = MakeParityTree(fixture, L"miller-saved-grouping");
    const auto folder = Identity(JoinPath(root, L"alpha"));
    const auto bag = GenericBag();
    bags.Number(folder.get(), bag.c_str(), L"GroupView", 0xFFFFFFFF);
    bags.Text(folder.get(), bag.c_str(), L"GroupByKey:FMTID", Fmtid(PKEY_ItemTypeText).c_str());
    bags.Number(folder.get(), bag.c_str(), L"GroupByKey:PID", PKEY_ItemTypeText.pid);
    bags.Number(folder.get(), bag.c_str(), L"GroupByDirection", 1);
    MillerOn miller;
    const auto check = [&](const char* what) {
        Regression::Scope scope(what);
        Reopened column(root);
        ColumnBinding bound(column.live.state, 1, true);
        const auto& group = column.live.state.displayedGrouping;
        Check(group.enabled && SameKey(group.key, PKEY_ItemTypeText) && group.ascending && !column.live.state.sections.empty(),
            "the folder's saved grouping was not applied to its column");
        const auto& shown = column.live.state.displayedSort;
        Check(!shown.explicitOrder || SameKey(shown.key, PKEY_ItemNameDisplay),
            "a column without a readable saved sort is not listed by name");
    };
    check("no saved sort");
    bags.Text(folder.get(), bag.c_str(), L"Sort", L"");
    check("unreadable saved sort");
    std::cout << "PASS: a folder's saved grouping applies to its column when the saved sort is missing or unreadable\n";
}

// A column's regrouping motion ends when the presentation lane finished it:
// hover motion in that column animates again, and the column no longer keeps
// frames running.
static void TestMillerColumnHoverAfterRegroup(const std::wstring& fixture) {
    using namespace MillerParity;
    Pair pair(fixture, L"miller-hover-regroup");
    auto& s = pair.nested.state;
    for (auto& column : s.miller.columns) column.motionStarted = {};
    const bool animate = g_animateHover.exchange(true);
    // As in Explorer, the lane composes the view: the test view's own target
    // (made by the fixture on this thread) is released first.
    DropTarget(s);
    Check(StartPresentation(s),"PRECONDITION: presentation lane startup");
    SubmitPresentation(s);
    PresentationFixture::Await(s, [](const auto& r) { return r.accepted; });
    ConsumePresentation(s);
    ShellGroupSpec grouping; grouping.enabled = true; grouping.key = PKEY_ItemTypeText; grouping.ascending = true;
    ApplyMillerArrangement(s, nullptr, pair.Scope(), {SORTCOLUMN{PKEY_ItemNameDisplay, SORT_ASCENDING}}, grouping);
    pair.nested.Settle("the column's grouping did not complete");
    unsigned long long revision = 0;
    {
        ColumnBinding bound(s, 1, true);
        Check(s.rowTransitionActive && s.displayedGrouping.enabled, "PRECONDITION: the column's regrouping has no motion");
        revision = s.rowSceneRevision;
    }
    // The lane's own completion of the column's motion.
    const auto scope = pair.Scope();
    const auto column = [&](const PresentationReceipt& r) -> const PresentationReceipt::ColumnRows* {
        for (const auto& c : r.columnRows) if (c.scope == scope && c.revision == revision) return &c;
        return nullptr;
    };
    SubmitPresentation(s);
    // The lane's first acceptance of this revision already reports the
    // column (moving or finished): without it the window thread can never
    // learn that the column's motion ended.
    const auto first = PresentationFixture::Await(s, [](const auto& r) { return r.accepted; });
    Check(column(*first) != nullptr,
        "the lane does not report the column's regrouping motion to Explorer's window thread");
    // Then the lane's own completion of that motion.
    PresentationFixture::Await(s, [&](const PresentationReceipt& r) {
        const auto* c = column(r);
        return c && !c->rows;
    });
    ConsumePresentation(s);
    {
        ColumnBinding bound(s, 1, true);
        Check(!s.rowTransitionActive, "the column's regrouping motion did not end with the lane's");
        Check(s.total > 1, "PRECONDITION: the column has too few rows to hover");
        s.visible = true; s.detailsViewActive = true;
        BeginHoverTransition(s, 0, true);
        BeginHoverTransition(s, 1, true);
        const bool hovering = s.hoverAnimationActive;
        StopHoverAnimation(s);
        Check(hovering, "hover motion did not animate in a column after it regrouped");
    }
    Check(!MillerListsAnimating(s), "a regrouped column keeps frames running after its motion ended");
    ReleasePresentation(s, false);
    g_animateHover = animate;
    std::cout << "PASS: a column's regrouping motion ends with the lane's, and hover in it animates again\n";
}

// A column whose saved order needs the Shell's providers (Size) opens in a
// This PC tab, which never starts its layout lane for itself: the column
// starts it, and lists in its saved order. ViewStateFixture gives the folders
// on the way empty bags (listed by name); only the fixture folder has a
// saved sort.
static void TestMillerColumnStartsLayoutLane(const std::wstring& fixture) {
    using namespace MillerArrangementSave;
    ViewStateFixture::Session bags;
    const auto root = MakeParityTree(fixture, L"miller-column-layout-lane");
    wchar_t longPath[MAX_PATH * 2]{};
    Check(GetLongPathNameW(JoinPath(root, L"alpha").c_str(), longPath, ARRAYSIZE(longPath)) > 0,
        "PRECONDITION: the fixture's long path");
    const std::wstring target = longPath;
    const auto folder = Identity(target);
    bags.Bytes(folder.get(), GenericBag().c_str(), L"Sort",
        SortBytes({{PKEY_Size, SORT_DESCENDING}, {PKEY_ItemNameDisplay, SORT_DESCENDING}}));
    MillerOn miller;
    // This PC's own Shell ID (FOLDERID_ComputerFolder), not a fixed string.
    PIDLIST_ABSOLUTE computer = nullptr;
    Check(SUCCEEDED(SHGetKnownFolderIDList(FOLDERID_ComputerFolder, 0, nullptr, &computer)) && computer,
        "PRECONDITION: This PC");
    OwnedPidl computerId(computer);
    PWSTR parsing = nullptr;
    Check(SUCCEEDED(SHGetNameFromIDList(computer, SIGDN_DESKTOPABSOLUTEPARSING, &parsing)) && parsing,
        "PRECONDITION: This PC's parsing name");
    const std::wstring thisPc = parsing; CoTaskMemFree(parsing);
    // The way to the fixture runs through the user's profile, whose folders
    // (AppData) may be hidden: show hidden items in this process only, so the
    // walk does not depend on them. Windows' own setting is not changed.
    StyleFixture::Session style; StyleFixture::showHidden = true;
    InlineLive::Live live(thisPc, -1);
    auto& s = live.state;
    Check(s.thisPcGpu, "PRECONDITION: This PC did not open as This PC");
    Check(s.visibility.showHidden, "PRECONDITION: the view does not show hidden items in this process");
    FOLDERSETTINGS list{FVM_LIST, FWF_NOBROWSERVIEWSTATE};
    Check(SUCCEEDED(live.host.browser->SetFolderSettings(&list)) && s.folderView &&
        SUCCEEDED(s.folderView->SetCurrentViewMode(FVM_LIST)), "PRECONDITION: This PC's view takes List");
    RefreshNativeViewMode(s, true); ApplyNativePresentation(s); FinishColumnTransition(s); StopRowTransition(s);
    Check(MillerLayout(s), "PRECONDITION: List did not present Miller columns in This PC");
    Check(!s.background || !s.background->layout.thread, "PRECONDITION: This PC started its layout lane");
    const auto rowIn = [&](size_t column, const std::wstring& path) {
        ColumnBinding bound(s, column, true);
        for (int i = 0; i < s.total && size_t(i) < s.entries.size(); ++i)
            if (!_wcsicmp(s.entries[size_t(i)].path.c_str(), path.c_str())) return i;
        return -1;
    };
    // The drive, each folder on the way, then the fixture folder.
    std::vector<std::wstring> way{target.substr(0, 3)};
    for (size_t slash = target.find(L'\\', 3); ; slash = target.find(L'\\', slash + 1)) {
        way.push_back(target.substr(0, slash));
        if (slash == std::wstring::npos) break;
    }
    for (size_t c = 0; c < way.size(); ++c) {
        const int row = rowIn(c, way[c]);
        if (row < 0) { ColumnBinding b(s, c, true); std::wcout << L"WAY missing " << way[c] << L" column=" << c << L" rows=" << s.entries.size() << L" loaded=" << s.loaded << std::endl; for (const auto& e : s.entries) std::wcout << L"  " << e.path << std::endl; }
        Check(row >= 0, "PRECONDITION: a folder on the way to the fixture is not listed");
        OpenMillerFolder(s, c, row);
        if (c + 1 == way.size())
            // Judged when the column asks for its listing, not after a deadline.
            Check(s.background && s.background->layout.thread != nullptr,
                "a column sorted by Size has no layout lane to sort it in a This PC tab");
        live.Settle("a column on the way did not list");
    }
    Check(s.miller.columns.size() == way.size() + 1, "PRECONDITION: the fixture folder did not open as a column");
    ColumnBinding bound(s, way.size(), true);
    const auto& shown = s.displayedSort;
    Check(shown.explicitOrder && SameKey(shown.key, PKEY_Size) && shown.direction == SORT_DESCENDING,
        "the column did not open with its saved Size order");
    // Independent expectation: the files' own sizes, largest first.
    ULONGLONG previous = ~0ull; size_t files = 0;
    for (int i = 0; i < s.total && size_t(i) < s.entries.size(); ++i) {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        Check(GetFileAttributesExW(s.entries[size_t(i)].path.c_str(), GetFileExInfoStandard, &data),
            "PRECONDITION: a listed item has no file attributes");
        if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const ULONGLONG size = (ULONGLONG(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        Check(size <= previous, "the column's files are not listed largest first");
        previous = size; ++files;
    }
    Check(files > 1, "PRECONDITION: the column has too few files to order");
    std::cout << "PASS: a column that sorts by Size in a This PC tab starts the layout lane and lists in that order\n";
}

// Two tabs choose an arrangement for the same folder: A first, then B. Each
// tab's lane saves its own choice, so B's can be written before A's. The
// folder keeps B, the newer choice, with B's own grouping: A's older choice
// written last never replaces it, in whole or in part.
static void TestMillerArrangementNewestChoiceWins(const std::wstring& fixture) {
    using namespace MillerArrangementSave;
    ViewStateFixture::Session bags;
    const auto root = MakeParityTree(fixture, L"miller-arrangement-newest");
    const auto folder = Identity(JoinPath(root, L"alpha"));
    ShellGroupSpec byType; byType.enabled = true; byType.key = PKEY_ItemTypeText; byType.ascending = true;
    const std::vector<SORTCOLUMN> a{{PKEY_Size, SORT_ASCENDING}, {PKEY_ItemNameDisplay, SORT_ASCENDING}};
    const std::vector<SORTCOLUMN> b{{PKEY_DateModified, SORT_DESCENDING}, {PKEY_ItemNameDisplay, SORT_DESCENDING}};
    SortSpec sortA, sortB;
    Check(SortFromColumns(a, sortA) && SortFromColumns(b, sortB), "PRECONDITION: the sort choices");
    // The choices take their order as they are made (ApplyMillerArrangement).
    const auto first = g_arrangementSequence.fetch_add(1) + 1, second = g_arrangementSequence.fetch_add(1) + 1;
    Check(SortForecast::WriteSaved(folder.get(), sortB, ShellGroupSpec{}, second), "tab B's choice was not saved");
    CheckSaved(bags, folder.get(), b, nullptr, true);
    {
        Regression::Scope scope("tab A's older choice saved last");
        SortForecast::WriteSaved(folder.get(), sortA, byType, first);
        CheckSaved(bags, folder.get(), b, nullptr, true);
    }
    // A newer choice is still saved after it.
    const auto third = g_arrangementSequence.fetch_add(1) + 1;
    Check(SortForecast::WriteSaved(folder.get(), sortA, byType, third), "a newer choice was not saved");
    CheckSaved(bags, folder.get(), a, &PKEY_ItemTypeText, true);
    std::cout << "PASS: the newest arrangement choice for a folder is kept, whichever tab saves last\n";
}

// README "Good to know": the mod writes Explorer's saved folder views only
// when the user chooses Sort by or Group by in a column's menu. Listing,
// opening and closing columns and a sort of the open folder in Explorer write
// nothing; a column's choice writes that folder only, and only these values.
static void TestMillerArrangementSavedOnlyOnRequest(const std::wstring& fixture) {
    using namespace MillerArrangementSave;
    ViewStateFixture::Session bags;
    const auto written = [&] { return bags.Writers().size(); };
    {
        Pair pair(fixture, L"miller-arrangement-on-request");
        auto& s = pair.nested.state;
        ComPtr<IFolderView2> native;
        Check(SUCCEEDED(pair.top.state.folderView.As(&native)) && native, "PRECONDITION: Explorer's view has no IFolderView2");
        const SORTCOLUMN size[]{{PKEY_Size, SORT_DESCENDING}};
        Check(SUCCEEDED(native->SetSortColumns(size, 1)), "PRECONDITION: Explorer did not take the sort");
        RefreshSortFromExplorer(pair.top.state, true, true);
        pair.top.Settle("the open folder's re-sort did not complete");
        {
            Reopened browsing(pair.root); // Opens a column, then closes the tab.
            Check(written() == 0, "opening a column or sorting the open folder wrote Explorer's saved folder views");
        }
        Check(written() == 0, "closing a strip wrote Explorer's saved folder views");
        ShellGroupSpec grouping; grouping.enabled = true; grouping.key = PKEY_ItemTypeText; grouping.ascending = true;
        ApplyMillerArrangement(s, ColumnFolder(s, 1), pair.Scope(), {{PKEY_Size, SORT_ASCENDING}}, grouping);
        pair.nested.Settle("the column's arrangement did not complete");
    }
    const std::set<std::wstring> documented{L"Sort", L"GroupView", L"GroupByKey:FMTID", L"GroupByKey:PID", L"GroupByDirection"};
    std::set<std::wstring> names; size_t folders = 0;
    {
        std::lock_guard guard(ViewStateFixture::lock);
        for (const auto& [bag, values] : bags.data.bags) {
            if (!values.empty()) ++folders; // A bag only read has no values.
            for (const auto& [name, value] : values) names.insert(name);
        }
    }
    Check(folders == 1, "a column's Sort by wrote the saved view of another folder");
    Check(names == documented, "the mod writes other values than the ones README names");
    std::cout << "PASS: Explorer's saved folder views are written only on a column's Sort by or Group by, and only the documented values\n";
}
