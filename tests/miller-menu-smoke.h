// Menus in Miller columns past the first, against a real ExplorerBrowser:
// they take the inline-dirs route (the selection bridge and Explorer's item
// menu), as rows of expanded folders do. Menus are observed at their entry
// (MenuFixture), never displayed; hooks are not installed in the regression
// process, their bodies' shared functions are exercised.
namespace MillerMenu {
// root\alpha\{a.txt,b.txt,sub\{deep.txt}} open as column 1 (and sub as 2).
struct Strip {
    InlineLive::Live live;
    ViewState& s=live.state;
    struct MillerOption {
        bool previous=g_millerColumns.exchange(true);
        ~MillerOption() { g_millerColumns=previous; }
    } miller;
    // Explorer's item menu route, as when its shell32 symbols were found.
    struct NativeMenu {
        bool previous=g_inlineNativeMenu.exchange(true);
        ~NativeMenu() { g_inlineNativeMenu=previous; }
    } nativeMenu;
    // Explorer's own empty-space menu for later columns, as when its view
    // and settings symbols were found (InstallColumnNativeMenu).
    struct ColumnMenuRoute {
        bool previous=g_columnNativeMenu.exchange(true);
        ~ColumnMenuRoute() { g_columnNativeMenu=previous; EndColumnMenu(); }
    } columnMenu;
    AnimationClockFixture::Freeze clock;
    Strip(const std::wstring& fixture,const wchar_t* name,bool deep=false) :
        live(InlineLive::MakeTree(fixture,name),4) {
        ApplyViewLayout(s,{FVM_LIST,16},false,true);
        FinishColumnTransition(s); StopRowTransition(s);
        Check(MillerLayout(s),"PRECONDITION: List did not present Miller columns");
        Open(0,L"alpha");
        if(deep) Open(1,L"sub");
        // Every entrance has ended: a known instant past their motions.
        LARGE_INTEGER frequency{}; QueryPerformanceFrequency(&frequency);
        AnimationClockFixture::instant.QuadPart+=frequency.QuadPart*10;
        FitMillerColumns(s);
    }
    int Row(size_t column,const wchar_t* name) {
        ColumnBinding bound(s,column,true);
        for(int i=0;i<s.total;++i) if(s.entries[size_t(i)].name==name) return i;
        return -1;
    }
    void Open(size_t column,const wchar_t* name) {
        const int row=Row(column,name);
        Check(row>=0,"PRECONDITION: the folder to open is not listed in its column");
        const size_t before=s.miller.columns.size();
        OpenMillerFolder(s,column,row);
        live.Settle("the opened column did not list");
        Check(s.miller.columns.size()==column+2 && s.miller.columns.size()>before,"PRECONDITION: the folder did not open a column");
    }
    // Selects these rows of a column and makes it the active one, as a click does.
    void Select(size_t column,std::initializer_list<const wchar_t*> names) {
        ActivateMillerColumn(s,int(column));
        ColumnBinding bound(s,column,true);
        bool first=true;
        for(const auto* name:names) {
            const int row=Row(column,name);
            Check(row>=0,"PRECONDITION: the row to select is not listed");
            SelectWithModifiers(s,row,!first,false); first=false;
        }
    }
    // A client point on a column's row, or on the space below its rows.
    POINT Point(size_t column,const wchar_t* name) {
        const int named=name ? Row(column,name) : -1;
        ColumnBinding bound(s,column,true);
        Check(bound.Active() && s.total>0,"PRECONDITION: the column did not bind");
        const auto at=LayoutItem(s,LayoutRowVisual(s,named>=0 ? named : s.total-1,1.f));
        const LONG x=LogicalX(s,LONG((at.text.left+at.text.right)*.5f));
        const LONG y=name ? LONG((at.text.top+at.text.bottom)*.5f) : LONG(at.text.bottom+2*(at.text.bottom-at.text.top));
        return ListToClient(s,POINT{x,y});
    }
    std::wstring Path(const std::wstring& relative) const { return live.Path(relative); }
};
inline std::vector<std::wstring> ItemPaths(IShellItemArray* array) {
    std::vector<std::wstring> paths;
    DWORD count=0;
    if(!array || FAILED(array->GetCount(&count))) return paths;
    for(DWORD i=0;i<count;++i) {
        ComPtr<IShellItem> item; PWSTR path=nullptr;
        if(SUCCEEDED(array->GetItemAt(i,&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))) {
            paths.emplace_back(path); CoTaskMemFree(path);
        }
    }
    return paths;
}
inline bool SamePaths(std::vector<std::wstring> a,std::vector<std::wstring> b) {
    const auto lower=[](std::vector<std::wstring>& v) {
        for(auto& p:v) std::transform(p.begin(),p.end(),p.begin(),towlower);
        std::sort(v.begin(),v.end());
    };
    lower(a); lower(b);
    return a==b;
}
}

