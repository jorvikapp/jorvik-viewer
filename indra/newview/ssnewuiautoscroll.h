// #703 Wheel-click scrolling in the new interface's windows: press the wheel over a list or a scrolling pane and move the
// pointer away from that spot; it scrolls, faster the farther the pointer is (below: down, above: up). A click or Esc
// stops it; held down and released after moving, the release stops it. The view (ssnewui.cpp) runs it each frame: a
// scrolling pane moves by pixels, a list marked autoscroll (its own rows: Inventory, chat ...) gets wheel steps.
#pragma once

#include <algorithm>
#include <cmath>

namespace ssauto
{
constexpr float kDead      = 10.f;   // UI units around the anchor where nothing scrolls
constexpr float kMaxSpeed  = 2400.f; // UI units a second
constexpr float kStepUnits = 60.f;   // a list's wheel step (about three rows) per this many units scrolled

// The scroll speed for the pointer `offset` UI units below (+) or above (-) the anchor: units a second.
inline float speed(float offset)
{
    const float past = std::fabs(offset) - kDead;
    if (past <= 0.f)
        return 0.f;
    const float v = std::min(past * 6.f, kMaxSpeed);
    return offset < 0.f ? -v : v;
}
// Released after the pointer moved past the dead zone: the wheel was held to scroll (the release stops it); a plain
// click leaves it on until the next click.
inline bool heldRelease(float moved) { return moved > kDead; }
// The wheel steps for `units` scrolled (fractions add up across frames, see take).
inline float listSteps(float units) { return units / kStepUnits; }
// Adds `add` to `acc`; returns the whole steps in it, the rest stays for the next frame.
inline int take(float& acc, float add)
{
    acc += add;
    const int n = int(std::trunc(acc));
    acc -= float(n);
    return n;
}
} // namespace ssauto
