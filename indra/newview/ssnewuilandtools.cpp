// #703 The Land window (decision 30, boards 34 and 34b): classic Edit's land tools (select land, terraform) as a workbench
// on the window framework. It is Edit's other half: build mode stays one (SLBuildMode), opening this window begins it and
// closing it ends it, and the land tools and Edit's tools swap windows when the tool changes (build mode carried over).
// What it reads and sends is the shared land model (sllandedit.h), the calls classic's land panel and brush tool make;
// what is allowed and which actions apply are the shared rules (slbuildrules.h). The brush ring and the selection's
// outline are classic's own land overlay (LLToolBrushLand::render, the parcel overlay): this window draws only the
// label beside the pointer. The document is SSNewUILandToolsDocs::kLandToolsRml, its model ssnewuilandtoolsview.h.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiwindowroute.h"
#include "ssnewuilandtoolsdocs.h"
#include "ssnewuilandtoolsview.h"
#include "ssnewuiavatarnames.h"
#include "ssnewui.h"
#include "ssnewuiavatar.h"

#include "slbuildmode.h"
#include "slbuildrules.h"
#include "sllandedit.h"

#include "llapp.h"
#include "llavatarnamecache.h"
#include "llcachename.h"
#include "llcallbacklist.h"
#include "llfloaterreg.h"
#include "llfloatertools.h"
#include "llkeyboard.h"
#include "lltoolcomp.h"
#include "lltoolmgr.h"
#include "lltoolselectland.h"
#include "llui.h"
#include "llview.h"
#include "llviewerwindow.h"
#include "llfocusmgr.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <cmath>
#include <cstdlib>
#include <memory>

namespace
{
constexpr char kKind[]     = "landtools";
constexpr F64  kReadPeriod = 0.1; // values moved elsewhere (the settings, a classic window) show within this

const char* const kHintBrush  = "Click and hold on the ground to use the brush";
const char* const kHintSelect = "Click a parcel, or drag to select an area; Shift+drag adds";
const char* const kSelectNote = "Subdivide makes the selected area a parcel of its own. Join shows when the selection covers two or more of your parcels; "
                                "Buy land when it is for sale to you.";
const char* const kBrushNote  = "Set height adds a height field when chosen. Revert brings the ground back to the region's saved terrain.";
const char* const kFooterBrush = "Everyone nearby sees each change as it is made";

// A typed number: its digits, the unit and spaces around them ignored; false for anything else.
bool parseNumber(const std::string& text, double& out)
{
    std::string s;
    for (char c : text)
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == ',' || c == 'e' || c == 'E')
            s += c == ',' ? '.' : c;
    if (s.empty())
        return false;
    char* end = nullptr;
    const double v = std::strtod(s.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v))
        return false;
    out = v;
    return true;
}

std::string ownerName(const LLUUID& id, bool group)
{
    std::string name;
    if (id.isNull())
        return name;
    if (group)
    {
        if (gCacheName && !gCacheName->getGroupName(id, name))
            name.clear();
    }
    else
    {
        LLAvatarName av;
        if (LLAvatarNameCache::get(id, &av))
            name = ssnewui::newuiAvatarName(av, ssnewui::newuiShowUsernames());
    }
    return name.empty() ? std::string("\xE2\x80\xA6") : name;
}

bool gPending = false; // an open is queued for the idle loop

class LandToolsWindow;
LandToolsWindow* findLand();

class LandToolsWindow final : public SSNewUIWindow
{
public:
    LandToolsWindow()
    {
        SLBuildMode::setLandOpen(true);
        SLBuildMode::begin();
        mV.modes = { { "Select land", "", false }, { "Terraform", "", false } };
        for (slbuild::Brush b : slbuild::brushes())
            mV.brushes.push_back({ slbuild::brushLabel(b), std::string("llimage(") + slbuild::brushIcon(b) + " solid)", false });
        mV.brushNote = kBrushNote;
        mV.selNote   = kSelectNote;
    }
    ~LandToolsWindow() override
    {
        if (mClosed)
            return;
        SLBuildMode::setLandOpen(false);
        if (!mHandoff && !LLApp::isExiting())
            SLBuildMode::end();
    }

    const char* rml() const override { return SSNewUILandToolsDocs::kLandToolsRml; }
    const char* model() const override { return "landtools"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sslandtools::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        setTitle("Land");
        if (!mHandoff && !SLLandEdit::landToolCurrent())
        {
            // Another tool: while build mode goes on, Edit's window is the one for it (it opens by the per-frame show);
            // else build mode ended elsewhere and this window goes with it.
            if (LLToolMgr::getInstance()->inEdit())
                yield(true);
            else
                yield(false);
            return false;
        }
        if (now >= mNextRead || mRefresh)
        {
            mNextRead = now + kReadPeriod;
            mRefresh  = false;
            refresh();
        }
        placeLabel();
        return false;
    }

