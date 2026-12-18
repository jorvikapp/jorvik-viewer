// #703 Own window (rule 2.3, plan step 3): the carriers of framework windows out in OS windows of their own
// (ssnewuiwindowout.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiwindowout.h"
#include "ssnewuiwindowicon.h"

#include "llfloater.h"
#include "llfloaterpopout.h"
#include "llfocusmgr.h"
#include "llmenugl.h"
#include "llui.h"
#include "llview.h"
#include "llviewermenu.h" // gMenuHolder
#include "llviewerwindow.h"
#include "llwindow.h"
#include "llwindowsdl.h" // the viewer's own OS window (drag out / back: where it is)
#include "ssnewui.h" // SSNewUI::abandoned
#include "ssnewuiconfirm.h" // a question asked by the window, shown in its context
#include "ssnewuifieldfocus.h"
#include "ssnewuiperson.h" // the person card, following the window it opens from
#include "lltimer.h"
#include "lltooldraganddrop.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowinput.h"
#include "ssnewuiwindowhead.h" // what in the header takes its own press
#include "ssnewuiwindowos.h"   // decision 36: the per-platform layer (title bar, icon, flash, moves)
#include "ssnewuiwindowoutrules.h"
#include "ssnewuiicons.h"       // the window's icon from the set (board 43)
#include "ssnewuiwindowroute.h" // ... through the classic window it stands for
#include "llagent.h"            // Do Not Disturb holds the flash
#include "lltrans.h"
#include "lluiimage.h"
#include "llviewercontrol.h"
#include "llviewertexturelist.h" // LLUIImageList: the icon's glyph rasterized
#include "ssrmluiauxslots.h"
#include "ssrmluihost.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Input.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <climits>
#include <memory>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
// One window out (or waiting to go out). Its input view keeps a pointer to it: held by unique_ptr, never moved.
struct Out
{
    SSNewUIWindow*      w = nullptr;     // null: it closed (never touched again); its carrier goes
    std::string         name;            // LLFloaterPopout's saved placement ("newui_people")
    bool                restore  = false; // into the OS place saved for it (it closed out there)
    bool                back     = false; // asked back in the viewer
    bool                released = false; // its context went (the window was destroyed)
    U32                 slot     = U32_MAX;
    LLHandle<LLFloater> carrier;
    LLView*             input = nullptr; // the carrier's child (valid while `carrier` is)
    // decision 36: its OS window's own header (the platform layer's link; the hit test reads frame.layout)
    ssos::Frame frame;
    bool        square = false, maxShown = false; // its corners square (maximized or snapped); Maximize shows Restore
    // drag back (board 44): its OS move over the viewer (see-through), and where it was let go (taken at the next update)
    bool        overViewer = false, dropPending = false;
    float       dropX = 0.f, dropY = 0.f;
};
std::vector<std::unique_ptr<Out>> gOuts;
bool                              gHooked = false;

Out* outOf(const SSNewUIWindow* w)
{
    for (auto& o : gOuts)
        if (w && o->w == w)
            return o.get();
    return nullptr;
}

Out* outOfCarrier(const LLFloater* floater)
{
    for (auto& o : gOuts)
        if (floater && o->carrier.get() == floater)
            return o.get();
    return nullptr;
}

// The carrier's input view: the pointer and the keys of its OS window, to the window's own context. Its events arrive
// inside LLFloaterPopout's scope of that window: the root view and the display scale are that window's.
class CarrierInput final : public LLView
{
public:
    CarrierInput(const LLView::Params& p, Out* out) : LLView(p), mOut(out) {}

    // The window while it is out (its document in its own context), else null.
    SSNewUIWindow* win() const
    {
        // (RmlUi given up for the session, or the interface layer gone: nothing more goes to its context)
        return mOut->w && mOut->w->mAux && !mOut->released && !SSNewUI::abandoned() && ssRmlUiNativeWindowsUsable() ? mOut->w : nullptr;
    }
    SSNewUIWindowInput in() const
    {
        SSNewUIWindow* w = win();
        return SSNewUIWindowInput(SSNewUIWindows::instance(), w ? w->mAux : nullptr);
    }
    void mark()
    {
        if (SSNewUIWindow* w = win())
            w->mRepaint = true;
    }
    // framebuffer pixels per UI unit of this OS window
    static float density() { return gViewerWindow ? gViewerWindow->getDisplayScale().mV[VX] : 0.f; }

    // The pointer to the window's context; true when it is over the window's document.
    bool toRml(S32 x, S32 y, MASK mask)
    {
        SSNewUIWindow* w = win();
        const float    d = density();
        if (!w || !w->doc || d <= 0.f)
            return false;
        if (gMenuHolder && gMenuHolder->hasVisibleMenu())
            gMenuHolder->hideMenus(); // (a classic menu opened from it in this OS window's root: nothing here draws it)
        const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        if (x != mLastX || y != mLastY || rootH != mLastH)
        {
            mLastX = x;
            mLastY = y;
            mLastH = rootH;
            in().pointerMove(int(float(x) * d), int(float(rootH - y) * d), mask);
        }
        Rml::Element* hover = in().hover();
        if (hover != mLastHover)
        {
            mLastHover  = hover;
            mHoverSince = LLTimer::getTotalSeconds();
            hideTip();
            mark(); // (:hover styles)
        }
        return hover && (here(in().windowOf(hover)) || onPerson(hover) || onConfirm(hover));
    }
    // The window, or one shown in its OS window (opened from it: mHost).
    bool here(const SSNewUIWindow* hw) const
    {
        SSNewUIWindow* w = win();
        return w && hw && (hw == w || hw->mHost == w);
    }
    // Over a question asked from this window, shown in its context (SSNewUIConfirm).
    bool onConfirm(const Rml::Element* hover) const
    {
        const Rml::ElementDocument* doc = hover ? hover->GetOwnerDocument() : nullptr;
        return doc && SSNewUIConfirm::instance().ownsDocument(doc);
    }
    // Over the person card or its menu, opened from this window into its context.
    static bool onPerson(const Rml::Element* hover)
    {
        const Rml::ElementDocument* doc = hover ? hover->GetOwnerDocument() : nullptr;
        return doc && hover != doc && SSNewUIPerson::instance().ownsDocument(doc);
    }
    // The card or menu closes on a press anywhere but on it (the press goes on), as in the viewer.
    void closePersonUnless(Rml::Element* hover)
    {
        SSNewUIPerson& person = SSNewUIPerson::instance();
        if (person.isOpen() && !onPerson(hover))
        {
            person.close();
            mark();
        }
    }

