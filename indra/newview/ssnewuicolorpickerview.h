// #703 The color picker's data model ("colorpick", SSNewUIColorPickerDocs::kColorPickerRml; proposal 35, boards 42 and
// 42b): what the document binds and the one event it sends. RmlUi only, no viewer code: the controller
// (ssnewuicolorpicker.cpp) fills it from the color being picked and classic's palette.
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <string>
#include <vector>

namespace sscolorv
{
// A saved color's slot: its color ("#rrggbb"), empty (drawn dashed), the one Now matches.
struct Slot
{
    std::string color;
    bool        empty = true, on = false;
    std::string tip, what, line; // the tip card's lines (tt, tw, tl)
    bool operator==(const Slot& o) const
    {
        return color == o.color && empty == o.empty && on == o.on && tip == o.tip && what == o.what && line == o.line;
    }
};

struct View
{
    // the square and the bar: the markers' places (percent of the box, as "37.5%"), the bar's gradient, the marker's fill
    std::string sqX = "0%", sqY = "0%", barY = "0%", bar = "none", now = "#ffffff", was = "#ffffff";
    // the typed fields (two-way: the controller reads what is typed) and the one that does not hold a color ("" none)
    std::string hex, r, g, b, h, s, l, opacityText, bad;
    bool        unit = false; // red, green and blue as 0-1 (else 0-255)
    std::string tab  = "hex"; // the number tab: hex, rgb or hsl
    // Opacity: only when the opener's color has one
    bool        opacityOn = false;
    float       opacity = 1.f;
    // Pick from world: its eyedropper on now
    bool        picking = false;
    // the saved colors and + Save
    std::vector<Slot> slots;
    bool        canSave = true;
    std::string saveTip;
    // the footer
    bool        preview = true;
    std::string previewLabel;
    // the tip card (camera mode's format): title, what, low/high, a key and a line
    std::string tip, tipWhat, tipLow, tipHigh, tipKey, tipLine;
};

inline void registerTypes(Rml::DataModelConstructor& m)
{
    if (auto s = m.RegisterStruct<Slot>())
    {
        s.RegisterMember("color", &Slot::color);
        s.RegisterMember("empty", &Slot::empty);
        s.RegisterMember("on", &Slot::on);
        s.RegisterMember("tip", &Slot::tip);
        s.RegisterMember("what", &Slot::what);
        s.RegisterMember("line", &Slot::line);
    }
    m.RegisterArray<std::vector<Slot>>();
}

// The document's one event: cpev('name', ...): "body", "sq" (pressed or dragged on the square), "sqKey" (a key on it),
// "bar", "barKey" (the lightness bar), "was" (back to the color it had), "copy" (the copy menu), "pick" (Pick from world),
// "tab" (hex, rgb or hsl), "unit" (0: 0-255, 1: 0-1), "opacity" (the slider's value, 0-100), "slot" (index: use it), "slotMenu" (index: the
// right-click menu), "drop" (index: Now dragged onto it), "save" (+ Save), "preview", "cancel", "choose".
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    registerTypes(m);
    bool ok = true;
    ok &= bool(m.Bind("sqX", &v.sqX));
    ok &= bool(m.Bind("sqY", &v.sqY));
    ok &= bool(m.Bind("barY", &v.barY));
    ok &= bool(m.Bind("bar", &v.bar));
    ok &= bool(m.Bind("now", &v.now));
    ok &= bool(m.Bind("was", &v.was));
    ok &= bool(m.Bind("hex", &v.hex));
    ok &= bool(m.Bind("r", &v.r));
    ok &= bool(m.Bind("g", &v.g));
    ok &= bool(m.Bind("b", &v.b));
    ok &= bool(m.Bind("h", &v.h));
    ok &= bool(m.Bind("s", &v.s));
    ok &= bool(m.Bind("l", &v.l));
    ok &= bool(m.Bind("opacityText", &v.opacityText));
    ok &= bool(m.Bind("bad", &v.bad));
    ok &= bool(m.Bind("unit", &v.unit));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("opacityOn", &v.opacityOn));
    ok &= bool(m.Bind("opacity", &v.opacity));
    ok &= bool(m.Bind("picking", &v.picking));
    ok &= bool(m.Bind("slots", &v.slots));
    ok &= bool(m.Bind("canSave", &v.canSave));
    ok &= bool(m.Bind("saveTip", &v.saveTip));
    ok &= bool(m.Bind("preview", &v.preview));
    ok &= bool(m.Bind("previewLabel", &v.previewLabel));
    ok &= bool(m.Bind("tip", &v.tip));
    ok &= bool(m.Bind("tipWhat", &v.tipWhat));
    ok &= bool(m.Bind("tipLow", &v.tipLow));
    ok &= bool(m.Bind("tipHigh", &v.tipHigh));
    ok &= bool(m.Bind("tipKey", &v.tipKey));
    ok &= bool(m.Bind("tipLine", &v.tipLine));
    ok &= ssparts::bindEvent(m, "cpev", dispatch);
    return ok;
}
} // namespace sscolorv
