// #703 / #1242 The new interface (see ssnewui.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiautoscroll.h"
#include "ssnewui.h"
#include "llcallbacklist.h"
#include "slbuildmode.h"
#include "slobjectedit.h"
#include "ssnewuitextentry.h" // #1072 the VR keyboard / dictation type into its fields
#include "llfloatervrkeyboard.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does
#include "ssnewuiwindowkinds.h" // ssNewUIChatFindUnderPointer
#include "ssnewuimenucatalog.h"
#include "pipeline.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llnavigationbar.h"
#include "llteleporthistory.h"
#include "lllocationhistory.h"
#include "llinventorymodel.h"
#include "llinventoryfunctions.h"
#include "llfavoritesbar.h"
#include "lllandmarkactions.h"
#include "llslurl.h"
#include "rlvactions.h"
#include "llcommandindex.h"
#include "llcommandsurface.h"
#include "ssnewuisearchroute.h" // where a result opens (round 3)
#include "llfloaterreg.h"
#include "llfloatersidepanelcontainer.h" // the classic Inventory's search (final A-M6)
#include "llpanelmaininventory.h"
#include "llsidepanelinventory.h"
#include "llfocusmgr.h"
#include "llkeyboard.h"
#include "ssnewuibarlayout.h"
#include "ssnewuicolumn.h"
#include "ssnewuinotices.h"
#include "ssnewuiperson.h" // #703 task 20: the person card and menu
#include "ssnewuiworldmenu.h" // #703 decision 14: the world menu
#include "ssnewuiconfirm.h" // #703 a link's "open it?"
#include "ssnewuistream.h" // #703 the stream (nearby chat over the world)
#include "ssnewuiminimap.h" // #703 decision 38: the mini map
#include "ssnewuiplace.h" // #703 the place field (task 22)
#include "slplacepreview.h" // #703 placement previews: the card by the pointer (board 33i)
#include "ssrmluiatlas.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"
#include "llmodaldialog.h"
#include "ssnewuidocs.h"
#include "ssnewuiicons.h"
#include "ssnewuikit.h"
#include "ssnewuikitvalues.h"
#include "ssnewuistatus.h"
#include "ssnewuimenus.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowinput.h" // #703 Own window: the framework's part of the input, one context
#include "ssnewuiwindowout.h"   // #703 Own window: a carrier's input view holding the keyboard
#include "ssnewuitools.h"
#include "llscriptfloater.h" // #703 gSLScriptFloaterPlaceHook
#include "llstartup.h"
#include "llviewerwindow.h"
#include "llrender.h"
#include "ssrmluihost.h"   // ssRmlUiCursorType
#include "lltoolbarview.h"
#include "lltooltip.h"
#include "lltrans.h"
#include "llui.h"
#include "llwindow.h"     // the text input and the cursor of the window
#include "llview.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "llviewermenufile.h" // #703 the Upload command: the file picker, upload_to_window
#include "ssnewuiuploadrules.h" // #703 ssupload::singleModel (the Upload command)
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "sscameramode.h"
#include "slkeycommands.h"
#include "vkgfx/vk_ui_texture_host.h" // slUIMarkExternalLayer

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <new>
#include <string>
#include <vector>

namespace
{
struct ResultRow
{
    std::string              kind, label, path, shortcut, pin;
    std::vector<slcmd::Part> parts;                                 // the label, the matched letters apart
    bool                     check = false, on = false, off = false; // a menu check, checked, not available now
    bool                     toggle = false;                         // a boolean setting: a switch (on), left / right change it
    bool                     canPin = false;                         // the Pin button and Shift+Enter
};

constexpr size_t kMaxResults = 12;
constexpr size_t kSearchRows = 3; // "Search Second Life", "Search my inventory", "Search settings" under the results
// The top bar's default pins (decision 1): commands, so they are pinned, unpinned and found like any.
constexpr char kMapId[] = "newui:map", kUploadId[] = "newui:upload";
// A pin on the top bar: its command, its name and its icon (an llimage decorator; "" none).
struct BarPin
{
    std::string id, label, icon;
    // As drawn (task 11): its element id ("pin-<its index in State::pins>", "pingap" the gap a dragged
    // pin would land in, at that pin's size), lifted while it is dragged, the gap (a dashed outline).
    std::string dom;
    bool        lifted = false, gap = false;
    bool operator==(const BarPin& o) const
    {
        return id == o.id && label == o.label && icon == o.icon && dom == o.dom && lifted == o.lifted && gap == o.gap;
    }
};
// The bar (ssnewuidocs.h): a floating bar this tall (the kit's $barH), this far from the window's
// edge; the bottom pin bar sits on it when the bar is at the bottom.
constexpr int kBarDp = sskit::kBarDp, kBarGapDp = 4;

class InputView;

struct State
{
    Rml::Context*         context     = nullptr;
    Rml::Context*         liveContext = nullptr;
    Rml::ElementDocument* bar         = nullptr;
    Rml::ElementDocument* palette = nullptr;
    Rml::DataModelHandle  barModel, paletteModel;
    InputView*            input = nullptr;
    LLHandle<LLView>      navBar;
    LLCommandIndex        index;
    // bar model
    std::string            location, hint, key;
    // #703 placement previews (board 33i): the card by the pointer while an Inventory drag is over the world
    bool        pcShown = false, pcBad = false, pcIcon = true;
    std::string pcName, pcLine, pcPic = "none", pcL = "0dp", pcT = "0dp";
    LLUUID      pcThumb;
    std::string pcSrc;     // the thumbnail's atlas source (leased while shown)
    F64         pcLease = 0.0;
    std::string pinSetting, menuTip;
    bool        menuOpen = false; // the Menu shows: its button is on (board 3)
    std::vector<std::string> pinIDs;
    std::vector<BarPin> pins;
    std::vector<BarPin> pinsView; // as drawn: the pins with a drag's lifted slot and gap (task 11)
    int                 dropLit = 0; // the pins' pill lit while a pin is dragged: 1 it can take it, 2 under the pointer
    SSNewUITools::TopDrop drop;     // the drag as last drawn
    std::vector<LLCommandIndex::Entry> pinEntries;
    // the bar's fit as last applied (ssbar::fit): the field, the place name, the pins' names, the status area
    ssbar::Fit applied;
    bool       fitApplied = false;
    float      placeTextApplied = 0.f;     // the place name's whole width when the fit was applied
    std::string textKey;                    // the texts the widths below were measured for
    float      textDensity = 0.f, placeTextDp = 0.f, namesDp = 0.f;
    Rml::ElementDocument*          cachedBarDoc = nullptr;
    Rml::ObserverPtr<Rml::Element> elLeft, elPlaceName, elCommand;
    bool                           topLayoutDirty = true;
    S32                            topLayoutRootW = 0;
    float                          topLayoutDensity = 0.f;
    std::vector<sswin::Clear>      lastClear;
    size_t pinIndexSize=0;
    bool   topNames = true;  // the top bar's names switch (the pin model's, SSNewUITools) as applied
    int    topStyle = -1;    // the top bar's style (sspin::Style) * 2 + at the bottom, as applied (-1: not yet)
    int    pinEdge  = 0;     // where the command surface pins (sspin::Edge: 0 the top bar; a bar's Add slot)
    U32                    theme = 0; // UIKitTheme the documents were loaded with
    // palette model
    bool                         open = false;
    std::string                  query, lastQuery = "\x01";
    std::string                  prompt = slcmd::addPrompt(0), enterWord = "open"; // a bar's pin mode: "Add to the bottom bar", "add"
    std::vector<ResultRow>       rows;
    std::vector<LLCommandIndex::Entry> entries; // what each row runs (copies: safe across rebuilds)
    int                          selected = 0;
    // state
    float density = 1.f;
    bool  glass = true, glassApplied = false, atBottom = false, placed = false, changed = true, liveChanged = true, inputSeen = false;
    bool  friendIcon = false; // Mark friends with an icon (SLFriendIcon) as the documents carry it (.fion)
    F64   nextRefresh = 0;
    S32   barTop = -1, barBottom = -1;
    S32   rootW = 0, rootH = 0; // the window as the card column last saw it (script dialogs follow a resize)
    U32   markedFrame = 0;
    size_t indexedSize = 0; // index size the open surface's results were computed from
    F64    nextRequery = 0;
    // #703 Before login the new interface shows nothing (the login screen is the login card's): the bar is held
    // back until STATE_STARTED, and the classic chrome (toolbars, nav bar) is taken over only in world, so it is
    // given back only if it was taken (a stop or the host's failure at login leaves it as login has it).
    bool  barHeld = false, chromeTaken = false;
};
State* gState = nullptr;
bool   sAbandoned = false; // the RmlUi host failed for the process (SSNewUI::abandon)
int    sKeepKeyboardDepth = 0;     // SSNewUIKeepKeyboard scopes alive
bool   sKeepKeyboardTaken = false; // a hidden classic control took the keyboard from the input view inside them

void markChanged()
{
    if (gState)
        gState->changed = true;
}

void markLiveChanged()
{
    if (gState)
    {
        if (gState->liveContext)
            gState->liveChanged = true;
        else
            gState->changed = true;
    }
}

// #703 In world: the new interface shows its parts from here (before, the login screen is the login card's).
bool inWorld() { return LLStartUp::getStartupState() >= STATE_STARTED; }

// #703 placement previews (board 33i): while an Inventory drag is over the world, the item's thumbnail (its
// kind's icon without one), its name and where it lands -- or classic's reason it cannot -- by the pointer,
// above and to its right; it never takes the pointer (pointer-events: none). SLPlacePreview decides.
constexpr float  kCardPicDp = 48.f, kCardWDp = 280.f, kCardHDp = 64.f;
constexpr double kCardLeaseSec = 0.5;   // the thumbnail's atlas lease touched (the atlas drops an unused one later)
void placeCard(State* s)
{
    auto put = [s](auto& var, const auto& value, const char* name)
    {
        if (var != value)
        {
            var = value;
            s->barModel.DirtyVariable(name);
            markChanged();
        }
    };
    const SLPlacePreview::Card c = SLPlacePreview::instance().card();
    if (!c.shown || c.thumb != s->pcThumb)
    {
        if (!s->pcSrc.empty())
            SSRmlUiAtlas::instance().forgetViewerImageSource(s->pcSrc);
        s->pcSrc.clear();
        s->pcThumb = c.shown ? c.thumb : LLUUID::null;
        s->pcLease = 0.0;
    }
    if (c.shown && !s->pcShown && s->bar)
        s->bar->PullToFront();   // above a window raised since (as the place chip's card)
    put(s->pcShown, c.shown, "pcShown");
    if (!c.shown || !s->context)
        return;
    const float ratio = s->context->GetDensityIndependentPixelRatio();
    const F64   now   = LLTimer::getTotalSeconds();
    if (c.thumb.notNull() && now >= s->pcLease)
    {
        s->pcLease = now + kCardLeaseSec;
        const F32 area = kCardPicDp * kCardPicDp * ratio * ratio;
        LLViewerTexture* tex = LLViewerTextureManager::getFetchedTexture(c.thumb, FTT_DEFAULT, true, LLGLTexture::BOOST_THUMBNAIL);
        std::string src = tex ? SSRmlUiAtlas::instance().viewerImageSource(tex, area) : std::string();
        if (src.empty() && !s->pcSrc.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(s->pcSrc, area))
            src = s->pcSrc;   // (the one shown stays while a sharper one loads)
        s->pcSrc = src;
    }
    put(s->pcPic, s->pcSrc.empty() ? std::string("llimage(NewUI_Object_Icon solid)") : "llphoto('" + s->pcSrc + "')", "pcPic");
    put(s->pcIcon, s->pcSrc.empty(), "pcIcon");
    put(s->pcName, c.name, "pcName");
    put(s->pcLine, c.line, "pcLine");
    put(s->pcBad, c.bad, "pcBad");
    if (ratio > 0.f && gViewerWindow)
    {
        const S32   rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        const float x     = gViewerWindow->getCurrentMouseX() * s->density / ratio;
        const float y     = (rootH - gViewerWindow->getCurrentMouseY()) * s->density / ratio;
        const float w     = float(s->context->GetDimensions().x) / ratio;
        const float left  = std::clamp(x + 18.f, 8.f, std::max(8.f, w - kCardWDp - 8.f));
        const float top   = std::max(8.f, y - kCardHDp - 18.f);
        put(s->pcL, std::to_string(int(left)) + "dp", "pcL");
        put(s->pcT, std::to_string(int(top)) + "dp", "pcT");
    }
}

void runRow(size_t i);
void pinRow(size_t i);
bool arrowRow(State* s, int direction);
void closePalette();

// The RmlUi layer's z slot: above the main view (world UI, chrome, floaters), below the menus,
// pop-ups and tooltips (the root view draws those after the main view).
// #703 task 20: the person card or one of its menus lies over a native window's classic map (People's
// Nearby): the classic overlays draw above the RmlUi layer, so they wait while it is covered.
bool personOverClassicMap()
{
    State* s = gState;
    if (!s || !s->context || !SSNewUIPerson::instance().isOpen())
        return false;
    for (int i = 0, n = s->context->GetNumDocuments(); i < n; ++i)
        if (Rml::ElementDocument* d = s->context->GetDocument(i); d && d->IsVisible())
            if (Rml::Element* map = d->GetElementById("nativeMap"); map && map->IsVisible(true))
            {
                // only a map its window draws (as drawClassicOverlays): not minimised, not folded to a tab
                const SSNewUIWindow* w = SSNewUIWindows::instance().windowOf(map);
                if (!w || !ssperson::mapDrawn(w->mMinimised, w->mSpot != sswin::Spot::None, w->mCollapsed, w->mBorrowed))
                    continue;
                if (SSNewUIPerson::instance().overlaps(map))
                    return true;
            }
    return false;
}

void markLayer(LLView* transformView = nullptr)
{
    State* s = gState;
    const U32 frame = LLFrameTimer::getFrameCount();
    if (!s || s->markedFrame == frame)
        return;
    s->markedFrame = frame;
    gGL.flush();
    slUIMarkExternalLayer();
    // Classic live content follows the native document, clipped by its RML aperture
    // and higher windows. No render target, readback, or second map implementation.
    if (gState && gPipeline.hasRenderDebugFeatureMask(LLPipeline::RENDER_DEBUG_FEATURE_UI)
        && !gState->open && !SSNewUIPlace::instance().isOpen() && SSNewUIMenus::instance().openPage() == SSNewUIMenus::Page::None
        && !personOverClassicMap() // #703 task 20: only while the person card or a menu covers a classic map
        && !(gMenuHolder && gMenuHolder->hasVisibleMenu()))
    {
        LLUI::pushMatrix();
        if (transformView)
        {
            const LLRect screen=transformView->calcScreenRect();
            LLUI::translate(-F32(screen.mLeft),-F32(screen.mBottom));
        }
        SSNewUIWindows::instance().drawClassicOverlays();
        LLUI::popMatrix();
    }
}
bool presentHook(LLView* v)
{
    // The layer goes in before the menu holder; while a classic modal dialog is up (a link's "open it?"),
    // before the popup holder that draws it, so the dialog is above every window and card, not hidden
    // under one while it holds the pointer and keys.
    if (gMenuHolder && v == gMenuHolder)
        markLayer(v);
    else if (LLModalDialog::anyShown() && v->getName() == "popup_holder")
        markLayer(v);
    return false; // the new interface never takes over an LLView
}

// Frontmost view: mouse events reach RmlUi first and are kept only over its elements; while the
// command surface is open it holds the keyboard focus (and a click outside closes it). The native
// windows (ssnewuiwindow.h): their frame's presses (move, resize, the more menu, close) go to the
// window framework, the rest to RmlUi; while one is dragged this view holds the mouse.

// Route pointer and button events to the live status context outside InputView so InputView's own RmlUi
// input goes through win() (SSNewUIWindowInput) as required by newui-windows.
void livePointerMove(Rml::Context* ctx, int x, int y, MASK mask)
{
    if (ctx)
        ctx->ProcessMouseMove(x, y, SSNewUIWindowInput::modifiers(mask));
}
void liveButton(Rml::Context* ctx, int button, bool down, MASK mask)
{
    if (!ctx)
        return;
    const int mods = SSNewUIWindowInput::modifiers(mask);
    if (down)
        ctx->ProcessMouseButtonDown(button, mods);
    else
        ctx->ProcessMouseButtonUp(button, mods);
}

class InputView final : public LLView, public SSNewUITextEntry
{
public:
    InputView(const LLView::Params& p) : LLView(p) {}

    S32           lastX = S32_MIN, lastY = S32_MIN;
    Rml::Element* lastHover = nullptr;
    Rml::Element* lastLiveHover = nullptr;
    bool ownsRightPress = false;
    bool livePressed = false;

    // The window framework's part of the input (ssnewuiwindowinput.h), against the shared context: every window call and
    // every RmlUi input event of this view goes through it, as a window in its own OS window will feed its own context.
    static SSNewUIWindowInput win() { return SSNewUIWindowInput(SSNewUIWindows::instance(), gState ? gState->context : nullptr); }

    bool mainModalBlocksLive() const
    {
        State* s = gState;
        if (!s)
            return true;
        return s->open || SSNewUIConfirm::instance().isBlocking() ||
               SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None ||
               SSNewUIPerson::instance().isOpen() || SSNewUIWorldMenu::instance().isOpen() ||
               SSNewUIPlace::instance().isOpen();
    }
    // The live context's element under the pointer: only a part of the status document itself. Over nothing,
    // RmlUi's hover is the context's root element (Context::GetElementAtPoint falls back to it, and the
    // context is the whole window), whose owner document is null: a bare "not its document" test took
    // every point of the window for the status bar, so every press went to the live context and the
    // main one (the login card, the windows, the bar) was parked off screen and never got a click.
    Rml::Element* liveHoverEl() const
    {
        State* s = gState;
        if (!s || !s->liveContext || !inWorld() || mainModalBlocksLive())
            return nullptr;
        Rml::Element*         h   = s->liveContext->GetHoverElement();
        Rml::ElementDocument* doc = h ? h->GetOwnerDocument() : nullptr;
        return (doc && h != doc && doc->IsVisible() && SSNewUIStatus::instance().ownsDocument(doc)) ? h : nullptr;
    }

    bool liveBlocked = false; // the live context's pointer parked (a modal surface of the main context open) as last routed
    bool liveRouted  = false; // the main context's pointer parked because the status bar has it, as last routed