    // ---- the tooltip: drawn by the window's own document (the viewer's tooltip view is not in this OS window) ----
    void hideTip()
    {
        SSNewUIWindow* w = win();
        if (!mTip || !w)
            return;
        mTip = false;
        std::vector<SSNewUIWindow*> docs = SSNewUIWindows::instance().guestsOf(w);
        docs.push_back(w);
        for (SSNewUIWindow* d : docs) // (drawn by the window it was over: this one, or one shown in it)
            if (Rml::Element* tip = d->doc ? d->doc->GetElementById("wtip") : nullptr)
                tip->SetClass("on", false);
        mark();
    }
    void showTip()
    {
        Rml::Element*  hover = mLastHover;
        SSNewUIWindow* w     = hover ? in().windowOf(hover) : nullptr; // (this one, or one shown in it)
        if (mTip || !here(w) || !w->doc)
            return;
        std::string text = w->toolTip(hover);
        for (Rml::Element* e = hover; text.empty() && e; e = e->GetParentNode())
            text = e->GetAttribute<Rml::String>("title", "");
        if (text.empty())
            return;
        Rml::Element* tip = w->doc->GetElementById("wtip");
        if (!tip)
        {
            Rml::ElementPtr made = w->doc->CreateElement("div");
            tip                  = made ? w->doc->AppendChild(std::move(made)) : nullptr;
            if (!tip)
                return;
            tip->SetId("wtip");
            tip->SetClassNames("popover wtip");
        }
        std::string rml;
        for (char c : text)
            rml += c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '&' ? "&amp;" : std::string(1, c);
        tip->SetInnerRML(rml);
        // under and right of the pointer (dp: this window's UI units), kept inside the window
        const S32   rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        const S32   rootW = LLUI::getInstance()->getRootView()->getRect().getWidth();
        float x = std::min(float(mLastX) + 12.f, std::max(4.f, float(rootW) - 284.f));
        float y = std::min(float(rootH - mLastY) + 18.f, std::max(4.f, float(rootH) - 40.f));
        if (const float dpr = w->mAux ? w->mAux->GetDensityIndependentPixelRatio() : 0.f; dpr > 0.f)
        {
            x -= w->doc->GetAbsoluteLeft() / dpr; // (in the document it hovers: one shown in this window sits off its corner)
            y -= w->doc->GetAbsoluteTop() / dpr;
        }
        tip->SetProperty("left", std::to_string(int(x)) + "dp");
        tip->SetProperty("top", std::to_string(int(y)) + "dp");
        tip->SetClass("on", true);
        mTip = true;
        mark();
    }
    // The field typing in the window's own context (an input, a textarea, an element marked data-field), or null.
    Rml::Element* focusedField() const
    {
        SSNewUIWindow* w = win();
        Rml::Element*  f = w ? w->mAux->GetFocusElement() : nullptr;
        if (!f || (f->GetTagName() != "input" && f->GetTagName() != "textarea" && !f->HasAttribute("data-field")))
            return nullptr;
        return f;
    }

