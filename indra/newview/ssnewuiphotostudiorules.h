// #703 The new interface's Photo Studio (decision 31, boards 37 to 37c): its rules over the shared catalog
// (slphotostudiocatalog.h). Standard headers only, tested on the host (scripts/check/test_newui_photostudio.cpp).
//
// The window (ssnewuiphotostudio.cpp) is a view over the shared core (slphotostudio.h) and the catalog: what a tab shows is
// decided here, the values and what a control does are the shared section page's (slphotostudiosectionpage.h). Here:
//  - the tabs (Look, Lens, Scene, Sky, Camera, Effects; Scopes is a card, not a tab);
//  - the groups: one per catalog section, its "- Advanced" sibling folded into it behind More settings; Color Grading's own
//    section is not a group (grading has no master switch: RenderColorGrade is on while any grading group is, and its
//    reference still is Compare's, in the look row);
//  - a group's switch: the section's apply or enable setting, at the right of its header; off, the group is one line;
//  - a group's rows from the catalog's rows: the control and its caption (a dropdown's caption is the text before it), no
//    reset buttons (the changed dot gives the default back, rule 7.12), no Reset All (the group's Reset), no sub-headings;
//  - units: exposure in stops (EV), temperature in K, aperture as f/2.8, focal length in mm, a mix in percent, a caption's
//    own unit ("Zoom time (s)") after the value;
//  - what cannot apply is absent, what the person can fix elsewhere is greyed with the reason (rule 2.10);
//  - folds and pins: opening a group folds the others but the pinned ones; the pins are kept as one line.
#pragma once

