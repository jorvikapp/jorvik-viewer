// #703 The color picker in the new interface (proposal 35, boards 42 and 42b): a sub-window on the window framework,
// opened in place of classic's color picker (LLFloaterColorPicker) by Edit (the faces' tints, the light color), the Group
// window (the name tag color) and Settings (its color rows). Classic's controls, its math (sscolor: classic's HSL), its
// Apply now (ApplyColorImmediately: Preview) and its palette: the saved colors are ColorPaletteEntry01 to 64 in the
// color table, so both pickers show and change the same swatches. Pick from world is classic's pipette (LLToolPipette): a
// click takes a face's color, Shift+click the pixel under the pointer (the renderer copies that one pixel of the next
// world frame, no HUD or UI, and it is read once that frame is done: requestWorldPixel / takeWorldPixel). The request's preview, revert and choose do the coloring; the picker never touches what
// asked itself. The rules are ssnewuicolorpickerrules.h (host-tested), the document SSNewUIColorPickerDocs::kColorPickerRml,
// its model ssnewuicolorpickerview.h.
#include "llviewerprecompiledheaders.h"

#include "ssnewui.h"
#include "ssnewuicolorpicker.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowroute.h"
#include "ssnewuicolorpickerdocs.h"
#include "ssnewuicolorpickerview.h"

#include "llcallbacklist.h"
#include "llclipboard.h"
#include "lltextureentry.h"
#include "lltoolmgr.h"
#include "lltoolpipette.h"
#include "lluicolortable.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "vkgfx/llvulkancontext.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Input.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <set>

namespace
{
constexpr char kKind[]         = "colorpicker";
constexpr char kUnitsSetting[] = "NewUIColorUnits";       // red, green and blue as 0-1
constexpr char kTabSetting[]   = "NewUIColorTab";         // the number tab last used: hex, rgb or hsl
constexpr char kWhitesSetting[] = "NewUIColorSavedWhites"; // the default-white slots a white was saved in (0-based)
constexpr char kClearedSetting[] = "NewUIColorClearedSlots"; // the shipped-color slots Clear emptied (0-based)
constexpr char kApplySetting[] = "ApplyColorImmediately"; // classic's Apply now
constexpr F64  kPaletteEvery   = 1.0;                     // the palette read again (classic's picker may change it)
constexpr F64  kTipRest        = 0.3;
// The window's height: what is not the saved colors' rows, and a row (the square takes what the sizes leave)
constexpr float kBaseH = 430.f, kRowH = 22.f, kOpacityH = 36.f, kWidth = 284.f;

sscolor::Rgb rgbOf(const LLColor4& c) { return { c.mV[VRED], c.mV[VGREEN], c.mV[VBLUE] }; }
std::string  cssOf(const sscolor::Rgb& c) { return sscolor::hexOf(c); }

bool settingOn(const char* name, bool fallback)
{
    return gSavedSettings.controlExists(name) ? bool(gSavedSettings.getBOOL(name)) : fallback;
}

class ColorPickWindow;
ColorPickWindow* findPicker();

// The saved colors as classic's palette has them.
struct Palette
{
    std::vector<LLColor4> colors;
    std::vector<bool>     empty, defaultWhite;

