// #703 The mini map's rules (decision 38, boards 46 and 46b), without the viewer: where a person sits on the map, their
// height mark, crowds grouped into one dot, friends out of range on the rim, the scale, the tip, the zoom; compose() turns
// plain inputs into the scene <ssmap> draws (ssnewuimapscene.h). The controller (ssnewuiminimap.cpp) gathers the inputs
// from the world. Tested by scripts/check/test_newui_maps.cpp.
// Map positions are dp from the map's top left; offsets in the world are meters east and north of you.
#pragma once

#include "ssnewuimapscene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ssmm
{
using ssmap::RGBA;
using ssmap::V2;

constexpr float kLevelM = 3.f;                                   // within this, a person is level with you (no mark)
constexpr float kScaleMin = 32.f, kScaleMax = 4096.f, kZoomStep = 1.04f; // the classic mini map's (pixels per region, 4% a click)
constexpr float kDotR = 4.f, kCrowdR = 6.f, kRimR = 3.5f, kConeR = 40.f;

enum class Height { Level, Above, Below, FarAbove, FarBelow };
// Above or below you by `dz` meters: level within 3 m, a tick past it, a hollow ring past `farM` (SLMiniMapFarHeight).
inline Height height(float dz, float farM)
{
    if (std::fabs(dz) <= kLevelM)
        return Height::Level;
    if (dz > farM)
        return Height::FarAbove;
    if (dz < -farM)
        return Height::FarBelow;
    return dz > 0.f ? Height::Above : Height::Below;
}

// A point `offsetM` (east, north of you) on the map: north up, or (turn) the way the camera faces up; `heading` is the
// camera's compass bearing (radians clockwise from north).
inline V2 toMap(V2 offsetM, float heading, bool turn, float pxPerM, V2 centre)
{
    float e = offsetM.x, n = offsetM.y;
    if (turn)
    {
        const float c = std::cos(heading), s = std::sin(heading);
        const float e2 = e * c - n * s, n2 = e * s + n * c;
        e = e2;
        n = n2;
    }
    return { centre.x + e * pxPerM, centre.y - n * pxPerM };
}
// The other way: a point on the map back to meters east, north of you (the spot a right click names); `panM` where the
// map's centre is from you (a drag looking around).
inline V2 fromMap(V2 at, float heading, bool turn, float pxPerM, V2 centre, V2 panM = {})
{
    float e = (at.x - centre.x) / pxPerM, n = (centre.y - at.y) / pxPerM;
    if (turn)
    {
        const float c = std::cos(heading), s = std::sin(heading);
        const float e2 = e * c + n * s, n2 = -e * s + n * c;
        e = e2;
        n = n2;
    }
    return { e + panM.x, n + panM.y };
}
// A press this close to its edge moves the mini map; inside it, a drag looks around.
constexpr float kEdgeDp = 10.f;
inline bool onEdge(V2 at, V2 size, bool round, float edge = kEdgeDp)
{
    if (round)
    {
        const float r = std::min(size.x, size.y) * .5f;
        return std::hypot(at.x - size.x * .5f, at.y - size.y * .5f) >= r - edge;
    }
    return at.x < edge || at.y < edge || at.x > size.x - edge || at.y > size.y - edge;
}
// Looking around stays until you move (`kPanMoveM` from where you were at its last drag; a teleport too), then
// glides back to you over `kPanEase` (owner, 2026-12-15: it came back by itself after 4 s). `sinceReturn` < 0: held.
constexpr double kPanEase  = .4;
constexpr float  kPanMoveM = 2.f;
inline bool panReturns(float movedM) { return movedM > kPanMoveM; }
inline V2 panBack(V2 pan, double sinceReturn)
{
    if (sinceReturn < 0.0)
        return pan;
    const float k = float(std::max(0.0, 1.0 - sinceReturn / kPanEase));
    return { pan.x * k, pan.y * k };
}

struct Person
{
    std::string id;
    V2          at;
    Height      h = Height::Level;
    bool        friendOf = false;
    RGBA        colour;
    float       distM = 0.f;
};
struct Cluster
{
    V2                       at;
    int                      count = 0;
    std::vector<std::string> ids;
    Height                   h = Height::Level; // the first one's
    RGBA                     colour;            // the first one's
    float                    distM = 0.f;       // the nearest one's
};
// People within `radius` dp of a group's first one join it; past `cap` groups the smaller ones join the nearest kept one
// (a club draws at most `cap` dots, everyone still counted).
inline std::vector<Cluster> clusters(const std::vector<Person>& people, float radius = kCrowdR, size_t cap = 64)
{
    std::vector<Cluster> out;
    for (const Person& p : people)
    {
        Cluster* join = nullptr;
        for (Cluster& c : out)
        {
            const float dx = c.at.x - p.at.x, dy = c.at.y - p.at.y;
            if (dx * dx + dy * dy <= radius * radius)
            {
                join = &c;
                break;
            }
        }
        if (!join)
        {
            out.push_back({ p.at, 0, {}, p.h, p.colour, p.distM });
            join = &out.back();
        }
        ++join->count;
        join->ids.push_back(p.id);
        join->distM = std::min(join->distM, p.distM);
    }
    if (out.size() <= cap || cap == 0)
        return out;
    std::stable_sort(out.begin(), out.end(), [](const Cluster& a, const Cluster& b) { return a.count > b.count; });
    std::vector<Cluster> kept(out.begin(), out.begin() + long(cap));
    for (size_t i = cap; i < out.size(); ++i)
    {
        size_t best = 0;
        float  bestD = 1e30f;
        for (size_t k = 0; k < kept.size(); ++k)
        {
            const float dx = kept[k].at.x - out[i].at.x, dy = kept[k].at.y - out[i].at.y, d = dx * dx + dy * dy;
            if (d < bestD)
            {
                bestD = d;
                best  = k;
            }
        }
        kept[best].count += out[i].count;
        kept[best].ids.insert(kept[best].ids.end(), out[i].ids.begin(), out[i].ids.end());
        kept[best].distM = std::min(kept[best].distM, out[i].distM);
    }
    return kept;
}

// A point off the map: where the line from the centre leaves it, `inset` dp inside the edge, and its direction (radians
// clockwise from up). False when the point is on the map.
inline bool rimPoint(V2 at, V2 size, float inset, V2& onRim, float& angle)
{
    if (at.x >= inset && at.x <= size.x - inset && at.y >= inset && at.y <= size.y - inset)
        return false;
    const V2    c{ size.x * .5f, size.y * .5f };
    const float dx = at.x - c.x, dy = at.y - c.y;
    float       t = 1.f;
    if (dx != 0.f)
        t = std::min(t, (c.x - inset) / std::fabs(dx));
    if (dy != 0.f)
        t = std::min(t, (c.y - inset) / std::fabs(dy));
    onRim = { c.x + dx * t, c.y + dy * t };
    angle = std::atan2(dx, -dy);
    return true;
}

// The scale under the map: the next nice step at or past half its width in meters.
inline std::string scaleLabel(float halfWidthM)
{
    int step = 8;
    while (step < 1024 && float(step) < halfWidthM)
        step *= 2;
    return std::to_string(step) + " m";
}
// The tip on a person: their name (the controller's) over this.
inline std::string tipLine(float distM)
{
    if (distM < 1.f)
        return "under 1 m away";
    return std::to_string(int(std::lround(distM))) + " m away";
}
// The wheel: 4% a click (a click toward you: out, as the classic mini map), within the classic limits (pixels per region).
inline float zoomScale(float scale, int clicks)
{
    return std::clamp(scale * float(std::pow(kZoomStep, -clicks)), kScaleMin, kScaleMax);
}

// ---- where it sits, and its menu ----
constexpr float kSizeDp = 216.f, kGapDp = 12.f;
// Its top left: `kGapDp` under the top strip (the bar and the status area: `topDp` its bottom) at the left (the top right is where
// script dialogs and notices come up), right of a panel docked on the left (`leftDp` wide); kept on the screen.
inline V2 place(float screenW, float topDp, float leftDp, float size = kSizeDp)
{
    return { std::min(leftDp + kGapDp, std::max(0.f, screenW - size)), topDp + kGapDp };
}
// The wheel's RmlUi delta (positive: toward you) on the scale.
inline float wheelScale(float scale, float wheelDeltaY) { return zoomScale(scale, int(std::lround(wheelDeltaY))); }
// Dragged by the person: it keeps its place from the screen's left edge and its top, kept on the screen.
inline V2 placeMoved(float screenW, float screenH, float leftDp, float topDp, float size = kSizeDp)
{
    return { std::clamp(leftDp, 0.f, std::max(0.f, screenW - size)), std::clamp(topDp, 0.f, std::max(0.f, screenH - size)) };
}
// Resized by a corner (any; the bottom right shows the grip): a press within `zone` of one names it (1 top left, 2 top
// right, 3 bottom right, 4 bottom left; 0 none).
constexpr float kMinSizeDp = 144.f, kMaxSizeDp = 480.f, kCornerDp = 16.f;
inline int cornerAt(V2 at, float size, float zone = kCornerDp)
{
    const bool l = at.x < zone, r = at.x > size - zone, t = at.y < zone, b = at.y > size - zone;
    return t && l ? 1 : t && r ? 2 : b && r ? 3 : b && l ? 4 : 0;
}
// Dragged `d` (dp) by `corner`: still square (the drag's mean along the corner's diagonal), the opposite corner kept.
inline void resized(V2 at, float size, int corner, V2 d, V2& outAt, float& outSize)
{
    const float sx = corner == 1 || corner == 4 ? -1.f : 1.f, sy = corner == 1 || corner == 2 ? -1.f : 1.f;
    outSize = std::clamp(size + (sx * d.x + sy * d.y) * .5f, kMinSizeDp, kMaxSizeDp);
    const float grow = outSize - size;
    outAt = { sx < 0.f ? at.x - grow : at.x, sy < 0.f ? at.y - grow : at.y };
}
inline void movedTo(V2 at, float& leftDp, float& topDp)
{
    leftDp = at.x;
    topDp  = at.y;
}
// A row of its menu (board 46b): the controller gives each its action, check and keys' meaning.
struct MenuItem
{
    std::string           label, keys;
    bool                  head = false, lineAbove = false;
    std::vector<MenuItem> sub;
};
inline std::vector<MenuItem> menuRows()
{
    auto row = [](const char* label, bool line = false) { MenuItem m; m.label = label; m.lineAbove = line; return m; };
    auto branch = [&](const char* label, std::vector<MenuItem> sub, bool line = false)
    {
        MenuItem m = row(label, line);
        m.sub      = std::move(sub);
        return m;
    };
    MenuItem head = row("This spot");
    head.head     = true;
    MenuItem open = row("Open the world map", true);
    open.keys     = "Ctrl M";
    MenuItem hide = row("Hide the mini map");
    hide.keys     = "Ctrl Shift M";
    return {
        head,
        row("About this land"),
        row("Copy link to this spot"),
        row("Add a mark here"),
        branch("Draw a zone", { row("Rectangle"), row("Circle"), row("Polygon") }),
        branch("Zoom", { row("Very close"), row("Close"), row("Medium"), row("Far"), row("Whole region", true) }, true),
        branch("Turn", { row("North at the top"), row("With the camera") }),
        branch("Show", { row("People"), row("Objects"), row("Chat ranges"), row("Parcel lines", true), row("Land for sale"),
                         row("Who may enter"), row("Marks", true), row("Zones"), row("Pointer coordinates"),
                         row("Line to what you track") }),
        branch("Look", { row("Round"), row("Square"), row("Compass", true), row("Painted terrain", true), row("Terrain map"),
                         row("World map tile"), row("Opacity 100%", true), row("Opacity 75%"),
                         row("Opacity 50%"), row("Opacity 25%") }),
        branch("Region map", { row("Capture"), row("Copy"), row("Save"), row("Import"), row("Delete", true) }),
        open,
        hide,
    };
}

// ---- the scene ----
struct Ground
{
    std::string source;      // the region's ground picture (RmlUi source)
    V2          swOffsetM;   // its south-west corner from you (meters east, north)
    float       widthM = 256.f;
};
struct PersonIn
{
    std::string id;
    V2          offsetM;   // east, north of you
    float       dz = 0.f;  // above you (+)
    bool        friendOf = false;
    RGBA        colour;
};
// A line drawn on the ground (a zone, a chat range, the line to what you track): points in meters east, north of you.
struct Shape
{
    std::vector<V2> ptsM;
    RGBA            colour{ 255, 255, 255, 255 }, fill;
    float           width  = 2.f; // dp
    bool            closed = false, filled = false, dotted = false;
    std::string     name; // (a zone's: drawn over its northmost point)
};
// A mark: a dot in its color and its name beside it.
struct MarkIn
{
    V2          offsetM;
    RGBA        colour{ 255, 255, 255, 255 };
    std::string name;
};
// A zone's outline (the classic map's): 0 a rectangle from two corners, 1 a circle from its center and a point on its edge
// (64 points), 2 a polygon's corners as they are.
inline std::vector<V2> zoneOutlineM(int kind, const std::vector<V2>& pts)
{
    if (kind == 0 && pts.size() >= 2)
        return { pts[0], { pts[1].x, pts[0].y }, pts[1], { pts[0].x, pts[1].y } };
    if (kind == 1 && pts.size() >= 2)
    {
        const float r = std::hypot(pts[1].x - pts[0].x, pts[1].y - pts[0].y);
        std::vector<V2> out;
        for (int i = 0; i < 64; ++i)
        {
            const float a = 6.28318531f * float(i) / 64.f;
            out.push_back({ pts[0].x + r * std::cos(a), pts[0].y + r * std::sin(a) });
        }
        return out;
    }
    return kind == 2 ? pts : std::vector<V2>();
}
// Drawing a polygon: a click this close to its first corner (dp, on the map) closes it, once it has three.
inline bool closesPolygon(const std::vector<V2>& ptsDp, V2 atDp, float tol = 8.f) // (not "near": a Windows macro)
{
    return ptsDp.size() >= 3 && std::fabs(ptsDp[0].x - atDp.x) < tol && std::fabs(ptsDp[0].y - atDp.y) < tol;
}
// The objects' and parcels' picture: the least power of two (64 to 512) whose double covers the map's diagonal, as the
// classic map does.
inline int layerImageSize(float diagPx)
{
    int s = 64;
    while (float(s * 2) < diagPx && s < 512)
        s <<= 1;
    return s;
}
// The pictures are drawn around an anchor and cover `kLayerMargin` times the map's diagonal, so they stay put while
// the map moves less than `kLayerSlack` of it (a redraw then changes only what is in them: the GPU takes a new picture a
// frame or more after its new place applied, the old one showing there); past that, drawn around the map's centre.
constexpr float kLayerMargin = 1.5f, kLayerSlack = .2f;
inline bool layerReanchor(float offsetM, float diagM) { return offsetM > diagM * kLayerSlack; }

struct Inputs
{
    bool                  region = false; // (none while logging in or between regions: nothing is drawn)
    V2                    size;
    float                 pxPerM  = .5f;
    float                 heading = 0.f;
    bool                  turn    = false;
    float                 farM    = 20.f;
    std::vector<Ground>   ground;
    std::vector<PersonIn> people;
    RGBA                  you{ 255, 255, 255, 255 }, cone{ 255, 255, 255, 46 }, edge{ 0, 0, 0, 150 };
    V2                    panM; // where the map's centre is from you (meters east, north): a drag looking around
    std::vector<Shape>    shapes;
    std::vector<MarkIn>   marks;
};
// Something the pointer can rest on or click: a person, or a group of them.
struct Hit
{
    std::vector<std::string> ids;
    V2                       at;
    float                    r = kDotR;
    float                    distM = 0.f;
};
struct Label
{
    V2          at;
    std::string text;
};
struct Composed
{
    ssmap::Scene       scene;
    std::vector<Hit>   hits;
    std::vector<Label> labels; // a group's count, drawn by the document over its dot
    std::vector<Label> names;  // a mark's name, beside it
};

inline Composed compose(const Inputs& in)
{
    Composed out;
    if (!in.region || in.size.x <= 0.f || in.size.y <= 0.f)
        return out;
    const V2 c{ in.size.x * .5f, in.size.y * .5f };
    auto toMap = [&](V2 offsetM, float heading, bool turn, float pxPerM, V2 centre) // (from the map's centre, not you)
    { return ssmm::toMap({ offsetM.x - in.panM.x, offsetM.y - in.panM.y }, heading, turn, pxPerM, centre); };
    const V2 me = toMap({}, in.heading, in.turn, in.pxPerM, c);
    for (const Ground& g : in.ground)
    {
        ssmap::Quad q;
        q.source = g.source;
        const V2 sw = g.swOffsetM, w{ g.widthM, g.widthM };
        q.corners[0] = toMap({ sw.x, sw.y + w.y }, in.heading, in.turn, in.pxPerM, c);       // north-west
        q.corners[1] = toMap({ sw.x + w.x, sw.y + w.y }, in.heading, in.turn, in.pxPerM, c); // north-east
        q.corners[2] = toMap({ sw.x + w.x, sw.y }, in.heading, in.turn, in.pxPerM, c);       // south-east
        q.corners[3] = toMap(sw, in.heading, in.turn, in.pxPerM, c);                         // south-west
        // (a viewer image reaches RmlUi top row first, as any picture: no flip; a v flip mirrored it north to south)
        out.scene.quads.push_back(q);
    }
    for (const Shape& sh : in.shapes)
    {
        ssmap::Path p;
        for (const V2& m : sh.ptsM)
            p.pts.push_back(toMap(m, in.heading, in.turn, in.pxPerM, c));
        p.colour = sh.colour;
        p.width  = sh.width;
        p.closed = sh.closed;
        p.filled = sh.filled;
        p.dotted = sh.dotted;
        p.fill   = sh.fill;
        if (!sh.name.empty() && !p.pts.empty())
        {
            const V2* top = &p.pts[0];
            for (const V2& q : p.pts)
                if (q.y < top->y)
                    top = &q;
            out.names.push_back({ { top->x - 20.f, top->y - 16.f }, sh.name });
        }
        out.scene.paths.push_back(std::move(p));
    }
    for (const MarkIn& m : in.marks)
    {
        const V2 at = toMap(m.offsetM, in.heading, in.turn, in.pxPerM, c);
        out.scene.markers.push_back({ at, 4.5f, m.colour, in.edge, ssmap::Kind::Dot, 0.f });
        if (!m.name.empty())
            out.names.push_back({ { at.x + 8.f, at.y }, m.name });
    }
    out.scene.markers.push_back({ me, kConeR, in.cone, in.cone, ssmap::Kind::Cone, in.turn ? 0.f : in.heading });
    std::vector<Person> on;
    for (const PersonIn& p : in.people)
    {
        const V2    at   = toMap(p.offsetM, in.heading, in.turn, in.pxPerM, c);
        const float dist = std::sqrt(p.offsetM.x * p.offsetM.x + p.offsetM.y * p.offsetM.y + p.dz * p.dz);
        V2          rim;
        float       angle = 0.f;
        if (!rimPoint(at, in.size, 0.f, rim, angle))
        {
            on.push_back({ p.id, at, height(p.dz, in.farM), p.friendOf, p.colour, dist });
            continue;
        }
        if (!p.friendOf)
            continue; // (out of range: only friends are shown, on the rim)
        rimPoint(at, in.size, 6.f, rim, angle);
        out.scene.markers.push_back({ rim, kRimR, p.colour, in.edge, ssmap::Kind::Dot, angle });
        out.hits.push_back({ { p.id }, rim, kRimR, dist });
    }
    for (const Cluster& k : clusters(on))
    {
        if (k.count > 1)
        {
            out.scene.markers.push_back({ k.at, kCrowdR, k.colour, in.edge, ssmap::Kind::Dot, 0.f });
            out.labels.push_back({ k.at, std::to_string(k.count) });
            out.hits.push_back({ k.ids, k.at, kCrowdR, k.distM });
            continue;
        }
        const bool distant = k.h == Height::FarAbove || k.h == Height::FarBelow; // (not "far": a Windows macro)
        if (distant)
            out.scene.markers.push_back({ k.at, kDotR, k.colour, k.colour, ssmap::Kind::Ring, 0.f });
        else
            out.scene.markers.push_back({ k.at, kDotR, k.colour, in.edge, ssmap::Kind::Dot, 0.f });
        if (k.h == Height::Above || k.h == Height::Below)
        {
            const bool up = k.h == Height::Above;
            out.scene.markers.push_back({ { k.at.x, k.at.y + (up ? -7.f : 7.f) }, 3.f, k.colour, k.colour, ssmap::Kind::Tick,
                                          up ? 0.f : 3.14159265f });
        }
        out.hits.push_back({ k.ids, k.at, kDotR, k.distM });
    }
    out.scene.markers.push_back({ me, 6.f, in.you, in.edge, ssmap::Kind::Arrow, in.turn ? 0.f : in.heading });
    return out;
}
} // namespace ssmm