#include "ssnewuiphotostudiotips.h"
#include "slphotostudiocatalog.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace ssphoto
{
// ---- tabs ----
struct Tab
{
    const char* page;  // the catalog's page id
    const char* label;
};
inline constexpr Tab kTabs[] = {
    { "look", "Look" }, { "lens", "Lens" }, { "sky", "Sky" }, { "scene", "Scene" }, { "cam", "Camera" }, { "effects", "Effects" },
};
inline constexpr int kTabCount = int(sizeof(kTabs) / sizeof(kTabs[0]));

namespace detail
{
inline bool is(const char* a, const char* b) { return a && b && std::strcmp(a, b) == 0; }
inline bool endsWith(const std::string& s, const char* tail)
{
    const size_t n = std::strlen(tail);
    return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}
inline std::string str(const char* s) { return s ? std::string(s) : std::string(); }
} // namespace detail

// ---- groups ----
inline int sectionIndex(const std::string& name)
{
    for (int i = 0; i < slpscat::kSectionCount; ++i)
        if (name == slpscat::kSections[i].name)
            return i;
    return -1;
}
inline bool isAdvanced(int s) { return s >= 0 && s < slpscat::kSectionCount && detail::endsWith(slpscat::kSections[s].name, "_adv"); }
// The section's "- Advanced" sibling (its More settings), or -1.
inline int advancedOf(int s)
{
    if (s < 0 || s >= slpscat::kSectionCount || isAdvanced(s))
        return -1;
    return sectionIndex(std::string(slpscat::kSections[s].name) + "_adv");
}
// The groups a tab shows, in the catalog's order: its base sections, Color Grading's own not one.
inline std::vector<int> groupsOf(const std::string& page)
{
    std::vector<int> out;
    for (int s = 0; s < slpscat::kSectionCount; ++s)
        if (page == slpscat::kSections[s].page && !isAdvanced(s) && !detail::is(slpscat::kSections[s].name, "sec_grading"))
            out.push_back(s);
    return out;
}

// "Exposure & Tone" -> "Exposure and tone": & as "and", the words after the first in lower case unless an initialism or a
// number ("3D", "AO", "LUT"), through hyphens ("Anti-aliasing").
inline std::string sentenceCase(const std::string& title)
{
    std::string out;
    bool        first = true;
    size_t      at    = 0;
    while (at < title.size())
    {
        const size_t end  = title.find_first_of(" -", at);
        std::string  word = title.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (word == "&")
            word = "and";
        bool lowerRest = true; // "Tone": a capital then lower case letters
        for (size_t i = 1; i < word.size(); ++i)
            if (!(word[i] >= 'a' && word[i] <= 'z') && word[i] != '\'') // ("Cat's")
                lowerRest = false;
        if (!first && word.size() > 1 && word[0] >= 'A' && word[0] <= 'Z' && lowerRest)
            word[0] = char(word[0] - 'A' + 'a');
        if (!word.empty())
            first = false;
        out += word;
        if (end == std::string::npos)
            break;
        out += title[end];
        at = end + 1;
    }
    return out;
}

// A group's title: the board's words where it renames, else the catalog's title in sentence case without its mode suffix.
inline std::string groupTitle(int s)
{
    if (s < 0 || s >= slpscat::kSectionCount)
        return std::string();
    static const std::pair<const char*, const char*> renamed[] = {
        { "sec_basic", "White balance and tone" }, { "sec_primaries", "Lift, gamma and gain" }, { "sec_lut", "LUT" },
        { "sec_bloom", "Bloom" }, { "sec_glow", "Glow" },
    };
    for (const auto& [name, title] : renamed)
        if (detail::is(slpscat::kSections[s].name, name))
            return title;
    return sentenceCase(slpscat::kSections[s].title);
}

// ---- what goes where (board 37e, decision 31) ----
// The tabs' groups as the window shows them: a mapping over the catalog, which keeps its own order (the classic floater's). A
// group is one catalog section (its Advanced sibling is its More settings) or several (the first is the group's: its switch,
// its name; the others' rows follow, a switch of theirs a row). "lighting" is the personal lighting (no catalog section).
struct GroupSpec
{
    const char*              title;   // "" for the catalog's (groupTitle)
    std::vector<const char*> sections; // first is the group's
};
inline const std::vector<GroupSpec>& tabGroups(int tab)
{
    static const std::vector<std::vector<GroupSpec>> table = {
        /* Look */ { { "Exposure", { "sec_tone" } }, { "White balance and tone", { "sec_basic" } }, { "Tone curve", { "sec_curve" } },
                     { "Color balance", { "sec_primaries" } }, { "Split toning", { "sec_split" } }, { "LUT", { "sec_lut" } },
                     { "Grain and sharpening", { "sec_grain", "sec_sharp" } } },
        /* Lens */ { { "Depth of field", { "sec_dof" } }, { "Bokeh", { "sec_bokeh", "sec_aberration" } }, { "Distortion", { "sec_distortion" } },
                     { "Chromatic aberration", { "sec_ca" } }, { "Vignette", { "sec_vignette" } }, { "Bloom", { "sec_bloom" } },
                     { "Glow", { "sec_glow" } }, { "Cross filter", { "sec_crossfilter" } }, { "Lens flare", { "sec_flare" } },
                     { "Lens dirt", { "sec_lensdirt" } } },
        /* Sky  */ { { "Day cycle", { "sec_daycycle" } }, { "Lighting", {} }, { "Haze", { "sec_haze" } }, { "Fog and mist", { "sec_fog" } },
                     { "Particle fog", { "sec_pfog" } }, { "Sky effects", { "sec_skyfx" } } },
        /* Scene */ { { "Shadows and ambient occlusion", { "sec_shadow" } }, { "Reflections", { "sec_reflect", "sec_mirrors" } },
                      { "Detail and distance", { "sec_perf" } }, { "Anti-aliasing", { "sec_aa" } }, { "Preview", { "sec_preview" } } },
        /* Camera */ { { "", { "sec_cammove" } }, { "", { "sec_cammouse" } }, { "", { "sec_cambehave" } }, { "", { "sec_camjoy" } } },
        /* Effects */ {},
    };
    static const std::vector<GroupSpec> none;
    return tab >= 0 && tab < int(table.size()) ? table[size_t(tab)] : none;
}
// A group's name (what the open and pinned sets hold): its first section's, or "lighting".
inline std::string groupName(const GroupSpec& g) { return g.sections.empty() ? std::string("lighting") : std::string(g.sections.front()); }
inline std::string groupLabel(const GroupSpec& g)
{
    if (g.title && *g.title)
        return g.title;
    return g.sections.empty() ? std::string() : groupTitle(sectionIndex(g.sections.front()));
}
// The catalog sections of a group, its first first.
inline std::vector<int> groupSections(const GroupSpec& g)
{
    std::vector<int> out;
    for (const char* n : g.sections)
        out.push_back(sectionIndex(n));
    return out;
}
// Where a catalog section is shown: its tab and group, or false (the section is Color Grading's own, shown by no group).
inline bool placeOfSection(int s, int& tab, const GroupSpec*& group)
{
    if (s < 0 || s >= slpscat::kSectionCount)
        return false;
    std::string name = slpscat::kSections[s].name;
    if (detail::endsWith(name, "_adv"))
        name.erase(name.size() - 4);
    for (int t = 0; t < kTabCount; ++t)
        for (const GroupSpec& g : tabGroups(t))
            for (const char* n : g.sections)
                if (name == n)
                {
                    tab   = t;
                    group = &g;
                    return true;
                }
    return false;
}
// What a tab opens on: its pinned groups, else its first group.
inline std::set<std::string> firstOpenIn(int tab, const std::set<std::string>& pinned)
{
    std::set<std::string> out = pinned;
    const std::vector<GroupSpec>& groups = tabGroups(tab);
    for (const GroupSpec& g : groups)
        if (pinned.count(groupName(g)))
            return pinned; // (another tab's pins stay open there)
    if (!groups.empty())
        out.insert(groupName(groups.front()));
    return out;
}

// The section's switch (a widget index into kWidgets), or -1: its first control, when that is its apply setting (section_*),
// its enable setting (*_enable) or the setting the whole section is about (Screen space reflections, Mirrors, Fog from
// particles, the 3D mouse). A switch further down is one of its settings (Meteors in Sky effects).
inline int switchOf(int s)
{
    if (s < 0 || s >= slpscat::kSectionCount || isAdvanced(s))
        return -1;
    static const char* const own[] = { "reflect_ssr", "reflect_mirrors", "pfog_on", "cam_joystick_enabled" };
    const slpscat::Section& sec = slpscat::kSections[s];
    for (int r = sec.firstRow; r < sec.firstRow + sec.rowCount; ++r)
        for (int w = slpscat::kRows[r].first; w < slpscat::kRows[r].first + slpscat::kRows[r].count; ++w)
        {
            const slpscat::Widget& cw = slpscat::kWidgets[w];
            if (cw.kind == slpscat::K_TEXT)
                continue;
            if (cw.kind != slpscat::K_CHECK || !cw.name)
                return -1;
            const std::string n = cw.name;
            if (n == "grading_enable") // (Color Grading's master switch is not shown)
                return -1;
            if (n.compare(0, 8, "section_") == 0 || detail::endsWith(n, "_enable"))
                return w;
            for (const char* o : own)
                if (n == o)
                    return w;
            return -1;
        }
    return -1;
}
// A grading group's switch: the part of LLPipeline::sGradeBypassMask it is ("basic", "split" ...), else "".
inline std::string gradingBit(int widget)
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return std::string();
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    return detail::is(cw.func, "PhotoStudio.ToggleSection") ? detail::str(cw.param) : std::string();
}

