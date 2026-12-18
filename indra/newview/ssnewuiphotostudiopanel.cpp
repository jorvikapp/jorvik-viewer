// #703 Photo Studio's contents (ssnewuiphotostudiopanel.h; decision 31, boards 37 to 37c): a view over the shared core
// (slphotostudio.h: undo, the looks, the day cycle hold, the white balance pick) and the shared catalog
// (slphotostudiocatalog.h); what a control shows and does is the shared section page's (slphotostudiosectionpage.h, the
// classic panel's logic), what the contents show of it is the rules' (ssnewuiphotostudiorules.h). No window here: the host
// (the window, ssnewuiphotostudio.cpp; later camera mode's band) gives the document, the menus and the owner key.
//
// Built: the look row (Compare takes a still and shows the wipe; its seam is stage 4), the tabs (and a host's own), the
// groups with their switches, rows, changed dots, Reset, pins and More settings, the color wheels and the graphs (drawn by
// the section page's meshes in <psplot>, slphotostudioplot.h), the footer, History.
// Later stages: Find, Compare's seam and the scopes card (4), the Effects tab (5).
#include "llviewerprecompiledheaders.h"

#include "ssnewui.h"
#include "ssnewuiphotostudiopanel.h"
#include "ssnewuiphotostudioview.h"
#include "ssnewuiphotostudiorules.h"
#include "ssnewuicolorpicker.h"
#include "ssnewuiphotowheel.h"
#include "ssnewuiwindowkinds.h"

#include "slcolorwheelmodel.h"
#include "slphotostudio.h"
#include "sscameralightctl.h"
#include "sscameramodel.h"
#include "sscamerapresets.h"
#include "slvideostudio.h"
#include "llfloatercamera.h"
#include "lltrans.h"
#include "slphotostudioplot.h"
#include "slphotostudiocatalog.h"
#include "slphotostudioeffectspage.h"
#include "slphotostudiopage.h"
#include "slphotostudiosectionpage.h"

#include "llpresetsmanager.h"
#include "llui.h"
#include "llview.h"
#include "llsdserialize.h"
#include "lluri.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "pipeline.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <map>
#include <memory>
#include <set>

namespace
{
using namespace slpscat;

constexpr char kPinsSetting[] = "UINewPhotoStudioPins";
constexpr F64  kReadPeriod    = 0.25; // values moved elsewhere (camera mode, a key, a look) show within this
constexpr F64  kTipRest       = 0.3;

// The catalog row each widget is in.
int rowOfWidget(int widget)
{
    static std::vector<int> rows;
    if (rows.empty())
    {
        rows.assign(size_t(kWidgetCount), -1);
        for (int r = 0; r < kRowCount; ++r)
            for (int w = kRows[r].first; w < kRows[r].first + kRows[r].count; ++w)
                rows[size_t(w)] = r;
    }
    return widget >= 0 && widget < kWidgetCount ? rows[size_t(widget)] : -1;
}

// A vector row's setting and part ("vec3_RenderVignetteCenter_1"), as the section page reads it.
bool vecPart(const char* name, std::string& setting, int& part)
{
    const std::string n = name ? name : "";
    if (n.compare(0, 5, "vec3_") != 0 || n.size() < 8)
        return false;
    const size_t us = n.rfind('_');
    if (us == std::string::npos || us <= 5)
        return false;
    setting = n.substr(5, us - 5);
    part    = std::atoi(n.c_str() + us + 1);
    return true;
}

// The setting a widget's dot gives back, or "".
std::string dotKey(int widget)
{
    const Widget& cw = kWidgets[widget];
    std::string setting;
    int part = 0;
    if (vecPart(cw.name, setting, part))
        return setting;
    return cw.control ? std::string(cw.control) : std::string();
}

bool sameValue(const LLSD& a, const LLSD& b, int decimals)
{
    if (a.isArray() || b.isArray())
    {
        if (a.size() != b.size())
            return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (!sameValue(a[i], b[i], decimals))
                return false;
        return true;
    }
    if (a.isReal() || b.isReal())
        return !ssphoto::differs(a.asReal(), b.asReal(), decimals);
    if (a.isBoolean() || b.isBoolean())
        return a.asBoolean() == b.asBoolean();
    if (a.isInteger() || b.isInteger())
        return a.asInteger() == b.asInteger();
    return a.asString() == b.asString();
}

// A wheel's setting in the wheel's own maths (slcolorwheelmodel.h).
SLColorWheelModel wheelOf(const Widget& cw)
{
    SLColorWheelModel model;
    model.configure(cw.centre, cw.minV, cw.maxV, cw.lockMaster);
    model.reset();
    if (LLControlVariable* c = cw.control ? gSavedSettings.getControl(cw.control) : nullptr)
    {
        const LLSD v = c->getValue();
        if (v.isArray() && v.size() >= 3)
            model.setRGB(LLVector3(F32(v[0].asReal()), F32(v[1].asReal()), F32(v[2].asReal())));
    }
    return model;
}

// The tint of a wheel's setting in words ("Blue 13%", "None").
std::string tintOf(const Widget& cw)
{
    const SLColorWheelModel model = wheelOf(cw);
    const float maxSat = model.getMaxSat();
    return ssphoto::tintWords(double(model.getHue()) * 180.0 / double(F_PI), maxSat > 0.f ? double(model.getSat() / maxSat) : 0.0);
}

bool changedFromDefault(const std::string& key, int decimals)
{
    LLControlVariable* c = key.empty() ? nullptr : gSavedSettings.getControl(key);
    return c && !sameValue(c->getValue(), c->getDefault(), decimals);
}

U32 bypassBit(const std::string& part)
{
    if (part == "basic") return LLPipeline::GRADE_BYPASS_BASIC;
    if (part == "primaries") return LLPipeline::GRADE_BYPASS_PRIMARIES;
    if (part == "split") return LLPipeline::GRADE_BYPASS_SPLIT;
    if (part == "lut") return LLPipeline::GRADE_BYPASS_LUT;
    if (part == "curve") return LLPipeline::GRADE_BYPASS_CURVE;
    return 0;
}
constexpr U32 kAllGrading = LLPipeline::GRADE_BYPASS_BASIC | LLPipeline::GRADE_BYPASS_PRIMARIES | LLPipeline::GRADE_BYPASS_SPLIT |
                            LLPipeline::GRADE_BYPASS_LUT | LLPipeline::GRADE_BYPASS_CURVE;

class PhotoStudioPanel final : public SSPhotoStudioPanel
{
public:
    explicit PhotoStudioPanel(Host& host) : mHost(host)
    {
        mPins = ssphoto::decodePins(gSavedSettings.getString(kPinsSetting));
        for (const ssphoto::Tab& t : ssphoto::kTabs)
            mV.tabs.push_back({ t.label, false, ssphoto::tabTip(t.page) });
        mHostTabs = mHost.panelTabs();
        for (const HostTab& t : mHostTabs)
            mV.tabs.push_back({ t.label, false, ssphoto::tabTip(t.id.c_str()) });
        mV.tab = 0;
        for (int i = 0; i < int(mV.tabs.size()); ++i)
            if (tabId(i) == sTabId)
                mV.tab = i; // (the tab last shown, when this host has it)
        buildTab();
    }
    ~PhotoStudioPanel() override
    {
        *mAlive = false;
        if (!mClosed)
            dropPage();
    }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssphotov::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        syncHostTabs();
        bool refreshed = false;
        if (now >= mNextRead || mRefresh)
        {
            mNextRead = now + kReadPeriod;
            mRefresh  = false;
            refresh();
            refreshed = true;
        }
        if (mV.findText != mFindApplied)
            applyFind();
        bool changed = followPlot();
        changed = followGrip() || changed;
        if (refreshed || mPlotRetry || mPlot.line >= 0)
            changed = updatePlots() || changed;
        return syncTip(now) || changed;
    }

    bool onKey(KEY key, MASK mask) override
    {
        SLPhotoStudio* studio = SLPhotoStudio::find();
        if (!studio)
            return false;
        const SLPhotoStudio::Key k = studio->handleKey(key, mask);
        if (k == SLPhotoStudio::Key::Handled)
        {
            mRefresh = true;
            return true;
        }
        if (k == SLPhotoStudio::Key::Find) // Ctrl+F: Find takes the keyboard, its text selected
        {
            Rml::ElementDocument* doc = mHost.panelDocument();
            if (Rml::Element* f = doc ? doc->GetElementById("psfind") : nullptr)
            {
                f->Focus();
                if (auto* input = dynamic_cast<Rml::ElementFormControlInput*>(f))
                    input->Select();
                return true;
            }
        }
        return false;
    }

    void closed() override
    {
        mClosed = true;
        *mAlive = false;
        ssNewUICloseColorPicker(mHost.panelOwner());
        dropPage();
    }

    std::string hostTab() const override { return mV.hostTab; }

private:
    // ---- what the tab shows ----
    struct LineDef
    {
        ssphoto::Line   line;
        ssphoto::Format fmt;
        int             light = -1; // a Lighting row (sscamlight::Id): the personal lighting, not a catalog widget
    };
    struct GroupDef
    {
        std::vector<int>     secs;             // its catalog sections, the first its own (merged groups have more)
        int                  s = -1, adv = -1, sw = -1;
        bool                 light = false;    // the Lighting group: the personal lighting (sscameralightctl.h), not a catalog section
        std::string          name, title, bit; // bit: a grading group's part of the bypass mask
        std::vector<int>     base, extra;      // into mLines
    };

    // The host's own tabs, again: camera mode adds Camera presets while it runs, so a window open across it gains and loses it.
    void syncHostTabs()
    {
        std::vector<HostTab> now = mHost.panelTabs();
        bool same = now.size() == mHostTabs.size();
        for (size_t i = 0; same && i < now.size(); ++i)
            same = now[i].id == mHostTabs[i].id;
        if (same)
            return;
        const std::string shown = tabId(mV.tab);
        mHostTabs = std::move(now);
        mV.tabs.resize(size_t(ssphoto::kTabCount));
        for (const HostTab& t : mHostTabs)
            mV.tabs.push_back({ t.label, false, ssphoto::tabTip(t.id.c_str()) });
        mV.tab = 0;
        for (int i = 0; i < int(mV.tabs.size()); ++i)
            if (tabId(i) == shown)
                mV.tab = i;
        buildTab();
        mHost.panelHostTab(mV.hostTab);
    }

    // ---- camera mode's Camera presets tab: its views, the saved camera setups (sscamerapresets.h), Video Studio ----
    void refreshCamera(bool suggestName)
    {
        set(mV.camView, gSavedSettings.getString("PresetCameraActive"), "camView");
        std::vector<ssphotov::CamSetup> list;
        for (const std::string& name : SSCameraPresets::list())
            list.push_back({ name, name == mCamArmed });
        set(mV.camSetups, list, "camSetups");
        if (!suggestName)
            return;
        for (int i = 1; i < 1000; ++i) // the next free "Setup N"
        {
            LLStringUtil::format_map_t args;
            args["[N]"] = llformat("%d", i);
            const std::string name = LLTrans::getString("CameraModePresetDefault", args);
            bool taken = false;
            for (const ssphotov::CamSetup& c : list)
                taken |= c.label == name;
            if (!taken)
            {
                set(mV.camSetupName, name, "camSetupName");
                break;
            }
        }
    }
    static std::string camMessage(const char* name, const std::string& preset)
    {
        LLStringUtil::format_map_t args;
        args["[NAME]"] = preset;
        return LLTrans::getString(std::string("CameraMode") + name, args);
    }

    // The shared tab's catalog page, or "" on a host tab.
    const char* page() const { return mV.tab >= 0 && mV.tab < ssphoto::kTabCount ? ssphoto::kTabs[mV.tab].page : ""; }
    // A tab's name: its page, or the host tab's id.
    std::string tabId(int t) const
    {
        if (t >= 0 && t < ssphoto::kTabCount)
            return ssphoto::kTabs[t].page;
        const int h = t - ssphoto::kTabCount;
        return h >= 0 && h < int(mHostTabs.size()) ? mHostTabs[size_t(h)].id : std::string();
    }

