// #703 Tests for the placement previews' rules (indra/newview/slplacerules.h; decision 29, boards 33g / 33i): what each
// source shows, the reason line (classic's words first), drag refusal, the hover key, leaving the world, resting height.
#include "slplacerules.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
using namespace slplace;

void sources()
{
    expect(showsGhost(Source::Shape) && showsGhost(Source::Copy) && !showsGhost(Source::Item), "a ghost for Create only");
    expect(showsRing(Source::Item) && !showsRing(Source::Shape) && !showsRing(Source::Copy), "a ring for a drag only");
    expect(showsCard(Source::Item) && !showsCard(Source::Shape) && !showsCard(Source::None), "a card for a drag only");
    expect(!showsGhost(Source::None) && !showsRing(Source::None), "nothing without a source");
    expect(ghostEdge(false, Source::Copy).a == 0.f && ghostEdge(false, Source::Shape).a > 0.f, "a copy has no edges");
    expect(ringColour(true).r == 1.f && ringColour(true).g < 0.6f, "a refused ring takes the error color");
}

void lines()
{
    Check c;
    expect(lineFor(c, "rlv", "nobuild").text == kLands && !lineFor(c, "rlv", "nobuild").bad, "lands on the ring");
    c.noBuild = true;
    expect(lineFor(c, "rlv", "nobuild").text == "nobuild" && lineFor(c, "rlv", "nobuild").bad, "the parcel's reason");
    c.tooFar = true;
    expect(lineFor(c, "rlv", "nobuild").text == kTooFar, "too far before the parcel");
    c.locked = true;
    expect(lineFor(c, "rlv", "nobuild").text == "rlv", "RLVa's lock before the distance");
    c.refused = true;
    c.classicText = "classic says";
    expect(lineFor(c, "rlv", "nobuild").text == "classic says", "classic's own words first");
    Check r;
    r.refused = true;
    expect(lineFor(r, "", "").text == kRefused && lineFor(r, "", "").bad, "a refusal without words");
    Check a;
    a.onAvatar = true;
    expect(lineFor(a, "", "").text == kOnAvatar, "an avatar");
}

void drags()
{
    // EAcceptance: POSTPONED 0, NO 1, NO_CUSTOM 2, NO_LOCKED 3, COPY_SINGLE 4, SINGLE 5, COPY_MULTI 6, MULTI 7
    expect(dragRefused(1, 4, 6, 1) && dragRefused(3, 4, 6, 1), "a denial refuses");
    expect(!dragRefused(5, 4, 6, 1) && !dragRefused(4, 4, 6, 1), "a single acceptance places one");
    expect(dragRefused(5, 4, 6, 3) && !dragRefused(7, 4, 6, 3), "several items need a multi acceptance");
}

void hover()
{
    HoverKey a, b;
    a.x = b.x = 10; a.y = b.y = 20;
    expect(a == b, "same hover");
    b.cam[0] = 0.0005;
    expect(a == b, "under a millimetre is the same hover");
    b.cam[0] = 0.01;
    expect(a != b, "the camera moved");
    b = a; b.x = 11;
    expect(a != b, "the pointer moved");
    b = a; b.parcel = 7;
    expect(a != b, "the parcel answer arriving is a change");
    expect(hoverLive(100, 100) && hoverLive(100, 103) && !hoverLive(100, 104), "the pointer left the world after 3 frames");
    expect(!hoverLive(105, 100), "a stamp from the future (a reset frame count) is stale");
    // A hover pick trails the cursor by a few frames (the newest GPU answer): the pick runs again each frame
    // after the pointer moved, until the answers have caught up, never on a still pointer.
    expect(pickDue(true, 0, 100), "a changed hover is picked");
    expect(pickDue(false, 100, 101) && pickDue(false, 100, 100 + kTrailFrames), "picked again while the answers catch up");
    expect(!pickDue(false, 100, 101 + kTrailFrames), "a still pointer is not picked each frame");
    expect(!pickDue(false, 105, 100), "a stamp from the future is not due");
}

void resting()
{
    const double up[3] = {0, 0, 1}, x[3] = {1, 0, 0}, y[3] = {0, 1, 0}, z[3] = {0, 0, 1};
    const double half[3] = {0.25, 0.5, 1.0};
    expect(std::fabs(restHeight(up, x, y, z, half) - 1.0) < 1e-9, "a box rests on its half height");
    const double side[3] = {1, 0, 0};
    expect(std::fabs(restHeight(side, x, y, z, half) - 0.25) < 1e-9, "on a wall: its half depth");
    const double zero[3] = {0, 0, 0};
    expect(restHeight(up, x, y, z, zero) == 0.0, "Center on: the centre on the surface");
}
} // namespace

int main()
{
    sources();
    lines();
    drags();
    hover();
    resting();
    if (gFailures)
    {
        std::printf("%d failure(s)\n", gFailures);
        return 1;
    }
    std::printf("place rules: ok\n");
    return 0;
}
