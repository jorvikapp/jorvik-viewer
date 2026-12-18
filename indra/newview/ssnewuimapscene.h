// #703 A map as one piece of geometry (decision 38, boards 46-46d): what the mini map and the world map draw, in dp
// inside the map element, and the mesh it becomes. No RmlUi here (the host compiler tests it, scripts/check/
// test_newui_maps.cpp); ssnewuimapelement.h turns the batches into RmlUi geometry and rebuilds them only when the scene
// changed.
//   Quad:   a picture (a region's ground, a map tile, the object image) by its RmlUi source, any four corners.
//   Path:   a line through points (parcel lines, zones, chat ranges, the line to what you track); closed, filled, dotted.
//   Marker: a dot (a person), a ring (a person far above or below, a friend), the you-arrow, a height tick, the view cone.
// Angles are radians from up (north on the screen), clockwise.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace ssmap
{
struct V2
{
    float x = 0.f, y = 0.f;
    bool operator==(const V2& o) const { return x == o.x && y == o.y; }
};
struct RGBA
{
    uint8_t r = 255, g = 255, b = 255, a = 255;
    bool operator==(const RGBA& o) const { return r == o.r && g == o.g && b == o.b && a == o.a; }
};
struct Quad
{
    std::string source;
    V2   corners[4];                                  // clockwise from the top left
    V2   uv[4] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    RGBA tint;
    bool operator==(const Quad& o) const
    {
        for (int i = 0; i < 4; ++i)
            if (!(corners[i] == o.corners[i]) || !(uv[i] == o.uv[i]))
                return false;
        return source == o.source && tint == o.tint;
    }
};
struct Path
{
    std::vector<V2> pts;
    RGBA  colour;
    float width  = 1.f; // dp
    bool  closed = false, filled = false, dotted = false;
    RGBA  fill;
    bool operator==(const Path& o) const
    {
        return pts == o.pts && colour == o.colour && width == o.width && closed == o.closed && filled == o.filled &&
               dotted == o.dotted && fill == o.fill;
    }
};
enum class Kind { Dot, Ring, Arrow, Cone, Tick };
struct Marker
{
    V2    at;
    float r = 4.f; // dp
    RGBA  fill, edge;
    Kind  kind  = Kind::Dot;
    float angle = 0.f;
    bool operator==(const Marker& o) const
    {
        return at == o.at && r == o.r && fill == o.fill && edge == o.edge && kind == o.kind && angle == o.angle;
    }
};
struct Scene
{
    std::vector<Quad>   quads;
    std::vector<Path>   paths;
    std::vector<Marker> markers;
    bool operator==(const Scene& o) const { return quads == o.quads && paths == o.paths && markers == o.markers; }
    bool empty() const { return quads.empty() && paths.empty() && markers.empty(); }
};

struct Vertex
{
    V2   p;  // pixels
    RGBA c;
    V2   uv;
};
// One draw: the quads of one picture, or (source "") the lines and markers over them.
struct Batch
{
    std::string         source;
    std::vector<Vertex> vertices;
    std::vector<int>    indices;
};

namespace detail
{
constexpr int   kRound = 24;  // a dot's sides
constexpr int   kCone  = 12;  // the view cone's arc steps
constexpr float kEdge  = 1.5f; // dp: a dot's or ring's edge
inline V2 along(V2 at, float angle, float d) { return { at.x + d * std::sin(angle), at.y - d * std::cos(angle) }; }
struct Out
{
    Batch& b;
    float  dp;
    int add(V2 p, RGBA c, V2 uv = {})
    {
        b.vertices.push_back({ { p.x * dp, p.y * dp }, c, uv });
        return int(b.vertices.size()) - 1;
    }
    void tri(int a, int c, int d) { b.indices.insert(b.indices.end(), { a, c, d }); }
    void quad(V2 a, V2 c, V2 d, V2 e, RGBA col)
    {
        const int i = add(a, col), j = add(c, col), k = add(d, col), l = add(e, col);
        tri(i, j, k);
        tri(i, k, l);
    }
    void segment(V2 a, V2 c, float w, RGBA col)
    {
        const float dx = c.x - a.x, dy = c.y - a.y, len = std::sqrt(dx * dx + dy * dy);
        if (len <= 0.f)
            return;
        const float nx = -dy / len * w * .5f, ny = dx / len * w * .5f;
        quad({ a.x + nx, a.y + ny }, { c.x + nx, c.y + ny }, { c.x - nx, c.y - ny }, { a.x - nx, a.y - ny }, col);
    }
    void ring(V2 at, float outer, float inner, RGBA col)
    {
        const int base = int(b.vertices.size());
        for (int i = 0; i < kRound; ++i)
        {
            const float a = 6.2831853f * float(i) / float(kRound);
            add(along(at, a, outer), col);
            add(along(at, a, inner), col);
        }
        for (int i = 0; i < kRound; ++i)
        {
            const int o = base + 2 * i, n = base + 2 * ((i + 1) % kRound);
            tri(o, n, o + 1);
            tri(o + 1, n, n + 1);
        }
    }
};
} // namespace detail

// The scene as draws, positions in pixels (dp times `dp`).
inline std::vector<Batch> build(const Scene& s, float dp)
{
    std::vector<Batch> out;
    for (const Quad& q : s.quads)
    {
        Batch* b = nullptr;
        for (Batch& have : out)
            if (have.source == q.source)
                b = &have;
        if (!b)
        {
            out.push_back({ q.source, {}, {} });
            b = &out.back();
        }
        detail::Out o{ *b, dp };
        const int i = o.add(q.corners[0], q.tint, q.uv[0]), j = o.add(q.corners[1], q.tint, q.uv[1]),
                  k = o.add(q.corners[2], q.tint, q.uv[2]), l = o.add(q.corners[3], q.tint, q.uv[3]);
        o.tri(i, j, k);
        o.tri(i, k, l);
    }
    if (s.paths.empty() && s.markers.empty())
        return out;
    out.push_back({});
    detail::Out o{ out.back(), dp };
    for (const Path& p : s.paths)
    {
        const size_t n = p.pts.size();
        if (p.filled && n >= 3)
        {
            // (a fan from the first point: a zone or a parcel is drawn as you would walk round it)
            const int base = int(o.b.vertices.size());
            for (const V2& v : p.pts)
                o.add(v, p.fill);
            for (size_t i = 1; i + 1 < n; ++i)
                o.tri(base, base + int(i), base + int(i) + 1);
        }
        const size_t segs = n < 2 ? 0 : (p.closed && n >= 3 ? n : n - 1);
        for (size_t i = 0; i < segs; ++i)
        {
            const V2 a = p.pts[i], c = p.pts[(i + 1) % n];
            if (!p.dotted)
            {
                o.segment(a, c, p.width, p.colour);
                continue;
            }
            const float dx = c.x - a.x, dy = c.y - a.y, len = std::sqrt(dx * dx + dy * dy);
            const float dash = 3.f * p.width, gap = 2.f * p.width;
            for (float t = 0.f; len > 0.f && t < len; t += dash + gap)
            {
                const float e = std::min(t + dash, len);
                o.segment({ a.x + dx * t / len, a.y + dy * t / len }, { a.x + dx * e / len, a.y + dy * e / len }, p.width, p.colour);
            }
        }
    }
    for (const Marker& m : s.markers)
    {
        switch (m.kind)
        {
        case Kind::Dot:
        {
            const int centre = o.add(m.at, m.fill);
            for (int i = 0; i < detail::kRound; ++i)
                o.add(detail::along(m.at, 6.2831853f * float(i) / float(detail::kRound), m.r), m.fill);
            for (int i = 0; i < detail::kRound; ++i)
                o.tri(centre, centre + 1 + i, centre + 1 + (i + 1) % detail::kRound);
            o.ring(m.at, m.r, std::max(0.f, m.r - detail::kEdge), m.edge);
            break;
        }
        case Kind::Ring:
            o.ring(m.at, m.r, std::max(0.f, m.r - detail::kEdge), m.edge);
            break;
        case Kind::Arrow:
        {
            const int tip   = o.add(detail::along(m.at, m.angle, m.r * 1.3f), m.fill);
            const int left  = o.add(detail::along(m.at, m.angle - 2.5f, m.r), m.fill);
            const int notch = o.add(detail::along(m.at, m.angle + 3.14159265f, m.r * .4f), m.fill);
            const int right = o.add(detail::along(m.at, m.angle + 2.5f, m.r), m.fill);
            o.tri(tip, left, notch);
            o.tri(tip, notch, right);
            break;
        }
        case Kind::Tick:
        {
            const int a = o.add(detail::along(m.at, m.angle, m.r), m.fill);
            const int b = o.add(detail::along(m.at, m.angle + 2.3f, m.r * .8f), m.fill);
            const int c = o.add(detail::along(m.at, m.angle - 2.3f, m.r * .8f), m.fill);
            o.tri(a, b, c);
            break;
        }
        case Kind::Cone:
        {
            const int   centre = o.add(m.at, m.fill);
            const float half   = .5236f; // 30 degrees either side of the view
            for (int i = 0; i < detail::kCone; ++i)
                o.add(detail::along(m.at, m.angle - half + 2.f * half * float(i) / float(detail::kCone - 1), m.r), m.fill);
            for (int i = 0; i + 1 < detail::kCone; ++i)
                o.tri(centre, centre + 1 + i, centre + 2 + i);
            break;
        }
        }
    }
    return out;
}

inline size_t vertexCount(const Scene& s)
{
    size_t n = 0;
    for (const Batch& b : build(s, 1.f))
        n += b.vertices.size();
    return n;
}
} // namespace ssmap
