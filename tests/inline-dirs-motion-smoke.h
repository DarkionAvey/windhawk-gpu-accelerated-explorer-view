// Motion around expanding folders: group headings pushed out of view slide
// there (and back in), row stripes shift with their rows at full height, and
// a header sort re-orders expanded folders without motion while Explorer's
// own sort command animates. Private fixture folders, the production names
// and tree lanes, the frozen animation clock and pixel readback of the
// presented frame. No manufactured messages or user folders.
namespace InlineMotion {
using namespace InlineDirs;

// root\{alpha\{f00..fNN.txt}, beta\, gamma\, zeta.txt}: grouped by name,
// alpha's listing is taller than the window.
inline std::wstring MakeTall(const std::wstring& fixture,const wchar_t* name,int children) {
    const auto root=JoinPath(fixture,name);
    MakeFolder(root);
    const auto alpha=JoinPath(root,L"alpha");
    MakeFolder(alpha);
    for(int i=0;i<children;++i) {
        wchar_t leaf[16]; swprintf_s(leaf,L"f%02d.txt",i);
        MakeFile(JoinPath(alpha,leaf));
    }
    MakeFolder(JoinPath(root,L"beta"));
    MakeFolder(JoinPath(root,L"gamma"));
    MakeFile(JoinPath(root,L"zeta.txt"));
    return root;
}
inline void Relist(Tab& tab) {
    auto& s=tab.state;
    QueueDirectoryRefresh(s,true);
    auto names=WaitForComplete(*s.background,s.directoryToken);
    PublishDirectoryResult(*s.background,std::move(names)); ReceiveDirectoryResults(s); StopRowTransition(s);
}
inline void Group(Tab& tab) {
    tab.state.grouping.enabled=true; tab.state.grouping.key=PKEY_FileName;
    Relist(tab);
}
inline float ContentBottom(ViewState& s) { return float(ContentViewport(s).bottom); }
// A heading's window top from document arithmetic: header, the section's
// document position, the scroll.
inline float HeadingTop(ViewState& s,size_t i) { return s.headerPx+s.sections[i].documentTop-s.scrollNow; }
inline void Advance(ViewState& s,double ms) {
    AnimationClockFixture::instant.QuadPart+=LONGLONG(s.qpcFrequency*ms/1000.);
}
} // namespace InlineMotion

// Expanding a folder under group A pushes the headings below it down; one
// pushed past the bottom slides there (it is not faded in place), and
// collapsing brings it back from where it really was.
static void TestInlineDirsGroupedHeadingPush(const std::wstring& fixture) {
    using namespace InlineMotion;
    StyleFixture::Session style;
    OptionScope option(true);
    const auto root=MakeTall(fixture,L"inline-heading-push",60);
    Tab tab(root,96);
    auto& s=tab.state;
    Group(tab);
    Check(s.sections.size()==4,"PRECONDITION: four name groups (A, B, G, Z)");
    const size_t pushed=1; // B, right below alpha's group.
    const float bottom=ContentBottom(s);
    const float before=HeadingTop(s,pushed);
    Check(before<bottom,"PRECONDITION: B's heading starts in view");
    AnimationClockFixture::Freeze clock;
    bool judged=false;
    {
        Regression::Scope scope("expand pushes B out of view");
        tab.observe=[&] {
            if(!s.rowTransitionActive || judged) return;
            judged=true;
            const float after=HeadingTop(s,pushed);
            Check(after>bottom,"PRECONDITION: alpha's items push B below the view");
            Check(s.disappearingHeaders.empty(),"a heading that still exists was faded out instead of moved");
            const auto motion=std::find_if(s.groupHeaderMotion.begin(),s.groupHeaderMotion.end(),
                [&](const auto& m) {return m.sectionIndex==int(pushed);});
            Check(motion!=s.groupHeaderMotion.end() && !motion->entering,"B's heading has no motion to its new place");
            Check(std::fabs(motion->oldTop-before)<=.5f,"B's heading does not start where it was shown");
            const float middle=LayoutGroupHeader(s,pushed,.5f).top;
            Check(middle>before+1.f && middle<after-1.f,"B's heading does not travel towards its place below the view");
        };
        tab.Toggle(L"alpha");
        Check(judged,"expanding alpha started no motion");
    }
    {
        Regression::Scope scope("collapse brings B back");
        const float offscreen=HeadingTop(s,pushed);
        judged=false;
        tab.observe=nullptr;
        ToggleInlineFolder(s,tab.Row(L"alpha"));
        Check(s.rowTransitionActive,"collapsing alpha started no motion");
        Check(s.disappearingHeaders.empty(),"collapsing faded a heading out");
        const auto motion=std::find_if(s.groupHeaderMotion.begin(),s.groupHeaderMotion.end(),
            [&](const auto& m) {return m.sectionIndex==int(pushed);});
        Check(motion!=s.groupHeaderMotion.end() && !motion->entering,"B's heading did not slide back");
        Check(std::fabs(motion->oldTop-offscreen)<=.5f,"B's heading does not come from where it was below the view");
        Check(std::fabs(HeadingTop(s,pushed)-before)<=.5f,"B's heading does not return to its original place");
        StopRowTransition(s);
    }
    std::cout<<"PASS: headings pushed out of view by an expanding folder slide there and back, never fading in place\n";
}