    // The section pages shown: the tab's, and in Find one for each tab a result is on. Each reads its rows into its own
    // copy; a widget goes to the page of its section.
    struct Scope
    {
        std::unique_ptr<SLPhotoStudioSectionPage> page;
        std::vector<slps::Row>                    rows;
        std::vector<int>                          pageRow; // catalog row -> its row in rows, or -1
    };

    void dropPage()
    {
        if (mEffects)
            mEffects->hidden();
        mEffects.reset();
        mEffRows.clear();
        mGrip.row = -1;
        for (auto& [name, scope] : mScopes)
            if (scope.page)
                scope.page->hidden();
        mScopes.clear();
    }

    // The page `name` (a catalog page) is shown too; false when it has no section page (Effects).
    bool ensureScope(const std::string& name)
    {
        if (mScopes.count(name))
            return true;
        const SLPhotoStudio::SectionDef* def = SLPhotoStudio::pageSection(name);
        if (!def || def->isEffects() || def->isScopes())
            return false;
        mScopes[name].page = std::make_unique<SLPhotoStudioSectionPage>(*def);
        return true;
    }

    // The page a catalog widget is shown by, or null.
    Scope* scopeOf(int widget) const
    {
        static std::vector<int> sectionOf;
        if (sectionOf.empty())
        {
            sectionOf.assign(size_t(kRowCount), -1);
            for (int s = 0; s < kSectionCount; ++s)
                for (int r = kSections[s].firstRow; r < kSections[s].firstRow + kSections[s].rowCount; ++r)
                    sectionOf[size_t(r)] = s;
        }
        const int r = rowOfWidget(widget);
        if (r < 0 || sectionOf[size_t(r)] < 0)
            return nullptr;
        const auto it = mScopes.find(kSections[sectionOf[size_t(r)]].page);
        return it == mScopes.end() || !it->second.page ? nullptr : &it->second;
    }

    void buildTab()
    {
        dropPage();
        mGroups.clear();
        mLines.clear();
        const std::string p = page();
        for (int i = 0; i < int(mV.tabs.size()); ++i)
            mV.tabs[size_t(i)].on = i == mV.tab;
        dirty("tabs");
        dirty("tab");
        set(mV.hostTab, std::string(p.empty() ? tabId(mV.tab) : ""), "hostTab");
        for (const ssphoto::GroupSpec& spec : p.empty() ? std::vector<ssphoto::GroupSpec>() : ssphoto::tabGroups(mV.tab))
        {
            if (spec.sections.empty())
            {
                mGroups.push_back(lightingGroup()); // (Day cycle, Lighting, Haze ...: board 37d)
                continue;
            }
            GroupDef g;
            g.secs  = ssphoto::groupSections(spec);
            const int s = g.secs.front();
            g.s     = s;
            g.adv   = ssphoto::advancedOf(s);
            g.sw    = ssphoto::switchOf(s);
            g.name  = ssphoto::groupName(spec);
            g.title = ssphoto::groupLabel(spec);
            g.bit   = ssphoto::gradingBit(g.sw);
            for (int m : g.secs)
                ensureScope(kSections[m].page);
            for (int which = 0; which < 2; ++which)
                for (int m : g.secs)
                {
                    const int sec = which == 0 ? m : ssphoto::advancedOf(m);
                    if (sec < 0)
                        continue;
                    for (ssphoto::Line& l : ssphoto::linesOf(sec, which == 0 && m != s)) // (a merged section's switch is a row)
                    {
                        LineDef d;
                        d.fmt  = ssphoto::formatOf(l.widgets.front());
                        d.line = std::move(l);
                        (which == 0 ? g.base : g.extra).push_back(int(mLines.size()));
                        mLines.push_back(std::move(d));
                    }
                }
            {
                // board 37e: which rows are on top and in what order, the rest under More settings (mainRows)
                const auto name = [this](int i) { return mLines[size_t(i)].line.widgets.empty() ? "" : kWidgets[mLines[size_t(i)].line.widgets.front()].name; };
                std::vector<int> all(g.base);
                all.insert(all.end(), g.extra.begin(), g.extra.end());
                std::vector<std::string> names;
                for (int i : all)
                    names.push_back(name(i));
                std::vector<size_t> top, more;
                ssphoto::placeRows(ssphoto::groupName(spec), names, g.base.size(), top, more);
                g.base.clear();
                g.extra.clear();
                for (size_t k : top)
                    g.base.push_back(all[k]);
                for (size_t k : more)
                    g.extra.push_back(all[k]);
            }
            if (g.name == "sec_haze") // (Haze horizon and Haze density join the haze: board 37d)
                for (sscamlight::Id id : { sscamlight::Id::HazeHorizon, sscamlight::Id::HazeDensity })
                    g.base.push_back(addLightLine(id));
            mGroups.push_back(std::move(g));
        }
        if (!mOpenByTab.count(p))
            mOpenByTab[p] = ssphoto::firstOpenIn(mV.tab, mPins);
        if (p == "effects")
            ensureEffects();
        set(mV.effectsTab, p == "effects", "effectsTab");
        mFindBase = int(mLines.size());
        mFindApplied = "\x01"; // (Find reads its results again)
        mRefresh = true;
    }

    void dirty(const char* name) { mHost.panelDirty(name); }

    // What a group's Reset puts back: its sections' settings and their More settings'.
    // A group's values for its Reset and its "changed": not its own switch (Reset must not turn the group off) and not the
    // focus lock (a state, shown as the Focus locked pill).
    static std::vector<std::string> groupKeys(const GroupDef& g)
    {
        const std::string own = g.sw >= 0 && kWidgets[g.sw].control ? kWidgets[g.sw].control : "";
        std::vector<std::string> out;
        for (int m : g.secs)
            for (const std::string& k : ssphoto::keysOf(m))
                if (k != own && k != "RenderFocusPointLocked")
                    out.push_back(k);
        return out;
    }

