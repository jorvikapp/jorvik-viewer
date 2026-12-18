// #703 The color picker's rules (proposal 35, boards 42 and 42b): classic's color math (hue, saturation and lightness as
// classic's picker computes them), the hex, LSL vector and vector4 texts (classic's copy menu), the typed fields (red,
// green and blue as 0-255 or 0-1, hue in degrees, saturation and lightness in percent, opacity in percent), where the
// square's and the bar's markers sit, and the saved colors (classic's palette, ColorPaletteEntry01 to 64): which slot is
// empty, how many rows show, which slot + Save fills, what pointing and the right-click menu say. Standard library only:
// host-tested by scripts/check/test_newui_colorpicker.cpp (the newui-colorpicker check). The controller is
// ssnewuicolorpicker.cpp, its document ssnewuicolorpickerdocs.h.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace sscolor
{
struct Rgb
{
    float r = 1.f, g = 1.f, b = 1.f; // 0..1
    bool operator==(const Rgb& o) const { return r == o.r && g == o.g && b == o.b; }
    bool operator!=(const Rgb& o) const { return !(*this == o); }
};
struct Hsl
{
    float h = 0.f, s = 0.f, l = 1.f; // 0..1 each (hue: a turn)
};

inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

// ---- classic's color math (LLColor3::calcHSL, LLFloaterColorPicker::hslToRgb) ----
inline Hsl toHsl(const Rgb& c)
{
    const float r = clamp01(c.r), g = clamp01(c.g), b = clamp01(c.b);
    const float hi = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const float lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
    Hsl out;
    out.l = (hi + lo) * 0.5f;
    const float d = hi - lo;
    if (d <= 0.f)
        return out; // (a grey: no hue, no saturation)
    out.s = out.l < 0.5f ? d / (hi + lo) : d / (2.f - hi - lo);
    float h;
    if (r == hi)
        h = (g - b) / d;
    else if (g == hi)
        h = 2.f + (b - r) / d;
    else
        h = 4.f + (r - g) / d;
    h /= 6.f;
    if (h < 0.f)
        h += 1.f;
    out.h = h >= 1.f ? h - 1.f : h;
    return out;
}
inline float hueToRgb(float v1, float v2, float h)
{
    if (h < 0.f)
        h += 1.f;
    if (h > 1.f)
        h -= 1.f;
    if (6.f * h < 1.f)
        return v1 + (v2 - v1) * 6.f * h;
    if (2.f * h < 1.f)
        return v2;
    if (3.f * h < 2.f)
        return v1 + (v2 - v1) * (2.f / 3.f - h) * 6.f;
    return v1;
}
inline Rgb toRgb(const Hsl& c)
{
    const float h = c.h, s = clamp01(c.s), l = clamp01(c.l);
    if (s < 0.00001f)
        return { l, l, l };
    const float v2 = l < 0.5f ? l * (1.f + s) : (l + s) - (s * l);
    const float v1 = 2.f * l - v2;
    return { hueToRgb(v1, v2, h + 1.f / 3.f), hueToRgb(v1, v2, h), hueToRgb(v1, v2, h - 1.f / 3.f) };
}
// The color's HSL keeping the hue (and saturation) it had where the color no longer says one: a grey, black or white
// typed or picked does not throw the square's marker to red (classic keeps its own H, S and L the same way).
inline Hsl toHslKeeping(const Rgb& c, const Hsl& was)
{
    Hsl out = toHsl(c);
    if (out.s <= 0.f)
    {
        out.h = was.h;
        if (out.l <= 0.f || out.l >= 1.f)
            out.s = was.s;
    }
    else if (out.l <= 0.f || out.l >= 1.f)
        out.h = was.h;
    return out;
}

// ---- the texts ----
inline int byteOf(float v) { return int(std::lround(clamp01(v) * 255.f)); }
inline std::string hexOf(const Rgb& c)
{
    char out[8];
    std::snprintf(out, sizeof(out), "#%02X%02X%02X", byteOf(c.r), byteOf(c.g), byteOf(c.b));
    return out;
}
inline std::string trimmed(const std::string& text)
{
    const size_t b = text.find_first_not_of(" \t\r\n"), e = text.find_last_not_of(" \t\r\n");
    return b == std::string::npos ? std::string() : text.substr(b, e - b + 1);
}
inline int hexDigit(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return 10 + c - 'a';
    if (c >= 'A' && c <= 'F')
        return 10 + c - 'A';
    return -1;
}
// "#rrggbb" or "rrggbb" (spaces around it ignored): true and the color, else false (nothing changes).
inline bool parseHex(const std::string& text, Rgb& out)
{
    std::string t = trimmed(text);
    if (!t.empty() && t[0] == '#')
        t = t.substr(1);
    if (t.size() != 6)
        return false;
    int v[6];
    for (int i = 0; i < 6; ++i)
        if ((v[i] = hexDigit(t[size_t(i)])) < 0)
            return false;
    out = { float(v[0] * 16 + v[1]) / 255.f, float(v[2] * 16 + v[3]) / 255.f, float(v[4] * 16 + v[5]) / 255.f };
    return true;
}
// Classic's copy menu: an LSL vector "<0.910, 0.765, 0.604>" and a vector4 "0.910, 0.765, 0.604, 1.0" (its last the
// opacity where the color has one, else 1.0).
inline std::string lslVector(const Rgb& c)
{
    char out[64];
    std::snprintf(out, sizeof(out), "<%.3f, %.3f, %.3f>", clamp01(c.r), clamp01(c.g), clamp01(c.b));
    return out;
}
inline std::string vector4(const Rgb& c, float alpha)
{
    char out[64];
    std::snprintf(out, sizeof(out), "%.3f, %.3f, %.3f, %.1f", clamp01(c.r), clamp01(c.g), clamp01(c.b), clamp01(alpha));
    return out;
}

// A typed number: the text as a whole is one number (spaces and the unit's sign after it allowed: "32 °", "63 %");
// false when it is not, or outside [lo, hi] (nothing changes: the field says it is wrong).
inline bool parseNumber(const std::string& text, float lo, float hi, float& out, const char* unit = "")
{
    std::string t = trimmed(text);
    const std::string u = unit;
    if (!u.empty() && t.size() >= u.size() && t.compare(t.size() - u.size(), u.size(), u) == 0)
        t = trimmed(t.substr(0, t.size() - u.size()));
    if (t.empty())
        return false;
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v) || v < lo || v > hi)
        return false;
    out = float(v);
    return true;
}
// Red, green and blue: 0-255 (classic's RGB tab) or 0-1 (its LSL tab: LSL's floats).
enum class Units
{
    Bytes,
    Unit
};
inline std::string channelText(float v, Units u)
{
    char out[16];
    if (u == Units::Bytes)
        std::snprintf(out, sizeof(out), "%d", byteOf(v));
    else
        std::snprintf(out, sizeof(out), "%.3f", clamp01(v));
    return out;
}
inline bool parseChannel(const std::string& text, Units u, float& out)
{
    float v = 0.f;
    if (!parseNumber(text, 0.f, u == Units::Bytes ? 255.f : 1.f, v))
        return false;
    out = u == Units::Bytes ? v / 255.f : v;
    return true;
}
// Hue in whole degrees (0-360, 360 being 0), saturation, lightness and opacity in whole percent.
inline std::string degreesText(float turn) { return std::to_string(int(std::lround(turn * 360.f)) % 360); }
inline std::string percentText(float v) { return std::to_string(int(std::lround(clamp01(v) * 100.f))); }
inline bool parseDegrees(const std::string& text, float& turn)
{
    float v = 0.f;
    if (!parseNumber(text, 0.f, 360.f, v, "\xC2\xB0"))
        return false;
    turn = v >= 360.f ? 0.f : v / 360.f;
    return true;
}
inline bool parsePercent(const std::string& text, float& out)
{
    float v = 0.f;
    if (!parseNumber(text, 0.f, 100.f, v, "%"))
        return false;
    out = v / 100.f;
    return true;
}

