// #703 The Edit window's data model ("edit", SSNewUIEditDocs::kEditRml; decision 29, board 33): what the document binds
// and the one event it sends. RmlUi only, no viewer code: the controller (ssnewuiedit.cpp) fills it from the selection
// through the shared object model (slobjectedit.h), the lab (rmluilab_newui.cpp) from board 33's sample, through the
// same bind().
#pragma once

#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Variant.h>

#include <string>
#include <vector>

namespace ssedit
{
// A tool or a tab: its words and whether it is the chosen one.
struct Seg
{
    std::string label;
    bool        on = false;
    std::string what, key, line; // the tool row's tip card (camera mode's format): what it does, its key, the line under it
};

// Create's shapes (board 33g): classic's fifteen, its picture (classic's own image) and name; `on` the one a click places.
struct ShapeV
{
    std::string label, icon;
    bool        on = false;
    bool operator==(const ShapeV& o) const { return label == o.label && icon == o.icon && on == o.on; }
};

// A step of the path to what is selected: the linkset, a link, the faces; `level` is what a click on it selects whole
// (0 the linkset, 1 the link), `cur` the last step, `sep` a › before it.
struct Crumb
{
    std::string label, tip;
    int         level = 0;
    bool        cur = false, sep = false;
};

// A Placement row: X, Y, Z as the cells show them, the unit at the row's end; `changed` carries the dot.
struct Cell
{
    std::string text;
    std::string id; // the cell's input ("ep-<row>-<axis>")
};
struct PlaceRow
{
    std::string       label, unit;
    std::vector<Cell> cells;
    bool              changed = false;
    bool              locked  = false; // read-only, `why` says why (classic enables each row on its own)
    std::string       why;
    std::string       tip; // the label's tooltip (Texture: the row media is drawn through)
    std::string       copyTip, pasteTip; // Object: the row's copy and paste buttons ("Copy position")
};

// A Shape row: a head over a two-column table ("Begin", "End"), a pair of fields, one field, or a choice.
enum RowKind : int
{
    Head   = 0,
    Pair   = 1,
    Single = 2,
    Choice = 3,
};
struct ShapeRow
{
    int         kind = Pair;
    std::string label;
    std::string a, b;     // the values (a head: its two column names)
    std::string ida, idb; // the inputs ("es-<field>")
    bool        readOnly = false;
};

// A Behaviour switch: on, off or mixed (the kit's mixed switch), and whether it can change.
struct Flag
{
    std::string label;
    bool        on = false, mixed = false, enabled = true;
};

// A permission cell (Move, Copy, Modify, Transfer): empty when it cannot apply (decision 29), else a checkbox.
struct PermCell
{
    bool show = false, on = false, mixed = false, enabled = false;
};

// A number field (Features, Texture): its input id ("ef-<field>", "et-<field>"), the text and whether it reads changed.
struct Num
{
    std::string label, id, text;
    std::string tip; // on hover, label and field (Density's unit)
    bool        changed = false;
};

// A map of the Texture tab's Material group (boards 33c, 33j): its thumbnail (`id`, the picker and the drop target),
// label and texture's name, a Tint where it has one, and Blinn-Phong's menu beside it (Bumpiness, Shininess, `menuId`).
// The PBR Metallic-roughness map carries Metallic and Roughness under it (`metalRough`).
struct TexMap
{
    std::string label, name, id, pic = "none", tint = "#ffffff", menuLabel, menu, menuId;
    bool        empty = true, tintOn = false, changed = false, metalRough = false;
    bool        picking = false; // the native picker is open for it (outlined, decision 32)
};

// A Content row (board 33e): Inventory's 22 dp row (its icon, the name, our own item's limits as Inventory's marks), and at
// its end the kind or, for a script, running / stopped.
struct ContentRow
{
    std::string name, kind, deco = "none";
    bool        selected = false, renaming = false, noCopy = false, noModify = false, noTransfer = false;
};
// The Content tab: New script and Permissions… first, Reset scripts as a link, the rows, the drop line; `line` is said
// instead of the list (several objects) or over it (loading, no modify); `footer` is the window's footer on this tab.
struct Content
{
    std::vector<ContentRow> rows;
    bool                    show = false, canNew = false, canPerms = false, canReset = false, canDrop = false;
    std::string             line, newWhy, dropWhy, footer;
};

// A Links row (board 33f): Inventory's 22 dp row with the link number, the name (… until it arrives; the description
// its tooltip) and the root's tag; `off` greys a link we may not modify.
struct LinkRow
{
    std::string number, name, tip;
    bool        root = false, selected = false, off = false;
};
// A face of the link (board 33f): its number, the base texture's thumbnail, the colour, PBR or Blinn-Phong, the alpha
// mode and the texture's (a PBR face: the material's) name.
struct FaceRow
{
    std::string number, pic = "none", colour = "#ffffff", type, alpha, texture;
    bool        empty = true, selected = false;
};
// The Links tab: the filtered links, the faces of one link under them; `footer` is the window's footer on this tab.
struct Links
{
    std::vector<LinkRow> rows;
    std::vector<FaceRow> faces;
    bool                 show = false, facesOn = false;
    std::string          count, faceLink, faceCount, footer;
};

struct View
{
    // the header's line under the title: the path to what is selected, then where it is ("link 2 of 3", "of 6")
    std::vector<Crumb> crumbs;
    std::string        where;
    // the tool row and Create beside it
    std::vector<Seg> tools;
    bool             creating = false;
    // Create (board 33g): the shapes, Keep Create on, Copy selection and its two options, the line under them, the footer
    std::vector<ShapeV> shapes;
    bool                keepCreate = false, copySel = false, copyCenter = false, copyRotate = false;
    std::string         createNote, createFoot;
    std::string         manyNote; // several objects: what typing a value does (board 33h)
    // the tool's options (rule 2.10: only what acts on it)
    bool        optGrid = false, optGridLink = false, optBoth = false, optStretch = false;
    std::string hint, gridMode;
    bool        both = false, stretch = false;
    // what a click selects: 0 Linkset, 1 Link (Edit linked), 2 Face (the Face tool); the arrows step links or faces
    int         scope = 0;
    bool        scopeSteps = false;
    // Grid options (board 40c) under the options line: the settings classic's Grid options window sets (GridResolution,
    // GridDrawSize, GridOpacity, GridSubUnit + GridSubdivision, SnapToMouseCursor, GridCrossSections), and Reference
    // mode's object
    bool        gridOpen = false, gridSub = false, gridMouse = false, gridCross = false, gridRefOn = false, gridPicking = false;
    std::string gridRes, gridSize, gridOpacityText, gridFinest, gridSnapNow, gridRefName;
    float       gridOpacity = 0.7f;
    int         gridStepAt = -1; // the step chip the step matches (-1 none)
    // the tip card (camera mode's format) for the grid control the pointer rests on: title, what, low/high, a key and a line
    std::string tip, tipWhat, tipLow, tipHigh, tipKey, tipLine;
    bool        canLink = false, canUnlink = false; // the header's Link / Unlink (classic's enableLinkObjects / enableUnlinkObjects)
    // the tabs and the page
    std::vector<Seg> tabs;
    int              tab = 1;
    bool             nothing = true;
    std::string      nothingText = "Nothing selected. Click an object in the world to edit it.";
    // Object: the groups, each folded or open and pinned open
    bool                  placeOpen = true, behaveOpen = true, shapeOpen = true;
    std::vector<PlaceRow> place;
    bool                  placeLocked = false, behaveLocked = false, shapeLocked = false;
    std::string           placeWhy, behaveWhy, shapeWhy;
    std::vector<Flag>     flags;
    bool                  shapeOn = false, sculpt = false, mesh = false;
    std::string           shapeType, hollow, hole;
    bool                  holeOn = false;
    std::vector<ShapeRow> shape;
    std::string           sculptText = "Sculpt map: change it in classic Edit";
    // General (board 33b): the untitled group, When clicked, Permissions, Sale and search
    std::string gName, gDesc, gWhy;
    bool        gNameRO = false;
    std::string creator, owner, group;
    bool        creatorLink = false, ownerLink = false, groupLink = false, groupChange = false, deed = false;
    Flag        share;
    std::string clickTo;
    bool        clickRO = false;
    bool        clickOpen = true, permOpen = true, saleOpen = true;
    std::string permOwner, permNext;
    std::vector<PermCell> anyone, nextOwner;
    Flag        forSale, search;
    std::string price, saleKind, saleWarn;
    bool        priceRO = false, kindRO = false;
    // Features (board 33d): Light, Flexible path, Reflection probe (each switched in its head), Physics, Animated mesh
    std::string featWhy;
    bool        featRO = false, physRO = false;
    bool        lightShown = false, lightOn = false, lightOpen = true;
    std::string lightColour = "#ffffff";
    std::vector<Num> lightNums, projNums;
    bool        projOn = false;
    std::string projText = "none", projPic = "none";
    bool        flexShown = false, flexOn = false, flexOpen = true;
    std::vector<Num> flexNums, forceNums;
    bool        probeShown = false, probeOn = false, probeOpen = true, probeBox = false, mirrors = false;
    std::vector<Num> probeNums;
    Flag        probeDynamic, probeMirror;
    std::string probeAmbNote; // why Ambiance shows nothing now (GI on, probes off), "" while it shows
    bool        physShown = false, physOpen = true;
    bool        physView  = false; // the physics shapes drawn while editing (ShowPhysicsShapeInEdit, classic's eye)
    std::string physShape, material;
    std::vector<Num> physNums;
    bool        animShown = false;
    Flag        animated;
    // Texture (boards 33c, 33j, 33k): Surface, Material (the PBR / Blinn-Phong switch), Placement, Media
    std::string texWhy;            // why the tab's fields are read-only (texRO)
    bool        texRO = false;
    bool        surfOpen = true, matOpen = true, tplOpen = true;
    bool        mediaOpen = true, mapsOpen = true;
    Num         glow;
    Flag        hideWater;
    std::string hideWaterWhy;
    bool        pbr = false;       // the switch reads PBR (else Blinn-Phong)
    std::string bpTip;             // the Blinn-Phong side's tooltip on a face with a PBR material: what its preview does
    std::vector<TexMap> bpMaps, pbrMaps;
    std::vector<Num>    bpNums, metalNums; // Glossiness and Environment (a specular map's); Metallic and Roughness
    Num         transp, cutoff;    // the side's transparency and alpha cutoff (cutoff only with Alpha mode Mask)
    std::string alphaMode, alphaWhy;
    bool        alphaRO = false, cutoffOn = false;
    Flag        fullbright, doubleSided;
    std::string matName, matPic = "none", matWhy; // matWhy: why several materials show as a count, and how to see one
    bool        matMixed = false, mapsShown = false;     // mapsShown: one material, its maps listed
    bool        matEmpty = true, matRO = false, pbrMapsOn = false, canSave = false, canEditMat = false;
    bool        matPicking = false; // the native picker is open for the material (outlined, decision 32)
    bool        pbrRO = false;     // the material's values are locked (classic: LLMaterialEditor::canModifyObjectsMaterial)
    std::string pbrWhy;
    bool        tplOn = false, mappingOn = false, syncOn = false, rpmOn = false, planarOn = false, alignOn = false;
    std::string mapping;
    Flag        sync, planar;
    std::vector<PlaceRow> tplace;
    Num         rpm;
    bool        hasMedia = false, mediaRO = false, canAddMedia = false;
    std::string mediaTitle, mediaUrl, mediaHow, mediaWhy;
    // the banner over the world while Blinn-Phong is previewed (top centre of the screen: left / top in px)
    bool        bannerOn = false;
    std::string bannerX = "0px", bannerY = "0px";
    // the selection line's face chips (several faces)
    // Content (board 33e)
    Content     content;
    // Links (board 33f): the filter's words, the two groups
    Links       linkset;
    std::string linkQuery;
    std::string contentQuery; // the Content filter's words
    std::string contentType = "All types"; // the Content type menu's label
    bool        contentTypeOn = false;      // a type filter is on (the label turns strong)
    bool        linksOpen = true, facesOpen = true;
    // the footer
    std::string impact, impactTip, changedText;   // impactTip: the land impact card (the region's weights, the parcel)
    bool        changedOn = false;
};

inline void registerTypes(Rml::DataModelConstructor& m)
{
    if (auto s = m.RegisterStruct<Seg>())
    {
        s.RegisterMember("label", &Seg::label);
        s.RegisterMember("on", &Seg::on);
        s.RegisterMember("what", &Seg::what);
        s.RegisterMember("key", &Seg::key);
        s.RegisterMember("line", &Seg::line);
    }
    if (auto s = m.RegisterStruct<Crumb>())
    {
        s.RegisterMember("label", &Crumb::label);
        s.RegisterMember("tip", &Crumb::tip);
        s.RegisterMember("level", &Crumb::level);
        s.RegisterMember("cur", &Crumb::cur);
        s.RegisterMember("sep", &Crumb::sep);
    }
    m.RegisterArray<std::vector<Crumb>>();
    m.RegisterArray<std::vector<Seg>>();
    if (auto s = m.RegisterStruct<ShapeV>())
    {
        s.RegisterMember("label", &ShapeV::label);
        s.RegisterMember("icon", &ShapeV::icon);
        s.RegisterMember("on", &ShapeV::on);
    }
    m.RegisterArray<std::vector<ShapeV>>();
    if (auto c = m.RegisterStruct<Cell>())
    {
        c.RegisterMember("text", &Cell::text);
        c.RegisterMember("id", &Cell::id);
    }
    m.RegisterArray<std::vector<Cell>>();
    if (auto r = m.RegisterStruct<PlaceRow>())
    {
        r.RegisterMember("label", &PlaceRow::label);
        r.RegisterMember("unit", &PlaceRow::unit);
        r.RegisterMember("cells", &PlaceRow::cells);
        r.RegisterMember("changed", &PlaceRow::changed);
        r.RegisterMember("locked", &PlaceRow::locked);
        r.RegisterMember("why", &PlaceRow::why);
        r.RegisterMember("tip", &PlaceRow::tip);
        r.RegisterMember("copyTip", &PlaceRow::copyTip);
        r.RegisterMember("pasteTip", &PlaceRow::pasteTip);
    }
    m.RegisterArray<std::vector<PlaceRow>>();
    if (auto r = m.RegisterStruct<ShapeRow>())
    {
        r.RegisterMember("kind", &ShapeRow::kind);
        r.RegisterMember("label", &ShapeRow::label);
        r.RegisterMember("a", &ShapeRow::a);
        r.RegisterMember("b", &ShapeRow::b);
        r.RegisterMember("ida", &ShapeRow::ida);
        r.RegisterMember("idb", &ShapeRow::idb);
        r.RegisterMember("readOnly", &ShapeRow::readOnly);
    }
    m.RegisterArray<std::vector<ShapeRow>>();
    if (auto f = m.RegisterStruct<Flag>())
    {
        f.RegisterMember("label", &Flag::label);
        f.RegisterMember("on", &Flag::on);
        f.RegisterMember("mixed", &Flag::mixed);
        f.RegisterMember("enabled", &Flag::enabled);
    }
    m.RegisterArray<std::vector<Flag>>();
    if (auto c = m.RegisterStruct<PermCell>())
    {
        c.RegisterMember("show", &PermCell::show);
        c.RegisterMember("on", &PermCell::on);
        c.RegisterMember("mixed", &PermCell::mixed);
        c.RegisterMember("enabled", &PermCell::enabled);
    }
    m.RegisterArray<std::vector<PermCell>>();
    if (auto n = m.RegisterStruct<Num>())
    {
        n.RegisterMember("label", &Num::label);
        n.RegisterMember("id", &Num::id);
        n.RegisterMember("text", &Num::text);
        n.RegisterMember("tip", &Num::tip);
        n.RegisterMember("changed", &Num::changed);
    }
    m.RegisterArray<std::vector<Num>>();
    if (auto x = m.RegisterStruct<TexMap>())
    {
        x.RegisterMember("label", &TexMap::label);
        x.RegisterMember("name", &TexMap::name);
        x.RegisterMember("id", &TexMap::id);
        x.RegisterMember("pic", &TexMap::pic);
        x.RegisterMember("tint", &TexMap::tint);
        x.RegisterMember("menuLabel", &TexMap::menuLabel);
        x.RegisterMember("menu", &TexMap::menu);
        x.RegisterMember("menuId", &TexMap::menuId);
        x.RegisterMember("empty", &TexMap::empty);
        x.RegisterMember("tintOn", &TexMap::tintOn);
        x.RegisterMember("changed", &TexMap::changed);
        x.RegisterMember("metalRough", &TexMap::metalRough);
        x.RegisterMember("picking", &TexMap::picking);
    }
    m.RegisterArray<std::vector<TexMap>>();
    if (auto r = m.RegisterStruct<ContentRow>())
    {
        r.RegisterMember("name", &ContentRow::name);
        r.RegisterMember("kind", &ContentRow::kind);
        r.RegisterMember("deco", &ContentRow::deco);
        r.RegisterMember("selected", &ContentRow::selected);
        r.RegisterMember("renaming", &ContentRow::renaming);
        r.RegisterMember("noCopy", &ContentRow::noCopy);
        r.RegisterMember("noModify", &ContentRow::noModify);
        r.RegisterMember("noTransfer", &ContentRow::noTransfer);
    }
    m.RegisterArray<std::vector<ContentRow>>();
    if (auto c = m.RegisterStruct<Content>())
    {
        c.RegisterMember("rows", &Content::rows);
        c.RegisterMember("show", &Content::show);
        c.RegisterMember("canNew", &Content::canNew);
        c.RegisterMember("canPerms", &Content::canPerms);
        c.RegisterMember("canReset", &Content::canReset);
        c.RegisterMember("canDrop", &Content::canDrop);
        c.RegisterMember("line", &Content::line);
        c.RegisterMember("newWhy", &Content::newWhy);
        c.RegisterMember("dropWhy", &Content::dropWhy);
        c.RegisterMember("footer", &Content::footer);
    }
    if (auto r = m.RegisterStruct<LinkRow>())
    {
        r.RegisterMember("number", &LinkRow::number);
        r.RegisterMember("name", &LinkRow::name);
        r.RegisterMember("tip", &LinkRow::tip);
        r.RegisterMember("root", &LinkRow::root);
        r.RegisterMember("selected", &LinkRow::selected);
        r.RegisterMember("off", &LinkRow::off);
    }
    m.RegisterArray<std::vector<LinkRow>>();
    if (auto f = m.RegisterStruct<FaceRow>())
    {
        f.RegisterMember("number", &FaceRow::number);
        f.RegisterMember("pic", &FaceRow::pic);
        f.RegisterMember("colour", &FaceRow::colour);
        f.RegisterMember("type", &FaceRow::type);
        f.RegisterMember("alpha", &FaceRow::alpha);
        f.RegisterMember("texture", &FaceRow::texture);
        f.RegisterMember("empty", &FaceRow::empty);
        f.RegisterMember("selected", &FaceRow::selected);
    }
    m.RegisterArray<std::vector<FaceRow>>();
    if (auto l = m.RegisterStruct<Links>())
    {
        l.RegisterMember("rows", &Links::rows);
        l.RegisterMember("faces", &Links::faces);
        l.RegisterMember("show", &Links::show);
        l.RegisterMember("facesOn", &Links::facesOn);
        l.RegisterMember("count", &Links::count);
        l.RegisterMember("faceLink", &Links::faceLink);
        l.RegisterMember("faceCount", &Links::faceCount);
        l.RegisterMember("footer", &Links::footer);
    }
}

// The document's one event: edev('name', ...): "body", "tool" (index), "create", "grid", "snap", "linked", "both",
// "stretch", "gridOptions", "step" (row: 0 the one row or Link, 1 Faces; dir: -1 / 1), "tab" (index), "link", "unlink",
// "fold" (group), "pin" (group), "copy" / "paste" (row, -1 all three), "rowMenu" (row), "focus", "cell" (row, axis),
// "wheel" (row, axis), "flag" (index), "type", "hole", "shape" (field id), "reset"; General: "text" (a field left), "who"
// (0 creator, 1 owner, 2 group), "groupChange", "deed", "share", "perm" (row: 0 Anyone, 1 Next owner; column), "forSale",
// "search", "clickMenu", "kindMenu"; Features: "fswitch" (0 light, 1 flexible, 2 probe, 3 animated mesh), "colour",
// "projector", "probeShape" (0 box, 1 sphere), "probeFlag" (0 dynamic, 1 mirror), "physShape", "material", and its number
// fields through "focus", "feat" (a field left) and "wheel"; Texture: "side" (0 PBR, 1 Blinn-Phong), "hideWater",
// "fullbright", "doubleSided", "map" (side: 0 PBR, 1 Blinn-Phong; index), "tint" (side; index), "mapMenu" (index),
// "alphaMenu", "texgen", "sync", "planar", "align", "pbrPick", "maps", "matSave", "matEdit", "addMedia",
// "mediaSettings", "fitMedia", "removeMedia", "backToPbr", its numbers through "focus", "cell" and "wheel"; Content: "cnew",
// "cperms", "creset", "crow" (row: a press, the right button's opens the row menu), "copen" (row: a double click); Links:
// "lrow" (row), "lface" (face row), "lfopen" (face row: a double click), "lclear" (the filter's clear).
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    registerTypes(m);
    bool ok = true;
    ok &= bool(m.Bind("tools", &v.tools));
    ok &= bool(m.Bind("creating", &v.creating));
    ok &= bool(m.Bind("shapes", &v.shapes));
    ok &= bool(m.Bind("keepCreate", &v.keepCreate));
    ok &= bool(m.Bind("copySel", &v.copySel));
    ok &= bool(m.Bind("copyCenter", &v.copyCenter));
    ok &= bool(m.Bind("copyRotate", &v.copyRotate));
    ok &= bool(m.Bind("createNote", &v.createNote));
    ok &= bool(m.Bind("createFoot", &v.createFoot));
    ok &= bool(m.Bind("manyNote", &v.manyNote));
    ok &= bool(m.Bind("optGrid", &v.optGrid));
    ok &= bool(m.Bind("optGridLink", &v.optGridLink));
    ok &= bool(m.Bind("optBoth", &v.optBoth));
    ok &= bool(m.Bind("optStretch", &v.optStretch));
    ok &= bool(m.Bind("hint", &v.hint));
    ok &= bool(m.Bind("gridMode", &v.gridMode));
    ok &= bool(m.Bind("scope", &v.scope));
    ok &= bool(m.Bind("scopeSteps", &v.scopeSteps));
    ok &= bool(m.Bind("crumbs", &v.crumbs));
    ok &= bool(m.Bind("where", &v.where));
    ok &= bool(m.Bind("gridOpen", &v.gridOpen));
    ok &= bool(m.Bind("gridSub", &v.gridSub));
    ok &= bool(m.Bind("gridRes", &v.gridRes));
    ok &= bool(m.Bind("gridSize", &v.gridSize));
    ok &= bool(m.Bind("gridOpacity", &v.gridOpacity));
    ok &= bool(m.Bind("gridMouse", &v.gridMouse));
    ok &= bool(m.Bind("gridCross", &v.gridCross));
    ok &= bool(m.Bind("gridRefOn", &v.gridRefOn));
    ok &= bool(m.Bind("gridPicking", &v.gridPicking));
    ok &= bool(m.Bind("gridOpacityText", &v.gridOpacityText));
    ok &= bool(m.Bind("gridFinest", &v.gridFinest));
    ok &= bool(m.Bind("gridSnapNow", &v.gridSnapNow));
    ok &= bool(m.Bind("gridRefName", &v.gridRefName));
    ok &= bool(m.Bind("gridStepAt", &v.gridStepAt));
    ok &= bool(m.Bind("tip", &v.tip));
    ok &= bool(m.Bind("tipWhat", &v.tipWhat));
    ok &= bool(m.Bind("tipLow", &v.tipLow));
    ok &= bool(m.Bind("tipHigh", &v.tipHigh));
    ok &= bool(m.Bind("tipKey", &v.tipKey));
    ok &= bool(m.Bind("tipLine", &v.tipLine));
    ok &= bool(m.Bind("both", &v.both));
    ok &= bool(m.Bind("stretch", &v.stretch));
    ok &= bool(m.Bind("canLink", &v.canLink));
    ok &= bool(m.Bind("canUnlink", &v.canUnlink));
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("nothing", &v.nothing));
    ok &= bool(m.Bind("nothingText", &v.nothingText));
    ok &= bool(m.Bind("placeOpen", &v.placeOpen));
    ok &= bool(m.Bind("behaveOpen", &v.behaveOpen));
    ok &= bool(m.Bind("shapeOpen", &v.shapeOpen));
    ok &= bool(m.Bind("place", &v.place));
    ok &= bool(m.Bind("placeLocked", &v.placeLocked));
    ok &= bool(m.Bind("behaveLocked", &v.behaveLocked));
    ok &= bool(m.Bind("shapeLocked", &v.shapeLocked));
    ok &= bool(m.Bind("placeWhy", &v.placeWhy));
    ok &= bool(m.Bind("behaveWhy", &v.behaveWhy));
    ok &= bool(m.Bind("shapeWhy", &v.shapeWhy));
    ok &= bool(m.Bind("flags", &v.flags));
    ok &= bool(m.Bind("shapeOn", &v.shapeOn));
    ok &= bool(m.Bind("sculpt", &v.sculpt));
    ok &= bool(m.Bind("mesh", &v.mesh));
    ok &= bool(m.Bind("shapeType", &v.shapeType));
    ok &= bool(m.Bind("hollow", &v.hollow));
    ok &= bool(m.Bind("hole", &v.hole));
    ok &= bool(m.Bind("holeOn", &v.holeOn));
    ok &= bool(m.Bind("shape", &v.shape));
    ok &= bool(m.Bind("sculptText", &v.sculptText));
    ok &= bool(m.Bind("gName", &v.gName));
    ok &= bool(m.Bind("gDesc", &v.gDesc));
    ok &= bool(m.Bind("gWhy", &v.gWhy));
    ok &= bool(m.Bind("gNameRO", &v.gNameRO));
    ok &= bool(m.Bind("creator", &v.creator));
    ok &= bool(m.Bind("owner", &v.owner));
    ok &= bool(m.Bind("group", &v.group));
    ok &= bool(m.Bind("creatorLink", &v.creatorLink));
    ok &= bool(m.Bind("ownerLink", &v.ownerLink));
    ok &= bool(m.Bind("groupLink", &v.groupLink));
    ok &= bool(m.Bind("groupChange", &v.groupChange));
    ok &= bool(m.Bind("deed", &v.deed));
    ok &= bool(m.Bind("share", &v.share));
    ok &= bool(m.Bind("clickTo", &v.clickTo));
    ok &= bool(m.Bind("clickRO", &v.clickRO));
    ok &= bool(m.Bind("clickOpen", &v.clickOpen));
    ok &= bool(m.Bind("permOpen", &v.permOpen));
    ok &= bool(m.Bind("saleOpen", &v.saleOpen));
    ok &= bool(m.Bind("permOwner", &v.permOwner));
    ok &= bool(m.Bind("permNext", &v.permNext));
    ok &= bool(m.Bind("anyone", &v.anyone));
    ok &= bool(m.Bind("nextOwner", &v.nextOwner));
    ok &= bool(m.Bind("forSale", &v.forSale));
    ok &= bool(m.Bind("search", &v.search));
    ok &= bool(m.Bind("price", &v.price));
    ok &= bool(m.Bind("saleKind", &v.saleKind));
    ok &= bool(m.Bind("saleWarn", &v.saleWarn));
    ok &= bool(m.Bind("priceRO", &v.priceRO));
    ok &= bool(m.Bind("kindRO", &v.kindRO));
    ok &= bool(m.Bind("featWhy", &v.featWhy));
    ok &= bool(m.Bind("featRO", &v.featRO));
    ok &= bool(m.Bind("physRO", &v.physRO));
    ok &= bool(m.Bind("lightShown", &v.lightShown));
    ok &= bool(m.Bind("lightOn", &v.lightOn));
    ok &= bool(m.Bind("lightOpen", &v.lightOpen));
    ok &= bool(m.Bind("lightColour", &v.lightColour));
    ok &= bool(m.Bind("lightNums", &v.lightNums));
    ok &= bool(m.Bind("projNums", &v.projNums));
    ok &= bool(m.Bind("projOn", &v.projOn));
    ok &= bool(m.Bind("projText", &v.projText));
    ok &= bool(m.Bind("projPic", &v.projPic));
    ok &= bool(m.Bind("flexShown", &v.flexShown));
    ok &= bool(m.Bind("flexOn", &v.flexOn));
    ok &= bool(m.Bind("flexOpen", &v.flexOpen));
    ok &= bool(m.Bind("flexNums", &v.flexNums));
    ok &= bool(m.Bind("forceNums", &v.forceNums));
    ok &= bool(m.Bind("probeShown", &v.probeShown));
    ok &= bool(m.Bind("probeOn", &v.probeOn));
    ok &= bool(m.Bind("probeOpen", &v.probeOpen));
    ok &= bool(m.Bind("probeBox", &v.probeBox));
    ok &= bool(m.Bind("mirrors", &v.mirrors));
    ok &= bool(m.Bind("probeNums", &v.probeNums));
    ok &= bool(m.Bind("probeDynamic", &v.probeDynamic));
    ok &= bool(m.Bind("probeMirror", &v.probeMirror));
    ok &= bool(m.Bind("probeAmbNote", &v.probeAmbNote));
    ok &= bool(m.Bind("physShown", &v.physShown));
    ok &= bool(m.Bind("physOpen", &v.physOpen));
    ok &= bool(m.Bind("physView", &v.physView));
    ok &= bool(m.Bind("physShape", &v.physShape));
    ok &= bool(m.Bind("material", &v.material));
    ok &= bool(m.Bind("physNums", &v.physNums));
    ok &= bool(m.Bind("animShown", &v.animShown));
    ok &= bool(m.Bind("animated", &v.animated));
    ok &= bool(m.Bind("texWhy", &v.texWhy));
    ok &= bool(m.Bind("texRO", &v.texRO));
    ok &= bool(m.Bind("surfOpen", &v.surfOpen));
    ok &= bool(m.Bind("matOpen", &v.matOpen));
    ok &= bool(m.Bind("tplOpen", &v.tplOpen));
    ok &= bool(m.Bind("mediaOpen", &v.mediaOpen));
    ok &= bool(m.Bind("mapsOpen", &v.mapsOpen));
    ok &= bool(m.Bind("glow", &v.glow));
    ok &= bool(m.Bind("hideWater", &v.hideWater));
    ok &= bool(m.Bind("hideWaterWhy", &v.hideWaterWhy));
    ok &= bool(m.Bind("pbr", &v.pbr));
    ok &= bool(m.Bind("bpTip", &v.bpTip));
    ok &= bool(m.Bind("pbrRO", &v.pbrRO));
    ok &= bool(m.Bind("pbrWhy", &v.pbrWhy));
    ok &= bool(m.Bind("bpMaps", &v.bpMaps));
    ok &= bool(m.Bind("pbrMaps", &v.pbrMaps));
    ok &= bool(m.Bind("bpNums", &v.bpNums));
    ok &= bool(m.Bind("metalNums", &v.metalNums));
    ok &= bool(m.Bind("transp", &v.transp));
    ok &= bool(m.Bind("cutoff", &v.cutoff));
    ok &= bool(m.Bind("alphaMode", &v.alphaMode));
    ok &= bool(m.Bind("alphaWhy", &v.alphaWhy));
    ok &= bool(m.Bind("alphaRO", &v.alphaRO));
    ok &= bool(m.Bind("cutoffOn", &v.cutoffOn));
    ok &= bool(m.Bind("fullbright", &v.fullbright));
    ok &= bool(m.Bind("doubleSided", &v.doubleSided));
    ok &= bool(m.Bind("matName", &v.matName));
    ok &= bool(m.Bind("matWhy", &v.matWhy));
    ok &= bool(m.Bind("matMixed", &v.matMixed));
    ok &= bool(m.Bind("mapsShown", &v.mapsShown));
    ok &= bool(m.Bind("matPic", &v.matPic));
    ok &= bool(m.Bind("matEmpty", &v.matEmpty));
    ok &= bool(m.Bind("matPicking", &v.matPicking));
    ok &= bool(m.Bind("matRO", &v.matRO));
    ok &= bool(m.Bind("pbrMapsOn", &v.pbrMapsOn));
    ok &= bool(m.Bind("canSave", &v.canSave));
    ok &= bool(m.Bind("canEditMat", &v.canEditMat));
    ok &= bool(m.Bind("tplOn", &v.tplOn));
    ok &= bool(m.Bind("mappingOn", &v.mappingOn));
    ok &= bool(m.Bind("syncOn", &v.syncOn));
    ok &= bool(m.Bind("rpmOn", &v.rpmOn));
    ok &= bool(m.Bind("planarOn", &v.planarOn));
    ok &= bool(m.Bind("alignOn", &v.alignOn));
    ok &= bool(m.Bind("mapping", &v.mapping));
    ok &= bool(m.Bind("sync", &v.sync));
    ok &= bool(m.Bind("planar", &v.planar));
    ok &= bool(m.Bind("tplace", &v.tplace));
    ok &= bool(m.Bind("rpm", &v.rpm));
    ok &= bool(m.Bind("hasMedia", &v.hasMedia));
    ok &= bool(m.Bind("mediaRO", &v.mediaRO));
    ok &= bool(m.Bind("canAddMedia", &v.canAddMedia));
    ok &= bool(m.Bind("mediaTitle", &v.mediaTitle));
    ok &= bool(m.Bind("mediaUrl", &v.mediaUrl));
    ok &= bool(m.Bind("mediaHow", &v.mediaHow));
    ok &= bool(m.Bind("mediaWhy", &v.mediaWhy));
    ok &= bool(m.Bind("bannerOn", &v.bannerOn));
    ok &= bool(m.Bind("bannerX", &v.bannerX));
    ok &= bool(m.Bind("bannerY", &v.bannerY));
    ok &= bool(m.Bind("content", &v.content));
    ok &= bool(m.Bind("linkset", &v.linkset));
    ok &= bool(m.Bind("linkQuery", &v.linkQuery));
    ok &= bool(m.Bind("contentQuery", &v.contentQuery));
    ok &= bool(m.Bind("contentType", &v.contentType));
    ok &= bool(m.Bind("contentTypeOn", &v.contentTypeOn));
    ok &= bool(m.Bind("linksOpen", &v.linksOpen));
    ok &= bool(m.Bind("facesOpen", &v.facesOpen));
    ok &= bool(m.Bind("impact", &v.impact));
    ok &= bool(m.Bind("impactTip", &v.impactTip));
    ok &= bool(m.Bind("changedText", &v.changedText));
    ok &= bool(m.Bind("changedOn", &v.changedOn));
    ok &= ssparts::bindEvent(m, "edev", dispatch);
    return ok;
}
} // namespace ssedit