    void moveTo(S32 x, S32 y, MASK mask)
    {
        State* s = gState;
        const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        const int px    = int(x * s->density);
        const int py    = int((rootH - y) * s->density);
        // LLViewerWindow sends a hover every frame even with a resting mouse: only a real move
        // reaches RmlUi, and only a change of the hovered element is a change to capture.
        // With the live context, a change of who has the pointer is routed again at rest too (a menu
        // opened by a status click, the status part under the pointer folded or hidden): else the main
        // context would stay parked off screen and the next press at rest would fall through to the world.
        const bool blocked = s->liveContext && mainModalBlocksLive();
        if (x != lastX || y != lastY || blocked != liveBlocked)
        {
            lastX       = x;
            lastY       = y;
            liveBlocked = blocked;
            if (s->liveContext)
            {
                livePointerMove(s->liveContext, blocked ? -10000 : px, blocked ? -10000 : py, mask);
                liveRouted = liveHoverEl() != nullptr;
                win().pointerMove(liveRouted ? -10000 : px, liveRouted ? -10000 : py, mask);
            }
            else
                win().pointerMove(px, py, mask);
        }
        else if (s->liveContext)
        {
            // (the live context's hover moved under a resting pointer by its own update)
            if (const bool routed = liveHoverEl() != nullptr; routed != liveRouted)
            {
                liveRouted = routed;
                win().pointerMove(routed ? -10000 : px, routed ? -10000 : py, mask);
            }
        }
        Rml::Element* hover = s->context->GetHoverElement();
        if (hover != lastHover)
        {
            lastHover = hover;
            markChanged(); // :hover styles
        }
        if (s->liveContext)
        {
            Rml::Element* lhover = s->liveContext->GetHoverElement();
            if (lhover != lastLiveHover)
            {
                lastLiveHover = lhover;
                markLiveChanged();
            }
        }
    }
    bool toRml(S32 x, S32 y, MASK mask)
    {
        State* s = gState;
        if (!s || !s->context || SSNewUI::abandoned()) // (the RmlUi host failed: nothing over it takes the pointer)
            return false;
        // An open classic menu (the menu bar's, a context menu) draws above the RmlUi layer: it
        // has the pointer, even over a window (and closes on a click outside, as always).
        if (gMenuHolder && gMenuHolder->hasVisibleMenu())
            return false;
        // So does a classic modal dialog (drawn above the layer while it is up, see presentHook).
        if (LLModalDialog::anyShown())
            return false;
        moveTo(x, y, mask);
        if (liveHoverEl())
            return true;
        Rml::Element* hover = s->context->GetHoverElement();
        if (!hover)
            return false;
        Rml::ElementDocument* doc = hover->GetOwnerDocument();
        // A window is its document (its body is the panel): anywhere over it counts.
        if (win().ownsDocument(doc))
            return true;
        return hover != doc && (doc == s->bar || doc == s->palette || SSNewUITools::instance().ownsDocument(doc) ||
                                SSNewUIStatus::instance().ownsDocument(doc) || SSNewUINotices::instance().ownsDocument(doc) ||
                                SSNewUIPerson::instance().ownsDocument(doc) || // (task 20: the person card)
                                SSNewUIWorldMenu::instance().ownsDocument(doc) || // (decision 14: the world menu)
                                SSNewUIStream::instance().ownsDocument(doc) || // (the stream's lines, grip and pill)
                                SSNewUIMiniMap::instance().ownsDocument(doc) || // (decision 38: the mini map)
                                SSNewUIConfirm::instance().ownsDocument(doc)); // (a confirmation and its catcher)
    }
    // #703 task 20: the person card or menu closes on a press anywhere but on it (the press goes on).
    void closePersonUnless(Rml::Element* hover)
    {
        if (LLModalDialog::anyShown())
            return; // a modal dialog's own buttons (a switch's question): the card stays
        SSNewUIPerson& person = SSNewUIPerson::instance();
        if (person.isOpen() && !(hover && person.ownsDocument(hover->GetOwnerDocument())))
        {
            person.close();
            markChanged();
        }
        SSNewUIWorldMenu& world = SSNewUIWorldMenu::instance(); // (decision 14: the world menu, the same way)
        if (world.isOpen() && !(hover && world.ownsDocument(hover->GetOwnerDocument())))
        {
            world.close();
            markChanged();
        }
    }
    // #703 task 20: a name of the new interface (an element carrying "person-id") under `hover`: the person.
    static LLUUID personUnder(Rml::Element* hover)
    {
        LLUUID id;
        for (Rml::Element* e = hover; e && e != e->GetOwnerDocument(); e = e->GetParentNode())
            if (const Rml::Variant* v = e->GetAttribute("person-id"))
                return id.set(v->Get<Rml::String>(), false) ? id : LLUUID::null;
        return id;
    }
    // Over the pin bar, its tab or its hint (they have no values to turn: the wheel stops there, rule
    // 7.13). Not over the Stand up pill in its document: presses on the pill never reach the world
    // (decision 5).
    bool overTools() const
    {
        Rml::Element* hover = gState && gState->context ? gState->context->GetHoverElement() : nullptr;
        return hover && SSNewUITools::instance().ownsDocument(hover->GetOwnerDocument()) && !SSNewUITools::instance().overStand();
    }
    // Over the Stand up / Stop flying pill (the pointer moved there first).
    bool overStand(S32 x, S32 y, MASK mask) { return toRml(x, y, mask) && SSNewUITools::instance().overStand(); }
    // Over one of the top bar's pills or the status area's (toRml first): its background and gaps
    // included; between the pills is the world (rule 7.13).
    bool overBar() const
    {
        if (liveHoverEl())
            return true;
        Rml::Element*         hover = gState && gState->context ? gState->context->GetHoverElement() : nullptr;
        Rml::ElementDocument* doc   = hover ? hover->GetOwnerDocument() : nullptr;
        return doc && hover != doc && (doc == gState->bar || SSNewUIStatus::instance().ownsDocument(doc) || SSNewUINotices::instance().ownsDocument(doc));
    }
    // What a press never takes the keyboard from a field typing in, nor activity from its window (rule
    // 9.1): a note, a card or the cards' list (ssnewuinotices.h).
    bool keepsKeyboard(const Rml::ElementDocument* doc, const Rml::Element* hover = nullptr) const
    {
        return doc && (SSNewUINotices::instance().ownsDocument(doc) || SSNewUIPerson::instance().ownsDocument(doc) || // (task 20: the card)
                       SSNewUIWorldMenu::instance().ownsDocument(doc) || // (decision 14: the world menu never takes it)
                       SSNewUIMiniMap::instance().ownsDocument(doc) || // (decision 38: nor the mini map)
                       // (the stream never takes the keyboard, but in its line: a press there is the line's)
                       (SSNewUIStream::instance().ownsDocument(doc) && !SSNewUIStream::instance().ownsLine(hover)) ||
                       SSNewUIConfirm::instance().ownsDocument(doc)); // (its keys come by handleWindowKey)
    }
    bool rightOnBar  = false; // a right press taken by the bar: its release too
    F64  personPressAt = -1e9;  // #703 task 20: when a press last landed on the person card
    bool swallowUp     = false; // #703 task 20: a double click's release after the card closed
    bool middleOnRml = false; // a middle press over the new interface: its release too
    // A view point (UI units from the bottom left) in dp from the window's top left.
    static bool toDp(S32 x, S32 y, float& xDp, float& yDp)
    {
        const float dp = gState && gState->context ? gState->context->GetDensityIndependentPixelRatio() : 0.f;
        if (dp <= 0.f)
            return false;
        const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        xDp = float(x) * gState->density / dp;
        yDp = float(rootH - y) * gState->density / dp;
        return true;
    }
    // The top bar's pin under `hover` (its id), or "".
    static std::string topPinUnder(Rml::Element* hover)
    {
        for (Rml::Element* e = hover; e && gState && e->GetOwnerDocument() == gState->bar && e != gState->bar; e = e->GetParentNode())
            if (e->GetId().rfind("pin-", 0) == 0)
            {
                const size_t i = size_t(std::atoi(e->GetId().c_str() + 4));
                return i < gState->pins.size() ? gState->pins[i].id : std::string();
            }
        return std::string();
    }
    U32 hoverFrame = 0; // the frame this view last had the pointer's hover (no classic view above it)

    // #703 The pointer taken again just before the interface draws (the owner, 2026-12-08: hover lagged): the
    // frame's hover pass ran at its start, and the world's CPU work (~20 ms) came between it and the draw. The
    // pointer where the OS has it now, if this view had the hover this frame and no other view holds the mouse:
    // the hover, a pin or panel being dragged (their moves are from where the drag began, so a later one only
    // moves them on), and a drag inside a document (a scroll bar, a slider: this view's capture).
    // The pointer where the OS has it now, in this view's units: past the viewer's edge too. The events' pointer stops
    // at the edge (SDL holds it inside a window it does not capture), so a panel dragged out reads it from here, or
    // it would flip between the edge (dock there) and past it (its own window) from one frame to the next.
    bool pointerNow(S32& x, S32& y) const
    {
        LLWindow*     w = getWindow();
        LLCoordWindow at;
        LLCoordGL     gl;
        if (!w || !gViewerWindow || !w->getCursorPositionNow(&at) || !w->convertCoords(at, &gl))
            return false;
        const LLVector2 scale = gViewerWindow->getDisplayScale();
        x = ll_round((F32)gl.mX / scale.mV[VX]);
        y = ll_round((F32)gl.mY / scale.mV[VY]);
        return true;
    }

    void lateHover()
    {
        LLMouseHandler* capture = gFocusMgr.getMouseCapture();
        if (hoverFrame != LLFrameTimer::getFrameCount() || !gState || (capture && capture != this))
            return;
        S32 x = 0, y = 0;
        if (!pointerNow(x, y))
            return;
        if (x == lastX && y == lastY)
            return;
        const MASK mask = gKeyboard ? gKeyboard->currentMask(true) : MASK_NONE;
        if (SSNewUITools::instance().pressing())
        {
            moveTo(x, y, mask);
            float xDp = 0.f, yDp = 0.f;
            if (toDp(x, y, xDp, yDp))
                SSNewUITools::instance().pointerMove(xDp, yDp);
            markChanged();
        }
        else if (win().dragging())
        {
            moveTo(x, y, mask);
            win().dragMove(x, y);
            markChanged();
        }
        else
            toRml(x, y, mask);
    }