// ---- the square and the bar (board 42): hue across, saturation up; lightness on the bar, white at its top ----
inline float squareX(const Hsl& c) { return clamp01(c.h); }
inline float squareY(const Hsl& c) { return 1.f - clamp01(c.s); }
inline Hsl fromSquare(const Hsl& was, float x, float y)
{
    Hsl out = was;
    out.h = clamp01(x) >= 1.f ? 0.999f : clamp01(x); // (the right edge is red again: kept just short of it)
    out.s = 1.f - clamp01(y);
    return out;
}
inline float barY(const Hsl& c) { return 1.f - clamp01(c.l); }
inline Hsl fromBar(const Hsl& was, float y)
{
    Hsl out = was;
    out.l = 1.f - clamp01(y);
    return out;
}
// The arrow keys on the square or the bar: one percent a press, ten with Shift.
inline Hsl nudge(const Hsl& was, int dx, int dy, bool bar, bool big)
{
    const float step = big ? 0.1f : 0.01f;
    Hsl out = was;
    if (bar)
        out.l = clamp01(out.l - dy * step);
    else
    {
        float h = out.h + dx * step;
        while (h < 0.f)
            h += 1.f;
        while (h >= 1.f)
            h -= 1.f;
        out.h = h;
        out.s = clamp01(out.s - dy * step);
    }
    return out;
}

// ---- the number tabs (board 42e): Hex (first, the default), RGB, HSL; the last one used opens next time ----
enum class Tab { Hex, Rgb, Hsl };
inline Tab tabOf(const std::string& name) { return name == "rgb" ? Tab::Rgb : (name == "hsl" ? Tab::Hsl : Tab::Hex); }
inline const char* tabName(Tab t) { return t == Tab::Rgb ? "rgb" : (t == Tab::Hsl ? "hsl" : "hex"); }
// 0-255 or 0-1 is about red, green and blue only.
inline bool unitsShown(Tab t) { return t == Tab::Rgb; }