// ---- rows ----
enum class Kind
{
    Slider,  // a slider and its value field
    Switch,  // a switch and its caption
    Choice,  // a dropdown
    Number,  // one or more typed numbers (a vector's parts)
    Color,   // a swatch
    Button,  // one or more buttons
    Note,    // a line of text
    Wheels,  // color wheels (stage 3)
    Curve,   // a curve or the curve presets menu (stage 3)
};
struct Line
{
    Kind             kind = Kind::Note;
    int              row  = -1;     // into kRows
    std::vector<int> widgets;       // into kWidgets, left to right
    std::string      label;         // its caption
};

namespace detail
{
inline bool resetButton(const slpscat::Widget& w)
{
    const std::string n = str(w.name);
    return w.kind == slpscat::K_BUTTON && (endsWith(n, "_rst") || is(w.func, "PhotoStudio.ResetSection") || is(w.func, "PhotoStudio.ResetControlDefault"));
}
inline bool subHeading(const slpscat::Widget& w) { return w.kind == slpscat::K_TEXT && w.name && std::strstr(w.name, "_hdr") != nullptr; }
inline Kind kindOf(slpscat::Kind k)
{
    switch (k)
    {
    case slpscat::K_SLIDER: return Kind::Slider;
    case slpscat::K_SPINNER: return Kind::Number;
    case slpscat::K_CHECK: return Kind::Switch;
    case slpscat::K_COMBO: return Kind::Choice;
    case slpscat::K_BUTTON: return Kind::Button;
    case slpscat::K_SWATCH: return Kind::Color;
    case slpscat::K_WHEEL: return Kind::Wheels;
    case slpscat::K_CURVE:
    case slpscat::K_MENU: return Kind::Curve;
    default: return Kind::Note;
    }
}
} // namespace detail

// A control's caption as the window shows it: the board's words where it renames, else the catalog's without a unit in
// parentheses (the unit goes after the value: formatOf).
inline std::string lineLabel(int widget, const std::string& fallback = std::string())
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return fallback;
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    static const std::pair<const char*, const char*> renamed[] = {
        { "tone_mix", "Strength" }, { "dof_fnumber", "Aperture" }, { "dof_focal_length", "Focal length" }, { "dof_focus_locked", "Lock focus" },
        { "dof_focus_pointer", "Focus follows the pointer" }, { "dof_near_blur", "Blur the foreground" }, { "basic_wb_pick", "Pick a neutral spot" }, { "lut_open_folder", "Open folder" }, { "tone_autoexposure", "Automatic exposure" },
        { "basic_temp", "Temperature" },
        // one name per row: More settings has no sub-headings, so a part's name says what it belongs to
        { "flare_streak_length", "Streak length" }, { "flare_streak_falloff", "Streak falloff" }, { "flare_streak_thickness", "Streak thickness" },
        { "flare_streak_intensity", "Streak brightness" }, { "flare_chromatic_spread", "Streak color split" }, { "flare_glow_radius", "Glow size" },
        { "flare_glow_falloff", "Glow falloff" }, { "flare_ghost", "Ghosts" }, { "flare_ghost_count", "Ghost count" }, { "flare_ghost_spacing", "Ghost spacing" },
        { "flare_halo", "Halo" }, { "flare_halo_radius", "Halo radius" }, { "flare_halo_width", "Halo width" }, { "flare_starburst_spikes", "Spike pairs" },
        { "flare_starburst_sharpness", "Spike sharpness" }, { "flare_starburst_length", "Spike length" }, { "flare_occlusion_scale", "Sun cover size" },
        { "flare_fade_time", "Fade-in time" }, { "vec3_RenderLensDistortionCenter_0", "Center" }, { "vec3_RenderLensDistortionTangential_0", "Tangential" },
        { "vec3_RenderVignetteCenter_0", "Center" }, { "vec3_RenderGlowLumWeights_0", "Brightness weights" },
        { "vec3_RenderGlowWarmthWeights_0", "Warmth weights" }, { "sharp_cas", "Sharpness" }, { "aurora_intensity", "Aurora" },
        { "aberration_coma", "Coma" }, { "meteor_max_count", "Meteors at once" }, { "meteor_spawn_interval", "Time between meteors" },
    };
    for (const auto& [name, label] : renamed)
        if (detail::is(cw.name, name))
            return label;
    std::string label = cw.label && *cw.label ? std::string(cw.label) : fallback;
    static const char* const units[] = { " (mm)", " (K)", " (s)", " (rad)", " (m)", " (%)", " (px)", " (ms)", " (deg)" };
    for (const char* u : units)
        if (detail::endsWith(label, u))
        {
            label.erase(label.size() - std::strlen(u));
            break;
        }
    return sentenceCase(label);
}

// The rows of section `s` (a group's own, or its More settings'): one per catalog row that has a control or a note.
inline std::vector<Line> linesOf(int s, bool keepSwitch = false)
{
    std::vector<Line> out;
    if (s < 0 || s >= slpscat::kSectionCount)
        return out;
    const int                sw  = switchOf(s);
    const slpscat::Section& sec = slpscat::kSections[s];
    for (int r = sec.firstRow; r < sec.firstRow + sec.rowCount; ++r)
    {
        Line        line;
        std::string caption; // a text before the control
        bool        note = false;
        line.row         = r;
        for (int w = slpscat::kRows[r].first; w < slpscat::kRows[r].first + slpscat::kRows[r].count; ++w)
        {
            const slpscat::Widget& cw = slpscat::kWidgets[w];
            if ((w == sw && !keepSwitch) || detail::resetButton(cw) || detail::subHeading(cw))
                continue;
            if (cw.kind == slpscat::K_TEXT)
            {
                if (line.widgets.empty())
                {
                    caption = detail::str(cw.label);
                    note    = true;
                    line.widgets.push_back(w); // (kept as the note unless a control follows)
                }
                continue;
            }
            if (note) // the text was the control's caption
            {
                line.widgets.clear();
                note = false;
            }
            if (line.widgets.empty())
                line.kind = detail::kindOf(cw.kind);
            line.widgets.push_back(w);
        }
        if (line.widgets.empty())
            continue;
        if (note)
        {
            line.kind  = Kind::Note;
            line.label = caption;
        }
        else
            line.label = lineLabel(line.widgets[0], caption);
        out.push_back(std::move(line));
    }
    return out;
}