    static bool white(const LLColor4& c) { return c.mV[VRED] >= 0.999f && c.mV[VGREEN] >= 0.999f && c.mV[VBLUE] >= 0.999f; }
    // A set of slots kept in a setting of the new interface's own (an LLSD array of 0-based slots).
    static std::set<int> slotsIn(const char* setting)
    {
        std::set<int> out;
        if (gSavedSettings.controlExists(setting))
        {
            const LLSD list = gSavedSettings.getLLSD(setting);
            for (LLSD::array_const_iterator it = list.beginArray(); it != list.endArray(); ++it)
                out.insert(it->asInteger());
        }
        return out;
    }
    static void markSlot(const char* setting, int slot, bool on)
    {
        if (!gSavedSettings.controlExists(setting))
            return;
        std::set<int> all = slotsIn(setting);
        if (on ? !all.insert(slot).second : all.erase(slot) == 0)
            return;
        LLSD list = LLSD::emptyArray();
        for (int i : all)
            list.append(i);
        gSavedSettings.setLLSD(setting, list);
    }
    static LLColor4 defaultOf(const std::string& name)
    {
        LLUIColorTable& table = LLUIColorTable::instance();
        const auto&     loaded = table.getLoadedColors();
        const auto      it = loaded.find(name);
        return it != loaded.end() ? LLColor4(it->second.get()) : LLColor4::white;
    }
    void read()
    {
        LLUIColorTable& table  = LLUIColorTable::instance();
        const std::set<int> whites = slotsIn(kWhitesSetting), cleared = slotsIn(kClearedSetting);
        colors.assign(sscolor::kSlots, LLColor4::white);
        empty.assign(sscolor::kSlots, true);
        defaultWhite.assign(sscolor::kSlots, true);
        for (int i = 0; i < sscolor::kSlots; ++i)
        {
            const std::string name = sscolor::slotSetting(i);
            const LLColor4    c    = table.getColor(name, LLColor4::white);
            colors[size_t(i)]       = c;
            defaultWhite[size_t(i)] = white(defaultOf(name));
            empty[size_t(i)] = sscolor::slotEmpty(white(c), table.isDefault(name), defaultWhite[size_t(i)], whites.count(i) > 0, cleared.count(i) > 0);
        }
    }
    // Slot `i` keeps `c` (classic's drop on its palette); a white kept in a default-white slot is remembered as saved.
    void put(int i, const sscolor::Rgb& c)
    {
        if (i < 0 || i >= sscolor::kSlots)
            return;
        const LLColor4 color(sscolor::clamp01(c.r), sscolor::clamp01(c.g), sscolor::clamp01(c.b), 1.f);
        LLUIColorTable::instance().setColor(sscolor::slotSetting(i), color);
        markSlot(kWhitesSetting, i, white(color) && defaultWhite[size_t(i)]);
        markSlot(kClearedSetting, i, false);
        read();
    }
    // Clear: the slot goes back to its default in the shared palette (classic's picker shows that, as it always did: no
    // transparent hole); a slot that shipped with a color is remembered as cleared here, so this picker draws it empty.
    void clear(int i)
    {
        if (i < 0 || i >= sscolor::kSlots)
            return;
        const std::string name = sscolor::slotSetting(i);
        LLUIColorTable::instance().setColor(name, defaultOf(name));
        markSlot(kWhitesSetting, i, false);
        markSlot(kClearedSetting, i, !defaultWhite[size_t(i)]);
        read();
    }
};

class ColorPickWindow final : public SSNewUIWindow
{
public:
    ColorPickWindow()
    {
        mUnits = settingOn(kUnitsSetting, false) ? sscolor::Units::Unit : sscolor::Units::Bytes;
        mTab   = sscolor::tabOf(gSavedSettings.controlExists(kTabSetting) ? gSavedSettings.getString(kTabSetting) : std::string());
        mV.tab = sscolor::tabName(mTab);
    }
    // Hex is ready to type into when the picker opens on it.
    const char* openField() const override { return mTab == sscolor::Tab::Hex ? "cp-hex" : nullptr; }
    ~ColorPickWindow() override
    {
        if (!mClosed)
            leave(false);
    }

    const char* rml() const override { return SSNewUIColorPickerDocs::kColorPickerRml; }
    const char* model() const override { return "colorpick"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sscolorv::bind(m, mV, mEvents.dispatcher());
    }

    // A request: the one open before it is answered as a Cancel (its color put back), then this one shows.
    void setRequest(SSColorPickRequest request)
    {
        if (mHasRequest)
            revertPreview();
        mReq        = std::move(request);
        mHasRequest = true;
        mClosed     = false;
        mPreviewed  = false;
        mWas        = rgbOf(mReq.current);
        mOpWas      = sscolor::clamp01(mReq.opacity);
        mOp         = mOpWas;
        mHsl        = sscolor::toHsl(mWas);
        mNow        = mWas;
        mV.bad.clear();
        set(mV.was, cssOf(mWas), "was");
        set(mV.opacityOn, mReq.hasOpacity, "opacityOn");
        set(mV.previewLabel, std::string(sscolor::previewLabel(mReq.faces)), "previewLabel");
        mPalette.read();
        mNextPalette = 0.0;
        showColor("");
        showSlots();
        fitHeight();
    }