    bool press(S32 x, S32 y, MASK mask, bool doubleClick)
    {
        if (!toRml(x, y, mask))
            return false;
        Rml::Element* hover     = in().hover();
        hideTip();
        closePersonUnless(hover);
        const bool    framework = !onPerson(hover) && in().framePress(hover, x, y, mask, doubleClick);
        if (!win())
            return true; // (its close button: it is gone)
        if (!framework)
            in().button(0, true, mask);
        mDrag = in().dragging(); // (a drag of its own, an item out of it)
        switch (sswininput::afterPress(focusedField() != nullptr, true, false, gFocusMgr.getKeyboardFocus() == this, false, false))
        {
            case sswininput::PressKeyboard::Take:
                gFocusMgr.setKeyboardFocus(this);
                applyTextInput();
                // #1800: a press on the field itself may show the on-screen keyboard (a double click's
                // first press asked)
                if (Rml::Element* field = focusedField(); !doubleClick && field && field->Contains(hover) && getWindow())
                    getWindow()->requestScreenKeyboard();
                break;
            case sswininput::PressKeyboard::ToWindow:
            case sswininput::PressKeyboard::ToWorld:
                gFocusMgr.setKeyboardFocus(nullptr); // a control, not a field: keys go to the active window (this one)
                break;
            case sswininput::PressKeyboard::Keep:
                break;
        }
        mPressed = true;
        gFocusMgr.setMouseCapture(this); // (a slider dragged off the window still follows; the release is ours)
        mark();
        return true;
    }
    bool handleMouseDown(S32 x, S32 y, MASK mask) override { return press(x, y, mask, false); }
    bool handleDoubleClick(S32 x, S32 y, MASK mask) override
    {
        if (!press(x, y, mask, true))
            return false;
        if (win())
            in().button(0, false, mask); // (RmlUi makes the double click from two quick presses)
        return true;
    }
    bool handleMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (!std::exchange(mPressed, false))
            return false;
        if (std::exchange(mDrag, false))
            in().dragEnd(x, y);
        if (win())
        {
            toRml(x, y, mask);
            in().button(0, false, mask);
        }
        if (hasMouseCapture())
            gFocusMgr.setMouseCapture(nullptr);
        mark();
        return true;
    }
    bool handleRightMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (!toRml(x, y, mask))
            return false;
        hideTip();
        if (onPerson(in().hover()))
        {
            mRight = true; // (a right press on the card stays on it; its release too)
            return true;
        }
        closePersonUnless(in().hover());
        in().focus(in().hover()); // raise / activate only
        in().button(1, true, mask);
        mRight = true;
        gFocusMgr.setMouseCapture(this);
        mark();
        return true;
    }
    bool handleRightMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (!std::exchange(mRight, false))
            return false;
        if (win())
            in().button(1, false, mask);
        if (hasMouseCapture())
            gFocusMgr.setMouseCapture(nullptr);
        mark();
        return true;
    }
    // the middle button: nothing of the window uses it; over it, no Speak
    bool handleMiddleMouseDown(S32 x, S32 y, MASK mask) override { return mMiddle = toRml(x, y, mask); }
    bool handleMiddleMouseUp(S32, S32, MASK) override { return std::exchange(mMiddle, false); }
    bool handleHover(S32 x, S32 y, MASK mask) override
    {
        if (mDrag && in().dragging())
        {
            in().dragMove(x, y); // (only the moves count: this window's units)
            getWindow()->setCursor(UI_CURSOR_ARROW);
            return true;
        }
        const bool over = toRml(x, y, mask);
        if (mPressed)
            mark(); // (a slider follows the pointer)
        if (over || mPressed)
        {
            getWindow()->setCursor(ssRmlUiCursorType());
            return true;
        }
        return false;
    }
    bool handleScrollWheel(S32 x, S32 y, S32 clicks) override
    {
        if (!toRml(x, y, 0))
            return false;
        hideTip();
        in().wheel(float(clicks));
        mark();
        return true;
    }
    // (its tooltip view is not drawn by the window's recorder: none rather than a stale one, as the native windows)
    // (LLFloaterPopout asks every frame the pointer is in the window: shown after a rest of half a second)
    bool handleToolTip(S32 x, S32 y, MASK mask) override
    {
        if (!toRml(x, y, mask))
            return false;
        if (!mPressed && !mDrag && LLTimer::getTotalSeconds() - mHoverSince >= 0.5)
            showTip();
        return true;
    }
    // An item of the classic drag tool over the window: only the window may take it, never the world behind it.
    bool handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop, EDragAndDropType cargo_type, void* cargo_data, EAcceptance* accept,
                           std::string& tooltip_msg) override
    {
        if (!toRml(x, y, mask))
            return false;
        *accept = ACCEPT_NO;
        in().inventoryDrop(in().hover(), mask, drop, cargo_type, cargo_data, accept, tooltip_msg);
        mark();
        return true;
    }
    // A Ctrl / Alt key while it types: the window's command keys (a script's Ctrl+S), then the field's editing keys
    // (Ctrl alone; with Shift only Ctrl+Shift+Z), as in the viewer.
    bool commandKey(KEY key, MASK mask)
    {
        SSNewUIWindow* w     = win();
        Rml::Element*  field = focusedField();
        if (!w || !field)
            return false;
        if (SSNewUIWindow* fw = in().windowOf(field); fw && here(fw))
            w = fw; // (a field of one shown in this window: that one's keys)
        if (w->onCommandKey(key, mask))
        {
            mark();
            return true;
        }
        if (mask != MASK_CONTROL && !(mask == (MASK_CONTROL | MASK_SHIFT) && key == 'Z'))
            return false;
        switch (key)
        {
            case 'A': case 'C': case 'X': case 'V': case 'Z': case 'Y': break;
            default: return false;
        }
        return handleKeyHere(key, mask);
    }
    void onMouseCaptureLost() override
    {
        if (std::exchange(mDrag, false))
            in().captureLost(mLastX, mLastY);
        if (std::exchange(mPressed, false) && win())
            in().button(0, false, MASK_NONE);
        mRight = false;
        LLView::onMouseCaptureLost();
    }

    // ---- the keyboard: while a field of the window types ----
    bool handleKeyHere(KEY key, MASK mask) override
    {
        Rml::Element* field = focusedField();
        if (!field)
            return false;
        if (onConfirm(field) && SSNewUIConfirm::instance().handleKey(key, mask))
        {
            mark(); // (a question asked here: Enter its default, Esc its safe answer; the editing keys go on to its field)
            return true;
        }
        if (in().windowFieldKey(key, mask, field))
        {
            mark();
            return true;
        }
        switch (sswininput::fieldKey(key == KEY_ESCAPE, key == KEY_RETURN, key == KEY_TAB, (mask & (MASK_CONTROL | MASK_ALT)) != 0))
        {
            case sswininput::FieldKey::Leave:
            {
                const bool inWindow = in().windowOf(field) != nullptr;
                ssnewui::leaveField(field);
                gFocusMgr.setKeyboardFocus(nullptr);
                if (inWindow)
                    in().deactivate();
                break;
            }
            case sswininput::FieldKey::Return:
                in().fieldReturn(field, mask);
                break;
            case sswininput::FieldKey::Tab:
                in().keyDown(Rml::Input::KI_TAB, mask);
                break;
            case sswininput::FieldKey::Forward:
                forwardKey(key, mask);
                break;
        }
        mark();
        return true; // (every key is the field's while it types, as in the viewer)
    }
    void forwardKey(KEY key, MASK mask)
    {
        Rml::Input::KeyIdentifier ki = Rml::Input::KI_UNKNOWN;
        switch (key)
        {
            case KEY_BACKSPACE: ki = Rml::Input::KI_BACK; break;
            case KEY_DELETE: ki = Rml::Input::KI_DELETE; break;
            case KEY_LEFT: ki = Rml::Input::KI_LEFT; break;
            case KEY_RIGHT: ki = Rml::Input::KI_RIGHT; break;
            case KEY_UP: ki = Rml::Input::KI_UP; break;
            case KEY_DOWN: ki = Rml::Input::KI_DOWN; break;
            case KEY_HOME: ki = Rml::Input::KI_HOME; break;
            case KEY_END: ki = Rml::Input::KI_END; break;
            default: break;
        }
        // the standard editing keys (the viewer's clipboard, ssrmluihost.cpp)
        static const std::pair<KEY, Rml::Input::KeyIdentifier> kEditKeys[] = {
            { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'X', Rml::Input::KI_X }, { 'V', Rml::Input::KI_V } };
        for (const auto& [letter, id] : kEditKeys)
            if (ki == Rml::Input::KI_UNKNOWN && (mask & MASK_CONTROL) && key == letter)
                ki = id;
        if (ki != Rml::Input::KI_UNKNOWN)
            in().keyDown(ki, mask);
    }
    bool handleUnicodeCharHere(llwchar uni_char) override
    {
        Rml::Element* field = focusedField();
        if (!field || uni_char < 0x20)
            return false;
        in().typing(field);
        in().text(static_cast<Rml::Character>(uni_char));
        mark();
        return true;
    }
    void applyTextInput()
    {
        if (gFocusMgr.getKeyboardFocus() != this || !getWindow())
            return;
        Rml::Element* f        = focusedField();
        const bool    password = f && f->GetTagName() == "input" && f->GetAttribute<Rml::String>("type", "") == "password";
        getWindow()->setTextInputMode(nullptr, password ? LLWindow::ETextInputMode::Password : LLWindow::ETextInputMode::Text);
    }
    void onFocusReceived() override
    {
        applyTextInput();
        mark();
        LLView::onFocusReceived();
    }
    void onFocusLost() override
    {
        if (getWindow())
            getWindow()->allowLanguageTextInput(nullptr, false);
        if (Rml::Element* field = focusedField())
        {
            ssnewui::leaveField(field); // (the field and its ring let go, as in the viewer)
            mark();
        }
        LLView::onFocusLost();
    }