// ---- the saved colors: classic's palette, 64 slots in rows of 12 ----
constexpr int kSlots = 64, kPerRow = 12, kMaxRows = 6;
// The palette's setting for slot `i` (0-based): "ColorPaletteEntry01" to "ColorPaletteEntry64".
inline std::string slotSetting(int i)
{
    const int n = (i < 0 ? 0 : (i >= kSlots ? kSlots - 1 : i)) + 1;
    return std::string("ColorPaletteEntry") + char('0' + n / 10) + char('0' + n % 10);
}
// A slot is empty while it is still at its default white (a white you saved there stays a white swatch), and once Clear
// has emptied a slot that shipped with a color: Clear puts the shipped color back in the shared palette (classic's picker
// shows it, as it always did) and this picker remembers the slot as cleared while it stays at that default.
inline bool slotEmpty(bool white, bool atDefault, bool defaultWhite, bool savedWhite, bool cleared)
{
    if (!atDefault)
        return false;
    return cleared || (white && defaultWhite && !savedWhite);
}
// The rows shown: as many as hold the last filled slot (one at least); one more while one empty slot or none is left in
// them (up to six).
inline int rowsShown(const std::vector<bool>& empty)
{
    int last = -1;
    for (int i = 0; i < int(empty.size()) && i < kSlots; ++i)
        if (!empty[size_t(i)])
            last = i;
    int rows = last < 0 ? 1 : last / kPerRow + 1;
    int left = 0;
    for (int i = 0; i < rows * kPerRow && i < int(empty.size()); ++i)
        left += empty[size_t(i)] ? 1 : 0;
    if (left <= 1 && rows < kMaxRows)
        ++rows;
    return rows;
}
// + Save: the first empty slot (a gap Clear left fills first); -1 when none is left.
inline int firstEmpty(const std::vector<bool>& empty)
{
    for (int i = 0; i < int(empty.size()) && i < kSlots; ++i)
        if (empty[size_t(i)])
            return i;
    return -1;
}
inline const char* saveFullTip() { return "No empty slot: right-click one to replace it"; }
// Pointing at a slot (the tip card): its hex, what a click does, and muted what a right-click does.
struct SlotTip
{
    std::string title, what, line;
};
inline SlotTip slotTip(bool empty, const Rgb& c)
{
    if (empty)
        return { "Empty slot", "Right-click to save the current color here", "" };
    return { hexOf(c), "Click to use it", "Right-click to replace or clear" };
}
// The right-click menu: a filled slot is replaced or cleared, an empty one takes the current color.
inline std::vector<std::string> slotMenu(bool empty)
{
    if (empty)
        return { "Save the current color here" };
    return { "Replace with the current color", "Clear" };
}

// ---- Pick from world (board 42b): a click takes a face's color (classic's pipette), Shift+click the pixel under the
// pointer, read back from the next world frame (no HUD or UI). Its tip card's key and line. ----
inline const char* pickTipKey() { return "Click"; }
inline const char* pickTipLine() { return "a face \xC2\xB7 Shift+click a pixel \xC2\xB7 Esc stops"; }
inline const char* pickTipWhat() { return "Takes the color of a face, or of one pixel."; }
// The window's pixel under the pointer: the viewer's scaled coordinate to the raw (drawn) pixel the frame has, inside it.
inline int rawPixel(int scaled, int scaledSize, int rawSize)
{
    if (scaledSize <= 0 || rawSize <= 0)
        return 0;
    const long v = std::lround(double(scaled) * double(rawSize) / double(scaledSize));
    return int(v < 0 ? 0 : (v >= rawSize ? rawSize - 1 : v));
}
// The pixel's bytes (sRGB, as the display shows it) as the color.
inline Rgb fromBytes(int r, int g, int b) { return { float(r) / 255.f, float(g) / 255.f, float(b) / 255.f }; }
// How long a pixel is waited for (a frame or two; none drawn, e.g. minimized: given up).
constexpr double kPixelWaitSeconds = 2.0;

// ---- Preview: classic's Apply now (ApplyColorImmediately) ----
// One word for both (the 344 dp footer has no room for more); the tip says what it previews on.
inline const char* previewLabel(bool) { return "Preview"; }

// ---- Opacity: only where the opener's color has one (rule 2.10). Settings: the chat bubbles' color (classic's Name tag
// background color) has its opacity in ChatBubbleOpacity, classic's slider beside the swatch ----
inline const char* opacitySetting(const std::string& panelFile, const std::string& control)
{
    if (panelFile == "panel_preferences_colors.xml" && control == "background")
        return "ChatBubbleOpacity";
    return "";
}
} // namespace sscolor