// Windows' right release in a later column raises the request at the
// pointer's real screen point, and the request reaches Explorer's own view,
// for an item and for empty space.
static void TestMillerColumnMenuRequest(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-menu");
    auto& s=strip.s;
    std::vector<std::wstring> lines;
    SelectionLogFixture::Session log(lines);
    SelectionLogFixture::prefix=L"[GPU menu]";
    const auto dump=[&] { for(const auto& line:lines) std::wcout<<line<<L'\n'; };
    for(const bool item:{true,false}) {
        Regression::Scope scope(item ? "item" : "empty space");
        lines.clear();
        const POINT client=strip.Point(1,item ? L"a.txt" : nullptr);
        POINT screen=client;
        Check(MapUiPoint(s.hwnd,nullptr,screen),"PRECONDITION: map the point to the screen");
        // The router binds the column; the list's default handling raises
        // the request (captured, not displayed).
        {
            MenuFixture::Session menu(s.hwnd);
            OverlayProc(s.hwnd,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(client.x,client.y));
            OverlayProc(s.hwnd,WM_RBUTTONUP,0,MAKELPARAM(client.x,client.y));
            if(MenuFixture::calls!=1 || MenuFixture::target!=s.hwnd ||
               MenuFixture::menuPoint.x!=screen.x || MenuFixture::menuPoint.y!=screen.y) {
                std::cout<<"RAISED calls="<<MenuFixture::calls<<" target-is-overlay="<<(MenuFixture::target==s.hwnd)
                    <<" at=("<<MenuFixture::menuPoint.x<<","<<MenuFixture::menuPoint.y<<") pointer=("<<screen.x<<","<<screen.y<<")\n";
                dump();
            }
            Check(MenuFixture::calls==1 && MenuFixture::target==s.hwnd,"the right release raised no menu request");
            Check(MenuFixture::menuPoint.x==screen.x && MenuFixture::menuPoint.y==screen.y,
                "the menu request is not at the pointer");
        }
        // The request itself, as Windows delivers it to the overlay.
        lines.clear();
        {
            MenuFixture::Session menu(s.hwnd);
            // Empty space: Explorer's own menu is built for the column, its
            // folder and the pointer's point, while Explorer handles the request.
            bool building=false, atPointer=false; std::wstring folder;
            MenuFixture::during=[&] {
                building=ColumnMenuBuilding();
                const POINT unused{};
                const POINT* at=ColumnMenuPoint(&unused);
                atPointer=at && at->x==screen.x && at->y==screen.y;
                wchar_t path[MAX_PATH]{};
                if(t_columnMenu.folder && SHGetPathFromIDListW(t_columnMenu.folder.get(),path)) folder=path;
            };
            OverlayProc(s.hwnd,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(s.hwnd),MAKELPARAM(screen.x,screen.y));
            // Right-clicking an item selects it; its menu opens once the item's
            // Shell ID arrives from the identity lane.
            if(item) AwaitSelectionIdentities(s);
            const bool reached=MenuFixture::calls==1 && MenuFixture::target==s.nativeHwnd;
            if(!reached) {
                std::cout<<"REQUEST calls="<<MenuFixture::calls<<" native="<<(MenuFixture::target==s.nativeHwnd)
                    <<" classic-items="<<MenuFixture::items<<" columns="<<s.miller.columns.size()
                    <<" focus="<<s.miller.focus<<"\n";
                dump();
            }
            Check(reached,"the column's menu request never reached Explorer's view");
            if(!item) {
                Check(building,"Explorer's menu was not built as the column's menu");
                Check(atPointer,"the column's menu is not placed at the pointer");
                Check(!_wcsicmp(folder.c_str(),strip.Path(L"alpha").c_str()),"the column's menu is not its own folder's");
            }
            EndColumnMenu();
        }
    }
    // Shift+F10 in the active column: the same route, at the keyboard sentinel.
    {
        Regression::Scope scope("keyboard");
        strip.Select(1,{L"a.txt"});
        MenuFixture::Session menu(s.hwnd);
        OverlayProc(s.hwnd,WM_CONTEXTMENU,reinterpret_cast<WPARAM>(s.hwnd),LPARAM(-1));
        Check(MenuFixture::calls==1 && MenuFixture::target==s.nativeHwnd && MenuFixture::position==LPARAM(-1),
            "the keyboard menu request of the active column never reached Explorer's view");
    }
    std::cout<<"PASS: a later Miller column's right click raises its request at the pointer and reaches Explorer's view (item, empty space, keyboard)\n";
}