private:
    Out*          mOut;
    S32           mLastX = S32_MIN, mLastY = S32_MIN, mLastH = 0;
    Rml::Element* mLastHover = nullptr;
    F64           mHoverSince = 0.0;
    bool          mPressed = false, mDrag = false, mRight = false, mMiddle = false, mTip = false;
};

// The floater LLFloaterPopout carries into the OS window: no chrome of its own (the document draws everything), its
// input view the only thing in it. Outside the registry; saved under the window's name (NativeFloaterWindows).
class Carrier final : public LLFloater
{
public:
    Carrier(const std::string& name, const LLFloater::Params& p, Out* out) : LLFloater(LLSD(name), p), mOut(out) {}
    void draw() override {} // (never in the viewer: popped out in the update that made it)
    // Ctrl+W or Close All in its OS window: the window closes, remembered as out (it opens there again)
    void onClose(bool app_quitting) override
    {
        if (!app_quitting && mOut->w)
            SSNewUIWindows::instance().close(mOut->w);
    }

private:
    Out* mOut;
};

void destroyCarrier(Out& o)
{
    LLFloater* c = o.carrier.get();
    // the platform layer lets go first (its OS window may be gone already: docked by the pop-out host)
    if (!c || LLFloaterPopout::nativeWindowOf(c) != o.frame.window)
        o.frame.window = nullptr;
    ssos::forget(&o.frame);
    if (o.input && (gFocusMgr.getMouseCapture() == o.input))
        gFocusMgr.setMouseCapture(nullptr);
    if (o.input && gFocusMgr.getKeyboardFocus() == o.input)
        gFocusMgr.setKeyboardFocus(nullptr);
    o.input   = nullptr;
    o.carrier = LLHandle<LLFloater>();
    if (!c)
        return;
    if (LLView* parent = c->getParent())
        parent->removeChild(c);
    c->die(); // (LLFloater::destroy() is this plus a registry removal; it has no registry entry)
}

// A classic floater opened from the window's callbacks while out (its "Open classic" row, a person's Pay or Map, an
// alert or a modal dialog): LLFloaterPopout's scope made it a child of that OS window's floater view, where nothing
// draws it (the window shows its context only). It goes to the viewer, as the native host's rehome does.
void rehome(LLFloater* carrier)
{
    LLView* holder = carrier ? carrier->getParent() : nullptr;
    if (!holder || !gFloaterView || holder == gFloaterView)
        return;
    const auto children = *holder->getChildList();
    for (LLView* child : children)
    {
        LLFloater* f = dynamic_cast<LLFloater*>(child);
        if (!f || f == carrier || f->isDead())
            continue;
        holder->removeChild(f);
        gFloaterView->addChild(f);
        gFloaterView->adjustToFitScreen(f, false);
        if (f->getVisible())
            f->setFrontmost(true);
    }
}

// Its slot let go: the context first (unless the window's destruction took it), then the claim.
void freeSlot(Out& o)
{
    if (o.slot >= kRmlUiAuxSlots)
        return;
    if (!o.released)
        ssRmlUiAuxRelease(o.slot);
    o.released = true;
    ssRmlUiAuxClaim(o.slot, false);
    o.slot = U32_MAX;
}

// decision 36: the header as laid out (its framebuffer pixels), for the OS hit test: its band, Maximize, and what in it
// or over it takes its own press (its buttons, a field laid over it, a window, card or question shown over it, its menu).
ssout::Box boxOf(Rml::Element* e)
{
    return e ? ssout::Box{ e->GetAbsoluteLeft(), e->GetAbsoluteTop(), e->GetOffsetWidth(), e->GetOffsetHeight() } : ssout::Box{};
}

void collectControls(Rml::Element* e, std::vector<ssout::Box>& out)
{
    for (int i = 0, n = e ? e->GetNumChildren() : 0; i < n; ++i)
    {
        Rml::Element* c = e->GetChild(i);
        if (!c || !c->IsVisible())
            continue;
        if (sswinhead::isControl(c, e))
        {
            if (c->GetOffsetWidth() > 0.f && c->GetOffsetHeight() > 0.f)
                out.push_back(boxOf(c));
        }
        else
            collectControls(c, out);
    }
}

