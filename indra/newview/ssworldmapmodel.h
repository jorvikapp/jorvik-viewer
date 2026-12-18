// #703 The world map's rules (decision 38, boards 46c and 46d): its zoom, the map server's tiles it asks for, search
// results in groups, the location card's line and the friend list. Standard headers only (scripts/check/
// test_newui_maps.cpp); the window (ssnewuiworldmap.cpp) gives it the viewer's numbers.
#pragma once

#include <cctype>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace sswm
{
constexpr double kRegionM = 256.0;                 // a map tile's region (REGION_WIDTH_METERS)
constexpr float  kMinPx = 16.f, kMaxPx = 512.f;    // pixels a region, far out to close in
constexpr float  kZoomStep = 1.2f;                 // a wheel click
constexpr int    kLevels = 8;                      // the map server's levels (LLWorldMipmap::MAP_LEVELS)

struct D2
{
    double x = 0.0, y = 0.0; // global meters east, north
};
struct P2
{
    float x = 0.f, y = 0.f; // pixels, y down
};
struct View
{
    D2    centre;
    float pxPerRegion = 64.f;
};

// The spot `at` (pixels from the view's centre, y down) names.
inline D2 spotAt(const View& v, P2 at)
{
    const double m = kRegionM / double(v.pxPerRegion);
    return { v.centre.x + double(at.x) * m, v.centre.y - double(at.y) * m };
}
// Closer (`clicks` > 0) or farther, the spot under the pointer kept under it.
inline View zoom(const View& v, int clicks, P2 at)
{
    const D2 spot = spotAt(v, at);
    View     out  = v;
    out.pxPerRegion = std::clamp(v.pxPerRegion * std::pow(kZoomStep, float(clicks)), kMinPx, kMaxPx);
    const double m  = kRegionM / double(out.pxPerRegion);
    out.centre      = { spot.x - double(at.x) * m, spot.y + double(at.y) * m };
    return out;
}

// A pick glides the map to it (owner, 2026-12-15): from where the map is, or from `reach` meters short of a far one
// (a glide across the grid would load every tile on the way); eased out, `t` 0..1 of its time.
inline D2 glideFrom(D2 from, D2 to, double reach)
{
    const double dx = to.x - from.x, dy = to.y - from.y, d = std::hypot(dx, dy);
    if (d <= reach || d <= 0.0)
        return from;
    return { to.x - dx / d * reach, to.y - dy / d * reach };
}
inline D2 glideAt(D2 from, D2 to, double t)
{
    t = std::clamp(t, 0.0, 1.0);
    const double k = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
    return { from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k };
}

// The map server's level for a zoom (LLWorldMipmap::scaleToLevel): 1 is a region a tile, each level doubles it.
inline int mipLevel(float pxPerRegion)
{
    if (pxPerRegion <= 0.f)
        return kLevels;
    const int level = int(std::floor(std::log2(float(kRegionM) / pxPerRegion) + 1.f));
    return std::clamp(level, 1, kLevels);
}

struct TileRef
{
    uint32_t gx = 0, gy = 0; // its south-west region (grid), a multiple of its span
    int      level = 1;
    P2       at, size;       // its top left from the view's top left, its size (pixels)
};
// The tiles covering a view `size` pixels across, at its level or (past `budget`) coarser ones.
// The map server's tiles at one level covering the view (a level's tiles start on multiples of its span).
inline std::vector<TileRef> tilesAt(const View& v, P2 size, int level)
{
    std::vector<TileRef> out;
    if (v.pxPerRegion <= 0.f || size.x <= 0.f || size.y <= 0.f || level < 1 || level > kLevels)
        return out;
    const double cx = v.centre.x / kRegionM, cy = v.centre.y / kRegionM; // in regions
    const double hw = double(size.x) * .5 / v.pxPerRegion, hh = double(size.y) * .5 / v.pxPerRegion;
    const double span = double(1u << (level - 1));
    const double x0   = std::floor(std::max(0.0, cx - hw) / span) * span, y0 = std::floor(std::max(0.0, cy - hh) / span) * span;
    const double x1 = cx + hw, y1 = cy + hh;
    for (double gy = y0; gy < y1; gy += span)
        for (double gx = x0; gx < x1; gx += span)
        {
            TileRef t;
            t.gx    = uint32_t(gx);
            t.gy    = uint32_t(gy);
            t.level = level;
            t.size  = { float(span * v.pxPerRegion), float(span * v.pxPerRegion) };
            t.at    = { float(double(size.x) * .5 + (gx - cx) * v.pxPerRegion), float(double(size.y) * .5 - (gy + span - cy) * v.pxPerRegion) };
            out.push_back(t);
        }
    return out;
}
// The tiles the zoom wants: its level, or coarser while that would take more than `budget` tiles.
inline std::vector<TileRef> tiles(const View& v, P2 size, size_t budget = 48)
{
    if (v.pxPerRegion <= 0.f || size.x <= 0.f || size.y <= 0.f)
        return {};
    for (int level = mipLevel(v.pxPerRegion); level <= kLevels; ++level)
    {
        std::vector<TileRef> out = tilesAt(v, size, level);
        if (out.size() <= budget || level == kLevels)
            return out;
    }
    return {};
}
// While the wanted level's tiles load, the ones already here stand in (as the classic map): every coarser level,
// coarsest first, then every finer one, finest last (a zoom far out from close in has only the close ones); the
// wanted level draws over them.
inline std::vector<int> standInLevels(int level)
{
    std::vector<int> out;
    for (int l = kLevels; l > level; --l)
        out.push_back(l);
    for (int l = level - 1; l >= 1; --l)
        out.push_back(l);
    return out;
}
constexpr size_t kStandInMost = 2048; // a stand-in level's tiles looked up at most (far out, the finest are skipped)

// A search result (board 46d): a region or a place, its second line, where it is; `letter` its group's.
struct Result
{
    enum Kind
    {
        Region,
        Place
    } kind = Region;
    std::string name, sub;
    D2          pos;
    char        letter = 'R';
};
// Regions first, then places, each in the order found.
inline std::vector<Result> group(std::vector<Result> in)
{
    std::stable_sort(in.begin(), in.end(), [](const Result& a, const Result& b) { return a.kind < b.kind; });
    for (Result& r : in)
        r.letter = r.kind == Result::Region ? 'R' : 'P';
    return in;
}
// A region's second line: its rating, and how many people are there.
inline std::string regionSub(const std::string& rating, int people)
{
    if (people <= 0)
        return rating;
    return rating + " \xc2\xb7 " + std::to_string(people) + (people == 1 ? " person" : " people");
}

// The search field (board 46d): what to send, trimmed, once it has 2 characters and 250 ms passed since the last key.
constexpr double kQueryWait = .25;
inline bool querySend(const std::string& text, double typedAt, double now, std::string& out)
{
    const size_t b = text.find_first_not_of(" \t"), e = text.find_last_not_of(" \t");
    const std::string t = b == std::string::npos ? std::string() : text.substr(b, e - b + 1);
    if (t.size() < 2 || now - typedAt < kQueryWait - 1e-9)
        return false;
    out = t;
    return true;
}
// A name that holds the query, any case.
inline bool nameMatches(std::string name, std::string query)
{
    auto low = [](std::string& v) { for (char& c : v) c = char(std::tolower(static_cast<unsigned char>(c))); };
    low(name);
    low(query);
    return name.find(query) != std::string::npos;
}

// A reply belongs to the latest query (ids count up and wrap): older ones are dropped.
inline bool newer(uint32_t reply, uint32_t current) { return int32_t(reply - current) >= 0; }

// The location card's line: the rating, then the spot in the region (whole meters).
inline std::string cardCoords(float x, float y, float z, const std::string& rating)
{
    auto r = [](float v) { return std::to_string(long(std::lround(v))); };
    return rating + " \xc2\xb7 " + r(x) + ", " + r(y) + ", " + r(z);
}

// The friend list (board 46c): friends whose location you may see.
struct FriendIn
{
    std::string id, name;
    bool        located = false;
    std::string region;
    bool        here = false; // in your region
};
struct FriendRow
{
    std::string id, name, sub;
};
inline std::vector<FriendRow> friendRows(const std::vector<FriendIn>& in)
{
    std::vector<FriendRow> out;
    for (const FriendIn& f : in) // (all at once: the region follows when their spot comes)
        out.push_back({ f.id, f.name, !f.located ? std::string() : f.here ? f.region + ", where you are" : f.region });
    auto lower = [](std::string s)
    {
        for (char& c : s)
            c = char(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    std::stable_sort(out.begin(), out.end(), [&](const FriendRow& a, const FriendRow& b) { return lower(a.name) < lower(b.name); });
    return out;
}

// ---- the window (decision 38, boards 46c / 46d) ----
// A spot's pixel from the view's centre (y down): the inverse of spotAt.
inline P2 toView(const View& v, D2 spot)
{
    const double px = double(v.pxPerRegion) / kRegionM;
    return { float((spot.x - v.centre.x) * px), float((v.centre.y - spot.y) * px) };
}
// Region names show from 64 px a region (farther out they would cover the map).
inline bool namesShown(float pxPerRegion) { return pxPerRegion >= 64.f; }
// A friend's marker and row: the first letters of their first two words (a UTF-8 letter kept whole).
inline std::string initials(const std::string& name)
{
    std::string out;
    size_t      i = 0;
    for (int words = 0; words < 2; ++words)
    {
        while (i < name.size() && name[i] == ' ')
            ++i;
        if (i >= name.size())
            break;
        size_t n = 1;
        while (i + n < name.size() && (static_cast<unsigned char>(name[i + n]) & 0xC0) == 0x80)
            ++n;
        std::string letter = name.substr(i, n);
        if (n == 1)
            letter[0] = char(std::toupper(static_cast<unsigned char>(letter[0])));
        out += letter;
        while (i < name.size() && name[i] != ' ')
            ++i;
    }
    return out;
}
// What the card is for, and its buttons: Teleport (filled) and Show the way, a star for a place, the rest in More.
enum class Pick
{
    None,
    Friend,
    Spot,
    Region,
    Place,
    Landmark
};
struct Card
{
    std::vector<std::string> buttons, more;
    bool                     star = false;
};
inline Card card(Pick p)
{
    Card c;
    if (p == Pick::None)
        return c;
    c.buttons = { "Teleport", "Show the way" };
    c.more    = { "Copy link" };
    if (p == Pick::Friend)
        c.more.insert(c.more.end(), { "Profile", "Send message" });
    else if (p == Pick::Place)
    {
        c.star = true;
        c.more.push_back("About this place");
    }
    else if (p == Pick::Spot)
        c.more.push_back("About this land");
    return c;
}
// The chips over the map, and More's rows: the classic map's settings.
struct Chip
{
    std::string label, setting;
};
inline std::vector<Chip> chips() { return { { "People", "MapShowPeople" }, { "Events", "MapShowEvents" }, { "Land for sale", "MapShowLandForSale" } }; }
inline std::vector<Chip> moreChips()
{
    return { { "Infohubs", "MapShowInfohubs" }, { "Moderate events", "ShowMatureEvents" }, { "Adult events", "ShowAdultEvents" } };
}

// Where each friend who shares it is (FindAgent replies), with when it came.
struct Seen
{
    D2     pos;
    double at = 0.0;
};
constexpr double kAskEvery = 30.0, kForgetAfter = 90.0;
constexpr size_t kAskAtOnce = 20;
// Only friends who still share their location and are online stay.
inline void keepOnly(std::map<std::string, Seen>& seen, const std::vector<std::string>& sharing)
{
    for (auto it = seen.begin(); it != seen.end();)
        it = std::find(sharing.begin(), sharing.end(), it->first) == sharing.end() ? seen.erase(it) : std::next(it);
}
// A place not heard of again for `ttl` seconds goes.
inline void expire(std::map<std::string, Seen>& seen, double now, double ttl = kForgetAfter)
{
    for (auto it = seen.begin(); it != seen.end();)
        it = now - it->second.at > ttl ? seen.erase(it) : std::next(it);
}
// Whom to ask now: each friend every `every` seconds, at most `max` at once (the rest next time).
inline std::vector<std::string> due(const std::vector<std::string>& who, const std::map<std::string, double>& asked, double now,
                                    double every = kAskEvery, size_t max = kAskAtOnce)
{
    std::vector<std::string> out;
    for (const std::string& id : who)
    {
        const auto it = asked.find(id);
        if (it == asked.end() || now - it->second >= every)
            out.push_back(id);
        if (out.size() >= max)
            break;
    }
    return out;
}
} // namespace sswm
