// #703 Appearance's and Edit outfit's data models ("outfits", SSNewUIWindowDocs::kOutfitsRml; "outfitedit",
// kOutfitEditorRml): what each document binds and the one event each sends (window framework stage 2b, design 5.3), with
// the virtualised list both use. RmlUi only, no viewer code: the controllers (ssnewuioutfits.cpp) fill them from the
// viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind(), so the documents and both stay in step.
// The frame's variables (title, status, the menu, a question) are the framework's; the rules are ssnewuioutfitsmodel.h.
#pragma once

#include "ssnewuioutfitsmodel.h"
#include "ssnewuipartsbind.h"
#include "ssnewuiwinparts.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <algorithm>
#include <string>
#include <vector>

namespace ssoutfits
{
constexpr int kPool = 60; // row slots: the most a tall list shows

// A row slot of a list (the pool shows the visible part of a list of any length).
struct Row
{
    std::string label, word, meta, act1, act2, tip, id, twist;
    std::string deco = "none"; // a decorator is never empty ("decorator: ;" before a row is filled)
    int         indent = 0;
    float       top    = 0.f;
    bool        used = false, selected = false, header = false, tree = false;
    // Edit outfit's clothing (Bakes on Mesh layers): move one layer closer to / further from the body, as
    // classic's Edit Outfit arrows (LLAppearanceMgr::moveWearable); `layers` shows the pair, each greyed
    // when it cannot move that way (gAgentWearables.canMoveWearable).
    bool        layers = false, closer = false, further = false;
    // Appearance's Wearing (decision 37, board 45): a layer's caption, tint ("transparent" none), thumb ("none" its icon), the
    // alpha warning; a group's line folds (`open`)
    std::string sub, tint = "transparent", pic = "none";
    bool        tall = false, warn = false, open = true;
    // a layer hidden in your own view (its eye shut), its grip, and where a dragged one would land / the one dragged
    bool        hidden = false, grip = false, drop = false, lifted = false;
};

// A layer's row (Appearance's Wearing) is taller: its name over its caption.
template <> inline float lineHeight<Row>(const Row& r) { return r.header ? kHeadDp : r.tall ? kLayerDp : kRowDp; }

inline void registerRow(Rml::DataModelConstructor& m)
{
    if (auto r = m.RegisterStruct<Row>())
    {
        r.RegisterMember("label", &Row::label);
        r.RegisterMember("word", &Row::word);
        r.RegisterMember("meta", &Row::meta);
        r.RegisterMember("act1", &Row::act1);
        r.RegisterMember("act2", &Row::act2);
        r.RegisterMember("tip", &Row::tip);
        r.RegisterMember("id", &Row::id);
        r.RegisterMember("twist", &Row::twist);
        r.RegisterMember("deco", &Row::deco);
        r.RegisterMember("indent", &Row::indent);
        r.RegisterMember("top", &Row::top);
        r.RegisterMember("used", &Row::used);
        r.RegisterMember("selected", &Row::selected);
        r.RegisterMember("layers", &Row::layers);
        r.RegisterMember("closer", &Row::closer);
        r.RegisterMember("further", &Row::further);
        r.RegisterMember("header", &Row::header);
        r.RegisterMember("tree", &Row::tree);
        r.RegisterMember("sub", &Row::sub);
        r.RegisterMember("tint", &Row::tint);
        r.RegisterMember("pic", &Row::pic);
        r.RegisterMember("tall", &Row::tall);
        r.RegisterMember("warn", &Row::warn);
        r.RegisterMember("open", &Row::open);
        r.RegisterMember("hidden", &Row::hidden);
        r.RegisterMember("grip", &Row::grip);
        r.RegisterMember("drop", &Row::drop);
        r.RegisterMember("lifted", &Row::lifted);
    }
    m.RegisterArray<std::vector<Row>>();
}

// A virtualised list: every line built from the model (`all`), the pool showing the part in view.
struct ListView
{
    std::vector<Row> all;
    std::vector<Row> rows;
    SSNewUIScroll    scroll;
    std::string      selected; // the selected line's id ("" none)
    float            heightDp = 0.f;
    int              count    = 0;

    ListView() { rows.resize(kPool); }