// ---- units ----
enum class Unit
{
    None,
    EV,      // a multiplier shown in stops: log2
    Kelvin,
    FNumber, // f/2.8
    Mm,
    Percent, // 0..1 as 0..100 %
    Suffix,  // the caption's own unit after the value
};
struct Format
{
    Unit        unit = Unit::None;
    std::string suffix;
};
inline Format formatOf(int widget)
{
    Format f;
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return f;
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    static const std::pair<const char*, Unit> byControl[] = {
        { "RenderExposure", Unit::EV },          { "RenderColorGradeWhiteBalanceCCT", Unit::Kelvin }, { "CameraFNumber", Unit::FNumber },
        { "CameraFocalLength", Unit::Mm },       { "RenderTonemapMix", Unit::Percent },
    };
    for (const auto& [control, unit] : byControl)
        if (detail::is(cw.control, control))
        {
            f.unit = unit;
            return f;
        }
    const std::string label = detail::str(cw.label);
    static const std::pair<const char*, const char*> units[] = { { " (s)", "s" }, { " (rad)", "rad" }, { " (m)", "m" }, { " (px)", "px" },
                                                                 { " (ms)", "ms" }, { " (deg)", "\xC2\xB0" }, { " (mm)", "mm" } };
    for (const auto& [tail, unit] : units)
        if (detail::endsWith(label, tail))
        {
            f.unit   = Unit::Suffix;
            f.suffix = unit;
            return f;
        }
    return f;
}

namespace detail
{
inline std::string fixed(double v, int decimals)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals < 0 ? 0 : (decimals > 6 ? 6 : decimals), v);
    std::string s = buf;
    if (s == "-0" || s.compare(0, 3, "-0.") == 0)
    {
        bool zero = true;
        for (char c : s)
            if (c >= '1' && c <= '9')
                zero = false;
        if (zero)
            s.erase(0, 1);
    }
    return s;
}
// The number in a typed text ("+0.3 EV", "f/4", "80%"): its digits, sign and point; false when there is none or more.
inline bool number(const std::string& text, double& out)
{
    std::string s;
    bool        started = false, ended = false;
    for (char c : text)
    {
        const bool part = (c >= '0' && c <= '9') || c == '.' || c == ',' || ((c == '-' || c == '+') && !started);
        if (part && ended)
            return false; // (two numbers)
        if (part)
        {
            s += c == ',' ? '.' : c;
            started = true;
        }
        else if (started)
            ended = true;
    }
    if (s.empty() || s == "-" || s == "+")
        return false;
    char*        end = nullptr;
    const double v   = std::strtod(s.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v))
        return false;
    out = v;
    return true;
}
} // namespace detail

// The value as the window shows it ("+0.3 EV", "6500 K", "f/2.8", "50 mm", "100%", "0.50 s", "11.2").
inline std::string showValue(const Format& f, double v, int decimals)
{
    switch (f.unit)
    {
    case Unit::EV:
    {
        const double ev = v > 0.0 ? std::log2(v) : 0.0;
        const std::string t = detail::fixed(ev, 1);
        return (ev >= 0.05 ? "+" + t : t) + " EV";
    }
    case Unit::Kelvin: return detail::fixed(v, 0) + " K";
    case Unit::FNumber:
    {
        std::string t = detail::fixed(v, 1);
        if (detail::endsWith(t, ".0"))
            t.resize(t.size() - 2);
        return "f/" + t;
    }
    case Unit::Mm: return detail::fixed(v, 0) + " mm";
    case Unit::Percent: return detail::fixed(v * 100.0, 0) + "%";
    case Unit::Suffix: return detail::fixed(v, decimals) + " " + f.suffix;
    default: return detail::fixed(v, decimals);
    }
}
// A slider's place 0..1 for the value `v` of a min..max control: even in stops for EV, else even in the value.
// A group's rows on top (board 37e), in order: the choice that sets how the group works first, then the sliders, the
// everyday ones first, a switch or an action next to what it changes, switches that stand alone last. Every other row of
// the group is under More settings, in the catalog's order (a debug view last). Rows are named by their first control.
// A group not listed shows the catalog's rows as they are, its Advanced section as More settings.
inline const std::vector<const char*>* mainRows(const std::string& group)
{
    static const std::vector<std::pair<const char*, std::vector<const char*>>> table = {
        { "sec_tone", { "tone_type_combo", "tone_exposure", "tone_mix" } },
        { "sec_basic", { "basic_temp", "basic_tint", "basic_wb_pick", "basic_contrast", "basic_highlights", "basic_shadows", "basic_whites",
                         "basic_blacks", "basic_brightness", "basic_vibrance", "basic_saturation", "basic_hue_shift" } },
        { "sec_split", { "wheel_split_shadow", "split_tone_graph", "split_amount", "split_balance" } },
        { "sec_grain", { "grain_style_combo", "grain_amount", "grain_size", "sharp_cas" } },
        { "sec_bokeh", { "bokeh_blades_combo", "bokeh_anamorphic", "bokeh_highlight_gain", "bokeh_cat_eye", "aberration_spherical",
                         "aberration_field", "aberration_coma" } },
        { "sec_ca", { "ca_strength", "ca_falloff", "ca_anisotropy", "ca_angle" } },
        { "sec_crossfilter", { "crossfilter_points_combo", "crossfilter_strength", "crossfilter_length" } },
        { "sec_flare", { "flare_strength", "flare_glow", "flare_starburst", "flare_streak_tint" } },
        { "sec_fog", { "fog_note", "fog_ambient", "fog_sun", "fog_lamps", "fog_range", "fog_water_mist", "mist_on" } },
        { "sec_pfog", { "pfog_quality_combo", "pfog_density", "pfog_billow" } },
        { "sec_skyfx", { "aurora_intensity", "star_count_combo", "meteors_enable" } },
        { "sec_shadow", { "shadow_detail_combo", "shadow_filter_combo", "shadow_res_scale_combo", "shadow_avatar_combo", "shadow_ssao",
                          "godrays_combo", "godrays_intensity" } },
        { "sec_perf", { "perf_farclip", "perf_volume_lod", "perf_max_complexity", "perf_max_nonimpostors" } },
        { "sec_camjoy", { "cam_joystick_avatar", "cam_joystick_build", "cam_auto_leveling", "cam_open_joystick" } },
    };
    for (const auto& [name, rows] : table)
        if (group == name)
            return &rows;
    return nullptr;
}
// Under More settings, before the rest: what is used more than its neighbors (Automatic exposure before the white points of
// the tone mappers not chosen).
inline const std::vector<const char*>* moreFirst(const std::string& group)
{
    static const std::vector<const char*> tone = { "tone_autoexposure", "tone_autoexp_coeff", "tone_autoexp_speed_error",
                                                   "tone_autoexp_speed_target", "tone_autoexp_sky" };
    return group == "sec_tone" ? &tone : nullptr;
}
// Under More settings, after the rest: a view for finding faults, not for the picture.
inline bool lastInMore(const char* name) { return name && std::string(name) == "pfog_debug_combo"; }