void refreshLayout(Out& o)
{
    ssout::Layout         l;
    SSNewUIWindow*        w    = o.w;
    Rml::Context*         ctx  = w && !o.released ? w->mAux : nullptr;
    Rml::ElementDocument* doc  = ctx ? w->doc : nullptr;
    Rml::Element*         head = doc ? doc->GetElementById("whead") : nullptr;
    if (head && head->GetOffsetHeight() > 0.f && ctx->GetDimensions().x > 0 && ctx->GetDimensions().y > 0)
    {
        const float dpr = std::max(1.f, ctx->GetDensityIndependentPixelRatio());
        l.width         = float(ctx->GetDimensions().x);
        l.height        = float(ctx->GetDimensions().y);
        l.headBottom    = head->GetAbsoluteTop() + head->GetOffsetHeight();
        l.band          = 5.f * dpr;
        l.corner        = 14.f * dpr;
        l.maxButton     = boxOf(doc->GetElementById("wmax"));
        collectControls(head, l.controls);
        for (int i = 0, n = ctx->GetNumDocuments(); i < n; ++i)
            if (Rml::ElementDocument* d = ctx->GetDocument(i); d && d != doc && d->IsVisible())
                l.controls.push_back(boxOf(d));
        if (Rml::Element* menu = doc->GetElementById("wmenu"))
            for (int i = 0, n = menu->GetNumChildren(); i < n; ++i)
                if (Rml::Element* m = menu->GetChild(i); m && m->IsVisible())
                    l.controls.push_back(boxOf(m));
        if (doc->IsClassSet("osmax") != o.maxShown)
            doc->SetClass("osmax", o.maxShown); // (a document made again, a theme switch: Restore still shows)
    }
    l.maximized    = o.maxShown;
    o.frame.layout = std::move(l);
}

// Maximized, restored or snapped: square corners, and Maximize turns into Restore.
void osChanged(Out& o)
{
    SDL_Window* native = o.frame.window;
    if (!native)
        return;
    if (const bool sq = ssos::squareNow(native); sq != o.square)
    {
        o.square = sq;
        ssos::setCorners(native, sq);
    }
    if (const bool max = ssos::maximized(native); max != o.maxShown)
    {
        o.maxShown = max;
        if (o.w && o.w->doc && o.w->mAux && !o.released)
        {
            o.w->doc->SetClass("osmax", max);
            o.w->mRepaint = true;
        }
        o.frame.layout.maximized = max;
    }
}

// decision 36 (board 44c): the taskbar title, "Chat - Slipstream".
std::string osTitleOf(const SSNewUIWindow* w)
{
    return ssout::osTitle(w ? w->title : std::string(), LLTrans::getString("APP_NAME"));
}

// The window's icon in the set (board 43, sswinicon), else none (the viewer's icon stays).
std::string iconNameOf(const SSNewUIWindow* w)
{
    return w ? sswinicon::of(w->rml() ? w->rml() : "", w->kind) : std::string();
}

// The set's glyph `name` rasterized light at `gs` px, RGBA top down (empty: none).
std::vector<uint8_t> glyphOf(const std::string& name, int gs)
{
    std::vector<uint8_t>         out;
    LLPointer<LLUIImage>         img  = name.empty() ? LLPointer<LLUIImage>() : LLUI::getUIImage(name);
    const LLUIImage::VectorSpec* spec = img.notNull() ? img->getVectorSpec() : nullptr;
    if (!spec)
        return out;
    LLUIImage::VectorSpec light = *spec;
    light.mColor                = LLColor4U(232, 234, 240, 255); // (board 44c: the glyph light on the dark tile)
    light.mColorName.clear();
    LLPointer<LLImageRaw> raw = LLUIImageList::getInstance()->rasterizeVectorRaw(light, gs, gs);
    if (raw.isNull() || raw->getComponents() != 4 || raw->getWidth() != gs || raw->getHeight() != gs)
        return out;
    out.resize(size_t(gs) * size_t(gs) * 4u);
    const U8* src = raw->getData();
    for (int y = 0; y < gs; ++y) // (LLImageRaw is bottom up)
        std::memcpy(&out[size_t(y) * size_t(gs) * 4u], src + size_t(gs - 1 - y) * size_t(gs) * 4u, size_t(gs) * 4u);
    return out;
}

// Its taskbar and Alt+Tab icon: its glyph on the viewer's dark tile (no per-window app ID: Windows' default grouping
// keeps the out windows under the viewer's button, each with its own thumbnail, icon and title; decision 36).
void setIconOf(Out& o)
{
    const std::string name = iconNameOf(o.w);
    const std::vector<uint8_t> big = glyphOf(name, 38), small = glyphOf(name, 19);
    if (big.empty())
        return;
    ssos::setIcon(o.frame.window, ssout::composeIcon(big.data(), 38, 64), 64,
                  small.empty() ? std::vector<uint8_t>() : ssout::composeIcon(small.data(), 19, 32));
}

// ---- drag out and back (board 44): the viewer's OS window in global (SDL) coordinates, and its dp ----
struct Viewer
{
    SDL_Window* main = nullptr;
    float       x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    float       k = 1.f; // dp per global unit
    bool        ok = false;
    ssout::Box  toGlobal(const sswin::Rect& r) const { return { x + r.x / k, y + r.y / k, r.w / k, r.h / k }; }
};

Viewer viewer()
{
    Viewer      v;
    LLWindowSDL* platform = gViewerWindow ? dynamic_cast<LLWindowSDL*>(gViewerWindow->getWindow()) : nullptr;
    v.main                = platform ? platform->getMainSDLWindow() : nullptr;
    const float density   = SSNewUIWindows::instance().density(); // (framebuffer pixels per dp)
    if (!v.main || density <= 0.f || (SDL_GetWindowFlags(v.main) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN)))
        return v;
    int x = 0, y = 0, w = 0, h = 0;
    SDL_GetWindowPosition(v.main, &x, &y);
    SDL_GetWindowSize(v.main, &w, &h);
    v.x  = float(x);
    v.y  = float(y);
    v.w  = float(w);
    v.h  = float(h);
    v.k  = std::max(0.01f, SDL_GetWindowPixelDensity(v.main)) / density;
    v.ok = w > 0 && h > 0;
    return v;
}

