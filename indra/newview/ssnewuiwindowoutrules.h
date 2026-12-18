// #703 Own window (decision 36, boards 44 to 44c): the rules of a window out in an operating-system window of its own,
// with no platform in them (scripts/check/test_newui_window_out.cpp tests them on the host).
//
// - One header (board 44b): the OS window has no frame of its own; the kit header is its title bar. Where a point of
//   the window falls (hitTest): the header's free band moves the window, its buttons and anything laid over it take
//   their own presses, Maximize answers as the OS's maximize button (Windows' Snap layouts), a band inside each edge
//   and corner resizes (none while maximized). Maximized or snapped, the corners are square (squareCorners).
// - Taskbar (board 44c): "Chat - Slipstream" (osTitle); the window's glyph on the viewer's dark tile (composeIcon).
// - Drag out and back (board 44): past the viewer's edge the outline of the OS window it will get, under the pointer
//   (pastEdge, outlineAt); an out window let go over the viewer docks at a lit spot or floats there (dropOf).
// - The outline window's painting (Canvas): premultiplied BGRA, for a see-through OS window drawn without the renderer.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace ssout
{
struct Box
{
    float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    bool  contains(float px, float py) const { return w > 0.f && h > 0.f && px >= x && py >= y && px < x + w && py < y + h; }
};

// ---- one header ----
enum class Zone
{
    Client,    // the window's own (its content, a header button, a field)
    Caption,   // the title bar: drag to move, to a screen edge to snap, double-click to maximize
    MaxButton, // the header's Maximize: the OS's maximize button (Snap layouts); its press still goes to the kit
    Left,
    Right,
    Top,
    Bottom,
    TopLeft,
    TopRight,
    BottomLeft,
    BottomRight
};

inline bool resizes(Zone z) { return z != Zone::Client && z != Zone::Caption && z != Zone::MaxButton; }

// The out window's header as laid out, in its framebuffer pixels from its top left.
struct Layout
{
    float            width = 0.f, height = 0.f;
    float            headBottom = 0.f; // the header band: from the window's top to here, across its width
    Box              maxButton;        // Maximize (out only)
    std::vector<Box> controls;         // what takes its own press: the other buttons, a field in the header, a card over it
    float            band   = 6.f;     // the resize band inside each edge
    float            corner = 14.f;    // how far along an edge its corner reaches
    bool             maximized = false; // no resize bands
    bool valid() const { return width > 0.f && height > 0.f && headBottom > 0.f; }
};

// `maximized`: the OS says so (its layout may not be drawn again yet).
inline Zone hitTest(const Layout& l, float px, float py, bool maximized = false)
{
    if (!l.valid() || !std::isfinite(px) || !std::isfinite(py) || px < 0.f || py < 0.f || px >= l.width || py >= l.height)
        return Zone::Client;
    if (!l.maximized && !maximized)
    {
        const bool left = px < l.band, right = px >= l.width - l.band, top = py < l.band, bottom = py >= l.height - l.band;
        const bool nearLeft = px < l.corner, nearRight = px >= l.width - l.corner, nearTop = py < l.corner,
                   nearBottom = py >= l.height - l.corner;
        if ((top && nearLeft) || (left && nearTop))
            return Zone::TopLeft;
        if ((top && nearRight) || (right && nearTop))
            return Zone::TopRight;
        if ((bottom && nearLeft) || (left && nearBottom))
            return Zone::BottomLeft;
        if ((bottom && nearRight) || (right && nearBottom))
            return Zone::BottomRight;
        if (top)
            return Zone::Top;
        if (bottom)
            return Zone::Bottom;
        if (left)
            return Zone::Left;
        if (right)
            return Zone::Right;
    }
    if (py >= l.headBottom)
        return Zone::Client;
    if (l.maxButton.contains(px, py))
        return Zone::MaxButton;
    for (const Box& c : l.controls)
        if (c.contains(px, py))
            return Zone::Client;
    return Zone::Caption;
}

// Maximized, or snapped (against the work area's top and bottom, or one side and the top or bottom): square corners.
inline bool squareCorners(bool maximized, const Box& win, const Box& work, float slack = 2.f)
{
    if (maximized)
        return true;
    if (win.w <= 0.f || win.h <= 0.f || work.w <= 0.f || work.h <= 0.f)
        return false;
    const bool top = std::fabs(win.y - work.y) <= slack, bottom = std::fabs((win.y + win.h) - (work.y + work.h)) <= slack;
    const bool left = std::fabs(win.x - work.x) <= slack, right = std::fabs((win.x + win.w) - (work.x + work.w)) <= slack;
    return (top && bottom && (left || right)) || ((left || right) && (top || bottom) && win.w < work.w - slack &&
                                                  std::fabs(win.h * 2.f - work.h) <= slack * 2.f);
}

// ---- taskbar ----
// The OS window's title: the window's name, then the viewer's ("Chat - Slipstream").
inline std::string osTitle(const std::string& window, const std::string& app)
{
    if (window.empty())
        return app;
    if (app.empty())
        return window;
    return window + " - " + app;
}

// The taskbar icon: `glyph` (RGBA, straight alpha, rows top down, gs x gs; null: none) in the middle of the viewer's
// dark tile (rounded, a hairline edge), `size` x `size` RGBA, straight alpha, top down. Empty: a glyph too large.
inline std::vector<uint8_t> composeIcon(const uint8_t* glyph, int gs, int size)
{
    std::vector<uint8_t> out;
    if (size <= 0 || gs < 0 || gs > size)
        return out;
    out.assign(size_t(size) * size_t(size) * 4u, 0);
    const float r = std::max(2.f, float(size) * 0.22f), half = float(size) * 0.5f;
    const float tile[3] = { 22.f, 26.f, 35.f }, edge[3] = { 52.f, 60.f, 78.f }; // the dark tile and its hairline (board 44c)
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            // the rounded square's signed distance at the pixel's center
            const float qx = std::fabs(float(x) + 0.5f - half) - (half - r), qy = std::fabs(float(y) + 0.5f - half) - (half - r);
            const float sd = std::sqrt(std::max(qx, 0.f) * std::max(qx, 0.f) + std::max(qy, 0.f) * std::max(qy, 0.f)) +
                             std::min(std::max(qx, qy), 0.f) - r;
            const float cover = std::clamp(0.5f - sd, 0.f, 1.f);
            const float rim   = std::clamp(1.f - std::fabs(sd + 0.75f), 0.f, 1.f); // a hairline just inside the edge
            uint8_t*    p     = &out[(size_t(y) * size_t(size) + size_t(x)) * 4u];
            for (int i = 0; i < 3; ++i)
                p[i] = uint8_t(std::lround(tile[i] + (edge[i] - tile[i]) * rim));
            p[3] = uint8_t(std::lround(cover * 255.f));
        }
    if (!glyph)
        return out;
    const int off = (size - gs) / 2;
    for (int y = 0; y < gs; ++y)
        for (int x = 0; x < gs; ++x)
        {
            const uint8_t* s = &glyph[(size_t(y) * size_t(gs) + size_t(x)) * 4u];
            uint8_t*       d = &out[(size_t(y + off) * size_t(size) + size_t(x + off)) * 4u];
            const float    a = float(s[3]) / 255.f, da = float(d[3]) / 255.f, oa = a + da * (1.f - a);
            if (oa <= 0.f)
                continue;
            for (int i = 0; i < 3; ++i)
                d[i] = uint8_t(std::lround((float(s[i]) * a + float(d[i]) * da * (1.f - a)) / oa));
            d[3] = uint8_t(std::lround(oa * 255.f));
        }
    return out;
}