// While rows move (expand, collapse), every stripe is a full row tall: it
// shifts with its row instead of growing or shrinking like an accordion.
// Measured from the presented pixels against the row height.
static void TestInlineDirsStripeMotion(const std::wstring& fixture,bool grouped) {
    using namespace InlineMotion;
    StyleFixture::Session style;
    OptionScope option(true);
    const bool oldZebra=g_zebra.exchange(true), oldEmpty=g_emptyRows.exchange(false);
    const int oldOpacity=g_zebraOpacity.exchange(80);
    struct Restore {
        bool zebra,empty; int opacity;
        ~Restore() {g_zebra=zebra; g_emptyRows=empty; g_zebraOpacity=opacity;}
    } restore{oldZebra,oldEmpty,oldOpacity};
    const auto root=MakeTall(fixture,grouped ? L"inline-stripes-grouped" : L"inline-stripes",12);
    Tab tab(root,96);
    auto& s=tab.state;
    if(grouped) Group(tab);
    s.nativeTextColor=s.nativeHeaderTextColor=RGB(255,255,255);
    auto swap=std::move(s.swapChain);
    // A sample column right of every column's text, inside the row background.
    float textEnd=0.f;
    for(const auto& column:s.columns) textEnd=std::max(textEnd,ListStartX(s)+column.end);
    const float backgroundEnd=RowBackgroundEndX(s);
    Check(backgroundEnd-textEnd>=8.f,"PRECONDITION: a text-free strip in the row background");
    const int x=int((textEnd+backgroundEnd)*.5f);
    AnimationClockFixture::Freeze clock;
    const auto runs=[&] {
        Paint(s);
        ComPtr<ID2D1Bitmap1> cpu;
        const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            s.backbuffer->GetPixelFormat());
        Check(SUCCEEDED(s.target->CreateBitmap(s.backbuffer->GetPixelSize(),nullptr,0,&props,&cpu)) &&
            SUCCEEDED(cpu->CopyFromBitmap(nullptr,s.backbuffer.Get(),nullptr)),"stripe readback");
        D2D1_MAPPED_RECT map{}; Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"stripe map");
        std::vector<std::pair<int,int>> found;
        const int top=int(std::ceil(s.headerPx)), end=int(ContentBottom(s));
        int start=-1;
        for(int y=top;y<end;++y) {
            const bool on=map.bits[size_t(y)*map.pitch+size_t(x)*4+3]!=0;
            if(on && start<0) start=y;
            if(!on && start>=0) { found.emplace_back(start,y); start=-1; }
        }
        cpu->Unmap();
        // Runs within a row of the viewport edges may be cut by them.
        std::vector<std::pair<int,int>> whole;
        for(const auto& run:found) if(run.first>top+s.rowPx && run.second<end-s.rowPx) whole.push_back(run);
        return whole;
    };
    // Headings blank the stripes under them; a run touching a heading's
    // presented rectangle is cut, not a stripe's own height.
    const auto besideHeading=[&](const std::pair<int,int>& run,float progress) {
        for(size_t i=0;i<s.sections.size();++i) {
            const auto visual=LayoutGroupHeader(s,i,progress);
            if(run.first<=visual.top+visual.height+1.f && run.second>=visual.top-1.f) return true;
        }
        return false;
    };
    // A whole stripe's height at rest, measured from the presented pixels
    // (the row highlight insets it): the height every stripe keeps in motion.
    float stripe=0.f;
    {
        const auto rest=runs();
        Check(!rest.empty(),"PRECONDITION: stripes at rest");
        for(const auto& run:rest) if(!grouped || !besideHeading(run,1.f)) { stripe=float(run.second-run.first); break; }
        Check(stripe>s.rowPx*.5f && stripe<=s.rowPx,"PRECONDITION: a whole stripe at rest");
    }
    const auto judge=[&](const char* what) {
        Regression::Scope scope(what);
        runs(); // The motion's first frame.
        // This offscreen target has no presenter: its receipt stamps the
        // first submission now, as the presenter's receipt would.
        if(!s.rowTransitionStartedQpc.QuadPart) s.rowTransitionStartedQpc=AnimationClockFixture::instant;
        // Half-way along the shipped curve, not half its duration.
        double half=0.; while(half<1. && EaseOutCubic(float(half))<.5f) half+=.005;
        Advance(s,kUiTransitionDurationMs*half);
        const auto found=runs();
        const float progress=LayoutTransitionProgress(s,s.rowTransitionActive,s.rowTransitionStartedQpc);
        if(!(progress>.05f && progress<.95f))
            std::cout<<"MOTION progress="<<progress<<" active="<<s.rowTransitionActive<<" started="<<s.rowTransitionStartedQpc.QuadPart
                <<" suppressed="<<s.startupAnimationsSuppressed<<std::endl;
        Check(progress>.05f && progress<.95f,"PRECONDITION: the motion is in flight");
        int whole=0;
        for(const auto& run:found) {
            if(grouped && besideHeading(run,progress)) continue;
            const int height=run.second-run.first;
            if(height<1 || float(height)>stripe+s.rowPx+1.f) {
                std::cout<<"STRIPE "<<run.first<<".."<<run.second<<" h="<<height<<" settled="<<stripe<<" p="<<progress<<std::endl;
                for(size_t i=0;i<s.sections.size();++i) {
                    const auto v=LayoutGroupHeader(s,i,progress);
                    std::cout<<"  heading "<<i<<" top="<<v.top<<" h="<<v.height<<std::endl;
                }
                for(int i=0;i<std::min(s.total,6);++i) {
                    const auto v=LayoutRowVisual(s,i,progress);
                    std::cout<<"  row "<<i<<" top="<<v.top<<" h="<<v.height<<std::endl;
                }
            }
            // A stripe moves with its row; one being repaired grows or shrinks
            // within its row and may fuse with a neighbour: never taller than
            // a stripe and one more row (no stretching).
            Check(height>=1 && float(height)<=stripe+s.rowPx+1.f,"a stripe stretched while rows move");
            ++whole;
        }
        Check(whole>=2,"PRECONDITION: whole stripes in view while rows move");
        Advance(s,kUiTransitionDurationMs+1.); runs();
    };
    bool judged=false;
    tab.observe=[&] {
        if(!s.rowTransitionActive || judged) return;
        judged=true;
        judge("expanding alpha");
    };
    tab.Toggle(L"alpha");
    Check(judged,"expanding alpha started no motion");
    ToggleInlineFolder(s,tab.Row(L"alpha"));
    Check(s.rowTransitionActive,"collapsing alpha started no motion");
    judge("collapsing alpha");
    StopRowTransition(s);
    tab.observe=nullptr;
    DropTarget(s); swap.Reset();
    std::cout<<"PASS: stripes shift with moving rows at full row height"<<(grouped ? " in a grouped folder" : "")<<"\n";
}