// A later column's selection, in every interface Explorer's readers and its
// item menu ask for: exactly the selected items, from their own folder, one
// or several, in a nested column too; the item menu has the file commands.
static void TestMillerColumnSelectionObjects(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-menu-objects",true);
    auto& s=strip.s;
    struct Case { size_t column; std::vector<const wchar_t*> names; std::vector<std::wstring> paths; };
    const std::vector<Case> cases{
        {1,{L"a.txt"},{strip.Path(L"alpha\\a.txt")}},
        {1,{L"a.txt",L"b.txt"},{strip.Path(L"alpha\\a.txt"),strip.Path(L"alpha\\b.txt")}},
        {2,{L"deep.txt"},{strip.Path(L"alpha\\sub\\deep.txt")}}};
    for(const auto& c:cases) {
        Regression::Scope scope("column "+std::to_string(c.column)+" items "+std::to_string(c.names.size()));
        ActivateMillerColumn(s,int(c.column));
        {
            ColumnBinding bound(s,c.column,true);
            bool first=true;
            for(const auto* name:c.names) { SelectWithModifiers(s,strip.Row(c.column,name),!first,false); first=false; }
        }
        AwaitSelectionIdentities(s);
        // As the menu's item source reads it: bound to the active column.
        ColumnBinding bound(s,MillerFocusColumn(s));
        Check(s.listColumn==c.column,"PRECONDITION: the active column is not the selected one");
        Check(InlineSelectionDetached(s),"a later column's selection was taken for Explorer's own");
        ComPtr<IShellItemArray> array;
        Check(SUCCEEDED(InlineSelectionViewObject(s,IID_IShellItemArray,reinterpret_cast<void**>(array.GetAddressOf()))) && array,
            "no item set for the column's selection");
        Check(MillerMenu::SamePaths(MillerMenu::ItemPaths(array.Get()),c.paths),"the item set does not hold exactly the column's selection");
        for(const IID* riid:{&IID_IObjectCollection,&IID_IObjectArray}) {
            ComPtr<IUnknown> object;
            Check(SUCCEEDED(InlineSelectionViewObject(s,*riid,reinterpret_cast<void**>(object.GetAddressOf()))) && object &&
                InlineLive::ArrayCount(object.Get())==c.paths.size(),"the object collection does not hold the selection");
        }
        ComPtr<IDataObject> data;
        Check(SUCCEEDED(InlineSelectionViewObject(s,IID_IDataObject,reinterpret_cast<void**>(data.GetAddressOf()))) && data &&
            MillerMenu::SamePaths(InlineLive::DropPaths(data.Get()),c.paths),"the data object does not carry the column's selection");
        ComPtr<IContextMenu3> menu;
        Check(SUCCEEDED(InlineSelectionViewObject(s,IID_IContextMenu3,reinterpret_cast<void**>(menu.GetAddressOf()))) && menu,
            "no item menu for the column's selection");
        const auto verbs=InlineLive::MenuVerbs(menu.Get());
        for(const auto* verb:{L"delete",L"copy",L"cut",L"properties"})
            Check(InlineLive::HasVerb(verbs,verb),"the column's item menu lacks a standard file command");
    }
    std::cout<<"PASS: a later Miller column's selection reaches Explorer's readers and item menu exactly, in every interface\n";
}

