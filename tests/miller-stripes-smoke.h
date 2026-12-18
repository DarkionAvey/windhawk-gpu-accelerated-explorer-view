#pragma once
// Zebra stripes in Miller columns under everything at once: six columns, each
// with its own random sort and grouping, some long (they scroll) and some so
// short that half the column is empty. A pinch zooms in and out without end,
// as fingers on a touch screen do, the strip scrolls sideways without end,
// and other programs make, change and delete files (some columns sorted by
// date modified, so a change moves its row).
// Every frame is painted by the view's own Paint and read back. The
// independent expectation is the drawn rows themselves: a stripe is ink only
// on a drawn row (never on empty space or on a row that is gone), and once
// rows stand still, every other row of each group carries one, the first row
// of a group in grouped lists and the second in ungrouped lists.
namespace MillerStripes {
using namespace InlineLive;
using namespace GroupLayoutFixture;
constexpr int kOpacity=80;           // Stripe opacity (%) for the test: drawn at half, alpha 102.
constexpr int kStripeAlpha=102;
constexpr int kInk=kStripeAlpha+2;   // Above this a pixel is a selection or the path, not a stripe.
// The view's own Paint into its backbuffer, read back (offscreen: the swap
// chain is set aside so nothing is presented). Alpha only: the view clears to
// transparent, and a stripe is the only ink at the sampled x.
struct Pixels {
    std::vector<BYTE> alpha;
    UINT width=0,height=0;
    BYTE At(LONG x,LONG y) const {
        if(x<0 || y<0 || x>=LONG(width) || y>=LONG(height)) return 0;
        return alpha[size_t(y)*width+size_t(x)];
    }
    explicit Pixels(ViewState& s) {
        auto swap=std::move(s.swapChain);
        Paint(s);
        s.swapChain=std::move(swap);
        const auto size=s.backbuffer->GetPixelSize();
        ComPtr<ID2D1Bitmap1> cpu;
        const auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            s.backbuffer->GetPixelFormat());
        Check(SUCCEEDED(s.target->CreateBitmap(size,nullptr,0,&props,&cpu)) &&
            SUCCEEDED(cpu->CopyFromBitmap(nullptr,s.backbuffer.Get(),nullptr)),"stripe readback");
        D2D1_MAPPED_RECT map{};
        Check(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ,&map)),"stripe map");
        width=size.width; height=size.height;
        alpha.resize(size_t(width)*height);
        for(UINT y=0;y<height;++y) for(UINT x=0;x<width;++x) alpha[size_t(y)*width+x]=map.bits[y*map.pitch+x*4+3];
        cpu->Unmap();
    }
};
// A folder of `files` files over every date, size and type group.
inline void Build(const std::wstring& folder,int files,int seed) {
    InlineDirs::MakeFolder(folder);
    Fill(folder,files,seed);
}
// One column's drawn rows, as the view places them this frame (window y).
struct Drawn { int index; float top,bottom; };
// Checks column `c` (bound) against the frame `p`. settled: the rows stand
// still. backdrop: rows move (a file came or went) at the row height their
// motion began with; the stripes are then a backdrop the rows slide over,
// which grows or shrinks where the rows change, so they need not lie on a row.
inline void CheckColumn(ViewState& s,size_t c,const Pixels& p,bool settled,bool backdrop,int frame) {
    const auto& column=s.miller.columns[c];
    const float offsetY=MillerColumnOffsetY(s,column);
    float left=0.f,opacity=1.f;
    MillerColumnPlace(s,c,left,opacity);
    if(opacity<1.f) return; // Fading in: its pixels are mixed with the layer's.
    const float start=RowBackgroundStartX(s),end=RowBackgroundEndX(s);
    // Right of the names, left of a folder's chevron, inside the rounded ends.
    const LONG x=LONG(std::floor(s.listOriginX+start+(end-start)*.62f));
    RECT full{};
    FullClientRect(s,&full);
    if(x<2 || x>=full.right-2 || x>=LONG(p.width)-2 || x<=LONG(s.listOriginX)+2 || x>=LONG(s.listOriginX+column.width)-2) return;
    const float low=float(s.headerPx),high=low+float(ViewHeight(s));
    const float progress=CurrentRowProgress(s);
    std::set<int> painted;
    for(int i:VisibleItemRows(s,float(kRowTransitionOverscan))) painted.insert(i);
    if(s.rowTransitionActive) for(size_t i=0;i<s.rowMotion.size();++i)
        painted.insert(s.groupingLayoutTransition ? s.rowMotion[i].newIndex : s.rowMotionFirst+int(i));
    // Group headings, where they are drawn this frame (they draw their own line).
    std::vector<std::pair<float,float>> headings;
    for(size_t g=0;g<s.sections.size();++g) {
        const auto visual=LayoutGroupHeader(s,g,progress);
        headings.emplace_back(visual.top+offsetY-1.f,visual.top+visual.height+offsetY+1.f);
    }
    std::vector<Drawn> rows;
    for(int i:painted) {
        if(i<0 || i>=s.total) continue;
        const auto visual=LayoutRowVisual(s,i,progress);
        if(visual.opacity<=.05f || visual.height<=.5f) continue;
        rows.push_back({i,visual.top+offsetY,visual.top+visual.height+offsetY});
    }
    const auto where=[&](const char* what,LONG y,BYTE a,LONG x) {
        std::cout<<"STRIPE column="<<c<<" frame="<<frame<<" x="<<x<<" y="<<y<<" alpha="<<int(a)<<" "<<what
            <<" total="<<s.total<<" sections="<<s.sections.size()<<" row="<<s.rowPx<<" scroll="<<s.scrollNow
            <<" header="<<s.headerPx<<" view="<<ViewHeight(s)<<" offsetY="<<offsetY
            <<" rowMotion="<<s.rowTransitionActive<<" zoom="<<s.zoomAnimating<<" pinch="<<s.touchpadPinching
            <<" extent="<<s.zebraExtentAnimating<<" groups="<<s.groupAnimating<<" origin="<<s.listOriginX<<" width="<<column.width
            <<" start="<<start<<" end="<<end<<" strip="<<s.horizontalScroll<<"/"<<HorizontalScrollLimit(s)<<std::endl;
        // The ink down the sampled x, as runs of one alpha.
        std::cout<<"  ink";
        for(LONG y0=0;y0<LONG(p.height);) {
            LONG y1=y0;
            while(y1<LONG(p.height) && p.At(x,y1)==p.At(x,y0)) ++y1;
            if(p.At(x,y0)) std::cout<<" "<<y0<<".."<<y1<<":"<<int(p.At(x,y0));
            y0=y1;
        }
        std::cout<<std::endl<<"  across y="<<y<<":";
        for(LONG x0=0;x0<LONG(p.width);) {
            LONG x1=x0;
            while(x1<LONG(p.width) && p.At(x1,y)==p.At(x0,y)) ++x1;
            if(p.At(x0,y)) std::cout<<" "<<x0<<".."<<x1<<":"<<int(p.At(x0,y));
            x0=x1;
        }
        std::cout<<std::endl<<"  columns";
        for(size_t k=0;k<s.miller.columns.size();++k) std::cout<<" "<<MillerColumnOriginX(s,k)<<"+"<<s.miller.columns[k].width;
        std::cout<<std::endl;
        for(const auto& r:rows) std::cout<<"  row "<<r.index<<" "<<r.top<<".."<<r.bottom<<std::endl;
        for(size_t g=0;g<s.sections.size();++g) {
            const auto& section=s.sections[g];
            std::cout<<"  group "<<g<<" items "<<section.first<<".."<<section.end<<" doc "<<section.documentTop<<".."
                <<section.documentEnd<<" fraction="<<section.fraction<<std::endl;
        }
    };
    // 1. No ghost stripe: ink at the sampled x lies on a drawn row.
    if(!backdrop) {
        const LONG top=LONG(std::ceil(std::max(low,offsetY+low))),bottom=LONG(std::min(high,float(full.bottom)));
        for(LONG y=top;y<bottom;++y) {
            const BYTE a=p.At(x,y);
            // A stripe's inside (its edges are blended), not a heading's line or text.
            if(a<kStripeAlpha-2 || a>kInk) continue;
            const float middle=float(y)+.5f;
            if(std::any_of(headings.begin(),headings.end(),[&](const auto& h) { return middle>=h.first && middle<=h.second; })) continue;
            const bool onRow=std::any_of(rows.begin(),rows.end(),[&](const Drawn& r) {
                return middle>=r.top-1.5f && middle<=r.bottom+1.5f; });
            if(!onRow) where("ink where no row is drawn",y,a,x);
            Check(onRow,"a stripe was drawn where no row is");
        }
    }
    if(!settled) return;
    // 2. Rows standing still: the stripes alternate within each group, from
    // the group's own first row, and keep that while the rows stand still.
    for(const auto& r:rows) {
        if(r.top<low+1.f || r.bottom>high-1.f) continue; // Not fully in view.
        if(std::any_of(headings.begin(),headings.end(),[&](const auto& h) { return h.first<r.bottom && h.second>r.top; }))
            continue; // Under a heading (one sticks to the top over the rows).
        int slot=r.index;
        bool grouped=false;
        for(const auto& section:s.sections) if(r.index>=section.first && r.index<section.end) {
            slot=r.index-section.first; grouped=true;
        }
        if(!s.sections.empty() && !grouped) continue;
        const bool striped=grouped ? !(slot&1) : (slot&1);
        // Where the row holds no name: its middle half one alpha at one of a
        // few places right of the start (a name at large zoom reaches far).
        const LONG y=LONG(std::floor((r.top+r.bottom)*.5f));
        const LONG y0=LONG(std::ceil(r.top+(r.bottom-r.top)*.25f)),y1=LONG(std::floor(r.bottom-(r.bottom-r.top)*.25f));
        LONG clear=-1;
        for(float at:{.62f,.75f,.88f}) {
            const LONG candidate=LONG(std::floor(s.listOriginX+start+(end-start)*at));
            if(candidate>=LONG(s.listOriginX+column.width)-2 || candidate>=full.right-2 || candidate>=LONG(p.width)-2) continue;
            bool even=true;
            for(LONG v=y0;v<=y1 && even;++v) even=abs(int(p.At(candidate,v))-int(p.At(candidate,y)))<=2;
            if(even) { clear=candidate; break; }
        }
        if(clear<0) continue; // Names everywhere: nothing to judge on this row.
        const BYTE a=p.At(clear,y);
        if(a>kInk) continue; // Selected or on the path: drawn over the stripe.
        const bool ink=a>=kStripeAlpha-2;
        if(ink!=striped) where(striped ? "a striped row has no stripe" : "a plain row has a stripe",y,a,clear);
        Check(ink==striped,striped ? "a row lost its stripe" : "a stripe was drawn on the wrong row");
    }
}
} // namespace MillerStripes