// The pointer (global) during an OS move of `o`'s window: over the viewer, where (dp), and where the window is (dp).
struct Over
{
    bool        over = false;
    float       px = 0.f, py = 0.f;
    sswin::Rect shown;
};
Over overOf(const Out& o, const Viewer& v, float gx, float gy)
{
    Over r;
    if (!v.ok || !o.frame.window || !o.w)
        return r;
    r.over = ssout::inside({ v.x, v.y, v.w, v.h }, gx, gy);
    r.px   = (gx - v.x) * v.k;
    r.py   = (gy - v.y) * v.k;
    int wx = 0, wy = 0;
    SDL_GetWindowPosition(o.frame.window, &wx, &wy);
    r.shown = { (float(wx) - v.x) * v.k, (float(wy) - v.y) * v.k, o.w->mRect.w, o.w->mRect.h };
    return r;
}

// Its OS window moves (its header dragged; on Windows inside the OS's move loop, the viewer's frames held): see-through
// over the viewer, the spot it would take lit with its hint (by the viewer, or on Windows by the outline window).
void dragBackMoving(Out& o, float gx, float gy)
{
    if (!o.w || o.released || !o.frame.window)
        return;
    const Viewer v = viewer();
    const Over   at = overOf(o, v, gx, gy);
    if (at.over != o.overViewer)
    {
        o.overViewer = at.over;
        ssos::seeThrough(o.frame.window, at.over);
    }
    const bool held = ssos::viewerHeldWhileMoving();
    const SSNewUIWindows::OutDrop d = SSNewUIWindows::instance().previewOut(o.w, at.over, at.px, at.py, at.shown, !held);
    if (!held)
        return;
    if (!d.spot)
    {
        ssos::hideOverlay();
        return;
    }
    ssos::Overlay ov;
    ov.parent = v.main;
    ov.shape  = v.toGlobal(d.at);
    ov.dashed = false;
    ov.scale  = 1.f / v.k;
    if (!d.text.empty())
    {
        ov.hint = v.toGlobal(d.hint);
        ov.text = d.text;
    }
    ssos::showOverlay(ov);
}

// Let go (the end of the OS move): taken at the next pop-out update, outside the OS's move loop and any event.
void dragBackEnd(Out& o, float gx, float gy)
{
    if (o.overViewer && o.frame.window)
        ssos::seeThrough(o.frame.window, false);
    o.overViewer = false;
    ssos::hideOverlay();
    o.dropPending = true;
    o.dropX       = gx;
    o.dropY       = gy;
    LLFloaterPopout::requestWork();
}

// Its OS window takes the kit header as its title bar (it was made without a frame).
void adoptOs(Out& o)
{
    LLFloater*  c      = o.carrier.get();
    SDL_Window* native = c ? LLFloaterPopout::nativeWindowOf(c) : nullptr;
    if (!native)
        return;
    Out* op         = &o; // (held by unique_ptr, never moved)
    o.frame.changed = [op]() { osChanged(*op); };
    o.frame.moving  = [op](float gx, float gy) { dragBackMoving(*op, gx, gy); };
    o.frame.moveEnd = [op](float gx, float gy) { dragBackEnd(*op, gx, gy); };
    if (!ssos::adopt(native, &o.frame))
        LL_WARNS("RmlUi") << "New interface: an out window's header could not become its title bar; its More menu brings it back" << LL_ENDL;
    o.square = !ssos::squareNow(native); // (set either way on the first call)
    osChanged(o);
    setIconOf(o);
    if (o.w)
        o.w->mRepaint = true; // (the layout is read after its next drawing)
}

// Out now: a carrier, LLFloaterPopout's OS window round it, the document and model moved to the slot's context.
// False: it stays in the viewer (the entry goes).
bool popNow(Out& o)
{
    SSNewUIWindow* w    = o.w;
    const U32      slot = ssRmlUiAuxTake();
    if (slot == U32_MAX || !gFloaterView)
    {
        LL_WARNS("RmlUi") << "New interface: out: " << (slot == U32_MAX ? "every pop-out slot is taken" : "no floater view") << LL_ENDL;
        ssRmlUiAuxClaim(slot, false);
        return false;
    }
    const sswin::Rect r = SSNewUIWindows::instance().rectOf(w);
    LLFloater::Params p = LLFloater::getDefaultParams();
    p.name              = "sl_newui_popout";
    p.title             = osTitleOf(w); // (its OS window's: "Chat - Slipstream")
    p.rect              = LLRect(0, S32(ll_round(std::max(r.h, 160.f))), S32(ll_round(std::max(r.w, 240.f))), 0);
    p.min_width         = 240;
    p.min_height        = 160;
    p.can_pop_out       = true;
    p.can_minimize      = false;
    p.can_tear_off      = false;
    p.can_resize        = false;
    p.can_dock          = false;
    p.can_close         = true;
    p.reuse_instance    = true;
    p.save_rect         = false;
    p.save_visibility   = false;
    p.header_height     = 0;
    p.visible           = true;
    Carrier* c = new (std::nothrow) Carrier(o.name, p, &o);
    if (!c)
    {
        ssRmlUiAuxClaim(slot, false);
        return false;
    }
    LLView::Params ip;
    ip.name          = "sl_newui_popout_input";
    ip.rect          = c->getLocalRect();
    ip.follows.flags = FOLLOWS_ALL;
    ip.mouse_opaque  = false;
    CarrierInput* input = new (std::nothrow) CarrierInput(ip, &o);
    if (!input)
    {
        c->die();
        ssRmlUiAuxClaim(slot, false);
        return false;
    }
    c->addChild(input); // front: its OS window's pointer
    gFloaterView->addChild(c);
    c->setVisible(true); // (a floater is made hidden; LLFloaterPopout pops out only a shown one)
    o.carrier = c->getHandle();
    o.input   = input;
    if (!LLFloaterPopout::popOut(c, o.restore, true)) // (decision 36: no OS frame; its kit header is the title bar)
    {
        destroyCarrier(o);
        ssRmlUiAuxClaim(slot, false);
        return false;
    }
    o.slot     = slot;
    o.released = false;
    Rml::Context* aux = ssRmlUiAuxContext(slot);
    if (!aux || !SSNewUIWindows::instance().moveOut(w, aux, slot))
    {
        // (it stays in the viewer, saved as not out; its OS window docks the carrier at the next update and the entry goes)
        if (o.w)
            SSNewUIWindows::instance().outRefused(o.w);
        o.back = true;
        c->setVisible(false);
        return true;
    }
    adoptOs(o);
    return true;
}

