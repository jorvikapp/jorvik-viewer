// #703 Photo Studio's two marks over the world (decision 31, boards 37 to 37c), both small windows of the framework
// (ssnewuiwindow.h) that go with a toggle of the window (or of camera mode's band):
//  - the Scopes card: a movable card with each pane's scope picker, its plot and "Crushed x% . Blown y%". It is a view over
//    the shared Scopes page (slphotostudioscopespage.h): the page measures the picture while the card shows and draws the
//    plots, the card puts them in <psplot> (slphotostudioplot.h);
//  - Compare's seam: the handle and the two labels ("Still, <time>" and "Now") on the world, over the wipe the renderer
//    draws (RenderReferenceWipeMode / RenderReferenceWipePosition). Fixed white with a dark edge (rule 10.5), so it reads on
//    any picture; a mark of the interface, never in the photo (the snapshot has none of the interface).
#include "llviewerprecompiledheaders.h"

#include "ssnewui.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuipartsbind.h"

#include "slphotostudioplot.h"
#include "slphotostudioscopespage.h"
#include "slscopedata.h"

#include "llapp.h"
#include "llcallbacklist.h"
#include "llui.h"
#include "llview.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "pipeline.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <ctime>
#include <memory>

namespace
{
constexpr char kScopesKind[] = "photo_scopes";
constexpr char kSeamKind[]   = "photo_seam";

// ---- the Scopes card ----
struct Pane
{
    std::string label, fid;
    bool operator==(const Pane& o) const { return label == o.label && fid == o.fid; }
};

constexpr const char* kScopesRml = R"rml(<rml><head><title>photoscopes</title><style>
#scbody { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; padding: 8dp 10dp 10dp 10dp; gap: 8dp; }
.scpane { display: flex; flex-direction: column; flex: 1 1 0; min-height: 70dp; gap: 4dp; }
.scpane psplot { display: block; flex: 1 1 0; min-height: 50dp; }
.scpane .dd { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 24dp; height: 24dp; box-sizing: border-box; padding: 0 8dp;
              border: 1dp $border; background-color: $field; border-radius: 6dp; color: $text; cursor: pointer; white-space: nowrap; }
.scpane .dd:hover { border-color: $borderStrong; }
.scpane .dd .t { flex: 1 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.scpane .dd .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.scread { flex: 0 0 auto; color: $muted; font-size: $fontCaption; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
</style></head><body class="window"><div data-model="photoscopes" class="wframe"><whead/>
<div id="scbody" class="wbody">
  <div class="scpane" data-for="pn : panes">
    <div class="dd wmenukeep" title="Which scope this pane shows" data-event-mousedown="scev('mode', it_index)"><span class="t">{{pn.label}}</span><div class="cv"></div></div>
    <psplot data-attr-id="pn.fid"></psplot>
  </div>
  <div class="scread" title="Share of the picture's pixels sitting exactly on black (crushed) or white (blown) in their worst channel">{{readout}}</div>
</div>
<wgrip/></div></body></rml>)rml";

struct ScopesView
{
    std::vector<Pane> panes;
    std::string       readout;
};

class ScopesWindow final : public SSNewUIWindow
{
public:
    ScopesWindow() { mPage = std::make_unique<SLPhotoStudioScopesPage>(); } // (the renderer samples while it lives)
    ~ScopesWindow() override
    {
        if (mPage)
            mPage->hidden();
    }

    const char* rml() const override { return kScopesRml; }
    const char* model() const override { return "photoscopes"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (auto s = m.RegisterStruct<Pane>())
        {
            s.RegisterMember("label", &Pane::label);
            s.RegisterMember("fid", &Pane::fid);
        }
        m.RegisterArray<std::vector<Pane>>();
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.onLeft("mode", [this](Rml::Event& e, const ssparts::EvArgs& a) { modeMenu(a.num(0), e.GetCurrentElement()); });
        bool ok = bool(m.Bind("panes", &mV.panes));
        ok &= bool(m.Bind("readout", &mV.readout));
        ok &= ssparts::bindEvent(m, "scev", mEvents.dispatcher());
        return ok;
    }

    bool sync(F64 now) override
    {
        setTitle("Scopes");
        mPage->rows(mRows);
        std::vector<Pane> panes;
        mSlots.clear();
        for (int r = 0; r < int(mRows.size()); ++r)
            for (int w = 0; w < int(mRows[size_t(r)].w.size()); ++w)
                if (mRows[size_t(r)].w[size_t(w)].kind == slps::W_PLOT)
                {
                    panes.push_back({ mRows[size_t(r)].w[size_t(w)].label, "sc-p" + std::to_string(panes.size()) });
                    mSlots.push_back({ r, w });
                }
        bool changed = false;
        if (panes != mV.panes)
        {
            mV.panes = panes;
            dirty("panes");
            mRetry   = true;
            changed  = true;
        }
        const std::string readout = readoutText();
        if (readout != mV.readout)
        {
            mV.readout = readout;
            dirty("readout");
            changed = true;
        }
        if (mPage->plotsChanged() || mRetry || changed)
            changed = drawPlots() || changed;
        return changed;
    }

    void onClosed() override { mClosed = true; }

private:
    struct Slot { int row, widget; };

    // "Crushed x% . Blown y%": the share on black or on white in the worst channel (the Scopes page's own reading).
    std::string readoutText() const
    {
        const SLScopeData& data = gPipeline.getScopeData();
        if (data.isEmpty())
            return "Measuring...";
        F32 low = 0.f, high = 0.f;
        for (int c = SLScopeData::CH_RED; c <= SLScopeData::CH_BLUE; ++c)
        {
            low  = llmax(low, data.getClippedLow(SLScopeData::EChannel(c)));
            high = llmax(high, data.getClippedHigh(SLScopeData::EChannel(c)));
        }
        return llformat("Crushed %.1f%% \xC2\xB7 Blown %.1f%%", low * 100.f, high * 100.f);
    }

    bool drawPlots()
    {
        mRetry = false;
        if (!doc || !doc->GetContext())
            return false;
        const float dp      = doc->GetContext()->GetDensityIndependentPixelRatio() > 0.f ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        bool        changed = false;
        for (size_t i = 0; i < mSlots.size() && i < mV.panes.size(); ++i)
        {
            auto* p = dynamic_cast<slps::PlotElement*>(doc->GetElementById(mV.panes[i].fid));
            if (!p || p->GetClientWidth() / dp <= 2.f || p->GetClientHeight() / dp <= 2.f)
            {
                mRetry = true; // (not laid out yet)
                continue;
            }
            slps::Mesh mesh;
            if (mPage->plot(mSlots[i].row, mSlots[i].widget, p->GetClientWidth() / dp, p->GetClientHeight() / dp, mesh) && p->setMesh(std::move(mesh)))
                changed = true;
        }
        return changed;
    }

    // The pane's scope picker: the page's own menu for a right press on it, its checked row the one shown.
    void modeMenu(int index, Rml::Element* at)
    {
        if (index < 0 || index >= int(mSlots.size()) || !doc || !at)
            return;
        const Slot s = mSlots[size_t(index)];
        slps::Action press;
        press.act    = slps::A_POINTER;
        press.row    = s.row;
        press.widget = s.widget;
        press.phase  = slps::PH_RIGHT;
        mPage->act(press);
        slps::Page::Menu menu;
        if (!mPage->contextMenu(menu) || menu.items.empty())
            return;
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(menu.items.size()); ++i)
        {
            ssparts::MenuRow m;
            m.label = menu.items[size_t(i)];
            m.check = true;
            m.on    = i < int(menu.checked.size()) && menu.checked[size_t(i)];
            m.run   = [this, s, i]()
            {
                slps::Action a;
                a.act    = slps::A_CHOOSE;
                a.part   = slps::P_MENU;
                a.row    = s.row;
                a.widget = s.widget;
                a.index  = i;
                mPage->act(a);
            };
            rows.push_back(std::move(m));
        }
        const float r = doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        showMenu(std::move(rows), (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r,
                 (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f, {}, std::max(180.f, at->GetOffsetWidth() / r));
    }

    std::unique_ptr<SLPhotoStudioScopesPage> mPage;
    std::vector<slps::Row>                   mRows;
    std::vector<Slot>                        mSlots;
    ScopesView                               mV;
    ssparts::Events                          mEvents;
    bool                                     mRetry = false, mClosed = false;
};

// ---- Compare's seam ----
struct SeamView
{
    bool        on = false;      // the wipe is showing
    std::string still, now;      // the labels
    float       lineX = 0.f;     // the line's place in the window, dp
    float       leftEdge = 0.f;  // the "Still" label's right edge from the window's, dp
    float       rightEdge = 0.f; // the "Now" label's left edge, dp
    float       head = 0.f;      // the handle's top, dp
};

constexpr float kSeamW = 260.f;

constexpr const char* kSeamRml = R"rml(<rml><head><title>photoseam</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; background-color: transparent; pointer-events: none; }
.wframe { position: absolute; left: 0; top: 0; right: 0; bottom: 0; background-color: transparent; border-width: 0; pointer-events: none; }
.sml { position: absolute; top: 0; bottom: 0; width: 4dp; margin-left: -2dp; background-color: rgba(0,0,0,150); pointer-events: none; }
.sml .w { position: absolute; left: 1dp; top: 0; bottom: 0; width: 2dp; background-color: #ffffff; }
.smh { position: absolute; width: 30dp; height: 30dp; margin-left: -15dp; border-radius: 15dp; background-color: #ffffff; border: 2dp rgba(0,0,0,170);
       box-sizing: border-box; pointer-events: auto; cursor: pointer; }
.smh .a { position: absolute; top: 8dp; width: 6dp; height: 6dp; border-top: 2dp #1a1a1a; border-left: 2dp #1a1a1a; }
.smh .a.l { left: 6dp; transform: rotate(-45deg); }
.smh .a.r { right: 6dp; transform: rotate(135deg); }
.smt { position: absolute; top: 14dp; height: 22dp; line-height: 22dp; padding: 0 9dp; border-radius: 11dp; background-color: rgba(0,0,0,150); color: #ffffff;
       font-size: $fontCaption; white-space: nowrap; pointer-events: none; }
</style></head><body><div data-model="photoseam" class="wframe" data-if="on">
<div class="sml" data-style-left="lineX + 'dp'"><div class="w"></div></div>
<div class="smt" data-style-right="leftEdge + 'dp'">{{still}}</div>
<div class="smt" data-style-left="rightEdge + 'dp'">{{now}}</div>
<div class="smh" data-style-left="lineX + 'dp'" data-style-top="head + 'dp'" title="Drag to move the seam" data-event-mousedown="smev('grab')"><div class="a l"></div><div class="a r"></div></div>
</div></body></rml>)rml";

class SeamWindow final : public SSNewUIWindow
{
public:
    SeamWindow()
    {
        std::time_t t = std::time(nullptr);
        char        buf[16] = "";
        std::strftime(buf, sizeof(buf), "%H:%M", std::localtime(&t));
        mV.still = std::string("Still, ") + buf;
        mV.now   = "Now";
    }

    const char* rml() const override { return kSeamRml; }
    const char* model() const override { return "photoseam"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        mEvents.onLeft("grab", [this](Rml::Event&, const ssparts::EvArgs&) { mGrab = true; });
        bool ok = bool(m.Bind("on", &mV.on));
        ok &= bool(m.Bind("still", &mV.still));
        ok &= bool(m.Bind("now", &mV.now));
        ok &= bool(m.Bind("lineX", &mV.lineX));
        ok &= bool(m.Bind("leftEdge", &mV.leftEdge));
        ok &= bool(m.Bind("rightEdge", &mV.rightEdge));
        ok &= bool(m.Bind("head", &mV.head));
        ok &= ssparts::bindEvent(m, "smev", mEvents.dispatcher());
        return ok;
    }

    bool sync(F64 now) override
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        const sswin::Screen screen = windows.screen();
        if (screen.width() <= 0.f)
            return false;
        const bool wipe = gPipeline.hasReferenceStill() && gSavedSettings.getS32("RenderReferenceWipeMode") == 1;
        float      pos  = llclamp(gSavedSettings.getF32("RenderReferenceWipePosition"), 0.f, 1.f);
        if (mGrab)
        {
            if (SSNewUI::leftDown() && LLUI::getInstance()->getRootView())
            {
                const S32 rootW = LLUI::getInstance()->getRootView()->getRect().getWidth();
                if (rootW > 0)
                {
                    pos = llclamp(float(gViewerWindow->getCurrentMouseX()) / float(rootW), 0.02f, 0.98f);
                    gSavedSettings.setF32("RenderReferenceWipePosition", pos);
                }
            }
            else
                mGrab = false;
        }
        // the window is as high as the picture and kSeamW wide, centered on the seam as far as the screen allows; the line is
        // where the seam is in it
        sswin::Rect r;
        r.w = kSeamW;
        r.h = screen.height();
        r.x = screen.left + pos * screen.width() - kSeamW * 0.5f;
        r.y = screen.top;
        if (!mPlaced || r != mLast)
        {
            windows.place(this, r, false);
            mLast   = r;
            mPlaced = true;
        }
        const sswin::Rect at = windows.rectOf(this);
        bool changed = false;
        const auto put = [&](auto& field, const auto& value, const char* name)
        {
            if (field == value)
                return;
            field = value;
            dirty(name);
            changed = true;
        };
        const float lineX = screen.left + pos * screen.width() - at.x;
        put(mV.on, wipe, "on");
        put(mV.lineX, lineX, "lineX");
        put(mV.leftEdge, at.w - lineX + 14.f, "leftEdge");
        put(mV.rightEdge, lineX + 14.f, "rightEdge");
        put(mV.head, at.h * 0.5f - 15.f, "head");
        return changed;
    }

    // Esc or a close ends the comparison too: the wipe has no handle without it.
    void onClosed() override
    {
        if (!LLApp::isExiting() && gSavedSettings.getS32("RenderReferenceWipeMode") != 0)
        {
            gSavedSettings.setS32("RenderReferenceWipeMode", 0);
            gPipeline.clearReferenceStill();
        }
    }

private:
    SeamView        mV;
    ssparts::Events mEvents;
    sswin::Rect     mLast;
    bool            mPlaced = false, mGrab = false;
};

bool open(const char* kind)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    return windows.active() && windows.isOpen(kind);
}
} // namespace

void ssNewUIPhotoScopes(bool on)
{
    doOnIdleOneTime([on]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
            return;
        if (on)
            windows.open(kScopesKind);
        else if (SSNewUIWindow* w = windows.find(kScopesKind))
            windows.close(w);
    });
}

bool ssNewUIPhotoScopesShown() { return open(kScopesKind); }

void ssNewUIPhotoSeam(bool on)
{
    doOnIdleOneTime([on]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
            return;
        if (on)
            windows.open(kSeamKind);
        else if (SSNewUIWindow* w = windows.find(kSeamKind))
            windows.close(w);
    });
}

void ssNewUIRegisterPhotoScopes(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kScopesKind;
    k.title   = "Scopes";
    k.place   = { 40.f, 120.f, 300.f, 330.f };
    k.minW    = 220.f;
    k.minH    = 160.f;
    k.multi   = false;
    k.restore = false; // (the page measures only while the card shows: not reopened at login)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<ScopesWindow>(); };
    windows.registerKind(k);

    SSNewUIWindows::Kind s;
    s.kind    = kSeamKind;
    s.title   = "Compare";
    s.place   = { 0.f, 0.f, kSeamW, 600.f };
    s.minW    = 100.f;
    s.minH    = 100.f;
    s.multi   = false;
    s.restore = false;
    s.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<SeamWindow>(); };
    windows.registerKind(s);
}
