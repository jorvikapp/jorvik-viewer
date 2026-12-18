/**
 * @file llfloatervrkeyboard.cpp
 * @brief VR on-screen keyboard (#1118). See llfloatervrkeyboard.h.
 */
#include "llviewerprecompiledheaders.h"

#include "llfloatervrkeyboard.h"

#include "llbutton.h"
#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llui.h"
#include "lluictrl.h"
#include "llviewerwindow.h"
#include "llvraudio.h"
#include "ssnewuitextentry.h"

namespace
{
constexpr S32 kKeyW = 40;
constexpr S32 kKeyH = 34;
constexpr S32 kGap = 4;
constexpr S32 kPad = 8;

// The field the keyboard serves (compared only, never dereferenced once it lost focus) and
// the field the user hid it for. #1072 a new-interface field: its input view (the same for every
// field of its documents) and where the field was when the keyboard was placed (another field: placed
// again).
LLFocusableElement* sFor = nullptr;
LLFocusableElement* sHiddenFor = nullptr;
LLRect sForRect;
bool sWatching = false;
bool sDrawingAbove = false;   // #1072 inside drawAboveInterface

// The focused element when it takes typed text: a classic text control, or (#1072) a new-interface
// input view whose RmlUi field has the focus (its handleUnicodeChar / handleKey type there). `where`:
// the field's screen rect, where the keyboard goes (empty: not known).
LLFocusableElement* textField(LLFocusableElement* focus, LLRect* where = nullptr)
{
    if (LLUICtrl* ctrl = dynamic_cast<LLUICtrl*>(focus))
    {
        if (!ctrl->acceptsTextInput() || !ctrl->getEnabled() || !ctrl->isInVisibleChain()) return nullptr;
        if (where) *where = ctrl->calcScreenRect();
        return ctrl;
    }
    const SSNewUITextEntry* rml = dynamic_cast<const SSNewUITextEntry*>(focus);
    if (!rml || !rml->textEntryFocused()) return nullptr;
    if (where) *where = rml->textEntryScreenRect();
    return focus;
}

LLFloaterVRKeyboard* findKeyboard()
{
    return LLFloaterReg::findTypedInstance<LLFloaterVRKeyboard>("vr_keyboard");
}

void hideKeyboard()
{
    if (LLFloaterVRKeyboard* kb = findKeyboard())
        if (kb->getVisible()) kb->setVisible(false);
    sFor = nullptr;
}
} // namespace

LLFloaterVRKeyboard::LLFloaterVRKeyboard(const LLSD& key)
    : LLFloater(key)
{
}

bool LLFloaterVRKeyboard::postBuild()
{
    buildKeys();
    return true;
}