    int indexOf(const std::string& id) const
    {
        if (id.empty())
            return -1;
        for (size_t i = 0; i < all.size(); ++i)
            if (!all[i].header && all[i].id == id)
                return int(i);
        return -1;
    }
    const Row* selectedRow() const
    {
        const int i = indexOf(selected);
        return i < 0 ? nullptr : &all[size_t(i)];
    }
    // The pool from the first line shown, at `height` dp; true when the thumb moved.
    bool fill(float height)
    {
        heightDp         = height;
        count            = int(all.size());
        const int  most  = lastFirst(all, height);
        const bool moved = scroll.update(count, std::max(1, count - most));
        const int  shown = std::min(kPool, fitFrom(all, scroll.first, height));
        float      top   = 0.f;
        for (int i = 0; i < kPool; ++i)
        {
            const int idx = scroll.first + i;
            Row&      r   = rows[size_t(i)];
            if (i < shown && idx < count)
            {
                r          = all[size_t(idx)];
                r.used     = true;
                r.top      = top;
                r.selected = !r.header && !selected.empty() && r.id == selected;
                top += lineHeight(r);
            }
            else
                r = Row();
        }
        return moved;
    }
    void reveal(int idx) { scroll.first = revealFirst(all, scroll.first, idx, heightDp > 0.f ? heightDp : 400.f); }
    // The next line that is not a group's line, `delta` lines on from the selected one (clamped).
    int step(int delta) const
    {
        if (all.empty())
            return -1;
        int at = indexOf(selected);
        if (at < 0)
            at = delta > 0 ? -1 : int(all.size());
        int target = std::clamp(at + delta, 0, int(all.size()) - 1);
        const int dir = delta >= 0 ? 1 : -1;
        while (target >= 0 && target < int(all.size()) && all[size_t(target)].header)
            target += dir;
        if (target < 0 || target >= int(all.size()))
        {
            target = std::clamp(at + delta, 0, int(all.size()) - 1);
            while (target >= 0 && target < int(all.size()) && all[size_t(target)].header)
                target -= dir;
        }
        return target >= 0 && target < int(all.size()) ? target : -1;
    }
};

// Appearance (the chooser): Outfits and Wearing.
struct View
{
    std::vector<std::string> views = { "Outfits", "Wearing" };
    int                      view  = 0;
    std::string              filter, filterHint, emptyText = "Loading...";
    ListView                 list;
    bool                     saveOn = false, asNewOn = true;
    std::string              saveTip, asNewTip;
    // Wearing's body line and bake line (decision 37)
    std::string              bodyName, bodyReads, bakeText, bakeBtn = "Rebake", bakeTip;
    bool                     bakeFailed = false;
};

// Edit outfit: the outfits (lib, list 0), what is worn (1), what can be added (2), and the outfit chosen in the
// tree (3, the Selected outfit section, shown between the tree and This outfit: choosing an outfit opens it there and
// wears nothing). The section's words come from the string table (the controller fills them; the lab its sample).
constexpr int kEditorLists = 4;
struct EditView
{
    ListView    lists[kEditorLists];
    std::string libFilter, libEmpty = "Loading...";
    std::string addFilter, addEmpty = "Loading...", addStatus;
    std::string curName = "Unsaved outfit", curState, saveTip, asNewTip, counts;
    bool        saveOn = false, asNewOn = true, undoOn = false;
    // the Selected outfit section: its title, the outfit's name and state, Wear outfit and Add items (each greyed
    // with its reason), what its list says while empty, its caption
    std::string selHead, selName, selState, selEmpty = "Loading...", selStatus;
    std::string selWear, selWearTip, selAdd, selAddTip;
    bool        selWearOn = false, selAddOn = false;
};

// Appearance's one event: ofev('name', ...). Its names: setView(view), scroll(wheel), press(slot, id), pick(slot, id),
// act(slot, id, which), listDown(), openEditor(), save(), saveAsNew(), rebake(), eye(slot, id).
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    registerRow(m);
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("views", &v.views));
    ok &= bool(m.Bind("view", &v.view));
    ok &= bool(m.Bind("filter", &v.filter));
    ok &= bool(m.Bind("filterHint", &v.filterHint));
    ok &= bool(m.Bind("rows", &v.list.rows));
    ok &= bool(m.Bind("count", &v.list.count));
    ok &= bool(m.Bind("emptyText", &v.emptyText));
    ok &= bool(m.Bind("thumbTop", &v.list.scroll.thumbTop));
    ok &= bool(m.Bind("thumbH", &v.list.scroll.thumbH));
    ok &= bool(m.Bind("saveOn", &v.saveOn));
    ok &= bool(m.Bind("saveTip", &v.saveTip));
    ok &= bool(m.Bind("asNewOn", &v.asNewOn));
    ok &= bool(m.Bind("asNewTip", &v.asNewTip));
    ok &= bool(m.Bind("bodyName", &v.bodyName));
    ok &= bool(m.Bind("bodyReads", &v.bodyReads));
    ok &= bool(m.Bind("bakeText", &v.bakeText));
    ok &= bool(m.Bind("bakeBtn", &v.bakeBtn));
    ok &= bool(m.Bind("bakeTip", &v.bakeTip));
    ok &= bool(m.Bind("bakeFailed", &v.bakeFailed));
    ok &= ssparts::bindEvent(m, "ofev", dispatch);
    return ok;
}

