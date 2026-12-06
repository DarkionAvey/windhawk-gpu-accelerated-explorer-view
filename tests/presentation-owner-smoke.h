// Actual per-tab GPU owners, private windows/models and substituted focus.
// The host deliberately does not dispatch messages while lanes render.
#ifdef PRESENTATION_MODEL_FIELDS
namespace PresentationFixture {
template<class Predicate>
std::shared_ptr<const PresentationReceipt> Await(ViewState& state,Predicate predicate) {
    Check(bool(state.presenter),"missing presentation endpoint");
    state.presenter->diagnostics=true;
    std::shared_ptr<const PresentationReceipt> result;
    const bool acknowledged=Eventually([&] {
        {std::lock_guard lock(state.presenter->mutex); result=state.presenter->receipt;}
        return result && result->sequence==state.presentationSequence && predicate(*result);
    });
    if(!acknowledged) std::cout<<"PRESENTATION revision timeout expected="<<state.presentationSequence
        <<" receipt="<<bool(result)<<" sequence="<<(result ? result->sequence : 0)
        <<" ready="<<(result && result->ready)<<" accepted="<<(result && result->accepted)
        <<" scene="<<(result && result->scenePublished)<<" columns="<<(result && result->columns)
        <<" rows="<<(result && result->rows)<<" frames="<<(result ? result->frames : 0)
        <<" failure="<<std::hex<<(result ? result->failure : S_OK)<<std::dec<<std::endl;
    Check(acknowledged,"presentation owner did not acknowledge the current revision");
    return result;
}
inline HWND held=nullptr;
inline HANDLE entered=nullptr,released=nullptr,exited=nullptr;
inline void Probe(LPTHREAD_START_ROUTINE procedure,LPVOID context) {
    if(procedure!=TabWorkerEntry || !context) return;
    auto& worker=*static_cast<TabBackground::Worker*>(context);
    if(worker.lane==TabBackground::Lane::Presentation && worker.owner->hwnd==held) {
        SetEvent(entered); WaitForSingleObject(released,INFINITE); SetEvent(exited);
    }
}
struct Hold {
    Hold(HWND target) {
        held=target; entered=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        released=CreateEventW(nullptr,TRUE,FALSE,nullptr); exited=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        AuditFixture::threadProbe=Probe;
    }
    void Release() {SetEvent(released);}
    ~Hold() {
        AuditFixture::threadProbe=nullptr; SetEvent(released);
        const bool waiting=WaitForSingleObject(entered,0)==WAIT_OBJECT_0;
        if(!waiting || WaitForSingleObject(exited,5000)==WAIT_OBJECT_0) {
            CloseHandle(entered); CloseHandle(released); CloseHandle(exited);
        }
        held=nullptr;
    }
};
struct Tab {
    ViewState state;
    HWND frame=nullptr;
    Tab(const wchar_t* label,int count,bool rtl=false,bool grid=false,bool grouped=false,int width=800,int height=480,
        const wchar_t* frameClass=L"STATIC") {
        frame=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,frameClass,L"private presentation frame",
            WS_POPUP,-32000,-32000,width,height,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        // Shown after creation, never created visible: on a private desktop
        // Windows spends 2 s creating each later top-level WS_VISIBLE window.
        ShowWindow(frame,SW_SHOWNOACTIVATE);
        state.hwnd=CreateWindowExW(0,L"STATIC",label,WS_CHILD|WS_VISIBLE,0,0,width,height,frame,nullptr,GetModuleHandleW(nullptr),nullptr);
        Check(frame && state.hwnd,"presentation fixture windows");
        state.frameHwnd=state.activeTabHost=frame; state.nativeHwnd=state.hwnd;
        state.background->hwnd=state.hwnd; state.folderPath=std::wstring(L"presentation-fixture:")+label;
        state.visible=state.inScope=state.loaded=state.detailsViewActive=true;
        state.firstContentSubmittedAt=1; state.deferColumnProviders=false; state.featureInitializationStep=kOverlayFeatureSteps;
        state.rtlLayout=rtl; state.total=count; state.entries.resize(size_t(count)); state.selectedFlags.assign(size_t(count),1);
        state.nativeTextColor=state.nativeHeaderTextColor=RGB(255,255,255);
        state.clipboardInitialized=true;
        for(int i=0;i<count;++i) {
            auto& entry=state.entries[size_t(i)]; entry.name=L"Name "+std::to_wstring(i);
            entry.path=state.folderPath+L":"+std::to_wstring(i); entry.folder=true;
            entry.groupKey=std::to_wstring(i/20); entry.groupTitle=L"Group "+entry.groupKey;
        }
        ExplorerColumn name; name.key=PKEY_FileName; name.title=L"Name"; name.width=450; state.columns={name};
                ApplyViewLayout(state,{UINT(grid ? FVM_ICON : FVM_DETAILS),48},false);
        state.grouping.enabled=grouped;
        UpdateMetrics(state); RebuildGroupSections(state); UpdateColumns(state); UpdateRefreshRate(state);
        state.presentationEntries=std::make_shared<const std::vector<Entry>>(state.entries);
        state.presentationModelFolder=state.folderPath;
        state.presentationOrderHash=state.displayedOrderHash;
        state.presentationModelGrouping=state.displayedGrouping;
        auto& icon=state.defaultFolderIcon; icon.pixels.width=icon.pixels.height=32; icon.pixels.stride=128;
        icon.pixels.data.assign(4096,255); icon.requestedSize=32;
    }
    void Start() {Check(StartPresentation(state),"presentation lane startup"); state.presenter->diagnostics=true; SubmitPresentation(state);}
    std::shared_ptr<const PresentationReceipt> Receipt() {
        std::lock_guard lock(state.presenter->mutex); return state.presenter->receipt;
    }
    template<class Predicate> std::shared_ptr<const PresentationReceipt> Await(Predicate predicate) {
        std::shared_ptr<const PresentationReceipt> result;
        const bool done=Eventually([&] {result=Receipt(); return result && predicate(*result);});
        if(!done) std::cout<<"PRESENTATION timeout expected="<<state.presentationSequence<<" receipt="<<bool(result)
            <<" seq="<<(result ? result->sequence : 0)<<" ready="<<(result && result->ready)
            <<" accepted="<<(result && result->accepted)<<" rows="<<(result && result->rows)
            <<" groups="<<(result && result->groups)
            <<" columns="<<(result && result->columns)<<" scene="<<(result && result->scenePublished)
            <<" standby="<<(result && result->standby)<<" frames="<<(result ? result->frames : 0)
            <<" stop="<<state.background->stopping.load()<<std::endl;
        Check(done,"presentation receipt without owner dispatch");
        return result;
    }
    ~Tab() {
        if(state.presenter) {
            ReleasePresentation(state,true); state.background->Stop();
            WaitForSingleObject(state.background->presentation.thread,10000);
        }
        UnregisterAnimationWindow(state.hwnd); KillTimer(state.hwnd,kTimerId);
        DestroyWindow(state.hwnd); DestroyWindow(frame); Stop(state.background);
    }
};

void Mutation(Tab& tab,bool insert) {
    auto& s=tab.state;
    auto headings=CaptureVisibleGroupHeaders(s);
    std::vector<CapturedRow> rows;
    for(int i:VisibleItemRows(s,kRowTransitionOverscan)) {
        const auto visual=LayoutRowVisual(s,i,CurrentRowProgress(s));
        CapturedRow capture; capture.oldIndex=i; capture.newIndex=insert ? i+1 : i==0 ? -1 : i-1;
        capture.entry=s.entries[size_t(i)]; capture.selected=ModelSelected(s,i);
        capture.oldTop=visual.top; capture.oldHeight=visual.height; capture.oldLeft=visual.left;
        capture.oldWidth=visual.width; capture.oldOpacity=visual.opacity; rows.push_back(std::move(capture));
    }
    const int total=s.total; const float row=s.rowPx;
    if(insert) {
        auto entry=s.entries.front(); entry.name=L"Restored"; entry.path+=L":restored";
        s.entries.insert(s.entries.begin(),std::move(entry)); ++s.total;
    } else {s.entries.erase(s.entries.begin()); --s.total;}
    s.selectedFlags.assign(s.total,1); RebuildGroupSections(s);
    s.presentationEntries=std::make_shared<const std::vector<Entry>>(s.entries);
    s.presentationModelGrouping=s.displayedGrouping;
    if(s.gridView || s.grouping.enabled) StartGroupingTransition(s,std::move(rows),std::move(headings),row,false);
    else StartRowTransition(s,std::move(rows),total,row,s.scrollNow);
    Check(s.rowTransitionActive,"presentation mutation did not start shared motion");
}

void GroupAnimationClock(bool rtl,bool grid) {
    Tab bridge(L"group input clock",80,rtl,grid,true);
    Tab renderer(L"group rendering clock",80,rtl,grid,true);
    auto& input=bridge.state; auto& output=renderer.state;
    auto lane=std::make_shared<PresentationLane>(); lane->lifetime=input.lifetimeToken;
    lane->hwnd=input.hwnd; input.presenter=lane;
    // Fixed clock samples reproduce the last subpixel frames and arbitrarily
    // delayed paint/receipt delivery without depending on sleeps or GPU speed.
    input.qpcFrequency=output.qpcFrequency=1000000.;
    {
        input.startupAnimationsSuppressed=true;
        LARGE_INTEGER started{},sample{};
        started.QuadPart=1000000; sample.QuadPart=1000000+LONGLONG(kUiTransitionDurationMs*250);
        Check(UiTransitionProgress(input,started,kUiTransitionDurationMs,sample)==1.f &&
            LayoutTransitionProgress(input,true,{})==1.f,"startup retained partial UI/layout motion");
        StartRowTransition(input,{},0,input.rowPx,input.scrollNow);
        StartGroupingTransition(input,{}, {},input.rowPx);
        StartColumnTransition(input,input.columns);
        RetargetZebraExtent(input,0.f);
        Check(!input.rowTransitionActive && !input.columnTransitionActive && !input.zebraExtentAnimating,
            "startup provider enrichment started layout animation");
        Check(input.startupAnimationsSuppressed,"layout work ended initial-loading suppression");
        Entry hidden; hidden.path=L"startup-opacity-fixture"; hidden.attributes=FILE_ATTRIBUTE_HIDDEN;
        Check(ItemContentOpacity(input,hidden,true)==kDimmedItemContentOpacity && input.itemOpacityRows.empty(),
            "startup opacity retained an animation instead of its final appearance");
        Check(CapturePresentationModel(input)->startupAnimationsSuppressed,
            "startup policy did not cross the tab's presentation boundary");
        output.startupAnimationsSuppressed=true;
        EndInitialLoading(input);
        Check(!CapturePresentationModel(input)->startupAnimationsSuppressed && output.startupAnimationsSuppressed,
            "interactive animation policy was not published independently for the input tab");
        output.startupAnimationsSuppressed=false;
        Check(UiTransitionProgress(input,started,kUiTransitionDurationMs,sample)==.25f,
            "startup policy disabled subsequent interactive animation");
    }
    output.graphicsPaintSerial=output.lastAcceptedPaint=1;
    output.token=input.token; output.directoryToken=input.directoryToken;
    const float expanded=DocumentHeight(input);
    const float body=input.rowPx*ItemLineCount(input,input.sections.back().end-input.sections.back().first)+GroupHeadingHeight(input);
    for(bool collapse:{true,false}) {
        auto& group=input.sections.back();
        group.collapsed=collapse; group.from=group.fraction; group.to=collapse ? 0.f : 1.f;
        group.started.QuadPart=1000000; input.groupAnimating=true;
        PublishGroupIntents(input);
        const auto before=group.fraction;
        // A receipt from the previous intent must not finish a reversed gesture.
        if(!collapse) {
            PublishPresentationReceipt(output,lane); ConsumePresentation(input);
            Check(input.groupAnimating && group.started.QuadPart && group.fraction==before,
                "stale group receipt completed a newer intent");
        }
        output.sections=input.sections; output.groupAnimating=true;
        output.presentationGroupIntents=input.presentationGroupIntents;
        const float target=expanded-(collapse ? body : 0.f);
        // The first frame whose eased height already rests within .01 px of the
        // target while time remains: the old height-only wait race, on whatever
        // curve the mod ships.
        double nearTerminal=.5;
        while(nearTerminal<.999 && body*(1.f-EaseOutCubic(float(nearTerminal)))>.01f) nearTerminal+=.0005;
        Check(nearTerminal<.999,"PRECONDITION: the curve never rests before its duration ends");
        for(double progress:{nearTerminal,.9995,1.,4.}) {
            LARGE_INTEGER sample{};
            sample.QuadPart=1000000+LONGLONG(kUiTransitionDurationMs*1000*progress);
            output.itemOpacityNow=sample;
            AdvanceGroupAnimation(output,sample); LayoutGroupSections(output);
            PublishPresentationReceipt(output,lane);
            const auto receipt=bridge.Receipt();
            Check(receipt && receipt->accepted && receipt->groups==(progress<1.),
                "group completion used rounded easing instead of elapsed duration");
            if(progress==nearTerminal) Check(fabsf(receipt->documentHeight-target)<.02f && receipt->groups,
                "near-terminal frame did not reproduce the old height-only wait race");
            ConsumePresentation(input);
            Check(input.itemOpacityNow.QuadPart==sample.QuadPart,
                "accepted receipt lost the badge paint clock");
            Check(input.groupAnimating==output.groupAnimating &&
                input.sections.back().started.QuadPart==output.sections.back().started.QuadPart &&
                input.sections.back().fraction==output.sections.back().fraction &&
                DocumentHeight(input)==DocumentHeight(output),
                "delayed group receipt changed the rendered input geometry");
            if(progress>=1.) Check(!input.groupAnimating && DocumentHeight(input)==target,
                "completed group receipt lost final native/input geometry");
        }
    }
    {
        AnimationClockFixture::Freeze clock;
        AnimationClockFixture::instant.QuadPart=1000000+LONGLONG(kUiTransitionDurationMs*1000);
        Check(MakeTextFormats(input),"badge input font preparation");
        auto badges=std::make_shared<SectionBadges>();
        auto& badge=(*badges)[input.sections.front().key];
        badge.text=L"20"; badge.from=0.f; badge.to=1.f; badge.started.QuadPart=1000000;
        input.sectionBadges=badges;
        input.itemOpacityNow.QuadPart=1000000+LONGLONG(kUiTransitionDurationMs*250);
        const auto visual=LayoutGroupHeader(input,0,CurrentRowProgress(input));
        const auto painted=LayoutGroupBadge(input,&input.sections.front(),
            GroupHeadingTextRect(input,visual.top,visual.height,ListEndX(input)),input.itemOpacityNow);
        Check(painted.badge && painted.reveal>0.f && painted.reveal<1.f,"badge mid-slide fixture");
        const POINT point{LONG(LogicalX(input,int(std::ceil(painted.pill.left)))),
            LONG((painted.pill.top+painted.pill.bottom)*.5f)};
        Check(GroupBadgeAtPoint(input,0,point)==&badge,
            "badge hit testing advanced beyond the accepted paint sample");
        const auto filenameOnly=g_filenameOnly.exchange(ViewOption::AlwaysOn);
        AnimationClockFixture::instant=input.itemOpacityNow;
        const auto hover=GroupHoverRect(input,0,visual);
        AnimationClockFixture::instant.QuadPart+=LONGLONG(kUiTransitionDurationMs*1000);
        const auto delayed=GroupHoverRect(input,0,visual);
        g_filenameOnly=filenameOnly;
        Check(hover.left==delayed.left && hover.right==delayed.right,
            "badge hover geometry advanced without a new paint");
    }
    input.presenter.reset();
}
}