    bool handleHover(S32 x, S32 y, MASK mask) override
    {
        if (SSNewUI::abandoned())
            return false; // (the RmlUi host failed: no RmlUi call, the pointer is the world's)
        hoverFrame = LLFrameTimer::getFrameCount();
        if (mAuto.on)
        {
            getWindow()->setCursor(UI_CURSOR_SIZENS); // (wheel-click scrolling: the pointer only sets its speed)
            return true;
        }
        if (LLFloaterVRKeyboard::shownUnder(*this, x, y) && !gFocusMgr.getMouseCapture())
            return false; // #1072 VR: the on-screen keyboard (drawn over this layer) has the pointer
        // A press on a pin or a pin bar (task 11): the pointer may drag it; this view has the mouse.
        if (gState && SSNewUITools::instance().pressing())
        {
            moveTo(x, y, mask);
            float xDp = 0.f, yDp = 0.f;
            if (toDp(x, y, xDp, yDp))
                SSNewUITools::instance().pointerMove(xDp, yDp);
            getWindow()->setCursor(UI_CURSOR_ARROW);
            markChanged();
            return true;
        }
        if (gState && win().dragging())
        {
            pointerNow(x, y); // (past the edge: a panel going out to its own window)
            moveTo(x, y, mask);
            win().dragMove(x, y);
            markChanged();
            return true;
        }
        const bool over = toRml(x, y, mask);
        if (over)
            getWindow()->setCursor(ssRmlUiCursorType()); // the cursor its RCSS asks for (I-beam over a field)
        return over || (gState && gState->open);
    }
    bool handleToolTip(S32 x,S32 y,MASK mask) override
    {
        if (SSNewUI::abandoned()) return false;
        if (gState && win().dragging()) return true; // a panel dragged: no tooltip, the world's neither (rule 7.13)
        if (!toRml(x,y,mask)) return false;
        win().toolTip(win().hover(), mask); // a window's own, else the nearest title
        return true; // no world tooltip through the pill, the bar, the status area or any surface (rule 7.13)
    }
    // The viewer's own context menu (SSNewUIMenus: the where-it-lives menu, the bar's) is not modal: a press outside it (on
    // its scrim) closes it, and the press goes on to what is under it -- another row picked or right clicked, the world, the bar.
    void passContextMenu(S32 x, S32 y, MASK mask)
    {
        SSNewUIMenus::instance().pressed();
        if (!gState || !SSNewUIMenus::instance().contextOpen() || !toRml(x, y, mask))
            return;
        Rml::Element* hover = gState->context->GetHoverElement();
        if (!hover || hover->GetId() != "mscrim")
            return;
        SSNewUIMenus::instance().closeByPress();
        gState->context->Update(); // the scrim hidden before the press looks under the pointer again
        markChanged();
    }
    bool press(S32 x, S32 y, MASK mask, bool doubleClick)
    {
        if (!gState || SSNewUI::abandoned()) // (the RmlUi host failed: its context is dead, presses are the world's)
            return false;
        if (stopAutoscroll())
            return swallowLeftUp = true; // (the click that stops wheel-click scrolling does nothing else)
        // #1072 VR: a key of the on-screen keyboard (typing into a field of ours, the place field, the
        // command surface): the keyboard's press, not a press elsewhere that closes them
        if (LLFloaterVRKeyboard::shownUnder(*this, x, y))
            return false;
        passContextMenu(x, y, mask);
        const bool overRml = toRml(x, y, mask);
        Rml::Element* personHover = overRml ? gState->context->GetHoverElement() : nullptr;
        closePersonUnless(personHover); // #703 task 20
        // a press outside the place field, its list and its menu closes it (final A-I1)
        if (SSNewUIPlace::instance().closeUnless(personHover))
            markChanged();
        if (personHover && SSNewUIPerson::instance().ownsDocument(personHover->GetOwnerDocument()))
            personPressAt = LLTimer::getTotalSeconds(); // (its double click's second press stays ours)
        if (overRml)
        {
            if (Rml::Element* lhover = liveHoverEl(); lhover && gState->liveContext)
            {
                win().deactivate();
                liveButton(gState->liveContext, 0, true, mask);
                livePressed = true;
                if (gFocusMgr.getKeyboardFocus() == this)
                    gFocusMgr.setKeyboardFocus(nullptr);
                markLiveChanged();
                return true;
            }
            Rml::Element* hover = gState->context->GetHoverElement();
            // A window's frame (title bar, grip, buttons) is the framework's; it raises and
            // activates the window either way.
            const bool keeps     = keepsKeyboard(hover ? hover->GetOwnerDocument() : nullptr, hover);
            const bool framework = win().framePress(hover, x, y, mask, doubleClick);
            if (!keeps && !win().windowOf(hover))
                win().deactivate();
            // The field typing in keeps the keyboard through a press on a note or a card; a dialog
            // card's text box by its dialog (its element may show another card by now: task 14b).
            Rml::Element*     typing    = keeps ? focusedField() : nullptr;
            const std::string typingKey = typing ? SSNewUINotices::instance().typingKey() : std::string();
            if (!framework)
                win().button(0, true, mask);
            if (typing && !focusedField())
            {
                if (!typingKey.empty())
                    typing = SSNewUINotices::instance().dialogField(typingKey);
                if (typing)
                {
                    typing->Focus();
                    // RmlUi raises a focused element's document: the field's window (Contacts' search)
                    // came up over the person menu or card just pressed, and the release landed on the
                    // window instead, so the row never got its click. What was pressed goes back on top.
                    if (Rml::ElementDocument* pressed = hover ? hover->GetOwnerDocument() : nullptr;
                        pressed && pressed != typing->GetOwnerDocument())
                        pressed->PullToFront();
                }
            }
            // A press on a pin, a pin bar's space or its grip, or a top bar pin may become a drag
            // (task 11): past 3 dp it moves the pin or the bar; the release comes back here.
            float xDp = 0.f, yDp = 0.f;
            const bool armed = !framework && !doubleClick && SSNewUITools::instance().active() && toDp(x, y, xDp, yDp) &&
                               SSNewUITools::instance().pressAt(xDp, yDp, topPinUnder(hover));
            // A text field of the new interface takes the keyboard (chat line, searches); a window's control, not a
            // field: keys go to the active window; the bar, the status area, the bell, the chat chip, a pin bar after a
            // field typed (final A-M5): no field types now and nothing of ours that takes keys is open, so the keyboard
            // goes back to the world (the input view holding it with no field blocks the world's keys)
            switch (sswininput::afterPress(fieldFocused(), win().windowOf(hover) != nullptr, gState->open,
                                           gFocusMgr.getKeyboardFocus() == this, SSNewUIPlace::instance().isOpen(),
                                           SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None))
            {
                case sswininput::PressKeyboard::Take:
                    gFocusMgr.setKeyboardFocus(this);
                    applyTextInput(); // (held already: another field, maybe a password, took the RmlUi focus)
                    // #1800: the press was on the field itself (not a note or card that kept the field
                    // typing), so the on-screen keyboard may show (a double click's first press asked)
                    if (Rml::Element* field = focusedField(); !doubleClick && field && field->Contains(hover) && getWindow())
                        getWindow()->requestScreenKeyboard();
                    break;
                case sswininput::PressKeyboard::ToWindow:
                case sswininput::PressKeyboard::ToWorld:
                    gFocusMgr.setKeyboardFocus(nullptr);
                    break;
                case sswininput::PressKeyboard::Keep:
                    break;
            }
            // A tool held down (push to talk) or a window dragged: the release comes back here
            // wherever it happens.
            // A dialog card's grip held (task 14b): the card follows the pointer anywhere until the release.
            // The stream's grip held: it follows the pointer until the release (ssnewuistream.h).
            if (SSNewUITools::instance().holding() || win().dragging() || armed || SSNewUINotices::instance().gripHeld() ||
                SSNewUIStream::instance().gripHeld())
                gFocusMgr.setMouseCapture(this);
            markChanged();
            return true;
        }
        win().deactivate(); // the world or a classic floater
        if (gState->open)
        {
            closePalette(); // a click outside the surface closes it and is not passed on
            return true;
        }
        return false;
    }
    bool handleMouseDown(S32 x, S32 y, MASK mask) override { return press(x, y, mask, false); }
    bool handleDoubleClick(S32 x, S32 y, MASK mask) override
    {
        // RmlUi makes the double click from two quick presses; the second comes here.
        // (task 17b: after a press that restored a panel from its tab or collapsed it by its grip, the
        // second press is taken: it neither presses the content now there nor reaches the world)
        if (SSNewUI::abandoned())
            return false;
        if (gState && win().takeDoubleClick())
        {
            markChanged();
            return true;
        }
        if (!gState)
            return false;
        if (!toRml(x, y, mask))
        {
            // #703 task 20: the first press acted on the person card (it closed): the second never reaches
            // the world (a double click there sits or walks), nor does its release.
            const F64 now = LLTimer::getTotalSeconds();
            if (now >= personPressAt && now - personPressAt < 0.5)
            {
                personPressAt = -1e9;
                swallowUp     = true;
                return true;
            }
            return false;
        }
        press(x, y, mask, true);
        if (!livePressed) // (a press on the status bar is the live context's: its release comes with the up)
            win().button(0, false, mask);
        return true;
    }
    bool handleMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (!gState || SSNewUI::abandoned())
            return false;
        if (std::exchange(swallowLeftUp, false))
            return true;
        if (win().dragging())
            pointerNow(x, y); // (let go past the edge: out there)
        const bool dragged = win().dragEnd(x, y);
        // A pin or a bar dragged (task 11) drops before RmlUi has the release, so that the click it
        // makes is not a click; a press on the bars keeps its release wherever it lands (rule 7.13).
        const bool pinPress = SSNewUITools::instance().pressing();
        float      xDp = 0.f, yDp = 0.f;
        if (pinPress && toDp(x, y, xDp, yDp) && SSNewUITools::instance().pointerUp(xDp, yDp))
            gState->nextRefresh = 0; // dropped: the top bar's pins now, not at the next refresh
        else if (pinPress)
            SSNewUITools::instance().cancelDrag();
        const bool over = toRml(x, y, mask);
        const bool wasLive = std::exchange(livePressed, false);
        if (wasLive && gState->liveContext)
        {
            liveButton(gState->liveContext, 0, false, mask);
            markLiveChanged();
        }
        else
        {
            win().button(0, false, mask);
            markChanged();
        }
        SSNewUITools::instance().releaseDone();
        const bool held = SSNewUITools::instance().holding();
        SSNewUITools::instance().releaseHeld(); // any release lets a held tool go
        if (hasMouseCapture())
            gFocusMgr.setMouseCapture(nullptr);
        const bool swallowed = std::exchange(swallowUp, false); // #703 task 20: a double click's on a closed card
        return over || held || dragged || pinPress || swallowed || wasLive;
    }
    // A right press while a panel is moved or resized (task 17a): cancelled, back where it was; the press
    // goes nowhere and its release neither, wherever the pointer is (the Stand up pill included).
    bool rightCancels()
    {
        rightOnBar = gState && win().cancelDrag();
        return rightOnBar;
    }
    // #703 task 20: the person card or menu: a right press on it stays on it; elsewhere it closes the
    // card and goes on (false). On a name carrying "person-id" (outside the windows, whose own lists open
    // it through RmlUi), the person menu at the pointer; anywhere else on a notification card it stays on
    // the card (rule 7.13). Never the world's menu through them.
    bool personRightPress(S32 x, S32 y, MASK mask)
    {
        if (!gState || SSNewUI::abandoned())
            return false;
        const bool    over  = toRml(x, y, mask);
        Rml::Element* hover = over ? gState->context->GetHoverElement() : nullptr;
        closePersonUnless(hover);
        if (hover && (SSNewUIPerson::instance().ownsDocument(hover->GetOwnerDocument()) ||
                      SSNewUIWorldMenu::instance().ownsDocument(hover->GetOwnerDocument()))) // (decision 14: the world menu's too)
        {
            rightOnBar = true;
            return true;
        }
        float xDp = 0.f, yDp = 0.f;
        if (const LLUUID who = hover && !win().windowOf(hover) ? personUnder(hover) : LLUUID::null; who.notNull() && toDp(x, y, xDp, yDp))
        {
            SSNewUIPerson::instance().openMenu(who, xDp, yDp); // (cannot open: the press still stays ours)
            rightOnBar = true;
            markChanged();
            return true;
        }
        if (hover && hover != hover->GetOwnerDocument() && SSNewUINotices::instance().ownsDocument(hover->GetOwnerDocument()))
        {
            rightOnBar = true;
            return true;
        }
        return false;
    }
    // A right press on the stream (ssnewuistream.h): its menus, or nothing; it stays on the stream.
    bool streamRightPress(S32 x, S32 y, MASK mask)
    {
        if (!gState || SSNewUI::abandoned() || !toRml(x, y, mask))
            return false;
        Rml::Element* hover = gState->context->GetHoverElement();
        float         xDp = 0.f, yDp = 0.f;
        if (!hover || !SSNewUIStream::instance().ownsDocument(hover->GetOwnerDocument()) || !toDp(x, y, xDp, yDp))
            return false;
        closePersonUnless(nullptr);
        SSNewUIStream::instance().rightPress(hover, xDp, yDp);
        rightOnBar = true; // its release too
        markChanged();
        return true;
    }
    // A right press on the mini map (ssnewuiminimap.h): its menus; it stays on the map.
    bool miniMapRightPress(S32 x, S32 y, MASK mask)
    {
        if (!gState || SSNewUI::abandoned() || !toRml(x, y, mask))
            return false;
        Rml::Element* hover = gState->context->GetHoverElement();
        float         xDp = 0.f, yDp = 0.f;
        if (!hover || !SSNewUIMiniMap::instance().ownsDocument(hover->GetOwnerDocument()) || !toDp(x, y, xDp, yDp))
            return false;
        closePersonUnless(nullptr);
        SSNewUIMiniMap::instance().rightPress(hover, xDp, yDp);
        rightOnBar = true; // its release too
        markChanged();
        return true;
    }
    // Right button: a window's context menus (RmlUi button 1); elsewhere it goes on.
    bool handleRightMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (SSNewUI::abandoned()) return false;
        if (stopAutoscroll())
            return swallowRightUp = true;
        if (rightCancels()) return true;
        if (gState && overStand(x, y, mask))
            return true; // no menu through the pill (nor the world's)
        // a pin or a bar pressed or dragged (task 11): the right press is swallowed, its release too;
        // no menu opens (the pin's, the bar's, the world's)
        if (gState && SSNewUITools::instance().pressing())
        {
            rightOnBar = true;
            return true;
        }
        // over the modal surface (its card, a modal question's catcher): no menu through it
        if (modalPress(1, true, x, y, mask)) { rightOnBar = rightOnModal = true; return true; }
        passContextMenu(x, y, mask);
        const bool onBar = gState && toRml(x, y, mask) && overBar(); // (its pills: below, after the person card's)
        if (miniMapRightPress(x, y, mask)) return true; // the mini map: a person's menu or the map's; never the world's
        if (streamRightPress(x, y, mask)) return true; // the stream: a person's or an object's menu, the grip's; never the world's
        if (personRightPress(x, y, mask)) return true; // #703 task 20: the person card, a name, a notification card
        if (gState && toRml(x, y, mask) && overTools() &&
            SSNewUITools::instance().rightPress(float(x) * gState->density,
                                                float(LLUI::getInstance()->getRootView()->getRect().getHeight() - y) * gState->density))
        {
            rightOnBar = true; // the pin bar's menu (or nothing on its tab): never the world's through it
            markChanged();
            return true;
        }
        if (onBar)
        {
            rightOnBar = true; // the bar's pills take it (rule 7.13): never the world's menu through them
            // on a top bar pin, its menu; on the left pill's own space, the bar's (board 1b)
            Rml::Element* hover = liveHoverEl() ? liveHoverEl() : gState->context->GetHoverElement();
            // a status icon's popover (decision 15, rule 7.8), or a press on or outside an open one
            if (SSNewUIStatus::rightPress(hover))
            {
                markChanged();
                markLiveChanged();
                return true;
            }
            // the place chip's menu (About this place first), a favourite's in the place list (task 22)
            if (float xDp = 0.f, yDp = 0.f; toDp(x, y, xDp, yDp) && SSNewUIPlace::instance().rightPress(hover, xDp, yDp))
            {
                markChanged();
                return true;
            }
            std::string   pin;
            bool          space = false;
            for (Rml::Element* e = hover; e && e != hover->GetOwnerDocument(); e = e->GetParentNode())
            {
                const std::string& id = e->GetId();
                if (id.rfind("pin-", 0) == 0)
                {
                    const size_t i = size_t(std::atoi(id.c_str() + 4));
                    if (i < gState->pins.size())
                        pin = gState->pins[i].id;
                    break;
                }
                if (id == "hamburger" || id == "place" || id == "command")
                    break; // their own (the Menu button, the place chip, the field)
                if (id == "left" || id == "pins" || id == "barwrap")
                {
                    space = true;
                    break;
                }
            }
            if ((!pin.empty() || space) && SSNewUITools::instance().active() && gState->density > 0.f)
            {
                const float dp = gState->context->GetDensityIndependentPixelRatio();
                const S32   rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
                if (dp > 0.f)
                    SSNewUITools::instance().topMenu(pin, int(float(x) * gState->density / dp), int(float(rootH - y) * gState->density / dp));
                markChanged();
            }
            return true;
        }
        if (Rml::Element* hover = gState && toRml(x, y, mask) ? gState->context->GetHoverElement() : nullptr;
            hover && hover != hover->GetOwnerDocument() && SSNewUIMenus::instance().openPage() == SSNewUIMenus::Page::Browse &&
            SSNewUIMenus::instance().ownsDocument(hover->GetOwnerDocument()))
        {
            // The open Menu takes it too (rule 7.13); outside it (its scrim) it closes the Menu, as a
            // left click there does, and the world's menu does not open through it. (A context menu
            // keeps the windows' handling below: a right click elsewhere opens the next one.)
            if (hover->GetId() == "mscrim")
                SSNewUIMenus::instance().close();
            rightOnBar = true;
            markChanged();
            return true;
        }
        if (!gState || !toRml(x, y, mask) || !win().windowOf(win().hover()))
        {
            if (gState)
                win().closeActiveMenu(); // (a right press off the window closes its menu)
            return false;
        }
        win().focus(win().hover()); // raise / activate only: never a move or a drag
        ownsRightPress = true;
        gFocusMgr.setMouseCapture(this); // the popup can replace the hovered window before button-up
        win().button(1, true, mask);
        if (SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None) gFocusMgr.setKeyboardFocus(this);
        markChanged();
        return true;
    }
    bool handleRightMouseUp(S32 x, S32 y, MASK mask) override
    {
        if (std::exchange(swallowRightUp, false))
            return true;
        if (SSNewUI::abandoned())
        {
            rightOnBar = ownsRightPress = false;
            return false;
        }
        if (rightOnBar)
        {
            rightOnBar = false;
            if (std::exchange(rightOnModal, false))
                SSNewUIConfirm::instance().pointer(1, false, mask); // (its press was the modal card's)
            return true;
        }
        const bool owned = ownsRightPress;
        ownsRightPress = false;
        if (!owned && gState && overStand(x, y, mask))
            return true;
        const bool over = gState && toRml(x, y, mask) && win().windowOf(win().hover());
        if (!owned && !over) return false;
        if (gState) win().button(1, false, mask);
        if (hasMouseCapture() && !win().dragging() && !SSNewUITools::instance().holding())
            gFocusMgr.setMouseCapture(nullptr);
        markChanged();
        return true; // never leak a menu-opening press's release to the world
    }
    // The middle button: over a window's list or scrolling pane it starts wheel-click scrolling (ssnewuiautoscroll.h);
    // over the rest of the new interface (the bar, the status area, the pill) no press reaches the world, where it
    // would toggle voice (rule 7.13); its release with it.
    bool handleMiddleMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (stopAutoscroll())
            return middleOnRml = true; // (a second wheel click stops it)
        // (while a panel is dragged the press is the drag's wherever the pointer is: never Speak)
        if (gState && !SSNewUI::abandoned() && modalPress(2, true, x, y, mask))
            return middleOnRml = middleOnModal = true;
        middleOnRml = gState && !SSNewUI::abandoned() && (win().dragging() || toRml(x, y, mask));
        if (middleOnRml && !win().dragging())
            startAutoscroll(x, y);
        return middleOnRml;
    }
    // A release goes where its press went, wherever it lands: a press the world took (Speak on)
    // must reach the world's release (Speak off) even over the bar or the pill.
    bool handleMiddleMouseUp(S32, S32, MASK mask) override
    {
        if (mAuto.on && ssauto::heldRelease(mAuto.moved))
            stopAutoscroll(); // (held and dragged: the release ends it)
        const bool taken = middleOnRml;
        middleOnRml      = false;
        if (std::exchange(middleOnModal, false))
            SSNewUIConfirm::instance().pointer(2, false, mask);
        return taken;
    }
    // A right or middle press over the modal surface (its card, or the catcher of a modal question): it stays
    // there, never the world's menu or Speak; on the catcher it is the dialog's (Set key binding records it).
    bool modalPress(int button, bool down, S32 x, S32 y, MASK mask)
    {
        if (!gState || !SSNewUIConfirm::instance().isOpen() || !toRml(x, y, mask))
            return false;
        Rml::Element* hover = gState->context->GetHoverElement();
        if (!hover || !SSNewUIConfirm::instance().ownsDocument(hover->GetOwnerDocument()))
            return false;
        if (hover->GetId() == "catch")
            SSNewUIConfirm::instance().pointer(button, down, mask);
        return true;
    }
    // ---- wheel-click scrolling (ssnewuiautoscroll.h) ----
    // A list marked autoscroll (its own rows) gets wheel steps at the pressed element; else the scrolling pane under it
    // moves by pixels. Nothing scrolls there (no such list or pane): it does not start.
    void startAutoscroll(S32 x, S32 y)
    {
        Rml::Element* hover = gState && gState->context ? gState->context->GetHoverElement() : nullptr;
        if (!hover || !win().windowOf(hover) || hover->GetTagName() == "input" || hover->GetTagName() == "textarea")
            return;
        bool list = false;
        for (Rml::Element* e = hover; e && !list; e = e->GetParentNode())
            list = e->HasAttribute("autoscroll");
        Rml::Element* target = hover;
        if (!list)
        {
            target = hover->GetClosestScrollableContainer();
            if (!target || target->GetScrollHeight() <= target->GetClientHeight() + 1.f)
                return;
        }
        mAuto        = {};
        mAuto.on     = true;
        mAuto.list   = list;
        mAuto.target = target->GetObserverPtr();
        mAuto.x      = x;
        mAuto.y      = y;
        mAuto.last   = LLTimer::getTotalSeconds();
        getWindow()->setCursor(UI_CURSOR_SIZENS);
        markChanged();
    }
    bool stopAutoscroll()
    {
        if (!mAuto.on)
            return false;
        mAuto = {};
        getWindow()->setCursor(UI_CURSOR_ARROW);
        markChanged();
        return true;
    }
public:
    bool autoscrolling() const { return mAuto.on; }
    bool escAutoscroll() { return stopAutoscroll(); }
    // Each frame while on: the pointer's distance from where the wheel was pressed scrolls the list or pane.
    void autoscrollTick()
    {
        if (!mAuto.on)
            return;
        Rml::Element* target = mAuto.target.get();
        if (!target || !gState || !target->IsVisible(true))
        {
            stopAutoscroll();
            return;
        }
        S32 x = 0, y = 0;
        LLUI::getInstance()->getMousePositionScreen(&x, &y);
        const float offset = float(mAuto.y - y); // UI units, + below the anchor (UI y is up)
        mAuto.moved        = std::max({ mAuto.moved, std::fabs(offset), std::fabs(float(x - mAuto.x)) });
        const F64   now    = LLTimer::getTotalSeconds();
        const float dt     = float(std::clamp(now - mAuto.last, 0.0, 0.1));
        mAuto.last         = now;
        const float units  = ssauto::speed(offset) * dt;
        if (mAuto.list)
        {
            int steps = ssauto::take(mAuto.acc, ssauto::listSteps(units));
            for (; steps != 0; steps += steps > 0 ? -1 : 1)
            {
                Rml::Dictionary p;
                p["wheel_delta_x"] = 0.f;
                p["wheel_delta_y"] = steps > 0 ? 1.f : -1.f;
                target->DispatchEvent(Rml::EventId::Mousescroll, p);
                if (!mAuto.target.get())
                    return; // (the step closed or rebuilt it)
            }
        }
        else if (units != 0.f)
            target->SetScrollTop(target->GetScrollTop() + units * gState->density);
        getWindow()->setCursor(UI_CURSOR_SIZENS);
        markChanged();
    }
private:
    struct Autoscroll
    {
        bool                           on = false, list = false;
        Rml::ObserverPtr<Rml::Element> target;
        S32                            x = 0, y = 0;   // where the wheel was pressed (UI units)
        float                          moved = 0.f;    // the farthest the pointer went from there
        float                          acc = 0.f;      // a list's part of a wheel step
        F64                            last = 0.0;
    } mAuto;
    bool swallowLeftUp = false, swallowRightUp = false; // the click that stopped it: its release too