// ---- drag out and back ----
// The pointer (dp from the viewer's top left) past the viewer's edge.
inline bool pastEdge(float px, float py, float viewW, float viewH)
{
    return viewW > 0.f && viewH > 0.f && std::isfinite(px) && std::isfinite(py) && (px < 0.f || py < 0.f || px >= viewW || py >= viewH);
}

// The OS window it will get: at its size, the point it was grabbed by (from its top left) under the pointer.
inline Box outlineAt(float pointerX, float pointerY, float grabX, float grabY, float w, float h)
{
    return { pointerX - grabX, pointerY - grabY, w, h };
}

// The hint ("Let go to put Chat in its own window") w x h: under the pointer, kept `edge` inside the viewer (the viewer
// draws it; the pointer may be past its edge).
inline Box hintNear(float px, float py, float w, float h, float viewW, float viewH, float edge = 8.f)
{
    const float x = std::clamp(px - w * 0.5f, edge, std::max(edge, viewW - edge - w));
    const float y = std::clamp(py + 28.f, edge, std::max(edge, viewH - edge - h));
    return { std::round(x), std::round(y), w, h };
}

inline bool inside(const Box& b, float px, float py) { return b.contains(px, py); }

// A box in SDL's global coordinates as the screen's physical pixels (Windows' outline window), through a window whose SDL
// origin and physical origin are known and whose pixel density is `density` (SDL3 on Windows: 1, its coordinates are
// pixels; a scaled backend: its points).
inline Box toPhysical(const Box& b, float sdlX, float sdlY, float physX, float physY, float density)
{
    const float d = density > 0.f && std::isfinite(density) ? density : 1.f;
    return { physX + (b.x - sdlX) * d, physY + (b.y - sdlY) * d, b.w * d, b.h * d };
}