    // A size, strength or height still being typed when the window closes (Esc, Ctrl+5, a swap to Edit) commits as its blur would.
    void commitFocused()
    {
        Rml::Context* context = doc ? doc->GetContext() : nullptr;
        Rml::Element* input   = context ? context->GetFocusElement() : nullptr;
        if (!input || input->GetOwnerDocument() != doc || input->GetTagName() != "input")
            return;
        const std::string id = input->GetId();
        if (id == "lt-size" || id == "lt-strength" || id == "lt-height")
            commitField(input);
    }

    void onClosed() override
    {
        commitFocused();
        mClosed = true;
        SLBuildMode::setLandOpen(false);
        if (!mHandoff)
            SLBuildMode::end();
    }

    // The window's own rows in its ... menu: Edit, the other half of the workbench (the Move tool brings its window).
    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        if (!SLBuildMode::nativeRoutes())
            return rows;
        WhereRow r;
        r.label = "Edit";
        r.run   = []()
        {
            if (LLToolset* set = LLToolMgr::getInstance()->getCurrentToolset())
                set->selectTool(LLToolCompTranslate::getInstance());
        };
        rows.push_back(std::move(r));
        return rows;
    }

private:
    // Leaves for Edit's window (carry = build mode goes on) or for good (the window closes and ends build mode).
    void yield(bool carry)
    {
        if (mLeaving)
            return;
        mLeaving = true;
        mHandoff = carry;
        if (carry)
            SSNewUIWindows::instance().quietSwap(this); // (Edit's window takes over: no close and open sounds)
        doOnIdleOneTime([]()
        {
            if (LandToolsWindow* w = findLand())
                SSNewUIWindows::instance().close(w);
        });
    }

    template <typename T> void set(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }

    std::string focusedId() const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetTagName() == "input" ? f->GetId() : std::string();
    }

    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }

    void refresh()
    {
        mState = SLLandEdit::read();
        const SLLandEdit::State& s = mState;
        set(mV.terraform, s.terraform, "terraform");
        std::vector<sslandtools::Seg> modes = mV.modes;
        modes[0].on = s.landTool && !s.terraform;
        modes[1].on = s.landTool && s.terraform;
        set(mV.modes, modes, "modes");
        set(mV.hint, std::string(s.terraform ? kHintBrush : kHintSelect), "hint");
        // the parcel under the brush while terraforming (said nowhere else); a selection's parcel is in its group
        setHeadStatus(s.terraform ? s.brushParcel : std::string());

        // Terraform
        set(mV.allowed, s.terra.allowed, "allowed");
        set(mV.allowLine, s.terra.line, "allowLine");
        set(mV.reasonLine, s.terra.reason, "reasonLine");
        std::vector<sslandtools::Seg> brushes = mV.brushes;
        const std::vector<slbuild::Brush> all = slbuild::brushes();
        for (size_t i = 0; i < brushes.size() && i < all.size(); ++i)
            brushes[i].on = all[i] == s.brush;
        set(mV.brushes, brushes, "brushes");
        set(mV.heightOn, s.brush == slbuild::Brush::SetHeight, "heightOn");
        set(mV.size, float(s.size), "brushSize");
        const float place = float(slbuild::forceToSlider(s.strength));
        if (std::fabs(place - mV.strengthPos) > 1e-4f)
        {
            mV.strengthPos = place;
            dirty("strengthPos");
        }
        if (focusedId() != "lt-size")
            set(mV.sizeText, llformat("%d m", s.size), "sizeText");
        if (focusedId() != "lt-strength")
            set(mV.strengthText, llformat("%.2f", s.strength), "strengthText");
        if (focusedId() != "lt-height")
            set(mV.heightText, llformat("%.2f", s.height), "heightText");

        // Select land
        set(mV.selected, s.selected, "selected");
        set(mV.areaLine, s.selected ? slbuild::areaLine(s.area, s.total) : std::string(), "areaLine");
        set(mV.parcel, s.parcel, "parcel");
        set(mV.owner, s.selected ? ownerName(s.ownerId, s.groupOwned) : std::string(), "owner");
        set(mV.ownerLink, s.selected && s.ownerId.notNull(), "ownerLink");
        set(mV.canSubdivide, s.actions.subdivide, "canSubdivide");
        set(mV.canJoin, s.actions.join, "canJoin");
        set(mV.canBuy, s.actions.buy, "canBuy");
        set(mV.canAbandon, s.actions.abandon, "canAbandon");
        set(mV.showOwners, s.showOwners, "showOwners");
        set(mV.footer, s.terraform ? std::string(kFooterBrush)
                                   : (s.selected ? slbuild::objectsLine(s.objects, s.maxObjects) : std::string()),
            "footer");
    }

    // The label beside the pointer: the brush's (what it does and for how long a hold) over land the parcel lets you
    // change, the dragged area's while select land is dragging. Its place is the window's document in px, as Edit's banner.
    void placeLabel()
    {
        bool        on = false;
        std::string main, sub;
        float       px = 0.f, py = 0.f;
        Rml::Context* context = doc ? doc->GetContext() : nullptr;
        if (context && gViewerWindow)
        {
            const LLCoordGL mouse = gViewerWindow->getCurrentMouse();
            const S32       rootW = LLUI::getInstance()->getRootView()->getRect().getWidth();
            const S32       rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
            const float     density = rootW > 0 ? float(context->GetDimensions().x) / float(rootW) : 1.f;
            px = float(mouse.mX) * density;
            py = float(rootH - mouse.mY) * density;
            const bool inWindow = px >= doc->GetAbsoluteLeft() && px <= doc->GetAbsoluteLeft() + doc->GetOffsetWidth() &&
                                  py >= doc->GetAbsoluteTop() && py <= doc->GetAbsoluteTop() + doc->GetOffsetHeight();
            if (mState.terraform && mState.landTool && mState.terra.allowed && !inWindow)
            {
                if (mouse.mX != mLabelX || mouse.mY != mLabelY) // (the ray only when the pointer moved)
                {
                    mLabelX  = mouse.mX;
                    mLabelY  = mouse.mY;
                    mOnLand  = SLLandEdit::pointerOnLand(mouse.mX, mouse.mY);
                }
                if (mOnLand)
                {
                    on   = true;
                    main = slbuild::brushLabel(mState.brush);
                    sub  = slbuild::brushWorldLabel(mState.size, mState.brush);
                }
            }
            else if (!mState.terraform && mState.landTool && mState.selected && !inWindow &&
                     gFocusMgr.getMouseCapture() == static_cast<LLMouseHandler*>(LLToolSelectLand::getInstance()))
            {
                on   = true;
                main = slbuild::areaLabel(mState.area);
                sub  = slbuild::sizeLabel(mState.width, mState.depth);
            }
        }
        set(mV.labelOn, on, "labelOn");
        if (!on)
            return;
        set(mV.labelMain, main, "labelMain");
        set(mV.labelSub, sub, "labelSub");
        const float r = ratio();
        const int   x = int(std::lround(px + 16.f * r - doc->GetAbsoluteLeft()));
        const int   y = int(std::lround(py - 40.f * r - doc->GetAbsoluteTop()));
        set(mV.labelX, llformat("%dpx", x), "labelX");
        set(mV.labelY, llformat("%dpx", y), "labelY");
    }

    void commitField(Rml::Element* input)
    {
        if (!input)
            return;
        const std::string id   = input->GetId();
        const std::string text = input->GetAttribute<Rml::String>("value", "");
        double            value = 0;
        if (text != mShownText && parseNumber(text, value))
        {
            if (id == "lt-size")
                SLLandEdit::setSize(int(std::lround(value)));
            else if (id == "lt-strength")
                SLLandEdit::setStrength(float(value));
            else if (id == "lt-height")
                SLLandEdit::setHeight(float(value));
        }
        mShownText = text;
        mRefresh   = true;
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {});
        mEvents.onLeft("mode", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            SLLandEdit::selectTool(a.num(0) == 1);
            mRefresh = true;
        });
        mEvents.onLeft("brush", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::vector<slbuild::Brush> all = slbuild::brushes();
            const int i = a.num(0);
            if (i < 0 || size_t(i) >= all.size())
                return;   // (the stroke is what a refusing parcel stops, not the choice of brush)
            SLLandEdit::setBrush(all[size_t(i)]);
            mRefresh = true;
        });
        mEvents.onLeft("fold", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            switch (a.num(0))
            {
            case 0: set(mV.brushOpen, !mV.brushOpen, "brushOpen"); break;
            case 1: set(mV.sizeOpen, !mV.sizeOpen, "sizeOpen"); break;
            case 2: set(mV.selOpen, !mV.selOpen, "selOpen"); break;
            case 3: set(mV.ownersOpen, !mV.ownersOpen, "ownersOpen"); break;
            default: break;
            }
        });
        mEvents.on("size", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.empty())
                return;
            const float v = float(slbuild::clampBrushSize(a.real(0, float(mState.size))));
            mV.size = v; // (the slider already shows it)
            SLLandEdit::setSize(int(std::lround(v)));
            mRefresh = true;
        });
        mEvents.on("strength", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.empty())
                return;
            const float place = llclamp(a.real(0, mV.strengthPos), 0.f, 1.f);
            mV.strengthPos = place;
            SLLandEdit::setStrength(float(slbuild::sliderToForce(place)));
            mRefresh = true;
        });
        mEvents.on("focus", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            Rml::Element* input = e.GetTargetElement();
            mShownText = input ? input->GetAttribute<Rml::String>("value", "") : std::string();
        });
        mEvents.on("field", [this](Rml::Event& e, const ssparts::EvArgs&) { commitField(e.GetTargetElement()); });
        mEvents.onLeft("owner", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mState.selected && mState.ownerId.notNull())
                SLLandEdit::showOwner(mState.ownerId, mState.groupOwned);
        });
        mEvents.onLeft("parcel", [this](Rml::Event&, const ssparts::EvArgs&) { SLLandEdit::aboutLand(); });
        mEvents.onLeft("about", [this](Rml::Event&, const ssparts::EvArgs&) { SLLandEdit::aboutLand(); });
        // Each asks first where classic does (its own question); one that no longer applies sends nothing
        mEvents.onLeft("subdivide", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mState.actions.subdivide)
                SLLandEdit::subdivide();
        });
        mEvents.onLeft("join", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mState.actions.join)
                SLLandEdit::join();
        });
        mEvents.onLeft("buy", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mState.actions.buy)
                SLLandEdit::buy();
        });
        mEvents.onLeft("abandon", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mState.actions.abandon)
                SLLandEdit::abandon();
        });
        mEvents.onLeft("owners", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation(); // (the switch in the group's head: not the fold)
            SLLandEdit::setShowOwners(!mState.showOwners);
            mRefresh = true;
        });
    }

    sslandtools::View mV;
    ssparts::Events   mEvents;
    SLLandEdit::State mState;
    std::string       mShownText;
    F64               mNextRead = 0.0;
    S32               mLabelX = -1, mLabelY = -1;
    bool              mOnLand = false;
    bool              mRefresh = true, mClosed = false, mHandoff = false, mLeaving = false;
};