// The first frame of a collapse is the frame before it: the rows leaving the
// list are drawn as every row is (stripe, guide line, chevron, icon, name
// and detail columns) and only then close. Compared pixel by pixel against
// the settled frame, with stripes on and a folder among the leaving rows.
static void TestInlineDirsCollapseFirstFrame(const std::wstring& fixture,bool grouped) {
    using namespace InlineMotion;
    StyleFixture::Session style;
    OptionScope option(true);
    const bool oldZebra=g_zebra.exchange(true), oldEmpty=g_emptyRows.exchange(false);
    const int oldOpacity=g_zebraOpacity.exchange(80);
    struct Restore {
        bool zebra,empty; int opacity;
        ~Restore() {g_zebra=zebra; g_emptyRows=empty; g_zebraOpacity=opacity;}
    } restore{oldZebra,oldEmpty,oldOpacity};
    const auto root=MakeTall(fixture,grouped ? L"inline-collapse-frame-grouped" : L"inline-collapse-frame",6);
    MakeFolder(JoinPath(JoinPath(root,L"alpha"),L"inner")); // A leaving row with a chevron.
    Tab tab(root,96);
    auto& s=tab.state;
    if(grouped) Group(tab);
    s.nativeTextColor=s.nativeHeaderTextColor=RGB(255,255,255);
    auto swap=std::move(s.swapChain);
    AnimationClockFixture::Freeze clock;
    const auto image=[&] {
        Paint(s);
        ComPtr<ID2D1Bitmap1> cpu;
        const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            s.backbuffer->GetPixelFormat());
        Check(SUCCEEDED(s.target->CreateBitmap(s.backbuffer->GetPixelSize(),nullptr,0,&props,&cpu)) &&
            SUCCEEDED(cpu->CopyFromBitmap(nullptr,s.backbuffer.Get(),nullptr)),"frame readback");
        D2D1_MAPPED_RECT map{}; Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"frame map");
        const auto size=s.backbuffer->GetPixelSize();
        std::vector<unsigned char> pixels(size_t(size.width)*size.height*4);
        for(UINT32 y=0;y<size.height;++y)
            memcpy(pixels.data()+size_t(y)*size.width*4,map.bits+size_t(y)*map.pitch,size_t(size.width)*4);
        cpu->Unmap();
        return pixels;
    };
    tab.Toggle(L"alpha");
    Check(tab.Row(L"inner")>=0 && s.entries[size_t(tab.Row(L"inner"))].treeDepth==1,"PRECONDITION: alpha opened");
    StopRowTransition(s);
    Advance(s,kUiTransitionDurationMs+1.); // Its chevron settles too.
    const auto settled=image();
    ToggleInlineFolder(s,tab.Row(L"alpha"));
    Check(s.rowTransitionActive && !s.disappearingRows.empty(),"PRECONDITION: collapsing alpha started its motion");
    Check(LayoutTransitionProgress(s,s.rowTransitionActive,s.rowTransitionStartedQpc)<=0.f,"PRECONDITION: the collapse's first frame");
    const auto first=image();
    Check(first.size()==settled.size(),"frame size changed");
    // The whole frame: the rows that stay start with the stripes they had.
    const size_t end=first.size();
    size_t changed=0;
    for(size_t i=0;i<end;i+=4)
        for(size_t c=0;c<4;++c) if(std::abs(int(first[i+c])-int(settled[i+c]))>2) { ++changed; break; }
    if(changed) std::cout<<"COLLAPSE first frame differs from the settled frame in "<<changed<<" pixels"<<std::endl;
    Check(changed==0,"the collapse's first frame dropped part of the leaving rows");
    // Without groups a collapse that keeps the scroll ends on the same
    // stripes it started from: the backdrop stands still the whole way and
    // only the rows move over it. Sampled right of every column's text.
    if(!grouped) {
        float textEnd=0.f;
        for(const auto& column:s.columns) textEnd=std::max(textEnd,ListStartX(s)+column.end);
        const float backgroundEnd=RowBackgroundEndX(s);
        Check(backgroundEnd-textEnd>=8.f,"PRECONDITION: a text-free strip in the row background");
        const size_t x=size_t((textEnd+backgroundEnd)*.5f), width=s.backbuffer->GetPixelSize().width;
        Check(s.scrollNow==s.rowTransitionOldScroll,"PRECONDITION: the collapse keeps the scroll");
        const auto column=[&](const std::vector<unsigned char>& pixels) {
            std::vector<unsigned char> alpha;
            // Down to the end state's last row: past it the extra stripes
            // have to go, and do.
            const float bottom=std::min(ContentBottom(s),s.headerPx+DocumentHeight(s)-s.scrollNow);
            for(size_t y=size_t(std::ceil(s.headerPx));y<size_t(bottom);++y) alpha.push_back(pixels[(y*width+x)*4+3]);
            return alpha;
        };
        const auto before=column(settled);
        if(!s.rowTransitionStartedQpc.QuadPart) s.rowTransitionStartedQpc=AnimationClockFixture::instant;
        for(const double fraction:{.25,.5,.75}) {
            Advance(s,kUiTransitionDurationMs*.25);
            const float progress=LayoutTransitionProgress(s,s.rowTransitionActive,s.rowTransitionStartedQpc);
            Check(progress>0.f && progress<1.f,"PRECONDITION: the collapse is in flight");
            size_t moved=0; const auto now=column(image());
            for(size_t y=0;y<now.size();++y) if(std::abs(int(now[y])-int(before[y]))>2) ++moved;
            if(moved) std::cout<<"BACKDROP moved "<<moved<<" px at "<<fraction<<std::endl;
            Check(moved==0,"the stripes moved although the collapse starts and ends on the same stripes");
        }
    }
    StopRowTransition(s);
    DropTarget(s); swap.Reset();
    std::cout<<"PASS: the collapse starts from the settled frame"<<(grouped ? " in a grouped folder" : "")<<"\n";
}