// A group's rows split as mainRows says: `names` are the rows' first controls' names, top then More settings (the catalog's
// split); out: the indices on top and under More settings.
inline void placeRows(const std::string& group, const std::vector<std::string>& names, size_t topCount, std::vector<size_t>& top,
                      std::vector<size_t>& more)
{
    top.clear();
    more.clear();
    const std::vector<const char*>* main = mainRows(group);
    if (!main)
    {
        for (size_t i = 0; i < names.size(); ++i)
            (i < topCount ? top : more).push_back(i);
        return;
    }
    std::vector<bool> used(names.size(), false);
    for (const char* n : *main)
        for (size_t i = 0; i < names.size(); ++i)
            if (!used[i] && names[i] == n)
            {
                top.push_back(i);
                used[i] = true;
                break;
            }
    if (const std::vector<const char*>* first = moreFirst(group))
        for (const char* n : *first)
            for (size_t i = 0; i < names.size(); ++i)
                if (!used[i] && names[i] == n)
                {
                    more.push_back(i);
                    used[i] = true;
                    break;
                }
    std::vector<size_t> last;
    for (size_t i = 0; i < names.size(); ++i)
        if (!used[i])
            (lastInMore(names[i].c_str()) ? last : more).push_back(i);
    more.insert(more.end(), last.begin(), last.end());
}

// Find's count above its results (board 37b): "1 setting", "7 settings".
inline std::string countWords(size_t n) { return std::to_string(n) + (n == 1 ? " setting" : " settings"); }

// A slider's fill (board 37): from the default's place to the value's, as left and width in % of the track.
struct Span
{
    float left = 0.f, width = 0.f;
};
inline Span fillSpan(float pos, float dflt)
{
    const auto c = [](float x) { return x < 0.f ? 0.f : (x > 1.f ? 1.f : x); };
    const float a = c(pos), b = c(dflt);
    return { (a < b ? a : b) * 100.f, (a < b ? b - a : a - b) * 100.f };
}

// Where a slider's fill starts: its default's place when that is inside the track (Exposure's 0 EV: the fill shows the change
// either way), else the left end (a default at an end is a level, as board 37's Strength at 100%: filled up to the value).
inline float fillAnchor(float dflt) { return dflt > 0.001f && dflt < 0.999f ? dflt : 0.f; }

inline double toPos(const Format& f, double v, double minV, double maxV)
{
    double lo = minV, hi = maxV, x = v;
    if (f.unit == Unit::EV && minV > 0.0 && maxV > minV && v > 0.0)
    {
        lo = std::log2(minV);
        hi = std::log2(maxV);
        x  = std::log2(v);
    }
    if (hi <= lo)
        return 0.0;
    const double p = (x - lo) / (hi - lo);
    return p < 0.0 ? 0.0 : (p > 1.0 ? 1.0 : p);
}
// The value at a slider's place 0..1, on the control's step `inc` (none for EV: its stops are the step).
inline double fromPos(const Format& f, double pos, double minV, double maxV, double inc)
{
    pos = pos < 0.0 ? 0.0 : (pos > 1.0 ? 1.0 : pos);
    double v;
    if (f.unit == Unit::EV && minV > 0.0 && maxV > minV)
        v = std::exp2(std::log2(minV) + pos * (std::log2(maxV) - std::log2(minV)));
    else
    {
        v = minV + pos * (maxV - minV);
        if (inc > 0.0)
            v = minV + std::round((v - minV) / inc) * inc;
    }
    return v < minV ? minV : (v > maxV ? maxV : v);
}
// A typed value, in the shown unit, as the control's value; false for anything that is not one number.
inline bool parseValue(const Format& f, const std::string& text, double& raw)
{
    double v = 0.0;
    if (!detail::number(text, v))
        return false;
    if (f.unit == Unit::EV)
        v = std::exp2(v);
    else if (f.unit == Unit::Percent)
        v /= 100.0;
    raw = v;
    return true;
}
// The ends of a slider whose direction needs words (board 37c).
struct Ends
{
    const char* low  = "";
    const char* high = "";
};
inline Ends endsOf(int widget)
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return {};
    if (const RowTip* t = rowTip(slpscat::kWidgets[widget].name); t && *t->low)
        return { t->low, t->high };
    return {};
}