    bool sync(F64 now) override
    {
        if (mClosed || !mHasRequest)
            return false;
        setTitle(mReq.title);
        setHeadStatus(mReq.subject);
        if (mReq.valid && !mReq.valid()) // (what it was asked for went: nothing to put back on it)
        {
            mPreviewed = false;
            leave(true);
            return false;
        }
        readFields();
        if (mPixelUntil > 0.0)
        {
            uint8_t px[4] = {};
            if (LLVulkanContext::instance().takeWorldPixel(px))
            {
                mPixelUntil = 0.0;
                clearBad();
                applyRgb(sscolor::fromBytes(px[0], px[1], px[2]), "");
            }
            else if (LLFrameTimer::getElapsedSeconds() > mPixelUntil)
                mPixelUntil = 0.0;
        }
        set(mV.preview, settingOn(kApplySetting, true), "preview");
        const bool piping = LLToolMgr::getInstance()->getCurrentTool() == LLToolPipette::getInstance() && ssNewUIPipetteOwner() == this;
        set(mV.picking, piping, "picking");
        if (now >= mNextPalette)
        {
            mNextPalette = now + kPaletteEvery;
            mPalette.read();
            showSlots();
            fitHeight();
        }
        return syncTip(now);
    }

    bool onReturn(Rml::Element* field, MASK) override
    {
        if (!field)
            return false;
        readFields();
        showColor(""); // (Enter settles the field: shown as the color now has it)
        return true;
    }

    void onClosed() override { leave(false); }

    void dismiss()
    {
        if (mClosed)
            return;
        revertPreview();
        leave(true);
    }
    bool askedBy(const std::string& owner) const { return mHasRequest && mReq.owner == owner; }
    bool leaving() const { return mClosed; }

    // Shift+click with Pick from world: the pixel under the pointer, asked of the renderer (read in sync when it comes).
    bool pixelPick(S32 x, S32 y)
    {
        if (mClosed || !mHasRequest || ssNewUIPipetteOwner() != this || !gViewerWindow)
            return false;
        const int rx = sscolor::rawPixel(x, gViewerWindow->getWindowWidthScaled(), gViewerWindow->getWindowWidthRaw());
        const int ry = sscolor::rawPixel(y, gViewerWindow->getWindowHeightScaled(), gViewerWindow->getWindowHeightRaw());
        LLVulkanContext::instance().requestWorldPixel(rx, ry);
        mPixelUntil = LLFrameTimer::getElapsedSeconds() + sscolor::kPixelWaitSeconds;
        return true;
    }

