// #703 The Land window's data model ("landtools", SSNewUILandToolsDocs::kLandToolsRml; decision 30, boards 34 and 34b): what
// the document binds and the one event it sends. RmlUi only, no viewer code: the controller (ssnewuilandtools.cpp) fills
// it from the land model (sllandedit.h).
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <string>
#include <vector>

namespace sslandtools
{
// A tool (Select land | Terraform) or a brush (Create's shape grid, the same cells): its words and whether it is the chosen one.
struct Seg
{
    std::string label;
    std::string icon; // the brush's decorator ("llimage(NewUI_BrushRaise_Icon solid)"); empty for a tool
    bool        on = false;
    bool operator==(const Seg& o) const { return label == o.label && icon == o.icon && on == o.on; }
};

struct View
{
    // the two tools, and the line of what the pointer does under them
    std::vector<Seg> modes;
    bool             terraform = false;
    std::string      hint;
    // Terraform: whether the parcel lets you change its terrain (and the line that says so), the seven brushes, size and
    // strength as sliders (size 1 to 11 m; strength on classic's log scale, `strengthPos` its place 0 to 1) with their value
    // fields, the height field of Set height
    bool             allowed = false;
    std::string      allowLine, reasonLine; // refused: the line, then why in classic's words
    std::vector<Seg> brushes;
    bool             brushOpen = true, sizeOpen = true, heightOn = false;
    float            size = 2.f, strengthPos = 0.5f;
    std::string      sizeText, strengthText, heightText, brushNote;
    // Select land: the selection (area, parcel, owner) and what applies to it, Show owners and its legend
    bool             selected = false, selOpen = true, ownersOpen = true;
    std::string      areaLine, parcel, owner;
    bool             ownerLink = false;
    bool             canSubdivide = false, canJoin = false, canBuy = false, canAbandon = false;
    bool             showOwners = false;
    std::string      selNote;
    // the footer
    std::string      footer;
    // the label over the world: the brush's (verb, size and what holding does) or the dragged area's (area, extent); left /
    // top in px of the window's document
    bool             labelOn = false;
    std::string      labelMain, labelSub, labelX = "0px", labelY = "0px";
};

inline void registerTypes(Rml::DataModelConstructor& m)
{
    if (auto s = m.RegisterStruct<Seg>())
    {
        s.RegisterMember("label", &Seg::label);
        s.RegisterMember("icon", &Seg::icon);
        s.RegisterMember("on", &Seg::on);
    }
    m.RegisterArray<std::vector<Seg>>();
}

// The document's one event: ltev('name', ...): "body", "mode" (index: 0 Select land, 1 Terraform), "brush" (index), "fold"
// (group: 0 Brush, 1 Size and strength, 2 Selection, 3 Show owners), "brushSize" (the slider's value; "size" is reserved in RmlUi), "strength" (the slider's
// place), "field" (a number field left), "focus", "owner", "parcel", "about", "subdivide", "join", "buy", "abandon", "owners".
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    registerTypes(m);
    bool ok = true;
    ok &= bool(m.Bind("modes", &v.modes));
    ok &= bool(m.Bind("terraform", &v.terraform));
    ok &= bool(m.Bind("hint", &v.hint));
    ok &= bool(m.Bind("allowed", &v.allowed));
    ok &= bool(m.Bind("allowLine", &v.allowLine));
    ok &= bool(m.Bind("reasonLine", &v.reasonLine));
    ok &= bool(m.Bind("brushes", &v.brushes));
    ok &= bool(m.Bind("brushOpen", &v.brushOpen));
    ok &= bool(m.Bind("sizeOpen", &v.sizeOpen));
    ok &= bool(m.Bind("heightOn", &v.heightOn));
    ok &= bool(m.Bind("brushSize", &v.size));
    ok &= bool(m.Bind("strengthPos", &v.strengthPos));
    ok &= bool(m.Bind("sizeText", &v.sizeText));
    ok &= bool(m.Bind("strengthText", &v.strengthText));
    ok &= bool(m.Bind("heightText", &v.heightText));
    ok &= bool(m.Bind("brushNote", &v.brushNote));
    ok &= bool(m.Bind("selected", &v.selected));
    ok &= bool(m.Bind("selOpen", &v.selOpen));
    ok &= bool(m.Bind("ownersOpen", &v.ownersOpen));
    ok &= bool(m.Bind("areaLine", &v.areaLine));
    ok &= bool(m.Bind("parcel", &v.parcel));
    ok &= bool(m.Bind("owner", &v.owner));
    ok &= bool(m.Bind("ownerLink", &v.ownerLink));
    ok &= bool(m.Bind("canSubdivide", &v.canSubdivide));
    ok &= bool(m.Bind("canJoin", &v.canJoin));
    ok &= bool(m.Bind("canBuy", &v.canBuy));
    ok &= bool(m.Bind("canAbandon", &v.canAbandon));
    ok &= bool(m.Bind("showOwners", &v.showOwners));
    ok &= bool(m.Bind("selNote", &v.selNote));
    ok &= bool(m.Bind("footer", &v.footer));
    ok &= bool(m.Bind("labelOn", &v.labelOn));
    ok &= bool(m.Bind("labelMain", &v.labelMain));
    ok &= bool(m.Bind("labelSub", &v.labelSub));
    ok &= bool(m.Bind("labelX", &v.labelX));
    ok &= bool(m.Bind("labelY", &v.labelY));
    ok &= ssparts::bindEvent(m, "ltev", dispatch);
    return ok;
}
} // namespace sslandtools