// The menu's item source answers the requested tab's view while the active
// column holds a selection Explorer's list does not, and keeps Explorer's own
// answer for the first column.
static void TestMillerColumnMenuViewOwner(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-menu-owner");
    auto& s=strip.s;
    alignas(16) static char view;
    t_inlineMenuViews.clear();
    strip.Select(1,{L"a.txt"});
    {
        const InlineMenuRequest previous=t_inlineMenuRequest;
        t_inlineMenuRequest=InlineMenuRequest{s.hwnd,s.lifetimeToken};
        Check(InlineMenuOwner(&view)==&s,"the active column's selection was not answered for the requested view");
        t_inlineMenuRequest=previous;
    }
    Check(InlineMenuOwner(&view)==&s,"the view was forgotten when the request ended (the menu's commands run later)");
    // The first column's own row: Explorer's list holds it.
    strip.Select(0,{L"zeta.txt"});
    Check(!InlineMenuOwner(&view),"the first column's selection was replaced although Explorer's list holds it");
    std::cout<<"PASS: the item source answers a later column's selection and leaves the first column's to Explorer\n";
}

// "Show more options" in a later column: Windows 11's menu asks the view's
// item source (CDefView::_GetItems) after the column's own request has ended,
// so nothing is bound. The answer is still the column in use's selection, and
// a folder's New goes to that folder. It was column 0's (none): the request
// was refused and no menu opened.
static void TestMillerShowMoreOptionsItems(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-more-options",true);
    auto& s=strip.s;
    alignas(16) static char view;
    t_inlineMenuViews.clear();
    strip.Select(2,{L"deep.txt"});
    AwaitSelectionIdentities(s);
    {
        const InlineMenuRequest previous=t_inlineMenuRequest;
        t_inlineMenuRequest=InlineMenuRequest{s.hwnd,s.lifetimeToken};
        Check(InlineMenuOwner(&view)==&s,"PRECONDITION: the view was not recorded by the column's request");
        t_inlineMenuRequest=previous;
    }
    Check(!s.boundPane,"PRECONDITION: a column is still bound after its request");
    ComPtr<IShellItemArray> items;
    const HRESULT hr=DefViewGetItemsHook(&view,SVGIO_SELECTION,0,IID_IShellItemArray,reinterpret_cast<void**>(items.GetAddressOf()));
    std::cout<<"ITEMS hr=0x"<<std::hex<<unsigned(hr)<<std::dec<<std::endl;
    Check(SUCCEEDED(hr) && items,"the item source refused the later column's selection after its request");
    Check(MillerMenu::SamePaths(MillerMenu::ItemPaths(items.Get()),{strip.Path(L"alpha\\sub\\deep.txt")}),
        "the item source answered another column's selection");
    ComPtr<IContextMenu> menu;
    Check(SUCCEEDED(DefViewGetItemsHook(&view,SVGIO_SELECTION,1,IID_IContextMenu,reinterpret_cast<void**>(menu.GetAddressOf()))) && menu,
        "no item menu for the later column's selection after its request");
    // A folder selected in a later column: New in its menu is for that folder.
    strip.Select(1,{L"sub"});
    Check(!s.boundPane,"PRECONDITION: a column is still bound after selecting");
    AwaitSelectionIdentities(s);
    const OwnedPidl folder=ItemMenuFolder(&view,menu.Get());
    PWSTR path=nullptr;
    const bool named=folder && SUCCEEDED(SHGetNameFromIDList(folder.get(),SIGDN_FILESYSPATH,&path)) && path;
    const std::wstring target=named ? path : L"";
    CoTaskMemFree(path);
    Check(!_wcsicmp(target.c_str(),strip.Path(L"alpha\\sub").c_str()),"New in a later column's folder menu was not for that folder");
    t_inlineMenuViews.clear();
    std::cout<<"PASS: Show more options in a later column gets that column's selection and folder\n";
}

