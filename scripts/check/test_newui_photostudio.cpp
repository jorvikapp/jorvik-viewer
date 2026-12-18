// #703 Tests for the new interface's Photo Studio rules (indra/newview/ssnewuiphotostudiorules.h; decision 31, boards 37 to
// 37c), over the real catalog (slphotostudiocatalog.h): the tabs, the groups each tab shows and their titles, the switch in a
// group's header, the rows of a group (no reset buttons, no sub-headings, a dropdown's caption as its label), the units
// (EV, K, f-number, mm, percent, a caption's own unit), when a value counts as changed, what is absent and what is greyed
// with a reason, folds and pins, the grading switches without a master switch, a group's Reset keys, the look's caption.
#include "ssnewuiphotostudiorules.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter" // (slphotostudiopage.h's default plot())
#include "ssnewuiphotowheel.h"
#pragma GCC diagnostic pop

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}

using namespace ssphoto;

int section(const char* name) { return sectionIndex(name); }
int widget(const char* name)
{
    for (int i = 0; i < slpscat::kWidgetCount; ++i)
        if (slpscat::kWidgets[i].name && std::string(slpscat::kWidgets[i].name) == name)
            return i;
    return -1;
}
std::vector<std::string> titles(const std::string& page)
{
    std::vector<std::string> out;
    for (int s : groupsOf(page))
        out.push_back(groupTitle(s));
    return out;
}
std::vector<std::string> labels(int s)
{
    std::vector<std::string> out;
    for (const Line& l : linesOf(s))
        out.push_back(l.label);
    return out;
}
bool has(const std::vector<std::string>& v, const std::string& x)
{
    for (const std::string& s : v)
        if (s == x)
            return true;
    return false;
}
bool near(double a, double b, double eps = 1e-3) { return std::fabs(a - b) <= eps; }

// A context: HDR on, AgX chosen, the named boolean settings on.
Context context(bool hdr, int mapper, std::set<std::string> on)
{
    Context c;
    c.hdr        = hdr;
    c.tonemapper = mapper;
    c.on         = [on, hdr](const char* control) { return std::string(control) == "RenderHDREnabled" ? hdr : on.count(control) != 0; };
    return c;
}
} // namespace

