// Drag and drop between Miller columns in a real private ExplorerBrowser.
// The drag starts through the overlay's own mouse route; the substituted
// drag loop (TouchFixture::Drag) stands in for OLE's DoDragDrop and hands the
// Shell's own data object to the overlay's registered drop target, as OLE
// does. The Shell's drop targets perform the moves; nothing reaches the
// user's desktop.
namespace MillerDrop {
using namespace MillerParity;
// A client point on an item's name in a column.
inline POINT ItemPoint(ViewState& s,size_t column,const std::wstring& leaf) {
    const int row=Row(s,column,leaf);
    Check(row>=0,"PRECONDITION: the item is not listed in its column");
    ColumnBinding bound(s,column,true);
    const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
    return ListToClient(s,POINT{LONG(item.text.left+4.f),LONG((item.text.top+item.text.bottom)*.5f)});
}
// A client point on a column's empty space, below its last row.
inline POINT BlankPoint(ViewState& s,size_t column) {
    ColumnBinding bound(s,column,true);
    float bottom=s.headerPx;
    for(int i=0;i<s.total;++i) bottom=std::max(bottom,LayoutItem(s,LayoutRowVisual(s,i,1.f)).text.bottom);
    const auto& c=s.miller.columns[column];
    const POINT point{LONG(MillerColumnOriginX(s,column)+c.width*.5f),LONG(bottom+s.rowPx*2.f)};
    RECT client{}; GetClientRect(s.hwnd,&client);
    Check(point.y<client.bottom-int(s.rowPx),"PRECONDITION: the column has no empty space below its rows");
    return point;
}
inline bool Exists(const std::wstring& path) { return GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES; }
// What the drop target did, as it records it on the data object: an
// optimized move reports DROPEFFECT_NONE from Drop and MOVE here.
inline DWORD LogicalEffect(IDataObject* data) {
    static const auto format=CLIPFORMAT(RegisterClipboardFormatW(CFSTR_LOGICALPERFORMEDDROPEFFECT));
    FORMATETC request{format,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM medium{};
    if(FAILED(data->GetData(&request,&medium))) return DROPEFFECT_NONE;
    DWORD effect=DROPEFFECT_NONE;
    if(const auto* value=static_cast<const DWORD*>(GlobalLock(medium.hGlobal))) { effect=*value; GlobalUnlock(medium.hGlobal); }
    ReleaseStgMedium(&medium);
    return effect;
}
// Press an item, move past the drag distance (the overlay starts the Shell
// drag) and release over a client point. Returns the drop's effect.
inline DWORD DragTo(Live& live,POINT from,POINT to) {
    auto& s=live.state;
    Click(live,from);
    DWORD dropped=DROPEFFECT_NONE;
    TouchFixture::duringDrag=[&] {
        IDataObject* data=TouchFixture::dragData;
        Check(data!=nullptr,"the drag carried no data object");
        // The Shell's operation completes inside Drop, not on its own thread.
        ComPtr<IDataObjectAsyncCapability> async;
        if(SUCCEEDED(data->QueryInterface(IID_PPV_ARGS(&async)))) async->SetAsyncMode(FALSE);
        POINT screen=to; ClientToScreen(s.hwnd,&screen);
        const POINTL at{screen.x,screen.y};
        auto& target=*s.shellDropBridge.Get();
        DWORD effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
        Check(SUCCEEDED(target.DragEnter(data,MK_LBUTTON,at,&effect)),"drag enter");
        effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
        Check(SUCCEEDED(target.DragOver(MK_LBUTTON,at,&effect)),"drag over");
        if(!effect) { target.DragLeave(); return; }
        effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
        Check(SUCCEEDED(target.Drop(data,0,at,&effect)),"drop");
        dropped=TouchFixture::dropEffect=effect ? effect : LogicalEffect(data);
    };
    const POINT moved{from.x+GetSystemMetrics(SM_CXDRAG)+2,from.y+GetSystemMetrics(SM_CYDRAG)+2};
    TouchFixture::promoted=true;
    // The button stays held until the release below; the drop happens at `to`.
    PointerFixture::Session pointer;
    PointerFixture::At(s.hwnd,to);
    const unsigned before=TouchFixture::drags;
    OverlayProc(s.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,At(from));
    OverlayProc(s.hwnd,WM_MOUSEMOVE,MK_LBUTTON,At(moved));
    // The drag starts once the items' Shell IDs arrive from the identity lane.
    AwaitSelectionIdentities(s);
    OverlayProc(s.hwnd,WM_LBUTTONUP,0,At(moved));
    TouchFixture::duringDrag={};
    if(TouchFixture::drags!=before+1) {
        // Temporary (an intermittent failure under load): the state the drag
        // waited on, printed only when it did not start.
        const auto& c=s.inlineSelectionCache;
        std::cout<<"DRAG STATE failed="<<c.failed<<" items="<<c.items.size()<<" pending="<<c.pending
            <<" dragWaits="<<!c.dragItem.empty()<<" selected="<<s.selected<<" total="<<s.total
            <<" columns="<<s.miller.columns.size()<<" list="<<ListColumn(s)<<" active="<<TabOwnsActiveView(s)
            <<" visible="<<IsWindowVisible(s.hwnd)<<" capture="<<(GetCapture()==s.hwnd)
            <<" down="<<((GetAsyncKeyState(VK_LBUTTON)&0x8000)!=0)<<" bridged="<<InlineSelectionDetached(s)
            <<" token="<<s.token<<" cacheDirectory="<<c.directory<<std::endl;
        for(const auto& path:SelectedRowPaths(s)) std::wcout<<L"DRAG STATE selected path="<<path<<std::endl;
        if(!c.dragItem.empty()) std::wcout<<L"DRAG STATE waiting item="<<c.dragItem<<std::endl;
    }
    Check(TouchFixture::drags==before+1,"pressing and moving an item did not start a drag");
    return dropped;
}
} // namespace MillerDrop

// Items move between columns in both directions, onto a column's empty space
// (its own folder) and onto a folder in another column; releasing over the
// items' own column is a no-op, in the first column and in a later one.
static void TestMillerCrossColumnDrop(const std::wstring& fixture) {
    using namespace MillerDrop;
    MillerOn miller;
    const auto root=InlineLive::MakeTree(fixture,L"miller-drop");
    ModifierFixture::Session modifiers;
    TouchFixture::Session drags;
    Live live(root,ListedCount(root));
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    InitializeShellDragDrop(s);
    Check(s.shellOleInitialized && s.shellDropBridge,"PRECONDITION: drag and drop unavailable");
    PresentList(live);
    const int alpha=Row(s,0,L"alpha");
    Check(alpha>=0,"PRECONDITION: alpha is not listed");
    OpenMillerFolder(s,0,alpha);
    live.Settle("the folder's column did not list");
    Check(s.miller.columns.size()==2,"PRECONDITION: the folder did not open as a column");
    const auto settle=[&](const char* what) {
        live.Changed();
        live.Settle(what);
        Check(s.miller.columns.size()==2,"a drop closed the folder's column");
    };
    {
        Regression::Scope scope("first column to a later column's empty space");
        const DWORD effect=DragTo(live,ItemPoint(s,0,L"zeta.txt"),BlankPoint(s,1));
        Check(effect==DROPEFFECT_MOVE && Exists(live.Path(L"alpha\\zeta.txt")) && !Exists(live.Path(L"zeta.txt")),
            "dropping onto a later column's empty space did not move the item into its folder");
        settle("after the drop into the later column");
        Check(Row(s,1,L"zeta.txt")>=0 && Row(s,0,L"zeta.txt")<0,"the columns do not show the moved item");
    }
    {
        Regression::Scope scope("later column to the first column's empty space");
        const DWORD effect=DragTo(live,ItemPoint(s,1,L"a.txt"),BlankPoint(s,0));
        Check(effect==DROPEFFECT_MOVE && Exists(live.Path(L"a.txt")) && !Exists(live.Path(L"alpha\\a.txt")),
            "dropping onto the first column's empty space did not move the item into its folder");
        settle("after the drop into the first column");
    }
    {
        Regression::Scope scope("later column onto a folder in the first column");
        const DWORD effect=DragTo(live,ItemPoint(s,1,L"b.txt"),ItemPoint(s,0,L"gamma"));
        Check(effect==DROPEFFECT_MOVE && Exists(live.Path(L"gamma\\b.txt")) && !Exists(live.Path(L"alpha\\b.txt")),
            "dropping onto a folder in another column did not move the item into it");
        settle("after the drop onto a folder");
    }
    {
        Regression::Scope scope("later column onto its own empty space");
        const DWORD effect=DragTo(live,ItemPoint(s,1,L"zeta.txt"),BlankPoint(s,1));
        Check(effect==DROPEFFECT_NONE && Exists(live.Path(L"alpha\\zeta.txt")),"releasing over the items' own column was not a no-op");
    }
    {
        Regression::Scope scope("first column onto its own empty space");
        const DWORD effect=DragTo(live,ItemPoint(s,0,L"a.txt"),BlankPoint(s,0));
        Check(effect==DROPEFFECT_NONE && Exists(live.Path(L"a.txt")),"releasing over the items' own column was not a no-op");
    }
    std::cout<<"PASS: items move between Miller columns both ways, onto empty space and onto folders; releases over their own column are no-ops\n";
}

// A right drag (as in Explorer): pressing the right button on an item and
// moving past the drag distance starts the Shell drag of that item. The drag
// follows the right button: releasing it drops, the left button cancels.
// Released over its own items, a sibling file or its folder's empty space,
// the drop goes to its folder (the target's Copy/Move/Create shortcuts menu),
// in the first column and in a later one; a left drag there stays a no-op.
// The menu itself is not opened: the drag leaves before the release.
static void TestMillerRightDrag(const std::wstring& fixture) {
    using namespace MillerDrop;
    MillerOn miller;
    const auto root=InlineLive::MakeTree(fixture,L"miller-right-drag");
    InlineDirs::MakeFile(JoinPath(root,L"eta.txt")); // A sibling file in the first column.
    ModifierFixture::Session modifiers;
    TouchFixture::Session drags;
    Live live(root,ListedCount(root));
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    InitializeShellDragDrop(s);
    Check(s.shellOleInitialized && s.shellDropBridge,"PRECONDITION: drag and drop unavailable");
    PresentList(live);
    const int alpha=Row(s,0,L"alpha");
    Check(alpha>=0,"PRECONDITION: alpha is not listed");
    OpenMillerFolder(s,0,alpha);
    live.Settle("the folder's column did not list");
    Check(s.miller.columns.size()==2,"PRECONDITION: the folder did not open as a column");
    // What the overlay's drop target offers at a client point for a button.
    const auto offered=[&](POINT to,DWORD button) {
        POINT screen=to; ClientToScreen(s.hwnd,&screen);
        auto& target=*s.shellDropBridge.Get();
        DWORD effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
        Check(SUCCEEDED(target.DragEnter(TouchFixture::dragData,button,POINTL{screen.x,screen.y},&effect)),"drag enter");
        effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
        Check(SUCCEEDED(target.DragOver(button,POINTL{screen.x,screen.y},&effect)),"drag over");
        target.DragLeave();
        return effect&(DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK);
    };
    struct Case { const char* name; size_t column; const wchar_t* item; const wchar_t* sibling; };
    for(const Case& c:{Case{"first column",0,L"zeta.txt",L"eta.txt"},Case{"later column",1,L"a.txt",L"b.txt"}}) {
        Regression::Scope scope(c.name);
        const POINT from=ItemPoint(s,c.column,c.item);
        const POINT moved{from.x+GetSystemMetrics(SM_CXDRAG)+2,from.y+GetSystemMetrics(SM_CYDRAG)+2};
        const POINT sibling=ItemPoint(s,c.column,c.sibling), blank=BlankPoint(s,c.column);
        bool ran=false;
        TouchFixture::duringDrag=[&] {
            ran=true;
            Check(TouchFixture::dragPaths.size()==1 && TouchFixture::dragPaths[0]==live.Path(c.column ? std::wstring(L"alpha\\")+c.item : c.item),
                "a right drag did not carry the pressed item");
            for(POINT at:{from,sibling,blank})
                Check(offered(at,MK_RBUTTON)!=DROPEFFECT_NONE,"a right drag over its own folder was refused (no menu)");
            Check(offered(from,MK_LBUTTON)==DROPEFFECT_NONE && offered(sibling,MK_LBUTTON)==DROPEFFECT_NONE &&
                offered(blank,MK_LBUTTON)==DROPEFFECT_NONE,"a left drag over its own folder was not a no-op");
            // Asked last: releasing the right button ends the drag (as a drop).
            auto* source=TouchFixture::dragSource;
            Check(source!=nullptr,"PRECONDITION: the drag has no source");
            Check(source->QueryContinueDrag(FALSE,MK_RBUTTON)==S_OK,"a right drag did not continue while the right button is held");
            Check(source->QueryContinueDrag(FALSE,MK_RBUTTON|MK_LBUTTON)==DRAGDROP_S_CANCEL,"the left button did not cancel a right drag");
            Check(source->QueryContinueDrag(TRUE,MK_RBUTTON)==DRAGDROP_S_CANCEL,"Esc did not cancel a right drag");
            Check(source->QueryContinueDrag(FALSE,0)==DRAGDROP_S_DROP,"releasing the right button did not drop");
        };
        // A click on the sibling first (the column takes the focus, as the user's
        // pointer gives it), so the dragged item is pressed unselected.
        Click(live,sibling);
        TouchFixture::promoted=true;
        PointerFixture::Session pointer;
        PointerFixture::held=false; PointerFixture::otherHeld=VK_RBUTTON;
        PointerFixture::At(s.hwnd,moved);
        const unsigned before=TouchFixture::drags;
        OverlayProc(s.hwnd,WM_RBUTTONDOWN,MK_RBUTTON,At(from));
        // Below the drag distance: still a right click.
        OverlayProc(s.hwnd,WM_MOUSEMOVE,MK_RBUTTON,At(POINT{from.x+1,from.y}));
        Check(TouchFixture::drags==before,"a right press started a drag before the drag distance");
        OverlayProc(s.hwnd,WM_MOUSEMOVE,MK_RBUTTON,At(moved));
        AwaitSelectionIdentities(s);
        TouchFixture::duringDrag={};
        Check(TouchFixture::drags==before+1 && ran,"pressing the right button on an item and moving did not start a drag");
        Check(s.rightDragRow<0,"the right press was still armed after its drag");
        {
            const int item=Row(s,c.column,c.item), other=Row(s,c.column,c.sibling);
            ColumnBinding bound(s,c.column,true);
            Check(item>=0 && other>=0 && s.selectedFlags[size_t(item)] && !s.selectedFlags[size_t(other)],
                "a right drag of an unselected item did not select it alone");
        }
        Check(Exists(live.Path(L"zeta.txt")) && Exists(live.Path(L"alpha\\a.txt")),"a right drag moved an item without a drop");
    }
    std::cout<<"PASS: a right drag starts the Shell drag, follows the right button, and drops into its own folder\n";
}


namespace MillerZipDrop {
// An archive's item names as the Shell lists them (sorted).
inline std::vector<std::wstring> ArchiveNames(const std::wstring& zip) {
    std::vector<std::wstring> names;
    ComPtr<IShellItem> item; ComPtr<IEnumShellItems> items;
    Check(SUCCEEDED(SHCreateItemFromParsingName(zip.c_str(),nullptr,IID_PPV_ARGS(&item))) &&
        SUCCEEDED(item->BindToHandler(nullptr,BHID_EnumItems,IID_PPV_ARGS(&items))),"PRECONDITION: the archive does not enumerate");
    for(ComPtr<IShellItem> child; items->Next(1,&child,nullptr)==S_OK; child.Reset()) {
        PWSTR name=nullptr;
        if(SUCCEEDED(child->GetDisplayName(SIGDN_PARENTRELATIVEPARSING,&name))) { names.emplace_back(name); CoTaskMemFree(name); }
    }
    std::sort(names.begin(),names.end(),[](const auto& a,const auto& b) { return _wcsicmp(a.c_str(),b.c_str())<0; });
    return names;
}
// Explorer's own drop of `source` onto `target` (a folder or an archive),
// through the target's Shell drop target, synchronously. The reference.
inline DWORD ShellDrop(const std::wstring& source,const std::wstring& target) {
    ComPtr<IShellItem> from,to; ComPtr<IDataObject> data; ComPtr<IDropTarget> drop;
    Check(SUCCEEDED(SHCreateItemFromParsingName(source.c_str(),nullptr,IID_PPV_ARGS(&from))) &&
        SUCCEEDED(from->BindToHandler(nullptr,BHID_DataObject,IID_PPV_ARGS(&data))) &&
        SUCCEEDED(SHCreateItemFromParsingName(target.c_str(),nullptr,IID_PPV_ARGS(&to))) &&
        SUCCEEDED(to->BindToHandler(nullptr,BHID_SFUIObject,IID_PPV_ARGS(&drop))),"PRECONDITION: the reference drop");
    ComPtr<IDataObjectAsyncCapability> async;
    if(SUCCEEDED(data->QueryInterface(IID_PPV_ARGS(&async)))) async->SetAsyncMode(FALSE);
    DWORD effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
    Check(SUCCEEDED(drop->DragEnter(data.Get(),MK_LBUTTON,POINTL{},&effect)),"reference drag enter");
    effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
    Check(SUCCEEDED(drop->DragOver(MK_LBUTTON,POINTL{},&effect)),"reference drag over");
    if(!effect) { drop->DragLeave(); return DROPEFFECT_NONE; }
    effect=DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK;
    Check(SUCCEEDED(drop->Drop(data.Get(),0,POINTL{},&effect)),"reference drop");
    return effect ? effect : MillerDrop::LogicalEffect(data.Get());
}
// A row by its shown name (an archive's items carry Shell identities, not
// file paths), with or without its extension as the user's settings show it.
inline int NamedRow(ViewState& s,size_t column,const std::wstring& leaf) {
    ColumnBinding bound(s,column,true);
    const std::wstring stem=leaf.substr(0,leaf.rfind(L'.'));
    for(int i=0;i<s.total && size_t(i)<s.entries.size();++i) {
        const auto& name=s.entries[size_t(i)].name;
        if(!_wcsicmp(name.c_str(),leaf.c_str()) || !_wcsicmp(name.c_str(),stem.c_str())) return i;
    }
    return -1;
}
inline POINT NamedPoint(ViewState& s,size_t column,const std::wstring& leaf) {
    const int row=NamedRow(s,column,leaf);
    Check(row>=0,"PRECONDITION: the archive item is not listed in its column");
    ColumnBinding bound(s,column,true);
    const auto item=LayoutItem(s,LayoutRowVisual(s,row,1.f));
    return ListToClient(s,POINT{LONG(item.text.left+4.f),LONG((item.text.top+item.text.bottom)*.5f)});
}
inline std::string Content(const std::wstring& path) {
    std::string text;
    HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(h==INVALID_HANDLE_VALUE) return text;
    char buffer[256]; DWORD read=0;
    while(ReadFile(h,buffer,sizeof buffer,&read,nullptr) && read) text.append(buffer,read);
    CloseHandle(h);
    return text;
}
} // namespace MillerZipDrop

// An archive opened as a Miller column takes drops as Explorer's own drop
// target for the archive does: a file dropped onto the column's empty space
// lands in the archive, and an item dragged out of the column lands in the
// folder it is dropped on, with its contents. The reference is the same drop
// through the Shell onto an identical private archive and folder.
static void TestMillerZipColumnDrop(const std::wstring& fixture) {
    using namespace MillerDrop;
    using namespace MillerZipDrop;
    MillerOn miller;
    const auto root=InlineLive::MakeTree(fixture,L"miller-zip-drop");
    const auto reference=JoinPath(fixture,L"miller-zip-reference");
    MakeFolder(reference);
    InlineNamespace::WriteZip(JoinPath(root,L"pack.zip"),{{"one.txt","1"}});
    InlineNamespace::WriteZip(JoinPath(reference,L"pack.zip"),{{"one.txt","1"}});
    const auto source=JoinPath(reference,L"source");
    MakeFolder(source);
    CopyFileW(JoinPath(root,L"zeta.txt").c_str(),JoinPath(source,L"zeta.txt").c_str(),FALSE);
    ModifierFixture::Session modifiers;
    TouchFixture::Session drags;
    Live live(root,-1); // Count from Explorer (it lists the archive too).
    FocusFixture::Session focus(live.host.frame,live.state.hwnd);
    auto& s=live.state;
    InitializeShellDragDrop(s);
    Check(s.shellOleInitialized && s.shellDropBridge,"PRECONDITION: drag and drop unavailable");
    InlineNamespace::ArchiveRow(live,L"pack.zip");
    PresentList(live);
    const int archive=Row(s,0,L"pack.zip");
    Check(archive>=0,"PRECONDITION: the archive is not listed");
    OpenMillerFolder(s,0,archive);
    live.Settle("the archive's column did not list");
    Check(s.miller.columns.size()==2 && NamedRow(s,1,L"one.txt")>=0,"PRECONDITION: the archive did not open as a column");
    {
        Regression::Scope scope("into the archive's column");
        const DWORD expected=ShellDrop(JoinPath(source,L"zeta.txt"),JoinPath(reference,L"pack.zip"));
        Check(expected!=DROPEFFECT_NONE,"PRECONDITION: Explorer does not take drops into the archive");
        const auto packed=[&] {
            std::error_code ignored;
            return std::filesystem::file_size(JoinPath(root,L"pack.zip"),ignored);
        };
        const auto before=packed();
        const DWORD effect=DragTo(live,ItemPoint(s,0,L"zeta.txt"),BlankPoint(s,1));
        Check(effect!=DROPEFFECT_NONE,"the archive's column refused a drop Explorer takes");
        Check(ArchiveNames(JoinPath(root,L"pack.zip"))==ArchiveNames(JoinPath(reference,L"pack.zip")),
            "a drop into the archive's column left other contents than Explorer's own drop");
        // Windows shows the item at once and writes the archive a moment later.
        Check(Eventually([&] {live.Pump(); const auto now=packed(); return now!=before && now!=std::uintmax_t(-1);},30000),
            "PRECONDITION: Windows never wrote the archive");
        live.Changed();
        live.Settle("after the drop into the archive");
        Check(NamedRow(s,1,L"zeta.txt")>=0,"the archive's column does not show the dropped item");
    }
    {
        Regression::Scope scope("out of the archive's column");
        const auto out=JoinPath(reference,L"out");
        MakeFolder(out);
        Check(ShellDrop(JoinPath(JoinPath(reference,L"pack.zip"),L"one.txt"),out)!=DROPEFFECT_NONE &&
            Content(JoinPath(out,L"one.txt"))=="1","PRECONDITION: Explorer does not extract by drop");
        const DWORD effect=DragTo(live,NamedPoint(s,1,L"one.txt"),ItemPoint(s,0,L"gamma"));
        Check(effect!=DROPEFFECT_NONE && Content(live.Path(L"gamma\\one.txt"))=="1",
            "an item dragged out of the archive's column did not land with its contents");
    }
    std::cout<<"PASS: an archive's Miller column takes drops in and out as Explorer's own drops do\n";
}