// LLFloaterPopout::sWindowsUpdate: the carriers docked go (their windows back in the viewer), the requested ones pop out.
// `quitting`: every OS window was docked; the windows come back saved as out (they open there again).
bool update(bool quitting)
{
    bool pending = false;
    // drag back (board 44): a followed OS move let go (X11: the button's state), then the drops taken
    for (auto& op : gOuts)
    {
        Out& o = *op;
        if (quitting || !o.w || o.released || !o.carrier.get())
        {
            o.dropPending = false;
            continue;
        }
        if (o.frame.following)
        {
            ssos::poll(&o.frame);
            pending = true;
        }
        if (std::exchange(o.dropPending, false))
        {
            const Over at = overOf(o, viewer(), o.dropX, o.dropY);
            SSNewUIWindows::instance().dropOut(o.w, at.over, at.px, at.py, at.shown);
        }
    }
    for (auto it = gOuts.begin(); it != gOuts.end();)
    {
        Out&       o = **it;
        LLFloater* c = o.carrier.get();
        if (c || o.slot != U32_MAX)
        {
            const bool docked = !c || c->isDead() || !c->isNativePopout();
            if (docked && !o.w && !o.released)
            {
                // closed, its teardown still to come (destroyClosing: an overlay mode holds the windows' sync): only
                // the carrier goes; its context and slot stay until ssnewuiout::release, for the window's documents and
                // a card or question shown there are in it still
                destroyCarrier(o);
                ++it;
                continue;
            }
            if (docked)
            {
                // its OS close button, a failed surface, asked back, closed, the viewer quitting
                if (o.w)
                    SSNewUIWindows::instance().moveBack(o.w, quitting && !o.back);
                freeSlot(o);
                destroyCarrier(o);
                it = gOuts.erase(it);
                continue;
            }
            rehome(c);
            if ((!o.w || o.back) && c->getVisible())
                c->setVisible(false); // (its OS window docks it at the next update)
            if (!o.w || o.back)
                pending = true;
            else if (const std::string t = osTitleOf(o.w); c->getTitle() != t)
                c->setTitle(t); // (LLFloaterPopout gives its OS window the carrier's title)
            ++it;
            continue;
        }
        // waiting to go out
        if (!o.w || o.back || quitting)
        {
            it = gOuts.erase(it);
            continue;
        }
        if (!ssRmlUiNativeWindowsUsable() || !popNow(o))
        {
            LL_INFOS("RmlUi") << "New interface: a window could not get an OS window of its own; it stays in the viewer"
                          << (ssRmlUiNativeWindowsUsable() ? "" : " (the pop-out host is not usable)") << LL_ENDL;
            if (o.w)
                SSNewUIWindows::instance().outRefused(o.w);
            if (o.carrier.get())
                destroyCarrier(o);
            it = gOuts.erase(it);
            continue;
        }
        pending |= o.back;
        ++it;
    }
    return pending;
}

// LLFloaterPopout::sWindowsRender: a carrier's window context into its OS window, inside that window's UI scope.
int render(LLFloater* floater, U64 surface, F32 scale)
{
    Out* o = outOfCarrier(floater);
    if (!o)
        return -1;
    if (!o->w || !o->w->mAux || o->released || o->slot >= kRmlUiAuxSlots)
        return 0;
    // Caret blink is driven by RmlUi's GetNextUpdateDelay() in ssrmluihost.cpp auxRender.
    const bool changed = std::exchange(o->w->mRepaint, false);
    const int  drawn   = ssRmlUiAuxRender(o->slot, surface, scale, changed) ? 1 : 0;
    if (changed && o->frame.window)
        refreshLayout(*o); // (laid out by that drawing: the hit test's header)
    return drawn;
}

// LLFloaterPopout::sWindowsEvent: a carrier's OS window's events, for its header (the platform layer).
void onEvent(LLFloater* floater, const SDL_Event& e)
{
    Out* o = outOfCarrier(floater);
    if (!o || !o->frame.window)
        return;
    ssos::event(&o->frame, e);
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED && o->w)
        o->w->mRepaint = true; // (its layout read again after the next drawing)
}

void install()
{
    if (gHooked)
        return;
    gHooked                         = true;
    LLFloaterPopout::sWindowsUpdate = &update;
    LLFloaterPopout::sWindowsRender = &render;
    LLFloaterPopout::sWindowsEvent  = &onEvent;
}
} // namespace

bool ssnewuiout::available()
{
    return usable() && ssRmlUiAuxClaims().count() < kRmlUiAuxSlots;
}