    // A face clicked with Pick from world: its color (classic's onColorSelect).
    void onPipette(const LLTextureEntry& te)
    {
        if (mClosed || !mHasRequest || ssNewUIPipetteOwner() != this)
            return;
        mV.bad.clear();
        dirty("bad");
        applyRgb(rgbOf(te.getColor()), "");
    }

private:
    template <typename T> void set(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }
    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }
    std::string focusedId() const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetTagName() == "input" ? f->GetId() : std::string();
    }
    static std::string pct(float v) { return llformat("%.2f%%", sscolor::clamp01(v) * 100.f); }

    // ---- the color now ----
    // Every place it shows, but the field it was typed in (`from`: its id) keeps the typing.
    void showColor(const std::string& from)
    {
        set(mV.sqX, pct(sscolor::squareX(mHsl)), "sqX");
        set(mV.sqY, pct(sscolor::squareY(mHsl)), "sqY");
        set(mV.barY, pct(sscolor::barY(mHsl)), "barY");
        sscolor::Hsl mid = mHsl;
        mid.l = 0.5f;
        set(mV.bar, "linear-gradient(180deg, #ffffff, " + cssOf(sscolor::toRgb(mid)) + ", #000000)", "bar");
        set(mV.now, cssOf(mNow), "now");
        for (const Field& f : fields())
        {
            if (from == f.id)
                continue;
            const std::string value = canon(f.key);
            mShown[f.id] = value;
            set(*f.text, value, f.name);
        }
        set(mV.opacity, mOp, "opacity");
        set(mV.unit, mUnits == sscolor::Units::Unit, "unit");
        showSlotsOn();
    }
    void applyHsl(const sscolor::Hsl& c, const std::string& from)
    {
        mHsl = c;
        mNow = sscolor::toRgb(c);
        showColor(from);
        previewNow();
    }
    void applyRgb(const sscolor::Rgb& c, const std::string& from)
    {
        mNow = { sscolor::clamp01(c.r), sscolor::clamp01(c.g), sscolor::clamp01(c.b) };
        mHsl = sscolor::toHslKeeping(mNow, mHsl);
        showColor(from);
        previewNow();
    }
    LLColor4 colorNow() const { return LLColor4(mNow.r, mNow.g, mNow.b, mReq.current.mV[VALPHA]); }
    void previewNow()
    {
        if (!settingOn(kApplySetting, true) || !mReq.preview || (mReq.valid && !mReq.valid()))
            return;
        mReq.preview(colorNow(), mOp);
        mPreviewed = true;
    }
    void revertPreview()
    {
        if (!mPreviewed)
            return;
        mPreviewed = false;
        if (mReq.revert && (!mReq.valid || mReq.valid()))
            mReq.revert();
    }

    // The typed fields: what differs from what was shown is read; a color takes it at once, anything else marks the field.
    struct Field
    {
        const char*  id;
        const char*  name; // its model variable
        std::string* text;
        char         key;
    };
    std::vector<Field> fields()
    {
        return { { "cp-hex", "hex", &mV.hex, 'x' }, { "cp-r", "r", &mV.r, 'r' }, { "cp-g", "g", &mV.g, 'g' }, { "cp-b", "b", &mV.b, 'b' },
                 { "cp-h", "h", &mV.h, 'h' },       { "cp-s", "s", &mV.s, 's' }, { "cp-l", "l", &mV.l, 'l' },
                 { "cp-o", "opacityText", &mV.opacityText, 'o' } };
    }
    // A field's text for the color now.
    std::string canon(char key) const
    {
        switch (key)
        {
        case 'x': return sscolor::hexOf(mNow);
        case 'r': return sscolor::channelText(mNow.r, mUnits);
        case 'g': return sscolor::channelText(mNow.g, mUnits);
        case 'b': return sscolor::channelText(mNow.b, mUnits);
        case 'h': return sscolor::degreesText(mHsl.h);
        case 's': return sscolor::percentText(mHsl.s);
        case 'l': return sscolor::percentText(mHsl.l);
        case 'o': return sscolor::percentText(mOp);
        }
        return std::string();
    }
    static std::string badKey(char key) { return key == 'x' ? std::string("hex") : std::string(1, key); }
    void readFields()
    {
        const std::string focus = focusedId();
        for (const Field& f : fields())
        {
            const std::string& shown = mShown[f.id];
            if (*f.text == shown)
                continue;
            mShown[f.id] = *f.text;
            const std::string bad = badKey(f.key);
            bool ok = true;
            float v = 0.f;
            switch (f.key)
            {
            case 'x':
            {
                sscolor::Rgb c;
                if ((ok = sscolor::parseHex(*f.text, c)))
                    applyRgb(c, f.id);
                break;
            }
            case 'r':
            case 'g':
            case 'b':
                if ((ok = sscolor::parseChannel(*f.text, mUnits, v)))
                {
                    sscolor::Rgb c = mNow;
                    (f.key == 'r' ? c.r : (f.key == 'g' ? c.g : c.b)) = v;
                    applyRgb(c, f.id);
                }
                break;
            case 'h':
                if ((ok = sscolor::parseDegrees(*f.text, v)))
                {
                    sscolor::Hsl c = mHsl;
                    c.h = v;
                    applyHsl(c, f.id);
                }
                break;
            case 's':
            case 'l':
                if ((ok = sscolor::parsePercent(*f.text, v)))
                {
                    sscolor::Hsl c = mHsl;
                    (f.key == 's' ? c.s : c.l) = v;
                    applyHsl(c, f.id);
                }
                break;
            case 'o':
                if ((ok = sscolor::parsePercent(*f.text, v)))
                {
                    mOp = v;
                    showColor(f.id);
                    previewNow();
                }
                break;
            }
            set(mV.bad, ok ? (mV.bad == bad ? std::string() : mV.bad) : bad, "bad");
        }
        // a field left settles to the color's own text (one that holds no color stays as typed, marked)
        for (const Field& f : fields())
            if (focus != f.id && mV.bad != badKey(f.key) && *f.text != canon(f.key))
            {
                mShown[f.id] = canon(f.key);
                set(*f.text, mShown[f.id], f.name);
            }
    }

    // ---- the saved colors ----
    void showSlots()
    {
        const int rows = sscolor::rowsShown(mPalette.empty);
        std::vector<sscolorv::Slot> slots;
        for (int i = 0; i < rows * sscolor::kPerRow && i < sscolor::kSlots; ++i)
        {
            sscolorv::Slot s;
            const sscolor::Rgb c = rgbOf(mPalette.colors[size_t(i)]);
            s.empty = mPalette.empty[size_t(i)];
            s.color = cssOf(c);
            s.on    = !s.empty && sscolor::hexOf(c) == sscolor::hexOf(mNow);
            const sscolor::SlotTip tip = sscolor::slotTip(s.empty, c);
            s.tip  = tip.title;
            s.what = tip.what;
            s.line = tip.line;
            slots.push_back(s);
        }
        set(mV.slots, slots, "slots");
        const bool can = sscolor::firstEmpty(mPalette.empty) >= 0;
        set(mV.canSave, can, "canSave");
        set(mV.saveTip, can ? std::string("Keep the color now in the first empty slot") : std::string(sscolor::saveFullTip()), "saveTip");
    }
    void showSlotsOn()
    {
        bool changed = false;
        const std::string now = sscolor::hexOf(mNow);
        for (sscolorv::Slot& s : mV.slots)
        {
            const bool on = !s.empty && s.color == now;
            changed |= on != s.on;
            s.on = on;
        }
        if (changed)
            dirty("slots");
    }
    // The window's height follows the rows (and Opacity); the square takes the rest.
    void fitHeight()
    {
        const int rows = sscolor::rowsShown(mPalette.empty);
        const float h  = kBaseH + kRowH * float(rows) + (mReq.hasOpacity ? kOpacityH : 0.f);
        if (h == mFitH)
            return;
        mFitH = h;
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        sswin::Rect r = windows.rectOf(this);
        r.h = h;
        windows.place(this, r, false);
    }
    void slotMenu(int i, Rml::Element* at)
    {
        if (i < 0 || i >= int(mV.slots.size()) || !doc || !at)
            return;
        const bool empty = mPalette.empty[size_t(i)];
        std::vector<ssparts::MenuRow> rows;
        const std::vector<std::string> labels = sscolor::slotMenu(empty);
        for (size_t k = 0; k < labels.size(); ++k)
        {
            ssparts::MenuRow r;
            r.label = labels[k];
            const bool clear = !empty && k == 1;
            r.run = [i, clear]()
            {
                if (ColorPickWindow* w = findPicker())
                    w->slotAct(i, clear);
            };
            rows.push_back(std::move(r));
        }
        const float rr = ratio();
        const float x  = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / rr;
        const float y  = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / rr + 4.f;
        showMenu(std::move(rows), x, y, {}, 220.f);
    }