// F5 and Ctrl+R through the view's own key route: the folder and every
// column's folder are listed again, and the whole view is drawn again (as the
// window's activation does), so a refresh repairs what Alt+Tab repairs.
static void TestMillerRefreshKeyRepaints(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-refresh-key",true);
    auto& s=strip.s;
    FocusFixture::Session focus(strip.live.host.frame,s.hwnd);
    Check(s.miller.columns.size()>=3 && s.inlineTree.size()>=2,"PRECONDITION: the strip did not open two later columns");
    strip.live.Pump();
    for(const bool ctrl:{false,true}) {
        Regression::Scope scope(ctrl ? "Ctrl+R" : "F5");
        ModifierFixture::Session modifiers;
        if(ctrl) modifiers.keys[VK_CONTROL]=0x80;
        Check(!s.optimisticStartedAt,"PRECONDITION: a quick-open is pending");
        std::vector<unsigned long long> requests;
        for(const auto& node:s.inlineTree) requests.push_back(node.request);
        ValidateRect(s.hwnd,nullptr);
        RECT dirty{};
        Check(!GetUpdateRect(s.hwnd,&dirty,FALSE),"PRECONDITION: the view still had a region to draw");
        OverlayProc(s.hwnd,WM_KEYDOWN,ctrl ? 'R' : VK_F5,1);
        for(size_t i=0;i<s.inlineTree.size() && i<requests.size();++i)
            Check(s.inlineTree[i].request!=requests[i],"a column's folder was not listed again");
        const bool redraw=GetUpdateRect(s.hwnd,&dirty,FALSE)!=FALSE;
        RECT client{}; GetClientRect(s.hwnd,&client);
        std::cout<<"REFRESH redraw="<<redraw<<" dirty="<<dirty.left<<","<<dirty.top<<","<<dirty.right<<","<<dirty.bottom<<std::endl;
        Check(redraw && EqualRect(&dirty,&client),"the refresh key did not draw the whole view again");
        strip.live.Pump();
    }
    std::cout<<"PASS: F5 and Ctrl+R list every column again and draw the whole view again\n";
}

// A folder's item menu with New (FolderNewMenu), shown as the classic menu
// ("Show more options" fills a menu from the same object): opening the main
// menu must not fill it with New's entries; New's own popup gets them. Real
// menus (the folder item's own and the Shell's New menu) and the
// IContextMenu3 calls a menu host makes.
static void TestFolderNewMenuClassicPopups(const std::wstring& fixture) {
    const auto root=JoinPath(fixture,L"folder-new-classic");
    const auto child=JoinPath(root,L"inner");
    InlineDirs::MakeFolder(root); InlineDirs::MakeFolder(child);
    PIDLIST_ABSOLUTE raw=nullptr;
    Check(SUCCEEDED(SHParseDisplayName(child.c_str(),nullptr,&raw,0,nullptr)),"PRECONDITION: parse the folder");
    OwnedPidl id(raw);
    ComPtr<IShellFolder> parent; PCUITEMID_CHILD leaf=nullptr;
    Check(SUCCEEDED(SHBindToParent(id.get(),IID_PPV_ARGS(&parent),&leaf)),"PRECONDITION: the folder's parent");
    ComPtr<IContextMenu> inner,added; ComPtr<IShellExtInit> init;
    Check(SUCCEEDED(parent->GetUIObjectOf(nullptr,1,&leaf,IID_IContextMenu,nullptr,reinterpret_cast<void**>(inner.GetAddressOf()))) &&
        SUCCEEDED(CoCreateInstance(CLSID_NewMenu,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&added))) &&
        SUCCEEDED(added.As(&init)) && SUCCEEDED(init->Initialize(id.get(),nullptr,nullptr)),"PRECONDITION: the folder's menus");
    ComPtr<IContextMenu3> menu;
    menu.Attach(new FolderNewMenu(inner,added));
    const HMENU popup=CreatePopupMenu();
    Check(SUCCEEDED(menu->QueryContextMenu(popup,0,1,0x7FFF,CMF_NORMAL)),"PRECONDITION: the combined menu was not filled");
    HMENU newPopup=nullptr;
    const int items=GetMenuItemCount(popup);
    for(int i=items-1;i>=0 && !newPopup;--i) newPopup=GetSubMenu(popup,i);
    Check(newPopup,"PRECONDITION: the combined menu has no New popup");
    LRESULT result=0;
    menu->HandleMenuMsg2(WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(popup),MAKELPARAM(0,FALSE),&result);
    std::cout<<"MAIN items before="<<items<<" after="<<GetMenuItemCount(popup)<<std::endl;
    Check(GetMenuItemCount(popup)==items,"opening the main menu filled it with New's entries");
    const int placeholder=GetMenuItemCount(newPopup);
    menu->HandleMenuMsg2(WM_INITMENUPOPUP,reinterpret_cast<WPARAM>(newPopup),MAKELPARAM(items-1,FALSE),&result);
    std::cout<<"NEW items before="<<placeholder<<" after="<<GetMenuItemCount(newPopup)<<std::endl;
    Check(GetMenuItemCount(newPopup)>placeholder || placeholder>1,"New's own popup was not filled");
    DestroyMenu(popup);
    std::cout<<"PASS: a folder's classic menu keeps New's entries in New's own popup\n";
}