bool ssnewuiout::request(SSNewUIWindow* w, bool restore)
{
    if (!w)
        return false;
    if (Out* o = outOf(w))
    {
        o->back = false; // (asked back and out again before the update: it stays)
        return true;
    }
    if (!available())
        return false;
    std::unique_ptr<Out> o(new (std::nothrow) Out());
    if (!o)
        return false;
    o->w       = w;
    o->name    = "newui_" + w->key;
    o->restore = restore;
    try
    {
        gOuts.push_back(std::move(o));
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    install();
    LLFloaterPopout::requestWork();
    return true;
}

void ssnewuiout::requestBack(SSNewUIWindow* w)
{
    if (Out* o = outOf(w))
    {
        o->back = true;
        LLFloaterPopout::requestWork();
    }
}

void ssnewuiout::closed(SSNewUIWindow* w)
{
    if (Out* o = outOf(w))
    {
        o->w = nullptr;
        LLFloaterPopout::requestWork();
    }
}

void ssnewuiout::release(SSNewUIWindow* w)
{
    if (!w || w->mSlot >= kRmlUiAuxSlots)
        return;
    for (auto& o : gOuts)
        if (o->slot == w->mSlot && !o->w && !o->released)
        {
            ssRmlUiAuxRelease(o->slot); // (the claim stays until its carrier went)
            o->released = true;
        }
}

bool ssnewuiout::ownsKeyboard(const LLFocusableElement* focus)
{
    return focus && std::any_of(gOuts.begin(), gOuts.end(), [focus](const auto& o)
                                { return o->input && static_cast<const LLFocusableElement*>(o->input) == focus; });
}

bool ssnewuiout::usable() { return ssRmlUiNativeWindowsUsable(); }

// ---- drag out (board 44) ----
namespace
{
// The OS window `w` will get with the pointer at (px, py) dp in the viewer, grabbed at (grabX, grabY) dp from its top left:
// global coordinates, its size in the viewer's pixels (LLFloaterPopout::detach gives it the same).
bool outlineBox(const SSNewUIWindow* w, float px, float py, float grabX, float grabY, ssout::Box& out, Viewer& v)
{
    v = viewer();
    if (!w || !v.ok || !ssos::placesWindows())
        return false;
    out = ssout::outlineAt(v.x + px / v.k, v.y + py / v.k, grabX / v.k, grabY / v.k, std::max(240.f, w->mRect.w) / v.k,
                           std::max(160.f, w->mRect.h) / v.k);
    return true;
}
} // namespace

bool ssnewuiout::outlineAt(SSNewUIWindow* w, float px, float py, float grabX, float grabY)
{
    ssout::Box b;
    Viewer     v;
    if (!outlineBox(w, px, py, grabX, grabY, b, v))
        return false; // (Wayland: the compositor places it; no outline)
    ssos::Overlay ov;
    ov.parent = v.main;
    ov.shape  = b;
    ov.dashed = true;
    ov.scale  = 1.f / v.k;
    ssos::showOverlay(ov);
    return true;
}

void ssnewuiout::hideOutline() { ssos::hideOverlay(); }

bool ssnewuiout::goOutAt(SSNewUIWindow* w, float px, float py, float grabX, float grabY)
{
    if (!w)
        return false;
    ssout::Box b;
    Viewer     v;
    if (!outOf(w) && outlineBox(w, px, py, grabX, grabY, b, v))
    {
        // its OS place where the outline was: LLFloaterPopout opens it from its saved placement (x / y from the display's
        // usable area, its size from the window's: none saved)
        const SDL_Point pt{ int(std::lround(b.x + std::min(b.w, grabX / v.k))), int(std::lround(b.y + std::min(b.h, grabY / v.k))) };
        const SDL_DisplayID display = SDL_GetDisplayForPoint(&pt);
        SDL_Rect            area{};
        const char*         name = display ? SDL_GetDisplayName(display) : nullptr;
        if (name && SDL_GetDisplayUsableBounds(display, &area))
        {
            LLSD  saved = gSavedSettings.getLLSD("NativeFloaterWindows");
            LLSD& place = saved["newui_" + w->key];
            place.erase("width");
            place.erase("height");
            place["x"]         = int(std::lround(b.x)) - area.x;
            place["y"]         = int(std::lround(b.y)) - area.y;
            place["monitor"]   = name;
            place["maximized"] = false;
            gSavedSettings.setLLSD("NativeFloaterWindows", saved);
        }
    }
    return SSNewUIWindows::instance().setOut(w, true);
}

bool ssnewuiout::flashChat(const char* setting)
{
    for (auto& o : gOuts)
        if (o->w && o->w->kind == "chat" && o->frame.window && !o->released && o->carrier.get())
        {
            if (setting && gSavedSettings.controlExists(setting) && gSavedSettings.getBOOL(setting) && !gAgent.isDoNotDisturb())
                ssos::flash(&o->frame); // (in front already: nothing; until it comes to the front)
            return true;
        }
    return false;
}

void ssnewuiout::minimize(SSNewUIWindow* w)
{
    if (Out* o = outOf(w); o && o->frame.window)
        ssos::minimize(o->frame.window);
}

void ssnewuiout::toggleMaximize(SSNewUIWindow* w)
{
    if (Out* o = outOf(w); o && o->frame.window)
        ssos::toggleMaximize(o->frame.window);
}

namespace
{
CarrierInput* inputOf(const SSNewUIWindow* w)
{
    Out* o = outOf(w && w->mHost ? w->mHost : w); // (one shown in an out window's OS window: that one's)
    return o && o->input && o->carrier.get() ? static_cast<CarrierInput*>(o->input) : nullptr;
}
} // namespace

bool ssnewuiout::commandKey(KEY key, MASK mask)
{
    for (auto& o : gOuts)
        if (o->input && o->carrier.get() && gFocusMgr.getKeyboardFocus() == o->input)
            return static_cast<CarrierInput*>(o->input)->commandKey(key, mask);
    return false;
}

Rml::Element* ssnewuiout::focusedField(SSNewUIWindow* w)
{
    CarrierInput* input = inputOf(w);
    return input ? input->focusedField() : nullptr;
}

void ssnewuiout::adoptField(SSNewUIWindow* w)
{
    if (CarrierInput* input = inputOf(w); input && gFocusMgr.getKeyboardFocus() != input)
    {
        gFocusMgr.setKeyboardFocus(input);
        input->applyTextInput();
    }
}

namespace
{
// The carrier whose context holds `e` (out: its window's own context), or null.
CarrierInput* inputHolding(const Rml::Element* e)
{
    const Rml::Context* c = e ? e->GetContext() : nullptr;
    for (auto& o : gOuts)
        if (c && o->w && o->w->mAux == c && !o->released && o->input && o->carrier.get())
            return static_cast<CarrierInput*>(o->input);
    return nullptr;
}
} // namespace

bool ssnewuiout::takeKeyboard(Rml::Element* field)
{
    CarrierInput* input = inputHolding(field);
    if (!input || !field->IsVisible(true))
        return false;
    field->Focus();
    gFocusMgr.setKeyboardFocus(input);
    input->applyTextInput(); // (held already: onFocusReceived does not run again for the new field)
    input->mark();
    return gFocusMgr.getKeyboardFocus() == input;
}

bool ssnewuiout::hasKeyboard(const Rml::Element* field)
{
    CarrierInput* input = inputHolding(field);
    return input && gFocusMgr.getKeyboardFocus() == input && field->GetContext()->GetFocusElement() == field;
}