static void TestPresentationOwners() {
    {
        using WaitForClock=DWORD(WINAPI*)(UINT,const HANDLE*,DWORD);
        const auto clock=reinterpret_cast<WaitForClock>(::GetProcAddress(
            GetModuleHandleW(L"dcomp.dll"),"DCompositionWaitForCompositorClock"));
        if(clock) {
            HANDLE control=CreateEventW(nullptr,FALSE,TRUE,nullptr);
            Check(control!=nullptr,"native compositor control event");
            const auto interrupted=clock(1,&control,5000);
            // No compositor frame arrives while the display is off or busy
            // with the machine's own use: only that wait is repeated (the
            // control event is auto-reset and stays clear). Any other result
            // is judged at once.
            auto tick=clock(1,&control,5000);
            for(int wait=1; tick==WAIT_TIMEOUT && wait<8; ++wait) tick=clock(1,&control,5000);
            CloseHandle(control);
            if(interrupted!=WAIT_OBJECT_0 || tick!=WAIT_OBJECT_0+1)
                std::cout<<"COMPOSITOR control wait="<<interrupted<<" heartbeat wait="<<tick
                    <<" (258: no compositor frame arrived; 0xC01E0006: the display is off or occluded)"<<std::endl;
            Check(interrupted!=0xC01E0006u && tick!=0xC01E0006u,
                "the compositor reports the display off or occluded (STATUS_GRAPHICS_PRESENT_OCCLUDED): turn the display on");
            Check(interrupted==WAIT_OBJECT_0 && tick==WAIT_OBJECT_0+1,
                "native compositor clock did not distinguish control wake from heartbeat");
        }
    }
    Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.ReleaseAndGetAddressOf()))),"presentation fonts");
    const auto before=g_gpuDevices.load();
    const bool smooth=g_smooth.exchange(true),automatic=g_autoRefitColumns.exchange(false);
    g_frameStopping=false;
    {
        Check(!g_frameThread && !g_frameEvent,"frame-stop fixture requires an idle scheduler");
        g_frameEvent=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        HWND window=MessageWindow();
        AuditFixture::framePulseProbe=+[] {g_frameStopping=true; SetEvent(g_frameEvent);};
        RegisterAnimationWindow(window);
        const bool stopped=WaitForSingleObject(g_frameThread,5000)==WAIT_OBJECT_0;
        // Rescue a failing historical loop so the assertion can report instead
        // of leaving its catch/teardown stuck on that same wait.
        if(!stopped) SetEvent(g_frameEvent);
        ShutDownFrames(); g_frameStopping=false; DestroyWindow(window);
        Check(stopped,"frame shutdown consumed its stop event and waited forever");
    }
    for(bool rtl:{false,true}) for(bool grid:{false,true}) PresentationFixture::GroupAnimationClock(rtl,grid);
    {
        PresentationFixture::Tab a(L"A",30000,true),b(L"B",300,false,true);
        FocusFixture::Session focus(a.frame,a.state.hwnd);
        PresentationFixture::Hold hold(a.state.hwnd);
        a.Start(); Check(WaitForSingleObject(PresentationFixture::entered,5000)==WAIT_OBJECT_0,"held renderer did not enter");
        for(int i=0;i<60;++i) {a.state.hovered=i%12; SubmitPresentation(a.state);}
        std::shared_ptr<const PresentationModel> queued;
        {std::lock_guard lock(a.state.presenter->mutex); queued=a.state.presenter->pending;}
        Check(queued && queued->sequence==a.state.presentationSequence && queued->directory==a.state.presentationEntries &&
            queued->items && queued->items->rows.size()<4096,"render mailbox retained obsolete frames or copied the directory per frame");
        const auto pixelIdentity=a.state.defaultFolderIcon.pixels.data.Identity();
        Check(!queued->images.empty() && queued->images.back().pixels.data.Identity()==pixelIdentity,
            "frame copied thumbnail bytes instead of sharing immutable pixels");
        a.state.selectedFlags[0]=0; a.state.defaultFolderIcon.pixels.data[0]=0;
        a.state.clipboardPaths.insert(a.state.entries[0].path);
        Check(queued->selectedFlags[0] && queued->images.back().pixels.data[0]==255 && queued->clipboard.empty(),
            "selection, clipboard or pixel mutation changed an immutable pending frame");
        {
            // Consecutive packets share unchanged nearby rows. An in-place
            // change replaces only its row; key inputs refresh reused rows.
            const auto first=CapturePresentationModel(a.state),second=CapturePresentationModel(a.state);
            Check(first->items && second->items && !first->items->rows.empty() &&
                std::equal(first->items->rows.begin(),first->items->rows.end(),
                    second->items->rows.begin(),second->items->rows.end(),
                    [](const auto& x,const auto& y) {return x.index==y.index && x.entry==y.entry;}),
                "an unchanged viewport copied its rows into the next packet");
            const int changed=second->items->rows.front().index;
            auto& source=a.state.entries[size_t(changed)];
            const Entry original=source;
            source.folder=false;
            const auto third=CapturePresentationModel(a.state);
            bool replaced=false,shared=true;
            for(const auto& row:third->items->rows) {
                const auto* before=second->items->Find(row.index);
                if(row.index==changed) replaced=before && before->entry!=row.entry && !row.entry->folder && before->entry->folder;
                else shared=shared && before && before->entry==row.entry;
            }
            Check(replaced && shared,"row reuse missed an in-place change or copied unchanged neighbors");
            const auto previousKey=a.state.presentationRows.at(changed).iconKeys[0];
            const bool listThumbnails=g_listThumbnails.exchange(!g_listThumbnails.load());
            const auto fourth=CapturePresentationModel(a.state);
            std::wstring lookup; bool attrs=false;
            const auto expected=IconKey(a.state,source,lookup,attrs);
            g_listThumbnails=listThumbnails;
            const auto* reused=fourth->items->Find(changed);
            Check(reused && reused->entry==third->items->Find(changed)->entry &&
                a.state.presentationRows.at(changed).iconKeys[0]==expected && expected!=previousKey,
                "a reused row kept image keys from an obsolete thumbnail policy");
            source=original;
        }
        a.state.entries[0].name=L"Fresh visible metadata"; a.state.clipboardPaths.clear();
        SubmitPresentation(a.state); const auto latest=a.state.presentationSequence;
        b.Start();
        const auto readyB=b.Await([](const auto& r) {return r.ready && r.accepted && r.glyphBytes;});
        Check(readyB->thread!=GetCurrentThreadId() && !a.Receipt(),"a held tab serialized another tab's rendering");
        hold.Release();
        const auto readyA=a.Await([&](const auto& r) {return r.ready && r.accepted && r.sequence==latest && r.glyphBytes;});
        Check(readyA->thread!=readyB->thread && readyA->thread!=GetCurrentThreadId() &&
            !a.state.d3d && !a.state.target && !a.state.swapChain && readyA->device && readyA->swapchain,
            "GPU resources or submission still belong to Explorer's owner thread");
        Check(readyA->modelRows==30000 && readyA->overrides<1000,"large model was expanded into each presentation frame");
        const auto first=std::find_if(readyA->samples.begin(),readyA->samples.end(),[](const auto& item) {return item.index==0;});
        Check(first!=readyA->samples.end() && !first->selected && first->name==SelectionPathHash(L"Fresh visible metadata"),
            "presented model mixed names and selection from different revisions");
        ConsumePresentation(a.state);
        {
            const auto old=CaptureColumnLayout(a.state);
            a.state.columns.front().width=500;
            ExplorerColumn date; date.key=PKEY_DateModified; date.title=L"Modified"; date.width=180;
            a.state.columns.push_back(date); UpdateColumns(a.state); StartColumnTransition(a.state,old);
            SubmitPresentation(a.state);
            const auto moving=a.Await([](const auto& r) {return r.accepted && r.columns && r.scenePublished;});
            ConsumePresentation(a.state);
            Check(a.state.columnTransitionStartedQpc.QuadPart==moving->columnClock.QuadPart &&
                a.state.presentationColumnOrigin.QuadPart==moving->columnOrigin.QuadPart,
                "bridge confused column intent with its committed animation clock");
            SubmitPresentation(a.state);
            a.Await([](const auto& r) {return r.accepted && !r.columns && !r.scenePublished;});
            ConsumePresentation(a.state);
        }
        const auto frames=readyA->frames;
        MoveScroll(a.state,std::min(MaxScrollPx(a.state),a.state.rowPx*12));
        const float from=a.state.scrollNow,target=a.state.scrollTarget;
        SubmitPresentation(a.state);
        // Await polls only the immutable receipt. It does not dispatch an
        // Explorer/overlay message, advance owner clocks or invoke Paint.
        const auto scrolled=a.Await([&](const auto& r) {return r.accepted && r.frames>frames+1 && fabsf(r.scroll-target)<.01f;});
        Check(a.state.scrollNow==from && scrolled->scroll>from,"scrolling waited for owner-thread animation advancement");
        ConsumePresentation(a.state);
        Check(fabsf(a.state.scrollNow-target)<.01f,"input bridge did not synchronize to the presented scroll position");
        const auto stale=std::make_shared<PresentationReceipt>(*scrolled);
        stale->token=a.state.token+100; stale->scroll=0;
        {std::lock_guard lock(a.state.presenter->mutex); a.state.presenter->receipt=stale;}
        ConsumePresentation(a.state);
        Check(a.state.scrollNow==target,"a stale presentation receipt rewound the current tab");

        const auto zoomFrom=b.state.rowPx;
        ApplyRowHeight(b.state,70.); SubmitPresentation(b.state);
        const auto zoomed=b.Await([&](const auto& r) {return r.accepted && r.rowHeight>zoomFrom+1 && r.frames>readyB->frames+1;});
        Check(b.state.rowPx==zoomFrom && zoomed->rowHeight>zoomFrom,"grid zoom still advances on Explorer's thread");
        b.Await([](const auto& r) {return r.accepted && !r.zoom && !r.rows;}); ConsumePresentation(b.state);
        Check(!b.state.zoomAnimating && b.state.rowPx>zoomFrom &&
            RowFromPoint(b.state,int(b.state.headerPx+10),int(b.state.rtlLayout ? 780 : 20))>=0,
            "completed zoom did not synchronize input geometry");
        // The last accepted image/device survives a real hide and resume.
        const auto device=scrolled->device,swapchain=scrolled->swapchain;
        ++a.state.token; ++a.state.directoryToken; // A view changed before its next frame.
        ShowWindow(a.state.hwnd,SW_HIDE); SubmitPresentation(a.state);
        ++a.state.directoryToken; // Names revalidation begins after the hide packet.
        a.Await([&](const auto& r) {return r.ready && r.standby && r.control && r.sequence==a.state.presentationSequence;});
        ConsumePresentation(a.state);
        Check(a.state.graphicsStandby,"names revalidation discarded visibility completion");
        ShowWindow(a.state.hwnd,SW_SHOWNOACTIVATE); SubmitPresentation(a.state);
        const auto resumed=a.Await([&](const auto& r) {return r.accepted && r.sequence==a.state.presentationSequence && !r.standby;});
        Check(resumed->device==device && resumed->swapchain==swapchain,"tab resume recreated its warm presentation resources");
        Check(g_gpuDevices.load()==before+2,"presentation duplicated per-tab GPU devices");
    }
    Check(Eventually([&] {return g_gpuDevices.load()==before;}),"presentation GPU resources outlived their lane");
    {
        PresentationFixture::Tab tab(L"cold hidden",40);
        PresentationFixture::Hold hold(tab.state.hwnd);
        tab.Start(); Check(WaitForSingleObject(PresentationFixture::entered,5000)==WAIT_OBJECT_0,"cold hide renderer gate");
        ShowWindow(tab.state.hwnd,SW_HIDE); SubmitPresentation(tab.state); hold.Release();
        tab.Await([&](const auto& r) {return r.sequence==tab.state.presentationSequence && !r.ready;});
        ConsumePresentation(tab.state);
        Check(tab.state.graphicsReady && !tab.state.graphicsSuspended,"an unstarted hidden image revoked GPU startup");
        ShowWindow(tab.state.hwnd,SW_SHOWNOACTIVATE); SubmitPresentation(tab.state);
        tab.Await([](const auto& r) {return r.ready && r.accepted;});
    }
    for(bool rtl:{false,true}) for(bool grid:{false,true}) for(bool grouped:{false,true}) {
        PresentationFixture::Tab tab(L"motion",80,rtl,grid,grouped);
        FocusFixture::Session focus(tab.frame,tab.state.hwnd);
        tab.Start(); tab.Await([](const auto& r) {return r.ready && r.accepted && r.glyphBytes;});
        for(bool insert:{false,true}) {
            PresentationFixture::Mutation(tab,insert);
            if(!grid) {
                const auto old=CaptureColumnLayout(tab.state);
                tab.state.columns.front().width=insert ? 1100 : 950;
                UpdateColumns(tab.state); StartColumnTransition(tab.state,old);
            }
            const auto prior=tab.Receipt();
            const auto previous=prior ? prior->frames : 0;
            MoveScroll(tab.state,std::min(MaxScrollPx(tab.state),tab.state.scrollNow+8));
            const float target=tab.state.scrollTarget;
            SubmitPresentation(tab.state);
            const auto sequence=tab.state.presentationSequence;
            tab.Await([&](const auto& r) {return r.accepted && r.sequence==sequence && r.frames>previous+1 && !r.rows && !r.columns && fabsf(r.scroll-target)<.01f;});
            Check(tab.state.rowTransitionActive,"test accidentally pumped the native model");
            ConsumePresentation(tab.state);
            Check(!tab.state.rowTransitionActive && !tab.state.columnTransitionActive &&
                !tab.state.animationActive,"completed independent motion kept the bridge's frame loop alive");
        }
        if(grouped) {
            // Change a section outside the current viewport. Its geometry must
            // be retained when packets carry only viewport enrichment.
            auto& s=tab.state; const int index=int(s.sections.size())-1;
            auto& section=s.sections[size_t(index)];
            for(int i=section.first;i<section.end;++i) s.selectedFlags[size_t(i)]=0;
            s.selected=-1;
            const float expected=DocumentHeight(s)-s.rowPx*ItemLineCount(s,section.end-section.first)-GroupHeadingHeight(s);
            ToggleGroupSection(s,index); SubmitPresentation(s);
            const auto sequence=s.presentationSequence;
            tab.Await([&](const auto& r) {return r.accepted && r.sequence==sequence &&
                r.groupIntents==s.presentationGroupIntents && !r.groups && fabsf(r.documentHeight-expected)<.02f;});
            ConsumePresentation(s);
            Check(!s.groupAnimating && fabsf(DocumentHeight(s)-expected)<.02f,"offscreen group animation lost native/input geometry");
        }
    }
    {
        std::vector<std::unique_ptr<PresentationFixture::Tab>> tabs;
        ComPtr<IDXGIFactory1> factory; ComPtr<IDXGIAdapter1> basic; ComPtr<IDXGIAdapter3> adapter;
        if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) && SUCCEEDED(factory->EnumAdapters1(0,&basic))) basic.As(&adapter);
        for(int i=0;i<20;++i) {
            auto tab=std::make_unique<PresentationFixture::Tab>((L"warm"+std::to_wstring(i)).c_str(),100,false,true,false,3840,2160);
            tab->Start(); tab->Await([](const auto& r) {return r.ready && r.accepted && r.glyphBytes;});
            ShowWindow(tab->state.hwnd,SW_HIDE); SubmitPresentation(tab->state);
            tab->Await([](const auto& r) {return r.ready && r.standby;});
            tabs.push_back(std::move(tab));
        }
        Check(g_gpuDevices.load()==before+20,"worker standby discarded warm tab devices");
        for(auto& tab:tabs) Check(Eventually([&] {return !tab->state.presenter->animating.load();}),"hidden presentation lane did not become idle");
        // What each standby owner retains is decided by the mod: its device and
        // one presented swap chain (the cached tab image), and nothing else of
        // its own. The adapter's process total is not asserted: driver/DWM
        // retention of flip-model buffers varies with present timing and GPU
        // type (an APU carves "local" memory from shared RAM), independently
        // of any handle the mod holds. It is reported for profiling only.
        for(size_t i=0;i<tabs.size();++i) {
            const auto receipt=tabs[i]->Receipt();
            Regression::Scope scope("standby owner "+std::to_string(i));
            Check(receipt && receipt->standby && receipt->device && receipt->swapchain,"standby owner lost its warm device or image");
            Check(!receipt->presentedSwapchain || receipt->presentedSwapchain==receipt->swapchain,
                "standby owner retained a second swap chain");
            Check(!receipt->scenePlaneBytes && !receipt->swipePlaneBytes && !receipt->sceneAttached,
                "standby owner retained composition planes");
            Check(!receipt->surfacePoolUsed,"standby owner retained a composition surface pool");
        }
        if(DXGI_QUERY_VIDEO_MEMORY_INFO info{}; adapter &&
            SUCCEEDED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info)))
            std::cout<<"PROFILE: twenty 4K standby owners process GPU local="<<info.CurrentUsage/1048576<<" MiB"<<std::endl;
        auto& tab=*tabs.front(); const auto warm=tab.Receipt();
        for(int i=0;i<3;++i) {
            ShowWindow(tab.state.hwnd,SW_SHOWNOACTIVATE); SubmitPresentation(tab.state);
            const auto resumed=tab.Await([](const auto& r) {return r.accepted && !r.standby;});
            Check(resumed->device==warm->device && resumed->swapchain==warm->swapchain && resumed->glyphBytes,
                "repeated tab activation reloaded its image or glyph resources");
            ShowWindow(tab.state.hwnd,SW_HIDE); SubmitPresentation(tab.state);
            tab.Await([](const auto& r) {return r.ready && r.standby;});
        }
        tabs.clear(); Check(Eventually([&] {return g_gpuDevices.load()==before;}),"closed presentation tabs retained devices");
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if(adapter) adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&info);
        Check(!adapter || info.CurrentUsage<=256ULL*1024*1024,"closed presentation tabs retained GPU allocations");
        std::cout<<"PRESENTATION MEMORY tabs=20 4K closed-local-MiB="<<info.CurrentUsage/1048576.<<std::endl;
    }
    {
        PresentationFixture::Tab tab(L"badge lifetime",12000,false,false,true);
        auto& s=tab.state;
        Check(s.sections.size()>512,"badge lifetime fixture must exceed the former pruning threshold");
        for(auto& section:s.sections) {section.collapsed=true; section.fraction=0.f;}
        AssessCollapsedSectionSelection(s);
        const auto badges=s.sectionBadges;
        Check(badges && badges->size()==s.sections.size(),"collapsed section counts were not captured");
        AssessCollapsedSectionSelection(s);
        Check(s.sectionBadges==badges,"unchanged large badge map was copied on assessment");
        const auto oldSelection=s.selectedFlags.StorageIdentity();
        s.selectedFlags.assign(s.total,0);
        Check(oldSelection.expired(),"badges pinned a departed selection snapshot");
        AssessCollapsedSectionSelection(s);
        s.selectedFlags[5]=1; AssessCollapsedSectionSelection(s);
        Check(s.sectionBadges->at(s.sections[0].key).count==1,"badge missed an in-place selection revision");
        s.sections.resize(1); s.presentationGroups.clear();
        s.presentationGroups.emplace(s.sections[0].key,0);
        AssessCollapsedSectionSelection(s,true);
        Check(s.sectionBadges->size()==1 && s.sectionBadges->contains(s.sections[0].key),
            "topology change retained departed badge keys");
    }
    for(bool rtl:{false,true}) for(bool grid:{false,true}) {
        Regression::Scope scope(grid ? "keyboard section grid" : "keyboard section list");
        PresentationFixture::Tab tab(L"keyboard sections",60,rtl,grid,true);
        auto& s=tab.state;
        FocusFixture::Session focus(tab.frame,s.hwnd);
        Check(s.sections.size()==3,"keyboard section fixture grouping");
        const UINT collapse=rtl ? VK_RIGHT:VK_LEFT, expand=rtl ? VK_LEFT:VK_RIGHT;
        Select(s,s.sections[0].end-1);
        s.scrollNow=s.scrollTarget=std::min(MaxScrollPx(s),DocumentRowTop(s,s.selected));
        NavigateKeyboardSelection(s,expand,false,false);
        Check(KeyboardFocusedSection(s)<0 && s.selected==s.sections[1].first && !s.sections[0].collapsed,
            "item direction key was captured by its section header");
        FocusGroupHeader(s,0);
        const auto directionalSelection=s.selectedFlags;
        NavigateKeyboardSelection(s,collapse,false,false);
        Check(s.sections[0].collapsed,"collapse-direction key did not collapse the focused header");
        NavigateKeyboardSelection(s,expand,false,false);
        Check(!s.sections[0].collapsed && s.selectedFlags==directionalSelection,
            "expand-direction key did not expand the header while preserving selection");
        s.sections[0].fraction=s.sections[0].from=s.sections[0].to=1.f;
        s.sections[0].started={}; s.groupAnimating=false;
        s.keyboardSectionKey.reset(); s.scrollNow=s.scrollTarget=0.f;
        LayoutGroupSections(s);
        s.selected=s.sections[0].end-1;
        s.selectedFlags.assign(s.total,0); s.selectedFlags[size_t(s.selected)]=1;
        NavigateKeyboardSelection(s,VK_DOWN,false,false);
        Check(KeyboardFocusedSection(s)==1,"Down skipped the next section header");
        NavigateKeyboardSelection(s,VK_UP,false,false);
        Check(KeyboardFocusedSection(s)<0 && s.selected==s.sections[0].end-1,
            "Up from a header did not return to the previous section's items");
        NavigateKeyboardSelection(s,VK_HOME,false,false);
        Check(KeyboardFocusedSection(s)==0,"Home did not reach the first section header");
        NavigateKeyboardSelection(s,VK_DOWN,false,false);
        Check(KeyboardFocusedSection(s)<0 && s.selected==s.sections[0].first,
            "Down from an expanded header did not reach its first item");
        NavigateKeyboardSelection(s,VK_UP,false,false);
        Check(KeyboardFocusedSection(s)==0,"Up skipped the current section header");
        const auto selected=s.selectedFlags;
        ToggleGroupSection(s,0);
        Check(KeyboardFocusedSection(s)==0 && s.selectedFlags==selected,
            "header toggle lost keyboard focus or changed item selection");
        NavigateKeyboardSelection(s,VK_DOWN,false,false);
        Check(KeyboardFocusedSection(s)==1,"collapsed section trapped keyboard navigation");
        NavigateKeyboardSelection(s,VK_UP,false,false);
        Check(KeyboardFocusedSection(s)==0,"Up skipped a collapsed section header");
        NavigateKeyboardSelection(s,VK_END,false,false);
        Check(KeyboardFocusedSection(s)<0 && s.selected==s.total-1,"End failed to leave header focus");
        NavigateKeyboardSelection(s,VK_HOME,false,false);
        TypeToSelect(s,L'N');
        Check(KeyboardFocusedSection(s)<0,"type-to-select retained section header focus");
        // Header focus owns movement, while the old item remains the Shift
        // range anchor and Ctrl leaves its selection intact.
        s.sections[0].collapsed=false; s.sections[0].fraction=1.f; s.sections[0].started={};
        LayoutGroupSections(s);
        Select(s,s.total-1); const auto prior=s.selectedFlags;
        s.keyboardSectionKey=s.sections[0].key;
        NavigateKeyboardSelection(s,VK_DOWN,true,false);
        Check(s.selected==s.sections[0].first && s.selectedFlags==prior && KeyboardFocusedSection(s)<0,
            "Ctrl+Down used an old item instead of the focused first header");
        Select(s,s.total-1); const int anchor=s.anchor;
        s.keyboardSectionKey=s.sections[0].key;
        NavigateKeyboardSelection(s,VK_DOWN,false,true);
        Check(s.selected==s.sections[0].first && s.anchor==anchor &&
            s.selectedFlags[0] && s.selectedFlags[size_t(anchor)],"Shift+Down lost header origin or existing range anchor");
        s.keyboardSectionKey=s.sections[1].key;
        NavigateKeyboardSelection(s,VK_UP,true,false);
        Check(s.selected==s.sections[0].end-1,"Ctrl+Up did not move to the item preceding the focused header");
        s.keyboardSectionKey=s.sections[1].key;
        const int page=std::clamp(s.sections[1].first+std::max(1,VisibleRows(s)-2)*s.itemsPerRow,0,s.total-1);
        NavigateKeyboardSelection(s,VK_NEXT,true,false);
        Check(s.selected==page,"Page movement used the old item instead of the focused header");
    }
    ShutDownFrames(); g_frameStopping=false;
    g_smooth=smooth; g_autoRefitColumns=automatic;
    g_writeFactory.Reset();
    std::cout<<"PASS: independent tab-owned GPU lanes; blocked startup/coalescing, immutable large names/selection/images/clipboard, revision-consistent content, unpumped-owner scroll and grid zoom, stale receipts, warm hide/resume and drained teardown\n";
}
// Input ownership is exercised synchronously with private USER windows. No GPU
// lane, desktop input, provider lookup, elapsed-time assertion or queued key is needed.
static void TestKeyboardArrowSelection(bool headers) {
    WorkerComApartment apartment;
    StyleFixture::Session style;
    ModifierFixture::Session modifiers;
    PointerFixture::Session pointer; PointerFixture::held=false;
    AnimationClockFixture::Freeze clock;
    const bool smooth=g_smooth.exchange(false);
    Check(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(g_writeFactory.ReleaseAndGetAddressOf()))),"keyboard fixture fonts");
    for(UINT mode:{FVM_DETAILS,FVM_LIST,FVM_SMALLICON,FVM_ICON,FVM_THUMBNAIL,FVM_TILE,FVM_CONTENT})
    for(bool rtl:{false,true}) for(bool grouped:{false,true}) {
        Regression::Scope scope("keyboard mode="+std::to_string(mode)+" rtl="+std::to_string(rtl)+
            " grouped="+std::to_string(grouped)+" headers="+std::to_string(headers));
        PresentationFixture::Tab tab(L"isolated keyboard",60,rtl,false,grouped);
        auto& s=tab.state;
        FocusFixture::Session focus(tab.frame,s.hwnd);
        ApplyViewLayout(s,{mode,48},false); UpdateMetrics(s); LayoutGroupSections(s);
        const UINT previous=rtl ? VK_RIGHT:VK_LEFT, next=rtl ? VK_LEFT:VK_RIGHT;
        const auto fresh=[&] {
            s.keyboardSectionKey.reset(); s.selected=s.anchor=-1;
            s.selectedFlags.Fill(0); ClearPostDeletionCaret(s);
            ClearPointerHover(s,false); SetScrollImmediate(s,0.f);
        };
        const auto single=[&](int expected) {
            Check(s.selected==expected && s.anchor==expected && s.selectedFlags[size_t(expected)] &&
                s.selectedFlags.Count(0,s.selectedFlags.size())==1 && KeyboardFocusedSection(s)<0,
                "arrow did not select the independently expected single item");
        };
        if(headers) {
            if(!grouped) continue;
            fresh(); Select(s,19);
            NavigateKeyboardSelection(s,next,false,false); single(20);
            NavigateKeyboardSelection(s,previous,false,false); single(19);
            Check(std::none_of(s.sections.begin(),s.sections.end(),[](const auto& g){return g.collapsed;}),
                "item arrow collapsed a section");
            // Skip hidden rows and a collapsed group in both directions.
            ToggleGroupSection(s,1); Select(s,19);
            NavigateKeyboardSelection(s,next,false,false); single(40);
            NavigateKeyboardSelection(s,previous,false,false); single(19);
            FocusGroupHeader(s,0);
            const auto selected=s.selectedFlags; const int row=s.selected,anchor=s.anchor;
            for(UINT key:{previous,previous,next,next}) {
                NavigateKeyboardSelection(s,key,false,false);
                Check(s.sections[0].collapsed==(key==previous) && s.sections[1].collapsed &&
                    KeyboardFocusedSection(s)==0 && s.selectedFlags==selected && s.selected==row && s.anchor==anchor,
                    "focused header direction changed selection, another group, or reversed on repeat");
            }
            continue;
        }
        for(UINT key:{VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN}) {
            fresh();
            const int seed=grouped ? 21 : 5;
            // Keep the seed below the sticky heading's reserved body band.
            SetScrollImmediate(s,DocumentRowTop(s,seed)-(grouped ? GroupHeadingHeight(s) : 0.f));
            POINT point{LONG(ListStartX(s)+DocumentRowLeft(s,seed)+
                (s.gridView ? s.itemWidth*.5f : 100.f)),
                LONG(s.headerPx+DocumentRowTop(s,seed)-s.scrollNow+s.rowPx*.5f)};
            if (rtl) {RECT client{}; ViewClientRect(s,&client); point.x=client.right-point.x;}
            Check(RowFromPoint(s,point.y,point.x)==seed,"hover fixture cursor is not over the intended visible item" );
            PointerFixture::At(s.hwnd,point);
            NavigateKeyboardSelection(s,key,false,false); single(seed);
            Check(s.hovered<0 && s.pointerHoverSuppressed,"keyboard retained a pointer selection highlight");
            // Subsequent horizontal keys must move, even across group boundaries.
            NavigateKeyboardSelection(s,next,false,false); single(seed+1);
            NavigateKeyboardSelection(s,previous,false,false); single(seed);
            RefreshHoverUnderCursor(s);
            Check(s.hovered<0,"stationary pointer reclaimed keyboard ownership");
            fresh(); PointerFixture::At(s.hwnd,POINT{-20,-20});
            NavigateKeyboardSelection(s,key,false,false); single(0);
        }
        fresh(); s.hovered=s.total+10;
        for(UINT key:{VK_LEFT,VK_RIGHT,VK_UP,VK_DOWN})
            Check(KeyboardNavigationTarget(s,key)==0,"stale hover defeated the first-item fallback");
        s.hovered=5; s.restoredKeyboardRow=8;
        Check(KeyboardNavigationTarget(s,previous)==7 && KeyboardNavigationTarget(s,next)==9,
            "hover displaced the restored keyboard position");
        s.restoredKeyboardRow=-1; s.vacantKeyboardRow=8;
        Check(KeyboardNavigationTarget(s,previous)==7 && KeyboardNavigationTarget(s,next)==9,
            "hover displaced the vacant keyboard position");
    }
    ShutDownFrames(); g_frameStopping=false; g_smooth=smooth; g_writeFactory.Reset();
    std::cout<<"PASS: isolated keyboard arrows headers="<<headers<<" across view modes, grouping and RTL\n";
}
#else
static void TestKeyboardArrowSelection(bool) {Check(false,"keyboard grouping model unavailable");}
static void TestPresentationOwners() {Check(false,"presentation still runs on Explorer's owner thread");}
#endif