// A value differs from another at the precision it is shown with.
inline bool differs(double a, double b, int decimals)
{
    const int d = decimals < 0 ? 0 : (decimals > 6 ? 6 : decimals);
    return std::fabs(a - b) >= 0.5 * std::pow(10.0, -d) * 0.999;
}

// ---- absent or greyed (rule 2.10) ----
struct Context
{
    bool hdr        = true;
    int  tonemapper = 0;                       // SlipstreamRenderTonemapType
    std::function<bool(const char*)> on;       // a boolean setting's value
};
enum class Shown
{
    Yes,
    Absent,   // it has no effect now, for anyone (a tone mapper not chosen, a switch in this window off)
    Disabled, // it waits for a setting elsewhere: greyed, `why` says which
};

namespace detail
{
// A tone mapper's own setting: its operator (SlipstreamRenderTonemapType), else -1.
inline int tonemapperOf(const char* name)
{
    static const std::pair<const char*, int> rows[] = {
        { "tone_aces_white", 2 }, { "tone_reinhard_white", 3 }, { "tone_filmic_white", 4 }, { "tone_agx_contrast", 6 }, { "tone_agx_white", 6 },
    };
    for (const auto& [n, type] : rows)
        if (is(name, n))
            return type;
    return -1;
}
// The setting is a switch in this window (some catalog check box is bound to it).
inline bool windowSwitch(const char* control)
{
    for (int i = 0; i < slpscat::kWidgetCount; ++i)
        if (slpscat::kWidgets[i].kind == slpscat::K_CHECK && is(slpscat::kWidgets[i].control, control))
            return true;
    return false;
}
inline std::string reasonFor(const char* control)
{
    if (is(control, "RenderHDREnabled"))
        return "Needs HDR and Emissive (Settings > Graphics)";
    return "Needs " + str(control) + " on";
}
} // namespace detail

inline Shown shown(int widget, const Context& c, std::string& why)
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return Shown::Absent;
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    if (const int type = detail::tonemapperOf(cw.name); type >= 0 && !(c.hdr && c.tonemapper == type))
        return Shown::Absent;
    const auto on = [&](const char* control) { return c.on ? c.on(control) : true; };
    const char* off = nullptr;
    if (cw.enabledControl && !on(cw.enabledControl))
        off = cw.enabledControl;
    else if (cw.disabledControl && on(cw.disabledControl))
        off = cw.disabledControl;
    if (!off)
        return Shown::Yes;
    if (detail::windowSwitch(off))
        return Shown::Absent;
    why = detail::reasonFor(off);
    return Shown::Disabled;
}

// The setting that makes a row absent because a switch of this window is off (Absent for a window switch), else "".
inline std::string absentVia(int widget, const Context& c)
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return std::string();
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    if (detail::tonemapperOf(cw.name) >= 0 && !(c.hdr && c.tonemapper == detail::tonemapperOf(cw.name)))
        return std::string();
    const auto on = [&](const char* control) { return c.on ? c.on(control) : true; };
    const char* off = nullptr;
    if (cw.enabledControl && !on(cw.enabledControl))
        off = cw.enabledControl;
    else if (cw.disabledControl && on(cw.disabledControl))
        off = cw.disabledControl;
    return off && detail::windowSwitch(off) ? std::string(off) : std::string();
}
// What a group with nothing that can apply waits for (rule 2.10): when every row of it (and its More settings) is absent for
// the one switch, that setting and "Needs depth of field" (the owning group's name); else none (the group stays as it is).
struct Need
{
    std::string control, text;
};
inline bool groupNeeds(const std::vector<int>& members, const Context& c, Need& out)
{
    std::string control;
    bool        any = false;
    std::vector<int> all;
    for (int m : members)
    {
        all.push_back(m);
        all.push_back(advancedOf(m));
    }
    for (int sec : all)
    {
        if (sec < 0)
            continue;
        for (const Line& l : linesOf(sec, !members.empty() && sec != members.front())) // (a secondary's switch is a row)
        {
            const std::string via = absentVia(l.widgets.front(), c);
            if (via.empty() || (any && via != control))
                return false;
            control = via;
            any     = true;
        }
    }
    if (!any)
        return false;
    for (int g = 0; g < slpscat::kSectionCount; ++g)
    {
        const int sw = switchOf(g);
        if (sw >= 0 && detail::is(slpscat::kWidgets[sw].control, control.c_str()))
        {
            std::string name = groupTitle(g);
            if (!name.empty() && name[0] >= 'A' && name[0] <= 'Z' && !(name.size() > 1 && name[1] >= 'A' && name[1] <= 'Z'))
                name[0] = char(name[0] - 'A' + 'a');
            out.control = control;
            out.text    = "Needs " + name;
            return true;
        }
    }
    return false;
}
// The look picker's words: the look's, or that none is saved (never the classic list's placeholder).
inline std::string lookCaption(const std::string& label, bool none) { return none ? "No saved looks" : label; }