public:
    bool rightOnModal  = false; // a right press taken by the modal surface: its release too
    bool middleOnModal = false; // the same for the middle button
    // An item dragged with the classic drag tool (from a native inventory window, or a classic
    // one) over the new interface: only the hovered window may take it. A refusal
    // must never fall through and rez the item in the world behind that window.
    bool handleDragAndDrop(S32 x, S32 y, MASK mask, bool drop, EDragAndDropType cargo_type, void* cargo_data, EAcceptance* accept,
                           std::string& tooltip_msg) override
    {
        if (!gState || SSNewUI::abandoned() || !toRml(x, y, mask))
            return false;
        *accept = ACCEPT_NO;
        win().inventoryDrop(win().hover(), mask, drop, cargo_type, cargo_data, accept, tooltip_msg);
        return true;
    }
    void onMouseCaptureLost() override
    {
        if (SSNewUI::abandoned())
        {
            LLView::onMouseCaptureLost(); // (the RmlUi host failed: nothing of ours to let go through it)
            return;
        }
        SSNewUITools::instance().cancelDrag(); // a pin or a bar dragged: nothing moves (task 11)
        SSNewUINotices::instance().endDrag();  // a dialog card's grip: it stays where it is (task 14b)
        SSNewUIStream::instance().endDrag();   // the stream's grip: it stays where it was
        SSNewUITools::instance().releaseHeld();
        // a panel moved or resized: back where it was (task 17a); an item dragged out: the drag tool
        // took the mouse
        win().captureLost(lastX, lastY);
        LLView::onMouseCaptureLost();
    }
    bool handleScrollWheel(S32 x, S32 y, S32 clicks) override
    {
        if (SSNewUI::abandoned())
            return false;
        if (gState && win().dragging())
            return true; // a panel dragged: the wheel neither scrolls nor zooms
        if (!gState || !toRml(x, y, 0))
            return false;
        if (overTools())
            return true; // the pin bar keeps the wheel (rule 7.13): no zoom through it
        win().wheel(float(clicks));
        markChanged();
        return true;
    }
    // A text field of the bar, palette or a window has the RmlUi focus: an input, a textarea, or an element marked
    // data-field (the script and notecard editor, ssnewuicodeview.h: its window's onFieldKey takes its keys, its
    // textinput event the typed letters).
    Rml::Element* focusedField() const
    {
        if (!gState || !gState->context)
            return nullptr;
        Rml::Element* focus = gState->context->GetFocusElement();
        if (!focus || (focus->GetTagName() != "input" && focus->GetTagName() != "textarea" && !focus->HasAttribute("data-field")))
            return nullptr;
        return focus;
    }
    bool fieldFocused() const { return focusedField() != nullptr; }
    // A window's text field has the RmlUi focus.
    Rml::Element* windowField() const
    {
        Rml::Element* f = focusedField();
        return f && (win().windowOf(f) || (gState && f->GetOwnerDocument() == gState->bar) ||
                     SSNewUIStream::instance().ownsLine(f) || // (the stream's line, Enter's with the Chat panel closed)
                     SSNewUINotices::instance().ownsDocument(f->GetOwnerDocument()) || // (a dialog card's text box)
                     SSNewUIConfirm::instance().ownsDocument(f->GetOwnerDocument())) // (a modal question's field)
                   ? f
                   : nullptr;
    }
    // #1072 the field typed text goes to (handleUnicodeCharHere): the VR keyboard and dictation's target.
    Rml::Element* typedField() const
    {
        if (SSNewUI::abandoned() || !gState || gFocusMgr.getKeyboardFocus() != this ||
            SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None)
            return nullptr;
        Rml::Element* f = focusedField();
        return f && (gState->open || windowField()) ? f : nullptr;
    }
    bool textEntryFocused() const override { return typedField() != nullptr; }
    std::string textEntryValue() const override { return ssnewuitext::fieldValue(typedField()); }
    LLRect textEntryScreenRect() const override
    {
        return gState ? ssnewuitext::fieldScreenRect(typedField(), gState->density) : LLRect();
    }
    void textEntryClear() override
    {
        if (ssnewuitext::clearField(typedField()))
            markChanged();
    }
    bool handleKeyHere(KEY key, MASK mask) override
    {
        if (SSNewUI::abandoned())
            return false; // (the RmlUi host failed: keys are the world's)
        if (SSNewUIMenus::instance().handleKey(key,mask)) { markChanged(); return true; }
        if (SSNewUIStatus::handleKey(key, mask)) { markChanged(); return true; } // #703 decision 15: a status popover
        State* s = gState;
        if (s && SSNewUIPlace::instance().isOpen() && !windowField() && SSNewUIPlace::instance().key(key, mask)) { markChanged(); return true; }
        // #703 Edit (decision 29): Ctrl+Alt+, / Ctrl+Alt+. step through the links only, Shift adding to the selection, while
        // the Edit window is open and nothing types (Ctrl+, / Ctrl+. are the Build menu's, StepMode::Classic, the same path).
        if (SLBuildMode::nativeOpen() && !windowField())
        {
            SLKeyCommands& keys = SLKeyCommands::instance();
            const bool next     = keys.matches("edit_next_link", key, mask);
            const bool previous = keys.matches("edit_previous_link", key, mask);
            const bool addNext  = keys.matches("edit_include_next_link", key, mask);
            const bool addPrev  = keys.matches("edit_include_previous_link", key, mask);
            if (next || previous || addNext || addPrev)
            {
                SLObjectEdit::stepSelection(slbuild::StepMode::LinkOnly,
                                            (next || addNext) ? slbuild::StepDir::Next : slbuild::StepDir::Previous, addNext || addPrev);
                markChanged();
                return true;
            }
        }
        if (s && !s->open)
            if (Rml::Element* field = windowField())
                return fieldKey(field, key, mask);
        if (!s || !s->open)
            return false;
        switch (key)
        {
            case KEY_ESCAPE:
                closePalette();
                return true;
            case KEY_UP:
                if (!s->rows.empty())
                    s->selected = (s->selected + int(s->rows.size()) - 1) % int(s->rows.size());
                s->paletteModel.DirtyVariable("selected");
                markChanged();
                return true;
            case KEY_DOWN:
                if (!s->rows.empty())
                    s->selected = (s->selected + 1) % int(s->rows.size());
                s->paletteModel.DirtyVariable("selected");
                markChanged();
                return true;
            case KEY_RETURN:
                if (mask & MASK_SHIFT)
                    pinRow(size_t(s->selected)); // board 4: Shift Enter pins to the top bar
                else
                    runRow(size_t(s->selected));
                return true;
            case KEY_LEFT:
            case KEY_RIGHT:
                // A switch row takes them (board 4: change a setting); else the query field's caret.
                if (!(mask & (MASK_CONTROL | MASK_ALT)) && arrowRow(s, key == KEY_LEFT ? -1 : +1))
                    return true;
                break;
            default:
                break;
        }
        forwardKey(key, mask);
        markChanged();
        return true; // the surface is modal: keys do not reach the world
    }
    // A key while a window's text field types: the window's own first (Enter sends, Tab
    // completes, Up brings back a line ...), then the field's editing keys. Every key is the
    // field's while it has the keyboard, as in a classic field.
    bool fieldKey(Rml::Element* field, KEY key, MASK mask)
    {
        if (gState && field && field->GetId() == "address")
        {
            // the place field (task 22): Up / Down / Enter / Esc / Tab are its; editing keys the field's
            if (SSNewUIPlace::instance().key(key, mask)) { markChanged(); return true; }
            if (key == KEY_TAB) { win().keyDown(Rml::Input::KI_TAB, mask); markChanged(); return true; }
            forwardKey(key, mask); markChanged(); return true;
        }
        if (SSNewUIStream::instance().ownsLine(field))
        {
            // the stream's line: Enter sends, Esc closes, Tab / Shift+Tab walk the conversations; the rest edit
            if (!SSNewUIStream::instance().lineKey(key, mask))
                forwardKey(key, mask);
            markChanged();
            return true;
        }
        if (win().windowFieldKey(key, mask, field))
        {
            markChanged();
            return true;
        }
        // A dialog card's text box (task 14b, multi-line as the classic one): Enter submits it and gives
        // the keyboard back, as Esc does without submitting; Shift+Enter starts a new line; Tab stays in
        // it (nothing else on a card takes the keyboard).
        if (SSNewUINotices::instance().ownsDocument(field->GetOwnerDocument()) && (key == KEY_RETURN || key == KEY_TAB))
        {
            if (key == KEY_RETURN && mask == MASK_SHIFT)
                win().text('\n');
            else if (key == KEY_RETURN && !(mask & (MASK_SHIFT | MASK_CONTROL | MASK_ALT)))
            {
                ssnewui::leaveField(field);
                gFocusMgr.setKeyboardFocus(nullptr);
                SSNewUINotices::instance().submitField(field);
            }
            markChanged();
            return true;
        }
        switch (sswininput::fieldKey(key == KEY_ESCAPE, key == KEY_RETURN, key == KEY_TAB, (mask & (MASK_CONTROL | MASK_ALT)) != 0))
        {
            case sswininput::FieldKey::Leave:
            {
                // done typing: the field and its window let go together (rule 2.7), so the next Esc is the
                // world's, as Esc in the classic chat bar leaves it and the next one resets the camera
                const bool inWindow = win().windowOf(field) != nullptr;
                ssnewui::leaveField(field);
                gFocusMgr.setKeyboardFocus(nullptr);
                if (inWindow)
                    win().deactivate();
                break;
            }
            case sswininput::FieldKey::Return:
                win().fieldReturn(field, mask);
                break;
            case sswininput::FieldKey::Tab:
                win().keyDown(Rml::Input::KI_TAB, mask); // (not the Chat panel's line: its window took Tab / Shift+Tab, its conversations)
                break;
            case sswininput::FieldKey::Forward:
                forwardKey(key, mask);
                break;
        }
        markChanged();
        return true;
    }
    // The standard editing keys of a typing field (Select all, Copy, Cut, Paste, Undo, Redo), before the menus' Edit
    // accelerators take them: Ctrl+A in a script selected the world's objects. The field types, so they are its, as a
    // classic text box's are. (Alt chords stay out: AltGr types characters.)
    bool fieldEditKey(KEY key, MASK mask)
    {
        // Ctrl alone; with Shift only Ctrl+Shift+Z (redo): Ctrl+Shift+A and the other Shift chords stay the viewer's
        // (Ctrl+Shift+A toggles People, also from People's own search field)
        if (mask != MASK_CONTROL && !(mask == (MASK_CONTROL | MASK_SHIFT) && key == 'Z'))
            return false;
        switch (key)
        {
            case 'A': case 'C': case 'X': case 'V': case 'Z': case 'Y': break;
            default: return false;
        }
        Rml::Element* field = windowField();
        return field && fieldKey(field, key, mask);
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
            case KEY_UP: ki = Rml::Input::KI_UP; break;     // (a number field steps: the Edit window's fields)
            case KEY_DOWN: ki = Rml::Input::KI_DOWN; break; // (a text box: the line above / below)
            case KEY_HOME: ki = Rml::Input::KI_HOME; break;
            case KEY_END: ki = Rml::Input::KI_END; break;
            default: break;
        }
        // The standard editing keys: select all, copy, cut, paste (the viewer's clipboard, ssrmluihost.cpp).
        static const std::pair<KEY, Rml::Input::KeyIdentifier> kEditKeys[] = {
            { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'X', Rml::Input::KI_X }, { 'V', Rml::Input::KI_V } };
        for (const auto& [letter, id] : kEditKeys)
            if (ki == Rml::Input::KI_UNKNOWN && (mask & MASK_CONTROL) && key == letter)
                ki = id;
        if (ki != Rml::Input::KI_UNKNOWN)
            win().keyDown(ki, mask);
    }
    bool handleUnicodeCharHere(llwchar uni_char) override
    {
        if (SSNewUI::abandoned())
            return false;
        if (SSNewUIMenus::instance().openPage() != SSNewUIMenus::Page::None)
        {
            const bool handled = SSNewUIMenus::instance().handleText(uni_char);
            if (handled)
                markChanged();
            return handled;
        }
        State* s = gState;
        if (!s || (!s->open && !windowField()) || uni_char < 0x20)
            return false;
        // typing into a window's field closes that window's menu (as the viewer's own menu closed on a key it did not
        // use; final review I2)
        if (Rml::Element* field = windowField())
            win().typing(field);
        win().text(static_cast<Rml::Character>(uni_char));
        markChanged();
        return true;
    }
    // While it holds the keyboard (a field is typed in), the window's text input is on, as for a
    // classic field: AltGr, dead keys and input methods type their characters (without it the
    // window passes the bare key: AltGr+2 typed "2").
    // A password field (a modal question's <input type="password">) is a password text input: its
    // characters arrive the same way, but no input method composes, learns or suggests in it.
    void applyTextInput()
    {
        if (gFocusMgr.getKeyboardFocus() != this || !getWindow())
            return;
        Rml::Element* f = SSNewUI::abandoned() ? nullptr : focusedField(); // (the RmlUi host failed: no RmlUi call)
        const bool password = f && f->GetTagName() == "input" && f->GetAttribute<Rml::String>("type", "") == "password";
        getWindow()->setTextInputMode(nullptr, password ? LLWindow::ETextInputMode::Password : LLWindow::ETextInputMode::Text);
    }
    void onFocusReceived() override
    {
        applyTextInput();
        markChanged();
        LLView::onFocusReceived();
    }
    void onFocusLost() override
    {
        getWindow()->allowLanguageTextInput(nullptr, false);
        if (SSNewUI::abandoned())
        {
            LLView::onFocusLost(); // (the RmlUi host failed: no RmlUi call)
            return;
        }
        // Out-of-sight classic work took it (SSNewUIKeepKeyboard): the field stays focused, the keyboard comes back
        // when that work ends.
        if (SSNewUIKeepKeyboard::deferBlur())
        {
            LLView::onFocusLost();
            return;
        }
        if (Rml::Element* field = windowField())
        {
            ssnewui::leaveField(field);
            markChanged();
        }
        if (gState && gState->open)
            closePalette();
        LLView::onFocusLost();
    }
    void draw() override {} // nothing of its own: RmlUi draws the documents
};

std::string themed(const char* rml, const SSNewUIKit::Tokens& tokens)
{
    // Every document carries the kit stylesheet; its own <style> is layout only and may use
    // $tokens too.
    return SSNewUIKit::themed(rml, tokens);
}

// The kit's theme (UIKitTheme: 0 dark, 1 light), with the blur's token: .glass decides whether it runs.
SSNewUIKit::Tokens currentTokens(U32& theme)
{
    theme = gSavedSettings.getU32("UIKitTheme") == 1 ? 1u : 0u;
    return SSNewUIKit::tokens(theme == 1 ? SSNewUIKit::Theme::Light : SSNewUIKit::Theme::Dark, true);
}

// The new interface's own documents (the windows set .glass on theirs, ssnewuiwindow.cpp); camera
// mode and Video Studio share the context and handle their own.
bool newUIDocument(const Rml::ElementDocument* doc)
{
    static const char* const kNames[] = { "newui-bar.rml", "newui-palette.rml", "newui-tools.rml", "newui-status.rml", "newui-smenu.rml", "newui-notices.rml",
                                          "newui-person.rml" /* task 20 */,
                                          "newui-stream.rml" };
    for (const char* name : kNames)
        if (doc && doc->GetSourceURL() == name)
            return true;
    return false;
}

// A document of the new interface, themed, carrying .glass (the kit's blur) while the target runs it,
// and .fion (the kit shows the friend icon, .fi) while Mark friends with an icon is on.
SSNewUITools::DocumentLoader loaderFor(Rml::Context* context, const SSNewUIKit::Tokens& tokens)
{
    return [tokens, context](const char* rml, const char* name)
    {
        Rml::ElementDocument* doc = context->LoadDocumentFromMemory(themed(rml, tokens), name);
        if (doc && gState)
        {
            doc->SetClass("glass", gState->glassApplied);
            doc->SetClass("fion", gState->friendIcon);
        }
        return doc;
    };
}

// A boolean setting by name (the account's or the viewer's), or null.
LLControlVariable* boolSetting(const std::string& name)
{
    if (name.empty())
        return nullptr;
    LLControlVariable* control = gSavedSettings.getControl(name);
    if (!control)
        control = gSavedPerAccountSettings.getControl(name);
    return control && control->isType(TYPE_BOOLEAN) ? control : nullptr;
}

bool isSearchEntry(const LLCommandIndex::Entry& e)
{
    return e.kind == LLCommandIndex::Kind::Settings || e.id.rfind("search:", 0) == 0;
}

slcmd::Kind surfaceKind(const LLCommandIndex::Entry& e)
{
    if (isSearchEntry(e))
        return slcmd::Kind::Search;
    switch (e.kind)
    {
        case LLCommandIndex::Kind::Menu:     return slcmd::Kind::Menu;
        case LLCommandIndex::Kind::Window:   return slcmd::Kind::Window;
        case LLCommandIndex::Kind::Section:  return slcmd::Kind::Panel;
        case LLCommandIndex::Kind::Setting:  return slcmd::Kind::Setting;
        case LLCommandIndex::Kind::Landmark: return slcmd::Kind::Landmark;
        case LLCommandIndex::Kind::Command:
        case LLCommandIndex::Kind::Settings: break;
    }
    return slcmd::Kind::Command;
}

// The setting a row switches, when the arrow keys can change it (a check box bound to a boolean).
LLControlVariable* rowSwitch(const LLCommandIndex::Entry& e)
{
    return e.kind == LLCommandIndex::Kind::Setting && e.checkable && e.id.rfind("setting:", 0) == 0 ? boolSetting(e.setting) : nullptr;
}

void requery(State* s)
{
    s->lastQuery = s->query;
    std::vector<const LLCommandIndex::Entry*> found;
    const bool searching = !s->query.empty();
    s->index.query(s->query, kMaxResults - (searching ? kSearchRows : 0), found);
    s->rows.clear();
    s->entries.clear();
    const std::vector<std::string> pins = ssnewui::menuPinIDs(gSavedSettings.getString("UINewTopPins"));
    auto pinnedAnywhere = [&pins](const std::string& id)
    { return std::find(pins.begin(), pins.end(), id) != pins.end() || !SSNewUITools::instance().pinnedAs(id).empty(); }; // (one pin per thing)
    auto add = [s, &pinnedAnywhere](const LLCommandIndex::Entry& e)
    {
        const slcmd::Kind kind  = surfaceKind(e);
        const char*       name  = !e.tag.empty()                     ? e.tag.c_str()
                                  : kind == slcmd::Kind::Menu        ? "Menu"
                                  : kind == slcmd::Kind::Command     ? "Interface"
                                  : kind == slcmd::Kind::Window      ? "Window"
                                  : kind == slcmd::Kind::Panel       ? "Panel"
                                  : kind == slcmd::Kind::Setting     ? "Setting"
                                  : kind == slcmd::Kind::Landmark    ? "Landmark"
                                                                     : "Search";
        ResultRow row;
        row.kind     = name;
        row.label    = e.label;
        if (kind == slcmd::Kind::Search)
            row.parts.push_back({ e.label, false });   // (not a ?: temporary: GCC 16 -Wdangling-pointer)
        else
            row.parts = slcmd::highlight(e.label, s->query);
        row.path     = slcmd::browsePath(kind, e.path, kind == slcmd::Kind::Window ? s->index.menuPathOf(e) : std::string());
        if (kind == slcmd::Kind::Panel || kind == slcmd::Kind::Setting) // where it opens: the native Settings' path
        {
            const sssearch::Target t = sssearch::resolve(kind == slcmd::Kind::Panel ? sssearch::What::Section : sssearch::What::Setting,
                                                         e.target, e.chain, e.control, e.setting, SSNewUIWindows::instance().routeState(), e.label);
            if (!t.path.empty())
                row.path = std::string("Menu") + slcmd::kSep + t.path;
        }
        row.shortcut = e.shortcut;
        row.off      = !e.enabled;
        row.canPin   = slcmd::canPin(kind);
        if (row.canPin)
            row.pin = pinnedAnywhere(e.id) ? (s->pinEdge != 0 ? "Pinned" : "Unpin") : "Pin";
        if (s->pinEdge != 0 && slcmd::choose(true, row.canPin, pinnedAnywhere(e.id)) == slcmd::Choose::Nothing)
            row.off = true; // a bar's pin mode: what choosing would not add reads greyed
        if (LLControlVariable* control = rowSwitch(e))
        {
            row.toggle = true;
            row.on     = control->getValue().asBoolean();
        }
        else
        {
            row.check = e.checkable && e.kind != LLCommandIndex::Kind::Setting;
            row.on    = e.checked;
        }
        s->rows.push_back(std::move(row));
        s->entries.push_back(e);
    };
    for (const auto* e : found)
        add(*e);
    if (searching)
    {
        // The last rows (board 4): the world's search, the inventory's, the settings'.
        const std::string quoted = "\xe2\x80\x9c" + s->query + "\xe2\x80\x9d";
        const std::string text   = s->query;
        LLCommandIndex::Entry web;
        web.kind   = LLCommandIndex::Kind::Command;
        web.id     = "search:web";
        web.label  = "Search Second Life for " + quoted;
        web.action = [text] { LLFloaterReg::showInstance("search", LLSD().with(0, std::string()).with(1, text)); };
        add(web);
        LLCommandIndex::Entry inventory;
        inventory.kind   = LLCommandIndex::Kind::Command;
        inventory.id     = "search:inventory";
        inventory.label  = "Search my inventory for " + quoted;
        inventory.action = [text]
        {
            // Inventory is classic by default (the owner's ruling, 2026-11-24): the classic Inventory with
            // its own search applied, as typing in its search field does; the native one only while routed.
            // RLVa: only when the classic Inventory could show (@showinv, the floater's validate signal).
            if (SSNewUIWindows::instance().routes("inventory"))
            {
                if (SSNewUIWindow* window = SSNewUIWindows::instance().canOpen("inventory") ? SSNewUIWindows::instance().open("inventory") : nullptr)
                    window->reveal("filter:" + text);
                return;
            }
            if (!LLFloaterReg::canShowInstance("inventory", LLSD()) || !LLFloaterSidePanelContainer::canShowPanel("inventory", LLSD()))
                return;
            LLFloaterReg::showInstance("inventory", LLSD());
            if (auto* side = LLFloaterSidePanelContainer::getPanel<LLSidepanelInventory>("inventory"))
                if (LLPanelMainInventory* main = side->getMainInventoryPanel())
                    main->onFilterEdit(text);
        };
        add(inventory);
        add(LLCommandIndex::settingsSearch(s->query));
    }
    s->selected = 0;
    s->paletteModel.DirtyVariable("rows");
    s->paletteModel.DirtyVariable("selected");
    markChanged();
}

