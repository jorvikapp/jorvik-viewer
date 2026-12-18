// #703 The mini map (ssnewuiminimap.h; decision 38, boards 46 and 46b).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiminimap.h"

#include "llagent.h"
#include "llappviewer.h"
#include "llavatarnamecache.h"
#include "llcallingcard.h"
#include "llclipboard.h"
#include "llfloaterreg.h"
#include "llgroupcolormap.h"
#include "llminimapimage.h"
#include "llminimapmarks.h"
#include "llminimapterrain.h"
#include "llnetmap.h"
#include "llnotificationsutil.h"
#include "llregionmapcapture.h"
#include "llsurface.h"
#include "lluicolortable.h"
#include "llviewercamera.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llworld.h"
#include "lggcontactsets.h"
#include "rlvactions.h"
#include "rlvcommon.h"
#include "ssminimaplayers.h"
#include "ssminimapmodel.h"
#include "lltracker.h"
#include "ssnewui.h"
#include "ssnewuiminimapdocs.h"
#include "ssnewuimapelement.h"
#include "ssnewuimenus.h"
#include "ssnewuiperson.h"
#include "ssnewuiwindowkinds.h"
#include "ssrmluiatlas.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <cmath>
#include <map>

namespace
{
constexpr const char* kShown = "NewUIMiniMapShown";

// A group's count over its dot, as the document places it (dp strings).
struct Count
{
    Rml::String x, y, text;
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    // bound
    Rml::String        x = "0dp", y = "0dp", scale, tipLine, tipX = "0dp", tipY = "0dp", nx = "0dp", ny = "0dp";
    bool               round = false, hover = false, compass = true, tipOn = false, tipFlip = false;
    std::vector<Rml::String> tipNames; // one a line: the people on the dot (a group's first few, then how many more)
    std::vector<Count> counts;
    // the last frame's map: what the pointer rests on and how a spot maps back
    ssmm::Composed composed;
    ssmm::Inputs   inputs;
    int            hot     = -1; // composed.hits' index under the pointer
    Rml::Vector2f  mouse{ -1.f, -1.f }; // the pointer over the map (px), from its last mousemove
    // where it sits (dp), and a drag moving it: from where, and whether it went far enough to be a move (no click then)
    ssmm::V2       at;
    Rml::Vector2f  dragFrom;
    ssmm::V2       dragAt;
    bool           dragging = false, dragged = false;
    // a drag inside it looks around (its edge moves it): where the map's centre is from you, and when it last moved
    bool           panning = false, pressOnEdge = false;
    // its size (dp, NewUIMiniMapSize); a corner's drag resizing it: which corner, from what
    float          size = ssmm::kSizeDp, sizeFrom = ssmm::kSizeDp;
    int            pressCorner = 0, resizing = 0;
    Rml::String    sz = "216dp", rad = "16dp";
    ssmm::V2       pan, panFrom, panPress;
    LLVector3d     panAgent;            // where you were at looking around's last drag
    F64            panReturn = -1.0;    // when it began going back to you (< 0: held)
    // objects and parcel lines (pictures drawn as the classic map's); a mark's name; the pointer's coordinates
    SSMiniMapLayers    layers;
    std::vector<Count> names;
    bool               xyOn = false;
    Rml::String        xyText, xyX = "0dp", xyY = "0dp";
    // a zone being drawn (Draw a zone): its kind (LLMapZone::Kind, -1 none), the points so far, where the pointer is
    int                     drawKind = -1;
    std::vector<LLVector3d> drawPts;
    LLVector3d              drawCursor;
    unsigned       menuSerial = 0; // its ⋯ menu's (its buttons stay while it is open)
    bool           changed = true;
};
State* gState = nullptr;

std::string dpStr(float v) { return std::to_string(int(std::lround(v))) + "dp"; }
// What moves with the ground (a group's count, a mark's name, N): not to the whole dp, or it shook against the map
std::string dpFine(float v) { return llformat("%.1fdp", v); }

template <typename T> void set(State* s, T& field, const T& value, const char* name)
{
    if (field == value)
        return;
    field = value;
    s->model.DirtyVariable(name);
    s->changed = true;
}

ssmap::RGBA rgba(const LLColor4& c)
{
    auto b = [](F32 v) { return uint8_t(llclamp(S32(std::lround(v * 255.f)), 0, 255)); };
    return { b(c.mV[VRED]), b(c.mV[VGREEN]), b(c.mV[VBLUE]), b(c.mV[VALPHA]) };
}

ssmap::MapElement* mapOf(State* s)
{
    return s && s->doc ? dynamic_cast<ssmap::MapElement*>(s->doc->GetElementById("mmap")) : nullptr;
}

// The camera's compass bearing (radians clockwise from north).
float cameraHeading()
{
    const LLVector3 at = LLViewerCamera::getInstance()->getAtAxis();
    return std::atan2(at.mV[VX], at.mV[VY]);
}

// What the map shows this frame (ssmm::Inputs) from the viewer.
ssmm::Inputs gather(float dp, float size)
{
    ssmm::Inputs in;
    LLViewerRegion* here = gAgent.getRegion();
    if (!here)
        return in;
    in.region  = true;
    in.size    = { size, size };
    in.pxPerM  = llclamp(gSavedSettings.getF32("MiniMapScale"), ssmm::kScaleMin, ssmm::kScaleMax) / 256.f;
    in.heading = cameraHeading();
    in.turn    = gSavedSettings.getBOOL("MiniMapRotate");
    in.farM    = llmax(gSavedSettings.getF32("SLMiniMapFarHeight"), 3.f);
    const LLVector3d me = gAgent.getPositionGlobal();
    const F32 area      = size * size * dp * dp;
    for (LLViewerRegion* region : LLWorld::getInstance()->getRegionList())
    {
        LLViewerTexture* water = nullptr;
        LLViewerTexture* land  = region->getLand().getMinimapTerrain().getTexture(water);
        const LLVector3d sw    = region->getOriginGlobal() - me;
        for (LLViewerTexture* tex : { land, water })
            if (tex)
            {
                ssmm::Ground g;
                g.source    = SSRmlUiAtlas::instance().viewerImageSource(tex, area);
                g.swOffsetM = { F32(sw.mdV[VX]), F32(sw.mdV[VY]) };
                g.widthM    = region->getWidth();
                if (!g.source.empty())
                    in.ground.push_back(std::move(g));
            }
    }
    if (!gSavedSettings.getBOOL("NewUIMiniMapPeople"))
        return in;
    static LLUIColor dotColor = LLUIColorTable::instance().getColor("MapAvatarColor", LLColor4::white);
    uuid_vec_t              ids;
    std::vector<LLVector3d> positions;
    LLWorld::getInstance()->getAvatars(&ids, &positions, me);
    for (size_t i = 0; i < ids.size(); ++i)
    {
        const LLUUID& id = ids[i];
        if (id == gAgent.getID() || minimap_hidden_above(positions[i]))
            continue;
        LLColor4 color = LGGContactSets::getInstance()->getAvatarColor(id, dotColor, ContactSetType::MINIMAP);
        LLMinimapMarks::avatarColor(id, color);
        color = LLGroupColorMap::instance().tint(id, color);
        const LLVector3d d = positions[i] - me;
        ssmm::PersonIn p;
        p.id       = id.asString();
        p.offsetM  = { F32(d.mdV[VX]), F32(d.mdV[VY]) };
        p.dz       = F32(d.mdV[VZ]);
        p.friendOf = LLAvatarTracker::instance().isBuddy(id);
        p.colour   = rgba(color);
        in.people.push_back(std::move(p));
    }
    return in;
}

std::string nameOf(const std::string& idText)
{
    const LLUUID   id(idText);
    LLAvatarName   av;
    if (!LLAvatarNameCache::get(id, &av))
        return std::string();
    return RlvActions::canShowName(RlvActions::SNC_DEFAULT, id) ? av.getCompleteName() : RlvStrings::getAnonym(av);
}

// The pointer over the map, in the map's dp; false off it.
bool pointerOnMap(State* s, ssmm::V2& at)
{
    ssmap::MapElement* map = mapOf(s);
    const float        dp  = s->context ? s->context->GetDensityIndependentPixelRatio() : 0.f;
    if (!map || dp <= 0.f)
        return false;
    const Rml::Vector2f o = map->GetAbsoluteOffset(Rml::BoxArea::Border);
    at = { (s->mouse.x - o.x) / dp, (s->mouse.y - o.y) / dp };
    return at.x >= 0.f && at.y >= 0.f && at.x < s->size && at.y < s->size;
}

int hitAt(const State* s, ssmm::V2 at)
{
    int   best = -1;
    float bestD = 1e9f;
    for (size_t i = 0; i < s->composed.hits.size(); ++i)
    {
        const ssmm::Hit& h = s->composed.hits[i];
        const float      d = std::hypot(h.at.x - at.x, h.at.y - at.y);
        if (d <= h.r + 3.f && d < bestD)
        {
            best  = int(i);
            bestD = d;
        }
    }
    return best;
}

// The spot under a map point, on the ground (global meters).
LLVector3d spotAt(const State* s, ssmm::V2 at)
{
    const ssmm::V2 c{ s->inputs.size.x * .5f, s->inputs.size.y * .5f };
    const ssmm::V2 m = ssmm::fromMap(at, s->inputs.heading, s->inputs.turn, s->inputs.pxPerM, c, s->inputs.panM);
    LLVector3d     pos = gAgent.getPositionGlobal();
    pos.mdV[VX] += m.x;
    pos.mdV[VY] += m.y;
    return LLMinimapMarks::onGround(pos);
}

ssmap::RGBA rgbaOf(const char* colorName, const LLColor4& fallback) { return rgba(LLUIColorTable::instance().getColor(colorName, fallback)); }

ssmm::V2 offsetOf(const LLVector3d& pos, const LLVector3d& me) { return { F32(pos.mdV[VX] - me.mdV[VX]), F32(pos.mdV[VY] - me.mdV[VY]) }; }

// A zone's outline as the map draws it (meters from you), in its color, dotted and filled as it was made.
ssmm::Shape zoneShape(S32 kind, const std::vector<LLVector3d>& pts, const LLVector3d& me, S32 colorIndex, bool dotted, S32 fill)
{
    std::vector<ssmm::V2> m;
    for (const LLVector3d& p : pts)
        m.push_back(offsetOf(p, me));
    ssmm::Shape sh;
    sh.ptsM   = ssmm::zoneOutlineM(kind == LLMapZone::RECT ? 0 : kind == LLMapZone::CIRCLE ? 1 : 2, m);
    sh.colour = rgba(LLMinimapMarks::color(colorIndex));
    sh.width  = 2.f;
    sh.closed = true;
    sh.dotted = dotted;
    if (fill != LLMapZone::FILL_NONE)
    {
        sh.filled = true;
        sh.fill   = fill == LLMapZone::FILL_CAUTION ? ssmap::RGBA{ 240, 200, 40, 70 } : ssmap::RGBA{ sh.colour.r, sh.colour.g, sh.colour.b, 60 };
    }
    return sh;
}

// What the classic map draws besides the ground and people: objects, parcel lines, chat ranges, the line to what you
// track, zones (and one being drawn), marks. Each behind its classic setting (the menu's Show).
void extras(State* s, ssmm::Inputs& in, float dp)
{
    LLViewerRegion* here = gAgent.getRegion();
    if (!in.region || !here)
        return;
    const LLVector3d me = gAgent.getPositionGlobal();
    const LLVector3d centre(me.mdV[VX] + in.panM.x, me.mdV[VY] + in.panM.y, me.mdV[VZ]);
    std::vector<ssmm::Ground> layers;
    s->layers.update(me, centre, s->size, in.pxPerM, dp, gSavedSettings.getBOOL("SlipstreamMinimapRenderObjects"),
                     gSavedSettings.getBOOL("MiniMapShowPropertyLines"), LLTimer::getTotalSeconds(), layers);
    for (ssmm::Ground& g : layers)
        in.ground.push_back(std::move(g));
    if (gSavedSettings.getBOOL("SlipstreamMinimapChatRings"))
    {
        const ssmap::RGBA ring = rgbaOf("MapChatRingColor", LLColor4::white);
        for (F32 r : { here->getWhisperRange(), here->getChatRange(), here->getShoutRange() })
        {
            ssmm::Shape sh;
            sh.ptsM   = ssmm::zoneOutlineM(1, { {}, { r, 0.f } });
            sh.colour = ring;
            sh.width  = 1.5f;
            sh.closed = true;
            in.shapes.push_back(std::move(sh));
        }
    }
    if (gSavedSettings.getBOOL("SlipstreamMinimapGuideLine") && LLTracker::getTrackingStatus() != LLTracker::TRACKING_NOTHING)
    {
        const LLVector3d to = LLTracker::getTrackedPositionGlobal();
        if (!to.isExactlyZero())
        {
            ssmm::Shape sh;
            sh.ptsM   = { {}, offsetOf(to, me) };
            sh.colour = rgbaOf("MapTrackColor", LLColor4::red);
            sh.width  = 1.5f;
            sh.dotted = true;
            in.shapes.push_back(std::move(sh));
        }
    }
    if (gSavedSettings.getBOOL("SLMiniMapShowZones"))
        for (const LLMapZone& z : LLMinimapMarks::zones())
        {
            ssmm::Shape sh = zoneShape(z.kind, z.points, me, z.color, z.dotted, z.fill);
            sh.name        = z.name;
            in.shapes.push_back(std::move(sh));
        }
    if (s->drawKind >= 0 && !s->drawPts.empty())
    {
        std::vector<LLVector3d> pts = s->drawPts;
        pts.push_back(s->drawCursor);
        ssmm::Shape sh = zoneShape(s->drawKind, pts, me, gSavedSettings.getS32("SLMiniMapZoneColor"), gSavedSettings.getBOOL("SLMiniMapZoneDotted"),
                                   LLMapZone::FILL_NONE);
        sh.closed = s->drawKind != LLMapZone::POLYGON;
        in.shapes.push_back(std::move(sh));
    }
    if (gSavedSettings.getBOOL("SLMiniMapShowMarks"))
        for (const LLMapMark& m : LLMinimapMarks::all())
            in.marks.push_back({ offsetOf(m.pos_global, me), rgba(LLMinimapMarks::color(m.color)), m.name });
}

// Draw a zone: the points as the classic map takes them, then its name asked as the classic map asks it.
void startZone(S32 kind)
{
    if (State* s = gState)
    {
        s->drawKind = kind;
        s->drawPts.clear();
        s->changed = true;
    }
}
void finishZone(State* s)
{
    LLMapZone z;
    z.kind   = LLMapZone::Kind(s->drawKind);
    z.points = s->drawPts;
    z.color  = gSavedSettings.getS32("SLMiniMapZoneColor");
    z.dotted = gSavedSettings.getBOOL("SLMiniMapZoneDotted");
    z.fill   = gSavedSettings.getS32("SLMiniMapZoneFill");
    s->drawKind = -1;
    s->drawPts.clear();
    s->changed = true;
    if (z.points.size() < (z.kind == LLMapZone::POLYGON ? 3u : 2u))
        return;
    LLSD args;
    args["NAME"] = llformat("Zone %d", S32(LLMinimapMarks::zones().size()) + 1);
    LLNotificationsUtil::add("MinimapZoneName", args, LLSD(),
                             [z](const LLSD& n, const LLSD& r) mutable
                             {
                                 if (LLNotificationsUtil::getSelectedOption(n, r) != 0)
                                     return;
                                 z.name = r["name"].asString();
                                 LLStringUtil::trim(z.name);
                                 LLMinimapMarks::addZone(z);
                             });
}

void showAboutLand(const LLVector3d& pos)
{
    // (deselect first: About Land would refresh with the old selection)
    LLViewerParcelMgr::getInstance()->deselectLand();
    gMenuHolder->setParcelSelection(LLViewerParcelMgr::getInstance()->selectParcelAt(pos));
    LLFloaterReg::showInstance("about_land", LLSD(), false);
}

void copyLink(const LLVector3d& pos)
{
    const std::string text = LLMinimapMarks::slurl(pos);
    if (text.empty())
        return;
    const LLWString w = utf8str_to_wstring(text);
    LLClipboard::instance().copyToClipboard(w, 0, S32(w.size()));
}

void addMark(const LLVector3d& pos)
{
    LLSD args;
    args["NAME"] = llformat("Mark %d", S32(LLMinimapMarks::all().size()) + 1);
    LLNotificationsUtil::add("MinimapMarkName", args, LLSD(), [pos](const LLSD& n, const LLSD& r)
    {
        if (LLNotificationsUtil::getSelectedOption(n, r) != 0)
            return;
        std::string name = r["name"].asString();
        LLStringUtil::trim(name);
        LLMinimapMarks::add(pos, name.empty() ? std::string("Mark") : name, 0);
    });
}

// A check row bound to a Boolean setting.
void toggleRow(SSNewUIMenus::Action& a, const char* setting)
{
    a.check = true;
    a.on    = gSavedSettings.getBOOL(setting);
    a.run   = [setting] { gSavedSettings.setBOOL(setting, !gSavedSettings.getBOOL(setting)); };
}

void openWorldMap() { LLFloaterReg::showInstance("world_map"); }

// The menu's rows (ssmm::menuRows: board 46b), each with what it does for the spot `pos`.
SSNewUIMenus::Action actionOf(const ssmm::MenuItem& item, const LLVector3d& pos)
{
    SSNewUIMenus::Action a;
    a.label     = item.label;
    a.keys      = item.keys;
    a.lineAbove = item.lineAbove;
    a.off       = item.head;
    for (const ssmm::MenuItem& sub : item.sub)
        a.sub.push_back(actionOf(sub, pos));
    const std::string& l = item.label;
    const F32          scale = gSavedSettings.getF32("MiniMapScale");
    const bool         whole = gSavedSettings.getBOOL("SLMiniMapWholeRegion");
    auto zoom = [&](F32 to)
    {
        a.check = true;
        a.on    = !whole && std::fabs(scale - to) < .5f;
        a.run   = [to] { gSavedSettings.setBOOL("SLMiniMapWholeRegion", false); gSavedSettings.setF32("MiniMapScale", to); };
    };
    const bool tile = gSavedSettings.getBOOL("SLMiniMapUseMapTile"), painted = gSavedSettings.getBOOL("SLMiniMapTerrainLook");
    auto ground = [&](const std::string& which, bool on)
    {
        a.check = true;
        a.on    = on;
        a.run   = [which]
        {
            gSavedSettings.setBOOL("SLMiniMapUseMapTile", which == "tile");
            if (which != "tile")
                gSavedSettings.setBOOL("SLMiniMapTerrainLook", which == "terrain");
        };
    };
    auto opacity = [&](F32 to)
    {
        a.check = true;
        a.on    = std::fabs(gSavedSettings.getF32("SLMiniMapOpacity") - to) < .01f;
        a.run   = [to] { gSavedSettings.setF32("SLMiniMapOpacity", to); };
    };
    LLViewerRegion* region = gAgent.getRegion();
    if (l == "About this land") a.run = [pos] { showAboutLand(pos); };
    else if (l == "Copy link to this spot") { a.run = [pos] { copyLink(pos); }; a.off = !RlvActions::canShowLocation(); }
    else if (l == "Add a mark here") a.run = [pos] { addMark(pos); };
    else if (l == "Rectangle") a.run = [] { startZone(LLMapZone::RECT); };
    else if (l == "Circle") a.run = [] { startZone(LLMapZone::CIRCLE); };
    else if (l == "Polygon") a.run = [] { startZone(LLMapZone::POLYGON); };
    else if (l == "Very close") zoom(1024.f);
    else if (l == "Close") zoom(256.f);
    else if (l == "Medium") zoom(128.f);
    else if (l == "Far") zoom(32.f);
    else if (l == "Whole region") toggleRow(a, "SLMiniMapWholeRegion");
    else if (l == "North at the top" || l == "With the camera")
    {
        const bool turn = l == "With the camera";
        a.check = true;
        a.on    = gSavedSettings.getBOOL("MiniMapRotate") == turn;
        a.run   = [turn] { gSavedSettings.setBOOL("MiniMapRotate", turn); };
    }
    else if (l == "People") toggleRow(a, "NewUIMiniMapPeople");
    else if (l == "Objects") toggleRow(a, "SlipstreamMinimapRenderObjects");
    else if (l == "Chat ranges") toggleRow(a, "SlipstreamMinimapChatRings");
    else if (l == "Parcel lines") toggleRow(a, "MiniMapShowPropertyLines");
    else if (l == "Land for sale") toggleRow(a, "SlipstreamMiniMapForSaleParcels");
    else if (l == "Who may enter") toggleRow(a, "SlipstreamMiniMapCollisionParcels");
    else if (l == "Marks") toggleRow(a, "SLMiniMapShowMarks");
    else if (l == "Zones") toggleRow(a, "SLMiniMapShowZones");
    else if (l == "Pointer coordinates") toggleRow(a, "SLMiniMapCursorCoords");
    else if (l == "Line to what you track") toggleRow(a, "SlipstreamMinimapGuideLine");
    else if (l == "Round" || l == "Square")
    {
        const bool round = l == "Round";
        a.check = true;
        a.on    = gSavedSettings.getBOOL("NewUIMiniMapRound") == round;
        a.run   = [round] { gSavedSettings.setBOOL("NewUIMiniMapRound", round); };
    }
    else if (l == "Compass") toggleRow(a, "NewUIMiniMapCompass");
    else if (l == "Painted terrain") ground("terrain", !tile && painted);
    else if (l == "Terrain map") ground("plain", !tile && !painted);
    else if (l == "World map tile") ground("tile", tile);
    else if (l == "Opacity 100%") opacity(1.f);
    else if (l == "Opacity 75%") opacity(.75f);
    else if (l == "Opacity 50%") opacity(.5f);
    else if (l == "Opacity 25%") opacity(.25f);
    else if (l == "Capture") { a.run = [] { LLRegionMapCapture::openWindow(); }; a.off = !LLRegionMapCapture::canCapture(); }
    else if (l == "Copy") a.run = [] { minimap_copy_region_map_image(); };
    else if (l == "Save") a.run = [] { minimap_save_region_map_image(); };
    else if (l == "Import") a.run = [] { LLRegionMapCapture::importMap(); };
    else if (l == "Delete")
    {
        a.bad = true;
        a.off = !LLRegionMapCapture::hasCapture(region) || LLRegionMapCapture::isRunning();
        a.run = [] { LLRegionMapCapture::deleteCapture(gAgent.getRegion()); };
    }
    else if (l == "Open the world map") a.run = openWorldMap;
    else if (l == "Hide the mini map") a.run = [] { SSNewUIMiniMap::instance().show(false); };
    return a;
}

void showMenu(State* s, float xDp, float yDp, const LLVector3d& pos)
{
    std::vector<SSNewUIMenus::Action> rows;
    for (const ssmm::MenuItem& item : ssmm::menuRows())
        rows.push_back(actionOf(item, pos));
    s->menuSerial = SSNewUIMenus::instance().showActions(std::move(rows), int(xDp), int(yDp), false);
    s->changed = true;
}

void onEvent(Rml::Event& ev, const std::string& what)
{
    State* s = gState;
    if (!s)
        return;
    if (what == "move")
    {
        s->mouse = { ev.GetParameter<float>("mouse_x", -1.f), ev.GetParameter<float>("mouse_y", -1.f) };
        return; // (sync reads it)
    }
    if (what == "leave")
    {
        s->mouse = { -1.f, -1.f };
        return;
    }
    if (s->drawKind >= 0 && (what == "down" || what == "dragstart" || what == "drag" || what == "dragend" || what == "click"))
    {
        // drawing a zone: a rectangle or circle from a press to its release (or a second click), a polygon's corners
        // clicked, closed on its first
        ssmm::V2 p;
        if (!pointerOnMap(s, p))
            return;
        const LLVector3d g = spotAt(s, p);
        s->drawCursor      = g;
        if (what == "down" && ev.GetParameter<int>("button", 0) == 0)
        {
            if (s->drawKind == LLMapZone::POLYGON)
            {
                std::vector<ssmm::V2> view;
                const ssmm::V2        c{ s->size * .5f, s->size * .5f };
                const LLVector3d      me = gAgent.getPositionGlobal();
                for (const LLVector3d& q : s->drawPts)
                    view.push_back(ssmm::toMap({ F32(q.mdV[VX] - me.mdV[VX]) - s->inputs.panM.x, F32(q.mdV[VY] - me.mdV[VY]) - s->inputs.panM.y },
                                               s->inputs.heading, s->inputs.turn, s->inputs.pxPerM, c));
                if (ssmm::closesPolygon(view, p))
                    finishZone(s);
                else
                    s->drawPts.push_back(g);
            }
            else if (s->drawPts.empty())
                s->drawPts.push_back(g);
            else
            {
                s->drawPts.push_back(g);
                finishZone(s);
            }
        }
        else if (what == "dragend" && s->drawKind != LLMapZone::POLYGON && s->drawPts.size() == 1 &&
                 dist_vec_squared2D(s->drawPts.front(), g) > 1.0)
        {
            s->drawPts.push_back(g);
            finishZone(s);
        }
        s->dragged = true; // (no click after it)
        s->changed = true;
        return;
    }
    if (what == "down") // (a new press: a click after it is a click; on the edge a drag moves it, inside it looks around)
    {
        s->dragged = false;
        const float dp = s->context->GetDensityIndependentPixelRatio();
        if (dp > 0.f)
        {
            const ssmm::V2 at{ ev.GetParameter<float>("mouse_x", 0.f) / dp - s->at.x, ev.GetParameter<float>("mouse_y", 0.f) / dp - s->at.y };
            s->pressCorner = ssmm::cornerAt(at, s->size);
            s->pressOnEdge = s->pressCorner == 0 && ssmm::onEdge(at, { s->size, s->size }, s->round);
            s->panPress    = at;
        }
        return;
    }
    if (what == "dragstart")
    {
        s->resizing = s->pressCorner;
        s->sizeFrom = s->size;
        s->dragging = s->pressOnEdge || s->resizing;
        s->panning  = !s->dragging;
        s->dragged  = false;
        s->dragFrom = { ev.GetParameter<float>("mouse_x", 0.f), ev.GetParameter<float>("mouse_y", 0.f) };
        s->dragAt   = s->at;
        s->panFrom  = s->inputs.panM;
        s->pan      = s->inputs.panM;
        return;
    }
    if ((what == "drag" || what == "dragend") && s->panning)
    {
        const float dp = s->context->GetDensityIndependentPixelRatio();
        const float dx = (ev.GetParameter<float>("mouse_x", 0.f) - s->dragFrom.x) / dp, dy = (ev.GetParameter<float>("mouse_y", 0.f) - s->dragFrom.y) / dp;
        if (std::abs(dx) + std::abs(dy) >= 4.f)
            s->dragged = true;
        if (s->dragged)
        {
            // the ground under the pointer stays under it
            const ssmm::V2 c{ s->size * .5f, s->size * .5f };
            const ssmm::V2 a = ssmm::fromMap(s->panPress, s->inputs.heading, s->inputs.turn, s->inputs.pxPerM, c);
            const ssmm::V2 b = ssmm::fromMap({ s->panPress.x + dx, s->panPress.y + dy }, s->inputs.heading, s->inputs.turn, s->inputs.pxPerM, c);
            s->pan       = { s->panFrom.x - (b.x - a.x), s->panFrom.y - (b.y - a.y) };
            s->panAgent  = gAgent.getPositionGlobal();
            s->panReturn = -1.0;
        }
        if (what == "dragend")
            s->panning = false;
        s->changed = true;
        return;
    }
    if (what == "drag" || what == "dragend")
    {
        if (!s->dragging)
            return;
        const float dp = s->context->GetDensityIndependentPixelRatio();
        const float dx = (ev.GetParameter<float>("mouse_x", 0.f) - s->dragFrom.x) / dp, dy = (ev.GetParameter<float>("mouse_y", 0.f) - s->dragFrom.y) / dp;
        if (std::abs(dx) + std::abs(dy) >= 4.f)
            s->dragged = true;
        if (s->dragged && s->resizing)
        {
            ssmm::V2 at;
            float    size = s->size;
            ssmm::resized(s->dragAt, s->sizeFrom, s->resizing, { dx, dy }, at, size);
            s->at   = at;
            s->size = size;
            set(s, s->x, Rml::String(dpStr(s->at.x)), "x");
            set(s, s->y, Rml::String(dpStr(s->at.y)), "y");
            if (what == "dragend") // (kept: its size, and where it now is)
            {
                float left = 0.f, top = 0.f;
                ssmm::movedTo(s->at, left, top);
                gSavedSettings.setF32("NewUIMiniMapSize", s->size);
                gSavedSettings.setF32("NewUIMiniMapLeft", left);
                gSavedSettings.setF32("NewUIMiniMapTop", top);
            }
        }
        else if (s->dragged)
        {
            const Rml::Vector2i screen = s->context->GetDimensions();
            float left = 0.f, top = 0.f;
            ssmm::movedTo({ s->dragAt.x + dx, s->dragAt.y + dy }, left, top);
            s->at = ssmm::placeMoved(float(screen.x) / dp, float(screen.y) / dp, left, top, s->size);
            set(s, s->x, Rml::String(dpStr(s->at.x)), "x");
            set(s, s->y, Rml::String(dpStr(s->at.y)), "y");
            if (what == "dragend") // (kept where it was put, also next time)
            {
                ssmm::movedTo(s->at, left, top);
                gSavedSettings.setF32("NewUIMiniMapLeft", left);
                gSavedSettings.setF32("NewUIMiniMapTop", top);
            }
        }
        if (what == "dragend")
        {
            s->dragging = false;
            s->resizing = 0;
        }
        s->changed = true;
        return;
    }
    if (what == "close")
    {
        SSNewUIMiniMap::instance().show(false);
        return;
    }
    if (what == "click")
    {
        if (s->dragged) // (the end of a move, not a click)
        {
            s->dragged = false;
            return;
        }
        if (s->hot >= 0 && size_t(s->hot) < s->composed.hits.size())
        {
            // a person's card (a group: the nearest of them, the first listed)
            const LLUUID id(s->composed.hits[size_t(s->hot)].ids.front());
            SSNewUIPerson::instance().openCard(id, mapOf(s), true, 32.f, ssperson::List::Radar);
        }
        else
            openWorldMap();
    }
    else if (what == "world")
        openWorldMap();
    else if (what == "more")
    {
        Rml::Element* b  = ev.GetCurrentElement();
        const float   dp = s->context->GetDensityIndependentPixelRatio();
        // (a press on ⋯ while its menu is open closed it: the click does not open it again)
        if (SSNewUIMenus::instance().closedByPress(s->menuSerial))
            s->menuSerial = 0;
        else if (b && dp > 0.f)
            showMenu(s, b->GetAbsoluteLeft() / dp, (b->GetAbsoluteTop() + b->GetOffsetHeight()) / dp + 4.f,
                     LLMinimapMarks::onGround(gAgent.getPositionGlobal()));
    }
    else if (what == "wheel")
    {
        // away from you: closer, toward you: farther (the classic mini map's 4% a click)
        const float clicks = ev.GetParameter<float>("wheel_delta_y", 0.f);
        if (clicks != 0.f)
        {
            gSavedSettings.setBOOL("SLMiniMapWholeRegion", false);
            gSavedSettings.setF32("MiniMapScale", ssmm::wheelScale(gSavedSettings.getF32("MiniMapScale"), clicks));
        }
        ev.StopPropagation();
    }
    s->changed = true;
}
} // namespace

