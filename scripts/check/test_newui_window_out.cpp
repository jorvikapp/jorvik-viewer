// #703 Tests for the Own window rules (indra/newview/ssnewuiwindowoutrules.h; decision 36, boards 44 to 44c): the out
// window's hit-test regions from its header's layout, square corners when maximized or snapped, the taskbar title, the
// drag-out outline and drop, the drag-back drop, the X11 double click on the header, the taskbar icon's tile and the
// outline window's painting.
#include "ssnewuiwindowoutrules.h"

#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
unsigned alphaOf(uint32_t p) { return p >> 24; }
} // namespace

int main()
{
    using namespace ssout;

    // ---- the hit test: a 600 x 400 window, its header 44 px tall, ⋯ / minimize / maximize / close at its right ----
    Layout l;
    l.width      = 600.f;
    l.height     = 400.f;
    l.headBottom = 44.f;
    l.band       = 6.f;
    l.corner     = 14.f;
    l.maxButton  = { 520.f, 12.f, 26.f, 26.f };
    l.controls   = { { 460.f, 12.f, 26.f, 26.f }, { 490.f, 12.f, 26.f, 26.f }, { 550.f, 12.f, 26.f, 26.f } };
    expect(l.valid(), "a laid-out header is valid");
    expect(hitTest(l, 200.f, 25.f) == Zone::Caption, "the header's free band is the title bar");
    expect(hitTest(l, 20.f, 25.f) == Zone::Caption, "the icon and title are the title bar too");
    expect(hitTest(l, 470.f, 25.f) == Zone::Client, "the more button takes its own press");
    expect(hitTest(l, 500.f, 25.f) == Zone::Client, "minimize takes its own press");
    expect(hitTest(l, 530.f, 25.f) == Zone::MaxButton, "maximize answers as the maximize button (Snap layouts)");
    expect(hitTest(l, 560.f, 25.f) == Zone::Client, "close takes its own press");
    expect(hitTest(l, 200.f, 200.f) == Zone::Client, "the body is the window's");
    expect(hitTest(l, 200.f, 44.f) == Zone::Client, "the header ends at its bottom");
    expect(hitTest(l, 200.f, 2.f) == Zone::Top, "the top edge resizes");
    expect(hitTest(l, 200.f, 398.f) == Zone::Bottom, "the bottom edge resizes");
    expect(hitTest(l, 1.f, 200.f) == Zone::Left, "the left edge resizes");
    expect(hitTest(l, 597.f, 200.f) == Zone::Right, "the right edge resizes");
    expect(hitTest(l, 2.f, 2.f) == Zone::TopLeft, "the top-left corner");
    expect(hitTest(l, 10.f, 3.f) == Zone::TopLeft, "the top edge near the left corner is the corner");
    expect(hitTest(l, 598.f, 10.f) == Zone::TopRight, "the right edge near the top is the corner");
    expect(hitTest(l, 598.f, 398.f) == Zone::BottomRight, "the bottom-right corner");
    expect(hitTest(l, 2.f, 390.f) == Zone::BottomLeft, "the left edge near the bottom is the corner");
    expect(resizes(Zone::BottomRight) && resizes(Zone::Top) && !resizes(Zone::Caption) && !resizes(Zone::MaxButton),
           "resize zones");
    // a field laid over the header (Settings' search) and a card over it take their presses
    Layout f = l;
    f.controls.push_back({ 100.f, 10.f, 200.f, 30.f });
    expect(hitTest(f, 150.f, 25.f) == Zone::Client, "a field in the header is the window's");
    expect(hitTest(f, 350.f, 25.f) == Zone::Caption, "beside the field the header still moves the window");
    // maximized: no resize bands, the header reaches the top
    Layout m = l;
    m.maximized = true;
    expect(hitTest(m, 200.f, 2.f) == Zone::Caption, "maximized: the top is the title bar, no resize");
    expect(hitTest(m, 1.f, 200.f) == Zone::Client, "maximized: no left band");
    expect(hitTest(m, 530.f, 25.f) == Zone::MaxButton, "maximized: maximize (restore) still answers");
    // the OS says maximized (the layout not drawn again yet): no bands either
    expect(hitTest(l, 200.f, 2.f, true) == Zone::Caption && hitTest(l, 1.f, 200.f, true) == Zone::Client,
           "maximized by the OS: no resize bands");
    // not laid out yet: all the window's (never a title bar over controls it cannot see)
    Layout none;
    expect(!none.valid() && hitTest(none, 10.f, 10.f) == Zone::Client, "no layout: client");
    expect(hitTest(l, -1.f, 10.f) == Zone::Client && hitTest(l, 10.f, 400.f) == Zone::Client, "outside: client");

    // ---- square corners: maximized or snapped ----
    const Box work{ 0.f, 0.f, 1920.f, 1040.f };
    expect(squareCorners(true, { 100.f, 100.f, 400.f, 300.f }, work), "maximized: square");
    expect(!squareCorners(false, { 100.f, 100.f, 400.f, 300.f }, work), "floating: round");
    expect(squareCorners(false, { 0.f, 0.f, 960.f, 1040.f }, work), "snapped to the left half: square");
    expect(squareCorners(false, { 960.f, 0.f, 960.f, 1040.f }, work), "snapped to the right half: square");
    expect(squareCorners(false, { 960.f, 520.f, 960.f, 520.f }, work), "snapped to a quarter: square");
    expect(squareCorners(false, { 0.f, 0.f, 640.f, 1040.f }, work), "snapped to a third: square");
    expect(!squareCorners(false, { 0.f, 300.f, 640.f, 300.f }, work), "against the left edge only: round");
    expect(!squareCorners(false, { 300.f, 0.f, 640.f, 300.f }, work), "against the top only: round");

    // ---- the taskbar title ----
    expect(osTitle("Chat", "Slipstream") == "Chat - Slipstream", "the window's name, then the viewer's");
    expect(osTitle("Inventory", "Slipstream") == "Inventory - Slipstream", "inventory");
    expect(osTitle("", "Slipstream") == "Slipstream", "no name: the viewer's");
    expect(osTitle("Chat", "") == "Chat", "no viewer name: the window's");

    // ---- drag out: past the viewer's edge, the outline under the pointer at the window's size ----
    expect(!pastEdge(10.f, 10.f, 1280.f, 720.f), "inside the viewer");
    expect(pastEdge(-1.f, 300.f, 1280.f, 720.f) && pastEdge(1280.f, 300.f, 1280.f, 720.f), "past the left / right edge");
    expect(pastEdge(300.f, -1.f, 1280.f, 720.f) && pastEdge(300.f, 720.f, 1280.f, 720.f), "past the top / bottom edge");
    expect(!pastEdge(300.f, 300.f, 0.f, 0.f), "no viewer size: never out");
    const Box o = outlineAt(2000.f, 300.f, 120.f, 14.f, 400.f, 500.f);
    expect(o.x == 1880.f && o.y == 286.f && o.w == 400.f && o.h == 500.f, "the outline keeps the grab point under the pointer");

    // the hint stays inside the viewer, under the pointer, while the pointer is past its edge
    const Box h1 = hintNear(2000.f, 300.f, 260.f, 26.f, 1280.f, 720.f);
    expect(h1.x == 1280.f - 8.f - 260.f && h1.y == 328.f, "past the right edge: the hint at the right edge, under the pointer");
    const Box h2 = hintNear(600.f, 900.f, 260.f, 26.f, 1280.f, 720.f);
    expect(h2.x == 470.f && h2.y == 720.f - 8.f - 26.f, "past the bottom: the hint above the bottom edge");
    const Box h3 = hintNear(-50.f, -40.f, 260.f, 26.f, 1280.f, 720.f);
    expect(h3.x == 8.f && h3.y == 8.f, "past the top left: in the corner");

    // ---- drag back: over a spot with room it docks, elsewhere over the viewer it floats, outside it stays out ----
    expect(dropOf(true, true) == Drop::Dock, "over a lit spot: docks");
    expect(dropOf(true, false) == Drop::Float, "over the viewer, no spot: floats there");
    expect(dropOf(false, true) == Drop::Out && dropOf(false, false) == Drop::Out, "outside the viewer: stays out");
    expect(inside({ 100.f, 100.f, 800.f, 600.f }, 500.f, 400.f) && !inside({ 100.f, 100.f, 800.f, 600.f }, 950.f, 400.f),
           "the pointer over the viewer");

    // ---- SDL global coordinates -> the screen's physical pixels (Windows' outline window), through the viewer's window ----
    {
        const Box p1 = toPhysical({ 1100.f, 300.f, 400.f, 200.f }, 1000.f, 200.f, 1500.f, 300.f, 1.5f);
        expect(p1.x == 1650.f && p1.y == 450.f && p1.w == 600.f && p1.h == 300.f, "points at 150%: scaled from the window's origin");
        const Box p2 = toPhysical({ 10.f, 20.f, 30.f, 40.f }, 0.f, 0.f, 0.f, 0.f, 1.f);
        expect(p2.x == 10.f && p2.y == 20.f && p2.w == 30.f && p2.h == 40.f, "pixels already: unchanged");
        const Box p3 = toPhysical({ 10.f, 20.f, 30.f, 40.f }, 0.f, 0.f, 0.f, 0.f, 0.f);
        expect(p3.w == 30.f, "no density: taken as 1");
    }

    // ---- the X11 header's double click (the window manager moves on the press; two quick ones maximize) ----
    expect(doubleClick(1.0, 10.f, 10.f, 1.3, 12.f, 11.f), "two quick presses close together");
    expect(!doubleClick(1.0, 10.f, 10.f, 1.7, 10.f, 10.f), "too slow");
    expect(!doubleClick(1.0, 10.f, 10.f, 1.2, 40.f, 10.f), "too far apart");
    expect(!doubleClick(-1.0, 10.f, 10.f, 1.2, 10.f, 10.f), "no first press");

    // ---- the taskbar icon: the glyph on the viewer's dark tile ----
    std::vector<uint8_t> glyph(20 * 20 * 4, 0);
    for (int y = 6; y < 14; ++y)
        for (int x = 6; x < 14; ++x)
        {
            uint8_t* p = &glyph[size_t((y * 20 + x) * 4)];
            p[0] = p[1] = p[2] = 255;
            p[3]               = 255;
        }
    const std::vector<uint8_t> icon = composeIcon(glyph.data(), 20, 32);
    expect(icon.size() == size_t(32 * 32 * 4), "a square RGBA icon");
    expect(icon[3] == 0, "the tile's rounded corner is see-through");
    const uint8_t* mid = &icon[size_t((16 * 32 + 16) * 4)];
    expect(mid[0] == 255 && mid[3] == 255, "the glyph sits in the middle, opaque");
    const uint8_t* tile = &icon[size_t((4 * 32 + 16) * 4)];
    expect(tile[3] == 255 && tile[0] < 60 && tile[1] < 60 && tile[2] < 70, "the tile is dark and opaque");
    expect(composeIcon(nullptr, 20, 32).size() == size_t(32 * 32 * 4), "no glyph: the tile alone");
    expect(composeIcon(glyph.data(), 40, 32).empty(), "a glyph larger than the tile is refused");

    // ---- the outline window's painting (premultiplied BGRA) ----
    Canvas c(100, 60);
    fillRound(c, { 10.f, 10.f, 80.f, 40.f }, 8.f, 0x8B5CF6u, 0.2f);
    expect(alphaOf(c.at(50, 30)) > 40 && alphaOf(c.at(50, 30)) < 60, "the tint's alpha");
    expect(alphaOf(c.at(2, 2)) == 0, "outside the shape: clear");
    expect(alphaOf(c.at(10, 10)) < alphaOf(c.at(50, 30)), "the rounded corner is cut");
    Canvas d(100, 60);
    strokeRound(d, { 10.f, 10.f, 80.f, 40.f }, 8.f, 2.f, 0x8B5CF6u, 1.f, 0.f, 0.f);
    expect(alphaOf(d.at(50, 11)) > 200 && alphaOf(d.at(50, 30)) == 0, "a solid border, nothing inside");
    Canvas e(100, 60);
    strokeRound(e, { 10.f, 10.f, 80.f, 40.f }, 8.f, 2.f, 0x8B5CF6u, 1.f, 6.f, 4.f);
    int on = 0, off = 0;
    for (int x = 20; x < 80; ++x)
        (alphaOf(e.at(x, 11)) > 128 ? on : off) += 1;
    expect(on > 25 && off > 15, "a dashed border has dashes and gaps");
    const uint32_t p = d.at(50, 11);
    expect(((p >> 16) & 0xFF) <= alphaOf(p) && (p & 0xFF) <= alphaOf(p), "premultiplied");

    if (gFailures)
        return 1;
    std::printf("own window rules: ok\n");
    return 0;
}
