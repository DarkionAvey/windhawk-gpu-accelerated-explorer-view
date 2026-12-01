// Expanded-folder branch lines: DrawInlineTreeBranch and its :hover and
// :selected states take border width, color, opacity and style; a state whose
// border resolves to nothing draws no line while the other states still draw.
// Pixels are read back from the production line drawing in a private target;
// expectations come from the theme values and DPI arithmetic.
static void TestThemedBranchLines() {
    using namespace ThemeRegression;
    StyleFixture::Session style;
    OptionEffects::Settings settings; Fonts(); Surface surface;
    {
        Regression::Scope scope("parsing and inheritance");
        const auto parsed=Parse(LR"(<theme>
            <element name="DrawInlineTreeBranch" border-width="2px" border-style="dashed" border-color="#ff0000" />
            <element name="DrawInlineTreeBranch:hover" border-color="#00ff00"><dark border-style="dotted" /></element>
            <element name="DrawInlineTreeBranch:selected" border-width="0" border-style="invalid" /></theme>)");
        for(size_t mode:{0u,1u}) {
            const auto& lines=parsed->branchLines[mode];
            Check(parsed->branchLinesThemed[mode],"branch elements did not enable themed lines");
            Check(lines[0].borderWidth==2.f && lines[0].borderStyle==Theme::BorderStyle::Dashed,"base branch line properties");
            Check(lines[1].borderWidth==2.f && lines[1].borderColor.rgb!=lines[0].borderColor.rgb,
                "hover did not inherit the width or override the color");
            Check(lines[1].borderStyle==(mode ? Theme::BorderStyle::Dotted : Theme::BorderStyle::Dashed),"hover dark block");
            Check(lines[2].borderWidth==0.f && lines[2].borderStyle==Theme::BorderStyle::Dashed,
                "selected override or invalid-value inheritance");
        }
        Check(!Parse(L"<theme />")->branchLinesThemed[0],"an unrelated theme themed the branch lines");
    }
    // Rows: an expanded folder (0) with three items (1-3). Row 2 is drawn: its
    // line runs the whole row, as there are items above and below it.
    auto rows=std::make_shared<std::vector<Entry>>(4);
    (*rows)[0].treeExpanded=true;
    for(size_t i=1;i<4;++i) (*rows)[i].treeDepth=1;
    surface.state.presentationEntries=rows; surface.state.total=4; surface.state.iconPx=16;
    enum class State {Normal,Hover,Selected};
    const auto render=[&](State which) {
        auto& s=surface.state;
        s.inlineGuideHotDepth=s.inlineGuideHotFirst=s.inlineGuideHotLast=-1;
        s.inlineGuideSelectedDepth=s.inlineGuideSelectedFirst=s.inlineGuideSelectedLast=-1;
        if(which==State::Hover) {s.inlineGuideHotDepth=0; s.inlineGuideHotFirst=0; s.inlineGuideHotLast=3;}
        if(which==State::Selected) {s.inlineGuideSelectedDepth=0; s.inlineGuideSelectedFirst=0; s.inlineGuideSelectedLast=3;}
        return surface.Render([&](ViewState& state) {
            const float scale=state.presentationDpi/96.f;
            ItemGeometry geometry{}; geometry.icon=D2D1::RectF(150*scale,20*scale,166*scale,36*scale);
            DrawInlineTreeBranches(state,2,(*rows)[2],geometry,10*scale,100*scale,0xffffff,1.f,float(Surface::width));
        });
    };
    // The line's columns at one height, and its last pixel.
    struct Line {int left=-1,width=0; DWORD color=0;};
    const auto measure=[](const std::vector<DWORD>& pixels,int y) {
        Line line;
        for(int x=0;x<int(Surface::width);++x) {
            const DWORD p=At(pixels,x,y);
            if(!Channel(p,24)) continue;
            if(line.left<0) line.left=x;
            ++line.width; line.color=p;
        }
        return line;
    };
    const auto blank=[](const std::vector<DWORD>& pixels) {
        return std::all_of(pixels.begin(),pixels.end(),[](DWORD p){return p==0;});
    };
    for(UINT dpi:{96u,144u,192u}) for(bool rtl:{false,true}) {
        Regression::Scope scope("branch theme dpi="+std::to_string(dpi)+" rtl="+std::to_string(rtl));
        surface.state.presentationDpi=dpi; surface.state.rtlLayout=rtl;
        const int y=MulDiv(60,dpi,96);
        const auto expectWidth=[&](float px) {return std::max(1,int(std::lround(px*dpi/96.f)));};
        Load(settings,L"");
        const Line builtIn=measure(render(State::Normal),y);
        Check(builtIn.width>0 && std::abs(int(Channel(builtIn.color,24))-int(std::lround(.14*255)))<=2,
            "an unthemed line lost its built-in brightness");
        Load(settings,LR"(<theme>
            <element name="DrawInlineTreeBranch" border-width="3px" border-color="#ff0000" />
            <element name="DrawInlineTreeBranch:hover" border-width="1px" border-color="#0000ff" />
            <element name="DrawInlineTreeBranch:selected" border-width="2px" border-color="#00ff00" border-opacity="50%" /></theme>)");
        const Line normal=measure(render(State::Normal),y), hover=measure(render(State::Hover),y),
            selected=measure(render(State::Selected),y);
        Check(normal.width==expectWidth(3.f) && normal.color==0xffff0000u,"the normal line's width or color differs from the theme");
        Check(hover.width==expectWidth(1.f) && hover.color==0xff0000ffu,"the hovered line's width or color differs from the theme");
        Check(selected.width==expectWidth(2.f) && std::abs(int(Channel(selected.color,24))-128)<=1 &&
            Channel(selected.color,8)==Channel(selected.color,24) && !Channel(selected.color,16) && !Channel(selected.color,0),
            "the selected line's width, color or border-opacity differs from the theme");
        // Every state is centred on the same branch position.
        const auto centre2=[](const Line& line) {return 2*line.left+line.width;};
        Check(std::abs(centre2(normal)-centre2(hover))<=2 && std::abs(centre2(normal)-centre2(selected))<=2,
            "a state moved the line instead of restyling it");
        // A state that resolves to no line skips drawing; the others still draw.
        for(const wchar_t* off:{L"border-width=\"0px\"",L"border-style=\"none\"",L"border-color=\"transparent\"",L"border-opacity=\"0\""}) {
            Regression::Scope offScope("off="+Regression::Narrow(off));
            Load(settings,std::wstring(LR"(<theme><element name="DrawInlineTreeBranch" border-width="2px" border-color="#ff0000" )")+off+
                LR"( /><element name="DrawInlineTreeBranch:hover" border-width="2px" border-style="solid" border-color="#0000ff" border-opacity="100%" /></theme>)");
            Check(blank(render(State::Normal)),"a line the theme turned off still drew");
            Check(measure(render(State::Hover),y).color==0xff0000ffu,"turning one state off removed another state's line");
        }
        // Patterns along the line (vertical samples through its column).
        BorderPatterns([&](const wchar_t* pattern) {
            Load(settings,std::wstring(LR"(<theme><element name="DrawInlineTreeBranch" border-width="2px" border-color="#ff0000" border-style=")")+
                pattern+LR"(" /></theme>)");
            const auto pixels=render(State::Normal);
            int column=-1;
            for(int x=0;x<int(Surface::width) && column<0;++x)
                for(int a=MulDiv(15,dpi,96);a<MulDiv(105,dpi,96);++a) if(Channel(At(pixels,x,a),24)>64) {column=x; break;}
            std::vector<DWORD> run;
            for(int a=MulDiv(20,dpi,96);a<MulDiv(100,dpi,96);++a) run.push_back(column<0 ? 0 : At(pixels,column,a));
            return run;
        });
        surface.state.themeHighContrast=true;
        Load(settings,Element(L"DrawInlineTreeBranch",LR"(border-width="0px")"));
        Check(measure(render(State::Normal),y).width>0,"high contrast did not keep the built-in lines");
        surface.state.themeHighContrast=false;
    }
    Load(settings,L"");
    DropTarget(surface.state); BorderCacheReleased(surface.state.themeBorderStrokes);
    std::cout<<"PASS: branch lines take theme width/color/opacity/style per normal, hover and selected state; "
        "off values skip only that state; DPI/RTL; built-in look and high contrast\n";
}
