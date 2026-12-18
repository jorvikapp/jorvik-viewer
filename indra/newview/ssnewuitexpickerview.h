// #703 The texture and material picker's data model ("texpick", SSNewUITexPickerDocs::kTexPickerRml; proposal 32, boards 38
// and 38b): what the document binds and the one event it sends. RmlUi only, no viewer code: the controller
// (ssnewuitexpicker.cpp) fills it from the inventory, the faces and the local files.
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <string>
#include <vector>

namespace sstexpickv
{
// A segment of the source control (Inventory | On disk | Bake), or one of Now's buttons (Default, Blank ...).
struct Seg
{
    std::string label, tip;
    bool        on = false, off = false;
    bool operator==(const Seg& o) const { return label == o.label && tip == o.tip && on == o.on && off == o.off; }
};
// A place above the folders (Recent, On this object, Favorites) or a folder of the tree: its icon's class, its name, its
// count ("" none), its depth and twist (folders), chosen.
struct Row
{
    std::string label, count, icon;
    int         depth = 0;
    bool        twisty = false, open = false, on = false;
    bool operator==(const Row& o) const
    {
        return label == o.label && count == o.count && icon == o.icon && depth == o.depth && twisty == o.twisty && open == o.open && on == o.on;
    }
};
// A tile of the grid, or a row of the list: the thumbnail's decorator ("none" while it loads, or a material's sphere),
// the name, its folder (search results, the list), on pointing its full name; Now marks what the faces have. A material
// with no picture of its own shows its base color texture, `tint` its base color factor (the decorator's image-color).
struct Tile
{
    std::string name, path, tip, pic = "none", tint = "#ffffff";
    bool        now = false, on = false, sphere = false;
    bool operator==(const Tile& o) const
    {
        return name == o.name && path == o.path && tip == o.tip && pic == o.pic && tint == o.tint && now == o.now && on == o.on && sphere == o.sphere;
    }
};

struct View
{
    bool             material = false; // the material picker (board 38b): spheres, its own words
    std::vector<Seg> sources;
    bool             pickShown = false, picking = false; // Pick from world, and its eyedropper on now
    std::string      restrict; // the permission filter's line at the top ("" none)
    // Now: what the faces have, and the slot's buttons
    std::string      nowName, nowSize, nowPic = "none", nowTint = "#ffffff";
    bool             nowEmpty = true;
    std::vector<Seg> quick;
    // Use a texture key (the ... menu's row): the key field under Now while it is open
    bool             keyOn = false;
    std::string      keyText, keyWhy;
    // search and the view
    std::string      query;
    bool             grid = true;
    // the left column: the places, then the folders (Inventory only)
    bool             side = true;
    std::vector<Row> places, tree;
    // the right column: where (the folder's path, or the search's count), the tiles, the More button, the detail line
    std::vector<std::string> crumbs;
    std::string      where, empty, more, detail;
    std::vector<Tile> tiles;
    // On disk: Add, Remove, Upload (on the chosen file)
    bool             disk = false, diskSel = false, diskUpload = false;
    // the footer
    bool             preview = true, previewOff = false, canChoose = false;
    bool             faces = true; // the choice goes on faces (Preview on the faces shows); not for a picture
    std::string      previewTip;
};

inline void registerTypes(Rml::DataModelConstructor& m)
{
    if (auto s = m.RegisterStruct<Seg>())
    {
        s.RegisterMember("label", &Seg::label);
        s.RegisterMember("tip", &Seg::tip);
        s.RegisterMember("on", &Seg::on);
        s.RegisterMember("off", &Seg::off);
    }
    m.RegisterArray<std::vector<Seg>>();
    if (auto r = m.RegisterStruct<Row>())
    {
        r.RegisterMember("label", &Row::label);
        r.RegisterMember("count", &Row::count);
        r.RegisterMember("icon", &Row::icon);
        r.RegisterMember("depth", &Row::depth);
        r.RegisterMember("twisty", &Row::twisty);
        r.RegisterMember("open", &Row::open);
        r.RegisterMember("on", &Row::on);
    }
    m.RegisterArray<std::vector<Row>>();
    if (auto t = m.RegisterStruct<Tile>())
    {
        t.RegisterMember("name", &Tile::name);
        t.RegisterMember("path", &Tile::path);
        t.RegisterMember("tip", &Tile::tip);
        t.RegisterMember("pic", &Tile::pic);
        t.RegisterMember("tint", &Tile::tint);
        t.RegisterMember("now", &Tile::now);
        t.RegisterMember("on", &Tile::on);
        t.RegisterMember("sphere", &Tile::sphere);
    }
    m.RegisterArray<std::vector<Tile>>();
    m.RegisterArray<std::vector<std::string>>();
}

// The document's one event: tpev('name', ...): "source" (index), "pick" (Pick from world), "quick" (index), "view" (0
// grid, 1 list), "place" (index), "twist" (tree row), "folder" (tree row), "crumb" (index), "tile" (index: chosen),
// "tileTwice" (index: chosen and Choose), "more", "preview", "cancel", "choose", "add", "remove", "upload", "keyUse",
// "keyClose".
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    registerTypes(m);
    bool ok = true;
    ok &= bool(m.Bind("material", &v.material));
    ok &= bool(m.Bind("sources", &v.sources));
    ok &= bool(m.Bind("pickShown", &v.pickShown));
    ok &= bool(m.Bind("picking", &v.picking));
    ok &= bool(m.Bind("restrict", &v.restrict));
    ok &= bool(m.Bind("nowName", &v.nowName));
    ok &= bool(m.Bind("nowSize", &v.nowSize));
    ok &= bool(m.Bind("nowPic", &v.nowPic));
    ok &= bool(m.Bind("nowTint", &v.nowTint));
    ok &= bool(m.Bind("nowEmpty", &v.nowEmpty));
    ok &= bool(m.Bind("quick", &v.quick));
    ok &= bool(m.Bind("keyOn", &v.keyOn));
    ok &= bool(m.Bind("keyText", &v.keyText));
    ok &= bool(m.Bind("keyWhy", &v.keyWhy));
    ok &= bool(m.Bind("query", &v.query));
    ok &= bool(m.Bind("grid", &v.grid));
    ok &= bool(m.Bind("side", &v.side));
    ok &= bool(m.Bind("places", &v.places));
    ok &= bool(m.Bind("tree", &v.tree));
    ok &= bool(m.Bind("crumbs", &v.crumbs));
    ok &= bool(m.Bind("where", &v.where));
    ok &= bool(m.Bind("empty", &v.empty));
    ok &= bool(m.Bind("more", &v.more));
    ok &= bool(m.Bind("detail", &v.detail));
    ok &= bool(m.Bind("tiles", &v.tiles));
    ok &= bool(m.Bind("disk", &v.disk));
    ok &= bool(m.Bind("diskSel", &v.diskSel));
    ok &= bool(m.Bind("diskUpload", &v.diskUpload));
    ok &= bool(m.Bind("preview", &v.preview));
    ok &= bool(m.Bind("previewOff", &v.previewOff));
    ok &= bool(m.Bind("faces", &v.faces));
    ok &= bool(m.Bind("canChoose", &v.canChoose));
    ok &= bool(m.Bind("previewTip", &v.previewTip));
    ok &= ssparts::bindEvent(m, "tpev", dispatch);
    return ok;
}
} // namespace sstexpickv
