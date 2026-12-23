// Theme scenes rendered by the mod under test and judged from Windows' own
// composition of the window (see the harness header).

namespace ThemeRenderScenes {
using namespace ThemeRender;

// The theme's own row backgrounds and text colors, judged on every scene's rows.
constexpr COLORREF kSelected = RGB(0x2B, 0x5F, 0xD9), kSelectedText = RGB(0xFF, 0xFF, 0xFF);
constexpr COLORREF kHover = RGB(0xCF, 0xE3, 0xFF), kHoverText = RGB(0x0A, 0x2A, 0x66);
constexpr COLORREF kSelectedHover = RGB(0x1D, 0x3F, 0x9A);
inline std::wstring ListElements() {
    return L"<element name=\"FillSelectionRect:selected\" background=\"#2b5fd9\" text-color=\"#ffffff\" border-width=\"0\"/>"
        L"<element name=\"FillSelectionRect:hover\" background=\"#cfe3ff\" text-color=\"#0a2a66\" border-width=\"0\"/>"
        L"<element name=\"FillSelectionRect:selected:hover\" background=\"#1d3f9a\" text-color=\"#ffffff\" border-width=\"0\"/>";
}

// The kinds of row a list scene shows, in its file order: selected, hovered,
// plain. Every row's background and text color is the theme's (or the view's).
struct ListRows {
    std::vector<RECT> rows;
    std::vector<COLORREF> backdrops, texts;
    std::vector<const char*> kinds;
    POINT hoverPoint{};
    void HoverAgain(Session& session) {
        ++hoverPoint.x;
        session.Hover(hoverPoint, session.scene.files[1]);
    }
};
// Opens `scene` (files in order: selected, hovered, then plain rows), locates
// its rows and puts each in its state. Rows the theme draws (ListElements) are
// judged against it; native rows (no row elements) are measured as composed.
inline ListRows OpenList(Session& session, bool themedRows) {
    const auto& files = session.scene.files;
    ListRows list;
    const COLORREF view = session.scene.Background();
    const COLORREF selected = Blend(view, kSelected, kSelectionOpacity), hover = Blend(view, kHover, kHoverOpacity);
    list.rows = session.LocateRows();
    session.Select({files[0]});
    const RECT& hovered = list.rows[1];
    // Over the middle of the row, past where its name ends.
    list.hoverPoint = {(hovered.left + hovered.right) / 2, (hovered.top + hovered.bottom) / 2};
    session.Hover(list.hoverPoint, files[1]);
    const auto frame = session.Capture("rows-in-state");
    for (size_t i = 0; i < files.size(); ++i) {
        list.kinds.push_back(i == 0 ? "selected row" : i == 1 ? "hovered row" : "plain row");
        Regression::Scope scope(list.kinds.back());
        const COLORREF background = Majority(frame, list.rows[i]);
        std::cout << list.kinds.back() << " " << Text(list.rows[i]) << " background " << Hex(background) << "\n";
        list.backdrops.push_back(themedRows ? (i == 0 ? selected : i == 1 ? hover : view) : background);
        list.texts.push_back(i == 0 ? kSelectedText : i == 1 ? kHoverText : session.scene.TextColor());
        if (themedRows) Check(Distance(background, list.backdrops.back()) <= 2., "the row background is not the theme's (FillSelectionRect)");
        else if (i < 2) Check(Distance(background, view) > 2., "a native selected or hovered row shows no highlight");
    }
    return list;
}
// A row's text at `area`: its own text color on its own background, nothing else.
inline void JudgeRowText(const Frame& frame, const RECT& area, COLORREF backdrop, COLORREF text) {
    const auto foreign = NotBlendOf(frame, area, backdrop, text);
    const unsigned ink = Near(frame, area, text, 10.);
    std::cout << "  text " << Text(area) << " ink=" << ink << " foreign=" << foreign.count;
    if (foreign.count) std::cout << " worst=" << Hex(foreign.worst);
    std::cout << "\n";
    Check(ink > unsigned(Height(area)), "the row's text is not its text color");
    Check(foreign.count == 0, "the row's text shows a color that is neither its background nor its text color");
}

// What one DrawTypeSelect value should draw. Lengths are DIPs.
struct MarkerExpectation {
    const char* name;
    std::wstring attributes;      // The element's attributes; empty: no element (the defaults).
    COLORREF fill = 0; double fillAlpha = 1.;
    std::optional<COLORREF> ink;  // Unset: black or white, whichever reads on the fill.
    float border = 0.f; COLORREF borderColor = 0;
    bool broken = false;          // Dashed or dotted: the outline has gaps along an edge.
    bool automaticBorder = false; // The outline is the automatic letter color at 90%.
    float radius = 0.f; bool pill = false;
};

inline std::vector<MarkerExpectation> MarkerValues(const Scene& scene) {
    const COLORREF gold = RGB(0xD4, 0xA7, 0x15), blue = RGB(0x10, 0x40, 0xFF), white = RGB(255, 255, 255);
    const std::wstring plain = LR"( text-color="#ffffff" border-radius="0")";
    const std::wstring outline = plain + LR"( background="#d4a715" border-width="2px" border-color="#1040ff")";
    return {
        {"fill and text color", LR"(background="#d4a715" border-width="0")" + plain, gold, 1., white},
        {"background-color", LR"(background-color="#8a2be2" border-width="0" border-radius="0")", RGB(0x8A, 0x2B, 0xE2)},
        {"automatic text color", LR"(background="#d4a715" border-width="0" border-radius="0")", gold},
        {"gradient: its first color", LR"x(background="linear-gradient(to right, #208040, #d4a715)" border-width="0")x" + plain,
            RGB(0x20, 0x80, 0x40), 1., white},
        {"translucent fill", LR"(background="#d4a71580" border-width="0")" + plain, gold, 128. / 255., white},
        {"solid border", outline, gold, 1., white, 2.f, blue},
        {"dashed border", outline + LR"( border-style="dashed")", gold, 1., white, 2.f, blue, true},
        {"dotted border", outline + LR"( border-style="dotted")", gold, 1., white, 2.f, blue, true},
        {"border-style none", outline + LR"( border-style="none")", gold, 1., white},
        {"transparent border", LR"(background="#d4a715" border-width="2px" border-color="#1040ff00")" + plain, gold, 1., white},
        {"automatic border color", LR"(background="#d4a715" border-width="2px" border-radius="0")", gold, 1., std::nullopt,
            2.f, 0, false, true},
        {"rounded corners", LR"(background="#d4a715" text-color="#ffffff" border-width="0" border-radius="6px")", gold, 1., white,
            0.f, 0, false, false, 6.f},
        {"pill corners", LR"(background="#d4a715" text-color="#ffffff" border-width="0" border-radius="50%")", gold, 1., white,
            0.f, 0, false, false, 0.f, true},
        {"light and dark forms",
            LR"(text-color="#ffffff" border-width="0" border-radius="0"><light background="#d4a715"/><dark background="#7a1f3d"/></element)",
            scene.dark ? RGB(0x7A, 0x1F, 0x3D) : gold, 1., white},
        // No DrawTypeSelect: the accent, its readable letters, a 1px outline in their color, 3px corners.
        {"defaults", L"", scene.accent, 1., std::nullopt, 1.f, 0, false, true, 3.f},
    };
}
inline std::wstring MarkerTheme(const MarkerExpectation& value, bool themedRows) {
    std::wstring element;
    if (!value.attributes.empty()) {
        // A value with light/dark children closes its own element.
        const bool children = value.attributes.find(L"</element") != std::wstring::npos;
        element = L"<element name=\"DrawTypeSelect\" " + value.attributes + (children ? L">" : L"/>");
    }
    return ThemeDocument((themedRows ? ListElements() : std::wstring()) + element);
}

// One marker judged against its value. `backdrop` is the row under it.
inline void JudgeMarker(const Frame& frame, const RECT& marker, const MarkerExpectation& value, COLORREF backdrop, UINT dpi) {
    const double scale = dpi / 96.;
    const COLORREF fill = Blend(backdrop, value.fill, value.fillAlpha);
    const COLORREF ink = value.ink ? *value.ink : ReadableOn(value.fill);
    const int border = value.border > 0.f ? std::max(1, int(std::lround(value.border * scale))) : 0;
    // The outline half over the fill, half over the row: either under a 90% automatic outline.
    const COLORREF outline = value.automaticBorder ? Blend(fill, ink, .9) : value.borderColor;
    const double outlineTolerance = value.automaticBorder ? .1 * Distance(fill, backdrop) + 8. : 10.;
    const int h = Height(marker);
    const int radius = value.pill ? h / 2 : int(std::lround(value.radius * scale));
    std::cout << "  marker " << Text(marker) << " fill " << Hex(fill) << " ink " << Hex(ink);
    // Inside the outline, within the rounding: only the fill and the letters.
    const Shape inside(Inset(marker, border + 1, border + 1), std::max(0, radius - border - 1));
    const auto foreign = NotBlendOf(frame, inside, fill, ink);
    const unsigned filled = Near(frame, inside, fill, 4.), letters = Near(frame, inside, ink, 8.);
    std::cout << " filled=" << filled << " letters=" << letters << " foreign=" << foreign.count;
    if (foreign.count) std::cout << " worst=" << Hex(foreign.worst);
    const unsigned area = std::max(1u, inside.Pixels());
    // The side edges, between the corners. Each line of each side shows the
    // outline, or a letter drawn over it (the letters are painted last), or a
    // gap: inside the stroke, the fill (or the fill meeting the row) where the
    // outline belongs. A row the color of the letters is told apart by the fill.
    const int straight = std::max(int(std::ceil(radius)), border) + 1;
    unsigned outlinedSides = 0, markedSides = 0, gaps = 0, lines = 0, edgeForeign = 0;
    const auto bare = [&](COLORREF p) { return BlendDistance(p, backdrop, fill) <= 8. || BlendDistance(p, fill, ink) <= 8.; };
    for (int y = marker.top + straight; y < marker.bottom - straight; ++y, ++lines)
        for (const int side : {0, 1}) {
            bool outlined = false, marked = false, open = false;
            for (int d = 0; d < std::max(border, 1) + 1; ++d) {
                const COLORREF p = ColorAt(frame, side ? marker.right - 1 - d : marker.left + d, y);
                outlined |= Distance(p, outline) <= outlineTolerance;
                // Antialiased dots: the outline color dominates the pixel.
                marked |= Distance(p, outline) < std::min({Distance(p, fill), Distance(p, backdrop), Distance(p, ink)});
                if (d < std::max(border, 1)) open |= Distance(p, fill) <= 8. ||
                    (BlendDistance(p, backdrop, fill) <= 8. && Distance(p, ink) > 8. && Distance(p, backdrop) > 8.);
                edgeForeign += !border && !bare(p); // No outline: the fill meeting the row, or the letters.
            }
            outlinedSides += outlined; markedSides += marked;
            gaps += !marked && open;
        }
    std::cout << " outlined=" << outlinedSides << " marked=" << markedSides << "/" << 2 * lines << " gaps=" << gaps << "\n";
    if (border && !value.broken && gaps) {
        // Diagnostics: the edge across the middle line.
        const int y = (marker.top + marker.bottom) / 2;
        std::cout << "  middle line:";
        for (int x = marker.left - 1; x < marker.left + border + 3; ++x) std::cout << " " << Hex(ColorAt(frame, x, y));
        std::cout << " ... outline " << Hex(outline) << "\n";
    }
    // Every pixel is already a mix of the two; most are one or the other outright.
    Check(filled >= area / 10 && filled + letters >= area / 2, "the marker is not filled with its expected background");
    Check(letters > area / 50, "the marked letters are not their expected text color");
    Check(foreign.count == 0, "the marker shows a color that is neither its background nor its text color");
    if (!border) Check(edgeForeign == 0, "a border is drawn where none is configured");
    else if (!value.broken) Check(!gaps && outlinedSides >= lines, "the border is not its color along the marker's edges");
    else Check(gaps > 0 && markedSides > 0, "a dashed or dotted border is not broken along its edges");
    // Rounded corners leave the corner pixel to the row; square ones cover it.
    const COLORREF corner = ColorAt(frame, marker.left, marker.top);
    if (radius >= 2) Check(Distance(corner, backdrop) < Distance(corner, border ? outline : fill), "a rounded marker's corner is not rounded");
    else if (!value.broken) Check(Distance(corner, border ? outline : fill) < Distance(corner, backdrop), "a square marker's corner is not square");
    // A dash may leave the corner open: the fill still reaches it inside the stroke.
    else Check(Distance(ColorAt(frame, marker.left + border, marker.top + border), fill) <= 8., "a square marker's corner is not square");
    if (value.pill) Check(Distance(ColorAt(frame, marker.left + h / 4, marker.top), backdrop) <= 12., "a 50% radius is not a pill");
}

}

// DrawTypeSelect, each property and value, on the three kinds of matching row
// of one private list (selected, hovered, plain), with a fourth that matches
// nothing. The same rows judge the theme's selection and hover backgrounds and
// each row's text color. The frame before typing is the baseline: typing may
// change the markers and nothing else.
static void TestThemeRenderTypeSelect(const std::wstring& fixture, UINT dpi, bool dark, bool themedRows) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"type-select-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light") + (themedRows ? L"" : L"-native-rows");
    scene.files = {L"Carro.txt", L"Casa.txt", L"Cata.txt", L"Zeta.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const auto values = MarkerValues(scene);
    scene.theme = MarkerTheme(values.front(), themedRows);
    Session session(fixture, scene);
    auto list = OpenList(session, themedRows);
    const auto before = session.Capture("before");
    session.Type(L"ca");
    // Typing hides the hover until the pointer moves, as in Explorer: it moves once.
    list.HoverAgain(session);
    for (const auto& value : values) {
        Regression::Scope scope(std::string("DrawTypeSelect ") + value.name);
        std::cout << value.name << "\n";
        const bool first = &value == &values.front();
        if (!first) session.SetTheme(MarkerTheme(value, themedRows));
        const auto after = session.Capture(value.name);
        std::vector<RECT> markers;
        for (size_t i = 0; i < 3; ++i) {
            Regression::Scope row(list.kinds[i]);
            const RECT marker = Changed(before, after, list.rows[i]);
            Check(Width(marker) > 0, "the matching row shows no marker");
            JudgeMarker(after, marker, value, list.backdrops[i], dpi);
            markers.push_back(marker);
            // The unmarked rest of the name keeps the row's text color.
            if (first && themedRows) JudgeRowText(after, {marker.right + 2, marker.top, marker.right + 2 + 2 * Height(marker), marker.bottom},
                list.backdrops[i], list.texts[i]);
        }
        if (first && themedRows) {
            // The unmatched row's name, where the matched names are.
            const LONG top = list.rows[3].top + (markers[2].top - list.rows[2].top);
            Regression::Scope row("unmatched row");
            JudgeRowText(after, {markers[2].left, top, markers[2].left + 3 * Height(markers[2]), top + Height(markers[2])},
                list.backdrops[3], list.texts[3]);
        }
        const unsigned outside = ChangedOutside(before, after, markers);
        if (outside) std::cout << "  changed outside the markers: " << outside << " pixels\n";
        Check(outside == 0, "the marker changed pixels outside itself");
    }
    std::cout << "PASS: DrawTypeSelect draws each property's value on selected, hovered and plain matches at "
        << dpi << " DPI (" << (dark ? "dark" : "light") << "), "
        << (themedRows ? "on the theme's row backgrounds and text colors" : "on native rows") << "\n";
}

namespace ThemeRenderScenes {

// What one selection checkbox state should draw. Lengths are DIPs.
struct BoxStyle {
    COLORREF fill = 0; double alpha = 1.;
    std::optional<COLORREF> gradientEnd; // A left-to-right gradient from `fill`.
    float border = 0.f; COLORREF borderColor = 0;
    bool broken = false;                 // Dashed or dotted: the outline has gaps along an edge.
    float radius = 0.f; bool round = false; // round: a radius capped at half the box.
    bool native = false;                 // No DrawSelectionCheckbox: the built-in look.
};
// The six states, in the theme's order.
constexpr const wchar_t* kBoxStates[] = {L"", L":hover", L":pressed", L":checked", L":checked:hover", L":checked:pressed"};
constexpr const char* kBoxStateNames[] = {"unchecked", "unchecked hover", "unchecked pressed", "checked", "checked hover",
    "checked pressed"};
struct BoxValue {
    const char* name;
    std::wstring elements;          // DrawSelectionCheckbox elements; empty: none (the built-in look).
    std::array<BoxStyle, 6> states;
    bool everyState = false;        // Judged in every state, not only in the two resting ones.
};
inline std::wstring WideHex(COLORREF color) { const auto text = Hex(color); return std::wstring(text.begin(), text.end()); }
inline std::wstring BoxElement(const wchar_t* state, const std::wstring& attributes) {
    return L"<element name=\"DrawSelectionCheckbox" + std::wstring(state) + L"\" " + attributes + L"/>";
}
inline BoxValue AllStates(const char* name, const std::wstring& attributes, const BoxStyle& style) {
    BoxValue value{name, BoxElement(L"", attributes)};
    value.states.fill(style);
    return value;
}

inline std::vector<BoxValue> BoxValues(const Scene& scene) {
    const COLORREF red = RGB(0xE0, 0x30, 0x30), blue = RGB(0x30, 0x50, 0xE0), navy = RGB(0x10, 0x20, 0x80);
    const COLORREF cream = RGB(0xF0, 0xE0, 0xA0);
    const std::wstring square = LR"( border-width="0" border-radius="0")";
    const std::wstring outline = LR"(background="#f0e0a0" border-width="2px" border-color="#102080" border-radius="0")";
    std::vector<BoxValue> values;
    BoxValue each{"each state's own fill"};
    each.everyState = true;
    const COLORREF fills[6] = {RGB(0xE8, 0xC5, 0x47), RGB(0x47, 0xB8, 0xE8), RGB(0x8E, 0x47, 0xE8),
        RGB(0x2E, 0x9E, 0x4F), RGB(0xC2, 0x3B, 0x7A), RGB(0x5A, 0x3A, 0x10)};
    for (size_t i = 0; i < 6; ++i) {
        each.elements += BoxElement(kBoxStates[i], L"background=\"" + WideHex(fills[i]) + L"\"" + square);
        each.states[i].fill = fills[i];
    }
    values.push_back(each);
    // The base style reaches every state; unchecked pressed takes hover's, checked hover and pressed take checked's.
    BoxValue inherited{"inherited states"};
    inherited.everyState = true;
    inherited.elements = BoxElement(L"", outline) + BoxElement(L":hover", LR"(background="#ffd000")") +
        BoxElement(L":checked", LR"(background="#008040")");
    for (size_t i = 0; i < 6; ++i) {
        inherited.states[i] = {i == 0 ? cream : i < 3 ? RGB(0xFF, 0xD0, 0x00) : RGB(0x00, 0x80, 0x40)};
        inherited.states[i].border = 2.f; inherited.states[i].borderColor = navy;
    }
    values.push_back(inherited);
    BoxValue defaults{"defaults"};
    defaults.everyState = true;
    for (auto& state : defaults.states) state.native = true;
    values.push_back(defaults);
    BoxStyle translucent{red, 128. / 255.};
    BoxStyle gradient{red}; gradient.gradientEnd = blue;
    BoxStyle bordered{cream}; bordered.border = 2.f; bordered.borderColor = navy;
    BoxStyle broken = bordered; broken.broken = true;
    BoxStyle rounded{red}; rounded.radius = 4.f;
    BoxStyle round{red}; round.round = true;
    values.push_back(AllStates("background-color", LR"(background-color="#e03030")" + square, {red}));
    values.push_back(AllStates("translucent fill", LR"(background="#e0303080")" + square, translucent));
    values.push_back(AllStates("gradient", LR"x(background="linear-gradient(to right, #e03030, #3050e0)")x" + square, gradient));
    values.push_back(AllStates("solid border", outline, bordered));
    values.push_back(AllStates("dashed border", outline + LR"( border-style="dashed")", broken));
    values.push_back(AllStates("dotted border", outline + LR"( border-style="dotted")", broken));
    values.push_back(AllStates("border-style none", outline + LR"( border-style="none")", {cream}));
    values.push_back(AllStates("transparent border",
        LR"(background="#f0e0a0" border-width="2px" border-color="#10208000" border-radius="0")", {cream}));
    values.push_back(AllStates("rounded corners", LR"(background="#e03030" border-width="0" border-radius="4px")", rounded));
    values.push_back(AllStates("radius capped at half", LR"(background="#e03030" border-width="0" border-radius="999px")", round));
    values.push_back(AllStates("50% radius", LR"(background="#e03030" border-width="0" border-radius="50%")", round));
    values.push_back({"light and dark forms",
        L"<element name=\"DrawSelectionCheckbox\" border-width=\"0\" border-radius=\"0\">"
        L"<light background=\"#e8c547\"/><dark background=\"#7a1f3d\"/></element>"});
    values.back().states.fill({scene.dark ? RGB(0x7A, 0x1F, 0x3D) : RGB(0xE8, 0xC5, 0x47)});
    return values;
}


// What a filled, optionally outlined and rounded surface should show, in
// physical pixels and composed colors. Shared by every element drawn that way.
struct Look {
    const char* what;                   // The element, in failure messages.
    COLORREF fill = 0;                  // The fill as composed over the backdrop.
    std::optional<COLORREF> fillEnd;    // A left-to-right gradient's last color, composed.
    int border = 0; COLORREF edge = 0;  // The border's width and composed color.
    double edgeTolerance = 10.;
    bool broken = false;                // Dashed or dotted.
    double radius = 0.;
    std::optional<COLORREF> ink;        // A mark drawn over the fill (a check): black or white, softened.
};
inline std::string Failure(const Look& look, const char* text) { return std::string(text) + " (" + look.what + ")"; }

// `surface` judged against `look` over `backdrop`. Only what lies within
// `judged` (default: all of it) is judged: a surface may cross other content.
inline void JudgeSurface(const Frame& frame, const RECT& surface, const Look& look, COLORREF backdrop,
                         std::optional<RECT> judged = std::nullopt) {
    const RECT area = judged.value_or(surface);
    const auto within = [&](int x, int y) { return x >= area.left && x < area.right && y >= area.top && y < area.bottom; };
    const int border = look.border;
    const double radius = look.radius;
    const COLORREF fill = look.fill;
    const auto onFill = [&](COLORREF p) {
        return look.fillEnd ? BlendDistance(p, fill, *look.fillEnd) <= 8. : Distance(p, fill) <= 8.;
    };
    std::cout << "  " << look.what << " " << Text(surface) << " fill " << Hex(fill);
    const Shape inside(Inset(surface, border + 1, border + 1), std::max(0., radius - border - 1));
    if (look.fillEnd) {
        // Physical left to right, across the first judged line inside the border.
        const int y = std::max(int(surface.top) + border + 1, int(area.top));
        const COLORREF first = ColorAt(frame, surface.left + border + 1, y), last = ColorAt(frame, surface.right - border - 2, y);
        unsigned off = 0;
        for (int x = surface.left + border + 1; x < surface.right - border - 1; ++x) off += !onFill(ColorAt(frame, x, y));
        std::cout << " gradient " << Hex(first) << ".." << Hex(last) << " off=" << off;
        Check(off == 0 && Distance(first, fill) < Distance(first, *look.fillEnd) && Distance(last, *look.fillEnd) < Distance(last, fill),
            Failure(look, "the gradient does not run from its first color to its last").c_str());
    } else {
        const COLORREF ink = look.ink.value_or(fill);
        unsigned pixels = 0, filled = 0, marked = 0, foreign = 0; COLORREF worst = 0;
        inside.ForEach([&](int x, int y) {
            if (!within(x, y)) return;
            const COLORREF p = ColorAt(frame, x, y);
            ++pixels; filled += Distance(p, fill) <= 4.;
            marked += look.ink && Distance(p, fill) > .25 * Distance(fill, ink);
            if (BlendDistance(p, fill, ink) > 8.) { ++foreign; worst = p; }
        });
        std::cout << " filled=" << filled << "/" << pixels << " mark=" << marked << " foreign=" << foreign;
        if (foreign) std::cout << " worst=" << Hex(worst);
        Check(foreign == 0, Failure(look, "a color that is neither the fill nor its mark").c_str());
        // A surface too thin for an inside past its edge pixels: what lies within its border is the fill.
        if (!pixels) {
            const int straight = std::max(int(std::ceil(radius)), border) + 1;
            const RECT core{surface.left + border, surface.top + straight, surface.right - border, surface.bottom - straight};
            unsigned off = 0, judgedCore = 0;
            Shape(core).ForEach([&](int x, int y) { if (within(x, y)) { ++judgedCore; off += !onFill(ColorAt(frame, x, y)); } });
            std::cout << " thin core off=" << off << "/" << judgedCore;
            Check(off == 0, Failure(look, "not its fill within its border").c_str());
        }
        else if (look.ink) Check(marked > pixels / 20 && marked < pixels * 3 / 4 && filled > pixels / 4,
            Failure(look, "no mark on the fill").c_str());
        else Check(filled == pixels, Failure(look, "not its fill throughout").c_str());
    }
    // The long edges, between the corners: the border's whole width, or the fill to the very edge.
    // (A surface wider than tall is judged along its top and bottom.)
    const int straight = std::max(int(std::ceil(radius)), border) + 1;
    const bool across = Width(surface) > Height(surface);
    const int from = across ? surface.left : surface.top, to = across ? surface.right : surface.bottom;
    unsigned lines = 0, outlined = 0, marked = 0, gaps = 0, bare = 0;
    for (int along = from + straight; along < to - straight; ++along) {
        if (across ? !within(along, surface.top) : !within(surface.left, along)) continue;
        ++lines;
        for (const int side : {0, 1}) {
            const auto at = [&](int d) {
                return across ? ColorAt(frame, along, side ? surface.bottom - 1 - d : surface.top + d)
                              : ColorAt(frame, side ? surface.right - 1 - d : surface.left + d, along);
            };
            bool all = true;
            for (int d = 0; d < border; ++d) all &= Distance(at(d), look.edge) <= look.edgeTolerance;
            outlined += border && all;
            // Antialiased dots: the border color dominates the pixel.
            marked += border && Distance(at(0), look.edge) < std::min(Distance(at(0), fill), Distance(at(0), backdrop));
            // A gap shows what the border lies on: the fill (inside borders) or the backdrop (outward ones).
            gaps += border && (onFill(at(0)) || Distance(at(0), backdrop) <= 8.);
            bare += onFill(at(0));
        }
    }
    std::cout << " outlined=" << outlined << " gaps=" << gaps << " bare=" << bare << "/" << 2 * lines << "\n";
    const bool edgesFail = !border ? bare != 2 * lines : !look.broken ? outlined != 2 * lines : !(gaps > 0 && marked > 0);
    if (edgesFail && Width(surface) <= 48 && Height(surface) <= 48) {
        // Diagnostics: the surface and what is around it, line by line.
        for (int y = surface.top - 1; y <= surface.bottom; ++y) {
            std::cout << "   ";
            for (int x = surface.left - 1; x <= surface.right; ++x) std::cout << " " << Hex(ColorAt(frame, x, y)).substr(1);
            std::cout << "\n";
        }
    }
    if (edgesFail) std::cout << "   edge " << Hex(look.edge) << " fill " << Hex(fill) << " backdrop " << Hex(backdrop) << "\n";
    if (!lines) {}
    else if (!border) Check(bare == 2 * lines, Failure(look, "a border is drawn where none is configured, or the fill stops short of the edge").c_str());
    else if (!look.broken) Check(outlined == 2 * lines, Failure(look, "the border is not its color and width along the edges").c_str());
    else Check(gaps > 0 && marked > 0, Failure(look, "a dashed or dotted border is not broken along the edges").c_str());
    // The corners within the judged area.
    const COLORREF cornerInk = border ? look.edge : fill;
    if (Distance(fill, backdrop) <= 12.) {
        std::cout << "  corners: the fill is the backdrop's color; only the border shows the shape\n";
        Check(lines > 0, Failure(look, "PRECONDITION: no edge is judged").c_str());
        return;
    }
    unsigned corners = 0;
    for (const int cy : {0, 1}) for (const int cx : {0, 1}) {
        const int px0 = cx ? surface.right - 1 : surface.left, py0 = cy ? surface.bottom - 1 : surface.top;
        const int reach = std::max(1, int(std::ceil(radius)));
        if (!within(px0, py0) || !within(cx ? px0 - reach + 1 : px0 + reach - 1, cy ? py0 - reach + 1 : py0 + reach - 1)) continue;
        const COLORREF corner = ColorAt(frame, px0, py0);
        ++corners;
        if (radius >= 2) {
            // Pixel by pixel: clearly outside the rounding is the backdrop, clearly inside is the surface.
            const double ox = cx ? surface.right - radius : surface.left + radius, oy = cy ? surface.bottom - radius : surface.top + radius;
            unsigned outside = 0, uncovered = 0, cut = 0;
            for (int y = 0; y < reach; ++y) for (int x = 0; x < reach; ++x) {
                const int px = cx ? px0 - x : px0 + x, py = cy ? py0 - y : py0 + y;
                const double d = std::hypot(px + .5 - ox, py + .5 - oy);
                const double off = Distance(ColorAt(frame, px, py), backdrop);
                if (d >= radius + .75) { ++outside; uncovered += off <= 12.; }
                else if (d <= radius - .75) cut += off <= 12.;
            }
            Check(uncovered == outside && cut == 0, Failure(look, "the corners are not the radius").c_str());
            // A small radius leaves no pixel wholly outside it: the corner pixel is only partly covered.
            if (!outside) Check(Distance(corner, cornerInk) > look.edgeTolerance, Failure(look, "a rounded corner pixel is fully covered").c_str());
        } else if (radius > 0) Check(Distance(corner, cornerInk) > look.edgeTolerance, Failure(look, "a rounded corner pixel is fully covered").c_str());
        else if (!border && look.fillEnd) Check(onFill(corner), Failure(look, "a square corner is not square").c_str());
        else if (!look.broken) Check(Distance(corner, cornerInk) <= look.edgeTolerance, Failure(look, "a square corner is not square").c_str());
    }
    Check(lines + corners > 0, Failure(look, "PRECONDITION: neither an edge nor a corner is judged").c_str());
}

// One checkbox judged against its state's style. `backdrop` is the row under it.
inline void JudgeBox(const Frame& frame, const RECT& box, const BoxStyle& style, bool checked, COLORREF backdrop,
                     const Scene& scene) {
    const double scale = scene.dpi / 96.;
    const int size = Width(box);
    Look look{"checkbox"};
    if (style.native) {
        // The built-in box: the text color at 8% (checked: the accent), outlined
        // in the text color at 80% on its centerline (the fill reaches that line:
        // half the outer pixel), its corners 3/20 of its size.
        look.fill = checked ? scene.accent : Blend(backdrop, scene.TextColor(), .08);
        look.edge = Blend(Blend(look.fill, backdrop, .5), scene.TextColor(), .8);
        look.border = 1; look.radius = 3. * size / 20.; look.edgeTolerance = 14.;
    } else {
        look.fill = Blend(backdrop, style.fill, style.alpha);
        if (style.gradientEnd) look.fillEnd = Blend(backdrop, *style.gradientEnd, style.alpha);
        look.edge = style.borderColor;
        look.border = style.border > 0.f ? std::max(1, int(std::lround(style.border * scale))) : 0;
        look.broken = style.broken;
        look.radius = style.round ? size / 2. : std::min(size / 2., std::round(style.radius * scale));
    }
    // The check reads on the fill as composed over the row (a gradient: its first
    // color): black or white, softened toward the fill.
    if (checked) look.ink = ReadableOn(look.fill);
    JudgeSurface(frame, box, look, backdrop);
}

// A row's background as composed: the theme's when it draws the rows.
inline COLORREF RowBackdrop(const Frame& frame, const RECT& row, bool themedRows, COLORREF expected) {
    const COLORREF measured = Majority(frame, row);
    if (themedRows) Check(Distance(measured, expected) <= 2., "the row background is not the theme's (FillSelectionRect)");
    return themedRows ? expected : measured;
}

}

// DrawSelectionCheckbox, each property and value, on a checked (selected) row
// and an unchecked (hovered) one, and each state the pointer gives them: at
// rest, hovered, pressed. The same rows judge the selected, hovered and
// selected-and-hovered row backgrounds. A theme whose boxes draw nothing is the
// baseline: a value may change its boxes and nothing else.
static void TestThemeRenderCheckboxes(const std::wstring& fixture, UINT dpi, bool dark, bool themedRows) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"checkboxes-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light") + (themedRows ? L"" : L"-native-rows");
    scene.files = {L"Alder.txt", L"Birch.txt", L"Cedar.txt"};
    scene.dpi = dpi; scene.dark = dark; scene.checkboxes = true;
    scene.settings = ListSettings();
    const std::wstring rows = themedRows ? ListElements() : std::wstring();
    std::wstring hidden, located;
    for (const auto* state : kBoxStates) {
        hidden += BoxElement(state, LR"(background="transparent" border-width="0")");
        located += BoxElement(state, LR"(background="#ff00ff" border-width="0" border-radius="0")");
    }
    scene.theme = ThemeDocument(rows + hidden);
    Session session(fixture, scene);
    auto list = OpenList(session, themedRows);
    // Where the two boxes are: what an opaque square box covers in each row.
    const auto none = session.Capture("boxes-hidden");
    session.SetTheme(ThemeDocument(rows + located));
    const auto shown = session.Capture("boxes-located");
    std::array<RECT, 2> boxes{};
    for (size_t i = 0; i < 2; ++i) {
        boxes[i] = Changed(none, shown, list.rows[i]);
        std::cout << list.kinds[i] << " checkbox " << Text(boxes[i]) << "\n";
        Check(Width(boxes[i]) > 4 && std::abs(Width(boxes[i]) - Height(boxes[i])) <= 1, "the row shows no square checkbox");
    }
    Check(Width(Changed(none, shown, list.rows[2])) == 0, "a row neither checked nor hovered shows a checkbox");
    const RECT view = session.ViewArea();
    // The Name header's own box follows the same theme; it is judged with the column headers.
    const RECT header{view.left, view.top, view.right, list.rows[0].top};
    const auto center = [](const RECT& r) { return POINT{(r.left + r.right) / 2, (r.top + r.bottom) / 2}; };
    const auto values = BoxValues(scene);
    const COLORREF viewColor = scene.Background();
    const COLORREF selectedHover = Blend(viewColor, kSelectedHover, kSelectedHoverOpacity);
    struct Shown { size_t row, state; COLORREF backdrop; };
    // Every value in the pointer's current state: each box shown is judged.
    const auto judge = [&](const char* phase, const std::vector<Shown>& shownBoxes, bool everyValue) {
        Regression::Scope scope(phase);
        session.SetTheme(ThemeDocument(rows + hidden));
        const auto baseline = session.Capture((std::string(phase) + "-baseline").c_str());
        std::vector<COLORREF> backdrops;
        for (const auto& item : shownBoxes) {
            Regression::Scope row(list.kinds[item.row]);
            backdrops.push_back(RowBackdrop(baseline, list.rows[item.row], themedRows, item.backdrop));
            if (!themedRows) Check(Distance(backdrops.back(), viewColor) > 2., "a native checked or hovered row shows no highlight");
        }
        for (const auto& value : values) {
            if (!everyValue && !value.everyState) continue;
            Regression::Scope valueScope(std::string("DrawSelectionCheckbox ") + value.name);
            std::cout << phase << ": " << value.name << "\n";
            session.SetTheme(ThemeDocument(rows + value.elements));
            const auto frame = session.Capture((std::string(phase) + "-" + value.name).c_str());
            std::vector<RECT> allowed{header};
            for (size_t i = 0; i < shownBoxes.size(); ++i) {
                const auto& item = shownBoxes[i];
                Regression::Scope state(kBoxStateNames[item.state]);
                JudgeBox(frame, boxes[item.row], value.states[item.state], item.state >= 3, backdrops[i], scene);
                allowed.push_back(boxes[item.row]);
            }
            const unsigned outside = ChangedOutside(baseline, frame, allowed);
            if (outside) std::cout << "  changed outside the checkboxes: " << outside << " pixels\n";
            Check(outside == 0, "the checkbox theme changed pixels outside the checkboxes");
        }
    };
    const COLORREF selected = list.backdrops[0], hovered = list.backdrops[1];
    // The pointer over the hovered row's name: both boxes at rest.
    judge("at rest", {{0, 3, selected}, {1, 0, hovered}}, true);
    session.Hover(center(boxes[1]), scene.files[1]);
    judge("pointer on the unchecked box", {{0, 3, selected}, {1, 1, hovered}}, false);
    const auto pressedOn = [&](int index) { return [&session, index] { return session.View().checkboxPress == index; }; };
    session.Press(center(boxes[1]), pressedOn(1));
    judge("unchecked box pressed", {{0, 3, selected}, {1, 2, hovered}}, false);
    session.CancelPress();
    session.Hover(center(boxes[0]), scene.files[0]);
    judge("pointer on the checked box", {{0, 4, selectedHover}}, false);
    session.Press(center(boxes[0]), pressedOn(0));
    judge("checked box pressed", {{0, 5, selectedHover}}, false);
    session.CancelPress();
    // A press taken away commits nothing: the selection is as it was.
    const auto& flags = session.View().selectedFlags;
    Check(session.View().checkboxPress == -1 && std::count_if(flags.begin(), flags.end(), [](unsigned char v) { return v != 0; }) == 1 &&
        static_cast<unsigned char>(flags.begin()[0]), "a cancelled checkbox press changed the selection");
    std::cout << "PASS: DrawSelectionCheckbox draws each property's value in all six states at " << dpi << " DPI ("
        << (dark ? "dark" : "light") << "), " << (themedRows ? "on the theme's row backgrounds" : "on native rows") << "\n";
}

namespace ThemeRenderScenes {

// What one DrawMarquee value should draw. Lengths are DIPs; alphas are the colors' own.
struct MarqueeValue {
    const char* name;
    std::wstring attributes;             // Empty: no element (the built-in rectangle).
    std::optional<COLORREF> fill;        // Unset: the selection color.
    double fillAlpha = 1.;
    std::optional<COLORREF> fillEnd;     // A left-to-right gradient's last color.
    float border = 1.f;                  // 0: none.
    std::optional<COLORREF> borderColor; // Unset: the accent.
    double borderAlpha = 1.;
    bool broken = false;
    float radius = 4.f; bool half = false; // half: a radius capped at half the shorter side.
};
constexpr double kMarqueeOpacity = .3; // The option's default; the border draws at 2.3 times it.

inline std::vector<MarqueeValue> MarqueeValues(const Scene& scene) {
    const COLORREF red = RGB(0xE0, 0x30, 0x30), blue = RGB(0x30, 0x50, 0xE0), navy = RGB(0x10, 0x20, 0x80);
    const COLORREF cream = RGB(0xF0, 0xE0, 0xA0);
    const std::wstring square = LR"( border-width="0" border-radius="0")";
    const std::wstring outline = LR"(background="#f0e0a0" border-width="2px" border-color="#102080" border-radius="0")";
    std::vector<MarqueeValue> values;
    values.push_back({"defaults"});
    values.push_back({"omitted properties", LR"(border-color="#102080")", std::nullopt, 1., std::nullopt, 1.f, navy});
    values.push_back({"fill", LR"(background="#e03030")" + square, red, 1., std::nullopt, 0.f, std::nullopt, 1., false, 0.f});
    values.push_back({"background-color", LR"(background-color="#e03030")" + square, red, 1., std::nullopt, 0.f, std::nullopt, 1., false, 0.f});
    values.push_back({"translucent fill", LR"(background="#e0303080")" + square, red, 128. / 255., std::nullopt, 0.f, std::nullopt, 1., false,
        0.f});
    values.push_back({"gradient", LR"x(background="linear-gradient(to right, #e03030, #3050e0)")x" + square, red, 1., blue, 0.f,
        std::nullopt, 1., false, 0.f});
    values.push_back({"solid border", outline, cream, 1., std::nullopt, 2.f, navy, 1., false, 0.f});
    values.push_back({"dashed border", outline + LR"( border-style="dashed")", cream, 1., std::nullopt, 2.f, navy, 1., true, 0.f});
    values.push_back({"dotted border", outline + LR"( border-style="dotted")", cream, 1., std::nullopt, 2.f, navy, 1., true, 0.f});
    values.push_back({"border-style none", outline + LR"( border-style="none")", cream, 1., std::nullopt, 0.f, std::nullopt, 1., false, 0.f});
    values.push_back({"transparent border", LR"(background="#f0e0a0" border-width="2px" border-color="#10208000" border-radius="0")",
        cream, 1., std::nullopt, 0.f, std::nullopt, 1., false, 0.f});
    values.push_back({"translucent border", LR"(background="#f0e0a0" border-width="2px" border-color="#10208080" border-radius="0")",
        cream, 1., std::nullopt, 2.f, navy, 128. / 255., false, 0.f});
    values.push_back({"rounded corners", LR"(background="#e03030" border-width="0" border-radius="12px")", red, 1., std::nullopt, 0.f,
        std::nullopt, 1., false, 12.f});
    values.push_back({"radius capped at half", LR"(background="#e03030" border-width="0" border-radius="100%")", red, 1., std::nullopt, 0.f,
        std::nullopt, 1., false, 0.f, true});
    values.push_back({"light and dark forms",
        LR"(border-width="0" border-radius="0"><light background="#e8c547"/><dark background="#7a1f3d"/></element)",
        scene.dark ? RGB(0x7A, 0x1F, 0x3D) : RGB(0xE8, 0xC5, 0x47), 1., std::nullopt, 0.f, std::nullopt, 1., false, 0.f});
    return values;
}
inline std::wstring MarqueeTheme(const MarqueeValue& value, const std::wstring& rows) {
    std::wstring element;
    if (!value.attributes.empty()) {
        const bool children = value.attributes.find(L"</element") != std::wstring::npos;
        element = L"<element name=\"DrawMarquee\" " + value.attributes + (children ? L">" : L"/>");
    }
    return ThemeDocument(rows + element);
}
inline Look MarqueeLook(const MarqueeValue& value, const Scene& scene, const RECT& marquee, COLORREF backdrop, bool themed) {
    const double scale = scene.dpi / 96.;
    Look look{"drag-selection rectangle"};
    const COLORREF fill = value.fill.value_or(scene.accent);
    look.fill = Blend(backdrop, fill, kMarqueeOpacity * value.fillAlpha);
    if (value.fillEnd) look.fillEnd = Blend(backdrop, *value.fillEnd, kMarqueeOpacity * value.fillAlpha);
    // The border lies inside the rectangle, over the fill, at the stronger opacity.
    const double borderOpacity = std::min(1., kMarqueeOpacity * 2.3) * value.borderAlpha;
    // A themed border scales to whole pixels; the built-in one is always one pixel.
    look.border = value.border <= 0.f ? 0 : themed ? std::max(1, int(std::lround(value.border * scale))) : 1;
    look.edge = Blend(look.fill, value.borderColor.value_or(scene.accent), borderOpacity);
    look.broken = value.broken;
    const double shorter = std::min(Width(marquee), Height(marquee)) / 2.;
    look.radius = value.half ? shorter : std::min(shorter, std::round(value.radius * scale));
    return look;
}

}

// DrawMarquee, each property and value, on a rectangle dragged from the empty
// view below the rows up into them. The rectangle is where the pointer went;
// it is judged where it covers the empty view. The same frames judge the
// selection it makes: the rows it reaches show the theme's selected background
// beside it, the others are unchanged.
static void TestThemeRenderMarquee(const std::wstring& fixture, UINT dpi, bool dark, bool themedRows) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"marquee-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light") + (themedRows ? L"" : L"-native-rows");
    scene.files = {L"Alder.txt", L"Birch.txt", L"Cedar.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    scene.settings.push_back({L"Selection.marqueeOpacity", L"30"});
    const std::wstring rows = themedRows ? ListElements() : std::wstring();
    const auto values = MarqueeValues(scene);
    scene.theme = MarqueeTheme(values.front(), rows);
    Session session(fixture, scene);
    const auto list = session.LocateRows();
    const RECT view = session.ViewArea();
    const COLORREF viewColor = scene.Background();
    const double scale = dpi / 96.;
    const auto plain = session.Capture("before");
    // From the empty view below the rows, up and right into the middle row.
    const POINT start{view.left + Width(view) / 4, list.back().bottom + LONG(std::lround(110 * scale))};
    const POINT end{view.left + Width(view) * 3 / 5, (list[1].top + list[1].bottom) / 2};
    Check(start.y + LONG(std::lround(8 * scale)) < view.bottom, "PRECONDITION: the view has no empty space below its rows");
    session.Press(start, [&] { return session.View().marqueePossible; });
    // Past the drag threshold first, then to the end, as a hand moves.
    session.Move({start.x + 10, start.y - 10}, [&] { return session.View().marqueeActive; }, "the drag did not start a rectangle");
    session.Move(end, [&] { const auto& s = session.View(); return s.marqueeActive && s.marqueeCurrent.y == session.ToOverlay(end).y; },
        "the rectangle did not follow the pointer");
    const RECT marquee{start.x, end.y, end.x, start.y};
    // Judged where it covers only the empty view, below the last row.
    const RECT empty{marquee.left, list.back().bottom + 1, marquee.right, marquee.bottom};
    const auto baseline = session.Capture("dragged");
    // The selection the rectangle made: the two rows it reaches, beside it.
    {
        Regression::Scope scope("the dragged selection");
        const auto& flags = session.View().selectedFlags;
        Check(!static_cast<unsigned char>(flags.begin()[0]) && static_cast<unsigned char>(flags.begin()[1]) &&
            static_cast<unsigned char>(flags.begin()[2]), "the rectangle did not select the rows it reaches");
        const COLORREF selected = Blend(viewColor, kSelected, kSelectionOpacity);
        for (size_t i = 0; i < 3; ++i) {
            const RECT beside{marquee.right + 4, list[i].top, view.right - 24, list[i].bottom};
            const COLORREF measured = Majority(baseline, beside);
            std::cout << "row " << i << " beside the rectangle " << Hex(measured) << "\n";
            if (i == 0) Check(Distance(measured, Majority(plain, beside)) <= 2., "a row the rectangle misses changed");
            else if (themedRows) Check(Distance(measured, selected) <= 2., "a row the rectangle reaches is not the theme's selected background");
            else Check(Distance(measured, viewColor) > 2., "a row the rectangle reaches shows no selection");
        }
    }
    for (const auto& value : values) {
        Regression::Scope scope(std::string("DrawMarquee ") + value.name);
        std::cout << value.name << "\n";
        const bool first = &value == &values.front();
        if (!first) session.SetTheme(MarqueeTheme(value, rows));
        const auto frame = first ? baseline : session.Capture(value.name);
        JudgeSurface(frame, marquee, MarqueeLook(value, scene, marquee, viewColor, !value.attributes.empty()), viewColor, empty);
        const unsigned outside = ChangedOutside(baseline, frame, {marquee});
        if (outside) std::cout << "  changed outside the rectangle: " << outside << " pixels\n";
        Check(outside == 0, "the drag-selection theme changed pixels outside the rectangle");
    }
    session.CancelPress();
    std::cout << "PASS: DrawMarquee draws each property's value at " << dpi << " DPI (" << (dark ? "dark" : "light") << "), "
        << (themedRows ? "selecting onto the theme's row backgrounds" : "on native rows") << "\n";
}

namespace ThemeRenderScenes {

// What one DrawThumbnail value should draw. Lengths are DIPs.
struct ThumbnailValue {
    const char* name;
    std::wstring attributes;           // Empty: no element (the built-in look).
    std::optional<float> radius;       // Unset: the built-in size-dependent rounding.
    bool half = false;                 // A radius capped at half the image's shorter edge.
    double shadow = 0.;                // Of the built-in shadow's strength.
    float border = 0.f; std::optional<COLORREF> borderColor; // Unset color: the accent.
    double borderAlpha = 1.; bool broken = false;
};
inline std::vector<ThumbnailValue> ThumbnailValues(const Scene& scene) {
    const COLORREF navy = RGB(0x10, 0x20, 0x80);
    const std::wstring flat = LR"( shadow-opacity="0")";
    const std::wstring outline = LR"(border-radius="0" border-width="2px" border-color="#102080")" + flat;
    std::vector<ThumbnailValue> values;
    values.push_back({"square", LR"(border-radius="0px")" + flat, 0.f});
    values.push_back({"defaults", L"", std::nullopt, false, 1.});
    values.push_back({"rounded corners", LR"(border-radius="8px")" + flat, 8.f});
    values.push_back({"radius capped at half", LR"(border-radius="50%")" + flat, 0.f, true});
    values.push_back({"full shadow", LR"(border-radius="0px" shadow-opacity="1")", 0.f, false, 1.});
    values.push_back({"half shadow", LR"(border-radius="0px" shadow-opacity="50%")", 0.f, false, .5});
    values.push_back({"solid border", outline, 0.f, false, 0., 2.f, navy});
    values.push_back({"dashed border", outline + LR"( border-style="dashed")", 0.f, false, 0., 2.f, navy, 1., true});
    values.push_back({"dotted border", outline + LR"( border-style="dotted")", 0.f, false, 0., 2.f, navy, 1., true});
    values.push_back({"border-style none", outline + LR"( border-style="none")", 0.f});
    values.push_back({"transparent border", LR"(border-radius="0" border-width="2px" border-color="#10208000")" + flat, 0.f});
    values.push_back({"accent border", LR"(border-radius="0" border-width="2px")" + flat, 0.f, false, 0., 2.f});
    values.push_back({"rounded border", LR"(border-radius="8px" border-width="2px" border-color="#102080")" + flat, 8.f, false, 0., 2.f, navy});
    values.push_back({"light and dark forms",
        LR"(border-radius="0" border-width="2px")" + flat + LR"(><light border-color="#e8c547"/><dark border-color="#7a1f3d"/></element)",
        0.f, false, 0., 2.f, scene.dark ? RGB(0x7A, 0x1F, 0x3D) : RGB(0xE8, 0xC5, 0x47)});
    return values;
}
inline std::wstring ThumbnailTheme(const ThumbnailValue& value, const std::wstring& rows) {
    std::wstring element;
    if (!value.attributes.empty()) {
        const bool children = value.attributes.find(L"</element") != std::wstring::npos;
        element = L"<element name=\"DrawThumbnail\" " + value.attributes + (children ? L">" : L"/>");
    }
    return ThemeDocument(rows + element);
}
// Each image's artwork: the bounds of its own color, one run of columns per image.
inline std::vector<RECT> LocateColor(const Frame& frame, const RECT& area, COLORREF color) {
    std::vector<RECT> found;
    for (int x = area.left; x < area.right; ++x) {
        int top = -1, bottom = -1;
        for (int y = area.top; y < area.bottom; ++y)
            if (Distance(ColorAt(frame, x, y), color) <= 6.) { if (top < 0) top = y; bottom = y + 1; }
        if (top < 0) continue;
        if (!found.empty() && found.back().right == x) {
            found.back().right = x + 1;
            found.back().top = std::min(found.back().top, LONG(top)); found.back().bottom = std::max(found.back().bottom, LONG(bottom));
        } else found.push_back({x, top, x + 1, bottom});
    }
    return found;
}
// How much darker than the backdrop the band under an image is (the shadow).
inline double ShadowBelow(const Frame& frame, const RECT& art, COLORREF backdrop, int depth) {
    double sum = 0;
    for (int y = art.bottom; y < art.bottom + depth; ++y) for (int x = art.left; x < art.right; ++x) {
        const COLORREF p = ColorAt(frame, x, y);
        sum += std::max(0, (GetRValue(backdrop) + GetGValue(backdrop) + GetBValue(backdrop)) - (GetRValue(p) + GetGValue(p) + GetBValue(p)));
    }
    return sum;
}

}

// DrawThumbnail, each property and value, on two images' thumbnails in Large
// icons: one plain, one selected. Windows' own thumbnail provider draws the
// images (one color each), so the artwork is found by its color. Borders grow
// outward: the artwork keeps its place and size. The same frames judge the
// selected item's background beside its artwork.
static void TestThemeRenderThumbnails(const std::wstring& fixture, UINT dpi, bool dark, bool themedRows) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"thumbnails-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light") + (themedRows ? L"" : L"-native-rows");
    const COLORREF art = RGB(0x2E, 0x8B, 0x57);
    scene.images = {{L"Fern.png", 200, 120, art}, {L"Moss.png", 200, 120, art}};
    scene.mode = FVM_ICON; scene.iconSize = 96;
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = themedRows ? ListElements() : std::wstring();
    const auto values = ThumbnailValues(scene);
    scene.theme = ThumbnailTheme(values.front(), rows);
    Session session(fixture, scene);
    session.SetTheme(ThumbnailTheme(values.front(), rows));
    const RECT view = session.ViewArea();
    const COLORREF viewColor = scene.Background();
    const double scale = dpi / 96.;
    const auto unselected = session.Capture("unselected");
    session.Select({L"Moss.png"});
    const auto square = session.Capture("square");
    const auto arts = LocateColor(square, view, art);
    for (const auto& r : arts) std::cout << "artwork " << Text(r) << "\n";
    Check(arts.size() == 2 && Width(arts[0]) > 20 && Height(arts[0]) > 10, "PRECONDITION: the images show no thumbnails of their color");
    // The 200x120 image keeps its shape.
    for (const auto& r : arts) Check(std::abs(Width(r) * 120. / 200. - Height(r)) <= 1.5, "a thumbnail does not keep its image's shape");
    // In icon views only the name is highlighted (filename-only selection, the
    // option's default): the artwork stays on the view, the name shows the selection.
    {
        Regression::Scope scope("the selected item's name");
        RECT changed = Changed(unselected, square, view);
        for (const auto& r : arts) Check(changed.top > r.bottom, "selecting the item changed its artwork");
        const COLORREF measured = Majority(square, changed);
        std::cout << "selected name " << Text(changed) << " background " << Hex(measured) << "\n";
        if (themedRows) Check(Distance(measured, Blend(viewColor, kSelected, kSelectionOpacity)) <= 2.,
            "the selected name's background is not the theme's (FillSelectionRect)");
        else Check(Distance(measured, viewColor) > 2., "the selected item shows no selection");
    }
    const std::array<COLORREF, 2> backdrops{viewColor, viewColor};
    const size_t plainArt = 0;    const int depth = std::max(2, int(std::lround(4 * scale)));
    std::optional<double> fullShadow;
    for (const auto& value : values) {
        Regression::Scope scope(std::string("DrawThumbnail ") + value.name);
        std::cout << value.name << "\n";
        if (&value != &values.front()) session.SetTheme(ThumbnailTheme(value, rows));
        const auto frame = session.Capture(value.name);
        std::vector<RECT> allowed;
        for (size_t i = 0; i < 2; ++i) {
            Regression::Scope item(i == plainArt ? "first image" : "second image (selected)");
            const RECT& a = arts[i];
            const int border = value.border > 0.f ? std::max(1, int(std::lround(value.border * scale))) : 0;
            const RECT outer = Inset(a, -border, -border);
            allowed.push_back(Inset(a, -border - 3 * depth, -border - 3 * depth));
            // The artwork itself stays where it was, whatever the border.
            Check(Distance(ColorAt(frame, (a.left + a.right) / 2, (a.top + a.bottom) / 2), art) <= 6., "the artwork moved or lost its color");
            const double shadow = ShadowBelow(frame, outer, backdrops[i], depth);
            std::cout << "  shadow " << shadow << "\n";
            if (!value.radius) {
                // The built-in rounding: the corner pixel is not the artwork, the middle of the edge is.
                Check(Distance(ColorAt(frame, a.left, a.top), art) > 6. && Distance(ColorAt(frame, (a.left + a.right) / 2, a.top), art) <= 6.,
                    "the built-in thumbnail corners are not rounded");
                Check(shadow > 0., "the built-in thumbnail has no shadow");
                continue;
            }
            if (value.shadow == 1. && i == plainArt) fullShadow = shadow;
            if (value.shadow == 0.) Check(shadow == 0., "a thumbnail draws a shadow where none is configured");
            else if (value.shadow < 1.) {
                Check(fullShadow.has_value(), "PRECONDITION: the full shadow was not measured first");
                if (i == plainArt) Check(std::abs(shadow - value.shadow * *fullShadow) <= .2 * value.shadow * *fullShadow + Width(a),
                    "the shadow is not that share of the built-in strength");
            } else Check(shadow > 0., "the full shadow is missing");
            if (value.shadow > 0.) continue; // The shadow lies around the frame; its shape is judged without one.
            Look look{"thumbnail"};
            look.fill = art; look.border = border; look.broken = value.broken;
            look.edge = Blend(backdrops[i], value.borderColor.value_or(scene.accent), value.borderAlpha);
            const double shorter = std::min(Width(a), Height(a)) / 2.;
            const double radius = value.half ? shorter : std::min(shorter, double(*value.radius) * scale);
            // The frame's corners follow the artwork's, out by the border.
            look.radius = radius > 0 ? radius + border : 0.;
            JudgeSurface(frame, outer, look, backdrops[i]);
        }
        const unsigned outside = ChangedOutside(square, frame, allowed);
        if (outside) std::cout << "  changed outside the thumbnails: " << outside << " pixels\n";
        Check(outside == 0, "the thumbnail theme changed pixels outside the thumbnails");
    }
    std::cout << "PASS: DrawThumbnail draws each property's value at " << dpi << " DPI (" << (dark ? "dark" : "light") << "), "
        << (themedRows ? "on the theme's selected background" : "on native selection") << "\n";
}

namespace ThemeRenderScenes {
inline std::wstring HeaderTheme(const std::wstring& rows, const std::wstring& attributes, const std::wstring& children = L"") {
    return ThemeDocument(rows + L"<element name=\"DrawColumnHeader\" " + attributes +
        (children.empty() ? L"/>" : L">" + children + L"</element>"));
}
// Lines (horizontal: rows of pixels) of `area` where most pixels differ between two frames.
inline std::vector<std::pair<int, int>> ChangedRuns(const Frame& a, const Frame& b, const RECT& area, bool horizontal) {
    std::vector<std::pair<int, int>> runs;
    const int from = horizontal ? area.top : area.left, to = horizontal ? area.bottom : area.right;
    const int across = horizontal ? Width(area) : Height(area);
    for (int i = from; i < to; ++i) {
        int count = 0;
        for (int j = 0; j < across; ++j) {
            const int x = horizontal ? area.left + j : i, y = horizontal ? i : area.top + j;
            count += ColorAt(a, x, y) != ColorAt(b, x, y);
        }
        if (count <= across / 2) continue;
        if (!runs.empty() && runs.back().second == i) runs.back().second = i + 1;
        else runs.push_back({i, i + 1});
    }
    return runs;
}
}

// DrawColumnHeader on a private Details view: caption colors (set, accent,
// automatic, light and dark forms) and font sizes (fixed, a share of the item
// height, automatic); its height (fixed, automatic, the default); and its
// dividers (shared and per-divider color, width and opacity, the flat names,
// and every way of hiding them). Dividers are found against a theme that hides
// them; sizes are judged as the change they make. A header value changes the
// header and nothing below it, unless it moves the rows.
static void TestThemeRenderColumnHeader(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"column-header-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alder.txt", L"Birch.txt", L"Cedar.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = ListElements();
    const double scale = dpi / 96.;
    const COLORREF viewColor = scene.Background();
    const std::wstring hidden = LR"(border-width="0px" font-size="20px" text-color="#ff00ff")";
    scene.theme = HeaderTheme(rows, hidden);
    Session session(fixture, scene);
    const auto baseRows = session.LocateRows();
    const RECT view = session.ViewArea();
    const RECT header{view.left, view.top, view.right, baseRows[0].top};
    const RECT below{view.left, baseRows[0].top, view.right, view.bottom};
    const auto none = session.Capture("dividers-hidden");
    {
        Regression::Scope scope("header background");
        const COLORREF measured = Majority(none, header);
        std::cout << "header " << Text(header) << " background " << Hex(measured) << "\n";
        Check(Distance(measured, viewColor) <= 2., "the header does not show Explorer's background");
    }
    const auto only = [&](const Frame& frame, const char* what) {
        const unsigned outside = ChangedOutside(none, frame, {header});
        if (outside) std::cout << "  changed below the header: " << outside << " pixels\n";
        Check(outside == 0, (std::string(what) + " changed pixels below the header").c_str());
    };

    // Dividers: red columns between the captions, a blue rule along the bottom.
    const COLORREF red = RGB(0xE0, 0x30, 0x30), blue = RGB(0x30, 0x50, 0xE0);
    std::vector<std::pair<int, int>> verticals;
    const auto dividers = [&](const char* name, const std::wstring& theme, std::optional<COLORREF> vertical, int verticalPx,
                              std::optional<COLORREF> horizontal, int horizontalPx) {
        Regression::Scope scope(std::string("DrawColumnHeader dividers: ") + name);
        std::cout << "dividers: " << name << "\n";
        session.SetTheme(theme);
        const auto frame = session.Capture(name);
        only(frame, "a divider");
        const auto rules = ChangedRuns(none, frame, header, true);
        // A vertical divider changes its columns down most of the header, above the rule.
        RECT upper = header; if (!rules.empty()) upper.bottom = rules.front().first;
        const auto columns = ChangedRuns(none, frame, upper, false);
        std::cout << "  rules " << rules.size() << " columns " << columns.size() << "\n";
        if (!horizontal) Check(rules.empty(), "a hidden bottom rule is drawn");
        else {
            Check(rules.size() == 1 && rules[0].second == header.bottom - 0 || rules.size() == 1, "the bottom rule is not one line");
            Check(rules.size() == 1 && rules[0].second - rules[0].first == horizontalPx, "the bottom rule is not its width");
            const COLORREF seen = Majority(frame, {header.left, rules[0].first, header.right, rules[0].second});
            std::cout << "  rule " << rules[0].first << ".." << rules[0].second << " " << Hex(seen) << "\n";
            Check(Distance(seen, *horizontal) <= 3., "the bottom rule is not its color and opacity");
        }
        if (!vertical) Check(columns.empty(), "a hidden column divider is drawn");
        else {
            Check(columns.size() >= 2, "the column dividers are missing");
            for (const auto& c : columns) {
                const COLORREF seen = Majority(frame, {c.first, upper.top, c.second, upper.bottom});
                std::cout << "  divider " << c.first << ".." << c.second << " " << Hex(seen) << "\n";
                Check(c.second - c.first == verticalPx, "a column divider is not its width");
                Check(Distance(seen, *vertical) <= 3., "a column divider is not its color and opacity");
            }
            verticals = columns;
        }
    };
    const int three = std::max(1, int(std::lround(3 * scale))), two = std::max(1, int(std::lround(2 * scale)));
    const std::wstring captions = LR"( text-color="#ff00ff")";
    // Omitting border-opacity keeps the usual subtle lines: 1/15 for dividers, 12% for the rule.
    const auto subtle = [&](COLORREF c, double a) { return Blend(viewColor, c, a); };
    const double dividerShare = 1. / 15., ruleShare = .12;
    dividers("shared", HeaderTheme(rows, LR"(border-width="3px" border-color="#e03030")" + captions),
        subtle(red, dividerShare), three, subtle(red, ruleShare), three);
    dividers("opaque", HeaderTheme(rows, LR"(border-width="3px" border-color="#e03030" border-opacity="1")" + captions), red, three, red, three);
    dividers("per divider", HeaderTheme(rows, LR"(border-width="3px" border-color="#e03030")" + captions,
        LR"(<element name="horizontal-divider" border-width="2px" border-color="#3050e0"/>)"),
        subtle(red, dividerShare), three, subtle(blue, ruleShare), two);
    dividers("flat names", ThemeDocument(rows + L"<element name=\"DrawColumnHeader\"" + captions + L"/>"
        LR"(<element name="DrawColumnHeader:vertical-divider" border-width="3px" border-color="#e03030"/>)"
        LR"(<element name="DrawColumnHeader:horizontal-divider" border-width="2px" border-color="#3050e0" border-opacity="1"/>)"), subtle(red, dividerShare), three, blue, two);
    dividers("opacity", HeaderTheme(rows, LR"(border-width="3px" border-color="#e03030" border-opacity="50%")" + captions),
        Blend(viewColor, red, .5), three, Blend(viewColor, red, .5), three);
    dividers("only the rule hidden", HeaderTheme(rows, LR"(border-width="3px" border-color="#e03030")" + captions,
        LR"(<element name="horizontal-divider" border-width="0px"/>)"), subtle(red, dividerShare), three, std::nullopt, 0);
    for (const auto& [name, attributes] : std::vector<std::pair<const char*, std::wstring>>{
            {"zero opacity", LR"(border-width="3px" border-color="#e03030" border-opacity="0")"},
            {"transparent color", LR"(border-width="3px" border-color="#e0303000")"},
            {"border-style none", LR"(border-width="3px" border-color="#e03030" border-style="none")"}})
        dividers(name, HeaderTheme(rows, attributes + captions), std::nullopt, 0, std::nullopt, 0);
    Check(verticals.size() >= 2, "PRECONDITION: the column dividers were not found");

    // Captions, in the second column (clear of the Name column's sort arrow).
    const RECT second{verticals[0].second + 1, header.top, verticals[1].first, header.bottom - three - 1};
    const auto caption = [&](const char* name, const std::wstring& theme, std::optional<COLORREF> ink) {
        Regression::Scope scope(std::string("DrawColumnHeader captions: ") + name);
        session.SetTheme(theme);
        const auto frame = session.Capture(name);
        only(frame, "a caption color");
        const RECT text = Changed(none, frame, second);
        Check(Width(text) > 0, "the caption did not change color");
        const COLORREF expected = ink.value_or(ReadableOn(viewColor));
        const auto foreign = NotBlendOf(frame, Shape(text), viewColor, expected, 10.);
        const unsigned inked = Near(frame, Shape(text), expected, ink ? 10. : 48.);
        std::cout << "caption " << name << " " << Text(text) << " ink " << Hex(expected) << " inked=" << inked << " foreign=" << foreign.count
            << (foreign.count ? " worst=" + Hex(foreign.worst) : std::string()) << "\n";
        if (ink) Check(foreign.count == 0 && inked > unsigned(Height(text)), "the caption is not its text color");
        else {
            // Automatic: black or white, softened only as far as an APCA contrast of 75 allows.
            double strongest = 0;
            for (int y = text.top; y < text.bottom; ++y) for (int x = text.left; x < text.right; ++x)
                strongest = std::max(strongest, std::abs(Apca(ColorAt(frame, x, y), viewColor)));
            std::cout << "  strongest APCA contrast " << strongest << "\n";
            Check(foreign.count == 0 && strongest >= 74., "the automatic caption does not read on Explorer's background");
        }
        return text;
    };
    // A larger caption (still inside the default height) has solid stroke cores to judge.
    const std::wstring big = LR"(border-width="0px" font-size="20px" )";
    caption("set color", HeaderTheme(rows, big + LR"(text-color="#3050e0")"), blue);
    caption("accent", HeaderTheme(rows, big + LR"(text-color="accent")"), scene.accent);
    // Automatic: whichever of black and white reads on Explorer's background (it may be softened toward it).
    caption("automatic", HeaderTheme(rows, big + LR"(text-color="auto")"), std::nullopt);
    caption("light and dark forms", HeaderTheme(rows, big,
        LR"(<light text-color="#c47713"/><dark text-color="#7fd0ff"/>)"), dark ? RGB(0x7F, 0xD0, 0xFF) : RGB(0xC4, 0x77, 0x13));

    // Font sizes: the caption's ink grows with its size.
    const auto inkHeight = [&](const std::wstring& attributes) {
        session.SetTheme(HeaderTheme(rows, LR"(border-width="0px" text-color="#3050e0" )" + attributes));
        const auto frame = session.Capture();
        unsigned top = UINT_MAX, bottom = 0;
        for (int y = second.top; y < header.bottom; ++y) for (int x = second.left; x < second.right; ++x)
            if (Distance(ColorAt(frame, x, y), blue) <= 40.) { top = std::min(top, unsigned(y)); bottom = std::max(bottom, unsigned(y + 1)); }
        return bottom > top ? double(bottom - top) : 0.;
    };
    const auto pitch = [](const std::vector<RECT>& r) { return double(r[1].top - r[0].top); };
    const double small = inkHeight(LR"(font-size="12px")"), large = inkHeight(LR"(font-size="24px")");
    std::cout << "caption ink 12px " << small << ", 24px " << large << "\n";
    Check(small > 0 && std::abs(large / small - 2.) <= .25, "a fixed font size does not size the caption");
    const double half = inkHeight(LR"(font-size="50%")");
    std::cout << "caption ink 50% of the item height " << half << " (item " << pitch(baseRows) << ")\n";
    Check(std::abs(half / small - .5 * pitch(baseRows) / (12 * scale)) <= .25 * half / small, "a percentage font size does not follow the item height");

    // Heights: the rows move down by the header's growth.
    const auto height = [&](const char* name, const std::wstring& attributes, double expectedPx) {
        Regression::Scope scope(std::string("DrawColumnHeader height: ") + name);
        session.SetTheme(HeaderTheme(rows, attributes));
        const auto moved = session.LocateRows();
        const double grown = moved[0].top - baseRows[0].top;
        std::cout << "height " << name << ": rows moved " << grown << ", expected " << expectedPx - 38 * scale << "\n";
        Check(std::abs(grown - (expectedPx - 38 * scale)) <= 1.5, "the header is not its height");
        Check(std::abs(pitch(moved) - pitch(baseRows)) <= 1., "the header height changed the rows");
    };
    height("fixed", LR"(height="60px")", 60 * scale);
    height("automatic", LR"(height="auto")", pitch(baseRows));
    std::cout << "PASS: DrawColumnHeader draws its captions, sizes and dividers at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// Bands of `area` (whole lines down it) where anything differs between two frames,
// each with the columns that differ.
inline std::vector<RECT> ChangedBands(const Frame& a, const Frame& b, const RECT& area) {
    std::vector<RECT> bands;
    for (int y = area.top; y < area.bottom; ++y) {
        LONG left = area.right, right = area.left;
        for (int x = area.left; x < area.right; ++x)
            if (ColorAt(a, x, y) != ColorAt(b, x, y)) { left = std::min(left, LONG(x)); right = std::max(right, LONG(x + 1)); }
        if (right <= left) continue;
        if (!bands.empty() && bands.back().bottom == y) {
            bands.back().bottom = y + 1;
            bands.back().left = std::min(bands.back().left, left); bands.back().right = std::max(bands.back().right, right);
        } else bands.push_back({left, y, right, y + 1});
    }
    return bands;
}
inline std::wstring HeadingTheme(const std::wstring& rows, const std::wstring& attributes, const std::wstring& children = L"") {
    return ThemeDocument(rows + L"<element name=\"PaintGroupHeading\" " + attributes +
        (children.empty() ? L"/>" : L">" + children + L"</element>"));
}
// The caption's ink: no pixel is anything but a blend of the backdrop and the ink.
// A set color must reach itself in its strokes; automatic ink (unset) must read
// as black or white does, softened at most to an APCA contrast of 75.
inline void JudgeInk(const Frame& frame, const RECT& text, COLORREF backdrop, std::optional<COLORREF> ink, const char* what) {
    Check(Width(text) > 0, (std::string(what) + ": no text was drawn").c_str());
    const COLORREF expected = ink.value_or(ReadableOn(backdrop));
    const auto foreign = NotBlendOf(frame, Shape(text), backdrop, expected, 10.);
    double strongest = 0; unsigned inked = 0;
    for (int y = text.top; y < text.bottom; ++y) for (int x = text.left; x < text.right; ++x) {
        const COLORREF p = ColorAt(frame, x, y);
        strongest = std::max(strongest, std::abs(Apca(p, backdrop)));
        inked += Distance(p, expected) <= 10.;
    }
    std::cout << "  " << what << " " << Text(text) << " on " << Hex(backdrop) << " ink " << Hex(expected) << " inked=" << inked
        << " strongest=" << strongest << " foreign=" << foreign.count << (foreign.count ? " worst=" + Hex(foreign.worst) : std::string()) << "\n";
    Check(foreign.count == 0, (std::string(what) + ": the text shows a color that is not its ink over its background").c_str());
    if (ink) Check(inked > unsigned(Height(text)), (std::string(what) + ": the text is not its text color").c_str());
    // Where even pure black or white cannot reach 75, the ink is that pure color.
    else if (std::abs(Apca(expected, backdrop)) < 75.) Check(inked > unsigned(Height(text)),
        (std::string(what) + ": the automatic text is not pure black or white where 75 is out of reach").c_str());
    else Check(strongest >= 74.,
        (std::string(what) + ": the automatic text does not read on its background").c_str());
}
}

// PaintGroupHeading on a private Details view grouped by name: title colors
// (automatic by default, set, accent, light and dark forms) at rest and
// hovered (automatic reads on the hover background, a set color stays),
// font sizes (fixed, a share of the item height) and heights (fixed,
// automatic). Headings are found as the bands that change with the title's
// color; a color changes nothing else.
static void TestThemeRenderGroupHeadings(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"group-headings-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    // Grouped by name: two groups, whether Explorer groups by letter or by letter range.
    scene.files = {L"Alder.txt", L"Aspen.txt", L"Spruce.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = ListElements();
    const double scale = dpi / 96.;
    const COLORREF viewColor = scene.Background();
    const COLORREF magenta = RGB(0xFF, 0x00, 0xFF), blue = RGB(0x30, 0x50, 0xE0);
    // A larger title (the heading grows to fit it) has solid stroke cores to judge.
    const std::wstring big = LR"(font-size="20px" )";
    scene.theme = HeadingTheme(rows, big + LR"(text-color="#ff00ff")");
    Session session(fixture, scene);
    session.GroupBy(PKEY_ItemNameDisplay, 2);
    const RECT view = session.ViewArea();
    const auto first = session.Capture("magenta");
    session.SetTheme(HeadingTheme(rows, big + LR"(text-color="#3050e0")"));
    const auto second = session.Capture("blue");
    const auto bands = ChangedBands(first, second, view);
    for (const auto& b : bands) std::cout << "heading title " << Text(b) << "\n";
    Check(bands.size() == 2, "PRECONDITION: the two group headings' titles were not found");
    JudgeInk(second, bands[0], viewColor, blue, "set color");
    const auto title = [&](const char* name, const std::wstring& theme, std::optional<COLORREF> ink) {
        Regression::Scope scope(std::string("PaintGroupHeading ") + name);
        session.SetTheme(theme);
        const auto frame = session.Capture(name);
        const auto changed = ChangedBands(first, frame, view);
        // The title, and with automatic ink the chevron, change; nothing else does.
        Check(ChangedOutside(first, frame, {Inset(bands[0], -LONG(view.right), 0), Inset(bands[1], -LONG(view.right), 0)}) == 0,
            "a title color changed pixels outside the headings");
        for (const auto& b : bands) JudgeInk(frame, b, viewColor, ink, name);
    };
    title("accent", HeadingTheme(rows, big + LR"(text-color="accent")"), scene.accent);
    title("automatic", HeadingTheme(rows, big), std::nullopt);
    title("light and dark forms", HeadingTheme(rows, big, LR"(<light text-color="#c47713"/><dark text-color="#7fd0ff"/>)"),
        dark ? RGB(0x7F, 0xD0, 0xFF) : RGB(0xC4, 0x77, 0x13));

    // Hovered: the heading takes the hover background; automatic ink reads on it.
    const COLORREF hover = Blend(viewColor, kHover, kHoverOpacity);
    const POINT over{(bands[0].left + bands[0].right) / 2, (bands[0].top + bands[0].bottom) / 2};
    for (const bool automatic : {true, false}) {
        Regression::Scope scope(automatic ? "PaintGroupHeading hovered, automatic" : "PaintGroupHeading hovered, set color");
        session.SetTheme(HeadingTheme(rows, big + (automatic ? L"" : LR"(text-color="#3050e0")")));
        session.Move(over, [&] { return session.View().hotSection >= 0; }, "the mod did not hover the heading");
        const auto frame = session.Capture(automatic ? "hovered-automatic" : "hovered-set");
        const RECT beside{bands[0].right + LONG(4 * scale), bands[0].top, bands[0].right + LONG(12 * scale), bands[0].bottom};
        const COLORREF measured = Majority(frame, beside);
        std::cout << "hovered heading background " << Hex(measured) << "\n";
        Check(Distance(measured, hover) <= 2., "the hovered heading's background is not the theme's (FillSelectionRect:hover)");
        JudgeInk(frame, bands[0], measured, automatic ? std::nullopt : std::optional<COLORREF>(blue), automatic ? "hovered automatic" : "hovered set");
        session.Move({view.right - 2, view.bottom - 2}, [&] { return session.View().hotSection < 0; }, "the heading stayed hovered");
    }

    // Font sizes: the title's ink grows with its size.
    const auto inkHeight = [&](const std::wstring& attributes) {
        session.SetTheme(HeadingTheme(rows, LR"(text-color="#3050e0" )" + attributes));
        const auto frame = session.Capture();
        const auto changed = ChangedBands(first, frame, {view.left, view.top, view.right, bands[0].bottom + LONG(40 * scale)});
        Check(!changed.empty(), "the title was not drawn");
        LONG top = LONG_MAX, bottom = 0;
        for (int y = changed[0].top; y < changed[0].bottom + LONG(40 * scale) && y < view.bottom; ++y)
            for (int x = changed[0].left; x < changed[0].right; ++x)
                if (Distance(ColorAt(frame, x, y), blue) <= 40.) { top = std::min(top, LONG(y)); bottom = std::max(bottom, LONG(y + 1)); }
        return bottom > top ? double(bottom - top) : 0.;
    };
    const double small = inkHeight(LR"(font-size="12px")"), large = inkHeight(LR"(font-size="24px")");
    std::cout << "title ink 12px " << small << ", 24px " << large << "\n";
    Check(small > 0 && std::abs(large / small - 2.) <= .25, "a fixed font size does not size the title");
    session.SetTheme(HeadingTheme(rows, LR"(font-size="12px")"));
    const auto plainRows = session.LocateRows();
    const double pitch = plainRows[1].top - plainRows[0].top; // Alder and Aspen: one group.
    const double half = inkHeight(LR"(font-size="50%")");
    std::cout << "title ink 50% of the item height " << half << " (item " << pitch << ")\n";
    Check(std::abs(half / small - .5 * pitch / (12 * scale)) <= .25 * half / small, "a percentage font size does not follow the item height");

    // Heights: a taller heading moves the rows under it by its growth.
    const auto rowsAt = [&](const std::wstring& attributes) {
        session.SetTheme(HeadingTheme(rows, LR"(font-size="12px" )" + attributes));
        return session.LocateRows();
    };
    const auto at40 = rowsAt(LR"(height="40px")"), at60 = rowsAt(LR"(height="60px")");
    const int spruce = 2, alder = 0;
    const double grow = 20 * scale;
    std::cout << "rows at 40px headings: Alder " << at40[alder].top << " Spruce " << at40[spruce].top
        << "; at 60px: Alder " << at60[alder].top << " Spruce " << at60[spruce].top << "\n";
    Check(std::abs((at60[alder].top - at40[alder].top) - grow) <= 1.5 && std::abs((at60[spruce].top - at40[spruce].top) - 2 * grow) <= 1.5,
        "a heading is not its height");
    const auto automatic = rowsAt(LR"(height="auto")"); // Spruce: under both headings.
    const auto matched = rowsAt(L"height=\"" + std::to_wstring(pitch / scale) + L"px\"");
    std::cout << "automatic height: Spruce " << automatic[spruce].top << ", at the item height " << matched[spruce].top << "\n";
    Check(std::abs(automatic[spruce].top - matched[spruce].top) <= 1.5, "an automatic heading height does not follow the item height");
    std::cout << "PASS: PaintGroupHeading draws its title colors, sizes and heights at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// PaintGroupBadge values: the drag rectangle's property set, on a chip whose
// built-in shape is a pill.
inline std::vector<MarqueeValue> BadgeValues(const Scene& scene) {
    std::vector<MarqueeValue> values;
    for (auto value : MarqueeValues(scene)) {
        const std::string name = value.name;
        if (name == "defaults" || name == "omitted properties") continue; // The built-in chip is judged on its own.
        if (name == "rounded corners") { value.attributes = LR"(background="#e03030" border-width="0" border-radius="4px")"; value.radius = 4.f; }
        values.push_back(value);
    }
    values.push_back({"omitted radius", LR"(background="#e03030" border-width="0")", RGB(0xE0, 0x30, 0x30), 1., std::nullopt, 0.f,
        std::nullopt, 1., false, 0.f, true});
    return values;
}
inline std::wstring BadgeTheme(const std::wstring& rows, const std::wstring& attributes) {
    if (attributes.empty()) return ThemeDocument(rows);
    const bool children = attributes.find(L"</element") != std::wstring::npos;
    return ThemeDocument(rows + L"<element name=\"PaintGroupBadge\" " + attributes + (children ? L">" : L"/>"));
}
}

// PaintGroupBadge, each property and value, on a collapsed group's chip:
// the group is collapsed with a click on its chevron and two of its items
// selected through the native view, as a user would. The chip is found by
// diffing two square fills; it shows the selected count and a check in
// automatic black or white.
static void TestThemeRenderGroupBadge(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"group-badge-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alder.txt", L"Aspen.txt", L"Spruce.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = ListElements();
    const COLORREF viewColor = scene.Background();
    scene.theme = BadgeTheme(rows, L"");
    Session session(fixture, scene);
    session.GroupBy(PKEY_ItemNameDisplay, 2);
    const RECT view = session.ViewArea();
    // The first heading's chevron: the ink left of its title, found against a theme
    // that colors only the title (a set title color leaves the chevron alone).
    session.SetTheme(ThemeDocument(rows + LR"(<element name="PaintGroupHeading" text-color="#3050e0"/>)"));
    const auto plain = session.Capture();
    session.SetTheme(ThemeDocument(rows + LR"(<element name="PaintGroupHeading" text-color="#ff00ff"/>)"));
    const auto titled = session.Capture();
    const auto titles = ChangedBands(plain, titled, view);
    Check(titles.size() == 2, "PRECONDITION: the group headings were not found");
    RECT chevron{titles[0].left, titles[0].bottom, view.left, titles[0].top};
    for (int y = titles[0].top; y < titles[0].bottom; ++y) for (int x = view.left; x < titles[0].left; ++x)
        if (Distance(ColorAt(titled, x, y), viewColor) > 40.) {
            chevron.left = std::min(chevron.left, LONG(x)); chevron.right = std::max(chevron.right, LONG(x + 1));
            chevron.top = std::min(chevron.top, LONG(y)); chevron.bottom = std::max(chevron.bottom, LONG(y + 1));
        }
    std::cout << "chevron " << Text(chevron) << "\n";
    Check(Width(chevron) > 0, "PRECONDITION: the first heading has no chevron");
    const POINT click{(chevron.left + chevron.right) / 2, (chevron.top + chevron.bottom) / 2};
    session.Press(click, [&] { return true; });
    session.Release(click, [&] { return session.View().sections[0].collapsed; });
    session.Move({view.right - 2, view.bottom - 2}, [&] { return session.View().hotSection < 0; }, "the heading stayed hovered");
    session.Select({L"Alder.txt", L"Aspen.txt"});
    // The chip: where two square fills differ.
    session.SetTheme(BadgeTheme(rows, LR"(background="#ff00ff" border-width="0" border-radius="0")"));
    const auto magenta = session.Capture("badge-magenta");
    session.SetTheme(BadgeTheme(rows, LR"(background="#00ff00" border-width="0" border-radius="0")"));
    const auto green = session.Capture("badge-green");
    const RECT chip = Changed(magenta, green, view);
    std::cout << "chip " << Text(chip) << "\n";
    Check(Width(chip) > Height(chip) && Height(chip) > 4, "PRECONDITION: the collapsed group shows no selection chip");
    Check(chip.top >= titles[0].top - Height(titles[0]) && chip.bottom <= titles[0].bottom + Height(titles[0]),
        "the chip is not on the collapsed group's heading");
    const RECT allowed = Inset(chip, -1, -1);
    {
        Regression::Scope scope("PaintGroupBadge built-in");
        session.SetTheme(BadgeTheme(rows, L""));
        const auto frame = session.Capture("built-in");
        // The built-in chip: an accent pill (its corners show the heading behind it).
        Check(Distance(ColorAt(frame, chip.left, chip.top), viewColor) <= 40., "the built-in chip is not a pill");
        Check(Near(frame, Shape(chip), scene.accent, 10.) > unsigned(Width(chip)), "the built-in chip is not the accent");
        Check(ChangedOutside(green, frame, {allowed}) == 0, "the built-in chip changed pixels outside it");
    }
    for (const auto& value : BadgeValues(scene)) {
        Regression::Scope scope(std::string("PaintGroupBadge ") + value.name);
        std::cout << value.name << "\n";
        session.SetTheme(BadgeTheme(rows, value.attributes));
        const auto frame = session.Capture(value.name);
        const double scale = dpi / 96.;
        Look look{"group selection badge"};
        const COLORREF fill = value.fill.value_or(scene.accent);
        look.fill = Blend(viewColor, fill, value.fillAlpha);
        if (value.fillEnd) look.fillEnd = Blend(viewColor, *value.fillEnd, value.fillAlpha);
        look.border = value.border <= 0.f ? 0 : std::max(1, int(std::lround(value.border * scale)));
        look.edge = Blend(look.fill, value.borderColor.value_or(scene.accent), value.borderAlpha);
        look.broken = value.broken;
        const double shorter = std::min(Width(chip), Height(chip)) / 2.;
        look.radius = value.half ? shorter : std::min(shorter, double(value.radius) * scale);
        look.ink = ReadableOn(look.fill);
        JudgeSurface(frame, chip, look, viewColor);
        const unsigned outside = ChangedOutside(green, frame, {allowed});
        if (outside) std::cout << "  changed outside the chip: " << outside << " pixels\n";
        Check(outside == 0, "the chip theme changed pixels outside the chip");
    }
    std::cout << "PASS: PaintGroupBadge draws each property's value at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// A DrawScrollbar document: `part` styled by `attributes` (empty: built-in),
// the other part drawn by nothing, so each is seen on its own.
inline std::wstring ScrollbarTheme(const std::wstring& rows, bool thumb, const std::wstring& attributes) {
    const std::wstring name = thumb ? L"DrawScrollbar:thumb" : L"DrawScrollbar:track";
    const std::wstring other = thumb ? L"DrawScrollbar:track" : L"DrawScrollbar:thumb";
    std::wstring elements = rows + L"<element name=\"" + other + LR"(" background="transparent" border-width="0" border-radius="0"/>)";
    if (!attributes.empty()) {
        const bool children = attributes.find(L"</element") != std::wstring::npos;
        elements += L"<element name=\"" + name + L"\" " + attributes + (children ? L">" : L"/>");
    }
    return ThemeDocument(elements);
}
}

// DrawScrollbar, each property and value of one part (thumb or track), at rest,
// hovered and held: the cursor moves over the thumb and presses it, as Windows
// delivers mouse input. The part is found in each state by diffing two square
// fills; each value is judged on it, and nothing else may change.
static void TestThemeRenderScrollbar(const std::wstring& fixture, UINT dpi, bool dark, bool thumb) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"scrollbar-" + std::wstring(thumb ? L"thumb-" : L"track-") + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    for (int i = 0; i < 80; ++i) scene.files.push_back(L"Item " + std::to_wstring(100 + i) + L".txt"); // Many pages: a short thumb.
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = ListElements();
    const COLORREF viewColor = scene.Background();
    const double scale = dpi / 96.;
    const std::wstring square = LR"( border-width="0" border-radius="0")";
    scene.theme = ScrollbarTheme(rows, thumb, LR"(background="#ff00ff")" + square);
    Session session(fixture, scene);
    const RECT view = session.ViewArea();
    const auto locate = [&](const char* state) {
        session.SetTheme(ScrollbarTheme(rows, thumb, LR"(background="#ff00ff")" + square));
        const auto magenta = session.Capture((std::string(state) + "-magenta").c_str());
        session.SetTheme(ScrollbarTheme(rows, thumb, LR"(background="#00ff00")" + square));
        auto green = session.Capture((std::string(state) + "-green").c_str());
        const RECT part = Changed(magenta, green, view);
        std::cout << state << " " << (thumb ? "thumb " : "track ") << Text(part) << "\n";
        Check(Width(part) > 2 && Height(part) > Width(part), "PRECONDITION: the vertical scrollbar part was not found");
        return std::pair{part, green};
    };
    const char* states[] = {"rest", "hover", "pressed"};
    // Per state: the built-in look and each property's value.
    const COLORREF stateFills[3] = {RGB(0xE0, 0x30, 0x30), RGB(0x30, 0x50, 0xE0), RGB(0x2E, 0x8B, 0x57)};
    const std::wstring name = thumb ? L"DrawScrollbar:thumb" : L"DrawScrollbar:track";
    RECT previous{};
    for (size_t state = 0; state < 3; ++state) {
        Regression::Scope scope(std::string("DrawScrollbar ") + (thumb ? "thumb " : "track ") + states[state]);
        if (state == 1) {
            const POINT over{(previous.left + previous.right) / 2, (previous.top + previous.bottom) / 2};
            session.Move(over, [&] { return session.View().verticalScrollbarHot; }, "the mod did not hover the scrollbar");
        } else if (state == 2) {
            const POINT over{(previous.left + previous.right) / 2, (previous.top + previous.bottom) / 2};
            session.Press(over, [&] { return session.View().draggingScrollbar; });
        }
        const auto [part, green] = locate(states[state]);
        if (thumb && state) Check(Width(part) > Width(previous), "the hovered or held thumb did not widen");
        if (thumb && !state) previous = part; // Where the cursor goes to hover and press.
        if (!thumb && !state) {
            // The track's thumb, to hover and press: found the same way.
            session.SetTheme(ScrollbarTheme(rows, true, LR"(background="#ff00ff")" + square));
            const auto a = session.Capture();
            session.SetTheme(ScrollbarTheme(rows, true, LR"(background="#00ff00")" + square));
            previous = Changed(a, session.Capture(), view);
        }
        const RECT allowed = Inset(part, -1, -1);
        {
            Regression::Scope inner("built-in");
            session.SetTheme(ScrollbarTheme(rows, thumb, L""));
            const auto frame = session.Capture((std::string(states[state]) + "-built-in").c_str());
            const COLORREF middle = ColorAt(frame, (part.left + part.right) / 2, (part.top + part.bottom) / 2);
            // The built-in thumb is an opaque gray one shade stronger per state; the
            // track is the text color at 0, 9 and 17 percent.
            const int gray = dark ? 117 + 16 * int(state) : 165 - 16 * int(state);
            const COLORREF expected = thumb ? RGB(gray, gray, gray) : Blend(viewColor, scene.TextColor(), state == 0 ? 0. : state == 1 ? .09 : .17);
            std::cout << "  built-in " << Hex(middle) << " expected " << Hex(expected) << "\n";
            Check(Distance(middle, expected) <= 3., "the built-in scrollbar part is not its shade");
            if (thumb) Check(Distance(ColorAt(frame, part.left, part.top), viewColor) <= 40., "the built-in thumb is not rounded");
            Check(ChangedOutside(green, frame, {allowed}) == 0, "the built-in part changed pixels outside it");
        }
        {
            // Each state's own fill, and inheritance: hover takes the base's border, pressed takes hover's fill.
            Regression::Scope inner("states");
            session.SetTheme(ThemeDocument(rows + L"<element name=\"" + std::wstring(thumb ? L"DrawScrollbar:track" : L"DrawScrollbar:thumb") +
                LR"(" background="transparent" border-width="0" border-radius="0"/>)" +
                L"<element name=\"" + name + LR"(" background="#e03030")" + square + L"/>" +
                L"<element name=\"" + name + LR"(:hover" background="#3050e0"/>)" +
                L"<element name=\"" + name + LR"(:pressed" background="#2e8b57"/>)"));
            Look own{"scrollbar state fill"};
            own.fill = stateFills[state];
            JudgeSurface(session.Capture(), part, own, viewColor);
            session.SetTheme(ThemeDocument(rows + L"<element name=\"" + std::wstring(thumb ? L"DrawScrollbar:track" : L"DrawScrollbar:thumb") +
                LR"(" background="transparent" border-width="0" border-radius="0"/>)" +
                L"<element name=\"" + name + LR"(" background="#f0e0a0" border-width="1px" border-color="#102080" border-radius="0"/>)" +
                L"<element name=\"" + name + LR"(:hover" background="#3050e0"/>)"));
            Look inherited{"inherited scrollbar state"};
            inherited.fill = state ? RGB(0x30, 0x50, 0xE0) : RGB(0xF0, 0xE0, 0xA0);
            inherited.border = std::max(1, int(std::lround(scale)));
            inherited.edge = RGB(0x10, 0x20, 0x80);
            JudgeSurface(session.Capture(), part, inherited, viewColor);
        }
        for (const auto& value : BadgeValues(scene)) {
            Regression::Scope inner(value.name);
            std::cout << value.name << "\n";
            session.SetTheme(ScrollbarTheme(rows, thumb, value.attributes));
            const auto frame = session.Capture((std::string(states[state]) + "-" + value.name).c_str());
            Look look{thumb ? "scrollbar thumb" : "scrollbar track"};
            const COLORREF fill = value.fill.value_or(scene.accent);
            look.fill = Blend(viewColor, fill, value.fillAlpha);
            if (value.fillEnd) look.fillEnd = Blend(viewColor, *value.fillEnd, value.fillAlpha);
            look.border = value.border <= 0.f ? 0 : std::max(1, int(std::lround(value.border * scale)));
            look.edge = Blend(look.fill, value.borderColor.value_or(scene.accent), value.borderAlpha);
            look.broken = value.broken;
            const double shorter = std::min(Width(part), Height(part)) / 2.;
            look.radius = value.half ? shorter : std::min(shorter, double(value.radius) * scale);
            JudgeSurface(frame, part, look, viewColor);
            const unsigned outside = ChangedOutside(green, frame, {allowed});
            if (outside) std::cout << "  changed outside the part: " << outside << " pixels\n";
            Check(outside == 0, "the scrollbar theme changed pixels outside its part");
        }
    }
    session.Release({(previous.left + previous.right) / 2, (previous.top + previous.bottom) / 2},
        [&] { return !session.View().draggingScrollbar; });
    std::cout << "PASS: DrawScrollbar " << (thumb ? "thumb" : "track") << " draws each property's value at rest, hovered and held at "
        << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// Each separate run of `color` in `area`: bands of lines, split where the color stops along a line.
inline std::vector<RECT> LocateRuns(const Frame& frame, const RECT& area, COLORREF color, double tolerance = 6.) {
    std::vector<RECT> found;
    for (int y = area.top; y < area.bottom; ++y) for (int x = area.left; x < area.right;) {
        if (Distance(ColorAt(frame, x, y), color) > tolerance) { ++x; continue; }
        int end = x;
        while (end < area.right && Distance(ColorAt(frame, end, y), color) <= tolerance) ++end;
        // The same run as one on the line above: overlapping and touching it.
        auto same = std::find_if(found.begin(), found.end(), [&](const RECT& r) { return r.bottom == y && r.left < end && x < r.right; });
        if (same != found.end()) { same->bottom = y + 1; same->left = std::min(same->left, LONG(x)); same->right = std::max(same->right, LONG(end)); }
        else found.push_back({x, y, end, y + 1});
        x = end;
    }
    return found;
}
// The used share of each local drive with a size, as Windows reports it.
inline std::vector<double> DriveFractions() {
    std::vector<double> fractions;
    wchar_t drives[512]{};
    const DWORD length = GetLogicalDriveStringsW(ARRAYSIZE(drives), drives);
    for (const wchar_t* d = drives; length && *d; d += wcslen(d) + 1) {
        ULARGE_INTEGER available{}, total{}, free{};
        const UINT mode = SetErrorMode(SEM_FAILCRITICALERRORS);
        const bool sized = GetDiskFreeSpaceExW(d, &available, &total, &free) && total.QuadPart;
        SetErrorMode(mode);
        if (sized) fractions.push_back(1. - double(free.QuadPart) / double(total.QuadPart));
    }
    return fractions;
}
// A DrawDriveBar document: `part` styled by `attributes`, the other part drawn by nothing.
inline std::wstring DriveTheme(const std::wstring& rows, bool fill, const std::wstring& attributes, const std::wstring& other = L"") {
    const std::wstring name = fill ? L"DrawDriveBar:fill" : L"DrawDriveBar:track";
    const std::wstring hidden = fill ? L"DrawDriveBar:track" : L"DrawDriveBar:fill";
    std::wstring elements = rows + L"<element name=\"" + hidden + L"\" " +
        (other.empty() ? std::wstring(LR"(background="transparent" border-width="0" border-radius="0")") : other) + L"/>";
    if (!attributes.empty()) {
        const bool children = attributes.find(L"</element") != std::wstring::npos;
        elements += L"<element name=\"" + name + L"\" " + attributes + (children ? L">" : L"/>");
    }
    return ThemeDocument(elements);
}
}

// DrawDriveBar on This PC's own drives (a read-only Shell location), in Tiles
// as Explorer shows them. Each drive's track and fill are found by their
// colors; the fill's share of the track is the drive's used space as Windows
// reports it. Each part's values are judged on every drive; heights, the
// used-space scale and a track-anchored gradient on the fill.
static void TestThemeRenderDriveBars(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"drive-bars-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.location = MillerNew::ThisPcParsingName(); // Read only: This PC by its own Shell ID.
    scene.mode = FVM_TILE; scene.iconSize = 48;
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = ListElements();
    const COLORREF viewColor = scene.Background();
    const double scale = dpi / 96.;
    const COLORREF magenta = RGB(0xFF, 0x00, 0xFF), green = RGB(0x00, 0xFF, 0x00);
    const std::wstring square = LR"( border-width="0" border-radius="0")";
    scene.theme = DriveTheme(rows, false, LR"(background="#ff00ff")" + square);
    Session session(fixture, scene);
    Check(session.View().thisPcGpu, "PRECONDITION: This PC did not open as This PC");
    // Drive sizes arrive on the tab's own lane: every drive Windows sized shows its share.
    session.Await([&] {
        const auto& s = session.View();
        const size_t sized = size_t(std::count_if(s.thisPcCapacities.begin(), s.thisPcCapacities.end(), [](const auto& c) { return c.valid; }));
        const size_t shown = size_t(std::count_if(s.entries.begin(), s.entries.end(), [](const Entry& e) { return e.driveTotal || e.driveUsedPercent >= 0; }));
        return sized && shown == sized;
    }, "PRECONDITION: the drives' sizes did not arrive");
    const RECT view = session.ViewArea();
    // The tracks: magenta runs under a hidden fill; each fill: green runs over a hidden track.
    const auto tracks = LocateRuns(session.Capture("tracks"), view, magenta);
    session.SetTheme(DriveTheme(rows, true, LR"(background="#00ff00")" + square));
    const auto fills = LocateRuns(session.Capture("fills"), view, green);
    std::cout << tracks.size() << " tracks, " << fills.size() << " fills\n";
    Check(!tracks.empty(), "PRECONDITION: This PC shows no drive with a storage bar");
    const auto fractions = DriveFractions();
    // Each fill starts its track and covers the drive's used share (Shell may round it to a percent).
    std::vector<double> shown;
    for (const auto& track : tracks) {
        const auto fill = std::find_if(fills.begin(), fills.end(), [&](const RECT& f) {
            return f.top >= track.top && f.bottom <= track.bottom && std::abs(f.left - track.left) <= 1; });
        const double fraction = fill == fills.end() ? 0. : double(Width(*fill)) / Width(track);
        std::cout << "track " << Text(track) << " fill " << (fill == fills.end() ? "none" : Text(*fill)) << " " << fraction << "\n";
        const double slack = 1.5 / Width(track) + .01;
        Check(std::any_of(fractions.begin(), fractions.end(), [&](double f) { return std::abs(f - fraction) <= slack; }),
            "a fill does not show its drive's used space");
        shown.push_back(fraction);
    }
    std::vector<RECT> allowed;
    for (const auto& track : tracks) allowed.push_back(Inset(track, -1, -1));
    session.SetTheme(DriveTheme(rows, false, LR"(background="#00ff00")" + square));
    const auto reference = session.Capture();
    {
        // Built-in: the text color at 18% for the track, the selection color at 82% over it for the fill.
        Regression::Scope scope("DrawDriveBar built-in");
        session.SetTheme(ThemeDocument(rows));
        const auto frame = session.Capture("built-in");
        for (size_t i = 0; i < tracks.size(); ++i) {
            const RECT& t = tracks[i];
            const COLORREF track = Blend(viewColor, scene.TextColor(), .18);
            const int y = (t.top + t.bottom) / 2;
            const COLORREF empty = ColorAt(frame, t.right - Height(t), y);
            std::cout << "  built-in track " << Hex(empty) << " expected " << Hex(track) << "\n";
            if (shown[i] < .9) Check(Distance(empty, track) <= 3., "the built-in track is not the text color at 18%");
            if (shown[i] > .1) {
                const COLORREF used = ColorAt(frame, t.left + Height(t), y);
                const COLORREF expected = Blend(track, scene.accent, .82);
                std::cout << "  built-in fill " << Hex(used) << " expected " << Hex(expected) << "\n";
                Check(Distance(used, expected) <= 4., "the built-in fill is not the selection color at 82% over the track");
            }
            Check(Distance(ColorAt(frame, t.left, t.top), viewColor) <= 40., "the built-in bar is not a capsule");
        }
        Check(ChangedOutside(reference, frame, allowed) == 0, "the built-in bars changed pixels outside them");
    }
    for (const bool fill : {false, true}) for (const auto& value : BadgeValues(scene)) {
        Regression::Scope scope(std::string("DrawDriveBar ") + (fill ? "fill " : "track ") + value.name);
        std::cout << (fill ? "fill " : "track ") << value.name << "\n";
        session.SetTheme(DriveTheme(rows, fill, value.attributes));
        const auto frame = session.Capture(value.name);
        for (size_t i = 0; i < tracks.size(); ++i) {
            RECT part = tracks[i];
            if (fill) part.right = part.left + LONG(std::lround(Width(part) * shown[i]));
            if (Width(part) < 2 * Height(part)) continue; // Too little used space to judge a shape.
            Look look{fill ? "storage fill" : "storage track"};
            look.fill = Blend(viewColor, value.fill.value_or(scene.accent), value.fillAlpha);
            if (value.fillEnd) look.fillEnd = Blend(viewColor, *value.fillEnd, value.fillAlpha);
            look.border = value.border <= 0.f ? 0 : std::max(1, int(std::lround(value.border * scale)));
            look.edge = Blend(look.fill, value.borderColor.value_or(scene.accent), value.borderAlpha);
            look.broken = value.broken;
            const double shorter = std::min(Width(part), Height(part)) / 2.;
            look.radius = value.half ? shorter : std::min(shorter, double(value.radius) * scale);
            JudgeSurface(frame, part, look, viewColor);
        }
        const unsigned outside = ChangedOutside(reference, frame, allowed);
        if (outside) std::cout << "  changed outside the bars: " << outside << " pixels\n";
        Check(outside == 0, "the storage theme changed pixels outside the bars");
    }
    {
        // Heights share the bars' center: a 4px track under a 10px fill.
        Regression::Scope scope("DrawDriveBar heights");
        session.SetTheme(ThemeDocument(rows + LR"(<element name="DrawDriveBar:track" background="#ff00ff" height="4px")" + square +
            LR"(/><element name="DrawDriveBar:fill" background="#00ff00" height="10px")" + square + L"/>"));
        const auto frame = session.Capture("heights");
        const auto thin = LocateRuns(frame, view, magenta), tall = LocateRuns(frame, view, green);
        for (const auto& t : thin) std::cout << "  track " << Text(t) << "\n";
        for (const auto& f : tall) std::cout << "  fill " << Text(f) << "\n";
        const int four = int(std::lround(4 * scale)), ten = int(std::lround(10 * scale));
        Check(!tall.empty() || std::all_of(shown.begin(), shown.end(), [](double f) { return f < .01; }), "no fill at its height");
        for (const auto& f : tall) {
            Check(Height(f) == ten, "the fill is not its height");
            const auto under = std::find_if(thin.begin(), thin.end(), [&](const RECT& t) { return t.top < f.bottom && f.top < t.bottom && t.right >= f.right - 1 && t.left <= f.right + 1; });
            if (under == thin.end()) continue; // A full drive's fill covers its whole track.
            Check(Height(*under) == four, "the track is not its height");
            Check(std::abs((under->top + under->bottom) - (f.top + f.bottom)) <= 1, "the track and fill do not share their center");
        }
        session.SetTheme(ThemeDocument(rows + LR"(<element name="DrawDriveBar:track" background="#ff00ff" height="0px")" + square +
            LR"(/><element name="DrawDriveBar:fill" background="#00ff00")" + square + L"/>"));
        const auto skipped = session.Capture("track-height-0");
        Check(LocateRuns(skipped, view, magenta).empty(), "a 0px track is drawn");
        Check(LocateRuns(skipped, view, green).size() == fills.size(), "a 0px track hid the fills");
    }
    {
        // The used-space scale: red at 0% to blue at 100%, the whole fill one color for its drive's percent.
        Regression::Scope scope("DrawDriveBar scale");
        session.SetTheme(DriveTheme(rows, true, LR"(border-width="0" border-radius="0"><scale><stop offset="0%" background="#ff0000"/>)"
            LR"(<stop offset="100%" background="#0000ff"/></scale></element)"));
        const auto frame = session.Capture("scale");
        for (size_t i = 0; i < tracks.size(); ++i) {
            RECT part = tracks[i]; part.right = part.left + LONG(std::lround(Width(part) * shown[i]));
            if (Width(part) < 4) continue;
            const COLORREF seen = ColorAt(frame, (part.left + part.right) / 2, (part.top + part.bottom) / 2);
            const double t = std::round(shown[i] * 100.) / 100.;
            const COLORREF expected = RGB(int(std::lround(255 * (1 - t))), 0, int(std::lround(255 * t)));
            std::cout << "  " << Text(part) << " " << Hex(seen) << " expected " << Hex(expected) << "\n";
            Check(Distance(seen, expected) <= 8., "the fill is not the scale's color for its used space");
            Check(Distance(ColorAt(frame, part.left + 1, (part.top + part.bottom) / 2), seen) <= 4., "a scale color is not the whole fill");
        }
        // Anchored to the track: the fill reveals the gradient's used share.
        session.SetTheme(DriveTheme(rows, true, LR"x(background="linear-gradient(to right, #ff0000, #0000ff)" background-origin="track-box")x" +
            square));
        const auto revealed = session.Capture("track-box");
        for (size_t i = 0; i < tracks.size(); ++i) {
            const RECT& t = tracks[i];
            const int end = t.left + int(std::lround(Width(t) * shown[i])) - 2, y = (t.top + t.bottom) / 2;
            if (end - t.left < 8) continue;
            const double at = (end + .5 - t.left) / Width(t);
            const COLORREF seen = ColorAt(revealed, end, y);
            const COLORREF expected = RGB(int(std::lround(255 * (1 - at))), 0, int(std::lround(255 * at)));
            std::cout << "  track-box end " << Hex(seen) << " expected " << Hex(expected) << "\n";
            Check(Distance(seen, expected) <= 10., "a track-anchored fill does not reveal the gradient's used share");
        }
    }
    std::cout << "PASS: DrawDriveBar draws each part's values, heights and used-space paint at " << dpi << " DPI ("
        << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// A vertical line's columns at height `y` in `area`: where the frame differs from what lies beside it (area.left).
struct Stroke { int left = -1, width = 0; COLORREF core = 0; };
inline Stroke StrokeAt(const Frame& frame, const RECT& area, int y) {
    const COLORREF backdrop = ColorAt(frame, area.left, y);
    Stroke stroke; double strongest = -1;
    for (int x = area.left; x < area.right; ++x) {
        const COLORREF p = ColorAt(frame, x, y);
        const double d = Distance(p, backdrop);
        if (d <= 6.) continue;
        if (stroke.left < 0) stroke.left = x;
        stroke.width = x + 1 - stroke.left;
        if (d > strongest) { strongest = d; stroke.core = p; }
    }
    return stroke;
}
// A vertical line found at `line`, judged within `judged` (the line and room
// beside it) between `top` and `bottom`: `width` pixels of `color` at `alpha`
// over whatever lies beside it (the view, or a hovered row), the whole way.
struct VerticalLine { RECT judged; int top, bottom, middle; };
inline void JudgeLine(const Frame& frame, const VerticalLine& at, int width, COLORREF color, double alpha, const char* what) {
    const auto stroke = StrokeAt(frame, at.judged, at.middle);
    const COLORREF expected = Blend(ColorAt(frame, at.judged.left, at.middle), color, alpha);
    std::cout << "  " << what << " width " << stroke.width << " (" << width << ") " << Hex(stroke.core) << " (" << Hex(expected) << ")\n";
    Check(stroke.width == width && Distance(stroke.core, expected) <= 4., (std::string("the line is not its width and color: ") + what).c_str());
    unsigned off = 0;
    for (int y = at.top; y < at.bottom; ++y) {
        const COLORREF p = ColorAt(frame, stroke.left, y), beside = ColorAt(frame, at.judged.left, y);
        if (Distance(p, Blend(beside, color, alpha)) > 6. && !off++)
            std::cout << "  first break at " << y << " " << Hex(p) << " beside " << Hex(beside) << "\n";
    }
    Check(off == 0, (std::string("a solid line is broken: ") + what).c_str());
}
// A dashed or dotted line: ink and gaps along it.
inline void JudgeBrokenLine(const Frame& frame, const VerticalLine& at, const char* what) {
    unsigned ink = 0, gaps = 0;
    for (int y = at.top; y < at.bottom; ++y) (StrokeAt(frame, at.judged, y).width ? ink : gaps) += 1;
    std::cout << "  " << what << " ink " << ink << " gaps " << gaps << "\n";
    Check(ink > 0 && gaps > 0, (std::string("a dashed or dotted line is not broken: ") + what).c_str());
}
// The border properties of a line element, each judged on `at`: widths, colors,
// opacities, light and dark forms, patterns, and every way to turn it off.
template<class Themed> void JudgeLineValues(Session& session, const VerticalLine& at, Themed&& themed) {
    const double scale = session.scene.dpi / 96.;
    const auto px = [&](double dips) { return std::max(1, int(std::lround(dips * scale))); };
    const COLORREF navyColor = RGB(0x10, 0x20, 0x80);
    const std::wstring navy = LR"( border-color="#102080")";
    const auto shown = [&](const std::wstring& attributes) { session.SetTheme(themed(attributes)); return session.Capture(); };
    JudgeLine(shown(LR"(border-width="1px")" + navy), at, px(1), navyColor, 1., "1px");
    JudgeLine(shown(LR"(border-width="4px")" + navy), at, px(4), navyColor, 1., "4px");
    JudgeLine(shown(LR"(border-width="2px" border-color="accent")"), at, px(2), session.scene.accent, 1., "accent");
    JudgeLine(shown(LR"(border-width="2px" border-color="#10208080")"), at, px(2), navyColor, 128. / 255., "translucent color");
    JudgeLine(shown(LR"(border-width="2px" border-opacity="40%")" + navy), at, px(2), navyColor, .4, "border-opacity");
    JudgeLine(shown(LR"(border-width="2px"><light border-color="#e8c547"/><dark border-color="#7a1f3d"/></element)"), at, px(2),
        session.scene.dark ? RGB(0x7A, 0x1F, 0x3D) : RGB(0xE8, 0xC5, 0x47), 1., "light and dark forms");
    JudgeBrokenLine(shown(LR"(border-width="2px" border-style="dashed")" + navy), at, "dashed");
    JudgeBrokenLine(shown(LR"(border-width="2px" border-style="dotted")" + navy), at, "dotted");
    for (const wchar_t* off : {LR"(border-width="0px")", LR"(border-style="none" border-width="2px")",
                               LR"(border-color="transparent" border-width="2px")", LR"(border-opacity="0" border-width="2px")"}) {
        const auto stroke = StrokeAt(shown(std::wstring(off) + (wcsstr(off, L"border-color") ? L"" : navy)), at.judged, at.middle);
        std::cout << "  off " << Regression::Narrow(off) << " width " << stroke.width << "\n";
        Check(stroke.width == 0, "a line turned off is drawn");
    }
}
inline std::wstring BranchTheme(const std::wstring& rows, const std::wstring& base, const std::wstring& hover = L"",
                                const std::wstring& selected = L"") {
    std::wstring elements = rows;
    const auto add = [&](const wchar_t* state, const std::wstring& attributes) {
        if (attributes.empty()) return;
        const bool children = attributes.find(L"</element") != std::wstring::npos;
        elements += std::wstring(L"<element name=\"DrawInlineTreeBranch") + state + L"\" " + attributes + (children ? L">" : L"/>");
    };
    add(L"", base); add(L":hover", hover); add(L":selected", selected);
    return ThemeDocument(elements);
}
}

// DrawInlineTreeBranch at rest, hovered and selected, on a private folder
// expanded in place with the Right key: the cursor moves onto its line, and a
// click selects one of its items. The line is found by diffing two colors;
// each value's width, color, opacity and pattern is judged along it.
static void TestThemeRenderTreeBranches(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"tree-branches-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Branch\\Item 1.txt", L"Branch\\Item 2.txt", L"Branch\\Item 3.txt", L"Branch\\Item 4.txt", L"Zed.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    scene.settings.push_back({L"Columns.expandableFolders", L"1"});
    const std::wstring rows = ListElements();
    const COLORREF viewColor = scene.Background();
    const double scale = dpi / 96.;
    const auto px = [&](double dips) { return std::max(1, int(std::lround(dips * scale))); };
    scene.theme = BranchTheme(rows, L"");
    Session session(fixture, scene);
    const RECT view = session.ViewArea();
    session.Select({L"Branch"});
    session.Key(VK_RIGHT, [&] { return session.View().total == 6; }, "the Right key did not expand the folder in place");
    session.AwaitIcons("the expanded items' icons did not arrive");
    session.Select({});
    // The line: where a red and a green line differ.
    session.SetTheme(BranchTheme(rows, LR"(border-width="3px" border-color="#ff0000")"));
    const auto red = session.Capture("line-red");
    session.SetTheme(BranchTheme(rows, LR"(border-width="3px" border-color="#00ff00")"));
    const auto green = session.Capture("line-green");
    const RECT line = Changed(red, green, view);
    std::cout << "line " << Text(line) << "\n";
    Check(Height(line) > 3 * Width(line) && Width(line) == px(3), "PRECONDITION: the expanded folder shows no branch line");
    const RECT judged{line.left - px(4), line.top, line.right + px(4), line.bottom};
    const int middle = (line.top + line.bottom) / 2;
    const POINT onLine{(line.left + line.right) / 2, middle};
    const VerticalLine at{judged, line.top + px(3), line.bottom - px(3), middle};
    const char* states[] = {"rest", "hover", "selected"};
    for (size_t state = 0; state < 3; ++state) {
        Regression::Scope scope(std::string("DrawInlineTreeBranch ") + states[state]);
        if (state == 1) session.Move(onLine, [&] { return session.View().inlineGuideHotDepth == 0; }, "the mod did not hover the line");
        if (state == 2) {
            // A click on an item inside the folder, then the cursor leaves the view.
            const POINT item{(view.left + view.right) / 2, middle};
            session.Press(item, [&] { return true; });
            session.Release(item, [&] { return session.View().selected > 0 && session.View().selected < 5; });
            session.Move({view.right - 2, view.bottom - 2}, [&] { return session.View().inlineGuideHotDepth < 0; }, "the line stayed hovered");
        }
        {
            // Built-in: one pixel of the header text color, 14% at rest and 80% hovered.
            session.SetTheme(BranchTheme(rows, L""));
            const auto frame = session.Capture((std::string(states[state]) + "-built-in").c_str());
            const auto stroke = StrokeAt(frame, judged, middle);
            std::cout << "  built-in width " << stroke.width << " " << Hex(stroke.core) << "\n";
            Check(stroke.width == px(1), "the built-in line is not one pixel");
            if (state == 1) {
                // Back to rest, through the same color at 14%.
                const auto ink = stroke.core;
                // The line's own color: the hovered pixel is it at 80% over the view.
                const auto unblend = [](int seen, int under) { return int(std::clamp(std::lround((seen - .2 * under) / .8), 0l, 255l)); };
                const COLORREF color = RGB(unblend(GetRValue(ink), GetRValue(viewColor)), unblend(GetGValue(ink), GetGValue(viewColor)),
                    unblend(GetBValue(ink), GetBValue(viewColor)));
                session.Move({view.right - 2, view.bottom - 2}, [&] { return session.View().inlineGuideHotDepth < 0; }, "the line stayed hovered");
                const auto rest = StrokeAt(session.Capture(), judged, middle);
                std::cout << "  built-in at rest " << Hex(rest.core) << " expected " << Hex(Blend(viewColor, color, .14)) << "\n";
                Check(Distance(rest.core, Blend(viewColor, color, .14)) <= 4., "the built-in hovered line is not its resting color at 80%");
                session.Move(onLine, [&] { return session.View().inlineGuideHotDepth == 0; }, "the mod did not hover the line");
            }
        }
        // Each state its own line; hover and selected inherit the base's width.
        session.SetTheme(BranchTheme(rows, LR"(border-width="3px" border-color="#e03030")", LR"(border-color="#3050e0")",
            LR"(border-width="2px" border-color="#2e8b57" border-opacity="50%")"));
        const COLORREF own[3] = {RGB(0xE0, 0x30, 0x30), RGB(0x30, 0x50, 0xE0), RGB(0x2E, 0x8B, 0x57)};
        JudgeLine(session.Capture(), at, state == 2 ? px(2) : px(3), own[state], state == 2 ? .5 : 1., "each state's own line");
        // Every value on this state's line (set on the base: every state inherits it).
        JudgeLineValues(session, at, [&](const std::wstring& attributes) { return BranchTheme(rows, attributes); });
    }
    std::cout << "PASS: DrawInlineTreeBranch draws each state's line and every value at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

// DrawMillerColumnDivider on a private folder in column view (List with
// Miller columns): a folder selected through the native view opens its column,
// and the divider at the first column's edge is found by diffing two colors.
// The built-in rule, then each border value, is judged along it.
static void TestThemeRenderMillerDivider(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"miller-divider-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alpha.txt", L"Gamma\\Inner\\Leaf.txt", L"Gamma\\Note.txt"};
    scene.mode = FVM_LIST;
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    scene.settings.push_back({L"Columns.millerColumns", L"1"});
    const std::wstring rows = ListElements();
    const double scale = dpi / 96.;
    const auto px = [&](double dips) { return std::max(1, int(std::lround(dips * scale))); };
    const auto themed = [&](const std::wstring& attributes) {
        if (attributes.empty()) return ThemeDocument(rows);
        const bool children = attributes.find(L"</element") != std::wstring::npos;
        return ThemeDocument(rows + L"<element name=\"DrawMillerColumnDivider\" " + attributes + (children ? L">" : L"/>"));
    };
    scene.theme = themed(L"");
    Session session(fixture, scene);
    Check(MillerLayout(session.View()), "PRECONDITION: List did not present Miller columns");
    session.Select({L"Gamma"});
    session.Await([&] { return session.View().miller.columns.size() == 2; }, "selecting a folder did not open its column");
    const RECT view = session.ViewArea();
    // The divider: the columns where a red and a green rule differ down most of the view.
    session.SetTheme(themed(LR"(border-width="3px" border-color="#ff0000")"));
    const auto red = session.Capture("divider-red");
    session.SetTheme(themed(LR"(border-width="3px" border-color="#00ff00")"));
    const auto green = session.Capture("divider-green");
    const RECT changed = Changed(red, green, view);
    std::cout << "changed " << Text(changed) << "\n";
    RECT line{LONG_MAX, changed.top, LONG_MIN, changed.bottom};
    for (int x = changed.left; x < changed.right; ++x) {
        int count = 0;
        for (int y = changed.top; y < changed.bottom; ++y) count += ColorAt(red, x, y) != ColorAt(green, x, y);
        if (count > Height(changed) / 2 && (line.right == LONG_MIN || x == line.right)) { line.left = std::min(line.left, LONG(x)); line.right = x + 1; }
    }
    std::cout << "divider " << Text(line) << "\n";
    Check(Width(line) == px(3) && Height(line) > Height(view) / 2, "PRECONDITION: the first column shows no divider");
    const int middle = (line.top + line.bottom) / 2;
    const VerticalLine at{{line.left - px(4), line.top, line.right + px(4), line.bottom}, line.top + px(3), line.bottom - px(3), middle};
    {
        // Built-in: one logical pixel of the navigation pane's edge color.
        Regression::Scope scope("DrawMillerColumnDivider built-in");
        session.SetTheme(themed(L""));
        JudgeLine(session.Capture("built-in"), at, px(1), dark ? RGB(0x2B, 0x2B, 0x2B) : RGB(0xF7, 0xF7, 0xF7), 1., "built-in divider");
    }
    Regression::Scope scope("DrawMillerColumnDivider values");
    JudgeLineValues(session, at, themed);
    std::cout << "PASS: DrawMillerColumnDivider draws its built-in rule and every value at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// RenderItemTip values: the drag rectangle's property set on a tooltip whose
// built-in corners are 4px and whose border is off unless given a width.
inline std::vector<MarqueeValue> TipValues(const Scene& scene) {
    std::vector<MarqueeValue> values;
    for (auto value : MarqueeValues(scene)) {
        const std::string name = value.name;
        if (name == "defaults" || name == "omitted properties") continue; // The built-in tooltip is judged on its own.
        // Within the text-free margins, where the corners are judged.
        if (name == "rounded corners") { value.attributes = LR"(background="#e03030" border-width="0" border-radius="6px")"; value.radius = 6.f; }
        values.push_back(value);
    }
    values.push_back({"omitted radius", LR"(background="#e03030" border-width="0")", RGB(0xE0, 0x30, 0x30), 1., std::nullopt, 0.f,
        std::nullopt, 1., false, 4.f});
    return values;
}
inline std::wstring TipTheme(const std::wstring& rows, const std::wstring& attributes, bool shadow = false) {
    if (attributes.empty()) return ThemeDocument(rows);
    const bool children = attributes.find(L"</element") != std::wstring::npos;
    std::wstring element = attributes;
    if (!shadow) element = children ? std::wstring(LR"(box-shadow="none" )") + attributes : attributes + LR"( box-shadow="none")";
    return ThemeDocument(rows + L"<element name=\"RenderItemTip\" " + element + (children ? L">" : L"/>"));
}
// The bounds of `color` in a frame (a body found by its fill, whatever its shadow).
inline RECT ColorArea(const Frame& frame, COLORREF color) {
    RECT r{LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN};
    for (int y = 0; y < int(frame.height); ++y) for (int x = 0; x < int(frame.width); ++x)
        if (Distance(ColorAt(frame, x, y), color) <= 6.) {
            r.left = std::min(r.left, LONG(x)); r.top = std::min(r.top, LONG(y));
            r.right = std::max(r.right, LONG(x + 1)); r.bottom = std::max(r.bottom, LONG(y + 1));
        }
    return r;
}
// The fully opaque area of a captured layered window: its body.
inline RECT OpaqueArea(const Frame& frame) {
    RECT r{LONG_MAX, LONG_MAX, LONG_MIN, LONG_MIN};
    for (int y = 0; y < int(frame.height); ++y) for (int x = 0; x < int(frame.width); ++x)
        if (Channel(frame.At(x, y), 24) == 255) {
            r.left = std::min(r.left, LONG(x)); r.top = std::min(r.top, LONG(y));
            r.right = std::max(r.right, LONG(x + 1)); r.bottom = std::max(r.bottom, LONG(y + 1));
        }
    return r;
}
}

// RenderItemTip on the tooltip a resting cursor shows over a file: the cursor
// moves onto the item and rests (Windows' hover message). The tooltip is its
// own layered window, captured with its alpha: where nothing is drawn it is
// transparent (premultiplied black), so every value is judged as composed over
// black, along the body's text-free left and right margins, with no shadow;
// shadows are judged on their own.
static void TestThemeRenderItemTip(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"item-tip-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alder.txt", L"Spruce.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    const std::wstring rows = ListElements();
    const double scale = dpi / 96.;
    const COLORREF none = RGB(0, 0, 0); // Transparent, premultiplied.
    scene.theme = TipTheme(rows, L"");
    Session session(fixture, scene);
    const auto located = session.LocateRows();
    const RECT& row = located[0];
    session.Hover({(row.left + row.right) / 2, (row.top + row.bottom) / 2}, L"Alder.txt");
    const auto& tip = session.View().itemTip;
    session.Rest([&] { return IsWindow(tip.hwnd) && IsWindowVisible(tip.hwnd) && tip.size.cx > 0; }, "the resting cursor showed no tooltip");
    const auto shot = [&](const std::wstring& theme, const char* name) {
        session.SetTheme(theme);
        Check(IsWindowVisible(tip.hwnd), "the tooltip closed on a theme change");
        auto frame = Capture(tip.hwnd);
        if (name) Dump(frame, Regression::Narrow(scene.name) + "-" + name);
        return frame;
    };
    // The body and its text-free margins, found against a square red body.
    const auto red = shot(TipTheme(rows, LR"(background="#ff0000" border-width="0" border-radius="0")"), "red");
    const RECT body = OpaqueArea(red);
    std::cout << "tooltip " << red.width << "x" << red.height << " body " << Text(body) << "\n";
    Check(Width(body) == int(red.width) && Height(body) == int(red.height), "box-shadow=\"none\" left a shadow margin");
    int margin = 0;
    for (int x = body.left; x < body.right && !margin; ++x)
        for (int y = body.top; y < body.bottom; ++y)
            if (Distance(ColorAt(red, x, y), RGB(255, 0, 0)) > 8.) { margin = x - body.left; break; }
    std::cout << "text-free margin " << margin << "\n";
    Check(margin >= 3, "PRECONDITION: the tooltip text reaches its edge");
    int top = 0, bottom = 0;
    for (int y = body.top; y < body.bottom && !top; ++y)
        for (int x = body.left; x < body.right; ++x) if (Distance(ColorAt(red, x, y), RGB(255, 0, 0)) > 8.) { top = y - body.top; break; }
    for (int y = body.bottom - 1; y >= body.top && !bottom; --y)
        for (int x = body.left; x < body.right; ++x) if (Distance(ColorAt(red, x, y), RGB(255, 0, 0)) > 8.) { bottom = body.bottom - 1 - y; break; }
    std::cout << "text-free top " << top << " bottom " << bottom << "\n";
    Check(top >= 3 && bottom >= 3, "PRECONDITION: the tooltip text reaches its top or bottom");
    // The text-free margins: left and right (the corners and short edges), top and bottom (the long edges).
    const RECT margins[] = {{body.left, body.top, body.left + margin - 1, body.bottom}, {body.right - margin + 1, body.top, body.right, body.bottom},
        {body.left, body.top, body.right, body.top + top - 1}, {body.left, body.bottom - bottom + 1, body.right, body.bottom}};
    {
        Regression::Scope scope("RenderItemTip built-in");
        const auto frame = shot(TipTheme(rows, L""), "built-in");
        const RECT inner = OpaqueArea(frame);
        std::cout << "  built-in " << frame.width << "x" << frame.height << " body " << Text(inner) << "\n";
        Check(Width(inner) < int(frame.width) && inner.bottom < LONG(frame.height), "the built-in tooltip has no shadow margin");
        Check(Channel(frame.At(inner.left, inner.top), 24) < 255, "the built-in tooltip corners are not rounded");
        Check(Channel(frame.At((inner.left + inner.right) / 2, inner.bottom + 1), 24) > 0, "the built-in tooltip casts no shadow");
        // Cast downward like a raised surface, not a centered glow, and faded out within its margin.
        const int x = (inner.left + inner.right) / 2;
        unsigned above = 0, below = 0;
        for (int y = 0; y < inner.top; ++y) above += Channel(frame.At(x, y), 24);
        for (int y = inner.bottom; y < int(frame.height); ++y) below += Channel(frame.At(x, y), 24);
        std::cout << "  shadow above " << above << " below " << below << "\n";
        Check(below > above, "the built-in tooltip shadow is centered like a glow");
        Check(Channel(frame.At(x, 0), 24) == 0 && Channel(frame.At(x, int(frame.height) - 1), 24) == 0, "the tooltip shadow reaches its window edge");
    }
    for (const auto& value : TipValues(scene)) {
        Regression::Scope scope(std::string("RenderItemTip ") + value.name);
        std::cout << value.name << "\n";
        const auto frame = shot(TipTheme(rows, value.attributes), value.name);
        Check(frame.width == red.width && frame.height == red.height, "a border or corner changed the tooltip's size");
        Look look{"tooltip"};
        look.fill = Blend(none, value.fill.value_or(scene.accent), value.fillAlpha);
        if (value.fillEnd) look.fillEnd = Blend(none, *value.fillEnd, value.fillAlpha);
        look.border = value.border <= 0.f ? 0 : std::max(1, int(std::lround(value.border * scale)));
        look.edge = Blend(look.fill, value.borderColor.value_or(scene.accent), value.borderAlpha);
        look.broken = value.broken;
        const double shorter = std::min(Width(body), Height(body)) / 2.;
        look.radius = value.half ? shorter : std::min(shorter, double(value.radius) * scale);
        // A gradient runs across the whole body; only its ends are in the margins.
        if (value.fillEnd) {
            const int y = (body.top + body.bottom) / 2;
            const COLORREF first = ColorAt(frame, body.left + look.border + 1, y), last = ColorAt(frame, body.right - look.border - 2, y);
            std::cout << "  gradient " << Hex(first) << ".." << Hex(last) << "\n";
            Check(Distance(first, look.fill) <= 12. && Distance(last, *look.fillEnd) <= 12., "the gradient does not run across the tooltip");
            continue;
        }
        if (value.half) {
            // A capsule's ends lie over the text: judged at 45 degrees, just outside and inside the trailing end's circle
            // (the text starts at the leading end, at the same padding whatever the corners).
            const double r = look.radius;
            unsigned wrong = 0;
            for (const int side : {1}) for (const double d : {r + 2., r - 3.}) {
                const double cx = side ? body.right - r : body.left + r, cy = body.top + r;
                const int x = int(cx + (side ? 1 : -1) * d * .7071), y = int(cy - d * .7071);
                const unsigned alpha = Channel(frame.At(x, y), 24);
                if (d > r ? alpha != 0 : alpha != 255) { ++wrong; std::cout << "  end " << side << " d=" << d << " r=" << r << " at " << x << "," << y << " alpha " << alpha << "\n"; }
            }
            std::cout << "  capsule ends wrong " << wrong << "\n";
            Check(wrong == 0, "the tooltip corners are not capped at half its height");
            continue;
        }
        // A dash can outlast a short margin edge: patterns are judged along the long top and bottom.
        for (size_t i = look.broken ? 2 : 0; i < std::size(margins); ++i) JudgeSurface(frame, body, look, none, margins[i]);
    }
    {
        // Shadows, each on its own: an offset hard edge below, and a spread ring around.
        Regression::Scope scope("RenderItemTip box-shadow");
        const auto below = shot(TipTheme(rows, LR"(background="#ff0000" border-width="0" border-radius="0" box-shadow="0px 6px 0px 0px #00ff00")", true),
            "shadow-offset");
        const RECT bodyBelow = ColorArea(below, RGB(255, 0, 0));
        const int drop = int(std::lround(6 * scale)), x = (bodyBelow.left + bodyBelow.right) / 2;
        unsigned green = 0;
        for (int y = bodyBelow.bottom; y < bodyBelow.bottom + drop + 2; ++y) green += Distance(ColorAt(below, x, y), RGB(0, 255, 0)) <= 8.;
        std::cout << "  offset shadow rows " << green << " (" << drop << ")\n";
        Check(int(green) == drop, "a hard 6px offset shadow is not 6px below the tooltip");
        Check(Channel(below.At(x, bodyBelow.top - 1), 24) == 0, "an offset shadow shows above the tooltip");
        const auto ring = shot(TipTheme(rows, LR"(background="#ff0000" border-width="0" border-radius="0" box-shadow="0px 0px 0px 3px #00ff00")", true),
            "shadow-spread");
        const RECT bodyRing = ColorArea(ring, RGB(255, 0, 0));
        const int spread = int(std::lround(3 * scale)), y = (bodyRing.top + bodyRing.bottom) / 2;
        unsigned sides = 0;
        for (int d = 1; d <= spread; ++d) {
            sides += Distance(ColorAt(ring, bodyRing.left - d, y), RGB(0, 255, 0)) <= 8.;
            sides += Distance(ColorAt(ring, bodyRing.right - 1 + d, y), RGB(0, 255, 0)) <= 8.;
        }
        std::cout << "  spread ring pixels " << sides << " (" << 2 * spread << ")\n";
        Check(int(sides) == 2 * spread, "a 3px spread shadow is not 3px around the tooltip");
    }
    std::cout << "PASS: RenderItemTip draws each property's value at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
inline std::wstring SwipeTheme(const std::wstring& rows, const std::wstring& attributes) {
    if (attributes.empty()) return ThemeDocument(rows);
    const bool children = attributes.find(L"</element") != std::wstring::npos;
    return ThemeDocument(rows + L"<element name=\"DrawSwipeIndicator\" " + attributes + (children ? L">" : L"/>"));
}
}

// DrawSwipeIndicator on the Back indicator of a two-finger swipe: private
// calibrated contacts enter the mod's touch recognizer at its native API
// boundary, move past the commit distance and hold there while each value is
// judged; they then return and lift, so nothing navigates. The indicator is
// found by diffing two fills. Its shape follows the animation, so values are
// judged inside it (fill and the chevron's automatic ink) and on its outline.
static void TestThemeRenderSwipeIndicator(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    using namespace TouchInputTest;
    Scene scene;
    scene.name = L"swipe-indicator-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alder.txt", L"Spruce.txt"};
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    scene.settings.push_back({L"Navigation.touchpadSwipeNavigation", L"1"});
    const std::wstring rows = ListElements();
    const COLORREF viewColor = scene.Background();
    const double scale = dpi / 96.;
    const std::wstring flat = LR"( border-width="0")";
    scene.theme = SwipeTheme(rows, L"");
    Device input; TouchFixture::Session contacts; FrameInputFixture::Session queue;
    Session session(fixture, scene);
    auto& state = session.View();
    const RECT view = session.ViewArea();
    const POINT origin = session.ToOverlay({view.left, view.top});
    const int height = Height(view);
    input.ResetTime(); input.primary += 10; // Pointer ids start above zero, as the digitizer numbers contacts.
    POINT first{origin.x + 40, origin.y + height / 3}, second{origin.x + 80, origin.y + height / 2};
    input.Next(); input.Send(state, {input.Packet(state, input.primary, first, down), input.Packet(state, input.primary + 1, second, down)});
    const int distance = int(SwipeCommitDistance(state) * 1.1f);
    first.x += distance; second.x += distance;
    input.Next(); input.Send(state, {input.Packet(state, input.primary, first, move), input.Packet(state, input.primary + 1, second, move)});
    Check(state.swipeFeedbackActive, "PRECONDITION: the two-finger swipe was not recognized");
    session.Await([&] { return state.swipeIndicator.direction != 0 && !state.swipeIndicator.moving; }, "the Back indicator did not settle");
    // The indicator: where two fills differ.
    session.SetTheme(SwipeTheme(rows, LR"(background="#ff00ff")" + flat));
    const auto magenta = session.Capture("magenta");
    session.SetTheme(SwipeTheme(rows, LR"(background="#00ff00")" + flat));
    const auto green = session.Capture("green");
    const RECT bubble = Changed(magenta, green, view);
    std::cout << "indicator " << Text(bubble) << "\n";
    Check(Width(bubble) > 8 && Height(bubble) > 8, "PRECONDITION: no swipe indicator is shown");
    const int inset = std::max(Width(bubble), Height(bubble)) / 4;
    const RECT inner = Inset(bubble, std::min(inset, Width(bubble) / 3), std::min(inset, Height(bubble) / 3));
    const int cy = (bubble.top + bubble.bottom) / 2, cx = (bubble.left + bubble.right) / 2;
    // Inside: the fill and its chevron in automatic black or white, nothing else.
    const auto judgeInside = [&](const Frame& frame, COLORREF fill, const char* what) {
        unsigned filled = 0, inked = 0, foreign = 0, pixels = 0; COLORREF worst = 0;
        const COLORREF ink = ReadableOn(fill);
        Shape(inner).ForEach([&](int x, int y) {
            const COLORREF p = ColorAt(frame, x, y); ++pixels;
            filled += Distance(p, fill) <= 4.; inked += Distance(p, fill) > .25 * Distance(fill, ink);
            if (BlendDistance(p, fill, ink) > 10.) { ++foreign; worst = p; }
        });
        std::cout << "  " << what << " fill " << Hex(fill) << " filled=" << filled << "/" << pixels << " ink=" << inked << " foreign=" << foreign
            << (foreign ? " worst=" + Hex(worst) : std::string()) << "\n";
        Check(foreign == 0 && filled > pixels / 4 && inked > 0, (std::string("the indicator is not its fill and chevron: ") + what).c_str());
    };
    // The outline at the middle of each side: `width` pixels' worth of `edge`, then the fill. The
    // indicator rests where its spring left it, between pixels, so the edge is judged by its coverage
    // summed across the band (each pixel read as its mix of edge over fill). The outermost pixel is
    // shared with the view behind and holds at most one pixel of it.
    const auto judgeOutline = [&](const Frame& frame, int width, COLORREF edge, COLORREF fill, const char* what) {
        const POINT sides[4][2] = {{{cx, bubble.top}, {0, 1}}, {{cx, bubble.bottom - 1}, {0, -1}},
                                   {{bubble.left, cy}, {1, 0}}, {{bubble.right - 1, cy}, {-1, 0}}};
        unsigned wrong = 0;
        for (const auto& [at, step] : sides) {
            double coverage = 0.;
            for (int d = 1; d < width + 3; ++d) {
                const COLORREF p = ColorAt(frame, at.x + step.x * d, at.y + step.y * d);
                if (!width) { wrong += Distance(p, fill) > 8.; continue; }
                wrong += BlendDistance(p, fill, edge) > 10.;
                coverage += std::clamp(1. - Distance(p, edge) / Distance(fill, edge), 0., 1.);
            }
            if (width && (coverage < width - 1.1 || coverage > width + .1)) ++wrong;
        }
        std::cout << "  " << what << " outline wrong " << wrong << "\n";
        Check(wrong == 0, (std::string("the indicator outline is not its width and color: ") + what).c_str());
    };
    {
        Regression::Scope scope("DrawSwipeIndicator built-in");
        session.SetTheme(SwipeTheme(rows, L""));
        const auto frame = session.Capture("built-in");
        const COLORREF fill = ColorAt(frame, inner.left, inner.top);
        std::cout << "  built-in fill " << Hex(fill) << " accent " << Hex(scene.accent) << "\n";
        Check(Distance(fill, scene.accent) <= 4., "the built-in indicator is not the accent");
        Check(ChangedOutside(green, frame, {Inset(bubble, -2, -2)}) == 0, "the built-in indicator changed pixels outside it");
    }
    const COLORREF red = RGB(0xE0, 0x30, 0x30), cream = RGB(0xF0, 0xE0, 0xA0), navy = RGB(0x10, 0x20, 0x80);
    const int two = std::max(1, int(std::lround(2 * scale)));
    struct Value { const char* name; std::wstring attributes; COLORREF fill; int border = 0; COLORREF edge = 0; };
    const Value values[] = {
        {"fill", LR"(background="#e03030")" + flat, red},
        {"background-color", LR"(background-color="#e03030")" + flat, red},
        {"translucent fill", LR"(background="#e0303080")" + flat, Blend(viewColor, red, 128. / 255.)},
        {"solid border", LR"(background="#f0e0a0" border-width="2px" border-color="#102080")", cream, two, navy},
        {"translucent border", LR"(background="#f0e0a0" border-width="2px" border-color="#10208080")", cream, two, Blend(cream, navy, 128. / 255.)},
        {"border-style none", LR"(background="#f0e0a0" border-width="2px" border-color="#102080" border-style="none")", cream},
        {"transparent border", LR"(background="#f0e0a0" border-width="2px" border-color="#10208000")", cream},
        {"light and dark forms", LR"(border-width="0"><light background="#e8c547"/><dark background="#7a1f3d"/></element)",
            dark ? RGB(0x7A, 0x1F, 0x3D) : RGB(0xE8, 0xC5, 0x47)},
    };
    for (const auto& value : values) {
        Regression::Scope scope(std::string("DrawSwipeIndicator ") + value.name);
        std::cout << value.name << "\n";
        session.SetTheme(SwipeTheme(rows, value.attributes));
        const auto frame = session.Capture(value.name);
        judgeInside(frame, value.fill, value.name);
        judgeOutline(frame, value.border, value.edge, value.fill, value.name);
        Check(ChangedOutside(green, frame, {Inset(bubble, -2, -2)}) == 0, "the indicator theme changed pixels outside it");
    }
    {
        Regression::Scope scope("DrawSwipeIndicator gradient and patterns");
        session.SetTheme(SwipeTheme(rows, LR"x(background="linear-gradient(to right, #e03030, #3050e0)")x" + flat));
        const auto gradient = session.Capture("gradient");
        const COLORREF a = ColorAt(gradient, inner.left, cy), b = ColorAt(gradient, inner.right - 1, cy);
        std::cout << "  gradient " << Hex(a) << ".." << Hex(b) << "\n";
        Check(Distance(a, red) < Distance(a, RGB(0x30, 0x50, 0xE0)) && Distance(b, RGB(0x30, 0x50, 0xE0)) < Distance(b, red),
            "the indicator gradient does not run left to right");
        for (const wchar_t* pattern : {L"dashed", L"dotted"}) {
            session.SetTheme(SwipeTheme(rows, LR"(background="#f0e0a0" border-width="2px" border-color="#102080" border-style=")" +
                std::wstring(pattern) + L"\"/>"));
            const auto frame = session.Capture();
            unsigned ink = 0, gaps = 0;
            for (int x = inner.left; x < inner.right; ++x) {
                const COLORREF p = ColorAt(frame, x, bubble.top + 1);
                (Distance(p, navy) < Distance(p, cream) ? ink : gaps) += 1;
            }
            std::cout << "  " << Regression::Narrow(pattern) << " ink " << ink << " gaps " << gaps << "\n";
            Check(ink > 0 && gaps > 0, "a dashed or dotted indicator outline is not broken");
        }
    }
    // Back to where the contacts started, then lifted: a cancelled swipe.
    first.x -= distance; second.x -= distance;
    input.Next(); input.Send(state, {input.Packet(state, input.primary, first, move), input.Packet(state, input.primary + 1, second, move)});
    input.Next(); input.Send(state, {input.Packet(state, input.primary, first, up), input.Packet(state, input.primary + 1, second, up)});
    session.Await([&] { return state.swipeIndicator.direction == 0; }, "the cancelled swipe left its indicator");
    std::cout << "PASS: DrawSwipeIndicator draws each property's value at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// The first ink cluster at or after `from` along a row's middle band: the
// span of pixels unlike `backdrop`, ended by a gap wider than `gap`.
inline std::pair<int, int> InkRun(const Frame& frame, const RECT& row, int from, COLORREF backdrop, int gap) {
    int first = -1, last = -1;
    for (int x = from; x < row.right; ++x) {
        bool ink = false;
        for (int y = row.top; y < row.bottom && !ink; ++y) ink = Distance(ColorAt(frame, x, y), backdrop) > 24.;
        if (ink) { if (first < 0) first = x; last = x; }
        else if (first >= 0 && x - last > gap) break;
    }
    return {first, last + 1};
}
// The pixel of `run` most unlike `backdrop`: a thick face's stroke cores carry the full text color.
inline COLORREF Strongest(const Frame& frame, const RECT& row, std::pair<int, int> run, COLORREF backdrop) {
    COLORREF best = backdrop; double most = 0.;
    for (int y = row.top; y < row.bottom; ++y) for (int x = run.first; x < run.second; ++x) {
        const COLORREF p = ColorAt(frame, x, y);
        if (Distance(p, backdrop) > most) { most = Distance(p, backdrop); best = p; }
    }
    return best;
}
// Where a name's ink ends, from the start of its text, in `family` at `size`, as DirectWrite lays it out.
inline float InkEnd(const wchar_t* family, float size, const std::wstring& name) {
    ComPtr<IDWriteTextFormat> format; ComPtr<IDWriteTextLayout> layout;
    Check(SUCCEEDED(g_writeFactory->CreateTextFormat(family, nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"", &format)) &&
        SUCCEEDED(g_writeFactory->CreateTextLayout(name.c_str(), UINT32(name.size()), format.Get(), 4000.f, 400.f, &layout)),
        "independent name layout");
    DWRITE_OVERHANG_METRICS ink{}; DWRITE_TEXT_METRICS metrics{};
    Check(SUCCEEDED(layout->GetMetrics(&metrics)) && SUCCEEDED(layout->GetOverhangMetrics(&ink)), "independent name metrics");
    return metrics.layoutWidth + ink.right; // Overhangs are measured from the layout box.
}
}

// The appearance options of the Windhawk settings page (not theme values),
// changed live as Windhawk delivers them, judged from the composed window
// against the option values themselves. A theme that styles other elements
// stays loaded throughout: options and themes coexist, and an option keeps
// governing what no theme element overrides.
static void TestThemeRenderAppearanceOptions(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"appearance-options-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alder.txt", L"Birch.txt", L"C WMW.txt", L"Fir.txt", L"Larch.txt", L"Maple.txt"};
    scene.dpi = dpi; scene.dark = dark;
    const int rowHeight = 40, opacity = 20, margin = 30, radius = 8;
    scene.settings = ListSettings();
    for (auto& [key, value] : scene.settings) if (key == L"Appearance.zebraStripes") value = L"true";
    scene.settings.insert(scene.settings.end(), {{L"Appearance.rowHeight", std::to_wstring(rowHeight)},
        {L"Appearance.zebraOpacity", std::to_wstring(opacity)}, {L"Appearance.showEmptyRows", L"false"},
        {L"Appearance.edgeMargin", std::to_wstring(margin)}, {L"Appearance.secondaryTextOpacity", L"45"},
        {L"Selection.selectionColor", L"#ff0000"}, {L"Selection.selectionOpacity", L"50"}, {L"Hover.hoverOpacity", L"40"}});
    // A theme that styles only the column header: nothing judged below is its.
    scene.theme = ThemeDocument(L"<element name=\"DrawColumnHeader\" text-color=\"#e03030\"/>");
    Session session(fixture, scene);
    const double scale = dpi / 96.;
    const COLORREF view = scene.Background(), text = scene.TextColor(), red = RGB(255, 0, 0);
    // Stripes draw at half the option: the reason is unknown, and the mod keeps it so
    // that existing users do not see stronger stripes.
    const COLORREF stripe = Blend(view, text, opacity / 200.);
    const RECT area = session.ViewArea();
    const auto rows = session.LocateRows();
    const int pitch = rows[1].top - rows[0].top;
    const auto middle = [](const RECT& r) { return (r.top + r.bottom) / 2; };
    // The whole slot a row occupies, edge to edge across the view.
    const auto slot = [&](size_t i) { return RECT{area.left, rows[0].top + int(i) * pitch - 1, area.right, rows[0].top + int(i + 1) * pitch - 3}; };
    {
        Regression::Scope scope("Appearance.rowHeight");
        std::cout << "row pitch " << pitch << " (" << MulDiv(rowHeight, dpi, 96) << ")\n";
        for (size_t i = 1; i < rows.size(); ++i)
            Check(std::abs(rows[i].top - rows[i - 1].top - MulDiv(rowHeight, dpi, 96)) <= 1, "rows are not the row height apart");
    }
    {
        Regression::Scope scope("Appearance.zebraOpacity");
        const auto frame = session.Capture("stripes");
        for (size_t i = 0; i < rows.size(); ++i) {
            const COLORREF band = Majority(frame, rows[i]), expected = (i & 1) ? stripe : view;
            std::cout << "  row " << i << " " << Hex(band) << " want " << Hex(expected) << "\n";
            Check(Distance(band, expected) <= 3., "a row is not striped by every other row at the stripe opacity");
        }
        // Square corners (radius 0): the stripe reaches the view's edges, margins included.
        Check(Distance(ColorAt(frame, area.left + 1, middle(rows[1])), stripe) <= 3., "a square stripe does not reach the view's edge");
        Check(Distance(Majority(frame, slot(rows.size() + 1)), view) <= 3., "stripes show below the last file");
    }
    {
        Regression::Scope scope("Appearance.showEmptyRows");
        session.SetSettings({{L"Appearance.showEmptyRows", L"true"}});
        const auto frame = session.Capture("empty-rows");
        const COLORREF even = Majority(frame, slot(rows.size())), odd = Majority(frame, slot(rows.size() + 1));
        std::cout << "  below " << Hex(even) << " " << Hex(odd) << "\n";
        Check(Distance(even, view) <= 3. && Distance(odd, stripe) <= 3., "the stripes do not continue below the last file");
        session.SetSettings({{L"Appearance.showEmptyRows", L"false"}});
    }
    for (const auto& [key, value] : std::initializer_list<std::pair<const wchar_t*, const wchar_t*>>{
             {L"Appearance.zebraStripes", L"false"}, {L"Appearance.zebraOpacity", L"0"}}) {
        Regression::Scope scope(Regression::Narrow(std::wstring(key) + L"=" + value));
        session.SetSettings({{key, value}});
        const auto frame = session.Capture();
        Check(Distance(Majority(frame, rows[1]), view) <= 3., "stripes show while they are off");
        session.SetSettings({{L"Appearance.zebraStripes", L"true"}, {L"Appearance.zebraOpacity", std::to_wstring(opacity)}});
    }
    // Rounded corners: stripes and highlights share one shape, inside the side margins.
    session.SetSettings({{L"Selection.selectionRadius", std::to_wstring(radius)}});
    const int inset = MulDiv(margin, dpi, 96), round = MulDiv(radius, dpi, 96);
    const auto judgeShape = [&](const Frame& frame, const RECT& row, COLORREF fill, const char* what) {
        Regression::Scope scope(what);
        const int y = middle(row), left = area.left + inset;
        // The fill's top edge in the straight part, then its corner.
        int top = row.top;
        while (top < y && Distance(ColorAt(frame, left + round + 2, top), fill) > 3.) ++top;
        const COLORREF outside = ColorAt(frame, left - 2, y), inside = ColorAt(frame, left + 1, y),
            corner = ColorAt(frame, left, top), straight = ColorAt(frame, left + round + 2, top);
        std::cout << "  " << what << " outside " << Hex(outside) << " inside " << Hex(inside) << " corner " << Hex(corner) << "\n";
        Check(Distance(outside, view) <= 3., "a rounded fill reaches into the side margin");
        Check(Distance(inside, fill) <= 3., "a rounded fill does not start at the side margin");
        Check(Distance(straight, fill) <= 3. && Distance(corner, fill) > 2. * 3., "a fill's corner is not rounded");
    };
    {
        const auto frame = session.Capture("rounded");
        Check(Distance(Majority(frame, rows[1]), stripe) <= 3., "a rounded stripe is not the stripe opacity");
        judgeShape(frame, rows[1], stripe, "Appearance.zebraStripes with Selection.selectionRadius and Appearance.edgeMargin");
    }
    {
        // A pill (-1): the corner is half the stripe's height, rounder than the 8px corner.
        Regression::Scope scope("Selection.selectionRadius=-1");
        session.SetSettings({{L"Selection.selectionRadius", L"-1"}});
        const auto frame = session.Capture("pill");
        const int x = area.left + inset, cx = (area.left + area.right) / 2;
        int top = rows[1].top;
        while (top < middle(rows[1]) && Distance(ColorAt(frame, cx, top), stripe) > 3.) ++top;
        const int height = 2 * (middle(rows[1]) - top);
        // Inside an 8px corner but outside a pill's: a quarter of the height in, one pixel down.
        const COLORREF probe = ColorAt(frame, x + height / 4, top + 1), side = ColorAt(frame, x + 1, middle(rows[1]));
        std::cout << "  pill height " << height << " probe " << Hex(probe) << " side " << Hex(side) << "\n";
        Check(Distance(probe, view) <= 6. && Distance(side, stripe) <= 6., "a pill-shaped stripe is not rounded by half its height");
        session.SetSettings({{L"Selection.selectionRadius", std::to_wstring(radius)}});
    }
    {
        // A selected row and a hovered row in the selection color at their own opacities.
        session.Select({scene.files[0]});
        session.Hover({(rows[4].left + rows[4].right) / 2, middle(rows[4])}, scene.files[4]);
        const auto frame = session.Capture("highlights");
        const COLORREF selected = Majority(frame, rows[0]), hovered = Majority(frame, rows[4]);
        std::cout << "  selected " << Hex(selected) << " hovered " << Hex(hovered) << "\n";
        {
            Regression::Scope scope("Selection.selectionColor and Selection.selectionOpacity");
            Check(Distance(selected, Blend(view, red, .5)) <= 3., "the selected row is not the selection color at its opacity");
        }
        {
            Regression::Scope scope("Hover.hoverOpacity");
            Check(Distance(hovered, Blend(view, red, .4)) <= 3., "the hovered row is not the selection color at the hover opacity");
        }
        judgeShape(frame, rows[0], selected, "Selection.selectionRadius on the selection");
        session.Select({});
        session.Move({area.right - 2, area.bottom - 2}, [&] { return session.View().hovered < 0; }, "the hover stayed");
    }
    {
        // The name in the chosen face, measured against DirectWrite's own layout of it;
        // the Date column at the secondary opacity, the name at full ink.
        const RECT& row = rows[2];
        const int gap = MulDiv(24, dpi, 96);
        // Two names' ink ends differ by what DirectWrite gives the chosen face at the
        // list text size (44% of the row height, in whole pixels); the icon and the text's start cancel.
        const float size = float(MulDiv(MulDiv(rowHeight, dpi, 96), 44, 100));
        const auto judgeFace = [&](const wchar_t* family) {
            const auto frame = session.Capture(Regression::Narrow(family).c_str());
            const auto end = [&](size_t i) { return InkRun(frame, rows[i], area.left + inset, view, gap).second; };
            const double measured = end(2) - end(0);
            const double expected = InkEnd(family, size, scene.files[2]) - InkEnd(family, size, scene.files[0]);
            std::cout << "  " << Regression::Narrow(family) << " name ends differ by " << measured << " want " << expected << "\n";
            return std::abs(measured - expected) <= 1.5;
        };
        {
            Regression::Scope scope("Appearance.fontFamily");
            Check(judgeFace(L"Impact"), "the names are not drawn in the chosen font family at the list text size");
            session.SetSettings({{L"Appearance.fontFamily", L"Arial"}});
            Check(judgeFace(L"Arial"), "the names are not drawn in the chosen font family at the list text size");
        }        session.SetSettings({{L"Appearance.fontFamily", L"Impact"}});
        Regression::Scope scope("Appearance.secondaryTextOpacity");
        // The same glyphs judged against themselves: at 100% the Date column is the
        // name's own ink; at 45% it is that ink at 45% over the row.
        const auto inks = [&](const char* name) {
            const auto frame = session.Capture(name);
            const auto nameRun = InkRun(frame, row, area.left + inset, view, gap);
            const auto dateRun = InkRun(frame, row, nameRun.second + gap, view, gap);
            Check(dateRun.first > nameRun.second, "PRECONDITION: no Date column beside the name");
            // The run starts at the file icon: the name's ink is judged on its letters, at the run's end.
            const std::pair letters{nameRun.second - (nameRun.second - nameRun.first) / 3, nameRun.second};
            return std::pair{Strongest(frame, row, letters, view), Strongest(frame, row, dateRun, view)};
        };
        session.SetSettings({{L"Appearance.secondaryTextOpacity", L"100"}});
        const auto [nameInk, fullDate] = inks("secondary-100");
        session.SetSettings({{L"Appearance.secondaryTextOpacity", L"45"}});
        const auto [nameAgain, dateInk] = inks("secondary-45");
        std::cout << "  name ink " << Hex(nameInk) << " date at 100% " << Hex(fullDate) << " at 45% " << Hex(dateInk)
                  << " want " << Hex(Blend(view, fullDate, .45)) << "\n";
        Check(Distance(fullDate, nameInk) <= 6. && Distance(nameAgain, nameInk) <= 6., "the Date column at 100% is not the name's text color");
        Check(Distance(dateInk, Blend(view, fullDate, .45)) <= 6., "the Date column is not at the secondary text opacity");
    }
    std::cout << "PASS: appearance options draw their values at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

namespace ThemeRenderScenes {
// Ink pixels (unlike `backdrop`) in the upper half of a row over `run`: capitals have them, underscores do not.
inline unsigned UpperInk(const Frame& frame, const RECT& row, std::pair<int, int> run, COLORREF backdrop) {
    unsigned ink = 0;
    for (int y = row.top; y < (row.top + row.bottom) / 2; ++y) for (int x = run.first; x < run.second; ++x)
        ink += Distance(ColorAt(frame, x, y), backdrop) > 24.;
    return ink;
}
}

// The text options of the settings page, on their own rows in Details: dotfiles
// dimmed, list thumbnails, the middle ellipsis and text antialiasing. Changed live
// beside a theme that styles only the column header, as in the scene above.
static void TestThemeRenderAppearanceText(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"appearance-text-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    // Name order: the dotfile, a plain name, the image, then a name too long for its column:
    // capitals first and underscores at the end, so which end shows is plain from its ink.
    const std::wstring longName = L"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW ________________________";
    scene.files = {L".dotfile.txt", L"Alder.txt", L"Photo.png", longName};
    const COLORREF art = RGB(0xE0, 0x30, 0x30);
    scene.images = {{L"Photo.png", 64, 64, art}}; // Written over its listed file.
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings();
    scene.settings.insert(scene.settings.end(), {{L"Appearance.rowHeight", L"40"}, {L"Appearance.dimDotFiles", L"true"},
        {L"Appearance.middleEllipsis", L"alwaysOff"}, {L"Appearance.textAntialiasing", L"system"}});
    scene.theme = ThemeDocument(L"<element name=\"DrawColumnHeader\" text-color=\"#e03030\"/>");
    Session session(fixture, scene);
    const COLORREF view = scene.Background(), text = scene.TextColor();
    const RECT area = session.ViewArea();
    const auto rows = session.LocateRows();
    const int gap = MulDiv(24, dpi, 96), start = area.left + MulDiv(10, dpi, 96);
    // A name's letters: the end third of its ink run (the run starts at the file icon).
    const auto letters = [&](const Frame& frame, size_t row) {
        const auto run = InkRun(frame, rows[row], start, view, gap);
        return std::pair{run.second - (run.second - run.first) / 3, run.second};
    };
    {
        Regression::Scope scope("Appearance.dimDotFiles");
        const auto on = session.Capture("dotfiles-dimmed");
        const COLORREF dot = Strongest(on, rows[0], letters(on, 0), view), plain = Strongest(on, rows[1], letters(on, 1), view);
        session.SetSettings({{L"Appearance.dimDotFiles", L"false"}});
        const auto off = session.Capture("dotfiles-plain");
        const COLORREF shown = Strongest(off, rows[0], letters(off, 0), view);
        std::cout << "  dotfile " << Hex(dot) << " plain " << Hex(plain) << " undimmed " << Hex(shown) << "\n";
        Check(Distance(plain, text) <= 6., "PRECONDITION: a plain name is not the text color");
        Check(Distance(dot, view) < .8 * Distance(text, view), "a dotfile's name is not dimmed");
        Check(Distance(shown, text) <= 6., "a dotfile's name stays dimmed with the option off");
    }
    {
        Regression::Scope scope("Appearance.listThumbnails");
        const RECT icon{area.left, rows[2].top, (rows[2].left + rows[2].right) / 3, rows[2].bottom};
        const auto count = [&](const Frame& frame) { return Near(frame, icon, art, 30.); };
        const unsigned off = count(session.Capture("thumbnails-off"));
        session.SetSettings({{L"Appearance.listThumbnails", L"true"}});
        // The thumbnail is asked for when the next frame draws: wait for the mod's own
        // icon record of the image to hold one.
        session.Await([&] {
            auto& state = session.View();
            const int index = session.Index(L"Photo.png");
            std::wstring lookup; bool attributes = false;
            const auto* record = FindIconRecord(state, IconKey(MakeIconKeyContext(state), state.entries[size_t(index)], lookup, attributes));
            return record && record->pixels.Ready() && record->pixels.thumbnailWidth > 0;
        }, "the image's thumbnail did not arrive");
        const unsigned on = count(session.Capture("thumbnails-on"));
        std::cout << "  image color pixels off " << off << " on " << on << "\n";
        Check(off == 0, "an image shows its thumbnail in a list while list thumbnails are off");
        Check(on > unsigned(MulDiv(8, dpi, 96) * MulDiv(8, dpi, 96)), "an image does not show its thumbnail in a list");
    }
    {
        Regression::Scope scope("Appearance.middleEllipsis");
        // The last quarter of the shown name: capitals when its end is cut, underscores when its end shows.
        const auto density = [&](const char* name) {
            const auto frame = session.Capture(name);
            const auto run = InkRun(frame, rows[3], start, view, gap);
            return UpperInk(frame, rows[3], {run.second - (run.second - run.first) / 4, run.second}, view);
        };
        const unsigned end = density("ellipsis-end");
        session.SetSettings({{L"Appearance.middleEllipsis", L"gridOnly"}});
        const unsigned grid = density("ellipsis-grid-only");
        session.SetSettings({{L"Appearance.middleEllipsis", L"alwaysOn"}});
        const unsigned middle = density("ellipsis-middle");
        std::cout << "  upper ink at the end: end-trimmed " << end << " grid only " << grid << " middle " << middle << "\n";
        Check(end > 20 && grid == end, "\"Only in grid view\" shortens a Details name in its middle");
        Check(middle * 10 < end, "\"Always on\" does not show a Details name's end");
    }
    {
        // Ink judged on the plain name's letters: aliased text has no partly covered
        // pixels; smooth grayscale has them, all neutral (no colored subpixels).
        const auto judge = [&](const wchar_t* mode, const char* name) {
            session.SetSettings({{L"Appearance.textAntialiasing", mode}});
            const auto frame = session.Capture(name);
            const auto run = letters(frame, 1);
            unsigned partial = 0, colored = 0;
            for (int y = rows[1].top; y < rows[1].bottom; ++y) for (int x = run.first; x < run.second; ++x) {
                const COLORREF p = ColorAt(frame, x, y);
                partial += Distance(p, view) > 8. && Distance(p, text) > 8.;
                const int r = GetRValue(p), g = GetGValue(p), b = GetBValue(p);
                colored += std::max({r, g, b}) - std::min({r, g, b}) > 4;
            }
            std::cout << "  " << name << " partial " << partial << " colored " << colored << "\n";
            return std::pair{partial, colored};
        };
        {
            Regression::Scope scope("Appearance.textAntialiasing=aliased");
            Check(judge(L"aliased", "aliased").first == 0, "aliased text has partly covered pixels");
        }
        {
            Regression::Scope scope("Appearance.textAntialiasing=smooth");
            const auto [partial, colored] = judge(L"smooth", "smooth");
            Check(partial > 0 && colored == 0, "smooth text is not grayscale antialiased");
        }
    }
    std::cout << "PASS: text appearance options draw their values at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}

// Grid view's own corner rounding on a selected item, apart from the list's.
static void TestThemeRenderAppearanceGrid(const std::wstring& fixture, UINT dpi, bool dark) {
    using namespace ThemeRender;
    using namespace ThemeRenderScenes;
    Scene scene;
    scene.name = L"appearance-grid-" + std::to_wstring(dpi) + (dark ? L"-dark" : L"-light");
    scene.files = {L"Alder.txt", L"Birch.txt"};
    scene.mode = FVM_ICON; scene.iconSize = 48;
    scene.dpi = dpi; scene.dark = dark;
    scene.settings = ListSettings(); // List corners square: the grid's own option governs.
    scene.settings.insert(scene.settings.end(), {{L"Selection.selectionColor", L"#ff0000"}, {L"Selection.gridSelectionRadius", L"0"},
        {L"Selection.filenameOnlySelection", L"alwaysOff"}});
    scene.theme = ThemeDocument(L"<element name=\"DrawColumnHeader\" text-color=\"#e03030\"/>");
    Session session(fixture, scene);
    const COLORREF view = scene.Background(), fill = Blend(view, RGB(255, 0, 0), .6);
    const RECT area = session.ViewArea();
    const auto plain = session.Capture("unselected");
    session.Select({scene.files[0]});
    // The selection's box, from the first selected frame (later settings changes repaint the whole view).
    std::optional<RECT> selection;
    const auto judge = [&](const wchar_t* radius, const char* name) {
        session.SetSettings({{L"Selection.gridSelectionRadius", radius}});
        const auto frame = session.Capture(name);
        if (!selection) selection = Changed(plain, frame, area);
        const RECT box = *selection;
        const int w = Width(box), h = Height(box);
        Check(w > 10 && h > 10, "PRECONDITION: no grid selection is shown");
        // The fill's left edge at mid-height, clear of the icon drawn over it.
        const COLORREF corner = ColorAt(frame, box.left, box.top), edge = ColorAt(frame, box.left + 1, box.top + h / 2);
        std::cout << "  " << name << " " << Text(box) << " corner " << Hex(corner) << " edge " << Hex(edge) << "\n";
        Check(Distance(edge, fill) <= 6., "the grid selection is not the selection color at its opacity");
        return std::tuple{frame, box, corner};
    };
    const int round = MulDiv(6, dpi, 96);
    {
        Regression::Scope scope("Selection.gridSelectionRadius=0");
        const auto [frame, box, corner] = judge(L"0", "square");
        Check(Distance(corner, fill) <= 6., "a 0 grid rounding does not draw square corners");
    }
    {
        Regression::Scope scope("Selection.gridSelectionRadius=6");
        const auto [frame, box, corner] = judge(L"6", "rounded");
        Check(Distance(corner, fill) > 12. && Distance(ColorAt(frame, box.left + round + 1, box.top + 1), fill) <= 6.,
            "a 6px grid rounding does not round only the corners");
    }
    {
        Regression::Scope scope("Selection.gridSelectionRadius=-1");
        const auto [frame, box, corner] = judge(L"-1", "pill");
        // Past a 6px corner yet inside a pill's (half the shorter side).
        const int probe = std::min(Width(box), Height(box)) / 5;
        Check(probe > round / 2 + 1, "PRECONDITION: the grid selection is too small to tell a pill");
        Check(Distance(ColorAt(frame, box.left + probe, box.top), fill) > 12., "a -1 grid rounding is not a pill");
    }
    std::cout << "PASS: grid corner rounding at " << dpi << " DPI (" << (dark ? "dark" : "light") << ")\n";
}