enum class Drop
{
    Out,   // outside the viewer: it stays out, where the OS put it
    Float, // over the viewer, on no spot: back, floating where it was let go
    Dock   // over a lit spot with room: back, docked there
};
inline Drop dropOf(bool overViewer, bool spotWithRoom)
{
    return !overViewer ? Drop::Out : spotWithRoom ? Drop::Dock : Drop::Float;
}

// Two presses on the header close in time and place (X11: the window manager moves the window on the press, so the
// viewer sees the presses only as SDL's hit-test events and counts the double click itself).
inline bool doubleClick(double t0, float x0, float y0, double t1, float x1, float y1, double maxGap = 0.5, float slop = 4.f)
{
    return t0 >= 0.0 && t1 >= t0 && t1 - t0 <= maxGap && std::fabs(x1 - x0) <= slop && std::fabs(y1 - y0) <= slop;
}

// ---- the outline window's painting: premultiplied BGRA (0xAARRGGBB), rows top down ----
struct Canvas
{
    int                   w = 0, h = 0;
    std::vector<uint32_t> px;
    Canvas(int width, int height) : w(std::max(0, width)), h(std::max(0, height)), px(size_t(w) * size_t(h), 0u) {}
    uint32_t at(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h ? px[size_t(y) * size_t(w) + size_t(x)] : 0u; }
    // `rgb` (0xRRGGBB) at `alpha` over what is there
    void blend(int x, int y, uint32_t rgb, float alpha)
    {
        if (x < 0 || y < 0 || x >= w || y >= h || alpha <= 0.f)
            return;
        alpha            = std::min(alpha, 1.f);
        uint32_t&   d    = px[size_t(y) * size_t(w) + size_t(x)];
        const float inv  = 1.f - alpha;
        auto        chan = [&](int shift, float src) { return uint32_t(std::lround(src * alpha + float((d >> shift) & 0xFF) * inv)) << shift; };
        d = chan(24, 255.f) | chan(16, float((rgb >> 16) & 0xFF)) | chan(8, float((rgb >> 8) & 0xFF)) | chan(0, float(rgb & 0xFF));
    }
};

