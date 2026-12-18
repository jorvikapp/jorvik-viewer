// #703 Photo Studio's color wheel face in the new interface (decision 31, board 37): a dark disc whose hue shows only
// near the rim, a short neutral cross at the centre, a thin rim, and the puck as a hollow white ring with a dark edge.
// One mesh in dp for <psplot> (slphotostudioplot.h). Pure: the hue-to-colour mapping is passed in (the wheel model's
// ringColor in the viewer), so the ring and the puck use the same basis and the host test needs no viewer code.
#pragma once

#include "slphotostudiopage.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sswheel
{
struct Rgb
{
    float r = 0.f, g = 0.f, b = 0.f; // 0..1
};

// The board's face colour (#171b24), its rim (borderStrong) and the cross (white at 18%).
inline constexpr std::uint8_t kFace[3] = { 23, 27, 36 };
inline constexpr std::uint8_t kRim[4]  = { 58, 64, 78, 255 };
inline constexpr std::uint8_t kCross[4] = { 255, 255, 255, 46 };
inline constexpr float kPuckR = 4.f; // the puck's ring radius in dp (10 dp across)

// How much the dark face covers the hue at a fraction t of the radius (the board's radial gradient:
// solid to 52%, 95% there, 65% at 80%, clear at the rim).
inline float faceCover(float t)
{
    if (t <= 0.52f)
        return 1.f;
    if (t <= 0.8f)
        return 0.95f + (0.65f - 0.95f) * (t - 0.52f) / 0.28f;
    return 0.65f * std::max(0.f, (1.f - t) / 0.2f);
}

// The hue as the board draws it: the model's colour, softened toward grey.
inline Rgb soften(Rgb c)
{
    const auto f = [](float v) { return std::clamp(0.12f + v * 0.72f, 0.f, 1.f); };
    return { f(c.r), f(c.g), f(c.b) };
}

inline std::uint8_t u8(float v) { return (std::uint8_t)std::clamp(int(std::lround(v * 255.f)), 0, 255); }

inline void push(slps::Mesh& m, float x, float y, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a)
{
    m.vertices.push_back({ x, y, r, g, b, a });
}

inline void ringStroke(slps::Mesh& m, float cx, float cy, float rad, float width, const std::uint8_t c[4], int steps)
{
    const float pi2 = 6.28318530718f;
    for (int i = 0; i < steps; ++i)
    {
        const float a0 = pi2 * float(i) / float(steps), a1 = pi2 * float(i + 1) / float(steps);
        const float ri = rad - width * 0.5f, ro = rad + width * 0.5f;
        m.quad(cx + std::cos(a0) * ri, cy - std::sin(a0) * ri, cx + std::cos(a0) * ro, cy - std::sin(a0) * ro,
               cx + std::cos(a1) * ro, cy - std::sin(a1) * ro, cx + std::cos(a1) * ri, cy - std::sin(a1) * ri, c[0], c[1], c[2], c[3]);
    }
}

// The face for a plot of wDp x hDp. `hue` in radians (the model's), `frac` the tint's strength 0..1 (may pass 1 a
// little: the model's corners), y up as the model draws it. Returns the wheel's radius in dp.
template <typename RingColor>
float face(slps::Mesh& out, float wDp, float hDp, float hue, float frac, bool dragging, RingColor ringColor)
{
    out.clear();
    const float pi2    = 6.28318530718f;
    const float side   = std::min(std::min(wDp, hDp), 96.f);
    const float cx     = wDp * 0.5f, cy = hDp * 0.5f;
    const float radius = std::max(1.f, side * 0.5f - 1.f);
    constexpr int steps = 96;
    // Bands from the solid middle to the rim, each vertex the hue under the face's cover at its radius.
    const float bands[] = { 0.52f, 0.66f, 0.8f, 0.9f, 1.f };
    // The solid middle: a fan.
    {
        const int base = int(out.vertices.size());
        push(out, cx, cy, kFace[0], kFace[1], kFace[2], 255);
        for (int i = 0; i <= steps; ++i)
        {
            const float a = pi2 * float(i) / float(steps);
            push(out, cx + std::cos(a) * radius * bands[0], cy - std::sin(a) * radius * bands[0], kFace[0], kFace[1], kFace[2], 255);
        }
        for (int i = 0; i < steps; ++i)
            for (int k : { 0, i + 1, i + 2 })
                out.indices.push_back(base + k);
    }
    for (size_t b = 0; b + 1 < std::size(bands); ++b)
        for (int i = 0; i < steps; ++i)
        {
            const float a0 = pi2 * float(i) / float(steps), a1 = pi2 * float(i + 1) / float(steps);
            const int base = int(out.vertices.size());
            for (const auto& [a, t] : { std::pair{ a0, bands[b] }, std::pair{ a0, bands[b + 1] }, std::pair{ a1, bands[b + 1] }, std::pair{ a1, bands[b] } })
            {
                const Rgb   h = soften(ringColor(a));
                const float k = faceCover(t);
                const auto  mix = [k](std::uint8_t f, float v) { return u8(float(f) / 255.f * k + v * (1.f - k)); };
                push(out, cx + std::cos(a) * radius * t, cy - std::sin(a) * radius * t, mix(kFace[0], h.r), mix(kFace[1], h.g), mix(kFace[2], h.b), 255);
            }
            for (int k : { 0, 1, 2, 0, 2, 3 })
                out.indices.push_back(base + k);
        }
    ringStroke(out, cx, cy, radius, 1.f, kRim, steps);
    // The neutral cross: 14 dp each way, thin and faint.
    out.quad(cx - 7.f, cy - 0.5f, cx + 7.f, cy - 0.5f, cx + 7.f, cy + 0.5f, cx - 7.f, cy + 0.5f, kCross[0], kCross[1], kCross[2], kCross[3]);
    out.quad(cx - 0.5f, cy - 7.f, cx + 0.5f, cy - 7.f, cx + 0.5f, cy + 7.f, cx - 0.5f, cy + 7.f, kCross[0], kCross[1], kCross[2], kCross[3]);
    // The puck: a dark edge, then the white ring (a little larger while dragged).
    const float f  = std::clamp(frac, 0.f, 1.1f);
    const float px = cx + std::cos(hue) * f * radius, py = cy - std::sin(hue) * f * radius;
    const float pr = dragging ? kPuckR + 1.f : kPuckR;
    const std::uint8_t edge[4]  = { 0, 0, 0, 170 };
    const std::uint8_t white[4] = { 255, 255, 255, 255 };
    ringStroke(out, px, py, pr + 1.5f, 1.f, edge, 24);
    ringStroke(out, px, py, pr, 2.f, white, 24);
    return radius;
}
} // namespace sswheel