public:
    void slotAct(int i, bool clear)
    {
        if (mClosed)
            return;
        if (clear)
            mPalette.clear(i);
        else
            mPalette.put(i, mNow);
        showSlots();
        fitHeight();
    }
    void copyAs(int how)
    {
        std::string text = how == 0 ? sscolor::hexOf(mNow) : (how == 1 ? sscolor::lslVector(mNow) : sscolor::vector4(mNow, mReq.hasOpacity ? mOp : 1.f));
        const LLWString w = utf8str_to_wstring(text);
        LLClipboard::instance().copyToClipboard(w, 0, S32(w.size()));
    }

private:
    // ---- choosing ----
    void choose()
    {
        if (mClosed)
            return;
        if (mReq.valid && !mReq.valid())
            return;
        if (mReq.choose)
            mReq.choose(colorNow(), mOp);
        mPreviewed = false; // (kept: nothing to put back)
        leave(true);
    }
    void cancel()
    {
        revertPreview();
        leave(true);
    }
    // The picker goes: the eyedropper put down; `close` closes the window at the next idle (the request may come from a
    // click in its own document).
    void leave(bool close)
    {
        if (!mClosed)
        {
            if (!close)
                revertPreview();
            mClosed = true;
            stopPipette();
        }
        if (close)
            doOnIdleOneTime([]()
            {
                if (ColorPickWindow* w = findPicker())
                    if (w->leaving())
                        SSNewUIWindows::instance().close(w);
            });
    }
    void stopPipette()
    {
        if (ssNewUIPipetteOwner() != this)
            return;
        ssNewUIPipetteOwner() = nullptr;
        if (LLToolMgr::instanceExists() && LLToolMgr::getInstance()->getCurrentTool() == LLToolPipette::getInstance())
            LLToolMgr::getInstance()->clearTransientTool();
    }

    // The square or the bar at the pointer.
    void pointAt(Rml::Event& e, bool bar)
    {
        Rml::Element* el = e.GetCurrentElement();
        if (!el)
            return;
        const float w = el->GetOffsetWidth(), h = el->GetOffsetHeight();
        if (w <= 0.f || h <= 0.f)
            return;
        const float x = (e.GetParameter<float>("mouse_x", 0.f) - el->GetAbsoluteLeft()) / w;
        const float y = (e.GetParameter<float>("mouse_y", 0.f) - el->GetAbsoluteTop()) / h;
        clearBad();
        applyHsl(bar ? sscolor::fromBar(mHsl, y) : sscolor::fromSquare(mHsl, x, y), "");
    }
    void keyOn(Rml::Event& e, bool bar)
    {
        const int key = e.GetParameter<int>("key_identifier", 0);
        int dx = 0, dy = 0;
        if (key == Rml::Input::KI_LEFT)
            dx = -1;
        else if (key == Rml::Input::KI_RIGHT)
            dx = 1;
        else if (key == Rml::Input::KI_UP)
            dy = -1;
        else if (key == Rml::Input::KI_DOWN)
            dy = 1;
        if (!dx && !dy)
            return;
        clearBad();
        applyHsl(sscolor::nudge(mHsl, dx, dy, bar, e.GetParameter<int>("shift_key", 0) != 0), "");
        e.StopPropagation();
    }
    void setUnits(sscolor::Units u)
    {
        if (u == mUnits)
            return;
        mUnits = u;
        if (gSavedSettings.controlExists(kUnitsSetting))
            gSavedSettings.setBOOL(kUnitsSetting, u == sscolor::Units::Unit);
        clearBad();
        showColor("");
    }
    void setTab(sscolor::Tab t)
    {
        if (t == mTab)
            return;
        mTab = t;
        if (gSavedSettings.controlExists(kTabSetting))
            gSavedSettings.setString(kTabSetting, sscolor::tabName(t));
        clearBad();
        set(mV.tab, std::string(sscolor::tabName(t)), "tab");
        if (t == sscolor::Tab::Hex && doc)
            if (Rml::Element* hex = doc->GetElementById("cp-hex"))
                hex->Focus();
    }

    void clearBad()
    {
        if (mV.bad.empty())
            return;
        mV.bad.clear();
        dirty("bad");
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed && mHasRequest; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {});
        mEvents.onLeft("sq", [this](Rml::Event& e, const ssparts::EvArgs&) { pointAt(e, false); });
        mEvents.onLeft("bar", [this](Rml::Event& e, const ssparts::EvArgs&) { pointAt(e, true); });
        mEvents.on("sqKey", [this](Rml::Event& e, const ssparts::EvArgs&) { keyOn(e, false); });
        mEvents.on("barKey", [this](Rml::Event& e, const ssparts::EvArgs&) { keyOn(e, true); });
        mEvents.onLeft("was", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            clearBad();
            mOp = mOpWas;
            applyRgb(mWas, "");
        });
        mEvents.onLeft("tab", [this](Rml::Event&, const ssparts::EvArgs& a) { setTab(sscolor::tabOf(a.str(0))); });
        mEvents.onLeft("unit", [this](Rml::Event&, const ssparts::EvArgs& a)
        { setUnits(a.num(0) == 1 ? sscolor::Units::Unit : sscolor::Units::Bytes); });
        mEvents.onLeft("copy", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            Rml::Element* at = e.GetCurrentElement();
            if (!doc || !at)
                return;
            std::vector<ssparts::MenuRow> rows;
            const char* labels[] = { "Copy hex", "Copy LSL vector", "Copy vector4" };
            const std::string notes[] = { sscolor::hexOf(mNow), sscolor::lslVector(mNow), sscolor::vector4(mNow, mReq.hasOpacity ? mOp : 1.f) };
            for (int k = 0; k < 3; ++k)
            {
                ssparts::MenuRow r;
                r.label = labels[k];
                r.note  = notes[k];
                r.run   = [k]()
                {
                    if (ColorPickWindow* w = findPicker())
                        w->copyAs(k);
                };
                rows.push_back(std::move(r));
            }
            const float rr = ratio(), width = 300.f;
            const float x  = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / rr;
            const float y  = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / rr + 4.f;
            showMenu(std::move(rows), x, y, {}, width);
        });
        mEvents.onLeft("pick", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            LLToolMgr* tools = LLToolMgr::getInstance();
            if (tools->getCurrentTool() == LLToolPipette::getInstance() && ssNewUIPipetteOwner() == this)
            {
                stopPipette();
                return;
            }
            ssNewUIPipetteOwner() = this;
            tools->setTransientTool(LLToolPipette::getInstance());
        });
        mEvents.on("opacity", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const float v = sscolor::clamp01(float(a.real(0)) / 100.f);
            if (std::fabs(v - mOp) < 0.0005f)
                return;
            mOp = v;
            showColor("");
            previewNow();
        });
        mEvents.onLeft("slot", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(mV.slots.size()) || mPalette.empty[size_t(i)])
                return;
            clearBad();
            applyRgb(rgbOf(mPalette.colors[size_t(i)]), "");
        });
        mEvents.on("slotMenu", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (e.GetParameter<int>("button", 0) != 1)
                return;
            slotMenu(a.num(0), e.GetCurrentElement());
        });
        mEvents.on("drop", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            Rml::Element* dragged = static_cast<Rml::Element*>(e.GetParameter<void*>("drag_element", nullptr));
            if (dragged && dragged->GetId() != "cpnowsw")
                return;
            slotAct(a.num(0), false);
        });
        mEvents.onLeft("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            const int i = sscolor::firstEmpty(mPalette.empty);
            if (i >= 0)
                slotAct(i, false);
        });
        mEvents.onLeft("preview", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            const bool on = !settingOn(kApplySetting, true);
            if (gSavedSettings.controlExists(kApplySetting))
                gSavedSettings.setBOOL(kApplySetting, on); // (classic's own setting: both pickers keep it)
            set(mV.preview, on, "preview");
            if (on)
                previewNow();
            else
                revertPreview();
        });
        mEvents.onLeft("cancel", [this](Rml::Event&, const ssparts::EvArgs&) { cancel(); });
        mEvents.onLeft("choose", [this](Rml::Event&, const ssparts::EvArgs&) { choose(); });
    }

    // The tip card (camera mode's format): the control under the pointer (an element with a "tt" attribute), after the
    // kit's rest, under it (over it where the window ends).
    bool syncTip(F64 now)
    {
        Rml::ElementDocument* d = doc;
        Rml::Element* hover = d && d->IsVisible() && !(SSNewUI::leftDown()) ? d->GetContext()->GetHoverElement() : nullptr;
        Rml::Element* over  = nullptr;
        if (hover && hover->GetOwnerDocument() == d)
            for (Rml::Element* e = hover; e && e != d; e = e->GetParentNode())
                if (e->HasAttribute("tt") && !e->GetAttribute<Rml::String>("tt", "").empty())
                {
                    over = e;
                    break;
                }
        if (over != mTipOver)
        {
            mTipOver  = over;
            mTipSince = now;
        }
        const bool show = over && now - mTipSince >= kTipRest && !menuOpen();
        const auto attr = [&](const char* name) { return show ? over->GetAttribute<Rml::String>(name, "") : std::string(); };
        set(mV.tip, attr("tt"), "tip");
        set(mV.tipWhat, attr("tw"), "tipWhat");
        set(mV.tipLow, attr("tlo"), "tipLow");
        set(mV.tipHigh, attr("thi"), "tipHigh");
        set(mV.tipKey, attr("tk"), "tipKey");
        set(mV.tipLine, attr("tl"), "tipLine");
        Rml::Element* wrap = d ? d->GetElementById("cptip") : nullptr;
        if (!wrap)
            return false;
        if (!show)
        {
            const bool was = wrap->IsClassSet("shown");
            wrap->SetClass("shown", false);
            mTipLaidFor = nullptr;
            return was;
        }
        const float density = ratio();
        Rml::Element* parent = wrap->GetOffsetParent() ? wrap->GetOffsetParent() : d;
        const float ox = parent->GetAbsoluteLeft(), oy = parent->GetAbsoluteTop();
        const float boxW = parent->GetClientWidth() / density, boxH = parent->GetClientHeight() / density;
        const float cardW = std::min(280.f, boxW - 16.f), cardH = wrap->GetOffsetHeight() / density;
        Rml::Element* anchor = hover && over->GetOffsetWidth() / density > cardW ? hover : over; // (a wide row: by the part pointed at)
        const float left = llclamp((anchor->GetAbsoluteLeft() - ox) / density, 8.f, std::max(8.f, boxW - 8.f - cardW));
        const float top = (over->GetAbsoluteTop() - oy) / density, bottom = top + over->GetOffsetHeight() / density;
        const float y = bottom + 4.f + cardH <= boxH - 8.f ? bottom + 4.f : std::max(8.f, top - 4.f - cardH);
        wrap->SetProperty("width", llformat("%ddp", int(cardW)));
        wrap->SetProperty("left", llformat("%ddp", int(left)));
        wrap->SetProperty("top", llformat("%ddp", int(y)));
        const bool ready = mTipLaidFor == over; // (laid out once with this control's text first: never shown in the wrong place)
        mTipLaidFor = over;
        if (ready != wrap->IsClassSet("shown"))
            wrap->SetClass("shown", ready);
        return true;
    }

    sscolorv::View                     mV;
    ssparts::Events                    mEvents;
    SSColorPickRequest                 mReq;
    bool                               mHasRequest = false, mClosed = false, mPreviewed = false;
    sscolor::Rgb                       mWas, mNow;
    sscolor::Hsl                       mHsl;
    float                              mOpWas = 1.f, mOp = 1.f, mFitH = 0.f;
    sscolor::Units                     mUnits = sscolor::Units::Bytes;
    sscolor::Tab                       mTab   = sscolor::Tab::Hex;
    std::map<std::string, std::string> mShown; // each field's text as last shown (a difference is typing)
    Palette                            mPalette;
    F64                                mNextPalette = 0.0, mTipSince = 0.0, mPixelUntil = 0.0;
    Rml::Element*                      mTipOver = nullptr;
    Rml::Element*                      mTipLaidFor = nullptr;
};