static void TestMillerStripes(const std::wstring& fixture,int width,int height,unsigned seed) {
    using namespace MillerStripes;
    Regression::Scope size("window="+std::to_string(width)+"x"+std::to_string(height)+" seed="+std::to_string(seed));
    MillerParity::MillerOn miller;
    ModifierFixture::Session modifiers;
    struct Options {
        bool zebra=g_zebra.exchange(true),empty=g_emptyRows.exchange(false),smooth=g_smooth.exchange(true);
        int opacity=g_zebraOpacity.exchange(kOpacity);
        ~Options() { g_zebra=zebra; g_emptyRows=empty; g_smooth=smooth; g_zebraOpacity=opacity; }
    } options;
    // Six columns: short (half empty) and long ones in turn, as a Miller
    // stack from a nearly empty place (This PC) into deep folders.
    const auto root=JoinPath(fixture,L"miller-stripes-"+std::to_wstring(seed));
    const wchar_t* names[]={L"a",L"b",L"c",L"d",L"e",nullptr};
    const int files[]={2,36,3,40,2,30};
    std::wstring folder=root;
    std::vector<std::wstring> folders;
    for(size_t i=0;i<6;++i) {
        Build(folder,files[i],int(seed+i*5));
        folders.push_back(folder);
        if(names[i]) folder=JoinPath(folder,names[i]);
    }
    Live live(root,files[0]+1);
    auto& s=live.state;
    s.startupAnimationsSuppressed=false;
    AnimationClockFixture::Freeze clock;
    live.keepMotion=true;
    Check(SetWindowPos(s.hwnd,nullptr,0,0,width,height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE),"PRECONDITION: resize");
    UpdateMetrics(s); UpdateColumns(s);
    MillerParity::PresentList(live);
    for(size_t c=0;c+1<folders.size();++c) {
        const int row=MillerParity::Row(s,c,names[c]);
        Check(row>=0,"PRECONDITION: the next folder is not in its column");
        OpenMillerFolder(s,c,row);
        live.Settle("PRECONDITION: the opened folder did not list");
    }
    Check(s.miller.columns.size()==6,"PRECONDITION: the folders did not open as six columns");
    RECT full{};
    FullClientRect(s,&full);
    const float viewport=float(full.right-full.left);
    for(auto& column:s.miller.columns) column.userWidth=viewport*.3f;
    FitMillerColumns(s);
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    s.qpcFrequency=double(frequency.QuadPart);
    const LONGLONG tick8=frequency.QuadPart/125; // One 8 ms frame.
    for(int i=0;i<200 && (s.horizontalAnimating || s.miller.heldEnd>0.f || s.animationActive);++i) {
        AnimationClockFixture::instant.QuadPart+=tick8; AdvanceAnimationFrame(s,false);
    }
    Check(s.miller.stripWidth>viewport*1.3f,"PRECONDITION: the strip is not wider than the view");
    // A fixed sequence for each seed (xorshift), the same in every run.
    unsigned random=seed*2654435761u+1u;
    const auto chance=[&](unsigned n) { random^=random<<13; random^=random>>17; random^=random<<5; return random%n; };
    constexpr const PROPERTYKEY* sorts[]={&PKEY_ItemNameDisplay,&PKEY_Size,&PKEY_DateModified,&PKEY_ItemTypeText};
    constexpr const PROPERTYKEY* groups[]={&PKEY_Null,&PKEY_ItemTypeText,&PKEY_DateModified,&PKEY_Size};
    // Each column's own order and grouping: the first one grouped, as This PC is.
    const auto arrange=[&](size_t c,bool modified) {
        const SORTCOLUMN sort{modified ? PKEY_DateModified : *sorts[chance(4)],chance(2) ? SORT_ASCENDING : SORT_DESCENDING};
        const auto* group=c==0 ? &PKEY_ItemTypeText : groups[chance(4)];
        ShellGroupSpec grouping;
        grouping.enabled=!SameKey(*group,PKEY_Null);
        if(grouping.enabled) { grouping.key=*group; grouping.ascending=chance(2); }
        if(c==0) {
            Check(SUCCEEDED(s.folderView->SetGroupBy(grouping.key,grouping.ascending)),"PRECONDITION: Explorer refused the grouping");
            ReconcileShellGrouping(s,true);
            Check(SUCCEEDED(s.folderView->SetSortColumns(&sort,1)),"PRECONDITION: Explorer refused the sort");
            RefreshSortFromExplorer(s,true,true,true);
        } else ApplyMillerArrangement(s,nullptr,s.miller.columns[c].scope,{sort},grouping);
    };
    for(size_t c=0;c<6;++c) arrange(c,c%2==1);
    live.Settle("PRECONDITION: the arrangements did not apply");
    int frame=0;
    std::vector<std::pair<unsigned long long,float>> motionRow(6);
    // One drawn 8 ms frame: painted, read back and checked in every column.
    const auto draw=[&] {
        ++frame;
        AnimationClockFixture::instant.QuadPart+=tick8;
        AdvanceAnimationFrame(s,false);
        const Pixels p(s);
        for(size_t c=0;c<s.miller.columns.size();++c) {
            ColumnBinding bound(s,c,true);
            Regression::Scope in("column "+std::to_string(c));
            const bool settled=!s.rowTransitionActive && !s.zebraExtentAnimating && !s.groupAnimating &&
                MillerColumnProgress(s,c)>=1.f;
            // The row height when this column's rows began to move.
            if(s.rowTransitionActive && motionRow[c].first!=s.rowSceneRevision) motionRow[c]={s.rowSceneRevision,s.rowPx};
            const bool backdrop=s.rowTransitionActive && motionRow[c].second==s.rowPx;
            CheckColumn(s,c,p,settled,backdrop,frame);
            // The frame's clock starts with the first drawn frame (the presenter's receipt).
            if(s.rowTransitionActive) {
                if(!s.rowTransitionStartedQpc.QuadPart) {
                    s.rowTransitionStartedQpc=AnimationClockFixture::instant; s.rowTransitionPresentedProgress=0.f;
                } else {
                    s.rowTransitionPresentedProgress=LayoutTransitionProgress(s,true,s.rowTransitionStartedQpc);
                    if(s.rowTransitionPresentedProgress>=1.f) StopRowTransition(s);
                }
            }
        }
    };
    draw();
    // The zoom never stops, between the smallest and largest row height and
    // back: 60 frames of a pinch (two fingers over a column, a small step each
    // frame), then 60 of Ctrl+wheel (a notch every 6 frames, each retargeting
    // the animated zoom before it ends), and again.
    POINT contact{LONG(viewport*.25f),LONG(s.headerPx+float(ViewHeight(s))*.4f)};
    float pinch=.035f;
    int notch=1,wheelEnds=0;
    float stripLow=s.horizontalScroll,stripHigh=s.horizontalScroll;
    int sideways=1,pinchEnds=0,changes=0,arrangements=0;
    for(int tick=0;tick<720;++tick) {
        Regression::Scope at("tick "+std::to_string(tick));
        const bool pinching=tick/60%2==0;
        if(pinching) {
            if(!s.touchpadPinching) ApplyManipulationPinch(s,0.f,&contact); // The fingers land.
            // The pinch turns at either zoom limit.
            if(pinch>0.f ? s.touchpadPinchHeight96>=MaxZoomHeight96(s)-.5 : s.touchpadPinchHeight96<=MinZoomHeight96(s)+.5) {
                pinch=-pinch; ++pinchEnds;
            }
            ApplyManipulationPinch(s,pinch,&contact);
        } else {
            if(s.touchpadPinching) StopTouchpad(s,false); // The fingers lift.
            if(tick%6==0) {
                const double height=PresentedZoomHeight96(s);
                if(notch>0 ? height>=MaxZoomHeight96(s)-.5 : height<=MinZoomHeight96(s)+.5) { notch=-notch; ++wheelEnds; }
                HorizontalWheel::Turn(s,WM_MOUSEWHEEL,notch*WHEEL_DELTA,MK_CONTROL,contact);
            }
        }
        // The strip moves sideways, turning at either end and every 120 frames
        // (the pinch keeps the columns under the fingers and pulls it back).
        {
            if(tick%120==119 || (sideways>0 ? s.horizontalTarget>=HorizontalScrollLimit(s) : s.horizontalTarget<=0.f)) sideways=-sideways;
            HorizontalWheel::Turn(s,WM_MOUSEWHEEL,-sideways*WHEEL_DELTA,MK_SHIFT,contact);
        }
        if(tick%24==11) {
            // Another program makes, changes or deletes a file of a column.
            const size_t c=chance(6);
            const auto& in=folders[c];
            std::vector<std::wstring> present;
            for(const auto& item:std::filesystem::directory_iterator(in))
                if(item.is_regular_file()) present.push_back(item.path().wstring());
            const unsigned kind=present.size()<2 ? 0 : chance(3);
            ++changes;
            if(kind==0) MakeFile(JoinPath(in,L"new-"+std::to_wstring(changes)+L".txt"));
            else if(kind==1) Grow(present[chance(unsigned(present.size()))],DWORD(100+changes*977%30000));
            else Check(DeleteFileW(present[chance(unsigned(present.size()))].c_str()),"PRECONDITION: delete the file");
            live.Changed();
            Check(s.miller.columns.size()==6,"a column closed");
        }
        if(tick%90==60) {
            // A column's own Sort by and Group by changes while everything moves.
            arrange(chance(6),chance(2)!=0);
            ++arrangements;
        }
        stripLow=std::min(stripLow,s.horizontalScroll); stripHigh=std::max(stripHigh,s.horizontalScroll);
        draw();
    }
    Check(pinchEnds>=1 && wheelEnds>=1,"PRECONDITION: the zoom did not go both ways");
    Check(stripHigh-stripLow>=HorizontalScrollLimit(s)*.5f,"PRECONDITION: the strip did not move over half its way");
    // Everything stops: the rows come to rest and every stripe is in its place.
    StopTouchpad(s,false);
    for(int i=0;i<120;++i) draw();
    std::cout<<"PASS: "<<width<<"x"<<height<<" seed "<<seed<<": "<<frame<<" frames of pinch zoom and sideways scroll, "
        <<changes<<" file changes and "<<arrangements<<" new arrangements; every stripe lies on a drawn row in its place\n";
}