void ssNewUIMapAboutLand(const LLVector3d& pos) { showAboutLand(pos); }
void ssNewUIMapCopyLink(const LLVector3d& pos) { copyLink(pos); }
void ssNewUIMapAddMark(const LLVector3d& pos) { addMark(pos); }

SSNewUIMiniMap& SSNewUIMiniMap::instance()
{
    static SSNewUIMiniMap one;
    return one;
}

bool SSNewUIMiniMap::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context                  = context;
        Rml::DataModelConstructor m = context->CreateDataModel("minimap");
        if (!m)
            throw std::bad_alloc();
        if (auto c = m.RegisterStruct<Count>())
        {
            c.RegisterMember("x", &Count::x);
            c.RegisterMember("y", &Count::y);
            c.RegisterMember("text", &Count::text);
        }
        m.RegisterArray<std::vector<Count>>();
        m.Bind("counts", &s->counts);
        m.Bind("names", &s->names);
        m.Bind("xyOn", &s->xyOn);
        m.Bind("xyText", &s->xyText);
        m.Bind("xyX", &s->xyX);
        m.Bind("xyY", &s->xyY);
        m.Bind("x", &s->x);
        m.Bind("y", &s->y);
        m.Bind("round", &s->round);
        m.Bind("sz", &s->sz);
        m.Bind("rad", &s->rad);
        m.Bind("hover", &s->hover);
        m.Bind("compass", &s->compass);
        m.Bind("nx", &s->nx);
        m.Bind("ny", &s->ny);
        m.Bind("scale", &s->scale);
        m.Bind("tipOn", &s->tipOn);
        m.RegisterArray<std::vector<Rml::String>>();
        m.Bind("tipNames", &s->tipNames);
        m.Bind("tipFlip", &s->tipFlip);
        m.Bind("tipLine", &s->tipLine);
        m.Bind("tipX", &s->tipX);
        m.Bind("tipY", &s->tipY);
        m.BindEventCallback("mmev", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& args)
                            { onEvent(ev, args.empty() ? std::string() : args[0].Get<Rml::String>()); });
        s->model = m.GetModelHandle();
    }
    catch (...)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIMiniMapDocs::kMiniMapRml, "newui-minimap.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    s->doc->PushToBack(); // under the windows: a panel dragged over it covers it
    return true;
}