// A change in the first column (an item deleted through the Shell) animates
// its rows by painting, never with the compositor's row scene: that scene is
// one list's rows over the whole client, so the later columns vanished from
// the screen while it ran.
static void TestMillerFirstColumnMotionKeepsColumns(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-row-scene");
    auto& s=strip.s;
    Check(s.miller.columns.size()==2,"PRECONDITION: the strip did not show a later column");
    // Not the strip's own action: column 0 is bound to Explorer's list.
    // A real Shell delete of a first-column file (permanent: FOF_NO_UI
    // without FOF_ALLOWUNDO), reported by the Shell itself.
    const auto victim=strip.Path(L"zeta.txt");
    ComPtr<IShellItem> item; ComPtr<IFileOperation> operation;
    Check(SUCCEEDED(SHCreateItemFromParsingName(victim.c_str(),nullptr,IID_PPV_ARGS(&item))) &&
        SUCCEEDED(CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation))) &&
        SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)) && SUCCEEDED(operation->DeleteItem(item.Get(),nullptr)) &&
        SUCCEEDED(operation->PerformOperations()),"PRECONDITION: the Shell did not delete the fixture file");
    // Real time while the change is delivered and listed (the mod coalesces
    // Shell reports on its clock); then the clock is held at the instant the
    // first column's row motion started.
    AnimationClockFixture::held=false;
    // Explorer reports its own folder's change through its view (hooked in
    // Explorer, not here); the mod's refresh it leads to lists column 0 again.
    ForceRefresh(s,false);
    const auto listed=[&] {
        for(const auto& e:s.entries) if(!_wcsicmp(e.path.c_str(),victim.c_str())) return true;
        return false;
    };
    Check(Eventually([&] {strip.live.Pump(); ReceiveDirectoryResults(s); ReceiveInlineTreeResults(s);
        return !listed() && strip.live.Idle();},30000),"the first column's listing did not complete");
    if(listed()) std::cout<<"LISTED rows="<<s.total<<" loaded="<<s.loaded<<" pending="<<s.directoryPending<<"\n";
    Check(!listed(),"the first column did not apply the delete");
    AnimationClockFixture::instant=s.rowTransitionStartedQpc;
    AnimationClockFixture::held=true;
    Check(s.rowTransitionActive,"PRECONDITION: the delete started no row motion in the first column");
    Check(!PrepareRowComposition(s),"the first column's row motion took the whole-client row scene");
    Paint(s);
    Check(!s.modeComposition.rows,"a painted frame published the first column's row scene over the strip");
    Check(s.miller.columns.size()==2,"the later column was closed by the first column's change");
    // Control: without Miller columns the same motion does use the row scene,
    // so the refusal above is the strip's, not this host's.
    {
        const bool previous=g_millerColumns.exchange(false);
        const bool composed=PrepareRowComposition(s);
        g_millerColumns=previous;
        ClearModeComposition(s,false);
        Check(composed,"PRECONDITION: this host cannot compose row scenes at all");
    }
    std::cout<<"PASS: a first-column change animates by painting; later Miller columns stay on screen\n";
}