LandToolsWindow* findLand()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (LandToolsWindow* l = dynamic_cast<LandToolsWindow*>(w))
                return l;
    return nullptr;
}

bool classicShown() { return gFloaterTools && gFloaterTools->getVisible(); }

// Every way into the land tools opens this window now: the routing table says so, and classic Edit is not the one open.
bool nativeRoutes()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    return windows.active() && ssroute::opensNative(kKind, windows.routeState()) && !classicShown();
}

void openNow()
{
    if (!gPending) // (closed or left before it opened)
        return;
    gPending = false;
    if (!nativeRoutes() || !SLLandEdit::landToolCurrent())
    {
        LL_INFOS("BuildMode") << "Land window not opened: routes " << nativeRoutes() << ", land tool " << SLLandEdit::landToolCurrent() << LL_ENDL;
        return;
    }
    if (!SSNewUIWindows::instance().open(kKind))
        LL_WARNS("BuildMode") << "Land window did not open (the window host refused it)" << LL_ENDL;
}

void openNative(const std::string&)
{
    if (findLand() || gPending)
        return;
    gPending = true;
    doOnIdleOneTime([]() { openNow(); });
}

void closeNative()
{
    gPending = false;
    if (LandToolsWindow* w = findLand())
        SSNewUIWindows::instance().close(w);
}
} // namespace

bool ssNewUIIsLandTools(const SSNewUIWindow* w) { return w && w->kind == kKind; }

void ssNewUIRegisterLandTools(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Land";
    k.place   = { -12.f, 40.f, 400.f, 560.f };
    k.minW    = 360.f;
    k.minH    = 380.f;
    k.multi   = false;
    k.restore = false; // (build mode is not reopened at login)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<LandToolsWindow>(); };
    windows.registerKind(k);

    SLBuildMode::NativeView view;
    view.routes = &nativeRoutes;
    view.open   = &openNative;
    view.close  = &closeNative;
    SLBuildMode::setLandView(view);
}