// With item animations off, a header sort re-orders the open folder and its
// expanded folders without motion. Explorer's own sort command (the context
// menu and toolbar, observed through the view) still animates them.
static void TestInlineDirsLiveHeaderSortInstant(const std::wstring& fixture) {
    using namespace InlineSort;
    const auto root=MakeTree(fixture,L"live-header-instant");
    const bool interactions=g_animateItemInteractions.exchange(false);
    struct Restore { bool value; ~Restore() {g_animateItemInteractions=value;} } restore{interactions};
    Live live(root,4);
    auto& s=live.state;
    live.Open(L"alpha");
    const auto children=[&] {return ChildLeaves(live,live.Path(L"alpha"));};
    const auto order=children();
    Check(order.size()==3,"PRECONDITION: alpha's three items");
    {
        Regression::Scope scope("header sort");
        ClickSort(live,PKEY_ItemNameDisplay,SORT_DESCENDING);
        bool moved=false;
        Check(Eventually([&] {
            live.Pump(); ReceiveDirectoryResults(s); ReceiveInlineTreeResults(s);
            moved |= s.rowTransitionActive;
            return live.Idle();
        },30000),"the header sort did not complete");
        auto reversed=order; std::reverse(reversed.begin(),reversed.end());
        Check(children()==reversed,"PRECONDITION: the header sort re-ordered alpha's items");
        Check(!moved,"the header sort animated rows with item animations off");
    }
    {
        Regression::Scope scope("Explorer's sort command");
        SORTCOLUMN column{PKEY_ItemNameDisplay,SORT_ASCENDING};
        Check(SUCCEEDED(s.folderView->SetSortColumns(&column,1)),"Explorer's sort command");
        live.Pump();
        // The overlay's timer observes the view's sort with this call.
        RefreshSortFromExplorer(s,true);
        bool treeMoved=false;
        Check(Eventually([&] {
            live.Pump(false); ReceiveDirectoryResults(s);
            bool arriving=false;
            {
                ExclusiveSrwLock lock(s.background->directoryLock);
                arriving=!s.background->treeResults.empty();
            }
            if(arriving) {
                StopRowTransition(s);
                ReceiveInlineTreeResults(s);
                treeMoved |= s.rowTransitionActive;
            }
            return live.Idle();
        },30000),"Explorer's sort did not complete");
        Check(children()==order,"PRECONDITION: Explorer's sort re-ordered alpha's items");
        Check(treeMoved,"Explorer's sort command did not animate the expanded folder's items");
        StopRowTransition(s);
    }
    std::cout<<"PASS: a header sort re-orders expanded folders without motion; Explorer's sort command animates them\n";
}