bool SSNewUIMiniMap::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIMiniMapDocs::kMiniMapRml, "newui-minimap.rml");
    if (!fresh)
        return false;
    const bool shown = s->doc && s->doc->IsVisible();
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (shown)
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->doc->PushToBack();
    s->composed = {};
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUIMiniMap::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("minimap");
    delete s;
    gState = nullptr;
}

bool SSNewUIMiniMap::active() const { return gState != nullptr && gState->doc && !SSNewUI::abandoned(); }

bool SSNewUIMiniMap::ownsDocument(const Rml::ElementDocument* doc) const { return gState && doc && doc == gState->doc; }

bool SSNewUIMiniMap::shown() const { return gSavedSettings.getBOOL(kShown); }

void SSNewUIMiniMap::show(bool on)
{
    gSavedSettings.setBOOL(kShown, on);
    if (gState)
        gState->changed = true;
}

void SSNewUIMiniMap::toggle() { show(!shown()); }

bool SSNewUIMiniMap::sync(bool world, float topDp, float leftDp)
{
    State* s = gState;
    if (!s || !s->doc)
        return false;
    const bool on = world && shown() && gAgent.getRegion(); // (it stays while the world map is open: owner, 2026-12-15)
    if (on != s->doc->IsVisible())
    {
        if (on)
        {
            s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None); // never focused (rule 9.1)
            s->doc->PushToBack();
        }
        else
            s->doc->Hide();
        s->changed = true;
    }
    if (!on)
    {
        s->layers.reset();
        const bool changed = s->changed;
        s->changed         = false;
        return changed;
    }
    const float dp = s->context->GetDensityIndependentPixelRatio();
    if (dp <= 0.f)
        return false;
    // in the top-left corner (beside a panel docked on the left), or where the person dragged it (moving now: where the drag has it)
    if (!s->dragging)
    {
        s->size = llclamp(gSavedSettings.getF32("NewUIMiniMapSize"), ssmm::kMinSizeDp, ssmm::kMaxSizeDp);
        const Rml::Vector2i screen = s->context->GetDimensions();
        const float         left   = gSavedSettings.getF32("NewUIMiniMapLeft");
        s->at = left < 0.f ? ssmm::place(float(screen.x) / dp, topDp, leftDp, s->size)
                           : ssmm::placeMoved(float(screen.x) / dp, float(screen.y) / dp, left, gSavedSettings.getF32("NewUIMiniMapTop"), s->size);
    }
    set(s, s->sz, Rml::String(dpStr(s->size)), "sz");
    set(s, s->x, Rml::String(dpStr(s->at.x)), "x");
    set(s, s->y, Rml::String(dpStr(s->at.y)), "y");
    set(s, s->round, bool(gSavedSettings.getBOOL("NewUIMiniMapRound")), "round");
    set(s, s->rad, Rml::String(s->round ? dpStr(s->size * .5f) : std::string("16dp")), "rad");
    set(s, s->compass, bool(gSavedSettings.getBOOL("NewUIMiniMapCompass")), "compass");

    s->inputs   = gather(dp, s->size);
    // looking around: held until you move, then back to you
    ssmm::V2 shown = s->pan;
    if (!s->panning && (s->pan.x != 0.f || s->pan.y != 0.f))
    {
        const F64 now = LLTimer::getTotalSeconds();
        if (s->panReturn < 0.0 && ssmm::panReturns(F32(dist_vec(gAgent.getPositionGlobal(), s->panAgent))))
            s->panReturn = now;
        if (s->panReturn >= 0.0)
        {
            const F64 since = now - s->panReturn;
            shown           = ssmm::panBack(s->pan, since);
            if (since > ssmm::kPanEase)
            {
                s->pan       = shown = {};
                s->panReturn = -1.0;
            }
            s->changed = true;
        }
    }
    s->inputs.panM = shown;
    {
        ssmm::V2 p;
        if (s->drawKind >= 0 && pointerOnMap(s, p))
            s->drawCursor = spotAt(s, p);
    }
    extras(s, s->inputs, dp);
    s->composed = ssmm::compose(s->inputs);
    if (ssmap::MapElement* map = mapOf(s); map && map->setScene(s->composed.scene))
        s->changed = true;

    std::vector<Count> counts;
    for (const ssmm::Label& l : s->composed.labels)
        counts.push_back({ dpFine(l.at.x), dpFine(l.at.y), l.text });
    bool same = counts.size() == s->counts.size();
    for (size_t i = 0; same && i < counts.size(); ++i)
        same = counts[i].x == s->counts[i].x && counts[i].y == s->counts[i].y && counts[i].text == s->counts[i].text;
    if (!same)
    {
        s->counts = std::move(counts);
        s->model.DirtyVariable("counts");
        s->changed = true;
    }

    std::vector<Count> names;
    for (const ssmm::Label& l : s->composed.names)
        names.push_back({ dpFine(l.at.x), dpFine(l.at.y), l.text });
    bool sameNames = names.size() == s->names.size();
    for (size_t i = 0; sameNames && i < names.size(); ++i)
        sameNames = names[i].x == s->names[i].x && names[i].y == s->names[i].y && names[i].text == s->names[i].text;
    if (!sameNames)
    {
        s->names = std::move(names);
        s->model.DirtyVariable("names");
        s->changed = true;
    }

    // N on the rim, the way north lies
    const ssmm::V2 c{ s->size * .5f, s->size * .5f };
    ssmm::V2       rim;
    float          angle = 0.f;
    if (ssmm::rimPoint(ssmm::toMap({ 0.f, 1e5f }, s->inputs.heading, s->inputs.turn, 1.f, c), s->inputs.size, 12.f, rim, angle))
    {
        set(s, s->nx, Rml::String(dpFine(rim.x)), "nx");
        set(s, s->ny, Rml::String(dpFine(rim.y)), "ny");
    }
    set(s, s->scale, Rml::String(ssmm::scaleLabel(s->size * .5f / s->inputs.pxPerM)), "scale");

    // the pointer: on the map (its buttons and scale show), on a dot (its tip)
    Rml::Element* hover = s->context->GetHoverElement();
    const bool menuOpen = s->menuSerial && SSNewUIMenus::instance().actionsOpen(s->menuSerial);
    const bool here     = hover && hover->GetOwnerDocument() == s->doc && hover != s->doc;
    set(s, s->hover, bool(menuOpen || here), "hover");
    ssmm::V2 p;
    s->hot = here && pointerOnMap(s, p) ? hitAt(s, p) : -1;
    if (s->hot >= 0)
    {
        const ssmm::Hit& h = s->composed.hits[size_t(s->hot)];
        constexpr size_t kTipNames = 6;
        const size_t     listed    = h.ids.size() > kTipNames ? kTipNames - 1 : h.ids.size();
        std::vector<Rml::String> names;
        for (size_t i = 0; i < listed; ++i)
            if (const std::string n = nameOf(h.ids[i]); !n.empty())
                names.push_back(n);
        if (h.ids.size() > listed)
            names.push_back(llformat("and %d more", S32(h.ids.size() - listed)));
        set(s, s->tipNames, names, "tipNames");
        set(s, s->tipLine, Rml::String(ssmm::tipLine(h.distM)), "tipLine");
        const float screenW = float(s->context->GetDimensions().x) / dp;
        const bool  flip    = s->at.x + h.at.x > screenW * .5f; // (on the screen's right half: the tip to the left)
        set(s, s->tipFlip, flip, "tipFlip");
        set(s, s->tipX, Rml::String(dpStr(flip ? h.at.x - h.r - 6.f - 360.f : h.at.x + h.r + 6.f)), "tipX");
        set(s, s->tipY, Rml::String(dpStr(h.at.y - 10.f)), "tipY");
    }
    set(s, s->tipOn, s->hot >= 0, "tipOn");
    // the region coordinates under the pointer (Pointer coordinates), beside it
    const bool xy = here && s->hot < 0 && gSavedSettings.getBOOL("SLMiniMapCursorCoords") && pointerOnMap(s, p) &&
                    RlvActions::canShowLocation();
    if (xy)
    {
        set(s, s->xyText, Rml::String(LLMinimapMarks::coordinatesText(spotAt(s, p))), "xyText");
        set(s, s->xyX, Rml::String(dpStr(p.x + 14.f)), "xyX");
        set(s, s->xyY, Rml::String(dpStr(p.y + 10.f)), "xyY");
    }
    set(s, s->xyOn, xy, "xyOn");

    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}

bool SSNewUIMiniMap::rightPress(Rml::Element* hover, float xDp, float yDp)
{
    State* s = gState;
    if (!s || !hover || hover->GetOwnerDocument() != s->doc)
        return false;
    if (s->drawKind >= 0)
    {
        if (s->drawKind == LLMapZone::POLYGON && s->drawPts.size() >= 3)
            finishZone(s);
        else
        {
            s->drawKind = -1;
            s->drawPts.clear();
        }
        s->changed = true;
        return true;
    }
    ssmm::V2 p;
    if (!pointerOnMap(s, p))
        return true; // its buttons: no menu
    const int hit = hitAt(s, p);
    if (hit >= 0)
        SSNewUIPerson::instance().openMenu(LLUUID(s->composed.hits[size_t(hit)].ids.front()), xDp, yDp, ssperson::List::Radar);
    else
        showMenu(s, xDp, yDp, spotAt(s, p));
    return true;
}
