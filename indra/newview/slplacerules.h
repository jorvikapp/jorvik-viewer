/**
 * @file slplacerules.h
 * @brief #703 placement previews (decision 29, boards 33g / 33i): the rules that need no viewer state.
 *        Std-only; host-tested by the placement-previews check (scripts/check/test_place_rules.cpp).
 *
 * What a placement shows depends only on its source (owner, 2026-12-08): an Inventory drag shows the
 * item's thumbnail (or its kind's icon) and name by the pointer and a ring where it lands; Create's
 * shapes and copies of what is selected show a translucent ghost at real size. Nothing is remembered
 * from earlier placements. Where it cannot be placed, the ring (and the ghost) take the error colour and
 * the line under the name says why, with classic's reasons, first the one classic's own refusal path
 * gives.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#pragma once

#include <cmath>
#include <string>

namespace slplace
{
// Where a preview comes from (the only thing that decides what it shows).
enum class Source
{
    None,
    Shape,   // Create: a new shape
    Copy,    // Create with Copy selection: a copy of what is selected
    Item     // an Inventory drag over the world
};
// A ghost for what Create places, a card and a ring for an item: never both, never by history.
inline bool showsGhost(Source s) { return s == Source::Shape || s == Source::Copy; }
inline bool showsRing(Source s) { return s == Source::Item; }
inline bool showsCard(Source s) { return s == Source::Item; }

// Classic's verdict on a placement, as its tools reach it (the drag tool's acceptance and tooltip,
// the Create tool's raycastForNewObjPos and avatar test, RLVa's rez lock) and the parcel's build rule
// (LLViewerParcelMgr::allowAgentBuild).
struct Check
{
    bool        refused = false;   // classic's own refusal (the drag tool's acceptance)
    std::string classicText;       // what classic says with it (its tooltip), if anything
    bool        locked = false;    // RLVa forbids rezzing (ACCEPT_NO_LOCKED / the placer's early return)
    bool        tooFar = false;    // Create: the surface is past MaxSelectDistance (classic refuses)
    bool        onAvatar = false;  // Create: an avatar or an attachment under the pointer (classic refuses)
    bool        noBuild = false;   // the parcel at the point does not let you build
};
struct Line
{
    bool        bad = false;
    std::string text;
};
constexpr const char* kLands      = "Lands on the ring";
constexpr const char* kRefused    = "Can't be placed here";
constexpr const char* kTooFar     = "Too far away to place";
constexpr const char* kOnAvatar   = "Can't be placed on an avatar";
// The line under the name: classic's own words first (its refusal path's text), then RLVa's lock
// (`lockedText`, RLVa's string), the distance, an avatar, the parcel (`noBuildText`, classic's
// "Building/dropping objects not allowed"); otherwise where it lands.
inline Line lineFor(const Check& c, const std::string& lockedText, const std::string& noBuildText)
{
    if (c.refused && !c.classicText.empty())
        return { true, c.classicText };
    if (c.locked)
        return { true, lockedText.empty() ? std::string(kRefused) : lockedText };
    if (c.refused)
        return { true, kRefused };
    if (c.tooFar)
        return { true, kTooFar };
    if (c.onAvatar)
        return { true, kOnAvatar };
    if (c.noBuild)
        return { true, noBuildText.empty() ? std::string(kRefused) : noBuildText };
    return { false, kLands };
}

// Classic's acceptance order (llui.h EAcceptance) as numbers: refused below COPY_SINGLE; a single-item
// acceptance with several items dragged is refused too (classic: TooltipMustSingleDrop).
inline bool dragRefused(int acceptance, int copySingle, int copyMulti, int cargoCount)
{
    if (acceptance < copySingle)
        return true;
    return cargoCount > 1 && acceptance < copyMulti;
}

// The hover changed when the pointer moved or the camera did (classic's checks run once per change,
// never per frame): the pixel, and the camera to a millimetre / a thousandth of its axes.
struct HoverKey
{
    int    x = -1, y = -1;
    double cam[3] = {};
    double at[3]  = {};
    int    parcel = -1;   // the hover parcel's local id: its answer arriving changes the hover
    bool operator==(const HoverKey& o) const
    {
        if (x != o.x || y != o.y || parcel != o.parcel)
            return false;
        for (int i = 0; i < 3; ++i)
            if (std::fabs(cam[i] - o.cam[i]) > 0.001 || std::fabs(at[i] - o.at[i]) > 0.001)
                return false;
        return true;
    }
    bool operator!=(const HoverKey& o) const { return !(*this == o); }
};

// A preview ends when the pointer leaves the world: the tool stops getting hovers (it gets one every
// frame over the world). Shown while the last hover is at most this many frames old.
constexpr unsigned kHoverFrames = 3;
inline bool hoverLive(unsigned lastHoverFrame, unsigned frame)
{
    return frame >= lastHoverFrame && frame - lastHoverFrame <= kHoverFrames;
}

// A hover pick answers from the newest GPU answer, which trails the cursor by a few frames. So the pick
// runs on the frame the hover changed and again each frame for kTrailFrames after, until the answers
// have caught up with the pointer (a still pointer is not picked each frame).
constexpr unsigned kTrailFrames = 4;
inline bool pickDue(bool changed, unsigned changedFrame, unsigned frame)
{
    return changed || (frame >= changedFrame && frame - changedFrame <= kTrailFrames);
}

// Where a box of half extents `half` (its own axes a, b, c after the placement's rotation, as columns)
// rests on a surface with unit normal n: its centre this far out along n, the box's support distance.
inline double restHeight(const double n[3], const double a[3], const double b[3], const double c[3], const double half[3])
{
    auto dot = [&](const double v[3]) { return std::fabs(n[0] * v[0] + n[1] * v[1] + n[2] * v[2]); };
    return half[0] * dot(a) + half[1] * dot(b) + half[2] * dot(c);
}

// The landing ring: its radius (m) and the colours. The kit's surfaces: white on the world, the kit's
// error colour (#ff8a80, the dark theme's `bad`) where it cannot land.
constexpr double kRingRadius = 0.35;
constexpr double kRingInner  = 0.82;   // the band's inner edge, of the radius
constexpr double kRingLift   = 0.02;   // above the surface, against z-fighting (m)
struct Colour { float r, g, b, a; };
inline Colour ringColour(bool bad) { return bad ? Colour{1.f, 0.541f, 0.502f, 0.95f} : Colour{1.f, 1.f, 1.f, 0.9f}; }
inline Colour discColour(bool bad) { return bad ? Colour{1.f, 0.541f, 0.502f, 0.22f} : Colour{0.f, 0.f, 0.f, 0.22f}; }
// The ghost: a light tint and its edges (a shape), the tint alone for a copy (a mesh's edges are noise).
inline Colour ghostFill(bool bad) { return bad ? Colour{1.f, 0.541f, 0.502f, 0.28f} : Colour{1.f, 1.f, 1.f, 0.22f}; }
inline Colour ghostEdge(bool bad, Source s)
{
    if (s != Source::Shape)
        return Colour{0.f, 0.f, 0.f, 0.f};
    return bad ? Colour{1.f, 0.541f, 0.502f, 0.85f} : Colour{1.f, 1.f, 1.f, 0.75f};
}
} // namespace slplace