// Left / right on the selected row, when it is a switch: off / on. True when the row is one (the
// key is then the surface's, not the query field's caret).
bool arrowRow(State* s, int direction)
{
    if (s->selected < 0 || size_t(s->selected) >= s->entries.size())
        return false;
    LLControlVariable* control = rowSwitch(s->entries[size_t(s->selected)]);
    if (!control)
        return false;
    bool next = false;
    if (slcmd::arrowSets(control->getValue().asBoolean(), direction, next))
    {
        control->set(LLSD(next));
        s->rows[size_t(s->selected)].on = next;
        s->paletteModel.DirtyVariable("rows");
        markChanged();
    }
    return true;
}

void openPalette()
{
    State* s = gState;
    if (!s || !s->palette || s->open)
        return;
    SSNewUIMenus::instance().close();
    SSNewUIPlace::instance().close();
    s->open = true;
    s->index.rebuild(); // fixed cost per open, not per frame
    s->query.clear();
    s->paletteModel.DirtyVariable("query");
    // a pin bar's "+ Add" opens it in that bar's pin mode (in-game round 2): the field says which bar
    s->prompt    = slcmd::addPrompt(s->pinEdge);
    s->enterWord = s->pinEdge != 0 ? "add" : "open";
    s->paletteModel.DirtyVariable("prompt");
    s->paletteModel.DirtyVariable("enterWord");
    requery(s);
    s->palette->Show();
    s->palette->PullToFront(); // above the native windows
    if (Rml::Element* q = s->palette->GetElementById("query"))
        q->Focus();
    LL_INFOS("RmlUi") << "New interface: command surface opened (" << s->index.size() << " commands)" << LL_ENDL;
    if (s->input)
        gFocusMgr.setKeyboardFocus(s->input);
    markChanged();
}

void closePalette()
{
    State* s = gState;
    if (!s || !s->open)
        return;
    s->open    = false;
    s->pinEdge = 0; // the next Pin goes to the top bar again
    if (s->palette)
        s->palette->Hide();
    LL_INFOS("RmlUi") << "New interface: command surface closed" << LL_ENDL;
    if (s->input && gFocusMgr.getKeyboardFocus() == s->input)
        gFocusMgr.setKeyboardFocus(nullptr);
    markChanged();
}

void runRow(size_t i)
{
    State* s = gState;
    if (!s || i >= s->entries.size())
        return;
    const LLCommandIndex::Entry entry = s->entries[i]; // closing may change the lists
    // Ctrl+K runs it; from a pin bar's "+ Add" (its pin mode, in-game round 2) it is pinned at that bar's
    // end and nothing runs; one pinned already (as itself or the window it opens) or one that cannot pin
    // does nothing
    const bool pinned = !SSNewUITools::instance().pinnedAs(entry.id).empty();
    switch (slcmd::choose(s->pinEdge != 0, slcmd::canPin(surfaceKind(entry)), pinned))
    {
        case slcmd::Choose::Nothing:
            return;
        case slcmd::Choose::Pin:
            SSNewUI::instance().toggleCommandPin(entry.id); // (while open: to s->pinEdge)
            closePalette();
            return;
        case slcmd::Choose::Run:
            break;
    }
    closePalette();
    // at the next idle, never inside the RmlUi event that chose it: a window it opens loads a document, which updates
    // every data model while the event's data-event expression still runs (#1780, #1783)
    doOnIdleOneTime([entry]()
                    {
                        if (!LLCommandIndex::run(entry))
                            LL_WARNS("RmlUi") << "New interface: command not available now: " << entry.label << " (" << entry.path << ")"
                                              << LL_ENDL;
                    });
}

// Shift+Enter, or the Pin button: the result pinned to the top bar, or unpinned from it. The
// surface stays, its button showing the new state.
void pinRow(size_t i)
{
    State* s = gState;
    if (s && s->pinEdge != 0)
    {
        runRow(i); // a bar's pin mode: the button and Shift+Enter add as choosing does, then close
        return;
    }
    if (!s || i >= s->entries.size() || !slcmd::canPin(surfaceKind(s->entries[i])))
        return;
    const LLCommandIndex::Entry& entry = s->entries[i];
    const bool pinnedNow = s->rows[i].pin == "Unpin";
    if (SSNewUI::instance().toggleCommandPin(entry.id))
        s->rows[i].pin = pinnedNow ? "Pin" : "Unpin";
    else
        s->rows[i].pin = "Bar full"; // eight pins at most
    s->paletteModel.DirtyVariable("rows");
    markChanged();
}

std::string currentLocation()
{
    if (!RlvActions::canShowLocation()) return "Location hidden";
    LLViewerRegion* region = gAgent.getRegion();
    if (!region)
        return "Not in a region";
    // Board 1: "Starfall Isle · Tower Loft", the region then the parcel.
    return ssbar::placeName(region->getName(), LLViewerParcelMgr::getInstance()->getAgentParcelName());
}

// The classic chrome the new bar replaces (restored by stop()).
void hideClassicChrome(State* s, bool hide)
{
    if (gToolBarView && gToolBarView->getVisible() == hide)
        gToolBarView->setVisible(!hide);
    if (LLView* nav = s->navBar.get())
    {
        if (hide && nav->getVisible())
            nav->setVisible(false);
        else if (!hide)
            nav->setVisible(gSavedSettings.getBOOL("ShowNavbarNavigationPanel"));
    }
}
// The documents again under the current theme's tokens (the bar, the command surface, the tool
// grid, the windows). A document that fails to load keeps its old
// look rather than leave the interface without it.
void retheme(State* s)
{
    const SSNewUIKit::Tokens tokens = currentTokens(s->theme);
    const auto               load   = loaderFor(s->context, tokens);
    for (Rml::ElementDocument** doc : { &s->bar, &s->palette })
    {
        Rml::ElementDocument* fresh = load(doc == &s->bar ? SSNewUIDocs::kBarRml : SSNewUIDocs::kPaletteRml,
                                           doc == &s->bar ? "newui-bar.rml" : "newui-palette.rml");
        if (!fresh)
            continue;
        const bool shown = (*doc)->IsVisible();
        (*doc)->Close();
        *doc = fresh;
        if (shown)
            (*doc)->Show(Rml::ModalFlag::None, doc == &s->palette ? Rml::FocusFlag::Auto : Rml::FocusFlag::None);
    }
    if (s->open)
        if (Rml::Element* q = s->palette->GetElementById("query"))
            q->Focus();
    SSNewUITools::instance().reload(load);
    SSNewUIWindows::instance().reload(load);
    SSNewUIStatus::instance().reload(load, s->liveContext ? loaderFor(s->liveContext, tokens) : SSNewUIStatus::DocumentLoader{});
    SSNewUIPlace::instance().setDocument(s->bar); // the fresh bar: the place field closed (task 22)
    SSNewUINotices::instance().reload(load);
    SSNewUIPerson::instance().reload(load); // #703 task 20
    SSNewUIWorldMenu::instance().reload(load); // #703 decision 14
    SSNewUIStream::instance().reload(load);
    SSNewUIMiniMap::instance().reload(load); // #703 decision 38
    SSNewUIConfirm::instance().reload(load);
    if (s->open)
        s->palette->PullToFront(); // the command surface stays above the windows
    s->barTop  = -1;
    s->placed  = false;
    s->fitApplied = false; // the fresh bar document has none of it
    s->topStyle   = -1;
    s->barModel.DirtyAllVariables();
    s->paletteModel.DirtyAllVariables();
    if (s->input)
    {
        s->input->lastHover     = nullptr;
        s->input->lastLiveHover = nullptr;
    }
    LL_INFOS("RmlUi") << "New interface: theme " << s->theme << LL_ENDL;
    markChanged();
    markLiveChanged();
}
// #703 The bar held back before login (hold) or shown once in world: held, what opens from it closes; shown,
// it is placed and fitted afresh (as a fresh document is, retheme).
void holdBar(State* s, bool hold)
{
    s->barHeld = hold;
    if (hold)
    {
        closePalette();
        SSNewUIMenus::instance().close();
        SSNewUIPlace::instance().close();
        s->bar->Hide();
    }
    else
    {
        s->bar->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        s->barTop     = -1;
        s->placed     = false;
        s->fitApplied = false;
        s->topStyle   = -1;
    }
    markChanged();
}
// The top bar's three pills through ssbar::fit: its measures (dp) as wide as each part would be with
// nothing given way, from the last frame's layout (a change settles a frame later), and the fit applied
// to the bar document when it changed: the field's left edge and width, the field as its icon, the
// place name's width and the pins' names. The status area takes its part through sync's Placement.
ssbar::Fit fitBar(State* s, float density)
{
    if (s->bar != s->cachedBarDoc)
    {
        s->cachedBarDoc = s->bar;
        auto getObs = [&](const char* id) -> Rml::ObserverPtr<Rml::Element>
        {
            Rml::Element* e = s->bar ? s->bar->GetElementById(id) : nullptr;
            return e ? e->GetObserverPtr() : Rml::ObserverPtr<Rml::Element>{};
        };
        s->elLeft      = getObs("left");
        s->elPlaceName = getObs("placeName");
        s->elCommand   = getObs("command");
        s->topLayoutDirty = true;
    }
    Rml::Element* left  = s->elLeft.get();
    Rml::Element* name  = s->elPlaceName.get();
    Rml::Element* field = s->elCommand.get();
    if (!left || !name || !field || density <= 0.f)
        return s->applied;
    // The texts' whole widths, measured again only when a text, the pins or the scale changed (not
    // every frame).
    bool textDirty = !s->fitApplied || density != s->textDensity;
    if (!textDirty)
    {
        size_t pos = 0;
        auto match = [&](const std::string& part, bool plus) -> bool
        {
            if (pos + part.size() + (plus ? 1u : 0u) > s->textKey.size())
                return false;
            if (s->textKey.compare(pos, part.size(), part) != 0)
                return false;
            pos += part.size();
            if (plus)
            {
                if (s->textKey[pos] != '+') return false;
                ++pos;
            }
            return true;
        };
        textDirty = !match(s->location, false);
        for (const BarPin& p : s->pins)
        {
            if (textDirty || pos >= s->textKey.size() || s->textKey[pos] != '\n') { textDirty = true; break; }
            ++pos;
            if (!match(p.label, !p.icon.empty())) { textDirty = true; break; }
        }
        if (pos != s->textKey.size()) textDirty = true;
    }
    if (textDirty)
    {
        std::string key = s->location;
        for (const BarPin& p : s->pins)
            key += '\n' + p.label + (p.icon.empty() ? "" : "+");
        const auto textW = [name, density](const std::string& t) { return float(Rml::ElementUtilities::GetStringWidth(name, t)) / density; };
        s->placeTextDp   = textW(s->location);
        s->namesDp       = 0.f;
        for (const BarPin& p : s->pins)
            if (!p.icon.empty())
                s->namesDp += textW(p.label) + 6.f; // the name and its 6 dp after the icon (the kit's .tbtn)
        s->textKey        = std::move(key);
        s->textDensity    = density;
        s->topLayoutDirty = true;
    }
    // the top bar's names switch (its right-click menu): off, the pins show their icons only and have
    // no names to give way
    const bool userNames = SSNewUITools::instance().topNames();
    ssbar::Bar b;
    b.windowW         = float(s->context->GetDimensions().x) / density;
    b.placeText       = s->placeTextDp;
    b.leftSaved       = userNames ? s->namesDp : 0.f;
    const bool names  = (!s->fitApplied || s->applied.pinNames) && userNames;
    b.left            = (left->GetOffsetWidth() - name->GetOffsetWidth()) / density + b.placeText + (names ? 0.f : b.leftSaved);
    if (SSNewUIStatus::instance().active())
    {
        const SSNewUIStatus::Measure m = SSNewUIStatus::instance().measure(density);
        b.right                        = m.width;
        for (int i = 0; i < ssbar::kParts; ++i)
            b.parts[i] = m.parts[i];
    }
    const ssbar::Fit f      = ssbar::fit(b);
    const ssbar::Fit& was   = s->applied;
    const bool        fresh = !s->fitApplied;
    const auto        moved = [](float a, float c) { return std::fabs(a - c) >= 0.25f; };
    if (fresh || moved(was.fieldX, f.fieldX) || moved(was.fieldW, f.fieldW))
    {
        field->SetProperty(Rml::PropertyId::Left, Rml::Property(f.fieldX, Rml::Unit::DP));
        field->SetProperty(Rml::PropertyId::Width, Rml::Property(f.fieldW, Rml::Unit::DP));
    }
    if (fresh || was.fieldIcon != f.fieldIcon)
        field->SetClass("iconic", f.fieldIcon);
    if (fresh || was.pinNames != f.pinNames || userNames != s->topNames)
    {
        left->SetClass("nonames", !f.pinNames || !userNames);
        s->topNames = userNames;
        markChanged();
    }
    // the place name's ellipsis only while it narrows (its whole width otherwise, whatever the rounding)
    const bool narrowed = f.placeW < b.placeText - 0.5f, wasNarrowed = !fresh && was.placeW < s->placeTextApplied - 0.5f;
    if (fresh || narrowed != wasNarrowed || (narrowed && moved(was.placeW, f.placeW)))
    {
        if (narrowed)
            name->SetProperty(Rml::PropertyId::MaxWidth, Rml::Property(f.placeW, Rml::Unit::DP));
        else
            name->RemoveProperty(Rml::PropertyId::MaxWidth);
    }
    if (fresh || moved(was.fieldX, f.fieldX) || moved(was.fieldW, f.fieldW) || was.fieldIcon != f.fieldIcon || was.pinNames != f.pinNames ||
        narrowed != wasNarrowed || moved(was.placeW, f.placeW) || was.partsHidden != f.partsHidden || was.statusBelow != f.statusBelow)
        markChanged();
    s->applied          = f;
    s->placeTextApplied = b.placeText;
    s->fitApplied       = true;
    return f;
}

// The top bar's pins as drawn (task 11): State::pins, each with its element id, and while a pin is
// dragged the one lifted from the bar and the gap where it would land, at its size
// (SSNewUITools::topDrop); the pins' pill lit. `force` after the pins were rebuilt.
void refreshPinsView(State* s, bool force)
{
    const SSNewUITools::TopDrop drop = SSNewUITools::instance().active() ? SSNewUITools::instance().topDrop() : SSNewUITools::TopDrop();
    if (!force && drop == s->drop)
        return;
    s->drop = drop;
    BarPin gap;
    gap.label = drop.label;
    gap.icon  = drop.icon == "none" ? std::string() : drop.icon;
    gap.dom   = "pingap";
    gap.gap   = true;
    std::vector<BarPin> view;
    for (size_t i = 0; i < s->pins.size(); ++i)
    {
        if (drop.gapBefore == int(i))
            view.push_back(gap);
        BarPin p  = s->pins[i];
        p.dom     = "pin-" + std::to_string(i);
        p.lifted  = !drop.lifted.empty() && p.id == drop.lifted;
        p.gap     = p.lifted && drop.liftedIsGap;
        view.push_back(std::move(p));
    }
    if (drop.gapBefore >= int(s->pins.size()))
        view.push_back(gap);
    if (force || view != s->pinsView)
    {
        s->pinsView = std::move(view);
        s->barModel.DirtyVariable("pins");
        markChanged();
    }
    if (drop.lit != s->dropLit)
    {
        s->dropLit = drop.lit;
        s->barModel.DirtyVariable("dropLit");
        markChanged();
    }
}

// The Upload command (the pin, Ctrl+K; decision 27): the Upload window opens (owner, 2026-12-07); with an empty list the
// file picker comes with it, for any number of files of any kind (cancelled, the window stays open); with rows listed
// the window alone, its Add files beside them. What is picked goes to the window (one model file straight to the model
// uploader, the window closed again if it lists nothing).
void openUploadPicker()
{
    if (gAgentCamera.cameraMouselook())
        gAgentCamera.changeCameraToDefault();
    if (!ssNewUIOpenUpload())
        return; // (rows listed: the window shows them)
    LLFilePickerReplyThread::startPicker([](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
                                         {
                                             upload_to_window(files, LLUUID::null);
                                             if (ssupload::singleModel(files))
                                                 ssNewUICloseUploadIfEmpty();
                                         },
                                         LLFilePicker::FFLOAD_ALL, true);
}

} // namespace

SSNewUI& SSNewUI::instance()
{
    static SSNewUI ui;
    return ui;
}