// A later column follows the Shell's own reports for its folder: an item
// deleted there, or moved out of it (the report the Recycle Bin also sends),
// leaves the column. Real IFileOperation work; no refresh is forced and no
// report is made up: the Shell's pending reports are only flushed
// (SHChangeNotify with no event) and then received here.
static void TestMillerColumnShellRemoval(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-column-removal");
    auto& s=strip.s;
    Check(s.miller.columns.size()==2,"PRECONDITION: the strip did not show a later column");
    const auto listed=[&](const wchar_t* name) { return strip.Row(1,name)>=0; };
    Check(listed(L"a.txt") && listed(L"b.txt"),"PRECONDITION: the later column does not list its files");
    const auto perform=[&](const std::wstring& path,const wchar_t* destination) {
        Regression::Scope scope(destination ? "move out" : "delete");
        ComPtr<IShellItem> item,target; ComPtr<IFileOperation> operation;
        const HRESULT parsed=SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item));
        const HRESULT created=CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&operation));
        if(FAILED(parsed) || FAILED(created)) std::cout<<"SHELL OP parse=0x"<<std::hex<<parsed<<" create=0x"<<created<<std::dec<<" "<<std::string(path.begin(),path.end())<<std::endl;
        Check(SUCCEEDED(parsed) && SUCCEEDED(created) &&
            SUCCEEDED(operation->SetOperationFlags(FOF_NO_UI)),"PRECONDITION: the Shell operation");
        if(destination) {
            Check(SUCCEEDED(SHCreateItemFromParsingName(destination,nullptr,IID_PPV_ARGS(&target))) &&
                SUCCEEDED(operation->MoveItem(item.Get(),target.Get(),nullptr,nullptr)),"PRECONDITION: the move");
        } else Check(SUCCEEDED(operation->DeleteItem(item.Get(),nullptr)),"PRECONDITION: the delete");
        Check(SUCCEEDED(operation->PerformOperations()),"PRECONDITION: the Shell did not perform the operation");
        const unsigned hints=strip.live.host.shellHints;
        SHChangeNotify(0,SHCNF_FLUSH,nullptr,nullptr);
        Check(Eventually([&] {strip.live.Pump(); return strip.live.host.shellHints>hints;},30000),
            "the Shell's report never arrived");
        strip.live.Settle("the strip did not settle after the Shell's report");
    };
    // Deleted (permanently: FOF_NO_UI without FOF_ALLOWUNDO).
    perform(strip.Path(L"alpha\\a.txt"),nullptr);
    Check(!std::filesystem::exists(strip.Path(L"alpha\\a.txt")),"PRECONDITION: the file was not deleted");
    Check(!listed(L"a.txt"),"a file deleted in a later column stayed listed");
    // Moved out to another folder of the strip's root.
    const auto destination=strip.Path(L"gamma");
    perform(strip.Path(L"alpha\\b.txt"),destination.c_str());
    Check(std::filesystem::exists(strip.Path(L"gamma\\b.txt")),"PRECONDITION: the file was not moved");
    Check(!listed(L"b.txt"),"a file moved out of a later column stayed listed");
    Check(s.miller.columns.size()==2,"the later column closed");
    std::cout<<"PASS: a later Miller column drops items the Shell reports deleted or moved away\n";
}

// A column's folder that leaves its parent's listing without a removal
// report (deleted outside Explorer, or the Recycle Bin's report that names
// no removal): the parent column's next listing closes that column and every
// column after it. A folder that only became hidden keeps its column.
static void TestMillerDeletedFolderColumnCloses(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-deleted-column",true);
    auto& s=strip.s;
    Check(s.miller.columns.size()==3,"PRECONDITION: the strip did not show alpha and sub");
    // Hidden, still on disk: the listing leaves it out, the column stays.
    const auto sub=strip.Path(L"alpha\\sub");
    const DWORD attributes=GetFileAttributesW(sub.c_str());
    Check(attributes!=INVALID_FILE_ATTRIBUTES &&
        SetFileAttributesW(sub.c_str(),attributes|FILE_ATTRIBUTE_HIDDEN),"PRECONDITION: sub was not hidden");
    ForceRefresh(s);
    strip.live.Settle("the strip did not settle after the hidden folder's refresh");
    Check(s.miller.columns.size()==3,"the column of a folder that only became hidden closed");
    Check(SetFileAttributesW(sub.c_str(),attributes),"PRECONDITION: sub was not shown again");
    // Deleted with no Shell report: the next listing of alpha leaves it out.
    std::error_code error;
    std::filesystem::remove_all(sub,error);
    Check(!error && !std::filesystem::exists(sub),"PRECONDITION: sub was not deleted");
    ForceRefresh(s);
    strip.live.Settle("the strip did not settle after the deleted folder's refresh");
    std::cout<<"KEPT columns="<<s.miller.columns.size()<<" path="<<s.miller.path.size()<<std::endl;
    Check(s.miller.columns.size()==2,"the column of a deleted folder stayed open");
    Check(strip.Row(1,L"sub")<0,"the deleted folder stayed listed in its parent column");
    std::cout<<"PASS: a Miller column whose folder was deleted closes; a hidden one stays\n";
}