int main()
{
    // The tabs: Look, Lens, Scene, Sky, Camera, Effects (Scopes is not a tab).
    {
        std::vector<std::string> t;
        for (const Tab& tab : kTabs)
            t.push_back(tab.label);
        expect(t == std::vector<std::string>({ "Look", "Lens", "Sky", "Scene", "Camera", "Effects" }), "the six tabs, in order (board 37e)");
        expect(std::string(kTabs[2].page) == "sky" && std::string(kTabs[3].page) == "scene" && std::string(kTabs[4].page) == "cam" && std::string(kTabs[5].page) == "effects", "Camera is the cam page");
    }

    // The groups: one per base section, the Advanced ones folded into it, Color Grading's own section not one (Compare and
    // the groups' switches stand for it).
    {
        const std::vector<std::string> look = titles("look");
        expect(look == std::vector<std::string>({ "Exposure and tone", "White balance and tone", "Lift, gamma and gain", "Split toning", "LUT", "Tone curve" }),
               "Look's groups, the board's names");
        expect(advancedOf(section("sec_tone")) == section("sec_tone_adv"), "Exposure and tone's More settings is its Advanced section");
        expect(advancedOf(section("sec_basic")) == -1, "a section without an Advanced one has no More settings");
        const std::vector<std::string> lens = titles("lens");
        for (const char* t : { "Depth of field", "Bokeh", "Bloom", "Glow", "Cross filter", "Lens flare", "Chromatic aberration", "Film grain", "Vignette" })
            expect(has(lens, t), std::string("Lens has ") + t);
        for (const std::string& t : lens)
            expect(t.find("Advanced") == std::string::npos, "no Advanced group of its own: " + t);
        expect(has(titles("scene"), "Shadows and AO") && has(titles("cam"), "3D mouse") && has(titles("cam"), "Camera behavior"),
               "titles in sentence case, & as and, initialisms kept");
        expect(groupsOf("effects").empty() && groupsOf("nosuch").empty(), "the Effects tab and an unknown page have no catalog groups");
        expect(sentenceCase("Anti-Aliasing") == "Anti-aliasing" && sentenceCase("Preview & Accessibility") == "Preview and accessibility",
               "sentence case through hyphens");
    }

    // A group's switch: the section's apply or enable setting, at the right of its header.
    {
        const auto sw = [](const char* s) { const int w = switchOf(section(s)); return w < 0 ? std::string() : std::string(slpscat::kWidgets[w].name); };
        expect(sw("sec_dof") == "dof_enable" && sw("sec_glow") == "glow_enable" && sw("sec_basic") == "section_basic", "enable and apply switches");
        expect(sw("sec_reflect") == "reflect_ssr" && sw("sec_mirrors") == "reflect_mirrors" && sw("sec_pfog") == "pfog_on" &&
                   sw("sec_camjoy") == "cam_joystick_enabled",
               "a section's own on switch");
        expect(sw("sec_tone").empty() && sw("sec_cambehave").empty() && sw("sec_skyfx").empty(), "no switch: a first setting is not the section's");
        expect(gradingBit(widget("section_split")) == std::string("split") && gradingBit(widget("dof_enable")).empty(), "grading switches name their part");
    }

    // A group's rows: the controls, their captions; no reset buttons, no Reset All, no sub-headings, not the header's switch.
    {
        expect(labels(section("sec_tone")) == std::vector<std::string>({ "Exposure", "Tone mapping", "Strength" }), "Exposure and tone's rows");
        const std::vector<Line> tone = linesOf(section("sec_tone"));
        expect(tone.size() == 3 && tone[0].kind == Kind::Slider && tone[1].kind == Kind::Choice && tone[2].kind == Kind::Slider, "a slider, a dropdown, a slider");
        expect(labels(section("sec_dof")) == std::vector<std::string>({ "Aperture", "Focal length", "Lock focus", "Focus follows the pointer" }),
               "Depth of field in the camera's words, its switch in the header");
        const std::vector<std::string> basic = labels(section("sec_basic"));
        expect(!basic.empty() && basic[0] == "Temperature" && has(basic, "Pick a neutral spot") && !has(basic, "White Balance") && !has(basic, "Tone"),
               "White balance and tone: no sub-headings");
        for (const Line& l : linesOf(section("sec_basic")))
            if (l.label == "Pick a neutral spot")
                expect(l.kind == Kind::Button, "the picker is a button");
        const std::vector<Line> prim = linesOf(section("sec_primaries"));
        expect(prim.size() == 1 && prim[0].kind == Kind::Wheels && prim[0].widgets.size() == 3, "the three wheels are one row");
        const std::vector<Line> day = linesOf(section("sec_daycycle"));
        bool presets = false;
        for (const Line& l : day)
            presets = presets || (l.kind == Kind::Button && l.widgets.size() == 4);
        expect(presets, "the day presets are one row of four buttons");
        for (int s = 0; s < slpscat::kSectionCount; ++s)
            for (const Line& l : linesOf(s))
                for (int w : l.widgets)
                {
                    const std::string n = slpscat::kWidgets[w].name ? slpscat::kWidgets[w].name : "";
                    expect(n.size() < 4 || n.compare(n.size() - 4, 4, "_rst") != 0, "no reset button as a row: " + n);
                    expect(!slpscat::kWidgets[w].func || std::string(slpscat::kWidgets[w].func) != "PhotoStudio.ResetSection", "no Reset All as a row: " + n);
                    expect(w != switchOf(s), "the switch is the header's: " + n);
                }
    }

    // Units: exposure in EV, temperature in K, aperture as f/2.8, focal length in mm, a mix as a percent, a caption's own unit.
    {
        const Format ev = formatOf(widget("tone_exposure"));
        expect(ev.unit == Unit::EV, "Exposure is in EV");
        expect(showValue(ev, std::pow(2.0, 0.3), 2) == "+0.3 EV" && showValue(ev, 1.0, 2) == "0.0 EV" && showValue(ev, 0.5, 2) == "-1.0 EV", "EV words");
        expect(near(toPos(ev, 1.0, 0.5, 4.0), 1.0 / 3.0), "the EV slider is even in stops");
        expect(near(fromPos(ev, 1.0 / 3.0, 0.5, 4.0, 0.05), 1.0, 0.03), "a place on the EV slider is a multiplier");
        double v = 0;
        expect(parseValue(ev, "+0.3 EV", v) && near(v, std::pow(2.0, 0.3)), "a typed EV");
        expect(!parseValue(ev, "bright", v), "words are not a value");
        const Format f = formatOf(widget("dof_fnumber"));
        expect(f.unit == Unit::FNumber && showValue(f, 2.8, 1) == "f/2.8" && showValue(f, 16.0, 1) == "f/16", "aperture as f/");
        expect(parseValue(f, "f/4", v) && near(v, 4.0) && parseValue(f, "5.6", v) && near(v, 5.6), "a typed aperture");
        const Format mm = formatOf(widget("dof_focal_length"));
        expect(mm.unit == Unit::Mm && showValue(mm, 50.0, 0) == "50 mm", "focal length in mm");
        const Format k = formatOf(widget("basic_temp"));
        expect(k.unit == Unit::Kelvin && showValue(k, 6500.0, 0) == "6500 K", "temperature in K");
        const Format pc = formatOf(widget("tone_mix"));
        expect(pc.unit == Unit::Percent && showValue(pc, 1.0, 2) == "100%", "the tone mapper's strength in percent");
        expect(parseValue(pc, "80%", v) && near(v, 0.8) && parseValue(pc, "80", v) && near(v, 0.8), "a typed percent");
        const Format s = formatOf(widget("cam_zoom_time"));
        expect(s.unit == Unit::Suffix && s.suffix == "s" && showValue(s, 0.5, 2) == "0.50 s", "a caption's unit after the value");
        expect(lineLabel(widget("cam_zoom_time")) == "Zoom time", "the unit leaves the caption");
        const Format none = formatOf(widget("tone_aces_white"));
        expect(none.unit == Unit::None && showValue(none, 11.2, 1) == "11.2", "a plain number");
        expect(near(toPos(none, 8.5, 1.0, 16.0), 0.5) && near(fromPos(none, 0.5, 1.0, 16.0, 0.1), 8.5), "a plain slider is even");
        const Ends ends = endsOf(widget("basic_temp"));
        expect(std::string(ends.low) == "Warmer" && std::string(ends.high) == "Cooler", "Temperature's ends are named");
    }

    // A value counts as changed past its shown precision.
    expect(!differs(1.0, 1.004, 2) && differs(1.0, 1.01, 2) && !differs(5.0, 5.0, 0) && differs(5.0, 6.0, 0), "changed at the shown precision");

    // What cannot apply is absent; what the person can fix elsewhere is greyed with the reason.
    {
        std::string why;
        expect(shown(widget("tone_aces_white"), context(true, 2, {}), why) == Shown::Yes, "ACES white point with ACES Boosted");
        expect(shown(widget("tone_aces_white"), context(true, 6, {}), why) == Shown::Absent, "ACES white point absent under AgX");
        expect(shown(widget("tone_agx_contrast"), context(false, 6, {}), why) == Shown::Absent, "a mapper's own settings absent without HDR");
        expect(shown(widget("tone_autoexp_coeff"), context(true, 6, {}), why) == Shown::Absent, "auto exposure's settings absent while it is off");
        expect(shown(widget("tone_autoexp_coeff"), context(true, 6, { "RenderDynamicExposureEnabled" }), why) == Shown::Yes, "... and there while on");
        why.clear();
        expect(shown(widget("tone_exposure"), context(false, 6, {}), why) == Shown::Disabled && !why.empty(), "Exposure greyed without HDR, with why");
        expect(shown(widget("tone_exposure"), context(true, 6, {}), why) == Shown::Yes, "Exposure with HDR");
    }

    // Folds and pins: opening a group folds the others but the pinned ones; pins persist as one line.
    {
        std::set<std::string> open, pinned;
        toggleGroup(open, pinned, "a");
        expect(open == std::set<std::string>({ "a" }), "open one");
        toggleGroup(open, pinned, "b");
        expect(open == std::set<std::string>({ "b" }), "opening another folds the first");
        togglePin(open, pinned, "a");
        expect(pinned == std::set<std::string>({ "a" }) && open.count("a"), "pinning opens it");
        toggleGroup(open, pinned, "c");
        expect(open == std::set<std::string>({ "a", "c" }), "the pinned one stays open");
        toggleGroup(open, pinned, "c");
        expect(open == std::set<std::string>({ "a" }), "a group's head folds it");
        togglePin(open, pinned, "a");
        expect(pinned.empty() && open.count("a"), "unpinning leaves it open");
        expect(decodePins(encodePins({ "sec_tone", "sec_dof" })) == std::set<std::string>({ "sec_dof", "sec_tone" }) && decodePins("").empty(), "pins round trip");
        expect(firstOpen("lens", {}) == std::set<std::string>({ "sec_dof" }), "a tab opens on its catalog's first open section");
        expect(firstOpen("lens", { "sec_bokeh", "sec_tone" }) == std::set<std::string>({ "sec_bokeh", "sec_tone" }), "... or on its pins");
    }

    // Grading has no master switch: RenderColorGrade is on while any grading group is.
    {
        const unsigned basic = 1, split = 4, all = 31;
        Grade g = switchGrading({ false, 0 }, basic, true, all);
        expect(g.colorGrade && g.mask == (all & ~basic), "the first group on turns grading on, the others stay off");
        expect(gradingOn(g, basic) && !gradingOn(g, split), "only that group shows on");
        g = switchGrading(g, basic, false, all);
        expect(!g.colorGrade, "the last group off turns grading off");
        g = switchGrading({ true, 0 }, split, false, all);
        expect(g.colorGrade && g.mask == split && !gradingOn(g, split) && gradingOn(g, basic), "one group off, grading stays on");
        expect(!gradingOn({ false, 0 }, basic), "grading off: every group off");
    }

    // A group's Reset covers its More settings too; the look's caption.
    {
        const std::vector<std::string> keys = keysOf(section("sec_tone"));
        expect(has(keys, "RenderExposure") && has(keys, "RenderTonemapACESWhite"), "Reset covers the base and the Advanced section");
        expect(changedCaption(0).empty() && changedCaption(1) == "1 changed" && changedCaption(6) == "6 changed", "N changed");
    }

    // The color wheels: Shadows, Midtones and Highlights (Lift, gamma and gain's old names go to the tooltip), the tint in words.
    {
        expect(wheelName(widget("wheel_lift")) == "Shadows" && wheelName(widget("wheel_gamma")) == "Midtones" && wheelName(widget("wheel_gain")) == "Highlights",
               "Lift, gamma and gain are Shadows, Midtones and Highlights");
        expect(wheelOldName(widget("wheel_lift")) == "Lift" && wheelOldName(widget("wheel_gain")) == "Gain" && wheelOldName(widget("wheel_split_shadow")).empty(),
               "the old name is the tooltip's, Split toning's wheels keep theirs");
        expect(wheelName(widget("wheel_split_highlight")) == "Highlights", "Split toning's wheels are named as the catalog does");
        expect(tintWords(0.0, 0.0) == "None" && tintWords(240.0, 0.004) == "None", "the middle is None");
        expect(tintWords(240.0, 0.13) == "Blue 13%" && tintWords(0.0, 0.5) == "Red 50%" && tintWords(120.0, 1.0) == "Green 100%", "hue and how far out");
        expect(tintWords(355.0, 0.2) == "Red 20%" && tintWords(-120.0, 0.2) == "Blue 20%" && tintWords(600.0, 0.2) == "Blue 20%", "hues wrap");
        expect(tintWords(30.0, 0.1) == "Orange 10%" && tintWords(60.0, 0.1) == "Yellow 10%" && tintWords(180.0, 0.1) == "Cyan 10%" &&
                   tintWords(280.0, 0.1) == "Purple 10%" && tintWords(320.0, 0.1) == "Magenta 10%",
               "the in-between hues have names");
        expect(graphHeight(widget("tone_curve_graph")) > graphHeight(widget("split_tone_graph")), "the tone curve's drawing is the taller");
        // the tip card as camera mode's: one short sentence, then a key chip per action (not the catalog's paragraph)
        {
            const Tip curve = tipOf(widget("tone_curve_graph")), split = tipOf(widget("split_tone_graph"));
            const Tip lift = tipOf(widget("wheel_lift")), tint = tipOf(widget("wheel_split_shadow"));
            expect(!curve.what.empty() && curve.what.size() < 120 && curve.keys.find("Double-click\t") != std::string::npos, "the curve: a sentence and its keys");
            expect(split.keys.find("Drag\t") == 0 && split.keys.find('\n') != std::string::npos, "the split graph: its two drags");
            expect(lift.keys.find("Double-click\t") != std::string::npos && lift.keys.find("bar") != std::string::npos, "a level wheel names its bar");
            expect(tint.keys.find("bar") == std::string::npos, "a tint wheel has no bar to name");
            expect(tint.what.find(". ") == std::string::npos && tint.what.back() == '.', "a wheel's sentence: the catalog's first");
            expect(tipOf(widget("split_amount")).keys.empty() && tipOf(widget("split_amount")).what.empty(), "a slider keeps its own tip");
        }
    }

    // Find: the settings of every tab by name, the place on a second line, one result per row.
    {
        const std::vector<Found> grain = findSettings("grain");
        expect(!grain.empty(), "Find 'grain' finds Film grain");
        bool filmGrain = false;
        for (const Found& f : grain)
            filmGrain = filmGrain || placeOf(slpscat::kSettings[f.setting].section).find("Look \xC2\xB7 Grain and sharpening") == 0;
        expect(filmGrain, "a result's place is the tab, a dot, the group");
        expect(findSettings("GRAIN").size() == grain.size(), "Find ignores case");
        expect(findSettings("   ").empty() && findSettings("").empty(), "nothing typed, nothing found");
        expect(findSettings("zzzqqq").empty(), "no match, no result");
        const std::vector<Found> two = findSettings("film grain");
        expect(!two.empty() && two.size() <= grain.size(), "every word must be in the name");
        std::set<int> rows;
        for (const Found& f : findSettings("e", 500))
            expect(rows.insert(f.row).second, "one result per catalog row");
        expect(findSettings("e", 5).size() <= 5, "the list is capped");
        const std::vector<Found> expo = findSettings("exposure");
        expect(!expo.empty() && expo.front().rank == 0, "a name that starts with the text comes first");
        for (size_t i = 1; i < expo.size(); ++i)
            expect(expo[i - 1].rank <= expo[i].rank, "ranked");
        // the places span the tabs, the Advanced sections' being their group's
        std::set<int> tabs;
        for (const Found& f : findSettings("a", 500))
        {
            tabs.insert(tabOf(slpscat::kSettings[f.setting].section));
            expect(!isAdvanced(f.group), "a result's group is a base section");
        }
        expect(tabs.size() >= 4, "Find reaches every tab");
        expect(groupOf(section("sec_tone_adv")) == section("sec_tone") && groupOf(section("sec_tone")) == section("sec_tone"), "an Advanced section's group is its base");
    }

    // A group whose rows all wait for a switch elsewhere says what it needs; its look picker never shows a classic placeholder.
    {
        Context off = context(true, 0, {});
        off.on      = [](const char* control) { return std::string(control) == "RenderHDREnabled"; };
        int needing = 0;
        bool dofNamed = false;
        for (int s = 0; s < slpscat::kSectionCount; ++s)
        {
            if (isAdvanced(s))
                continue;
            Need n;
            if (groupNeeds({ s }, off, n))
            {
                ++needing;
                expect(n.text.compare(0, 6, "Needs ") == 0 && n.text.size() > 6 && !n.control.empty(), "a need names its switch: " + n.text);
                dofNamed = dofNamed || (n.control == "RenderDepthOfField" && n.text == "Needs depth of field");
            }
        }
        expect(needing >= 1, "a group with every row waiting for a switch is found");
        expect(dofNamed, "Lens aberrations needs depth of field");
        expect(lookCaption("-Empty list-", true) == "No saved looks" && lookCaption("Dusk", false) == "Dusk", "no saved looks says so");
    }

    // What goes where (board 37e): a mapping over the catalog; nothing is taken away, nothing is in two places.
    {
        std::map<std::string, int> homes; // base section -> how many groups hold it
        for (int t = 0; t < kTabCount; ++t)
            for (const GroupSpec& g : tabGroups(t))
                for (const char* n : g.sections)
                {
                    expect(sectionIndex(n) >= 0, std::string("the layout names a catalog section: ") + n);
                    ++homes[n];
                }
        for (int s = 0; s < slpscat::kSectionCount; ++s)
        {
            const std::string name = slpscat::kSections[s].name;
            if (isAdvanced(s) || name == "sec_grading")
                continue; // (Advanced sections are their group's More settings; Color Grading's own is no group)
            expect(homes[name] == 1, "every catalog section is in exactly one group: " + name);
        }
        // every catalog setting maps to one group (Find reaches it: its place names the tab and the group)
        for (int i = 0; i < slpscat::kSettingCount; ++i)
        {
            int              t = -1;
            const GroupSpec* g = nullptr;
            const int        sec = slpscat::kSettings[i].section;
            if (std::string(slpscat::kSections[sec].name) == "sec_grading")
                continue;
            expect(placeOfSection(sec, t, g) && t >= 0 && g, std::string("a setting has a home: ") + slpscat::kSettings[i].key);
            expect(!placeOf(sec).empty() && placeOf(sec).find(" \xC2\xB7 ") != std::string::npos, std::string("a setting's place reads Tab . Group: ") + slpscat::kSettings[i].key);
        }
        const auto title = [](int t, size_t i) { return groupLabel(tabGroups(t)[i]); };
        expect(title(0, 0) == "Exposure" && title(0, 3) == "Color balance" && title(0, 6) == "Grain and sharpening", "Look: Exposure ... Color balance ... Grain and sharpening");
        expect(title(2, 0) == "Day cycle" && title(2, 1) == "Lighting" && title(2, 2) == "Haze" && title(2, 3) == "Fog and mist" && title(2, 4) == "Particle fog",
               "Sky: Day cycle, Lighting, Haze, Fog and mist, Particle fog, Sky effects");
        expect(title(3, 2) == "Detail and distance" && title(3, 1) == "Reflections", "Scene: Reflections (with Mirrors), Detail and distance");
        expect(groupSections(tabGroups(1)[1]).size() == 2, "Bokeh holds Lens aberrations");
        expect(firstOpenIn(1, {}) == std::set<std::string>({ "sec_dof" }) && firstOpenIn(1, { "sec_bokeh" }) == std::set<std::string>({ "sec_bokeh" }),
               "a tab opens on its first group, or on its pins");
        expect(placeOf(section("sec_grain")).find("Look \xC2\xB7 Grain and sharpening") == 0 && placeOf(section("sec_haze")).find("Sky \xC2\xB7 Haze") == 0,
               "Find's places follow the new layout");
        const std::vector<Found> grain2 = findSettings("sharpen");
        expect(!grain2.empty(), "Find reaches Sharpen under Grain and sharpening");
    }

    // American English in every word the window shows from the catalog.
    for (int s = 0; s < slpscat::kSectionCount; ++s)
    {
        std::vector<std::string> words = labels(s);
        words.push_back(groupTitle(s));
        for (const std::string& w : words)
            for (const char* british : { "olour", "entre", "ehaviour", "Grey", "grey" })
                expect(w.find(british) == std::string::npos, "American English: " + w);
    }

    expect(countWords(1) == "1 setting" && countWords(7) == "7 settings", "Find's count, board 37b's words");

    // Each group's rows as the window places them (board 37e): every row named on top is in the group, and Exposure is board
    // 37's Tone mapping, Exposure, Strength with Automatic exposure under More settings.
    {
        const auto placed = [](const GroupSpec& g, std::vector<std::string>& top, std::vector<std::string>& more)
        {
            std::vector<std::string> names;
            size_t                   topCount = 0;
            const std::vector<int>   secs     = groupSections(g);
            for (int which = 0; which < 2; ++which)
                for (int m : secs)
                {
                    const int sec = which == 0 ? m : advancedOf(m);
                    if (sec >= 0)
                        for (const Line& l : linesOf(sec, which == 0 && m != secs.front()))
                            names.push_back(slpscat::kWidgets[l.widgets.front()].name);
                    if (which == 0)
                        topCount = names.size();
                }
            std::vector<size_t> t, m;
            placeRows(groupName(g), names, topCount, t, m);
            top.clear();
            more.clear();
            for (size_t i : t)
                top.push_back(names[i]);
            for (size_t i : m)
                more.push_back(names[i]);
            return names.size();
        };
        bool all = true;
        for (int tab = 0; tab < 5; ++tab)
            for (const GroupSpec& g : tabGroups(tab))
            {
                std::vector<std::string> top, more;
                const size_t n = placed(g, top, more);
                const std::vector<const char*>* main = mainRows(groupName(g));
                if (main && top.size() != main->size())
                    std::printf("  %s: %zu of %zu named rows found\n", groupName(g).c_str(), top.size(), main->size()), all = false;
                if (top.size() + more.size() != n)
                    all = false;
            }
        expect(all, "every row named on top is in its group, and no row is lost or doubled");
        std::vector<std::string> top, more;
        placed(tabGroups(0)[0], top, more);
        expect(top == std::vector<std::string>({ "tone_type_combo", "tone_exposure", "tone_mix" }), "Exposure: Tone mapping, Exposure, Strength (board 37)");
        expect(!more.empty() && more.front() == "tone_autoexposure", "Automatic exposure is first under More settings");
        placed(tabGroups(2)[4], top, more);
        expect(!more.empty() && more.back() == "pfog_debug_combo", "a debug view is last under More settings");
    }
    // The tip cards (camera mode's style): every row and group switch has one, each a short sentence; a slider names both
    // ends or neither; every name in the table is a catalog control.
    {
        std::vector<std::string> missing, bad;
        for (int tab = 0; tab < 5; ++tab)
            for (const GroupSpec& g : tabGroups(tab))
            {
                const std::vector<int> secs = groupSections(g);
                if (!secs.empty() && switchOf(secs.front()) >= 0 && !rowTip(slpscat::kWidgets[switchOf(secs.front())].name))
                    missing.push_back(slpscat::kWidgets[switchOf(secs.front())].name);
                for (int which = 0; which < 2; ++which)
                    for (int m : secs)
                    {
                        const int sec = which == 0 ? m : advancedOf(m);
                        if (sec >= 0)
                            for (const Line& l : linesOf(sec, which == 0 && m != secs.front()))
                                if (l.kind != Kind::Note && l.kind != Kind::Wheels && l.kind != Kind::Curve && !rowTip(slpscat::kWidgets[l.widgets.front()].name))
                                    missing.push_back(slpscat::kWidgets[l.widgets.front()].name);
                    }
            }
        int n = 0;
        const RowTip* rows = tips::table(n);
        for (int i = 0; i < n; ++i)
        {
            const std::string what = rows[i].what;
            bool known = false;
            for (int w = 0; w < slpscat::kWidgetCount && !known; ++w)
                known = std::string(slpscat::kWidgets[w].name) == rows[i].name;
            if (!known || what.empty() || what.back() != '.' || what.size() > 110 || (*rows[i].low != 0) != (*rows[i].high != 0))
                bad.push_back(rows[i].name);
        }
        for (const std::string& m : missing)
            std::printf("  no tip: %s\n", m.c_str());
        for (const std::string& b : bad)
            std::printf("  bad tip: %s\n", b.c_str());
        expect(missing.empty(), "every row and group switch has a tip card");
        expect(bad.empty(), "every tip is a catalog control's, one short sentence, both ends or none");
        expect(firstSentence("Overall brightness (off with HDR). More text") == "Overall brightness.", "a row the table misses: the catalog's first sentence, no aside");
        expect(*tabTip("look") != 0 && *tabTip("camera_presets") != 0, "the tabs have tips");
        // Every group's heading says what the group does; a grading switch's card names its own group.
        std::vector<std::string> noGroupTip;
        for (int tab = 0; tab < 5; ++tab)
            for (const GroupSpec& g : tabGroups(tab))
            {
                const std::string tip = groupTip(groupName(g));
                if (tip.empty() || tip.back() != '.' || tip.size() > 110)
                    noGroupTip.push_back(groupName(g));
            }
        for (const std::string& m : noGroupTip)
            std::printf("  no group tip: %s\n", m.c_str());
        expect(noGroupTip.empty(), "every group's heading has a short card of what it does");
        expect(switchTip(rowTip("section_primaries"), "Color balance").find("without color balance.") != std::string::npos
                   && switchTip(rowTip("section_lut"), "LUT").find("without LUT.") != std::string::npos
                   && switchTip(rowTip("dof_enable"), "Depth of field") == rowTip("dof_enable")->what,
               "a grading switch's card names its group (acronyms kept); other switches keep their own");
    }
    expect(sentenceCase("Highlight Gain") == "Highlight gain" && sentenceCase("Keep DoF while editing") == "Keep DoF while editing"
               && sentenceCase("AgX white point") == "AgX white point" && sentenceCase("Cat's Eye") == "Cat's eye" && sentenceCase("Max blur (CoC)") == "Max blur (CoC)",
           "labels in sentence case; acronyms and mixed-case names kept");

    // A slider's fill runs from the default's place to the value's (board 37), whichever side the value is on.
    {
        const Span up = fillSpan(0.43f, 0.33f), down = fillSpan(0.35f, 0.5f), full = fillSpan(1.f, 0.f), none = fillSpan(0.5f, 0.5f);
        expect(std::fabs(up.left - 33.f) < 0.01f && std::fabs(up.width - 10.f) < 0.01f, "the fill from the default up to the value");
        expect(std::fabs(down.left - 35.f) < 0.01f && std::fabs(down.width - 15.f) < 0.01f, "the fill from the value up to the default");
        expect(std::fabs(full.left) < 0.01f && std::fabs(full.width - 100.f) < 0.01f && none.width == 0.f, "a value at its default has no fill");
    }
    // ... but a default at an end of the track is a level: filled from the left, as board 37's Strength (100%) and not empty
    {
        const Span strength = fillSpan(0.7f, fillAnchor(1.f)), amount = fillSpan(0.3f, fillAnchor(0.f)), exposure = fillSpan(0.6f, fillAnchor(0.5f));
        expect(std::fabs(strength.left) < 0.01f && std::fabs(strength.width - 70.f) < 0.01f, "a default at the right end: from the left");
        expect(std::fabs(amount.width - 30.f) < 0.01f && std::fabs(exposure.left - 50.f) < 0.01f, "at the left end or inside: from the default");
    }

    // The wheel's face (board 37): dark in the middle, the hue only near the rim, the puck a hollow ring where the tint is.
    {
        const auto red = [](float) { return sswheel::Rgb{ 1.f, 0.f, 0.f }; };
        slps::Mesh m;
        const float r = sswheel::face(m, 120.f, 98.f, 0.f, 0.f, false, red);
        expect(r > 40.f && r <= 48.f, "the wheel at most 96 dp across, centred in its box");
        // the middle vertex is the face colour; the rim's vertices carry the hue
        expect(!m.vertices.empty() && m.vertices[0].r == sswheel::kFace[0] && m.vertices[0].g == sswheel::kFace[1], "the middle is the dark face");
        int redRim = 0;
        for (const slps::Vertex& v : m.vertices)
        {
            const float dx = v.x - 60.f, dy = v.y - 49.f;
            if (std::fabs(std::sqrt(dx * dx + dy * dy) - r) < 0.5f && v.r > 150 && v.g < 80)
                ++redRim;
        }
        expect(redRim > 50, "the hue shows at the rim");
        expect(sswheel::faceCover(0.3f) == 1.f && sswheel::faceCover(1.f) == 0.f, "the face covers the middle and clears at the rim");
        // the puck: no tint sits it on the centre; a full tint at hue 0 (right) sits it at the rim
        slps::Mesh centre, rim;
        sswheel::face(centre, 120.f, 98.f, 0.f, 0.f, false, red);
        sswheel::face(rim, 120.f, 98.f, 0.f, 1.f, false, red);
        const slps::Vertex& c0 = centre.vertices.back();
        const slps::Vertex& r0 = rim.vertices.back();
        expect(std::fabs(c0.x - 60.f) < 8.f && std::fabs(r0.x - (60.f + r)) < 8.f, "the puck at the centre with no tint, at the rim with a full one");
        expect(c0.r == 255 && c0.g == 255 && c0.b == 255, "the puck is white (a ring, not filled with the hue)");
    }

    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("photostudio: all tests pass\n");
    return 0;
}