namespace
{
// #703 Task 12: script dialogs in the card column (ssnewuicolumn.h; board 2, rules 9.7, 9.8). LLView's y
// is up; the column's boxes are from the window's top left.
sscol::Box columnBox(LLView* v, S32 rootH)
{
    const LLRect r = v->getRect();
    return { float(r.mLeft), float(rootH - r.mTop), float(r.getWidth()), float(r.getHeight()) };
}

float columnTopDp(const State* s)
{
    return sscol::columnTop(float(SSNewUIStatus::instance().active() ? SSNewUIStatus::instance().bottomDp() : 0), s->atBottom);
}

// The classic dialog's place (gSLScriptFloaterPlaceHook): at the card column's end, among the cards in
// the order they came, following its place there (ssnewuinotices.h; task 14); nothing that is shown
// moves for it. Without the cards, or with no room left below: below the script dialogs in the column,
// cascaded when it is full.
bool placeScriptDialog(LLFloater* floater)
{
    State*  s    = gState;
    LLView* root = LLUI::getInstance()->getRootView();
    if (!s || !floater || !root)
        return false;
    const S32 rootW = root->getRect().getWidth(), rootH = root->getRect().getHeight();
    if (SSNewUINotices::instance().active() && SSNewUINotices::instance().placeDialog(floater, rootW, rootH))
        return true;
    std::vector<sscol::Box> column;
    for (LLFloater* other : LLFloaterReg::getFloaterList("script_floater"))
        if (other && other != floater && other->getVisible())
            column.push_back(columnBox(other, rootH));
    const sscol::Box b = sscol::place(column.data(), int(column.size()), float(rootW), float(rootH), columnTopDp(s),
                                       float(floater->getRect().getWidth()), float(floater->getRect().getHeight()));
    floater->setOrigin(S32(b.x), rootH - S32(b.y) - S32(b.h));
    return true;
}

// A script dialog as a native card in the column (gSLScriptDialogCardHook, task 14b), or an object's other
// request the script floater manager shows (its inventory offer, a page it would open) as a card with its
// answers; false: the classic floater (placed by placeScriptDialog).
bool takeScriptDialog(const LLUUID& notificationId)
{
    return gState && SSNewUINotices::instance().active() &&
           (SSNewUINotices::instance().takeDialog(notificationId) || SSNewUINotices::instance().takeRequest(notificationId));
}

// A resize of the window: the dialogs in the column keep their distance from the right edge, the
// others their place, all on the screen.
void followResize(State* s)
{
    LLView* root = LLUI::getInstance()->getRootView();
    if (!root)
        return;
    const S32 w = root->getRect().getWidth(), h = root->getRect().getHeight();
    if (w == s->rootW && h == s->rootH)
        return;
    const S32 oldW = s->rootW > 0 ? s->rootW : w, oldH = s->rootH > 0 ? s->rootH : h;
    s->rootW = w;
    s->rootH = h;
    if (oldW == w && oldH == h)
        return;
    for (LLFloater* f : LLFloaterReg::getFloaterList("script_floater"))
    {
        if (!f || SSNewUINotices::instance().holdsDialog(f))
            continue; // (one in the cards' column follows its place there)
        const sscol::Box b = sscol::onResize(columnBox(f, oldH), float(oldW), float(w), float(h));
        f->setOrigin(S32(b.x), h - S32(b.y) - S32(b.h));
    }
}
} // namespace

bool SSNewUI::abandoned() { return sAbandoned; }

bool SSNewUI::leftDown()
{
    if (!gViewerWindow)
        return false;
    if (gViewerWindow->getLeftMouseDown())
        return true;
    const int os = gViewerWindow->getWindow() ? gViewerWindow->getWindow()->getLeftButtonNow() : -1;
    return os > 0;
}
// The RmlUi host's poison path (ssrmluihost.cpp): from here no RmlUi call is made (every handler and
// dispatcher asks abandoned()), and what the new interface took from the classic layout comes back with
// LLView calls only: the world view's HUD insets, the classic toolbars and nav bar, and the keyboard and
// the mouse the input view held (else world keys stay blocked behind a view that takes none).
void SSNewUI::abandon() noexcept
{
    sAbandoned = true;
    try
    {
        if (gViewerWindow)
            gViewerWindow->setHudInsets(0, 0);
        if (gFloaterView)
            gFloaterView->setReservedEdges(0, 0);
        if (State* s = gState)
        {
            if (s->chromeTaken)
                hideClassicChrome(s, false);
            if (s->input && gFocusMgr.getKeyboardFocus() == s->input)
                gFocusMgr.setKeyboardFocus(nullptr);
            if (s->input && gFocusMgr.getMouseCapture() == s->input)
                gFocusMgr.setMouseCapture(nullptr);
        }
    }
    catch (...)
    {
    }
}

// (false once the RmlUi host was abandoned: Ctrl+K, Alt+L and the window keys are the classic ones again)
bool SSNewUI::active() const { return gState != nullptr && !sAbandoned; }