// ---- folds and pins ----
// A group's head: open, it folds; folded, it opens and folds every other one but the pinned.
inline void toggleGroup(std::set<std::string>& open, const std::set<std::string>& pinned, const std::string& g)
{
    if (open.count(g))
    {
        open.erase(g);
        return;
    }
    std::set<std::string> keep;
    for (const std::string& o : open)
        if (pinned.count(o))
            keep.insert(o);
    keep.insert(g);
    open.swap(keep);
}
// The pin: pinned, a group stays open when another opens (pinning opens it).
inline void togglePin(std::set<std::string>& open, std::set<std::string>& pinned, const std::string& g)
{
    if (pinned.erase(g))
        return;
    pinned.insert(g);
    open.insert(g);
}
inline std::string encodePins(const std::set<std::string>& pins)
{
    std::string out;
    for (const std::string& p : pins)
        out += (out.empty() ? "" : ",") + p;
    return out;
}
inline std::set<std::string> decodePins(const std::string& line)
{
    std::set<std::string> out;
    size_t at = 0;
    while (at <= line.size())
    {
        const size_t end = line.find(',', at);
        const std::string p = line.substr(at, end == std::string::npos ? std::string::npos : end - at);
        if (!p.empty())
            out.insert(p);
        if (end == std::string::npos)
            break;
        at = end + 1;
    }
    return out;
}
// What a tab opens on: its pinned groups, else the first of its groups the catalog opens at first.
inline std::set<std::string> firstOpen(const std::string& page, const std::set<std::string>& pinned)
{
    std::set<std::string> out;
    const std::vector<int> groups = groupsOf(page);
    for (int s : groups)
        if (pinned.count(slpscat::kSections[s].name))
            out.insert(slpscat::kSections[s].name);
    if (!out.empty())
        return pinned; // (another tab's pins stay open there)
    for (int s : groups)
        if (slpscat::kSections[s].expanded)
        {
            out = pinned;
            out.insert(slpscat::kSections[s].name);
            return out;
        }
    return pinned;
}

// ---- grading without a master switch ----
struct Grade
{
    bool     colorGrade = false; // RenderColorGrade
    unsigned mask       = 0;     // LLPipeline::sGradeBypassMask (a set bit: that part bypassed)
};
inline bool gradingOn(const Grade& g, unsigned bit) { return g.colorGrade && (g.mask & bit) == 0; }
// The grading group `bit` switched `on` (`all`: every grading group's bit): grading turns on with the first group on (the
// others stay as they showed, off) and off with the last one off.
inline Grade switchGrading(Grade g, unsigned bit, bool on, unsigned all)
{
    if (on)
    {
        if (!g.colorGrade)
        {
            g.colorGrade = true;
            g.mask       = all & ~bit;
        }
        else
            g.mask &= ~bit;
        return g;
    }
    g.mask |= bit;
    if ((g.mask & all) == all)
        g.colorGrade = false;
    return g;
}

// ---- color wheels (board 37) ----
// A wheel's caption: Lift, Gamma and Gain are Shadows, Midtones and Highlights, as Split toning's three are called.
inline std::string wheelName(int widget)
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return std::string();
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    if (detail::is(cw.name, "wheel_lift"))
        return "Shadows";
    if (detail::is(cw.name, "wheel_gamma"))
        return "Midtones";
    if (detail::is(cw.name, "wheel_gain"))
        return "Highlights";
    return detail::str(cw.label);
}
// The old name of a wheel that was renamed ("" for the others): the tooltip gives it.
inline std::string wheelOldName(int widget)
{
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return std::string();
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    return detail::is(cw.name, "wheel_lift") || detail::is(cw.name, "wheel_gamma") || detail::is(cw.name, "wheel_gain") ? detail::str(cw.label) : std::string();
}
// The tint in words under a wheel: the hue's name and how far from the middle ("Blue 13%"); the middle is "None".
// `hueDeg` 0 is red, 120 green, 240 blue (slcolorwheelmodel.h); `fraction` is 0 at the middle, 1 at the rim.
inline std::string tintWords(double hueDeg, double fraction)
{
    const int percent = int(std::floor(std::min(std::max(fraction, 0.0), 1.0) * 100.0 + 0.5));
    if (percent < 1)
        return "None";
    double h = std::fmod(hueDeg, 360.0);
    if (h < 0.0)
        h += 360.0;
    const char* name = "Red";
    if (h >= 345.0)
        name = "Red";
    else if (h >= 300.0)
        name = "Magenta";
    else if (h >= 260.0)
        name = "Purple";
    else if (h >= 200.0)
        name = "Blue";
    else if (h >= 160.0)
        name = "Cyan";
    else if (h >= 70.0)
        name = "Green";
    else if (h >= 40.0)
        name = "Yellow";
    else if (h >= 15.0)
        name = "Orange";
    return std::string(name) + " " + std::to_string(percent) + "%";
}
// The height of a graph row's drawing, dp: the tone curve is the taller.
// The tip card of a drawing (a wheel, a graph) as camera mode's: one short sentence, then what each action does with a key
// chip each ("Drag", "Double-click"); `keys` holds the rows as "key\tline", one per line. Other controls: none (their
// catalog tip and named ends say enough).
struct Tip
{
    std::string what, keys;
};
inline Tip tipOf(int widget)
{
    Tip t;
    if (widget < 0 || widget >= slpscat::kWidgetCount)
        return t;
    const slpscat::Widget& cw = slpscat::kWidgets[widget];
    if (detail::is(cw.name, "tone_curve_graph"))
    {
        t.what = "The channel's tones, from dark to bright. The straight line changes nothing.";
        t.keys = "Drag\ta point; the end ones move only up and down\n"
                 "Double-click\tadd a point, or remove the one under the pointer";
    }
    else if (detail::is(cw.name, "split_tone_graph"))
    {
        t.what = "Which tones each tint reaches, in its color.";
        t.keys = "Drag\tthe middle handle: where shadows end and highlights begin\n"
                 "Drag\ta side handle: how far that tint reaches";
    }
    else if (cw.kind == slpscat::K_WHEEL)
    {
        const std::string tip = detail::str(cw.tip);
        const size_t      end = tip.find(". ");
        t.what = end == std::string::npos ? tip : tip.substr(0, end + 1);
        t.keys = "Drag\ttoward a color; farther out is stronger\nDouble-click\tno tint";
        if (!cw.lockMaster)
            t.keys += "\nDrag\tthe bar under it: brighter or darker";
    }
    return t;
}

