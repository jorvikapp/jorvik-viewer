// #703 The item Properties window's data model ("iprops", SSNewUIItemPropsDocs::kItemPropsRml; boards 39 and 39b): what the
// document binds and the one event it sends. RmlUi only, no viewer code: the controller (ssnewuiitemprops.cpp) fills it from
// the items through the rules (ssnewuiitempropsrules.h).
#pragma once

#include "ssnewuipartsbind.h"
#include "ssnewuiitempropsrules.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <string>
#include <vector>

namespace ssipropsv
{
// A box of the grid or a switch: on, mixed (the kit's dash / centered knob), whether a click changes it; its tooltip.
struct Cell
{
    bool        on = false, mixed = false, enabled = false;
    std::string tip;
    bool operator==(const Cell& o) const { return on == o.on && mixed == o.mixed && enabled == o.enabled && tip == o.tip; }
};

// A segment of Sell (Original, Copy, Contents): its words, chosen, whether it can be chosen, its value (SaleKind).
struct Seg
{
    std::string label, tip;
    bool        on = false, enabled = false;
    int         kind = 0;
    bool operator==(const Seg& o) const { return label == o.label && tip == o.tip && on == o.on && enabled == o.enabled && kind == o.kind; }
};

struct View
{
    bool        multi = false;
    std::string note;                        // several items: who a change skips (one line at the top)
    std::string error;                       // a name or price that was not taken, or a failed change
    // one item: the picture, its name, its description
    std::string pic = "none";                // the thumbnail's decorator (llphoto('<source>')), "none" while there is none
    bool        picOn = false, thumbEdit = false;
    std::string name, desc, descHint = "Description";
    bool        nameEdit = false, descEdit = false;
    // the values
    std::string kind, creator, owner, acquired, key, keyLabel = "Key", copyLabel = "Copy", copyTip;
    bool        creatorLink = false, ownerLink = false;
    bool        expShown = false, expLink = false; // a script: its experience (a link to the experience's profile)
    std::string experience;
    std::vector<std::string> masks;          // DebugPermissions on: B / O / G / E / N, as classic's panel
    // Permissions
    bool        permOpen = true, permsShown = false, shareShown = false;
    Cell        share, anyone;
    bool        anyoneWords = false;         // "Anyone can copy this" after the switch (on, one value)
    bool        shareMixedWord = false, anyoneMixedWord = false;
    std::vector<Cell> you, next;             // Modify, Copy, Transfer
    std::string nextText;
    // Selling
    bool        saleOpen = true;
    Cell        forSale;
    bool        forSaleMixedWord = false;
    std::vector<Seg> sell;
    bool        sellMixed = false, saleEdit = false;
    std::string price, priceHint, priceTip;
    std::string saleWarn;
    bool        rezNote = false;
};

// The document's one event: itev('name', ...): "name" / "desc" / "price" (a field left), "focus" (a field taken),
// "share", "anyone", "next" (column), "forSale", "sell" (kind), "fold" (0 Permissions, 1 Selling), "who" (0 creator,
// 1 owner, 2 the script's experience), "copy" (the key or keys), "thumb" (Change…).
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto c = m.RegisterStruct<Cell>())
    {
        c.RegisterMember("on", &Cell::on);
        c.RegisterMember("mixed", &Cell::mixed);
        c.RegisterMember("enabled", &Cell::enabled);
        c.RegisterMember("tip", &Cell::tip);
    }
    m.RegisterArray<std::vector<Cell>>();
    if (auto s = m.RegisterStruct<Seg>())
    {
        s.RegisterMember("label", &Seg::label);
        s.RegisterMember("tip", &Seg::tip);
        s.RegisterMember("on", &Seg::on);
        s.RegisterMember("enabled", &Seg::enabled);
        s.RegisterMember("kind", &Seg::kind);
    }
    m.RegisterArray<std::vector<Seg>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("multi", &v.multi));
    ok &= bool(m.Bind("note", &v.note));
    ok &= bool(m.Bind("error", &v.error));
    ok &= bool(m.Bind("pic", &v.pic));
    ok &= bool(m.Bind("picOn", &v.picOn));
    ok &= bool(m.Bind("thumbEdit", &v.thumbEdit));
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("desc", &v.desc));
    ok &= bool(m.Bind("descHint", &v.descHint));
    ok &= bool(m.Bind("nameEdit", &v.nameEdit));
    ok &= bool(m.Bind("descEdit", &v.descEdit));
    ok &= bool(m.Bind("kind", &v.kind));
    ok &= bool(m.Bind("creator", &v.creator));
    ok &= bool(m.Bind("owner", &v.owner));
    ok &= bool(m.Bind("acquired", &v.acquired));
    ok &= bool(m.Bind("key", &v.key));
    ok &= bool(m.Bind("keyLabel", &v.keyLabel));
    ok &= bool(m.Bind("copyLabel", &v.copyLabel));
    ok &= bool(m.Bind("copyTip", &v.copyTip));
    ok &= bool(m.Bind("creatorLink", &v.creatorLink));
    ok &= bool(m.Bind("ownerLink", &v.ownerLink));
    ok &= bool(m.Bind("expShown", &v.expShown));
    ok &= bool(m.Bind("expLink", &v.expLink));
    ok &= bool(m.Bind("experience", &v.experience));
    ok &= bool(m.Bind("masks", &v.masks));
    ok &= bool(m.Bind("permOpen", &v.permOpen));
    ok &= bool(m.Bind("permsShown", &v.permsShown));
    ok &= bool(m.Bind("shareShown", &v.shareShown));
    ok &= bool(m.Bind("share", &v.share));
    ok &= bool(m.Bind("anyone", &v.anyone));
    ok &= bool(m.Bind("anyoneWords", &v.anyoneWords));
    ok &= bool(m.Bind("shareMixedWord", &v.shareMixedWord));
    ok &= bool(m.Bind("anyoneMixedWord", &v.anyoneMixedWord));
    ok &= bool(m.Bind("you", &v.you));
    ok &= bool(m.Bind("next", &v.next));
    ok &= bool(m.Bind("nextText", &v.nextText));
    ok &= bool(m.Bind("saleOpen", &v.saleOpen));
    ok &= bool(m.Bind("forSale", &v.forSale));
    ok &= bool(m.Bind("forSaleMixedWord", &v.forSaleMixedWord));
    ok &= bool(m.Bind("sell", &v.sell));
    ok &= bool(m.Bind("sellMixed", &v.sellMixed));
    ok &= bool(m.Bind("saleEdit", &v.saleEdit));
    ok &= bool(m.Bind("price", &v.price));
    ok &= bool(m.Bind("priceHint", &v.priceHint));
    ok &= bool(m.Bind("priceTip", &v.priceTip));
    ok &= bool(m.Bind("saleWarn", &v.saleWarn));
    ok &= bool(m.Bind("rezNote", &v.rezNote));
    ok &= ssparts::bindEvent(m, "itev", dispatch);
    return ok;
}
} // namespace ssipropsv