namespace detail
{
// The rounded box's signed distance at (x, y) (negative inside).
inline float roundDist(const Box& b, float r, float x, float y)
{
    r              = std::clamp(r, 0.f, std::min(b.w, b.h) * 0.5f);
    const float cx = b.x + b.w * 0.5f, cy = b.y + b.h * 0.5f;
    const float qx = std::fabs(x - cx) - (b.w * 0.5f - r), qy = std::fabs(y - cy) - (b.h * 0.5f - r);
    return std::sqrt(std::max(qx, 0.f) * std::max(qx, 0.f) + std::max(qy, 0.f) * std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
}
// How far along the box's outline (clockwise from its top left, past the corner) the point nearest (x, y) is.
inline float along(const Box& b, float r, float x, float y)
{
    r                = std::clamp(r, 0.f, std::min(b.w, b.h) * 0.5f);
    const float top  = b.w - 2.f * r, side = b.h - 2.f * r, arc = 1.5707963f * r;
    const float l = b.x + r, rr = b.x + b.w - r, t = b.y + r, bb = b.y + b.h - r;
    if (x >= l && x <= rr && y < b.y + b.h * 0.5f && y <= t)
        return x - l; // top
    if (y >= t && y <= bb && x > b.x + b.w * 0.5f && x >= rr)
        return top + arc + (y - t); // right
    if (x >= l && x <= rr && y >= bb)
        return top + arc + side + arc + (rr - x); // bottom
    if (y >= t && y <= bb && x <= l)
        return 2.f * top + side + 3.f * arc + (bb - y); // left
    // a corner: its arc from where the straight edge before it ends
    const float cx = x < l ? l : rr, cy = y < t ? t : bb;
    const float a  = std::atan2(std::fabs(y - cy), std::fabs(x - cx)); // 0 along the horizontal edge
    if (cx == rr && cy == t)
        return top + r * (1.5707963f - a);
    if (cx == rr && cy == bb)
        return top + arc + side + r * a;
    if (cx == l && cy == bb)
        return 2.f * top + side + 2.f * arc + r * (1.5707963f - a);
    return 2.f * top + 2.f * side + 3.f * arc + r * a;
}
} // namespace detail

// The rounded box filled with `rgb` at `alpha`, its edge smooth.
inline void fillRound(Canvas& c, const Box& b, float r, uint32_t rgb, float alpha)
{
    const int x0 = std::max(0, int(std::floor(b.x))), y0 = std::max(0, int(std::floor(b.y)));
    const int x1 = std::min(c.w, int(std::ceil(b.x + b.w))), y1 = std::min(c.h, int(std::ceil(b.y + b.h)));
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            c.blend(x, y, rgb, alpha * std::clamp(0.5f - detail::roundDist(b, r, float(x) + 0.5f, float(y) + 0.5f), 0.f, 1.f));
}

// Its edge, `width` wide inside the box; dashed when `dash` > 0 (dash, then gap, along the outline).
inline void strokeRound(Canvas& c, const Box& b, float r, float width, uint32_t rgb, float alpha, float dash, float gap)
{
    const int x0 = std::max(0, int(std::floor(b.x))), y0 = std::max(0, int(std::floor(b.y)));
    const int x1 = std::min(c.w, int(std::ceil(b.x + b.w))), y1 = std::min(c.h, int(std::ceil(b.y + b.h)));
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
        {
            const float fx = float(x) + 0.5f, fy = float(y) + 0.5f, sd = detail::roundDist(b, r, fx, fy);
            float       cover = std::clamp(0.5f - sd, 0.f, 1.f) * std::clamp(0.5f + sd + width, 0.f, 1.f);
            if (cover <= 0.f)
                continue;
            if (dash > 0.f && std::fmod(detail::along(b, r, fx, fy), dash + std::max(0.f, gap)) >= dash)
                continue;
            c.blend(x, y, rgb, alpha * cover);
        }
}
} // namespace ssout