bool SSNewUI::start(Rml::Context* context, Rml::Context* liveContext)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context     = context;
        s->liveContext = liveContext;
        SSNewUIKit::loadFonts();
        Rml::DataModelConstructor bar = context->CreateDataModel("bar");
        if (!bar)
            throw std::bad_alloc();
        bar.RegisterArray<std::vector<std::string>>();
        bar.RegisterArray<std::vector<int>>();
        if (auto p = bar.RegisterStruct<BarPin>())
        {
            p.RegisterMember("id", &BarPin::id);
            p.RegisterMember("label", &BarPin::label);
            p.RegisterMember("icon", &BarPin::icon);
            p.RegisterMember("dom", &BarPin::dom);
            p.RegisterMember("lifted", &BarPin::lifted);
            p.RegisterMember("gap", &BarPin::gap);
        }
        bar.RegisterArray<std::vector<BarPin>>();
        bar.Bind("pins", &s->pinsView);
        bar.Bind("dropLit", &s->dropLit);
        bar.Bind("menuTip", &s->menuTip);
        bar.Bind("menuOpen", &s->menuOpen);
        bar.BindEventCallback("pinRun",[](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList& args)
        {
            if(!gState || args.empty()) return;
            if (SSNewUITools::instance().active() && !SSNewUITools::instance().clickAllowed())
                return; // the release that ended a drag (task 11)
            const auto id=args[0].Get<Rml::String>();
            if (id.rfind("command:", 0) == 0)
            {
                SSNewUITools::instance().runPin(id); // a toolbar command on the top bar
                return;
            }
            if (SSNewUITools::instance().clickPointed(id))
                return; // its panel came out on pointing: the click keeps it
            for(const auto& candidate:gState->pinEntries) if(candidate.id==id)
            {const auto entry=candidate;doOnIdleOneTime([entry]() { LLCommandIndex::run(entry); });return;} // (next idle: #1783)
        });
        // A press on a pin: Speak is held as on a pin bar (decision 2); the release comes back to the
        // input view wherever it lands (it takes the mouse while a pin is held).
        bar.BindEventCallback("pinPress", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args)
                              {
                                  if (event.GetParameter<int>("button", 0) != 0)
                                      return; // only the left button holds Speak (a right press opens the pin's menu)
                                  if (!args.empty() && SSNewUITools::instance().active())
                                      SSNewUITools::instance().pressPin(args[0].Get<Rml::String>());
                              });
        bar.BindEventCallback("menu",[](Rml::DataModelHandle,Rml::Event&,const Rml::VariantList&)
            {
                if(!gState) return;
                SSNewUI::instance().toggleMenu();
            });
        bar.BindEventCallback("home", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { gAgent.teleportHome(); });
        // the place field (task 22, board 1c): a click on the chip or Alt+L; its rows, star and menus are
        // SSNewUIPlace's
        bar.BindEventCallback("placeChip", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSNewUI::instance().openPlaceField(); });
        SSNewUIPlace::instance().bind(bar);
        bar.Bind("location", &s->location);
        bar.Bind("pcShown", &s->pcShown);   // #703 the placement card (placeCard)
        bar.Bind("pcBad", &s->pcBad);
        bar.Bind("pcName", &s->pcName);
        bar.Bind("pcLine", &s->pcLine);
        bar.Bind("pcPic", &s->pcPic);
        bar.Bind("pcIcon", &s->pcIcon);
        bar.Bind("pcL", &s->pcL);
        bar.Bind("pcT", &s->pcT);
        bar.Bind("hint", &s->hint);
        bar.Bind("key", &s->key);
        bar.BindEventCallback("open", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { openPalette(); });
        s->barModel = bar.GetModelHandle();

        Rml::DataModelConstructor pal = context->CreateDataModel("palette");
        if (!pal)
            throw std::bad_alloc();
        pal.Bind("query", &s->query);
        pal.Bind("prompt", &s->prompt);
        pal.Bind("enterWord", &s->enterWord);
        pal.Bind("selected", &s->selected);
        if (auto part = pal.RegisterStruct<slcmd::Part>())
        {
            part.RegisterMember("text", &slcmd::Part::text);
            part.RegisterMember("hit", &slcmd::Part::hit);
        }
        pal.RegisterArray<std::vector<slcmd::Part>>();
        if (auto r = pal.RegisterStruct<ResultRow>())
        {
            r.RegisterMember("parts", &ResultRow::parts);
            r.RegisterMember("pin", &ResultRow::pin);
            r.RegisterMember("toggle", &ResultRow::toggle);
            r.RegisterMember("canPin", &ResultRow::canPin);
            r.RegisterMember("kind", &ResultRow::kind);
            r.RegisterMember("label", &ResultRow::label);
            r.RegisterMember("path", &ResultRow::path);
            r.RegisterMember("shortcut", &ResultRow::shortcut);
            r.RegisterMember("check", &ResultRow::check);
            r.RegisterMember("on", &ResultRow::on);
            r.RegisterMember("off", &ResultRow::off);
        }
        pal.RegisterArray<std::vector<ResultRow>>();
        pal.Bind("rows", &s->rows);
        pal.BindEventCallback("run", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& args)
                              { if (!args.empty()) runRow(size_t(args[0].Get<int>())); });
        pal.BindEventCallback("pin", [](Rml::DataModelHandle, Rml::Event& event, const Rml::VariantList& args)
                              { event.StopPropagation(); if (!args.empty()) pinRow(size_t(args[0].Get<int>())); }); // not also a run
        pal.BindEventCallback("close", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { closePalette(); });
        s->paletteModel = pal.GetModelHandle();

        // The windows (People, Inventory, Snapshot / camera mode, ...) are the tool grid's: the
        // toolbar commands, run as the classic toolbars run them (ssnewuitools.h).
        s->hint      = "Search or run a command";
        s->key       = ssbar::keycap(SLKeyCommands::instance().getBindingString("command_palette")); // "Ctrl K" (board 1)
        s->menuTip   = ssbar::menuTip(SLKeyCommands::instance().getBindingString("newui_menu"));     // "Menu (F10)" (decision 1)
        // The top bar's default pins (decision 1): Map and Upload, commands so they can be unpinned,
        // moved and found like any; registered before the index is built.
        {
            LLCommandIndex::Entry map;
            map.kind   = LLCommandIndex::Kind::Command;
            map.id     = kMapId;
            map.label  = LLTrans::getString("NewUIPinMap");
            map.path   = LLTrans::getString("NewUIPinPath");
            map.icon   = "NewUI_Map_Icon";
            map.action = [] { LLFloaterReg::toggleInstanceOrBringToFront("world_map"); };
            map.target = "world_map"; // the panel it opens (Open panel on pointing, decision 2)
            LLCommandIndex::addCommand(std::move(map));
            LLCommandIndex::Entry upload;
            upload.kind   = LLCommandIndex::Kind::Command;
            upload.id     = kUploadId;
            upload.label  = LLTrans::getString("NewUIPinUpload");
            upload.path   = LLTrans::getString("NewUIPinPath");
            upload.icon   = "NewUI_Upload_Icon";
            upload.action = [] { openUploadPicker(); };
            LLCommandIndex::addCommand(std::move(upload));
        }
        s->navBar    = LLUI::getInstance()->getRootView()->findChildView("nav_bar_container", true)
                           ? LLUI::getInstance()->getRootView()->findChildView("nav_bar_container", true)->getHandle()
                           : LLHandle<LLView>();
        s->atBottom  = gSavedSettings.getBOOL("UINewBarAtBottom");
        s->index.rebuild(); // queues the floaters' structure: read a few files per frame from now
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    s->friendIcon = gSavedSettings.getBOOL("SLFriendIcon");
    gState = s; // the documents below read it (theme)
    const SSNewUIKit::Tokens tokens = currentTokens(s->theme);
    const auto               load   = loaderFor(context, tokens);
    s->bar     = load(SSNewUIDocs::kBarRml, "newui-bar.rml");
    s->palette = load(SSNewUIDocs::kPaletteRml, "newui-palette.rml");
    if (!s->bar || !s->palette)
    {
        stop();
        return false;
    }
    // The bar from the world on (#703: before login the screen is the login card's; sync shows it then).
    if (inWorld())
        s->bar->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    else
        s->barHeld = true;
    LLView::sPresentHook = &presentHook; // (the classic presenter is off in UIRenderer 2)
    // The toolbar commands, at the bottom centre (the classic toolbars are hidden meanwhile).
    // Not fatal: the command surface still opens every window.
    if (!SSNewUITools::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the tool grid could not start" << LL_ENDL;
    // The status bar and its menus, in place of the classic menu bar and status bar (hidden in
    // world meanwhile; their keys keep working). Not fatal: the command surface runs every item.
    // When liveContext is available, newui-status.rml lives in that lightweight context so its 4 Hz
    // refresh never invalidates the main cached UI surface.
    const auto liveLoad = liveContext ? loaderFor(liveContext, tokens) : SSNewUIStatus::DocumentLoader{};
    if (!SSNewUIStatus::instance().start(context, load, liveContext, liveLoad))
        LL_WARNS("RmlUi") << "New interface: the status bar could not start" << LL_ENDL;
    // The notes, top centre (the classic notification channel hands them over, llscreenchannel.cpp).
    // Not fatal: the classic toasts show.
    if (!SSNewUINotices::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the notes could not start" << LL_ENDL;
    // The stream: nearby chat over the world, in place of the classic nearby overlay (ssnewuistream.h).
    // Not fatal: the classic overlay shows.
    if (!SSNewUIStream::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the stream could not start" << LL_ENDL;
    // #703 decision 38: the mini map. Not fatal: the classic mini map opens.
    if (!SSNewUIMiniMap::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the mini map could not start" << LL_ENDL;
    // #703 task 20: the person card and menu behind a name. Not fatal: names open the classic profile.
    if (!SSNewUIPerson::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the person card could not start" << LL_ENDL;
    // #703 decision 14: the world menu. Not fatal: a right-click in the world opens the classic menu.
    if (!SSNewUIWorldMenu::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the world menu could not start" << LL_ENDL;
    // The modal surface: every modal question and alert (ssnewuiconfirm.h). Not fatal: the classic dialogs
    // show (drawn above the layer, and never holding the mouse: the guard below).
    if (!SSNewUIConfirm::instance().start(context, load))
        LL_WARNS("RmlUi") << "New interface: the modal surface could not start" << LL_ENDL;
    // While the new interface runs, a classic modal never captures the mouse: its layer may cover it, and a
    // captured pointer under it is a locked viewer. It warns, naming itself (llmodaldialog.h).
    LLModalDialog::setCaptureGuard([]() { return SSNewUI::instance().active() && !SSNewUI::abandoned(); });
    // The native windows (task 18, decision 12): Settings whenever the new interface is active; People
    // is the new interface's panel for every way of opening it, and so are the native Conversations (since
    // 2026-11-27); the rest as the routing table says (ssnewuiwindowroute.h).
    SSNewUIWindows::instance().start(context, load);
    // Own window (rule 2.3): a window out in an OS window of its own loads its document in that window's context, themed
    SSNewUIWindows::instance().setContextLoader([](Rml::Context* c)
    {
        U32 theme = gState ? gState->theme : 0u;
        return loaderFor(c, currentTokens(theme));
    });

    LLView::Params p;
    p.name           = "new_ui_input";
    p.rect           = LLUI::getInstance()->getRootView()->getLocalRect();
    p.follows.flags  = FOLLOWS_ALL;
    p.mouse_opaque   = false;
    s->input         = new (std::nothrow) InputView(p);
    if (s->input)
        LLUI::getInstance()->getRootView()->addChild(s->input); // front: first to see the mouse
    gSLScriptFloaterPlaceHook = &placeScriptDialog; // script dialogs undocked, in the card column
    gSLScriptDialogCardHook   = &takeScriptDialog;  // ... or rather native cards there (task 14b)
    SSNewUIPlace::instance().start(s->barModel, s->input); // the place field (task 22)
    SSNewUIPlace::instance().setDocument(s->bar);
    LL_INFOS("RmlUi") << "New interface on: bar + command surface + tool grid (theme " << s->theme << ")" << LL_ENDL;
    return true;
}

void SSNewUI::stop()
{
    State* s = gState;
    if (!s)
        return;
    gSLScriptFloaterPlaceHook = nullptr; // the classic docking again
    gSLScriptDialogCardHook   = nullptr; // and the classic floaters
    if (s->chromeTaken) // (taken in world only: stopped at login, the chrome stays as login has it)
        hideClassicChrome(s, false);
    if (gFloaterView)
        gFloaterView->setReservedEdges(0, 0); // the classic windows may use the whole view again
    if (gViewerWindow)
        gViewerWindow->setHudInsets(0, 0); // the classic layout's world view again
    LLCommandIndex::removeCommands(kMapId); // the top bar's pins' commands (they open its lists)
    LLCommandIndex::removeCommands(kUploadId);
    LLModalDialog::setCaptureGuard(nullptr); // the classic modal behaviour again
    SSNewUIConfirm::instance().stop(); // an open question: the classic dialog (an alert) or its own cancel (a dialog's card)
    SSNewUIPerson::instance().stop(); // #703 task 20
    SSNewUIWorldMenu::instance().stop(); // #703 decision 14
    SSNewUIStream::instance().stop(); // the classic nearby overlay shows again
    SSNewUIMiniMap::instance().stop(); // the classic mini map opens again
    SSNewUINotices::instance().stop(); // the classic toasts show again
    if (LLScriptFloaterManager::instanceExists())
        LLScriptFloaterManager::instance().releaseCards(); // an unanswered dialog card: the classic floater
    SSNewUIPlace::instance().stop();
    SSNewUIStatus::instance().stop();
    SSNewUITools::instance().stop();
    SSNewUIWindows::instance().stop();
    if (LLView::sPresentHook == &presentHook)
        LLView::sPresentHook = nullptr;
    if (s->input)
    {
        if (gFocusMgr.getKeyboardFocus() == s->input)
            gFocusMgr.setKeyboardFocus(nullptr);
        if (LLView* parent = s->input->getParent())
            parent->removeChild(s->input);
        delete s->input;
    }
    if (s->bar)
        s->bar->Close();
    if (s->palette)
        s->palette->Close();
    if (s->context)
    {
        s->context->RemoveDataModel("bar");
        s->context->RemoveDataModel("palette");
    }
    delete s;
    gState = nullptr;
}

void SSNewUI::takeClassicChrome()
{
    State* s = gState;
    if (!s || sAbandoned || !inWorld())
        return; // (the RmlUi host failed: the classic chrome stays shown; before login it is login's)
    hideClassicChrome(s, true);
    s->chromeTaken = true;
    if (SSNewUIMenus::instance().active())
        SSNewUIMenus::hideClassicRow(true); // (as its sync would: the top row hidden in world)
}

bool SSNewUI::sync(float density, bool glass)
{
    State* s = gState;
    if (!s || sAbandoned)
        return false; // (the RmlUi host failed: the classic chrome stays shown, no RmlUi call)
    s->density = density;
    if (s->input)
        s->input->lateHover(); // (the pointer as it is now, just before the draw)
    followResize(s);
    // #703 Before login nothing of the new interface shows (the login card's screen, any mode): the bar waits for
    // the world, and the classic chrome is left to login (it hides the toolbars, shows the nav bar at login).
    const bool world = inWorld();
    if (world == s->barHeld && s->bar)
        holdBar(s, !world);
    if (world)
    {
        hideClassicChrome(s, true);
        s->chromeTaken = true;
    }
    if (const bool menuOpen = SSNewUIMenus::instance().openPage() == SSNewUIMenus::Page::Browse; menuOpen != s->menuOpen)
    {
        s->menuOpen = menuOpen;
        s->barModel.DirtyVariable("menuOpen");
        // The Menu closed (Esc, a click outside, a row run): the keyboard back to the world, as the
        // command surface gives it back (closePalette), unless something else of ours holds it.
        if (!menuOpen && s->input && gFocusMgr.getKeyboardFocus() == s->input && !s->open && !s->input->fieldFocused())
            gFocusMgr.setKeyboardFocus(nullptr);
        markChanged();
    }

    // A theme switch (UIKitTheme): the documents again under the new tokens; models and state stay.
    static LLCachedControl<U32> theme(gSavedSettings, "UIKitTheme", 0);
    if ((theme() == 1 ? 1u : 0u) != s->theme)
        retheme(s);

    // Mark friends with an icon (SLFriendIcon; off: friends are the friend colour alone): the kit's one
    // switch, .fion, on every document of the context (the bar's, the windows', the person card's), live,
    // no reload. Each friend icon is a .fi the kit shows only under it.
    static LLCachedControl<bool> friendIcon(gSavedSettings, "SLFriendIcon", false);
    if (friendIcon() != s->friendIcon)
    {
        s->friendIcon = friendIcon();
        for (int i = 0, n = s->context->GetNumDocuments(); i < n; ++i)
            if (Rml::ElementDocument* doc = s->context->GetDocument(i))
                doc->SetClass("fion", s->friendIcon);
        markChanged();
    }

    // The top bar where the nav bar was (top) or at the bottom edge, in UI units: its pills kEdge from
    // the edge (board 1: 4 dp).
    // Its style (the pin model's, decision 1 / 2; board 1b): Fit to content, three pills 4 dp from the
    // edge; Full width, one strip flush with the edge with its line; No background, each control on
    // its own pill.
    const int topStyle = SSNewUITools::instance().active() ? SSNewUITools::instance().topStyle() : 0;
    const int topGap   = topStyle == 1 ? 0 : kBarGapDp;
    if (topStyle * 2 + (s->atBottom ? 1 : 0) != s->topStyle)
    {
        s->topStyle = topStyle * 2 + (s->atBottom ? 1 : 0); // the style and the edge, as applied
        if (Rml::Element* wrap = s->bar->GetElementById("barwrap"))
        {
            wrap->SetClass("full", topStyle == 1);
            wrap->SetClass("nobg", topStyle == 2);
            wrap->SetClass("atbottom", s->atBottom);
        }
        s->fitApplied = false; // the pills' widths change with the style
        markChanged();
    }
    const S32 rootW = LLUI::getInstance()->getRootView()->getRect().getWidth();
    const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
    S32       top   = 0;
    if (!s->atBottom)
    {
        // (at the window's top edge while the classic top row is hidden, ssnewuistatus.h)
        if (LLView* nav = s->navBar.get(); nav && !SSNewUIStatus::classicRowHidden())
            top = rootH - nav->calcScreenRect().mTop;
        top += topGap;
    }
    else
        top = rootH - kBarDp - topGap;
    if (top != s->barTop)
    {
        s->barTop = top;
        if (Rml::Element* wrap = s->bar->GetElementById("barwrap"))
            wrap->SetProperty("top", std::to_string(top) + "dp");
        markChanged();
    }
    // The three pills through ssbar::fit (ssnewuibarlayout.h): the field on the window's centre line,
    // and on a narrow window the bar gives way in decision 1's order. Measured from the last frame's
    // layout, as wide as each part would be with nothing given way.
    const ssbar::Fit fit = fitBar(s, density);
    // Classic windows are kept clear of the bar's strip (the bar, and the status area when it sits
    // under the last pill), so a title bar is never under it, opened or dragged.
    if (gFloaterView && !world)
        gFloaterView->setReservedEdges(0, 0); // (before login: no bar, the classic windows have the whole view)
    else if (gFloaterView)
    {
        const float statusDp = float(SSNewUIStatus::instance().active() ? SSNewUIStatus::instance().bottomDp() : 0);
        const float stripDp  = s->atBottom ? float(kBarDp + topGap) : std::max(float(top + kBarDp), statusDp);
        const float ratio    = s->context ? s->context->GetDensityIndependentPixelRatio() : 0.f;
        const int   units    = ssbar::reservedUnits(stripDp, ratio, density);
        // and above the bottom pin bar while it is out for good, its rows included (decision 17, 2026-11-29)
        const float pinsDp   = SSNewUITools::instance().active() ? float(SSNewUITools::instance().bottomReachDp()) : 0.f;
        const int   below    = ssbar::reservedUnits(std::max(s->atBottom ? stripDp : 0.f, pinsDp), ratio, density);
        gFloaterView->setReservedEdges(s->atBottom ? 0 : units, below);
    }
    // The place field over the chip and its list under the left pill (task 22, board 1c).
    if (SSNewUIPlace::instance().sync(s->atBottom))
        markChanged();
    placeCard(s);   // #703 the placement card by the pointer (board 33i)
    if (SSNewUIMiniMap::instance().active()) // #703 decision 38: under the bar at the top left, right of a panel docked on the left
    {
        const float stripDp = s->atBottom ? 0.f : float(top + kBarDp); // (the status area is at the right)
        if (SSNewUIMiniMap::instance().sync(world, stripDp, SSNewUIWindows::instance().active() ? SSNewUIWindows::instance().leftDockDp() : 0.f))
            markChanged();
    }
    if (glass != s->glassApplied || !s->placed)
    {
        // The blur on SDR targets within the UI image budget (.glass); the same 92 / 94 % surfaces
        // without it (the automatic fallback).
        s->glassApplied = glass;
        s->placed       = true;
        for (int i = 0, n = s->context->GetNumDocuments(); i < n; ++i)
            if (Rml::ElementDocument* doc = s->context->GetDocument(i); newUIDocument(doc))
                doc->SetClass("glass", glass);
        if (s->liveContext)
        {
            SSNewUIStatus::instance().setGlass(glass);
            markLiveChanged();
        }
        markChanged();
    }
    // The bottom pin bar at the bottom centre, its edge tab flush with the bottom edge (or on the top
    // bar when the top bar is at the bottom).
    if (SSNewUITools::instance().active())
    {
        // the top bar's pin under the pointer (Open panel on pointing opens its panel beside it)
        std::string pinId;
        float       px = 0.f, py = 0.f, pw = 0.f, ph = 0.f;
        Rml::Element* hover = s->context->GetHoverElement();
        const float   dp    = s->context->GetDensityIndependentPixelRatio();
        for (Rml::Element* e = hover; e && dp > 0.f && e->GetOwnerDocument() == s->bar && e != s->bar; e = e->GetParentNode())
            if (e->GetId().rfind("pin-", 0) == 0)
            {
                const size_t i = size_t(std::atoi(e->GetId().c_str() + 4));
                if (i < s->pins.size())
                {
                    pinId = s->pins[i].id;
                    px = e->GetAbsoluteLeft() / dp;
                    py = e->GetAbsoluteTop() / dp;
                    pw = e->GetOffsetWidth() / dp;
                    ph = e->GetOffsetHeight() / dp;
                }
                break;
            }
        SSNewUITools::instance().topPointer(pinId, px, py, pw, ph, float(s->atBottom ? top : top + kBarDp), s->atBottom);
        // the pill with its pins and each pin's centre (task 11: a pin dragged onto the top bar lands
        // between them); only needed while dragging/pressing a pin or after bar layout changes.
        if (SSNewUITools::instance().pressing() || s->topLayoutDirty || rootW != s->topLayoutRootW || density != s->topLayoutDensity)
        {
            s->topLayoutDirty   = false;
            s->topLayoutRootW   = rootW;
            s->topLayoutDensity = density;
            std::vector<std::string> ids;
            std::vector<float>       centres;
            ids.reserve(s->pins.size());
            centres.reserve(s->pins.size());
            for (size_t i = 0; i < s->pins.size(); ++i)
            {
                Rml::Element* e = s->bar->GetElementById("pin-" + std::to_string(i));
                ids.push_back(s->pins[i].id);
                centres.push_back(e && dp > 0.f ? (e->GetAbsoluteLeft() + e->GetOffsetWidth() * 0.5f) / dp : 1e9f);
            }
            Rml::Element* pill = s->elLeft.get();
            if (pill && dp > 0.f)
                SSNewUITools::instance().topLayout(pill->GetAbsoluteLeft() / dp, pill->GetAbsoluteTop() / dp, pill->GetOffsetWidth() / dp,
                                                   pill->GetOffsetHeight() / dp, ids, centres);
            else
                SSNewUITools::instance().topLayout(0.f, 0.f, 0.f, 0.f, ids, centres);
        }
        // the bottom bar on the top bar at the bottom edge, and on its status row while that stands over it
        // (final A-M2)
        const int floorDp = ssbar::pinFloorDp(s->atBottom, fit.statusBelow, kBarDp, topGap, kBarGapDp);
        if (SSNewUITools::instance().sync(floorDp, s->atBottom ? 0 : top + kBarDp, density))
            markChanged();
        refreshPinsView(s, false); // a pin dragged: lifted, the gap, the pill lit
    }
    // Rule 2.4: a bar in Full width takes its strip from the world view. Under Vulkan the 3D view is
    // the whole window (#918), so the strip comes off LL's world view rect, where HUDs lay out (#919):
    // the top bar's strip and the bottom pin bar's, while it is out for good. The side edges overlay.
    if (gViewerWindow)
    {
        const S32 fullTop = topStyle == 1 ? kBarDp : 0;
        const S32 bottom  = std::max(s->atBottom ? fullTop : 0, SSNewUITools::instance().active() ? SSNewUITools::instance().bottomStripDp() : 0);
        gViewerWindow->setHudInsets(world && !s->atBottom ? fullTop : 0, world ? bottom : 0);
    }
    // The status area: the top bar's right pill on its line, or under it (over it at the bottom edge)
    // when the window is too narrow; its parts folded as the fit asks.
    if (SSNewUIStatus::instance().active())
    {
        SSNewUIStatus::Placement at;
        at.atBottom    = s->atBottom;
        at.partsHidden = fit.partsHidden;
        at.style       = topStyle;
        at.dropLit     = s->dropLit; // board 5: every group of the top bar lit while a pin can land on it
        at.topDp       = !fit.statusBelow ? top : s->atBottom ? top - kBarDp - kBarGapDp : top + kBarDp + kBarGapDp;
        bool statusChanged = false;
        if (SSNewUIStatus::instance().sync(at, density, s->liveContext ? &statusChanged : nullptr))
            markChanged();
        if (statusChanged)
            markLiveChanged();
    }
    // The notes top centre and the card column top right, level with each other (8 dp under the bar; at
    // the window's top with the bar at the bottom edge); the column clear of a right pin bar out for good.
    // The column stays at the right edge, under the bar, over a panel docked at the right edge (owner,
    // 2026-11-29: script dialogs always open directly under the top-right bar; beside a docked chat, its
    // background faded when idle, they stood 665 dp in, mid-screen). Replaces task 17a's "beside the right
    // docks"; the notes still keep clear of the left docks.
    const bool  docks   = SSNewUIWindows::instance().active();
    const float leftIn  = docks ? SSNewUIWindows::instance().leftDockDp() : 0.f;
    const float colIn   = sscol::columnInset(float(LLUI::getInstance()->getRootView()->getRect().getWidth()),
                                             float(SSNewUITools::instance().rightBarDp()), 0.f /* right docks: not beside them */,
                                             leftIn);
    if (SSNewUINotices::instance().active() &&
        SSNewUINotices::instance().sync(int(columnTopDp(s) + 0.5f), colIn, density, leftIn))
        markChanged();
    // #703 task 20: the person card and menu (placed, refreshed at 4 Hz while open, over the rest).
    if (SSNewUIPerson::instance().active() && SSNewUIPerson::instance().sync())
    {
        markChanged();
        SSNewUIWindows::instance().repaintContext(SSNewUIPerson::instance().context()); // (open in a window out in its own)
    }
    // #703 decision 14: the world menu (placed, its names asked again while open, over the rest).
    if (SSNewUIWorldMenu::instance().active() && SSNewUIWorldMenu::instance().sync())
        markChanged();
    // A dialog card's text box keeps the keyboard by its dialog (task 14b): should its element show
    // another card after the rows changed, the dialog's own box takes it back (once: a focus that does
    // not take is let go). Should the card have gone (answered, ignored, cancelled), the keyboard goes
    // back to the world, never left with the input view and no field (world keys need it free). A
    // typing key whose keyboard went elsewhere (its blur lost: camera mode, a closed list) is let go.
    if (const std::string typing = SSNewUINotices::instance().typingKey(); !typing.empty() && s->input)
    {
        Rml::Element* box = SSNewUINotices::instance().dialogField(typing);
        Rml::Element* now = s->input->focusedField();
        const bool    ours = !now || SSNewUINotices::instance().ownsDocument(now->GetOwnerDocument());
        if (!box)
        {
            SSNewUINotices::instance().clearTyping();
            if (gFocusMgr.getKeyboardFocus() == s->input && ours)
            {
                if (now)
                    ssnewui::leaveField(now);
                gFocusMgr.setKeyboardFocus(nullptr);
            }
            markChanged();
        }
        else if (gFocusMgr.getKeyboardFocus() != s->input)
            SSNewUINotices::instance().clearTyping();
        else if (box != now && ours)
        {
            box->Focus();
            if (s->context->GetFocusElement() != box)
                SSNewUINotices::instance().clearTyping();
            markChanged();
        }
    }

    // Models at 4 Hz, pushing changed values only.
    const F64 now = LLTimer::getTotalSeconds();
    if (now >= s->nextRefresh)
    {
        s->nextRefresh = now + 0.25;
        const auto pinSetting=gSavedSettings.getString("UINewTopPins");
        if(pinSetting!=s->pinSetting || s->pinIndexSize!=s->index.size())
        {
            s->pinSetting=pinSetting; s->pinIndexSize=s->index.size();
            s->pinIDs=ssnewui::menuPinIDs(pinSetting); s->pins.clear(); s->pinEntries.clear();
            // Each pin with its icon and its name (decision 1, rule 10.6); an icon only from the
            // boards' set (NewUI_*): a pin without one shows its name alone.
            for(const auto& id:s->pinIDs)
            {
                // a toolbar command moved to the top bar (the pin model): its name and the set's icon
                BarPin command;
                if (SSNewUITools::instance().describe(id, command.label, command.icon))
                {
                    command.id = id;
                    s->pins.push_back(std::move(command));
                    LLCommandIndex::Entry none;
                    none.id = id;
                    s->pinEntries.push_back(std::move(none));
                    continue;
                }
                const auto* entry=s->index.findEntry(id);
                if (!entry)
                    continue;
                BarPin pin;
                pin.id     = entry->id;
                pin.label  = entry->label;
                // (its own drawing in the set, a pinned menu item's included, else the index's; else its name alone)
                const char*       own  = ssicons::forEntry(entry->id.c_str(), (entry->target.empty() ? entry->menuDestination : entry->target).c_str());
                const std::string icon = *own ? std::string(own) : entry->icon;
                pin.icon   = icon.rfind("NewUI_", 0) == 0 ? "llimage(" + icon + " solid)" : std::string();
                s->pins.push_back(std::move(pin));
                s->pinEntries.push_back(*entry);
            }
            refreshPinsView(s, true); markChanged();
        }
        const std::string loc = currentLocation();
        if (loc != s->location)
        {
            s->location = loc;
            s->barModel.DirtyVariable("location");
            markChanged();
        }
    }
    // The floaters' structure, a few XUI files per frame until complete (fixed cost).
    if (!s->index.structureComplete())
    {
        s->index.tick();
        if (s->index.structureComplete())
            LL_INFOS("RmlUi") << "New interface: command index complete, " << s->index.size() << " entries ("
                              << s->index.structureSize() << " panels and settings)" << LL_ENDL;
    }
    LLCommandIndex::tickHighlights();
    // Re-run the query when it changes, and (at most 4x a second) while the index is still growing.
    if (s->open && (s->query != s->lastQuery || (s->indexedSize != s->index.size() && now >= s->nextRequery)))
    {
        s->indexedSize = s->index.size();
        s->nextRequery = now + 0.25;
        requery(s);
    }

    // The native windows (task 18: with the new interface). A classic view that took the keyboard (a floater
    // clicked, the chat bar) takes the active window's keys away. Caret blinking is driven by RmlUi's
    // GetNextUpdateDelay() in ssrmluihost.cpp instead of forcing per-frame captures.
    if (SSNewUIWindows::instance().active())
    {
        LLFocusableElement* focus = gFocusMgr.getKeyboardFocus();
        if (focus && focus != s->input && !ssnewuiout::ownsKeyboard(focus)) // (a window out in its own typing keeps active)
            SSNewUIWindows::instance().deactivate();
        // What docked panels keep clear of (task 17a, rules 2.4, 7.13): the pin bars out for good, the
        // folded bars' tabs, the Stand up pill, and the top bar (with its status row) at the bottom
        // edge; at the top the windows' screen already starts under it.
        {
            std::vector<sswin::Clear> clear;
            if (SSNewUITools::instance().active())
                clear = SSNewUITools::instance().keepClear();
            if (s->atBottom)
            {
                const float barTop = float(fit.statusBelow ? top - kBarDp - kBarGapDp : top) - float(topGap);
                const float rootW_f = float(rootW);
                clear.push_back({ { 0.f, barTop, rootW_f, std::max(1.f, float(rootH) - barTop) }, sswin::Side::Bottom });
            }
            bool clearSame = clear.size() == s->lastClear.size();
            for (size_t i = 0; clearSame && i < clear.size(); ++i)
                clearSame = clear[i].side == s->lastClear[i].side && clear[i].r == s->lastClear[i].r;
            if (!clearSame)
            {
                s->lastClear = clear;
                SSNewUIWindows::instance().setKeepClear(clear);
            }
        }
        if (SSNewUIWindows::instance().sync(density, s->glassApplied))
            markChanged();
        if (s->input)
            s->input->autoscrollTick();
        // A window may request focus after its data-if input becomes visible. Mouse-down
        // has already finished, so adopt that field here without stealing classic/modal focus.
        if (s->input && !s->open && !gFocusMgr.getKeyboardFocus())
            if (auto* field = s->input->windowField(); field && field->IsVisible(true))
                if (auto* owner = SSNewUIWindows::instance().windowOf(field); owner && owner == SSNewUIWindows::instance().activeWindow())
                    gFocusMgr.setKeyboardFocus(s->input);
        // #703 Own window: the same for the active window out in its own OS window (its carrier takes the keyboard)
        if (s->input && !s->open && !gFocusMgr.getKeyboardFocus())
            if (SSNewUIWindow* a = SSNewUIWindows::instance().activeWindow(); a && a->mAux)
                if (Rml::Element* field = ssnewuiout::focusedField(a); field && field->IsVisible(true))
                    ssnewuiout::adoptField(a);
        // A window's field drawn focused (its ring) is the one the keys go to: one left with the RmlUi focus
        // while the keyboard went elsewhere (the world, a classic floater, an inactive window) lets it go,
        // so a field that looks ready to type is.
        if (s->input && gFocusMgr.getKeyboardFocus() != s->input)
            if (Rml::Element* field = s->input->windowField(); field && SSNewUIWindows::instance().windowOf(field))
            {
                ssnewui::leaveField(field);
                markChanged();
            }
    }
    // The stream beside the Chat panel (after the windows: it follows the panel's place).
    if (SSNewUIStream::instance().active() && SSNewUIStream::instance().sync())
        markChanged();
    if (SSNewUIConfirm::instance().active() && SSNewUIConfirm::instance().sync())
    {
        markChanged();
        SSNewUIWindows::instance().repaintContext(SSNewUIConfirm::instance().context()); // (asked by a window out in its own)
    }

    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}

bool SSNewUI::takeLiveChanged()
{
    if (!gState)
        return false;
    const bool changed  = gState->liveChanged;
    gState->liveChanged = false;
    return changed;
}

bool SSNewUI::modalOverlayOpen() const
{
    return gState && (gState->open || SSNewUIConfirm::instance().isBlocking());
}

void SSNewUI::openPinPalette(int edge)
{
    if (!gState || sAbandoned || !inWorld()) // (#703: nothing of the new interface before login)
        return;
    closePalette(); // (resets the pin mode)
    gState->pinEdge = std::clamp(edge, 0, 3);
    openPalette(); // its rows and prompt in that bar's pin mode
}

void SSNewUI::togglePalette()
{
    // (the RmlUi host failed: no RmlUi call; #703: nothing of the new interface before login)
    if (!gState || sAbandoned || !inWorld())
        return;
    if (gState->open)
        closePalette();
    else
        openPalette();
}

bool SSNewUI::handleFieldCommandKey(KEY key, MASK mask)
{
    if (sAbandoned || !(mask & (MASK_CONTROL | MASK_ALT)) || LLModalDialog::anyShown() || SSNewUIConfirm::instance().isBlocking())
        return false; // (a modal card holds the keys)
    // #703 Own window: a field of a window out in its own OS window types: its window's command keys, then its edit keys
    if (ssnewuiout::ownsKeyboard(gFocusMgr.getKeyboardFocus()))
        return ssnewuiout::commandKey(key, mask);
    State* s = gState;
    if (!s || !s->input || gFocusMgr.getKeyboardFocus() != s->input)
        return false;
    Rml::Element*  field = s->input->focusedField();
    SSNewUIWindow* w     = field ? SSNewUIWindows::instance().windowOf(field) : nullptr;
    if (w && w->onCommandKey(key, mask))
    {
        markChanged();
        return true;
    }
    return s->input->fieldEditKey(key, mask); // (any typing field's, a window's or the bar's)
}

bool SSNewUI::handleWindowKey(KEY key, MASK mask)
{
    if (sAbandoned)
        return false; // (the RmlUi host failed: the keys are the classic ones, no RmlUi call)
    // Esc while a pin or a bar is dragged: nothing moves (task 11), whatever has the keyboard.
    if (key == KEY_ESCAPE && SSNewUITools::instance().cancelDrag()) { markChanged(); return true; }
    // Esc while a panel is moved or resized: back where it was (task 17a).
    if (key == KEY_ESCAPE && SSNewUIWindows::instance().cancelDrag()) { markChanged(); return true; }
    // Esc while wheel-click scrolling: it stops.
    if (key == KEY_ESCAPE && gState && gState->input && gState->input->escAutoscroll()) return true;
    // A classic modal dialog is up (final A-M4): its keys are its own (Esc cancels it), not the person
    // card's, the menus' or the place field's under it.
    if (LLModalDialog::anyShown())
        return false;
    // A modal question of ours asks: Enter is its default button, Esc its cancel button, its field's editing
    // keys go on to the field (and a dialog that records keys gets them); nothing under it takes a key.
    if (SSNewUIConfirm::instance().isBlocking())
    {
        if (!SSNewUIConfirm::instance().handleKey(key, mask))
            return false;
        markChanged();
        return true;
    }
    // #703 task 20: Esc closes the person card or menu first, whatever has the keyboard (it never took it).
    if (SSNewUIPerson::instance().handleKey(key, mask)) { markChanged(); return true; }
    if (SSNewUIWorldMenu::instance().handleKey(key, mask)) { markChanged(); return true; } // #703 decision 14: Esc
    const bool context = SSNewUIMenus::instance().contextOpen();
    if (SSNewUIMenus::instance().handleKey(key,mask)) { markChanged(); return true; }
    if (!gFocusMgr.getKeyboardFocus() && SSNewUIStatus::handleKey(key, mask)) { markChanged(); return true; } // #703 decision 15: Esc
    State* s = gState;
    // Esc while the Edit window's Create is on and nothing types (the world has the keyboard, or a window does
    // without a field): Create ends, back to the tool before it
    if (key == KEY_ESCAPE && mask == MASK_NONE && (!gFocusMgr.getKeyboardFocus() || (s && gFocusMgr.getKeyboardFocus() == s->input && !s->input->focusedField())) &&
        ssNewUIEditLeaveCreate())
    {
        markChanged();
        return true;
    }
    if (context && s)
    {
        markChanged();
        if (gFocusMgr.getKeyboardFocus() == s->input && !s->input->focusedField())
            gFocusMgr.setKeyboardFocus(nullptr); // (the menu's right press took it)
    }
    // the place list's keys only while its field types (final A-I1, A-M8): a native window's field or a
    // dialog card's text box typing keeps Enter, the arrows and Esc
    if (s && SSNewUIPlace::instance().typing() && SSNewUIPlace::instance().key(key, mask)) { markChanged(); return true; }
    if (!s || s->open || !SSNewUIWindows::instance().active())
        return false;
    // A window's text field the window focused itself (a conversation picked, the Chat panel opened)
    // has the caret but not the keyboard: Esc lets it and its window go, as Esc in a field typing does,
    // and never closes the window (classic chat: Esc leaves the field, the floater stays).
    // (#703 Own window: the active window out in its own OS window, its own context's field)
    auto caretField = [s]() -> Rml::Element*
    {
        Rml::Element* field = s->input->focusedField();
        if (field && SSNewUIWindows::instance().windowOf(field))
            return field;
        SSNewUIWindow* a = SSNewUIWindows::instance().activeWindow();
        return a && a->mAux ? ssnewuiout::focusedField(a) : nullptr;
    };
    if (key == KEY_ESCAPE && !gFocusMgr.getKeyboardFocus() && s->input)
        if (Rml::Element* field = caretField(); field && SSNewUIWindows::instance().windowOf(field))
        {
            // its open menu first (rule 2.7: one level per Esc; final review I3)
            if (SSNewUIWindow* w = SSNewUIWindows::instance().windowOf(field); w->menuOpen())
            {
                w->backOutMenu(); // (one level: a submenu first)
                markChanged();
                return true;
            }
            if (SSNewUIWindow* w = SSNewUIWindows::instance().windowOf(field); w->popoverOpen())
            {
                w->closePopover(); // then a popover of its own (Chat's emoji picker, its suggestions)
                markChanged();
                return true;
            }
            if (SSNewUIWindows::instance().clearSearchField(field)) // then a typed search empties (as the main ladder)
            {
                markChanged();
                return true;
            }
            ssnewui::leaveField(field);
            SSNewUIWindows::instance().deactivate();
            markChanged();
            return true;
        }
    // A field typing (the input view has the keyboard) or a classic view with the keyboard: theirs.
    if (gFocusMgr.getKeyboardFocus())
        return false;
    if (!SSNewUIWindows::instance().handleKey(key, mask, nullptr))
    {
        // Ctrl+F the active panel did not take: the Chat panel under the pointer finds in its conversation
        if (SLKeyCommands::instance().matches("chat_search", key, mask) && ssNewUIChatFindUnderPointer())
        {
            markChanged();
            return true;
        }
        return false;
    }
    markChanged();
    return true;
}

void SSNewUI::markOverlay()
{
    if (sAbandoned)
        return; // (the RmlUi host failed: no layer of ours, no RmlUi call)
    markLayer(); // no-op when the menu holder already placed it this frame
}

LLCommandIndex* SSNewUI::commandIndex() {return gState ? &gState->index : nullptr;}
bool SSNewUI::toggleCommandPin(const std::string& id)
{
    try
    {
        if(!gState || sAbandoned || !gState->index.findEntry(id)) return false;
        // In world the pin model has every bar (ssnewuitools.h): unpinned wherever it is, or pinned
        // where the surface pins (the top bar, or the bar whose Add slot opened it).
        if (SSNewUITools::instance().active() && LLStartUp::getStartupState() >= STATE_STARTED)
        {
            const bool done = SSNewUITools::instance().togglePin(id, gState->open ? gState->pinEdge : 0);
            if (done)
                markChanged();
            return done;
        }
        auto ids=ssnewui::menuPinIDs(gSavedSettings.getString("UINewTopPins"));
        const auto found=std::find(ids.begin(),ids.end(),id);
        if(found!=ids.end()) ids.erase(found);
        else if(ids.size()<8 && id.size()<=512 && id.find('\n')==std::string::npos) ids.push_back(id);
        else return false;
        gSavedSettings.setString("UINewTopPins",ssnewui::encodeMenuPins(ids)); markChanged(); return true;
    }
    catch(const std::bad_alloc&) {return false;}
}

// #1072 (ssnewuitextentry.h)
std::string ssnewuitext::fieldValue(const Rml::Element* field)
{
    // (an <input> / <textarea>: GetValue is not const in RmlUi, and reads nothing it changes)
    if (auto* control = dynamic_cast<Rml::ElementFormControl*>(const_cast<Rml::Element*>(field)))
        return control->GetValue();
    return {};
}

bool ssnewuitext::clearField(Rml::Element* field)
{
    auto* control = dynamic_cast<Rml::ElementFormControl*>(field);
    if (!control)
        return false;
    control->SetValue(Rml::String());
    return true;
}

LLRect ssnewuitext::fieldScreenRect(const Rml::Element* field, float density)
{
    Rml::Context* context = field ? field->GetContext() : nullptr;
    if (!context || !std::isfinite(density) || density <= 0.f)
        return {};
    Rml::Element*       e    = const_cast<Rml::Element*>(field); // (RmlUi's getters are not const; they read only)
    const Rml::Vector2f at   = e->GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f size = e->GetBox().GetSize(Rml::BoxArea::Border);
    const float         h    = float(context->GetDimensions().y);
    // RmlUi: pixels from the top left; the root view: UI units from the bottom left
    return LLRect(S32(std::floor(at.x / density)), S32(std::ceil((h - at.y) / density)), S32(std::ceil((at.x + size.x) / density)),
                  S32(std::floor((h - at.y - size.y) / density)));
}

// The place chip clicked or Alt+L (task 22, decision 1.1): the field in the chip's place, the name
// selected; the Menu and the command surface close. Nothing while RLVa hides the location.
bool SSNewUI::takeKeyboard(Rml::Element* field)
{
    State* s = gState;
    if (!s || sAbandoned || !s->input || !field || !field->IsVisible(true) || LLModalDialog::anyShown())
        return false;
    if (field->GetContext() != s->context)
        return ssnewuiout::takeKeyboard(field); // #703 a field of a window out in its own: its carrier types
    field->Focus();
    gFocusMgr.setKeyboardFocus(s->input);
    s->input->applyTextInput(); // (held already: onFocusReceived does not run again for the new field)
    markChanged();
    return gFocusMgr.getKeyboardFocus() == s->input;
}

bool SSNewUI::hasKeyboard(const Rml::Element* field) const
{
    const State* s = gState;
    if (s && field && s->context && field->GetContext() != s->context)
        return ssnewuiout::hasKeyboard(field); // #703 out in its own window: its carrier's
    return s && field && s->input && s->context && gFocusMgr.getKeyboardFocus() == s->input && s->context->GetFocusElement() == field;
}

SSNewUIKeepKeyboard::SSNewUIKeepKeyboard()
{
    ++sKeepKeyboardDepth;
    LLView* prior = dynamic_cast<LLView*>(gFocusMgr.getKeyboardFocus());
    mHad = gFocusMgr.getKeyboardFocus() != nullptr;
    mOurs = prior && gState && prior == gState->input;
    if (prior)
        mPrior = prior->getHandle();
}

// (asked from the input view's onFocusLost: LLFocusMgr already names the new focus)
bool SSNewUIKeepKeyboard::deferBlur()
{
    if (sKeepKeyboardDepth <= 0)
        return false;
    // Taken by a hidden control only: none (our own code letting go) or a visible view (a tool a user action
    // opened) is the field letting go as usual.
    LLView* now = dynamic_cast<LLView*>(gFocusMgr.getKeyboardFocus());
    if (!now || now->isInVisibleChain())
        return false;
    sKeepKeyboardTaken = true;
    return true;
}

SSNewUIKeepKeyboard::~SSNewUIKeepKeyboard()
{
    if (--sKeepKeyboardDepth > 0)
        return;
    const bool taken   = sKeepKeyboardTaken;
    sKeepKeyboardTaken = false;
    State* s = gState;
    LLFocusableElement* focus = gFocusMgr.getKeyboardFocus();
    LLView*             now   = dynamic_cast<LLView*>(focus);
    // A visible view that has the keyboard now keeps it; so does the one that had it.
    const bool stray = (!focus || (now && !now->isInVisibleChain())) && (!mHad || now != mPrior.get());
    if (mOurs)
    {
        if (!s || !s->input || sAbandoned)
            return;
        Rml::Element* field = s->input->focusedField();
        if (taken && stray && field && field->IsVisible(true))
            gFocusMgr.setKeyboardFocus(s->input); // its onFocusReceived turns the window's text input back on
        // Not given back (a visible view has it, or a locked focus refused it): the field lets go as on a press elsewhere.
        if (taken && gFocusMgr.getKeyboardFocus() != s->input)
        {
            if (Rml::Element* typing = s->input->windowField())
                ssnewui::leaveField(typing);
            if (s->open)
                closePalette(); // (as the input view's onFocusLost does)
        }
        if (taken)
            markChanged();
        return;
    }
    if (!stray)
        return;
    LLView* prior = mPrior.get();
    if (mHad && prior && prior->isInVisibleChain())
        gFocusMgr.setKeyboardFocus(prior); // a classic field typed in before keeps typing
    else if (!mHad && focus)
        gFocusMgr.setKeyboardFocus(nullptr); // a hidden control holding it would block the world's keys
}

void SSNewUI::releaseClassicKeyboard()
{
    State* s = gState;
    if (!s || sAbandoned || !s->input || LLModalDialog::anyShown())
        return;
    if (LLFocusableElement* focus = gFocusMgr.getKeyboardFocus(); focus && focus != s->input)
        gFocusMgr.setKeyboardFocus(nullptr);
}

void SSNewUI::openPlaceField()
{
    State* s = gState;
    if (!s || sAbandoned || !s->bar || SSNewUIPlace::instance().isOpen())
        return;
    // not before login (final A-I2): the teleport history read on open has no account's path yet, and
    // made now it would outlive the login and overwrite the account's teleport_history.txt
    if (LLStartUp::getStartupState() < STATE_STARTED)
        return;
    // only while the chip can be seen (review m13): not with the interface hidden, in mouselook, or while
    // the bar is not shown
    Rml::Element* chip = s->bar->GetElementById("place");
    if (!gPipeline.hasRenderDebugFeatureMask(LLPipeline::RENDER_DEBUG_FEATURE_UI) || gAgentCamera.cameraMouselook() || !s->bar->IsVisible() ||
        !chip || !chip->IsVisible(true))
        return;
    SSNewUIMenus::instance().close();
    closePalette();
    if (SSNewUIPlace::instance().open(currentLocation()) && s->input)
        gFocusMgr.setKeyboardFocus(s->input);
    markChanged();
}

void SSNewUI::toggleMenu()
{
    State* s=gState;
    if(!s || sAbandoned || !s->bar) return; // (the RmlUi host failed: no RmlUi call)
    if(!inWorld()) return; // (#703: nothing of the new interface before login)
    closePalette(); SSNewUIPlace::instance().close();
    // Board 3: under the top bar's left pill, its left edge 4 dp in from the pill's, 3 dp below it
    // (above it while the bar is at the bottom edge).
    const float dp=s->context->GetDensityIndependentPixelRatio();
    Rml::Element* pill=s->bar->GetElementById("left");
    if(!pill) pill=s->bar->GetElementById("hamburger");
    int left=8, edge=kBarDp+6;
    if(pill && dp>0.f)
    {
        const float rootHeight=float(s->context->GetDimensions().y)/dp;
        left=std::max(4,int(pill->GetAbsoluteLeft()/dp)+4);
        edge=s->atBottom ? int(rootHeight-pill->GetAbsoluteTop()/dp)+3 : int((pill->GetAbsoluteTop()+pill->GetOffsetHeight())/dp)+3;
    }
    SSNewUIMenus::instance().toggleMain(left,edge,s->atBottom);
    gFocusMgr.setKeyboardFocus(s->input); markChanged();
}