void LLFloaterVRKeyboard::buildKeys()
{
    // Rows, top first. A key: its label, the character it types (0 = a special key), its width.
    struct K
    {
        const char* label;
        llwchar ch;
        KEY key;
        S32 w;
    };
    const K kSpecialBack = {"Backspace", 0, KEY_BACKSPACE, 84};
    const K kSpecialEnter = {"Enter", 0, KEY_RETURN, 84};
    std::vector<std::vector<K>> rows(5);
    for (const char* c = "1234567890"; *c; ++c) rows[0].push_back({nullptr, (llwchar)*c, 0, kKeyW});
    rows[0].push_back(kSpecialBack);
    for (const char* c = "qwertyuiop"; *c; ++c) rows[1].push_back({nullptr, (llwchar)*c, 0, kKeyW});
    rows[1].push_back({nullptr, (llwchar)'\'', 0, kKeyW});
    for (const char* c = "asdfghjkl"; *c; ++c) rows[2].push_back({nullptr, (llwchar)*c, 0, kKeyW});
    rows[2].push_back(kSpecialEnter);
    rows[3].push_back({"Shift", 0, 0, 64});
    for (const char* c = "zxcvbnm,.?"; *c; ++c) rows[3].push_back({nullptr, (llwchar)*c, 0, kKeyW});
    for (const char* c = "!@-:"; *c; ++c) rows[4].push_back({nullptr, (llwchar)*c, 0, kKeyW});
    rows[4].push_back({"Space", (llwchar)' ', 0, 196});
    rows[4].push_back({"<", 0, KEY_LEFT, kKeyW});
    rows[4].push_back({">", 0, KEY_RIGHT, kKeyW});
    rows[4].push_back({"Hide", 0, 0, 64});

    S32 width = 0;
    for (const auto& row : rows)
    {
        S32 w = 0;
        for (const K& k : row) w += k.w + kGap;
        width = llmax(width, w - kGap);
    }
    const S32 header = getHeaderHeight();
    const S32 height = (S32)rows.size() * (kKeyH + kGap) - kGap + 2 * kPad + header;
    reshape(width + 2 * kPad, height);

    for (size_t r = 0; r < rows.size(); ++r)
    {
        S32 x = kPad;
        const S32 top = height - header - kPad - (S32)r * (kKeyH + kGap);
        for (const K& k : rows[r])
        {
            LLButton::Params p;
            std::string label = k.label ? std::string(k.label) : wstring_to_utf8str(LLWString(1, k.ch));
            p.name(k.label ? std::string(k.label) : llformat("key_%u", (U32)k.ch));
            p.label(label);
            p.rect(LLRect(x, top, x + k.w, top - kKeyH));
            p.tab_stop(false);   // (a key never takes the focus from the field)
            p.follows.flags(FOLLOWS_LEFT | FOLLOWS_TOP);
            LLButton* b = LLUICtrlFactory::create<LLButton>(p);
            if (!b) continue;
            addChild(b);
            if (k.ch)
            {
                const llwchar ch = k.ch;
                b->setClickedCallback([this, ch](LLUICtrl*, const LLSD&) { onChar(ch); });
                if (ch >= 'a' && ch <= 'z') mLetters.push_back({b, ch});
            }
            else if (k.key)
            {
                const KEY key = k.key;
                b->setClickedCallback([this, key](LLUICtrl*, const LLSD&) { onKey(key); });
            }
            else if (std::string(k.label) == "Shift")
            {
                mShiftButton = b;
                b->setClickedCallback([this](LLUICtrl*, const LLSD&) { onShift(); });
            }
            else
            {
                b->setClickedCallback([this](LLUICtrl*, const LLSD&) { onHide(); });
            }
            x += k.w + kGap;
        }
    }
}

void LLFloaterVRKeyboard::onChar(llwchar c)
{
    LLFocusableElement* focus = gFocusMgr.getKeyboardFocus();
    if (!textField(focus)) return;
    if (mShift && c >= 'a' && c <= 'z') c = c - 'a' + 'A';
    focus->handleUnicodeChar(c, false);   // (as LLViewerWindow::handleUnicodeChar delivers typed text)
    if (mShift)
    {
        mShift = false;   // one-shot
        relabel();
    }
}

void LLFloaterVRKeyboard::onKey(KEY key)
{
    if (!gViewerWindow || !textField(gFocusMgr.getKeyboardFocus())) return;
    gViewerWindow->handleKey(key, MASK_NONE);
}

void LLFloaterVRKeyboard::onShift()
{
    mShift = !mShift;
    relabel();
}

void LLFloaterVRKeyboard::onHide()
{
    sHiddenFor = sFor;
    hideKeyboard();
    LL_INFOS("VR") << "on-screen keyboard hidden for this field" << LL_ENDL;
}

void LLFloaterVRKeyboard::relabel()
{
    for (const LetterKey& k : mLetters)
    {
        const llwchar c = mShift ? k.lower - 'a' + 'A' : k.lower;
        k.button->setLabel(wstring_to_utf8str(LLWString(1, c)));
    }
    if (mShiftButton) mShiftButton->setToggleState(mShift);
}