inline int graphHeight(int widget)
{
    return widget >= 0 && widget < slpscat::kWidgetCount && detail::is(slpscat::kWidgets[widget].name, "tone_curve_graph") ? 150 : 96;
}

// ---- Find (board 37: typing replaces the tabs with the matching settings of every tab) ----
// A setting found: its place in the catalog's settings index, the group it is in (an Advanced section's is its base's, its
// More settings) and how well it matched (lower is better).
struct Found
{
    int setting = -1; // into slpscat::kSettings
    int group   = -1; // a base section
    int row     = -1; // into slpscat::kRows
    int rank    = 0;
};
inline std::string lower(std::string s)
{
    for (char& c : s)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return s;
}
// A section's group: itself, or the base section of an Advanced one.
inline int groupOf(int s)
{
    if (!isAdvanced(s))
        return s;
    const std::string name = slpscat::kSections[s].name;
    return sectionIndex(name.substr(0, name.size() - 4));
}
// The tab a section is on, or -1.
inline int tabOf(int s)
{
    if (s < 0 || s >= slpscat::kSectionCount)
        return -1;
    for (int t = 0; t < kTabCount; ++t)
        if (detail::is(slpscat::kSections[s].page, kTabs[t].page))
            return t;
    return -1;
}
// "Lens · Film grain": where a setting is, the tab then the group (the middle dot is UTF-8).
inline std::string placeOf(int section)
{
    int               t = -1;
    const GroupSpec*  g = nullptr;
    if (!placeOfSection(section, t, g))
        return groupTitle(groupOf(section));
    return std::string(kTabs[t].label) + " \xC2\xB7 " + groupLabel(*g);
}
// The settings whose name, or whose group's name, has every word of `text` in it (any case) -- "grain" reaches Film grain's
// rows though none says grain, as Sky's Find reaches a section by its title: a name that starts with the text first, then one that
// has the text in a row, then by the catalog's order; one result per row of the catalog (a vector's three parts are one).
inline std::vector<Found> findSettings(const std::string& text, size_t most = 40)
{
    std::vector<std::string> words;
    {
        const std::string t = lower(text);
        size_t            at = 0;
        while (at < t.size())
        {
            const size_t sp = t.find_first_of(" \t", at);
            const std::string w = t.substr(at, sp == std::string::npos ? std::string::npos : sp - at);
            if (!w.empty())
                words.push_back(w);
            if (sp == std::string::npos)
                break;
            at = sp + 1;
        }
    }
    std::vector<Found> out;
    if (words.empty())
        return out;
    const std::string whole = lower(text.substr(text.find_first_not_of(" \t") == std::string::npos ? 0 : text.find_first_not_of(" \t")));
    std::set<int>     rows;
    for (int i = 0; i < slpscat::kSettingCount; ++i)
    {
        const slpscat::Setting& st = slpscat::kSettings[i];
        const std::string       cap = lower(st.caption ? st.caption : "");
        if (st.section < 0 || st.section >= slpscat::kSectionCount)
            continue;
        int              ht = -1;
        const GroupSpec* hg = nullptr;
        // (its group's name and its own section's catalog name: "film grain" reaches Grain and sharpening's grain rows)
        const std::string hay = cap + " " + lower(placeOfSection(st.section, ht, hg) ? groupLabel(*hg) : groupTitle(groupOf(st.section))) + " " +
                                lower(groupTitle(groupOf(st.section)));
        bool all = true;
        for (const std::string& w : words)
            all = all && hay.find(w) != std::string::npos;
        if (!all || rows.count(st.row))
            continue;
        rows.insert(st.row);
        Found f;
        f.setting = i;
        f.group   = groupOf(st.section);
        f.row     = st.row;
        f.rank    = cap.compare(0, whole.size(), whole) == 0 ? 0 : (cap.find(whole) != std::string::npos ? 1 : 2);
        out.push_back(f);
    }
    std::stable_sort(out.begin(), out.end(), [](const Found& a, const Found& b) { return a.rank < b.rank; });
    if (out.size() > most)
        out.resize(most);
    return out;
}

// ---- Reset and the look ----
// The settings a group's Reset puts back: its section's and its More settings'.
inline std::vector<std::string> keysOf(int s)
{
    std::vector<std::string> out;
    for (int sec : { s, advancedOf(s) })
    {
        if (sec < 0 || sec >= slpscat::kSectionCount)
            continue;
        const slpscat::Section& x = slpscat::kSections[sec];
        for (int k = x.firstKey; k < x.firstKey + x.keyCount; ++k)
            out.push_back(slpscat::kSectionKeys[k]);
    }
    return out;
}
// The look row's caption: how many values changed since the look was saved ("" for none).
inline std::string changedCaption(int n) { return n <= 0 ? std::string() : std::to_string(n) + " changed"; }
} // namespace ssphoto