ColorPickWindow* findPicker()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (ColorPickWindow* p = dynamic_cast<ColorPickWindow*>(w))
                return p;
    return nullptr;
}

void registerKind()
{
    static bool sDone = false;
    if (sDone)
        return;
    sDone = true;
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Color";
    k.place   = { -460.f, 160.f, kWidth, kBaseH + 2.f * kRowH };
    k.minW    = 284.f;
    k.minH    = 420.f;
    k.multi   = false;
    k.restore = false; // (asked for by a control: never reopened at login)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<ColorPickWindow>(); };
    SSNewUIWindows::instance().registerKind(k);
    // Pick from world: classic's pipette tells every listener; the picker that turned it on takes it. Shift+click is the
    // picker's own (the pixel), before the pipette picks a face.
    LLToolPipette::getInstance()->setToolSelectCallback([](const LLTextureEntry& te)
    {
        if (ColorPickWindow* w = findPicker())
            w->onPipette(te);
    });
    LLToolPipette::getInstance()->setMouseDownHook([](S32 x, S32 y, MASK mask)
    {
        ColorPickWindow* w = (mask & MASK_SHIFT) ? findPicker() : nullptr;
        return w && w->pixelPick(x, y);
    });
}

std::unique_ptr<SSColorPickRequest> gPending; // asked inside a click: opened at the next idle