void LLFloaterVRKeyboard::placeFor(const LLRect& field_screen)
{
    if (!gFloaterView) return;
    LLRect field;
    gFloaterView->screenRectToLocal(field_screen, &field);
    const LLRect area = gFloaterView->getLocalRect();
    const S32 w = getRect().getWidth(), h = getRect().getHeight();
    // Below the field when it fits, else above it; centred on the field, kept on screen.
    S32 bottom = field.mBottom - kGap - h;
    if (bottom < area.mBottom) bottom = field.mTop + kGap;
    bottom = llclamp(bottom, area.mBottom, llmax(area.mBottom, area.mTop - h));
    const S32 left = llclamp(field.getCenterX() - w / 2, area.mLeft, llmax(area.mLeft, area.mRight - w));
    setOrigin(left, bottom);
}

void LLFloaterVRKeyboard::draw()
{
    // #1072 not in the floater layer (under the new interface's RmlUi layer): drawAboveInterface
    if (sDrawingAbove) LLFloater::draw();
}

// static
void LLFloaterVRKeyboard::drawAboveInterface()
{
    LLFloaterVRKeyboard* kb = sFor ? findKeyboard() : nullptr;   // (sFor: shown)
    if (!kb || !kb->getVisible()) return;
    const LLRect r = kb->calcScreenRect();
    LLUI::pushMatrix();
    LLUI::translate((F32)r.mLeft, (F32)r.mBottom);
    sDrawingAbove = true;
    kb->draw();
    sDrawingAbove = false;
    LLUI::popMatrix();
}

// static
bool LLFloaterVRKeyboard::shownAt(S32 screen_x, S32 screen_y)
{
    const LLFloaterVRKeyboard* kb = sFor ? findKeyboard() : nullptr;   // (sFor: shown)
    return kb && kb->getVisible() && kb->calcScreenRect().pointInRect(screen_x, screen_y);
}

// static
bool LLFloaterVRKeyboard::shownUnder(const LLView& view, S32 local_x, S32 local_y)
{
    if (!sFor) return false;   // (desktop: never shown)
    S32 sx = 0, sy = 0;
    view.localPointToScreen(local_x, local_y, &sx, &sy);
    return shownAt(sx, sy);
}

// static
void LLFloaterVRKeyboard::updateVR(bool wall_up)
{
    LLFocusableElement* focus = gFocusMgr.getKeyboardFocus();
    LLRect where;
    LLFocusableElement* field = wall_up ? textField(focus, &where) : nullptr;
    // Hide is over once ANOTHER text field takes the focus (a click on the world in between
    // does not count: the chat bar re-takes the focus often).
    if (field && focus != sHiddenFor) sHiddenFor = nullptr;
    if (!field || focus == sHiddenFor)
    {
        if (sFor) hideKeyboard();   // (one compare when it is not shown)
        return;
    }
    // shown for this field already (#1072 a new-interface field: and still where it was placed)
    const bool classic = dynamic_cast<LLUICtrl*>(focus) != nullptr;
    if (focus == sFor && (classic || where == sForRect)) return;
    LLFloaterVRKeyboard* kb = LLFloaterReg::getTypedInstance<LLFloaterVRKeyboard>("vr_keyboard");
    if (!kb) return;
    if (!sWatching)
    {
        // The VR session's end hides it (the desktop never shows it). Connected on first use.
        sWatching = true;
        LLVRAudio::addChangedCallback([]()
        {
            if (!LLVRAudio::active()) hideKeyboard();
        });
    }
    sForRect = where;
    if (where.isEmpty() && gFloaterView)
    {
        // (no place known: a pop-out window's field) under the middle of the screen
        const LLRect area = gFloaterView->calcScreenRect();
        where.setCenterAndSize(area.getCenterX(), area.getCenterY(), 2, 2);
    }
    kb->placeFor(where);
    if (!kb->getVisible()) kb->openFloater();   // (chrome: opening it does not take the focus)
    if (gFloaterView) gFloaterView->bringToFront(kb, false);
    sFor = focus;
    LL_INFOS("VR") << "on-screen keyboard shown for the focused text field" << LL_ENDL;
}
