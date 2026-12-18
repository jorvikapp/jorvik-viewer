// #703 Photo Studio's data model ("photostudio", SSNewUIPhotoStudioDocs::kPhotoStudioPanelRml and the window's chrome;
// decision 31, boards 37 to 37c): what the document binds and the one event it sends. RmlUi only, no viewer code: the
// contents' controller (ssnewuiphotostudiopanel.cpp) fills it
// from the shared core (slphotostudio.h), the shared section pages and the rules (ssnewuiphotostudiorules.h).
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <string>
#include <vector>

namespace ssphotov
{
// A tab: its word and whether it shows.
struct Tab
{
    std::string label;
    bool        on = false;
    std::string tip;
    bool operator==(const Tab& o) const { return label == o.label && on == o.on && tip == o.tip; }
};

// A saved camera setup on camera mode's Camera presets tab: its name; armed: its x was pressed once (a second deletes it).
struct CamSetup
{
    std::string label;
    bool        armed = false;
    bool operator==(const CamSetup& o) const { return label == o.label && armed == o.armed; }
};

// A button of a row of buttons, or a number of a row of numbers (a vector's parts).
struct Part
{
    std::string label, text, fid; // a button's words; a number's text and its field's element id
    bool operator==(const Part& o) const { return label == o.label && text == o.text && fid == o.fid; }
};

// A tip card's action row: the key chip ("Drag") and what it does.
struct TipKey
{
    std::string key, line;
    bool        more = false; // (not the first row: closer to the one above)
    bool operator==(const TipKey& o) const { return key == o.key && line == o.line && more == o.more; }
};

// One of a row's color wheels: its caption, the tint in words, the level bar under it (none on a tint wheel); the level's
// number shows only while it is dragged. `fid` is the wheel's drawing's element id.
struct Wheel
{
    std::string label, tip, keys, words, level, fid; // keys: the tip card's action rows ("Drag\tline\n...", ssphoto::tipOf)
    float       pos = 0.f; // the level bar's place 0..1
    bool        hasLevel = true, dragging = false, changed = false;
    bool operator==(const Wheel& o) const
    {
        return label == o.label && tip == o.tip && keys == o.keys && words == o.words && level == o.level && fid == o.fid && pos == o.pos &&
               hasLevel == o.hasLevel && dragging == o.dragging && changed == o.changed;
    }
};

// A control of an effect's settings row, as the Effects page gives it: `kind` 0 text, 1 slider, 2 number, 3 switch,
// 4 dropdown, 5 button, 6 swatch (slphotostudiopage.h's widget kinds).
struct EffW
{
    int         kind = 0;
    std::string label, value, fid, colour;
    float       pos = 0.f;
    bool        on = false, enabled = true;
    bool operator==(const EffW& o) const
    {
        return kind == o.kind && label == o.label && value == o.value && fid == o.fid && colour == o.colour && pos == o.pos && on == o.on &&
               enabled == o.enabled;
    }
};

// A row of the Effects tab (board 37b): `role` 0 Run effects (on), 1 the preset (label its name; its tools in its menu),
// 3 the preset's status, 4 an effect in run order (on: its switch; selected; ms its cost), 5 an effect that did not compile,
// 6 the selected effect's title (parts: its Reset), 7 a message (the compiler's too), 8 a settings category, 9 a setting
// (`w`), 10 the list's heading "In this order" (open), 11 the list's total (label how many run, ms what they cost).
struct EffRow
{
    int         id = 0, role = 0; // the page's row (the events' argument)
    std::string label, ms, colour, place, fid;
    bool        on = false, selected = false, open = true, enabled = true, dragging = false;
    std::vector<Part> parts;
    std::vector<EffW> w;
    bool operator==(const EffRow& o) const
    {
        return id == o.id && role == o.role && label == o.label && ms == o.ms && colour == o.colour && place == o.place && fid == o.fid &&
               on == o.on && selected == o.selected && open == o.open && enabled == o.enabled && dragging == o.dragging && parts == o.parts &&
               w == o.w;
    }
};

// A row of a group. `kind`: 0 slider, 1 switch, 2 dropdown (its parts: a Presets button), 3 numbers, 4 color, 5 buttons,
// 6 note, 7 color wheels, 8 a graph (the tone curve, the split-tone bands: a drawing, `fid` its element, `height` dp).
struct Line
{
    int         id   = 0; // the controller's (the event's argument)
    int         kind = 0;
    std::string label, value, fid;     // its caption; its value as shown (a slider's field, a dropdown's choice); the field's id
    std::string tip, why;              // the catalog's tooltip; greyed: the reason
    std::string keys;                  // the tip card's action rows ("Drag\tline\n...", ssphoto::tipOf), "" none
    std::string low, high;             // a slider's named ends ("" none)
    std::string color = "#000000";     // a swatch's
    std::string dflt;                  // the dot's tooltip: the default it gives back
    std::string place;                 // a Find result's: where it is ("Lens \xC2\xB7 Film grain")
    float       pos = 0.f;             // a slider's place 0..1
    float       fl = 0.f, fw = 0.f;    // its fill, from the default's place to the value's, in % of the track
    bool        on = false, changed = false, enabled = true, lit = false; // lit: its color picker is open
    int         height = 0;            // a graph's, dp
    std::vector<Part> parts;
    std::vector<Wheel> wheels;
    bool operator==(const Line& o) const
    {
        return id == o.id && kind == o.kind && label == o.label && value == o.value && fid == o.fid && tip == o.tip && keys == o.keys && why == o.why &&
               low == o.low && high == o.high && color == o.color && dflt == o.dflt && place == o.place && pos == o.pos && fl == o.fl && fw == o.fw && on == o.on && changed == o.changed && lit == o.lit &&
               enabled == o.enabled && height == o.height && parts == o.parts && wheels == o.wheels;
    }
};

// A group: a catalog section, its More settings the Advanced section's rows.
struct Group
{
    int         id = 0;
    std::string title;
    bool        open = false, pinned = false, changed = false;
    bool        hasSwitch = false, on = true, switchEnabled = true;
    std::string switchTip;
    std::string tip;                   // what the group does: its heading's card
    bool        hasMore = false, more = false;
    std::string empty;                 // open with nothing to show now: why
    std::string need, needControl;     // every row waits for a switch elsewhere: "Needs depth of field", and its setting
    std::vector<Line> lines, extra;    // its rows; More settings' rows
    bool operator==(const Group& o) const
    {
        return id == o.id && title == o.title && open == o.open && pinned == o.pinned && changed == o.changed && hasSwitch == o.hasSwitch &&
               on == o.on && switchEnabled == o.switchEnabled && switchTip == o.switchTip && tip == o.tip && hasMore == o.hasMore && more == o.more &&
               empty == o.empty && need == o.need && needControl == o.needControl && lines == o.lines && extra == o.extra;
    }
};

struct View
{
    // the header's pills (rule 6.4)
    bool skyFrozen = false, focusLocked = false;
    // the look row
    std::string look, changedText;
    bool        lookNone = false; // no look saved: the picker says so in the muted color
    bool        compare = false;
    // the Find row: what is typed (two ways), the results while it holds text (the tabs wait), the Scopes card shown
    std::string        findText, findNote; // findNote: why there is no result
    bool               finding = false, scopesOn = false;
    std::vector<Line>  found;
    // the Effects tab: the page's rows, what the effects cost in all; Find's effects (their switches, the selected one's settings)
    std::vector<EffRow> effects, foundFx;
    std::string         effTotal;
    bool                effectsTab = false;
    // the tabs and the page
    std::vector<Tab>   tabs;
    int                tab = 0;
    std::vector<Group> groups;
    std::string        pageNote; // a tab with no groups here yet (Effects): what to use
    std::string        hostTab;  // the host's own tab shown (its id), "" on a shared one: the host fills #pshost
    // camera mode's Camera presets tab: the view chosen, the saved camera setups, the name the next one saves under
    std::string           camView, camSetupName;
    std::vector<CamSetup> camSetups;
    // the footer
    bool canUndo = false, canRedo = false, canRevert = false;
    bool canSave = false; // the look has changes to save (as Settings' Apply)
    // the tip card (as the Edit window's)
    std::string tip, tipWhat, tipLow, tipHigh;
    std::vector<TipKey> tipKeys; // its action rows, a key chip each (camera mode's card)
};

inline void registerTypes(Rml::DataModelConstructor& m)
{
    if (auto s = m.RegisterStruct<TipKey>())
    {
        s.RegisterMember("key", &TipKey::key);
        s.RegisterMember("line", &TipKey::line);
        s.RegisterMember("more", &TipKey::more);
    }
    m.RegisterArray<std::vector<TipKey>>();
    if (auto s = m.RegisterStruct<Tab>())
    {
        s.RegisterMember("label", &Tab::label);
        s.RegisterMember("on", &Tab::on);
        s.RegisterMember("tip", &Tab::tip);
    }
    m.RegisterArray<std::vector<Tab>>();
    if (auto s = m.RegisterStruct<CamSetup>())
    {
        s.RegisterMember("label", &CamSetup::label);
        s.RegisterMember("armed", &CamSetup::armed);
    }
    m.RegisterArray<std::vector<CamSetup>>();
    if (auto s = m.RegisterStruct<Part>())
    {
        s.RegisterMember("label", &Part::label);
        s.RegisterMember("text", &Part::text);
        s.RegisterMember("fid", &Part::fid);
    }
    m.RegisterArray<std::vector<Part>>();
    if (auto s = m.RegisterStruct<EffW>())
    {
        s.RegisterMember("kind", &EffW::kind);
        s.RegisterMember("label", &EffW::label);
        s.RegisterMember("value", &EffW::value);
        s.RegisterMember("fid", &EffW::fid);
        s.RegisterMember("colour", &EffW::colour);
        s.RegisterMember("pos", &EffW::pos);
        s.RegisterMember("on", &EffW::on);
        s.RegisterMember("enabled", &EffW::enabled);
    }
    m.RegisterArray<std::vector<EffW>>();
    if (auto s = m.RegisterStruct<EffRow>())
    {
        s.RegisterMember("id", &EffRow::id);
        s.RegisterMember("role", &EffRow::role);
        s.RegisterMember("label", &EffRow::label);
        s.RegisterMember("ms", &EffRow::ms);
        s.RegisterMember("colour", &EffRow::colour);
        s.RegisterMember("place", &EffRow::place);
        s.RegisterMember("fid", &EffRow::fid);
        s.RegisterMember("on", &EffRow::on);
        s.RegisterMember("selected", &EffRow::selected);
        s.RegisterMember("open", &EffRow::open);
        s.RegisterMember("enabled", &EffRow::enabled);
        s.RegisterMember("dragging", &EffRow::dragging);
        s.RegisterMember("parts", &EffRow::parts);
        s.RegisterMember("w", &EffRow::w);
    }
    m.RegisterArray<std::vector<EffRow>>();
    if (auto s = m.RegisterStruct<Wheel>())
    {
        s.RegisterMember("label", &Wheel::label);
        s.RegisterMember("tip", &Wheel::tip);
        s.RegisterMember("keys", &Wheel::keys);
        s.RegisterMember("words", &Wheel::words);
        s.RegisterMember("level", &Wheel::level);
        s.RegisterMember("fid", &Wheel::fid);
        s.RegisterMember("pos", &Wheel::pos);
        s.RegisterMember("hasLevel", &Wheel::hasLevel);
        s.RegisterMember("dragging", &Wheel::dragging);
        s.RegisterMember("changed", &Wheel::changed);
    }
    m.RegisterArray<std::vector<Wheel>>();
    if (auto s = m.RegisterStruct<Line>())
    {
        s.RegisterMember("id", &Line::id);
        s.RegisterMember("kind", &Line::kind);
        s.RegisterMember("label", &Line::label);
        s.RegisterMember("value", &Line::value);
        s.RegisterMember("fid", &Line::fid);
        s.RegisterMember("tip", &Line::tip);
        s.RegisterMember("keys", &Line::keys);
        s.RegisterMember("why", &Line::why);
        s.RegisterMember("low", &Line::low);
        s.RegisterMember("high", &Line::high);
        s.RegisterMember("color", &Line::color);
        s.RegisterMember("dflt", &Line::dflt);
        s.RegisterMember("place", &Line::place);
        s.RegisterMember("pos", &Line::pos);
        s.RegisterMember("fl", &Line::fl);
        s.RegisterMember("fw", &Line::fw);
        s.RegisterMember("on", &Line::on);
        s.RegisterMember("changed", &Line::changed);
        s.RegisterMember("enabled", &Line::enabled);
        s.RegisterMember("lit", &Line::lit);
        s.RegisterMember("height", &Line::height);
        s.RegisterMember("parts", &Line::parts);
        s.RegisterMember("wheels", &Line::wheels);
    }
    m.RegisterArray<std::vector<Line>>();
    if (auto s = m.RegisterStruct<Group>())
    {
        s.RegisterMember("id", &Group::id);
        s.RegisterMember("title", &Group::title);
        s.RegisterMember("open", &Group::open);
        s.RegisterMember("pinned", &Group::pinned);
        s.RegisterMember("changed", &Group::changed);
        s.RegisterMember("hasSwitch", &Group::hasSwitch);
        s.RegisterMember("on", &Group::on);
        s.RegisterMember("switchEnabled", &Group::switchEnabled);
        s.RegisterMember("switchTip", &Group::switchTip);
        s.RegisterMember("tip", &Group::tip);
        s.RegisterMember("hasMore", &Group::hasMore);
        s.RegisterMember("more", &Group::more);
        s.RegisterMember("empty", &Group::empty);
        s.RegisterMember("need", &Group::need);
        s.RegisterMember("lines", &Group::lines);
        s.RegisterMember("extra", &Group::extra);
    }
    m.RegisterArray<std::vector<Group>>();
}

// The document's one event: psev('name', ...): "body", "tab" (index), "look" (the look picker), "compare", "fold" (group id),
// "pin" (group id), "switch" (group id), "reset" (group id), "more" (group id), "pos" (line id, the slider's place), "grab"
// (line id: a slider pressed), "let" (a slider let go), "focus" (a field took the keyboard), "field" (line id: a value typed),
// "part" (line id, part index: a number typed), "toggle" (line id), "choose" (line id: its dropdown), "button" (line id,
// part index), "color" (line id), "dflt" (line id: the dot gives the default back), "undo", "redo", "revert", "saveas",
// "save", "turnon" (group id: turn on the switch its rows wait for), "classic" (the Effects tab's way to the classic window), "plot" (line id, wheel index: the pointer went down on a
// wheel's face or a graph), "plotdbl" (the same, double-clicked), "wgrab" / "wlet" (line id, wheel index: its level bar
// taken, let go), "wpos" (line id, wheel index, the bar's place), "presets" (line id: the tone curve's Presets menu), "scopes" (the Scopes card shows or goes), and the Effects tab's: "efpress" (row, widget), "efbtn" (row, button), "efsel" (row: an
// effect chosen), "efpos" (row, widget, the slider's place), "eftext" (row, widget: a typed value or name), "efchoose" (row,
// widget: its dropdown), "efcolor" (row, widget: its swatch), "efgrip" (row: an effect taken by its grip to move it).
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    registerTypes(m);
    bool ok = true;
    ok &= bool(m.Bind("skyFrozen", &v.skyFrozen));
    ok &= bool(m.Bind("focusLocked", &v.focusLocked));
    ok &= bool(m.Bind("look", &v.look));
    ok &= bool(m.Bind("lookNone", &v.lookNone));
    ok &= bool(m.Bind("changedText", &v.changedText));
    ok &= bool(m.Bind("compare", &v.compare));
    ok &= bool(m.Bind("findText", &v.findText));
    ok &= bool(m.Bind("findNote", &v.findNote));
    ok &= bool(m.Bind("finding", &v.finding));
    ok &= bool(m.Bind("scopesOn", &v.scopesOn));
    ok &= bool(m.Bind("found", &v.found));
    ok &= bool(m.Bind("effects", &v.effects));
    ok &= bool(m.Bind("foundFx", &v.foundFx));
    ok &= bool(m.Bind("effTotal", &v.effTotal));
    ok &= bool(m.Bind("effectsTab", &v.effectsTab));
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("groups", &v.groups));
    ok &= bool(m.Bind("pageNote", &v.pageNote));
    ok &= bool(m.Bind("hostTab", &v.hostTab));
    ok &= bool(m.Bind("camView", &v.camView));
    ok &= bool(m.Bind("camSetupName", &v.camSetupName));
    ok &= bool(m.Bind("camSetups", &v.camSetups));
    ok &= bool(m.Bind("canUndo", &v.canUndo));
    ok &= bool(m.Bind("canRedo", &v.canRedo));
    ok &= bool(m.Bind("canRevert", &v.canRevert));
    ok &= bool(m.Bind("canSave", &v.canSave));
    ok &= bool(m.Bind("tip", &v.tip));
    ok &= bool(m.Bind("tipWhat", &v.tipWhat));
    ok &= bool(m.Bind("tipLow", &v.tipLow));
    ok &= bool(m.Bind("tipHigh", &v.tipHigh));
    ok &= bool(m.Bind("tipKeys", &v.tipKeys));
    ok &= ssparts::bindEvent(m, "psev", dispatch);
    return ok;
}
} // namespace ssphotov