void openNow()
{
    if (!gPending)
        return;
    SSColorPickRequest request = std::move(*gPending);
    gPending.reset();
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssNewUIColorPickerOn() || (request.valid && !request.valid()))
        return;
    ColorPickWindow* open  = findPicker();
    const bool       fresh = open == nullptr;
    if (!open)
        open = dynamic_cast<ColorPickWindow*>(windows.open(kKind));
    else
        windows.bringToView(open);
    if (!open)
    {
        if (request.fallback) // (the window could not open: classic's picker, as before)
            request.fallback();
        return;
    }
    const std::string owner = request.owner;
    open->setRequest(std::move(request));
    if (fresh) // against the asking window's left edge (its right when there is no room), not kept as its place
        if (SSNewUIWindow* asking = owner.empty() ? nullptr : windows.find(owner))
        {
            const sswin::Rect e = windows.rectOf(asking);
            sswin::Rect       r = windows.rectOf(open);
            r.x = e.x - r.w - 8.f;
            if (r.x < 0.f)
                r.x = e.x + e.w + 8.f;
            r.y = e.y + 120.f;
            windows.place(open, r, false);
        }
}
} // namespace

const void*& ssNewUIPipetteOwner()
{
    static const void* sOwner = nullptr;
    return sOwner;
}

bool ssNewUIColorPickerOn()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    return windows.active() && ssroute::nativeOn(kKind, windows.routeState());
}

bool ssNewUIOpenColorPicker(SSColorPickRequest request)
{
    if (!ssNewUIColorPickerOn())
        return false;
    registerKind();
    gPending = std::make_unique<SSColorPickRequest>(std::move(request));
    doOnIdleOneTime([]() { openNow(); });
    return true;
}

void ssNewUICloseColorPicker(const std::string& owner)
{
    if (gPending && gPending->owner == owner)
        gPending.reset();
    if (ColorPickWindow* w = findPicker())
        if (w->askedBy(owner))
            w->dismiss();
}
