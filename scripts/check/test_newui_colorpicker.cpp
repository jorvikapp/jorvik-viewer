// #703 Tests for the color picker's rules (indra/newview/ssnewuicolorpickerrules.h; proposal 35, boards 42 and 42b):
// classic's color math, the hex / LSL vector / vector4 texts, the typed fields, the square's and the bar's markers, and the
// saved colors' empty slots, rows, + Save, tips and right-click menu.
#include "ssnewuicolorpickerrules.h"
#include "ssnewuicolorpickerdocs.h"

#include <cmath>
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
bool near1(float a, float b, float e = 0.004f) { return std::fabs(a - b) <= e; }
std::vector<bool> shipped()
{
    // classic's 28 shipped colors: slots 1-14, 16, 18-30 (1-based); 15, 17 and 31-64 white
    std::vector<bool> e(sscolor::kSlots, true);
    for (int i = 1; i <= 30; ++i)
        if (i != 15 && i != 17)
            e[size_t(i - 1)] = false;
    return e;
}
} // namespace

int main()
{
    using namespace sscolor;

    // ---- color math: the board's #E8C39A is H 32, S 63, L 76 ----
    Rgb c;
    expect(parseHex("#E8C39A", c) && byteOf(c.r) == 232 && byteOf(c.g) == 195 && byteOf(c.b) == 154, "hex parses");
    const Hsl h = toHsl(c);
    expect(degreesText(h.h) == "32" && percentText(h.s) == "63" && percentText(h.l) == "76", "HSL of #E8C39A");
    const Rgb back = toRgb(h);
    expect(hexOf(back) == "#E8C39A", "HSL back to the same hex");
    for (const char* hex : { "#FF0000", "#00FF00", "#0000FF", "#123456", "#FEDCBA", "#808080", "#000000", "#FFFFFF" })
    {
        Rgb x;
        parseHex(hex, x);
        expect(hexOf(toRgb(toHsl(x))) == hex, std::string("round trip ") + hex);
    }
    expect(near1(toHsl({ 1.f, 0.f, 0.f }).h, 0.f) && near1(toHsl({ 0.f, 0.f, 1.f }).h, 2.f / 3.f), "hues: red 0, blue 2/3");
    Hsl was{ 0.3f, 0.7f, 0.5f };
    const Hsl grey = toHslKeeping({ 0.5f, 0.5f, 0.5f }, was);
    expect(near1(grey.h, 0.3f) && near1(grey.s, 0.f) && near1(grey.l, 0.5f), "a grey keeps the hue it had");
    const Hsl black = toHslKeeping({ 0.f, 0.f, 0.f }, was);
    expect(near1(black.h, 0.3f) && near1(black.s, 0.7f) && near1(black.l, 0.f), "black keeps hue and saturation");

    // ---- texts ----
    expect(parseHex("e8c39a", c) && parseHex("  #e8c39a ", c) && hexOf(c) == "#E8C39A", "hex: with or without #, any case");
    Rgb keep = { 0.1f, 0.2f, 0.3f };
    expect(!parseHex("#E8C39", keep) && !parseHex("#E8C39G", keep) && !parseHex("", keep) && near1(keep.r, 0.1f), "bad hex: nothing changes");
    parseHex("#E8C39A", c);
    expect(lslVector(c) == "<0.910, 0.765, 0.604>", "LSL vector (classic's copy)");
    expect(vector4(c, 1.f) == "0.910, 0.765, 0.604, 1.0" && vector4(c, 0.6f) == "0.910, 0.765, 0.604, 0.6", "vector4");
    float v = 0.f;
    expect(channelText(c.r, Units::Bytes) == "232" && channelText(c.r, Units::Unit) == "0.910", "channels in both units");
    expect(parseChannel("232", Units::Bytes, v) && near1(v, 232.f / 255.f) && parseChannel("0.5", Units::Unit, v) && near1(v, 0.5f), "typed channels");
    expect(!parseChannel("256", Units::Bytes, v) && !parseChannel("1.2", Units::Unit, v) && !parseChannel("-1", Units::Bytes, v) && !parseChannel("12a", Units::Bytes, v),
           "out of range or not a number: refused");
    expect(parseDegrees("32", v) && near1(v, 32.f / 360.f) && parseDegrees("32 \xC2\xB0", v) && parseDegrees("360", v) && v == 0.f && !parseDegrees("361", v),
           "hue in degrees");
    expect(parsePercent("63 %", v) && near1(v, 0.63f) && parsePercent("100", v) && !parsePercent("101", v) && !parsePercent("", v), "percent");

    // ---- the square and the bar ----
    const Hsl sq = fromSquare(was, 0.25f, 0.4f);
    expect(near1(sq.h, 0.25f) && near1(sq.s, 0.6f) && near1(sq.l, 0.5f), "square: hue across, saturation up, lightness kept");
    expect(near1(squareX(sq), 0.25f) && near1(squareY(sq), 0.4f), "the marker where it was put");
    expect(fromSquare(was, 1.f, 0.f).h < 1.f, "the right edge is not a new turn");
    expect(near1(fromBar(was, 0.f).l, 1.f) && near1(fromBar(was, 1.f).l, 0.f) && near1(barY(fromBar(was, 0.3f)), 0.3f), "bar: white on top");
    expect(near1(nudge(was, 1, 0, false, false).h, 0.31f) && near1(nudge(was, 0, -1, false, true).s, 0.8f) && near1(nudge(was, 0, 1, true, false).l, 0.49f),
           "arrow keys nudge");
    expect(near1(nudge({ 0.995f, 0.5f, 0.5f }, 1, 0, false, false).h, 0.005f), "hue wraps");

    // ---- saved colors ----
    expect(slotSetting(0) == "ColorPaletteEntry01" && slotSetting(63) == "ColorPaletteEntry64", "the palette's settings");
    // slotEmpty(white, atDefault, defaultWhite, savedWhite, cleared)
    expect(slotEmpty(true, true, true, false, false), "a slot at its default white is empty");
    expect(!slotEmpty(true, true, true, true, false), "a white saved there stays a swatch");
    expect(!slotEmpty(true, false, false, false, false) && !slotEmpty(false, true, false, false, false), "a shipped or saved color is not empty");
    expect(slotEmpty(false, true, false, false, true), "a cleared shipped slot (back at its default, classic shows its color) is empty");
    expect(!slotEmpty(false, false, false, false, true), "a cleared slot classic has since changed is filled again");
    expect(kPerRow == 12 && kMaxRows == 6, "saved colors in rows of 12 (the 284 dp window), up to six");
    std::vector<bool> e = shipped();
    expect(rowsShown(e) == 3, "28 shipped colors: three rows");
    expect(firstEmpty(e) == 14, "+ Save fills slot 15 first");
    e[14] = false;
    e[16] = false;
    e[30] = false;
    expect(rowsShown(e) == 3, "slots 15, 17 and 31 saved: still three rows (32 to 36 empty)");
    for (int i = 31; i < 35; ++i)
        e[size_t(i)] = false;
    expect(rowsShown(e) == 4, "one empty slot left in three rows: a fourth row");
    std::vector<bool> none(kSlots, true);
    expect(rowsShown(none) == 1 && firstEmpty(none) == 0, "nothing saved: one row");
    std::vector<bool> full(kSlots, false);
    expect(rowsShown(full) == 6 && firstEmpty(full) == -1, "full: six rows, + Save has no slot");
    std::vector<bool> four(kSlots, false);
    for (int i = 48; i < 64; ++i)
        four[size_t(i)] = true;
    expect(rowsShown(four) == 5, "four full rows: the fifth shows");
    // the number tabs: Hex first and the default; 0-255 or 0-1 only on RGB
    expect(tabOf("") == Tab::Hex && tabOf("hex") == Tab::Hex && tabOf("rgb") == Tab::Rgb && tabOf("hsl") == Tab::Hsl && tabOf("x") == Tab::Hex,
           "a tab from its setting (Hex when unknown)");
    expect(std::string(tabName(Tab::Hex)) == "hex" && std::string(tabName(Tab::Rgb)) == "rgb" && std::string(tabName(Tab::Hsl)) == "hsl", "a tab's name");
    expect(unitsShown(Tab::Rgb) && !unitsShown(Tab::Hex) && !unitsShown(Tab::Hsl), "0-255 or 0-1 shows on RGB only");
    {
        const std::string d = SSNewUIColorPickerDocs::kColorPickerRml;
        const size_t tabs = d.find("class=\"cptabs\"");
        expect(tabs != std::string::npos && d.find(">Hex<", tabs) < d.find(">RGB<", tabs) && d.find(">RGB<", tabs) < d.find(">HSL<", tabs),
               "the tabs: Hex, RGB, HSL");
        // every row starts at the body's edge (the body's padding is the only inset): no row rule sets a left margin or padding
        // (a top or bottom margin is spacing: board 42e's 14 dp above Was and Now, the tabs 4 dp nearer their field)
        for (const char* row : { ".cptop {", ".cpnow {", ".cptabs {", ".cpval {", ".cpsavedh {", ".cpsaved {", ".cpop {" })
        {
            const size_t at = d.find(row);
            const std::string rule = at == std::string::npos ? std::string() : d.substr(at, d.find('}', at) - at);
            expect(!rule.empty() && rule.find("margin:") == std::string::npos && rule.find("margin-left") == std::string::npos && rule.find("padding-left") == std::string::npos &&
                       (rule.find("padding:") == std::string::npos || rule.find("padding: 0") != std::string::npos),
                   std::string("row ") + row + " starts at the body's edge");
        }
    }
    expect(slotTip(false, c).title == "#E8C39A" && slotTip(false, c).what == "Click to use it" && slotTip(false, c).line == "Right-click to replace or clear",
           "a swatch's tip");
    expect(slotMenu(false).size() == 2 && slotMenu(false)[0] == "Replace with the current color" && slotMenu(false)[1] == "Clear", "a swatch's menu");
    expect(slotMenu(true).size() == 1 && slotMenu(true)[0] == "Save the current color here", "an empty slot's menu");

    // ---- Pick from world ----
    expect(std::string(pickTipKey()) + " " + pickTipLine() == "Click a face \xC2\xB7 Shift+click a pixel \xC2\xB7 Esc stops", "the approved tip line");
    expect(rawPixel(100, 1000, 2000) == 200 && rawPixel(0, 1000, 2000) == 0 && rawPixel(1000, 1000, 2000) == 1999 && rawPixel(-5, 1000, 2000) == 0,
           "scaled to raw pixels, inside the frame");
    expect(rawPixel(5, 0, 100) == 0, "no window: the origin");
    expect(hexOf(fromBytes(232, 195, 154)) == "#E8C39A", "a pixel's bytes are the color");

    // ---- preview and opacity ----
    expect(std::string(previewLabel(true)) == "Preview" && std::string(previewLabel(false)) == "Preview", "preview's word fits the 344 dp footer");
    expect(std::string(opacitySetting("panel_preferences_colors.xml", "background")) == "ChatBubbleOpacity", "chat bubbles: ChatBubbleOpacity");
    expect(std::string(opacitySetting("panel_preferences_colors.xml", "user")).empty(), "other colors: no opacity");

    if (gFailures)
        return 1;
    std::printf("color picker rules: all passed\n");
    return 0;
}