// The same for a folder of the open folder itself (its listing is the
// view's own, not an expanded folder's): deleted with no Shell report, the
// next listing closes its column and every column after it.
static void TestMillerDeletedTopFolderColumnCloses(const std::wstring& fixture) {
    MillerMenu::Strip strip(fixture,L"miller-deleted-top",true);
    auto& s=strip.s;
    Check(s.miller.columns.size()==3,"PRECONDITION: the strip did not show alpha and sub");
    std::error_code error;
    std::filesystem::remove_all(strip.Path(L"alpha"),error);
    Check(!error && !std::filesystem::exists(strip.Path(L"alpha")),"PRECONDITION: alpha was not deleted");
    ForceRefresh(s);
    strip.live.Settle("the strip did not settle after the deleted folder's refresh");
    std::cout<<"KEPT columns="<<s.miller.columns.size()<<" nodes="<<s.inlineTree.size()<<std::endl;
    Check(strip.Row(0,L"alpha")<0,"PRECONDITION: the deleted folder stayed listed in the first column");
    Check(s.miller.columns.size()==1,"the columns of a deleted folder of the open folder stayed open");
    std::cout<<"PASS: the columns of a deleted folder of the open folder close\n";
}

// Details with expanded folders: an expanded folder of the open folder that
// is deleted with no Shell report is forgotten with its expanded folders. A
// new folder made later with the same name shows closed, not the old
// folder's expansion and rows.
static void TestInlineDeletedExpandedFolderForgotten(const std::wstring& fixture) {
    InlineLive::Live live(InlineLive::MakeTree(fixture,L"inline-deleted-expanded"),4);
    auto& s=live.state;
    live.Open(L"gamma"); live.Open(L"gamma\\inner");
    Check(FindInlineTreeNode(s,live.Path(L"gamma")) && FindInlineTreeNode(s,live.Path(L"gamma\\inner")),
        "PRECONDITION: gamma and inner are not expanded");
    std::error_code error;
    std::filesystem::remove_all(live.Path(L"gamma"),error);
    Check(!error && !std::filesystem::exists(live.Path(L"gamma")),"PRECONDITION: gamma was not deleted");
    ForceRefresh(s);
    live.Settle("the view did not settle after the deleted folder's refresh");
    Check(live.Row(L"gamma")<0,"PRECONDITION: the deleted folder stayed listed");
    const bool kept=FindInlineTreeNode(s,live.Path(L"gamma"))!=nullptr || FindInlineTreeNode(s,live.Path(L"gamma\\inner"))!=nullptr;
    std::cout<<"KEPT expanded="<<kept<<" nodes="<<s.inlineTree.size()<<std::endl;
    Check(!kept,"a deleted expanded folder stayed expanded");
    // A new, empty folder with the same name.
    Check(CreateDirectoryW(live.Path(L"gamma").c_str(),nullptr),"PRECONDITION: gamma was not made again");
    ForceRefresh(s);
    live.Settle("the view did not settle after the new folder's refresh");
    Check(live.Row(L"gamma")>=0,"PRECONDITION: the new folder is not listed");
    Check(live.Row(L"gamma\\c.txt")<0 && live.Row(L"gamma\\inner")<0,"a new folder showed the deleted folder's rows");
    std::cout<<"PASS: a deleted expanded folder is forgotten; a new one with its name shows closed\n";
}