// Edit outfit's one event: oeev('name', list, ...). Its names: scroll(list, wheel), press(list, slot, id),
// pick(list, slot, id), act(list, slot, id, which), listDown(list), sectionMenu(list), newFolder(), newWearable(),
// addKind(choice), save(), saveAsNew(), undo(), wearOutfit(), addOutfit() (the Selected outfit's two buttons).
inline bool bind(Rml::DataModelConstructor& m, EditView& v, const ssparts::Dispatch& dispatch)
{
    registerRow(m);
    bool ok = true;
    ok &= bool(m.Bind("libRows", &v.lists[0].rows));
    ok &= bool(m.Bind("libCount", &v.lists[0].count));
    ok &= bool(m.Bind("libThumbTop", &v.lists[0].scroll.thumbTop));
    ok &= bool(m.Bind("libThumbH", &v.lists[0].scroll.thumbH));
    ok &= bool(m.Bind("wornRows", &v.lists[1].rows));
    ok &= bool(m.Bind("wornCount", &v.lists[1].count));
    ok &= bool(m.Bind("wornThumbTop", &v.lists[1].scroll.thumbTop));
    ok &= bool(m.Bind("wornThumbH", &v.lists[1].scroll.thumbH));
    ok &= bool(m.Bind("addRows", &v.lists[2].rows));
    ok &= bool(m.Bind("addCount", &v.lists[2].count));
    ok &= bool(m.Bind("addThumbTop", &v.lists[2].scroll.thumbTop));
    ok &= bool(m.Bind("addThumbH", &v.lists[2].scroll.thumbH));
    ok &= bool(m.Bind("libFilter", &v.libFilter));
    ok &= bool(m.Bind("libEmpty", &v.libEmpty));
    ok &= bool(m.Bind("addFilter", &v.addFilter));
    ok &= bool(m.Bind("addEmpty", &v.addEmpty));
    ok &= bool(m.Bind("addStatus", &v.addStatus));
    ok &= bool(m.Bind("curName", &v.curName));
    ok &= bool(m.Bind("curState", &v.curState));
    ok &= bool(m.Bind("saveOn", &v.saveOn));
    ok &= bool(m.Bind("saveTip", &v.saveTip));
    ok &= bool(m.Bind("asNewOn", &v.asNewOn));
    ok &= bool(m.Bind("asNewTip", &v.asNewTip));
    ok &= bool(m.Bind("undoOn", &v.undoOn));
    ok &= bool(m.Bind("counts", &v.counts));
    ok &= bool(m.Bind("selRows", &v.lists[3].rows));
    ok &= bool(m.Bind("selCount", &v.lists[3].count));
    ok &= bool(m.Bind("selThumbTop", &v.lists[3].scroll.thumbTop));
    ok &= bool(m.Bind("selThumbH", &v.lists[3].scroll.thumbH));
    ok &= bool(m.Bind("selHead", &v.selHead));
    ok &= bool(m.Bind("selName", &v.selName));
    ok &= bool(m.Bind("selState", &v.selState));
    ok &= bool(m.Bind("selEmpty", &v.selEmpty));
    ok &= bool(m.Bind("selStatus", &v.selStatus));
    ok &= bool(m.Bind("selWear", &v.selWear));
    ok &= bool(m.Bind("selWearTip", &v.selWearTip));
    ok &= bool(m.Bind("selAdd", &v.selAdd));
    ok &= bool(m.Bind("selAddTip", &v.selAddTip));
    ok &= bool(m.Bind("selWearOn", &v.selWearOn));
    ok &= bool(m.Bind("selAddOn", &v.selAddOn));
    ok &= ssparts::bindEvent(m, "oeev", dispatch);
    return ok;
}
} // namespace ssoutfits