    // ---- Lighting: the personal lighting camera mode's rail uses, one model (sscameralightctl.h) ----
    int addLightLine(sscamlight::Id id, const char* label = nullptr)
    {
        LineDef d;
        d.light = int(id);
        for (size_t i = 0; i < sscamlight::entryCount(); ++i)
            if (sscamlight::entries()[i].id == id)
            {
                d.line.label = label ? label : sscamlight::entries()[i].label;
                d.line.kind  = sscamlight::entries()[i].kind == sscamlight::Kind::Colour ? ssphoto::Kind::Color
                               : sscamlight::entries()[i].kind == sscamlight::Kind::Beacon ? ssphoto::Kind::Switch
                                                                                            : ssphoto::Kind::Slider;
            }
        mLines.push_back(std::move(d));
        return int(mLines.size()) - 1;
    }
    GroupDef lightingGroup()
    {
        using sscamlight::Id;
        GroupDef g;
        g.light = true;
        g.name  = "lighting";
        g.title = "Lighting";
        for (Id id : { Id::Ambient, Id::BlueHorizon, Id::BlueDensity, Id::SunColour, Id::CloudColour, Id::Brightness, Id::SunAzimuth, Id::SunElevation })
            g.base.push_back(addLightLine(id));
        g.base.push_back(addLightLine(Id::CloudCoverage, "Cloud cover"));
        for (Id id : { Id::ProbeAmbiance, Id::SunScale, Id::GlowFocus, Id::GlowSize, Id::StarBrightness, Id::SunBeacon, Id::MoonAzimuth,
                       Id::MoonElevation, Id::MoonBeacon, Id::CloudScale })
            g.extra.push_back(addLightLine(id));
        return g;
    }
    ssphotov::Line lightView(int id, const LineDef& d) const
    {
        const sscamlight::Id lid = sscamlight::Id(d.light);
        ssphotov::Line       v;
        v.id      = id;
        v.label   = d.line.label;
        v.fid     = llformat("ps-v%d", id);
        v.enabled = SSCameraLight::canChange();
        if (!v.enabled)
            v.why = "The region does not let you change the sky";
        v.lit     = mLit == id;
        for (size_t i = 0; i < sscamlight::entryCount(); ++i)
            if (sscamlight::entries()[i].id == lid && sscamlight::entries()[i].tip)
            {
                // camera mode's own cards for the same rows (strings.xml), the ends with a capital as this window's
                const std::string base = std::string("CameraModeTipRail") + sscamlight::entries()[i].tip;
                const auto        cap  = [](std::string s) { if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 'a' + 'A'); return s; };
                std::string       s;
                if (LLTrans::findString(s, base + "What"))
                    v.tip = s;
                if (d.line.kind == ssphoto::Kind::Slider && LLTrans::findString(s, base + "Low"))
                {
                    v.low = cap(s);
                    if (LLTrans::findString(s, base + "High"))
                        v.high = cap(s);
                }
            }
        v.changed = SSCameraLight::changed(lid);
        if (v.changed)
            v.dflt = "Back to the shared environment";
        switch (d.line.kind)
        {
        case ssphoto::Kind::Color:
        {
            double c[3];
            SSCameraLight::colour(lid, c);
            v.kind  = 4;
            v.color = sscamlight::hexOf(sscamlight::byteOf(c[0]), sscamlight::byteOf(c[1]), sscamlight::byteOf(c[2]));
            break;
        }
        case ssphoto::Kind::Switch:
            v.kind = 1;
            v.on   = SSCameraLight::get(lid) > 0.5;
            break;
        default:
        {
            const double value = SSCameraLight::get(lid);
            v.kind  = 0;
            v.value = sscamlight::text(lid, value);
            v.pos   = float(sscamlight::fraction(lid, value));
            const ssphoto::Span fill = ssphoto::fillSpan(v.pos, float(sscamlight::fraction(lid, SSCameraLight::sharedValue(lid)))); // (board 37d)
            v.fl = fill.left;
            v.fw = fill.width;
            break;
        }
        }
        return v;
    }
    bool lightsChanged() const
    {
        for (const LineDef& d : mLines)
            if (d.light >= 0 && d.light < int(sscamlight::Id::HazeHorizon) && SSCameraLight::changed(sscamlight::Id(d.light)))
                return true;
        return false;
    }
    void pickLight(int id)
    {
        const sscamlight::Id lid = sscamlight::Id(mLines[size_t(id)].light);
        double old[3];
        SSCameraLight::colour(lid, old);
        const auto put = [lid](const double v[3]) { SSCameraLight::setColour(lid, v); };
        SSColorPickRequest r;
        r.owner   = mHost.panelOwner();
        r.title   = mLines[size_t(id)].line.label;
        r.subject = "Photo Studio, Lighting";
        r.current = LLColor4(F32(old[0]), F32(old[1]), F32(old[2]), 1.f);
        const auto set3 = [put](const LLColor4& c, float) { const double v[3] = { c.mV[0], c.mV[1], c.mV[2] }; put(v); };
        r.preview = set3;
        r.choose  = [this, set3](const LLColor4& c, float o) { set3(c, o); mLit = -1; mRefresh = true; };
        r.revert  = [this, put, old]() { const double v[3] = { old[0], old[1], old[2] }; put(v); mLit = -1; mRefresh = true; };
        r.valid   = [alive = std::weak_ptr<bool>(mAlive)]()
        {
            const std::shared_ptr<bool> a = alive.lock();
            return a && *a;
        };
        if (ssNewUIOpenColorPicker(std::move(r)))
            mLit = id; // (its row is lit while the picker is open)
        mRefresh = true;
    }

    // Every page's rows, every shown section opened, and which page row shows each catalog row.
    void readPage()
    {
        for (auto& [name, scope] : mScopes)
            readScope(name, scope);
    }
    void readScope(const std::string& name, Scope& sc)
    {
        sc.pageRow.assign(size_t(kRowCount), -1);
        sc.rows.clear();
        if (!sc.page)
            return;
        sc.page->rows(sc.rows);
        bool opened = false;
        for (int i = 0; i < int(sc.rows.size()); ++i)
            if (sc.rows[size_t(i)].kind == slps::R_HEAD && !sc.rows[size_t(i)].open)
            {
                slps::Action a; // (its rows are ours to fold: every section open in the page; the page keys them by its last rows)
                a.act = slps::A_PRESS;
                a.row = i;
                sc.page->act(a);
                opened = true;
            }
        if (opened)
            sc.page->rows(sc.rows);
        const SLPhotoStudio::SectionDef* def = SLPhotoStudio::pageSection(name);
        std::vector<int> shownSections;
        for (int s = 0; s < kSectionCount; ++s)
            if (def && def->shows(kSections[s].page, kSections[s].name) && SLPhotoStudio::shownForRenderer(kSections[s].name))
                shownSections.push_back(s);
        int head = -1, next = 0;
        for (int i = 0; i < int(sc.rows.size()); ++i)
        {
            if (sc.rows[size_t(i)].kind == slps::R_HEAD)
            {
                ++head;
                next = head < int(shownSections.size()) ? kSections[shownSections[size_t(head)]].firstRow : -1;
                continue;
            }
            if (next >= 0 && next < kRowCount && sc.rows[size_t(i)].w.size() == size_t(kRows[next].count))
                sc.pageRow[size_t(next++)] = i;
        }
    }

    // The page's widget for a catalog widget, or null.
    const slps::Widget* pageWidget(int widget) const
    {
        const int    r  = rowOfWidget(widget);
        const Scope* sc = scopeOf(widget);
        if (!sc || r < 0 || size_t(r) >= sc->pageRow.size() || sc->pageRow[size_t(r)] < 0)
            return nullptr;
        const slps::Row& row = sc->rows[size_t(sc->pageRow[size_t(r)])];
        const int        k   = widget - kRows[r].first;
        return k >= 0 && k < int(row.w.size()) ? &row.w[size_t(k)] : nullptr;
    }

    // Does to the catalog widget what the classic control did (the section page's own handling).
    void act(int widget, slps::Action a)
    {
        const int r  = rowOfWidget(widget);
        Scope*    sc = scopeOf(widget);
        if (!sc || r < 0 || size_t(r) >= sc->pageRow.size() || sc->pageRow[size_t(r)] < 0)
            return;
        a.row    = sc->pageRow[size_t(r)];
        a.widget = widget - kRows[r].first;
        sc->page->act(a);
        mRefresh = true;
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
        Rml::ElementDocument* doc = mHost.panelDocument();
        Rml::Context*         c   = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetTagName() == "input" ? f->GetId() : std::string();
    }

    float ratio() const
    {
        Rml::ElementDocument* doc = mHost.panelDocument();
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }

    ssphotov::Line lineView(int id, const ssphoto::Context& ctx, bool& shownOut) const
    {
        const LineDef&         d  = mLines[size_t(id)];
        if (d.light >= 0)
        {
            shownOut = true;
            return lightView(id, d);
        }
        const int              w0 = d.line.widgets.front();
        const Widget&          cw = kWidgets[w0];
        ssphotov::Line         v;
        std::string            why;
        const ssphoto::Shown   s = ssphoto::shown(w0, ctx, why);
        shownOut                 = s != ssphoto::Shown::Absent;
        v.id                     = id;
        v.label                  = d.line.label;
        if (const ssphoto::RowTip* rt = ssphoto::rowTip(cw.name))
        {
            v.tip  = rt->what; // (the card's sentence, camera mode's style; the catalog's paragraph is the classic floater's)
            v.keys = rt->keys;
        }
        else if (d.line.kind != ssphoto::Kind::Note)
            v.tip = ssphoto::firstSentence(cw.tip);
        v.enabled                = s == ssphoto::Shown::Yes;
        v.why                    = why;
        const slps::Widget* pw   = pageWidget(w0);
        if (pw && !pw->enabled && v.enabled)
        {
            v.enabled = false; // (the page's own reasons: the god rays pass replaced, the physical sky off)
            v.why     = pw->tip;
        }
        switch (d.line.kind)
        {
        case ssphoto::Kind::Slider:
        {
            v.kind = 0;
            const ssphoto::Ends ends = ssphoto::endsOf(w0);
            v.low  = ends.low;
            v.high = ends.high;
            LLControlVariable* c = cw.control ? gSavedSettings.getControl(cw.control) : nullptr;
            if (c && d.fmt.unit != ssphoto::Unit::None && d.fmt.unit != ssphoto::Unit::Suffix)
            {
                const double raw = c->getValue().asReal();
                v.value = ssphoto::showValue(d.fmt, raw, cw.decimals);
                v.pos   = float(ssphoto::toPos(d.fmt, raw, cw.minV, cw.maxV));
            }
            else if (pw)
            {
                v.value = d.fmt.unit == ssphoto::Unit::Suffix ? pw->value + " " + d.fmt.suffix : pw->value;
                v.pos   = pw->fraction;
            }
            // The fill runs from the default's place to the value's (board 37: Exposure from 0 EV, Strength from 0).
            float dpos = 0.f;
            if (c && (c->getDefault().isReal() || c->getDefault().isInteger()))
            {
                const double dv = c->getDefault().asReal();
                if (d.fmt.unit != ssphoto::Unit::None && d.fmt.unit != ssphoto::Unit::Suffix)
                    dpos = float(ssphoto::toPos(d.fmt, dv, cw.minV, cw.maxV));
                else if (cw.maxV > cw.minV)
                    dpos = llclamp(float((dv - cw.minV) / (cw.maxV - cw.minV)), 0.f, 1.f);
            }
            const ssphoto::Span fill = ssphoto::fillSpan(v.pos, ssphoto::fillAnchor(dpos));
            v.fl = fill.left;
            v.fw = fill.width;
            break;
        }
        case ssphoto::Kind::Switch:
            v.kind = 1;
            v.on   = pw && pw->on;
            break;
        case ssphoto::Kind::Choice:
            v.kind  = 2;
            v.value = pw ? pw->value : std::string();
            if (d.line.widgets.size() > 1 && kWidgets[d.line.widgets[1]].kind == K_MENU)
                v.parts.push_back({ "Presets", "", "" }); // (the tone curve's starting shapes)
            break;
        case ssphoto::Kind::Wheels:
            v.kind = 7;
            for (size_t k = 0; k < d.line.widgets.size(); ++k)
            {
                const int           w  = d.line.widgets[k];
                const Widget&       wc = kWidgets[w];
                const slps::Widget* p  = pageWidget(w);
                const std::string   old = ssphoto::wheelOldName(w);
                ssphotov::Wheel     wh;
                wh.label    = ssphoto::wheelName(w);
                const ssphoto::Tip tt = ssphoto::tipOf(w);
                wh.tip      = (old.empty() ? std::string() : old + ". ") + tt.what;
                wh.keys     = tt.keys;
                wh.words    = tintOf(wc);
                wh.hasLevel = !wc.lockMaster;
                wh.pos      = p ? p->fraction : 0.f;
                wh.level    = p ? p->value : std::string();
                wh.fid      = plotId(id, int(k));
                wh.dragging = (mWheelGrab.line == id && mWheelGrab.k == int(k)) || (mPlot.line == id && mPlot.k == int(k));
                wh.changed  = wc.control && changedFromDefault(wc.control, 3);
                if (wh.dragging && wh.hasLevel && !wh.level.empty())
                    wh.words = "Level " + wh.level; // (the level's number while it is dragged, in the tint's place)
                v.wheels.push_back(std::move(wh));
            }
            break;
        case ssphoto::Kind::Curve:
            v.kind   = 8;
            if (const ssphoto::Tip tt = ssphoto::tipOf(w0); !tt.what.empty())
            {
                v.tip  = tt.what; // (the card's sentence and its keys, not the catalog's paragraph)
                v.keys = tt.keys;
            }
            v.height = ssphoto::graphHeight(w0);
            v.fid    = plotId(id, 0);
            break;
        case ssphoto::Kind::Number:
            v.kind = 3;
            for (size_t k = 0; k < d.line.widgets.size(); ++k)
            {
                const slps::Widget* p = pageWidget(d.line.widgets[k]);
                v.parts.push_back({ "", p ? p->value : std::string(), llformat("ps-n%d-%d", id, int(k)) });
            }
            break;
        case ssphoto::Kind::Color:
            v.kind  = 4;
            v.color = pw ? pw->colour : std::string("#000000");
            break;
        case ssphoto::Kind::Button:
        {
            v.kind = 5;
            bool any = false;
            for (int w : d.line.widgets)
            {
                const slps::Widget* p = pageWidget(w);
                any = any || (p && p->enabled);
                v.parts.push_back({ ssphoto::lineLabel(w), "", kWidgets[w].func && std::string(kWidgets[w].func) == "PhotoStudio.PickWhiteBalance" ? "pick" : "" });
            }
            v.enabled = v.enabled && any;
            break;
        }
        default:
            v.kind  = 6;
            v.label = pw && !pw->label.empty() ? pw->label : d.line.label; // (the haze notes say what holds now)
            shownOut = shownOut && !v.label.empty();
            break;
        }
        if (v.kind != 8)
            v.fid = llformat("ps-v%d", id);
        // the dot: a value changed from its default, and the default it gives back (rule 7.12)
        if (v.kind <= 4 || v.kind == 7)
        {
            bool changed = false;
            for (int w : d.line.widgets)
                changed = changed || changedFromDefault(dotKey(w), std::max(kWidgets[w].decimals, 2));
            v.changed = changed;
            if (changed)
            {
                v.dflt = "Back to the default";
                LLControlVariable* c = cw.control ? gSavedSettings.getControl(cw.control) : nullptr;
                if (c && v.kind == 0)
                    v.dflt += ": " + ssphoto::showValue(d.fmt, c->getDefault().asReal(), cw.decimals);
            }
        }
        return v;
    }

    void refresh()
    {
        SLPhotoStudio* studio = SLPhotoStudio::find();
        if (!studio)
            return;
        if (mV.hostTab == "camera_presets")
            refreshCamera(mV.camSetupName.empty());
        // a slider let go outside itself (no mouseup on it): the drag ends here (a held lens dirt plate rebuilds)
        if (mDragging >= 0 && !(SSNewUI::leftDown()))
        {
            const int id = mDragging;
            mDragging    = -1;
            for (const ssphotov::Group& g : mV.groups)
                for (const std::vector<ssphotov::Line>* list : { &g.lines, &g.extra })
                    for (const ssphotov::Line& l : *list)
                        if (l.id == id)
                            setPlace(id, l.pos);
        }
        // the header's pills, the look row, the footer
        set(mV.skyFrozen, studio->getDayCycleState().mFrozen, "skyFrozen");
        set(mV.focusLocked, gSavedSettings.getBOOL("RenderDepthOfField") && gSavedSettings.getBOOL("RenderFocusPointLocked"), "focusLocked");
        const SLPhotoStudio::LooksBar bar = studio->looksBar();
        const bool noLooks = bar.names.empty() && gSavedSettings.getString("PresetLooksActive").empty() &&
                             gSavedSettings.getString("PresetLooksLastApplied").empty();
        set(mV.look, ssphoto::lookCaption(bar.label, noLooks), "look");
        set(mV.lookNone, noLooks, "lookNone");
        const int changed = changedSinceSaved();
        set(mV.changedText, ssphoto::changedCaption(changed), "changedText");
        set(mV.canSave, changed > 0, "canSave"); // (Save as stays: a new look from anything)
        set(mV.compare, gPipeline.hasReferenceStill() && gSavedSettings.getS32("RenderReferenceWipeMode") != 0, "compare");
        set(mV.canUndo, studio->canUndo(), "canUndo");
        set(mV.canRedo, studio->canRedo(), "canRedo");
        set(mV.canRevert, bar.canRevert, "canRevert");

        // the tab's groups
        readPage();
        ssphoto::Context ctx;
        ctx.hdr        = gSavedSettings.getBOOL("RenderHDREnabled");
        ctx.tonemapper = gSavedSettings.getS32("SlipstreamRenderTonemapType");
        ctx.on         = [](const char* control)
        {
            LLControlVariable* c = gSavedSettings.getControl(control);
            return c ? c->getValue().asBoolean() : true;
        };
        const std::string focused = focusedId();
        const std::set<std::string>& open = mOpenByTab[page()];
        const ssphoto::Grade grade{ gSavedSettings.getBOOL("RenderColorGrade"), LLPipeline::sGradeBypassMask };
        std::vector<ssphotov::Group> groups;
        for (int gi = 0; gi < int(mGroups.size()); ++gi)
        {
            const GroupDef& g = mGroups[size_t(gi)];
            if (!SLPhotoStudio::shownForRenderer(g.name)) // (Glow while HDR is off, Bloom while on)
                continue;
            ssphotov::Group v;
            v.id      = gi;
            v.title   = g.title;
            v.tip     = ssphoto::groupTip(g.name);
            v.open    = open.count(g.name) != 0;
            v.pinned  = mPins.count(g.name) != 0;
            v.hasMore = !g.extra.empty();
            v.more    = mMore.count(g.name) != 0;
            if (g.light)
                v.changed = lightsChanged();
            for (const std::string& k : groupKeys(g))
                if (changedFromDefault(k, 3))
                {
                    v.changed = true;
                    break;
                }
            if (g.sw >= 0)
            {
                v.hasSwitch = true;
                if (!g.bit.empty())
                    v.on = ssphoto::gradingOn(grade, bypassBit(g.bit));
                else
                {
                    const slps::Widget* pw = pageWidget(g.sw);
                    v.on            = pw && pw->on;
                    v.switchEnabled = !pw || pw->enabled;
                }
                const ssphoto::RowTip* rt = ssphoto::rowTip(kWidgets[g.sw].name);
                v.switchTip = rt ? ssphoto::switchTip(rt, g.title) : ssphoto::firstSentence(kWidgets[g.sw].tip);
            }
            ssphoto::Need need;
            if (v.open && v.on && ssphoto::groupNeeds(g.secs, ctx, need))
            {
                v.need        = need.text; // (every row waits for a switch elsewhere: say which, and offer it)
                v.needControl = need.control;
                v.hasMore     = false;
            }
            else if (v.open && v.on)
            {
                for (int which = 0; which < 2; ++which)
                {
                    if (which == 1 && !v.more)
                        break;
                    for (int id : which == 0 ? g.base : g.extra)
                    {
                        bool           show = true;
                        ssphotov::Line l    = lineView(id, ctx, show);
                        if (!show)
                            continue;
                        if (!focused.empty())
                            keepTyped(l, focused); // (the field being typed in keeps its text)
                        (which == 0 ? v.lines : v.extra).push_back(std::move(l));
                    }
                }
                if (v.lines.empty() && v.extra.empty() && !v.hasMore)
                    v.empty = "Nothing in this group applies now.";
            }
            groups.push_back(std::move(v));
        }
        set(mV.groups, groups, "groups");
        set(mV.scopesOn, ssNewUIPhotoScopesShown(), "scopesOn");
        if (mV.finding)
        {
            std::vector<ssphotov::Line> found;
            for (const FindResult& fr : mFindResults)
            {
                bool           show = true;
                ssphotov::Line l    = lineView(fr.line, ctx, show);
                if (!show)
                    continue;
                if (!focused.empty())
                    keepTyped(l, focused);
                l.place = fr.place;
                found.push_back(std::move(l));
            }
            set(mV.found, found, "found");
            set(mV.findNote, found.empty() ? std::string("No setting matches") : ssphoto::countWords(found.size()), "findNote");
        }
        readEffects(); // (after the settings found: the effects add to them, and to the note)
    }

    // The field `focused` is in `l`: its text stays the typed one (refresh does not overwrite what is being typed).
    void keepTyped(ssphotov::Line& l, const std::string& focused) const
    {
        const auto same = [&](const ssphotov::Line& old)
        {
            if (old.id != l.id)
                return false;
            if (old.fid == focused)
                l.value = old.value;
            for (size_t k = 0; k < old.parts.size() && k < l.parts.size(); ++k)
                if (old.parts[k].fid == focused)
                    l.parts[k].text = old.parts[k].text;
            return true;
        };
        for (const ssphotov::Line& old : mV.found)
            if (same(old))
                return;
        for (const ssphotov::Group& g : mV.groups)
            for (const std::vector<ssphotov::Line>* list : { &g.lines, &g.extra })
                for (const ssphotov::Line& old : *list)
                    if (old.id == l.id)
                    {
                        if (old.fid == focused)
                            l.value = old.value;
                        for (size_t k = 0; k < old.parts.size() && k < l.parts.size(); ++k)
                            if (old.parts[k].fid == focused)
                                l.parts[k].text = old.parts[k].text;
                        return;
                    }
    }

    // ---- the look: how many of its values changed since it was saved ----
    int changedSinceSaved()
    {
        const std::string active = gSavedSettings.getString("PresetLooksActive");
        const std::string name   = active.empty() ? gSavedSettings.getString("PresetLooksLastApplied") : active;
        if (name.empty())
            return 0;
        if (name != mSavedName || mSavedStale)
        {
            mSavedName  = name;
            mSavedStale = false;
            mSaved      = LLSD();
            const std::string path = LLPresetsManager::getPresetsDir(PRESETS_LOOKS) + gDirUtilp->getDirDelimiter() + LLURI::escape(name) + ".xml";
            llifstream file(path.c_str());
            if (file.is_open())
                LLSDSerialize::fromXML(mSaved, file);
        }
        if (!mSaved.isMap())
            return 0;
        int n = 0;
        for (LLSD::map_const_iterator it = mSaved.beginMap(); it != mSaved.endMap(); ++it)
        {
            if (!it->second.isMap() || !it->second.has("Value"))
                continue;
            LLControlVariable* c = gSavedSettings.getControl(it->first);
            if (c && !sameValue(c->getValue(), it->second["Value"], 3))
                ++n;
        }
        return n;
    }

    // ---- menus ----
    void menuAt(std::vector<ssparts::MenuRow> rows, float width, Rml::Element* at)
    {
        Rml::ElementDocument* doc = mHost.panelDocument();
        if (!doc || !at || rows.empty())
            return;
        // A menu button toggles: pressed again while its own menu is open, it closes it (as in Edit, .wmenukeep).
        if (mHost.panelMenuOpen() && mMenuAt == at)
        {
            mHost.panelCloseMenu();
            mMenuAt = nullptr;
            return;
        }
        mMenuAt = at;
        mTipOver = nullptr; // (the tip card goes while the menu is open: syncTip)
        const float r = ratio();
        const float x = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float y = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        mHost.panelMenu(std::move(rows), x, y, width);
    }
    static ssparts::MenuRow row(const std::string& label, std::function<void()> run, bool on = false, bool sep = false)
    {
        ssparts::MenuRow m;
        m.label = label;
        m.check = true;
        m.on    = on;
        m.sep   = sep;
        m.run   = std::move(run);
        return m;
    }

    void lookMenu(Rml::Element* at)
    {
        SLPhotoStudio* studio = SLPhotoStudio::find();
        if (!studio)
            return;
        const SLPhotoStudio::LooksBar bar = studio->looksBar();
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(bar.names.size()); ++i)
        {
            const std::string name = bar.names[size_t(i)];
            rows.push_back(row(name, [this, name]()
            {
                if (SLPhotoStudio* s = SLPhotoStudio::find())
                    s->lookSelected(name);
                mRefresh = true;
            }, i == bar.chosen));
        }
        ssparts::MenuRow saveNew = row("Save as new\xE2\x80\xA6", []() { if (SLPhotoStudio* s = SLPhotoStudio::find()) s->lookSaveAs(); }, false, !rows.empty());
        saveNew.check = false;
        rows.push_back(std::move(saveNew));
        ssparts::MenuRow del = row("Delete\xE2\x80\xA6", []() { if (SLPhotoStudio* s = SLPhotoStudio::find()) s->lookDelete(); });
        del.check = false;
        del.off   = !bar.canDelete;
        del.bad   = true;
        rows.push_back(std::move(del));
        menuAt(std::move(rows), at ? std::max(200.f, at->GetOffsetWidth() / ratio()) : 200.f, at);
    }

    void choiceMenu(int id, Rml::Element* at)
    {
        if (id < 0 || id >= int(mLines.size()))
            return;
        const int           w  = mLines[size_t(id)].line.widgets.front();
        const slps::Widget* pw = pageWidget(w);
        if (!pw || !pw->enabled || pw->items.empty())
            return;
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(pw->items.size()); ++i)
            rows.push_back(row(pw->items[size_t(i)], [this, w, i]()
            {
                slps::Action a;
                a.act   = slps::A_CHOOSE;
                a.index = i;
                act(w, a);
            }, i == pw->chosen));
        menuAt(std::move(rows), at ? std::max(160.f, at->GetOffsetWidth() / ratio()) : 160.f, at);
    }

    // History: the steps, the one in force ticked; a step chosen undoes or redoes to it.
    void showHistory() override
    {
        Rml::ElementDocument* doc    = mHost.panelDocument();
        SLPhotoStudio*        studio = SLPhotoStudio::find();
        if (!studio || !doc)
            return;
        const std::vector<SLPhotoStudio::HistoryRow> steps = studio->getHistoryRows();
        const size_t cursor = studio->getHistory().cursor();
        std::vector<ssparts::MenuRow> rows;
        ssparts::MenuRow head;
        head.label = "History";
        head.head  = true;
        head.off   = true;
        rows.push_back(std::move(head));
        for (size_t i = 0; i < steps.size(); ++i)
        {
            ssparts::MenuRow m = row(steps[i].mWhat, [this, i]()
            {
                if (SLPhotoStudio* s = SLPhotoStudio::find())
                    s->goToHistory(i);
                mRefresh = true;
            }, i == cursor);
            m.caption = steps[i].mWhere;
            rows.push_back(std::move(m));
        }
        const float width = 260.f;
        const float x     = std::max(8.f, doc->GetOffsetWidth() / ratio() - width - 8.f);
        mMenuAt = nullptr;
        mHost.panelMenu(std::move(rows), x, 40.f, width);
    }

    // ---- the Effects tab: the Effects page's rows in this window's words ----
    void ensureEffects()
    {
        if (!mEffects)
            mEffects = std::make_unique<SLPhotoStudioEffectsPage>();
    }

    static float msOf(const std::string& text) { return float(std::atof(text.c_str())); }

    static ssphotov::EffW effWidget(const slps::Widget& x, const std::string& fid)
    {
        ssphotov::EffW w;
        w.kind    = x.kind;
        w.label   = x.label;
        w.value   = x.value;
        w.fid     = fid;
        w.colour  = x.kind == slps::W_SWATCH ? x.colour : std::string();
        w.pos     = x.fraction;
        w.on      = x.on;
        w.enabled = x.enabled;
        return w;
    }

    // The page's rows by what each is: the first six are fixed (Run effects, the preset, its tools, its status, the search, the
    // list's headings), then the list's items, the selected effect's title, its settings.
    std::vector<ssphotov::EffRow> effRows() const
    {
        std::vector<ssphotov::EffRow> out;
        const auto& rows = mEffRows;
        const auto  part = [](const slps::Row& r, size_t i) { return ssphotov::Part{ i < r.w.size() ? r.w[i].label : std::string(), "", "" }; };
        size_t next = 6;
        bool   heading = false;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            const slps::Row&  r = rows[i];
            ssphotov::EffRow  e;
            e.id  = int(i);
            e.fid = llformat("ps-ef%d", int(i));
            if (i == 0 && r.w.size() >= 4)
            {
                e.role  = 0;
                e.label = "Run effects";
                e.on    = r.w[0].on; // (Reload and the folder: in the preset's menu)
            }
            else if (i == 1 && r.w.size() >= 4)
            {
                e.role  = 1;
                e.label = r.w[1].value;
                e.fid   = "ps-efp"; // (Save, Delete: in its menu)
            }
            else if (i == 2)
                continue; // (Import, Export, the presets folder, Auto-save: in the preset's menu)
            else if (i == 3 && !r.w.empty())
            {
                e.role   = 3;
                e.label  = r.w[0].label;
                e.colour = r.w[0].colour;
                if (e.label.empty())
                    continue;
            }
            else if (i < 6)
                continue; // (the search and the headings: the switches and the order are this window's)
            else if (r.kind == slps::R_ITEM)
            {
                if (!heading)
                {
                    heading = true;
                    ssphotov::EffRow h;
                    h.id    = -1;
                    h.role  = 10;
                    h.label = "In this order";
                    h.open  = mFxListOpen;
                    out.push_back(std::move(h));
                }
                next = i + 1;
                if (!mFxListOpen)
                    continue;
                if (r.w.size() < 3)
                    continue;
                e.selected = r.selected;
                if (r.w[0].kind == slps::W_CHECK)
                {
                    e.role  = 4;
                    e.on    = r.w[0].on;
                    e.label = r.w[1].label;
                    e.ms    = r.w[2].label.empty() ? std::string() : r.w[2].label + " ms";
                }
                else
                {
                    e.role  = 5;
                    e.label = r.w[1].label.substr(0, r.w[1].label.find(" ("));
                }
            }
            else if (i == next && r.w.size() >= 2)
            {
                e.role    = 6;
                e.label   = r.w[0].label;
                e.enabled = r.w[1].enabled;
                e.parts   = { part(r, 1) };
            }
            else if (r.kind == slps::R_HEAD)
            {
                e.role  = 8;
                e.label = r.title;
                e.open  = r.open;
            }
            else if (r.w.size() == 1 && r.w[0].kind == slps::W_TEXT)
            {
                e.role   = 7;
                e.label  = r.w[0].label;
                e.colour = r.w[0].colour;
            }
            else
            {
                e.role = 9;
                for (size_t k = 0; k < r.w.size(); ++k)
                    e.w.push_back(effWidget(r.w[k], llformat("ps-ef%d-%d", int(i), int(k))));
            }
            out.push_back(std::move(e));
        }
        return out;
    }

    void readEffects()
    {
        if (!mEffects)
        {
            set(mV.effects, std::vector<ssphotov::EffRow>(), "effects");
            set(mV.foundFx, std::vector<ssphotov::EffRow>(), "foundFx");
            return;
        }
        mEffects->rows(mEffRows);
        mGripFresh = true;
        std::vector<ssphotov::EffRow> rows = effRows();
        float  total   = 0.f;
        int    running = 0;
        size_t last    = std::string::npos;
        for (size_t k = 0; k < rows.size(); ++k)
        {
            ssphotov::EffRow& e = rows[k];
            if (e.role == 4)
            {
                total += msOf(e.ms);
                running += e.on ? 1 : 0;
                e.dragging = mGrip.row >= 0 && e.selected;
            }
            if (e.role == 4 || e.role == 5 || e.role == 10)
                last = k;
        }
        if (last != std::string::npos)
        {
            ssphotov::EffRow t;
            t.id    = -2;
            t.role  = 11;
            t.label = llformat("%d running", running);
            t.ms    = total > 0.f ? llformat("%.1f ms each frame", total) : std::string();
            rows.insert(rows.begin() + std::ptrdiff_t(last + 1), std::move(t));
        }
        // a typed field keeps what is typed
        const std::string focused = focusedId();
        if (!focused.empty())
            for (ssphotov::EffRow& e : rows)
            {
                if (e.role == 1 && e.fid == focused)
                    for (const ssphotov::EffRow& old : mV.effects)
                        if (old.id == e.id)
                            e.label = old.label;
                for (ssphotov::EffW& x : e.w)
                    if (x.fid == focused)
                        for (const ssphotov::EffRow& old : mV.effects)
                            if (old.id == e.id && old.w.size() == e.w.size())
                                for (size_t k = 0; k < e.w.size(); ++k)
                                    if (old.w[k].fid == focused)
                                        e.w[k].value = old.w[k].value;
            }
        set(mV.effects, rows, "effects");
        set(mV.effTotal, std::string(), "effTotal"); // (the total is the list's last row now)
        std::vector<ssphotov::EffRow> found;
        if (mV.finding)
        {
            std::string text = mFindApplied;
            std::vector<std::string> words;
            {
                const std::string t = ssphoto::lower(text);
                size_t at = 0;
                while (at < t.size())
                {
                    const size_t sp = t.find(' ', at);
                    const std::string w = t.substr(at, sp == std::string::npos ? std::string::npos : sp - at);
                    if (!w.empty())
                        words.push_back(w);
                    if (sp == std::string::npos)
                        break;
                    at = sp + 1;
                }
            }
            const auto matches = [&](const std::string& hay)
            {
                const std::string h = ssphoto::lower(hay);
                for (const std::string& w : words)
                    if (h.find(w) == std::string::npos)
                        return false;
                return !words.empty();
            };
            std::string title;
            for (const ssphotov::EffRow& e : rows)
                if (e.role == 6)
                    title = e.label;
            for (ssphotov::EffRow e : rows)
            {
                if (e.role == 4 || e.role == 5)
                {
                    if (matches(e.label + " effects"))
                    {
                        e.place = "Effects";
                        found.push_back(std::move(e));
                    }
                }
                else if (e.role == 9)
                {
                    std::string name;
                    for (const ssphotov::EffW& x : e.w)
                        if (!x.label.empty() && x.kind != 5)
                        {
                            name = x.label;
                            break;
                        }
                    if (!name.empty() && matches(name))
                    {
                        e.place = title.empty() ? std::string("Effects") : "Effects \xC2\xB7 " + title;
                        found.push_back(std::move(e));
                    }
                }
            }
        }
        set(mV.foundFx, found, "foundFx");
        if (mV.finding && mV.found.empty() && found.empty())
            set(mV.findNote, std::string("No setting matches"), "findNote");
        else if (mV.finding && (!mV.found.empty() || !found.empty()))
            set(mV.findNote, ssphoto::countWords(mV.found.size() + found.size()), "findNote"); // board 37b: "7 settings"
    }

    void effAct(int row, int widget, slps::Action a)
    {
        if (!mEffects)
            return;
        a.row    = row;
        a.widget = widget;
        mEffects->act(a);
        mRefresh = true;
    }

    int effRole(int id) const
    {
        for (const std::vector<ssphotov::EffRow>* list : { &mV.effects, &mV.foundFx })
            for (const ssphotov::EffRow& e : *list)
                if (e.id == id)
                    return e.role;
        return -1;
    }

    void effChoose(int row, int widget, Rml::Element* at)
    {
        if (!mEffects || row < 0 || row >= int(mEffRows.size()) || widget < 0)
            return;
        if (effRole(row) == 1)
        {
            slps::Action open; // (the preset list is read as it opens)
            open.act = slps::A_PRESS;
            effAct(row, widget, open);
            mEffects->rows(mEffRows);
        }
        if (row >= int(mEffRows.size()) || widget >= int(mEffRows[size_t(row)].w.size()))
            return;
        const slps::Widget& x = mEffRows[size_t(row)].w[size_t(widget)];
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(x.items.size()); ++i)
            rows.push_back(this->row(x.items[size_t(i)], [this, row, widget, i]()
            {
                slps::Action a;
                a.act   = slps::A_CHOOSE;
                a.index = i;
                effAct(row, widget, a);
            }, i == x.chosen));
        if (effRole(row) == 1)
            presetTools(rows);
        menuAt(std::move(rows), effRole(row) == 1 ? 220.f : 180.f, at);
    }

    // The preset's tools, under its presets: Save and Delete (the name in the box), Import, Export and the presets folder,
    // Auto-save, then Reload and the effects folder. Each presses the page's own button (rows 0 to 2 of the Effects page).
    void presetTools(std::vector<ssparts::MenuRow>& rows)
    {
        const auto press = [this](int r, int w)
        {
            return [this, r, w]()
            {
                slps::Action p;
                p.act = slps::A_PRESS;
                effAct(r, w, p);
            };
        };
        const auto has = [this](int r, int w) { return r < int(mEffRows.size()) && w < int(mEffRows[size_t(r)].w.size()); };
        const auto word = [](std::string t)
        {
            const size_t d = t.find("...");
            if (d != std::string::npos)
                t.replace(d, 3, "\xE2\x80\xA6");
            return t;
        };
        bool first = true;
        const auto add = [&](int r, int w, const std::string& label, bool sep)
        {
            if (!has(r, w))
                return;
            ssparts::MenuRow m = this->row(label, press(r, w), false, sep || first);
            m.off = !mEffRows[size_t(r)].w[size_t(w)].enabled;
            rows.push_back(std::move(m));
            first = false;
        };
        first = !rows.empty();
        add(1, 2, word(has(1, 2) ? mEffRows[1].w[2].label : ""), false);
        add(1, 3, word(has(1, 3) ? mEffRows[1].w[3].label : ""), false);
        add(2, 0, word(has(2, 0) ? mEffRows[2].w[0].label : ""), true);
        add(2, 1, word(has(2, 1) ? mEffRows[2].w[1].label : ""), false);
        add(2, 2, "Open the presets folder", false);
        if (has(2, 3))
        {
            ssparts::MenuRow m = this->row(mEffRows[2].w[3].label, press(2, 3), mEffRows[2].w[3].on, false);
            m.check = true;
            rows.push_back(std::move(m));
        }
        add(0, 2, "Reload effects", true);
        add(0, 3, "Open the effects folder", false);
    }

    void effColor(int row, int widget)
    {
        if (!mEffects || row < 0 || row >= int(mEffRows.size()) || widget < 0 || widget >= int(mEffRows[size_t(row)].w.size()))
            return;
        const std::string hex = mEffRows[size_t(row)].w[size_t(widget)].colour;
        if (hex.size() < 7 || hex[0] != '#')
            return;
        float old[3];
        for (int c = 0; c < 3; ++c)
            old[c] = float(std::strtol(hex.substr(size_t(1 + 2 * c), 2).c_str(), nullptr, 16)) / 255.f;
        const auto put = [this, row, widget](const float v[3])
        {
            for (int c = 0; c < 3; ++c)
            {
                slps::Action a;
                a.act      = slps::A_FRACTION;
                a.part     = slps::P_R + c;
                a.fraction = v[c];
                effAct(row, widget, a);
            }
        };
        const std::string title = effRole(row) == 9 ? std::string("Effect color") : std::string("Color");
        std::string label;
        for (const ssphotov::EffRow& e : mV.effects)
            if (e.id == row)
                for (const ssphotov::EffW& x : e.w)
                    if (x.kind == 0 && !x.label.empty())
                    {
                        label = x.label;
                        break;
                    }
        SSColorPickRequest r;
        r.owner   = mHost.panelOwner();
        r.title   = label.empty() ? title : label;
        r.subject = "Photo Studio, Effects";
        r.current = LLColor4(old[0], old[1], old[2], 1.f);
        r.preview = [put](const LLColor4& c, float) { const float v[3] = { c.mV[0], c.mV[1], c.mV[2] }; put(v); };
        r.choose  = r.preview;
        r.revert  = [put, old]() { put(old); };
        r.valid   = [alive = std::weak_ptr<bool>(mAlive)]()
        {
            const std::shared_ptr<bool> a = alive.lock();
            return a && *a;
        };
        ssNewUIOpenColorPicker(std::move(r));
    }

    // An effect held by its grip follows the pointer: it moves up or down one place a frame toward the row under it.
    bool followGrip()
    {
        if (mGrip.row < 0 || !mEffects)
            return false;
        if (!(SSNewUI::leftDown()))
        {
            mGrip.row = -1;
            mRefresh  = true;
            return true;
        }
        float px = 0.f, py = 0.f;
        Rml::ElementDocument* doc = mHost.panelDocument();
        if (!mGripFresh || !doc || !pointerPx(px, py))
            return false;
        std::vector<const ssphotov::EffRow*> effects;
        int mine = -1, target = -1;
        for (const ssphotov::EffRow& e : mV.effects)
            if (e.role == 4)
            {
                if (e.selected)
                    mine = int(effects.size());
                if (Rml::Element* el = doc->GetElementById(e.fid))
                    if (py >= el->GetAbsoluteTop() && py < el->GetAbsoluteTop() + el->GetOffsetHeight())
                        target = int(effects.size());
                effects.push_back(&e);
            }
        if (mine < 0 || target < 0 || target == mine || mEffRows.size() < 5)
            return false;
        mGripFresh = false;
        slps::Action a;
        a.act = slps::A_PRESS;
        effAct(4, target < mine ? 1 : 2, a); // (the page's move up and move down)
        return true;
    }

    // ---- Find: what is typed replaces the tabs with the matching settings of every tab, each the live control ----
    void applyFind()
    {
        mFindApplied = mV.findText;
        std::string text = mFindApplied;
        while (!text.empty() && (text.back() == ' ' || text.back() == '\t'))
            text.pop_back();
        text.erase(0, text.find_first_not_of(" \t") == std::string::npos ? text.size() : text.find_first_not_of(" \t"));
        mLines.resize(size_t(mFindBase));
        mFindResults.clear();
        for (auto it = mScopes.begin(); it != mScopes.end();) // (a tab's page only while a result is on it)
        {
            bool used = false;
            for (const GroupDef& g : mGroups)
                for (int m : g.secs)
                    used = used || it->first == kSections[m].page;
            if (used)
                ++it;
            else
            {
                if (it->second.page)
                    it->second.page->hidden();
                it = mScopes.erase(it);
            }
        }
        if (text.empty())
        {
            set(mV.finding, false, "finding");
            if (page() != std::string("effects") && mEffects)
            {
                mEffects->hidden();
                mEffects.reset();
                mEffRows.clear();
            }
            set(mV.found, std::vector<ssphotov::Line>(), "found");
            set(mV.findNote, std::string(), "findNote");
            mRefresh = true;
            return;
        }
        set(mV.finding, true, "finding");
        ensureEffects();
        for (const ssphoto::Found& f : ssphoto::findSettings(text))
        {
            const int sec = kSettings[f.setting].section;
            if (!SLPhotoStudio::shownForRenderer(kSections[sec].name))
                continue;
            for (ssphoto::Line& l : ssphoto::linesOf(sec))
            {
                if (l.row != f.row)
                    continue;
                if (!ensureScope(kSections[sec].page))
                    break;
                LineDef d;
                d.fmt  = ssphoto::formatOf(l.widgets.front());
                d.line = std::move(l);
                mFindResults.push_back({ int(mLines.size()), ssphoto::placeOf(sec) });
                mLines.push_back(std::move(d));
                break;
            }
        }
        mRefresh = true;
    }

    // ---- the wheels and graphs: <psplot> drawings from the section page's meshes ----
    // The drawing's element id: a row's wheel (line, index) or its graph (index 0).
    std::string plotId(int line, int k) const
    {
        const bool wheels = line >= 0 && line < int(mLines.size()) && mLines[size_t(line)].line.kind == ssphoto::Kind::Wheels;
        return wheels ? llformat("ps-w%d-%d", line, k) : llformat("ps-g%d", line);
    }
    // The catalog widget a drawing is of, or -1.
    int plotWidget(int line, int k) const
    {
        if (line < 0 || line >= int(mLines.size()))
            return -1;
        const std::vector<int>& ws = mLines[size_t(line)].line.widgets;
        const ssphoto::Kind kind = mLines[size_t(line)].line.kind;
        if (kind == ssphoto::Kind::Wheels)
            return k >= 0 && k < int(ws.size()) ? ws[size_t(k)] : -1;
        return kind == ssphoto::Kind::Curve && !ws.empty() ? ws.front() : -1;
    }

    // Sends the pointer at (px, py) (the document's pixels) to the drawing (line, k).
    void plotAction(int line, int k, int phase, float px, float py)
    {
        const int              w   = plotWidget(line, k);
        Rml::ElementDocument*  doc = mHost.panelDocument();
        Rml::Element*          e   = doc ? doc->GetElementById(plotId(line, k)) : nullptr;
        if (w < 0 || !e || e->GetClientWidth() <= 0.f || e->GetClientHeight() <= 0.f)
            return;
        const float dp = ratio();
        slps::Action a;
        a.act   = slps::A_POINTER;
        a.part  = kWidgets[w].kind == K_WHEEL ? slps::P_FACE : slps::P_NONE;
        a.x     = (px - e->GetAbsoluteLeft()) / e->GetClientWidth();
        a.y     = (py - e->GetAbsoluteTop()) / e->GetClientHeight();
        a.wDp   = e->GetClientWidth() / dp;
        a.hDp   = e->GetClientHeight() / dp;
        a.phase = phase;
        act(w, a);
        mPlotRetry = true; // (drawn again now)
    }

    // The pointer in the document's pixels.
    bool pointerPx(float& px, float& py) const
    {
        Rml::ElementDocument* doc = mHost.panelDocument();
        Rml::Context*         c   = doc ? doc->GetContext() : nullptr;
        if (!c || !gViewerWindow || !LLUI::getInstance()->getRootView())
            return false;
        const LLCoordGL mouse = gViewerWindow->getCurrentMouse();
        const S32       rootW = LLUI::getInstance()->getRootView()->getRect().getWidth();
        const S32       rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        if (rootW <= 0)
            return false;
        const float density = float(c->GetDimensions().x) / float(rootW);
        px = float(mouse.mX) * density;
        py = float(rootH - mouse.mY) * density;
        return true;
    }

    // A drag on a drawing goes on while the button is held, wherever the pointer is.
    bool followPlot()
    {
        if (mPlot.line < 0)
            return false;
        float px = 0.f, py = 0.f;
        if (SSNewUI::leftDown() && pointerPx(px, py))
        {
            plotAction(mPlot.line, mPlot.k, slps::PH_MOVE, px, py);
            return true;
        }
        plotAction(mPlot.line, mPlot.k, slps::PH_UP, mPlot.x, mPlot.y);
        mPlot.line = -1;
        mRefresh   = true;
        return true;
    }

    // Each drawing's mesh for the size it is laid out at; true when one changed (capture again).
    bool updatePlots()
    {
        Rml::ElementDocument* doc = mHost.panelDocument();
        if (!doc || mScopes.empty())
            return false;
        mPlotRetry = false;
        const float dp = ratio();
        bool changed = false;
        const auto draw = [&](const std::string& fid, int widget)
        {
            auto* p = dynamic_cast<slps::PlotElement*>(doc->GetElementById(fid));
            const int r  = rowOfWidget(widget);
            Scope*    sc = scopeOf(widget);
            if (!p || !sc || r < 0 || size_t(r) >= sc->pageRow.size() || sc->pageRow[size_t(r)] < 0)
            {
                mPlotRetry = true; // (not laid out yet)
                return;
            }
            const float w = p->GetClientWidth() / dp, h = p->GetClientHeight() / dp;
            if (w <= 2.f || h <= 2.f)
            {
                mPlotRetry = true;
                return;
            }
            slps::Mesh mesh;
            if (sc->page->plot(sc->pageRow[size_t(r)], widget - kRows[r].first, w, h, mesh) && p->setMesh(std::move(mesh)))
                changed = true;
        };
        // The wheels' faces are the new interface's own (board 37, ssnewuiphotowheel.h), from the stored value.
        const auto drawWheel = [&](const std::string& fid, int widget, bool dragging)
        {
            auto* p = dynamic_cast<slps::PlotElement*>(doc->GetElementById(fid));
            if (!p || widget < 0)
            {
                mPlotRetry = true;
                return;
            }
            const float w = p->GetClientWidth() / dp, h = p->GetClientHeight() / dp;
            if (w <= 2.f || h <= 2.f)
            {
                mPlotRetry = true;
                return;
            }
            const SLColorWheelModel model  = wheelOf(kWidgets[widget]);
            const float             maxSat = model.getMaxSat();
            slps::Mesh              mesh;
            sswheel::face(mesh, w, h, model.getHue(), maxSat > 0.f ? model.getSat() / maxSat : 0.f, dragging, [](float a)
            {
                const LLVector3 c = SLColorWheelModel::ringColor(a);
                return sswheel::Rgb{ c.mV[VX], c.mV[VY], c.mV[VZ] };
            });
            if (p->setMesh(std::move(mesh)))
                changed = true;
        };
        for (const ssphotov::Group& g : mV.groups)
            for (const std::vector<ssphotov::Line>* list : { &g.lines, &g.extra })
                for (const ssphotov::Line& l : *list)
                {
                    if (l.kind == 7)
                        for (size_t k = 0; k < l.wheels.size(); ++k)
                            drawWheel(l.wheels[k].fid, plotWidget(l.id, int(k)), l.wheels[k].dragging);
                    else if (l.kind == 8)
                        draw(l.fid, plotWidget(l.id, 0));
                }
        return changed;
    }

    void presetsMenu(int id, Rml::Element* at)
    {
        if (id < 0 || id >= int(mLines.size()) || mLines[size_t(id)].line.widgets.size() < 2)
            return;
        const int           mw = mLines[size_t(id)].line.widgets[1];
        const slps::Widget* pw = pageWidget(mw);
        if (!pw || pw->items.empty())
            return;
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(pw->items.size()); ++i)
        {
            ssparts::MenuRow m = row(pw->items[size_t(i)], [this, mw, i]()
            {
                slps::Action a;
                a.act   = slps::A_CHOOSE;
                a.index = i;
                act(mw, a);
            });
            m.check = false;
            rows.push_back(std::move(m));
        }
        menuAt(std::move(rows), 180.f, at);
    }

    // The right button on a graph: the page's own menu (the tone curve's point menu).
    void plotMenu(int line, int k, float px, float py)
    {
        const int w = plotWidget(line, k);
        Rml::ElementDocument* doc = mHost.panelDocument();
        slps::Page::Menu menu;
        Scope*           sc = w >= 0 ? scopeOf(w) : nullptr;
        if (!sc || !doc)
            return;
        plotAction(line, k, slps::PH_RIGHT, px, py);
        if (!sc->page->contextMenu(menu) || menu.items.empty())
            return;
        std::vector<ssparts::MenuRow> rows;
        for (int i = 0; i < int(menu.items.size()); ++i)
        {
            ssparts::MenuRow m = row(menu.items[size_t(i)], [this, w, i]()
            {
                slps::Action a;
                a.act   = slps::A_CHOOSE;
                a.part  = slps::P_MENU;
                a.index = i;
                act(w, a);
            }, i < int(menu.checked.size()) && menu.checked[size_t(i)]);
            rows.push_back(std::move(m));
        }
        const float r = ratio();
        mMenuAt = nullptr;
        mHost.panelMenu(std::move(rows), (px - doc->GetAbsoluteLeft()) / r, (py - doc->GetAbsoluteTop()) / r, 200.f);
    }

    // ---- the swatches: the new color picker ----
    void pickColor(int id)
    {
        if (id < 0 || id >= int(mLines.size()))
            return;
        if (mLines[size_t(id)].light >= 0)
        {
            pickLight(id);
            return;
        }
        const int          w  = mLines[size_t(id)].line.widgets.front();
        const Widget&      cw = kWidgets[w];
        LLControlVariable* c  = cw.control ? gSavedSettings.getControl(cw.control) : nullptr;
        if (!c)
            return;
        const LLSD         old  = c->getValue();
        const std::string  name = cw.control;
        const auto         put  = [name, old](const LLColor4& color)
        {
            if (LLControlVariable* cc = gSavedSettings.getControl(name))
            {
                LLSD v = old;
                for (int i = 0; i < 3 && i < int(v.size()); ++i)
                    v[i] = LLSD::Real(color.mV[i]);
                cc->setValue(v);
            }
        };
        SSColorPickRequest r;
        r.owner   = mHost.panelOwner();
        r.title   = mLines[size_t(id)].line.label;
        r.subject = "Photo Studio";
        r.current = LLColor4(old.size() > 0 ? F32(old[0].asReal()) : 0.f, old.size() > 1 ? F32(old[1].asReal()) : 0.f,
                             old.size() > 2 ? F32(old[2].asReal()) : 0.f, 1.f);
        r.preview = [put](const LLColor4& color, float) { put(color); };
        r.choose  = [put](const LLColor4& color, float) { put(color); };
        r.revert  = [name, old]()
        {
            if (LLControlVariable* cc = gSavedSettings.getControl(name))
                cc->setValue(old);
        };
        r.valid = [alive = std::weak_ptr<bool>(mAlive)]()
        {
            const std::shared_ptr<bool> a = alive.lock();
            return a && *a;
        };
        ssNewUIOpenColorPicker(std::move(r));
    }

    // ---- typed values ----
    void commitField(int id, Rml::Element* input)
    {
        if (id < 0 || id >= int(mLines.size()) || !input)
            return;
        const LineDef& d    = mLines[size_t(id)];
        if (d.light >= 0)
        {
            const std::string typed = input->GetAttribute<Rml::String>("value", "");
            mRefresh = true;
            char* end = nullptr;
            const double v = std::strtod(typed.c_str(), &end);
            if (typed != mShownText && end != typed.c_str())
                SSCameraLight::set(sscamlight::Id(d.light), sscamlight::clampValue(sscamlight::Id(d.light), v));
            return;
        }
        const int      w    = d.line.widgets.front();
        const Widget&  cw   = kWidgets[w];
        const std::string text = input->GetAttribute<Rml::String>("value", "");
        mRefresh = true;
        if (text == mShownText)
            return;
        double raw = 0.0;
        if (!ssphoto::parseValue(d.fmt, text, raw))
            return; // (not a number: the value shows again)
        LLControlVariable* c = cw.control ? gSavedSettings.getControl(cw.control) : nullptr;
        if (c && d.fmt.unit != ssphoto::Unit::None && d.fmt.unit != ssphoto::Unit::Suffix)
        {
            c->setValue(LLSD::Real(llclamp(raw, double(cw.minV), double(cw.maxV))));
            return;
        }
        slps::Action a;
        a.act    = slps::A_TEXT;
        a.text   = llformat("%.6g", raw);
        a.submit = true;
        act(w, a);
    }

    void setPlace(int id, float pos)
    {
        if (id < 0 || id >= int(mLines.size()))
            return;
        const LineDef& d  = mLines[size_t(id)];
        if (d.light >= 0)
        {
            SSCameraLight::set(sscamlight::Id(d.light), sscamlight::valueAt(sscamlight::Id(d.light), pos));
            mRefresh = true;
            return;
        }
        const int      w  = d.line.widgets.front();
        const Widget&  cw = kWidgets[w];
        LLControlVariable* c = cw.control ? gSavedSettings.getControl(cw.control) : nullptr;
        if (c && d.fmt.unit != ssphoto::Unit::None && d.fmt.unit != ssphoto::Unit::Suffix)
        {
            c->setValue(LLSD::Real(ssphoto::fromPos(d.fmt, pos, cw.minV, cw.maxV, d.fmt.unit == ssphoto::Unit::EV ? 0.0 : cw.inc)));
            mRefresh = true;
            return;
        }
        slps::Action a;
        a.act      = slps::A_FRACTION;
        a.fraction = llclamp(pos, 0.f, 1.f);
        a.dragging = mDragging == id;
        act(w, a);
    }

    void switchGroup(int gi)
    {
        if (gi < 0 || gi >= int(mGroups.size()))
            return;
        const GroupDef& g = mGroups[size_t(gi)];
        if (g.sw < 0)
            return;
        // Switching a group on opens it (folding the others but the pinned), so what was just turned on is in view.
        bool wasOn = true;
        for (const ssphotov::Group& v : mV.groups)
            if (v.id == gi)
                wasOn = v.on;
        std::set<std::string>& open = mOpenByTab[page()];
        if (!wasOn && !open.count(g.name))
            ssphoto::toggleGroup(open, mPins, g.name);
        if (!g.bit.empty())
        {
            // grading has no master switch: RenderColorGrade is on while any grading group is (rules: switchGrading)
            const U32            bit  = bypassBit(g.bit);
            const ssphoto::Grade now{ gSavedSettings.getBOOL("RenderColorGrade"), LLPipeline::sGradeBypassMask };
            const ssphoto::Grade next = ssphoto::switchGrading(now, bit, !ssphoto::gradingOn(now, bit), kAllGrading);
            LLPipeline::sGradeBypassMask = next.mask;
            if (next.colorGrade != now.colorGrade)
                gSavedSettings.setBOOL("RenderColorGrade", next.colorGrade);
            mRefresh = true;
            return;
        }
        slps::Action a;
        a.act = slps::A_PRESS;
        act(g.sw, a);
    }

    void savePins() { gSavedSettings.setString(kPinsSetting, ssphoto::encodePins(mPins)); }

    // ---- the tip card: the row under the pointer (an element with a "tt" attribute), after the kit's rest ----
    bool syncTip(F64 now)
    {
        Rml::ElementDocument* d = mHost.panelDocument();
        Rml::Element* hover = d && d->IsVisible() && !(SSNewUI::leftDown()) ? d->GetContext()->GetHoverElement() : nullptr;
        Rml::Element* over  = nullptr;
        if (hover && hover->GetOwnerDocument() == d)
            for (Rml::Element* e = hover; e && e != d; e = e->GetParentNode())
                if (e->HasAttribute("tt"))
                {
                    over = e;
                    break;
                }
        if (over && over->GetAttribute<Rml::String>("tw", "").empty())
            over = nullptr; // (nothing to say beyond its caption)
        if (over != mTipOver)
        {
            mTipOver  = over;
            mTipSince = now;
        }
        // No tip card while a menu is open: it would sit over the menu the pointer is in.
        const bool show = over && now - mTipSince >= kTipRest && !mHost.panelMenuOpen();
        const auto attr = [&](const char* name) { return show ? over->GetAttribute<Rml::String>(name, "") : std::string(); };
        set(mV.tip, attr("tt"), "tip");
        set(mV.tipWhat, attr("tw"), "tipWhat");
        set(mV.tipLow, attr("tlo"), "tipLow");
        set(mV.tipHigh, attr("thi"), "tipHigh");
        std::vector<ssphotov::TipKey> keys;
        const std::string rows = attr("tk");
        // rows split by a new line (or '|' in the markup), the key from its line by a tab (or '~')
        for (size_t at = 0; at < rows.size();)
        {
            const size_t      nl  = std::min(rows.find_first_of("\n|", at), rows.size());
            const std::string row = rows.substr(at, nl - at);
            if (const size_t tab = row.find_first_of("\t~"); tab != std::string::npos)
                keys.push_back({ row.substr(0, tab), row.substr(tab + 1), !keys.empty() });
            at = nl + 1;
        }
        set(mV.tipKeys, keys, "tipKeys");
        Rml::Element* wrap = d ? d->GetElementById("pstip") : nullptr;
        if (!wrap)
            return false;
        if (!show)
        {
            const bool was = wrap->IsClassSet("shown");
            wrap->SetClass("shown", false);
            mTipLaidFor = nullptr;
            return was;
        }
        const float density = d->GetContext()->GetDensityIndependentPixelRatio();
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
        const bool ready = mTipLaidFor == over;
        mTipLaidFor = over;
        if (ready != wrap->IsClassSet("shown"))
            wrap->SetClass("shown", ready);
        return true;
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {});
        mEvents.onLeft("tab", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int t = a.num(0);
            if (t < 0 || t >= int(mV.tabs.size()) || t == mV.tab)
                return;
            mV.tab = t;
            sTabId = tabId(t);
            buildTab();
            mHost.panelHostTab(mV.hostTab);
        });
        mEvents.onLeft("look", [this](Rml::Event& e, const ssparts::EvArgs&) { lookMenu(e.GetCurrentElement()); });
        mEvents.onLeft("compare", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            // a still of the picture now, beside the live one (the wipe); its seam is a handle over the world (ssnewuiphotoscopes.cpp)
            if (mV.compare)
            {
                gSavedSettings.setS32("RenderReferenceWipeMode", 0);
                gPipeline.clearReferenceStill();
                ssNewUIPhotoSeam(false);
            }
            else
            {
                gPipeline.requestReferenceStill();
                gSavedSettings.setS32("RenderReferenceWipeMode", 1);
                ssNewUIPhotoSeam(true);
            }
            mRefresh = true;
        });
        mEvents.onLeft("fold", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int gi = a.num(0);
            if (gi < 0 || gi >= int(mGroups.size()))
                return;
            for (const ssphotov::Group& v : mV.groups)
                if (v.id == gi && v.hasSwitch && !v.on)
                    return; // (switched off: nothing to open, and the open groups stay)
            ssphoto::toggleGroup(mOpenByTab[page()], mPins, mGroups[size_t(gi)].name);
            mRefresh = true;
        });
        mEvents.onLeft("pin", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation(); // (not the fold)
            const int gi = a.num(0);
            if (gi < 0 || gi >= int(mGroups.size()))
                return;
            ssphoto::togglePin(mOpenByTab[page()], mPins, mGroups[size_t(gi)].name);
            savePins();
            mRefresh = true;
        });
        mEvents.onLeft("switch", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            switchGroup(a.num(0));
        });
        mEvents.onLeft("reset", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            const int gi = a.num(0);
            SLPhotoStudio* studio = SLPhotoStudio::find();
            if (!studio || gi < 0 || gi >= int(mGroups.size()))
                return;
            if (mGroups[size_t(gi)].light)
            {
                SSCameraLight::reset(); // (drops the personal lighting: back to the shared environment)
                mRefresh = true;
                return;
            }
            const std::vector<std::string> keys = groupKeys(mGroups[size_t(gi)]);
            studio->resetSettings(std::set<std::string>(keys.begin(), keys.end()), mGroups[size_t(gi)].title);
            mRefresh = true;
        });
        mEvents.onLeft("more", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int gi = a.num(0);
            if (gi < 0 || gi >= int(mGroups.size()))
                return;
            const std::string& n = mGroups[size_t(gi)].name;
            if (!mMore.erase(n))
                mMore.insert(n);
            mRefresh = true;
        });
        // camera mode's Camera presets tab
        mEvents.onLeft("camview", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            LLPresetsManager::preset_name_list_t names;
            LLPresetsManager::getInstance()->loadPresetNamesFromDir(PRESETS_CAMERA, names, DEFAULT_HIDE);
            const std::string current = gSavedSettings.getString("PresetCameraActive");
            std::vector<ssparts::MenuRow> rows;
            for (const std::string& name : names)
                rows.push_back(row(name, [this, name]()
                {
                    LLFloaterCamera::switchToPreset(name);
                    mRefresh = true;
                }, name == current));
            menuAt(std::move(rows), 200.f, e.GetCurrentElement());
        });
        mEvents.onLeft("camside", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            static const std::string views[] = { PRESETS_REAR_VIEW, PRESETS_FRONT_VIEW, PRESETS_SIDE_VIEW };
            const int i = a.num(0);
            if (i >= 0 && i < 3)
                LLFloaterCamera::switchToPreset(views[i]);
            mRefresh = true;
        });
        mEvents.onLeft("camload", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(mV.camSetups.size()))
                return;
            const std::string name = mV.camSetups[size_t(i)].label;
            if (SSCameraPresets::load(name))
                SSCameraModel::toast(camMessage("PresetLoaded", name));
            mCamArmed.clear();
            mRefresh = true;
        });
        mEvents.onLeft("camdel", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation(); // (not a load of its row)
            const int i = a.num(0);
            if (i < 0 || i >= int(mV.camSetups.size()))
                return;
            const std::string name = mV.camSetups[size_t(i)].label;
            if (mCamArmed == name) // the first click asks, the second deletes (a setup is a file)
            {
                SSCameraPresets::remove(name);
                mCamArmed.clear();
            }
            else
                mCamArmed = name;
            refreshCamera(false);
        });
        mEvents.onLeft("camsave", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            std::string name = mV.camSetupName;
            LLStringUtil::trim(name);
            if (name.empty())
                SSCameraModel::toast(LLTrans::getString("CameraModePresetTypeName"));
            else
                SSCameraModel::toast(camMessage(SSCameraPresets::save(name) ? "PresetSaved" : "PresetNotSaved", name));
            set(mV.camSetupName, std::string(), "camSetupName");
            refreshCamera(true);
        });
        mEvents.onLeft("video", [](Rml::Event&, const ssparts::EvArgs&) { SLVideoStudio::open(SLVideoStudio::PANEL_TRACK); });
        mEvents.onLeft("thaw", [this](Rml::Event&, const ssparts::EvArgs&) // the Sky frozen pill: the day cycle runs again
        {
            if (SLPhotoStudio* s = SLPhotoStudio::find())
                s->setDayFrozen(false);
            mRefresh = true;
        });
        mEvents.onLeft("unlockfocus", [this](Rml::Event&, const ssparts::EvArgs&) // the Focus locked pill
        {
            gSavedSettings.setBOOL("RenderFocusPointLocked", false);
            mRefresh = true;
        });
        mEvents.on("grab", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (e.GetParameter<int>("button", 0) == 0)
                mDragging = a.num(0);
        });
        mEvents.on("let", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (mDragging < 0)
                return;
            const int id = mDragging;
            mDragging    = -1;
            Rml::Element* input = e.GetCurrentElement();
            if (input && a.num(0) == id) // (the release ends the drag: a held lens dirt rebuilds now)
                setPlace(id, input->GetAttribute<float>("value", 0.f));
        });
        mEvents.on("pos", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            // Only the slider being dragged: RmlUi sends "change" when the data sets a slider too, and writing that back
            // would round a value nobody touched (and make a personal sky out of Lighting's).
            if (a.size() < 2 || mDragging != a.num(0))
                return;
            setPlace(a.num(0), a.real(1, 0.f));
        });
        mEvents.on("focus", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            Rml::Element* input = e.GetTargetElement();
            mShownText = input ? input->GetAttribute<Rml::String>("value", "") : std::string();
        });
        mEvents.on("field", [this](Rml::Event& e, const ssparts::EvArgs& a) { commitField(a.num(0), e.GetTargetElement()); });
        mEvents.on("part", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int id = a.num(0), k = a.num(1);
            Rml::Element* input = e.GetTargetElement();
            mRefresh = true;
            if (id < 0 || id >= int(mLines.size()) || k < 0 || k >= int(mLines[size_t(id)].line.widgets.size()) || !input)
                return;
            const std::string text = input->GetAttribute<Rml::String>("value", "");
            double v = 0.0;
            if (text == mShownText || !ssphoto::parseValue(ssphoto::Format(), text, v))
                return;
            slps::Action act_;
            act_.act    = slps::A_TEXT;
            act_.text   = llformat("%.6g", v);
            act_.submit = true;
            act(mLines[size_t(id)].line.widgets[size_t(k)], act_);
        });
        mEvents.onLeft("toggle", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int id = a.num(0);
            if (id < 0 || id >= int(mLines.size()))
                return;
            if (mLines[size_t(id)].light >= 0)
            {
                const sscamlight::Id lid = sscamlight::Id(mLines[size_t(id)].light);
                SSCameraLight::set(lid, SSCameraLight::get(lid) > 0.5 ? 0.0 : 1.0);
                mRefresh = true;
                return;
            }
            slps::Action p;
            p.act = slps::A_PRESS;
            act(mLines[size_t(id)].line.widgets.front(), p);
        });
        mEvents.onLeft("choose", [this](Rml::Event& e, const ssparts::EvArgs& a) { choiceMenu(a.num(0), e.GetCurrentElement()); });
        mEvents.onLeft("button", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int id = a.num(0), k = a.num(1);
            if (id < 0 || id >= int(mLines.size()) || k < 0 || k >= int(mLines[size_t(id)].line.widgets.size()))
                return;
            const int w = mLines[size_t(id)].line.widgets[size_t(k)];
            if (const slps::Widget* pw = pageWidget(w); pw && !pw->enabled)
                return;
            slps::Action p;
            p.act = slps::A_PRESS;
            act(w, p);
        });
        mEvents.onLeft("color", [this](Rml::Event&, const ssparts::EvArgs& a) { pickColor(a.num(0)); });
        mEvents.onLeft("dflt", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int id = a.num(0);
            SLPhotoStudio* studio = SLPhotoStudio::find();
            if (!studio || id < 0 || id >= int(mLines.size()))
                return;
            if (mLines[size_t(id)].light >= 0)
            {
                SSCameraLight::resetRow(sscamlight::Id(mLines[size_t(id)].light));
                mRefresh = true;
                return;
            }
            std::set<std::string> keys;
            for (int w : mLines[size_t(id)].line.widgets)
                if (const std::string k = dotKey(w); !k.empty())
                    keys.insert(k);
            if (keys.size() == 1)
                studio->resetSetting(*keys.begin(), studio->captionFor(*keys.begin()));
            else if (!keys.empty())
                studio->resetSettings(keys, mLines[size_t(id)].line.label);
            mRefresh = true;
        });
        mEvents.onLeft("undo", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (SLPhotoStudio* s = SLPhotoStudio::find())
                s->undo();
            mRefresh = true;
        });
        mEvents.onLeft("redo", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (SLPhotoStudio* s = SLPhotoStudio::find())
                s->redo();
            mRefresh = true;
        });
        mEvents.onLeft("revert", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (SLPhotoStudio* s = SLPhotoStudio::find())
                s->lookRevert();
            mRefresh = true;
        });
        mEvents.onLeft("saveas", [](Rml::Event&, const ssparts::EvArgs&)
        {
            if (SLPhotoStudio* s = SLPhotoStudio::find())
                s->lookSaveAs();
        });
        mEvents.onLeft("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.canSave) return; // nothing to save (the button is dimmed)
            if (SLPhotoStudio* s = SLPhotoStudio::find())
                s->lookSave();
            mSavedStale = true;
            mRefresh    = true;
        });
        mEvents.on("plot", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int   line = a.num(0), k = a.num(1);
            const float px = e.GetParameter<float>("mouse_x", 0.f), py = e.GetParameter<float>("mouse_y", 0.f);
            const int   button = e.GetParameter<int>("button", 0);
            if (plotWidget(line, k) < 0)
                return;
            if (button == 1)
            {
                plotMenu(line, k, px, py);
                return;
            }
            if (button != 0)
                return;
            mPlot = { line, k, px, py };
            plotAction(line, k, slps::PH_DOWN, px, py);
        });
        mEvents.on("plotdbl", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (e.GetParameter<int>("button", 0) != 0)
                return;
            mPlot.line = -1; // (a double click neutralizes a wheel, adds or removes a curve point: not a drag)
            plotAction(a.num(0), a.num(1), slps::PH_DOUBLE, e.GetParameter<float>("mouse_x", 0.f), e.GetParameter<float>("mouse_y", 0.f));
        });
        mEvents.on("wgrab", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (e.GetParameter<int>("button", 0) == 0)
                mWheelGrab = { a.num(0), a.num(1), 0.f, 0.f };
        });
        mEvents.on("wpos", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.size() < 3 || mWheelGrab.line != a.num(0) || mWheelGrab.k != a.num(1)) // (only the level being dragged)
                return;
            slps::Action m;
            m.act      = slps::A_FRACTION;
            m.part     = slps::P_MASTER;
            m.fraction = llclamp(a.real(2, 0.f), 0.f, 1.f);
            m.dragging = true;
            if (const int w = plotWidget(a.num(0), a.num(1)); w >= 0)
                act(w, m);
        });
        mEvents.on("wlet", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (mWheelGrab.line < 0)
                return;
            mWheelGrab.line = -1;
            Rml::Element* input = e.GetCurrentElement();
            if (const int w = plotWidget(a.num(0), a.num(1)); w >= 0 && input)
            {
                slps::Action m;
                m.act      = slps::A_FRACTION;
                m.part     = slps::P_MASTER;
                m.fraction = llclamp(input->GetAttribute<float>("value", 0.f), 0.f, 1.f);
                act(w, m);
            }
        });
        mEvents.onLeft("presets", [this](Rml::Event& e, const ssparts::EvArgs& a) { presetsMenu(a.num(0), e.GetCurrentElement()); });
        mEvents.onLeft("scopes", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            ssNewUIPhotoScopes(!ssNewUIPhotoScopesShown());
            mRefresh = true;
        });
        mEvents.onLeft("efpress", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            slps::Action p;
            p.act = slps::A_PRESS;
            effAct(a.num(0), a.num(1), p);
        });
        mEvents.onLeft("efbtn", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int role = effRole(a.num(0));
            const int base = role == 0 || role == 1 ? 2 : (role == 6 ? 1 : 0);
            slps::Action p;
            p.act = slps::A_PRESS;
            effAct(a.num(0), base + a.num(1), p);
        });
        mEvents.onLeft("fxlist", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mFxListOpen = !mFxListOpen;
            readEffects();
        });
        mEvents.onLeft("findclr", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            set(mV.findText, std::string(), "findText");
            mRefresh = true;
        });
        mEvents.onLeft("efsel", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            slps::Action p;
            p.act = slps::A_PRESS;
            effAct(a.num(0), 1, p);
        });
        mEvents.on("efgrab", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (e.GetParameter<int>("button", 0) == 0)
                mEfGrab = { a.num(0), a.num(1) };
        });
        mEvents.on("eflet", [this](Rml::Event&, const ssparts::EvArgs&) { mEfGrab = { -1, -1 }; });
        mEvents.on("efpos", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.size() < 3 || mEfGrab.first != a.num(0) || mEfGrab.second != a.num(1)) // (only the slider being dragged)
                return;
            slps::Action m;
            m.act      = slps::A_FRACTION;
            m.fraction = llclamp(a.real(2, 0.f), 0.f, 1.f);
            effAct(a.num(0), a.num(1), m);
        });
        mEvents.on("eftext", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            Rml::Element* input = e.GetTargetElement();
            mRefresh = true;
            if (!input)
                return;
            const std::string text = input->GetAttribute<Rml::String>("value", "");
            if (text == mShownText)
                return;
            slps::Action t;
            t.act    = slps::A_TEXT;
            t.text   = text;
            t.submit = true;
            effAct(a.num(0), a.num(1), t);
        });
        mEvents.onLeft("efchoose", [this](Rml::Event& e, const ssparts::EvArgs& a) { effChoose(a.num(0), a.num(1), e.GetCurrentElement()); });
        mEvents.onLeft("efcolor", [this](Rml::Event&, const ssparts::EvArgs& a) { effColor(a.num(0), a.num(1)); });
        mEvents.onLeft("efgrip", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            slps::Action p;
            p.act = slps::A_PRESS;
            effAct(a.num(0), 1, p); // (selects it)
            mGrip.row  = a.num(0);
            mGripFresh = false;
        });
        mEvents.onLeft("turnon", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int gi = a.num(0);
            if (gi < 0 || gi >= int(mV.groups.size()) || mV.groups[size_t(gi)].needControl.empty())
                return;
            if (gSavedSettings.getControl(mV.groups[size_t(gi)].needControl))
                gSavedSettings.setBOOL(mV.groups[size_t(gi)].needControl, true);
            mRefresh = true;
        });
        mEvents.onLeft("classic", [this](Rml::Event&, const ssparts::EvArgs&) { mHost.panelClassic(); });
    }

    static std::string sTabId; // the tab last shown (the next open shows it again, when its host has it)

    Host&                                   mHost;
    std::vector<HostTab>                    mHostTabs;
    std::shared_ptr<bool>                   mAlive = std::make_shared<bool>(true); // (the color picker asks)
    ssphotov::View                          mV;
    ssparts::Events                         mEvents;
    mutable std::map<std::string, Scope>    mScopes; // by catalog page
    struct FindResult { int line; std::string place; };
    std::vector<FindResult>                 mFindResults;
    std::string                             mFindApplied;
    int                                     mFindBase = 0; // mLines from here are Find's
    std::vector<GroupDef>                   mGroups;
    std::vector<LineDef>                    mLines;
    std::map<std::string, std::set<std::string>> mOpenByTab;
    std::set<std::string>                   mPins, mMore;
    std::string                             mShownText, mSavedName;
    LLSD                                    mSaved;
    bool                                    mSavedStale = false;
    Rml::Element*                           mTipOver = nullptr;
    Rml::Element*                           mTipLaidFor = nullptr;
    F64                                     mTipSince = 0.0;
    F64                                     mNextRead = 0.0;
    int                                     mDragging = -1;
    int                                     mLit = -1; // a Lighting row whose color picker is open
    struct PlotHold { int line = -1, k = 0; float x = 0.f, y = 0.f; }; // a drawing pressed (the last pointer in px)
    PlotHold                                mPlot, mWheelGrab;
    std::string                             mCamArmed; // the saved setup whose x was pressed once
    std::pair<int, int>                     mEfGrab{ -1, -1 }; // the effect setting's slider being dragged (row, widget)
    Rml::Element*                           mMenuAt = nullptr; // the button whose menu is open (it toggles)
    bool                                    mFxListOpen = true; // the Effects tab's "In this order" list
    std::unique_ptr<SLPhotoStudioEffectsPage> mEffects;
    std::vector<slps::Row>                  mEffRows;
    struct GripHold { int row = -1; };
    GripHold                                mGrip;
    bool                                    mGripFresh = false;
    bool                                    mPlotRetry = false;
    bool                                    mRefresh = true, mClosed = false;
};
std::string PhotoStudioPanel::sTabId;
} // namespace

std::unique_ptr<SSPhotoStudioPanel> SSPhotoStudioPanel::make(Host& host) { return std::make_unique<PhotoStudioPanel>(host); }
