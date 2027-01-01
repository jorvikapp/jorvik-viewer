// #703 The model window (decision 27, boards 31 to 31e): one model file on one page, built round what people judge it
// by, how it looks from where others stand and its land impact. On the window framework (ssnewuiwindow.h); the document
// SSNewUIModelDocs::kModelRml, its model ssnewuimodelview.h.
//
// The engine is the classic model uploader, kept hidden and driven by SSNewUIModelEngine (ssnewuimodelengine.h): the
// window claims it (first, ahead of the Upload window's rows), opens the file in it, pumps it each sync and reads its
// facts and its quote. The quote is asked when the model is read and about a second after the last change, one at a
// time (ssmodel::QuoteClock); Upload waits for a quote of exactly the settings shown (ssmodel::gate), and the fee on the
// button is the consent (owner, 2026-12-06). The preview is the uploader's own texture (LLModelPreview, drawn only when
// it changed), shown through SSRmlUiAtlas::viewerImageSource; a drag orbits, the wheel zooms.
//
// Closing it stops an analysis and lets the hidden uploader go (bulk mode off, the classic driver back); an upload in
// flight carries on under the progress bar. "Open classic model uploader" shows the same uploader with the same model and
// settings, and the window closes.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "jvcurrency.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuimodeldocs.h"
#include "ssnewuimodelbundle.h"
#include "ssnewuimodelengine.h"
#include "ssuploadmaterialrules.h"
#include "ssnewuimodelrules.h"
#include "ssnewuimodelview.h"
#include "ssnewuiimagepreviewrules.h"
#include "ssrmluiatlas.h"

#include "llagentbenefits.h"
#include "llcallbacklist.h"
#include "lldir.h"
#include "llfilepicker.h"
#include "llinventorymodel.h"
#include "llmodelpreview.h"
#include "llresmgr.h"
#include "llstatusbar.h"
#include "lltrans.h"
#include "lluploadqueue.h"
#include "llviewercontrol.h"
#include "llviewermenufile.h"
#include "llviewertexture.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>

#include <functional>
#include <map>
#include <memory>

namespace
{
constexpr char  kKind[]       = "model";
constexpr float kPanelW       = 960.f, kPanelH = 660.f; // board 31
constexpr F64   kTouchPeriod  = 0.5;  // s: the preview's lease kept (the atlas forgets one unused for 30 s)
constexpr F64   kRecapture    = 0.25; // s: the document captured again after the preview was drawn
constexpr int   kPreviewSize  = 512;  // the uploader's preview texture (LLFloaterModelPreview::initModelPreview)

std::string word(const char* name) { return LLTrans::getString(name); }
std::string word(const char* name, const LLStringUtil::format_map_t& args) { return LLTrans::getString(name, args); }
std::string num(double v, int decimals)
{
    return llformat("%.*f", decimals, v);
}
// 4,812
std::string count(int n)
{
    std::string out;
    LLResMgr::getInstance()->getIntegerString(out, n);
    return out;
}
// "8 m", "2.8 m": a decimal below 10 m, where it matters
std::string metres(double d)
{
    LLStringUtil::format_map_t args;
    std::string v = d < 10.0 ? llformat("%.1f", d) : llformat("%.0f", d);
    if (v.size() > 2 && v.compare(v.size() - 2, 2, ".0") == 0)
        v.resize(v.size() - 2);
    args["[DIST]"] = v;
    return word("NewUIModelMetres", args);
}
std::string percent(double t)
{
    return llformat("%.2f%%", 100.0 * std::min(1.0, std::max(0.0, t)));
}

const char* levelKey(int lod)
{
    switch (lod)
    {
    case 0: return "NewUIModelLevelLowest";
    case 1: return "NewUIModelLevelLow";
    case 2: return "NewUIModelLevelMedium";
    default: return "NewUIModelLevelHigh";
    }
}
const char* sourceKey(ssmodel::LevelChoice::Src src)
{
    switch (src)
    {
    case ssmodel::LevelChoice::FromFile: return "NewUIModelSourceFromFile";
    case ssmodel::LevelChoice::SameAsAbove: return "NewUIModelSourceSameAsAbove";
    case ssmodel::LevelChoice::OwnFile: return nullptr; // (its file's name)
    case ssmodel::LevelChoice::Generated:
    default: return "NewUIModelSourceGenerated";
    }
}
const char* collidesKey(ssmodel::Collides c)
{
    switch (c)
    {
    case ssmodel::Collides::Box: return "NewUIModelCollidesBox";
    case ssmodel::Collides::ConvexHulls: return "NewUIModelCollidesHulls";
    case ssmodel::Collides::File: return "NewUIModelCollidesFile";
    case ssmodel::Collides::LowestDetail:
    default: return "NewUIModelCollidesLowest";
    }
}
// What fills a problem's text and its fix ([MODEL]: the model's name).
LLStringUtil::format_map_t problemArgs(const ssmodel::Problem& p, const std::string& model)
{
    LLStringUtil::format_map_t args;
    args["[MODEL]"] = model;
    args["[LEVEL]"] = word(levelKey(p.lod));
    args["[COUNT]"] = llformat("%d", p.count);
    args["[MOST]"]  = llformat("%d", p.most);
    args["[RAW]"]   = p.raw;
    std::string names;
    for (size_t i = 0; i < p.names.size(); ++i)
        names += (i == 0 ? std::string() : i + 1 == p.names.size() ? " " + word("NewUIModelAnd") + " " : std::string(", ")) +
                 p.names[i];
    args["[NAMES]"] = names;
    args["[ARE]"]   = word(p.names.size() == 1 ? "NewUIModelIs" : "NewUIModelAre");
    return args;
}

class ModelWindow final : public SSNewUIWindow
{
public:
    ModelWindow(const std::string& file, const LLUUID& into, std::shared_ptr<SSModelHandoff> handoff)
        : mFile(file), mInto(into), mHandoff(std::move(handoff))
    {
        *mSlot = mHandoff;
    }
    ~ModelWindow() override { *mAlive = false; }

    const char* rml() const override { return SSNewUIModelDocs::kModelRml; }
    const char* model() const override { return "model"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        fillWords();
        return ssmodelv::bind(m, mV, mEvents.dispatcher());
    }
    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        mNow = now;
        setTitle(gDirUtilp->getBaseFileName(mFile));
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!mOpened)
            tryOpen();
        else if (!engine.held(this))
        {
            // the classic uploader took the model over (its classic way in, under the bypass): nothing is left here
            SSNewUIWindows::instance().close(this);
            return false;
        }
        if (engine.held(this))
        {
            engine.pump(now);
            if (LLModelPreview* mp = dynamic_cast<LLModelPreview*>(engine.preview()))
            {
                if (mp->needsRender())
                    mRecaptureUntil = now + kRecapture; // (drawn this frame: the document shows it)
            }
        }
        refresh(now);
        return now < mRecaptureUntil;
    }
    void onClosed() override
    {
        *mAlive = false;
        mClosed = true;
        forgetPicture();
        handBack();
        if (mHandoff && mHandoff->closed)
            mHandoff->closed();
        // an analysis stops; an upload in flight carries on under the bar, and the uploader is let go when it reports
        SSNewUIModelEngine::instance().release(this);
    }
    bool closeRequested() override { return true; }
    // A drag on the preview orbits round the model; one on the tracks moves the distance (a track's name only picks).
    bool wantsDrag(Rml::Element* hover) override
    {
        if (!SSNewUIModelEngine::instance().held(this))
            return false;
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
        {
            if (e->IsClassSet("mtn"))
                return false;
            if (e->GetId() == "mdist")
            {
                mDragOn = DragOn::Distance;
                return true;
            }
            if (e->GetId() == "msl-fit" || e->GetId() == "msl-simplify")
            {
                mDragOn = e->GetId() == "msl-fit" ? DragOn::Fit : DragOn::Simplify;
                return true;
            }
            if (e->GetId() == "mpreview")
            {
                mDragOn  = DragOn::Orbit;
                mOrbited = false;
                return true;
            }
        }
        return false;
    }
    void dragMove(S32 dx, S32 dy) override
    {
        if (mDragOn == DragOn::Distance)
        {
            // (dx: UI units; the track in dp)
            if (mTrackW > 0.f)
                setDistanceAt((mTrackX0 + float(dx) * SSNewUIWindows::instance().density() / ratio()) / mTrackW);
            return;
        }
        if (mDragOn == DragOn::Fit || mDragOn == DragOn::Simplify)
        {
            if (mSliderW > 0.f)
                setStep(mDragOn == DragOn::Fit, (mSliderX0 + float(dx) * SSNewUIWindows::instance().density() / ratio()) / mSliderW);
            return;
        }
        if (std::abs(dx) > 3 || std::abs(dy) > 3)
            mOrbited = true; // a drag, not a click: nothing is picked
        SSNewUIModelEngine::instance().orbit(dx - mDragX, dy - mDragY);
        mDragX = dx;
        mDragY = dy;
    }
    void dragEnd() override { mDragX = mDragY = 0; }
    bool classicOff() const override
    {
        const SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        return !engine.held(this) || engine.uploading();
    }
    // Open classic model uploader: the same model with its settings, in the classic window; this one closes.
    void openClassic()
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading())
            return;
        engine.showClassic();
        SSNewUIWindows::instance().close(this);
    }
    const std::string& file() const { return mFile; }
    bool fromRow() const { return mHandoff != nullptr; }
    bool uploadedHere() const { return mUploadedHere; } // this window uploaded its model (its own state, not the engine's)
    // Opened another way, it takes the Upload window's row for its file (one file, one path); an upload already going
    // reports to the row too (through the slot).
    void adopt(std::shared_ptr<SSModelHandoff> handoff)
    {
        mHandoff = std::move(handoff);
        *mSlot   = mHandoff;
    }

private:
    // The engine claimed and the file opened in it; while the classic uploader holds it, this asks again each sync.
    void tryOpen()
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.claim(this, true))
            return;
        ssmodel::Settings s;
        s.name = nameFromFile();
        // #703 (stage 3, board 32): Materials go on, and Include textures: off for a .glb (it may come with materials,
        // which replace its flat textures), else what Settings > Uploads says
        s.putOnFirstRez = gSavedSettings.getString("UploadMaterialsGoOn") != "never";
        {
            const std::string ext = gDirUtilp->getExtension(mFile);
            const bool gltf = ext == "glb" || ext == "gltf";
            s.textures = gltf ? false : gSavedSettings.getBOOL("UploadFlatTextures");
        }
        if (mHandoff && mHandoff->hasSettings)
            s = mHandoff->settings; // (a row's: its name, its levels and physics as it was quoted with)
        mOpened = engine.open(mFile, s);
        mMatsOn = s.materials; // #703 stage 3: the materials switch and Put them on, as the row or the settings had them
        mPutOn  = s.putOnFirstRez;
        startScan();
    }

    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }

    void fillWords()
    {
        ssmodelv::Words& w = mV.w;
        w.high       = word("NewUIModelLevelHigh");
        w.medium     = word("NewUIModelLevelMedium");
        w.low        = word("NewUIModelLevelLow");
        w.lowest     = word("NewUIModelLevelLowest");
        w.collidesAs   = word("NewUIModelCollidesAs");
        w.advanced     = word("NewUIModelAdvanced");
        w.shapeFrom    = word("NewUIModelShapeFrom");
        w.fit          = word("NewUIModelFit");
        w.looser       = word("NewUIModelLooser");
        w.closer       = word("NewUIModelCloser");
        w.hullsAtMost  = word("NewUIModelHullsAtMost");
        w.closeHoles   = word("NewUIModelCloseHoles");
        w.simplify     = word("NewUIModelSimplify");
        w.less         = word("NewUIModelLess");
        w.more         = word("NewUIModelMore");
        w.analyseAgain = word("NewUIModelAnalyseAgain");
        w.name            = word("NewUIModelName");
        w.rootLink        = word("NewUIModelRootLink");
        w.skinWeights     = word("NewUIModelSkinWeights");
        w.jointPositions  = word("NewUIModelJointPositions");
        w.lockScale       = word("NewUIModelLockScale");
        w.scale           = word("NewUIModelScale");
        w.includeTextures = word("NewUIModelIncludeTextures");
        w.materials       = word("NewUIModelMaterials");
        w.matsSwitch      = word("NewUIModelMatsSwitch");
        w.matFace         = word("NewUIModelMatFace");
        w.matTextures     = word("NewUIModelMatTextures");
        w.matFee          = word("NewUIModelMatFee");
        w.putThemOn       = word("NewUIModelPutThemOn");
        w.into            = word("NewUIModelInto");
        // each Advanced row keeps its classic name on pointing
        std::string* titles[5] = { &w.tShape, &w.tFit, &w.tHulls, &w.tHoles, &w.tSimplify };
        for (int row = 0; row < 5; ++row)
            *titles[row] = word(ssmodel::classicNameKey(row));
        w.landImpact = word("NewUIModelLandImpact");
        w.uploadFee  = word("NewUIModelUploadFee");
        w.detail     = word("NewUIModelSectionDetail");
        w.rigging    = word("NewUIModelSectionRigging");
        w.physics    = word("NewUIModelSectionPhysics");
        w.size       = word("NewUIModelSectionSize");
        w.loadAgain  = word("NewUIModelLoadAgain");
        w.tryAgain   = word("NewUIModelTryAgain");
        w.uploadAgain = word("NewUIModelUploadAgain");
        w.chooseFile  = word("NewUIModelChooseFile");
        w.reloadFiles = word("NewUIModelReloadFiles");
        w.cancel = word("NewUIModelCancel");
        w.reloadTip   = word("NewUIModelReloadTip");
        w.setsIt     = word("NewUIModelSetsIt");
    }

    template <class T> void put(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }

    // The engine's facts and quote into the view.
    void refresh(F64 now)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        const bool          held   = engine.held(this);
        const SSModelFacts& f      = engine.facts();
        const SSModelQuote& q      = engine.quote();

        // the header's status: "model, 2 links" or "model, rigged"
        std::string status;
        if (held && f.read)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = llformat("%d", (int)f.links.size());
            status = f.rigged ? word("NewUIModelStatusRigged")
                   : f.links.size() > 1 ? word("NewUIModelStatusLinks", args) : word("NewUIModelStatusOne");
        }
        setHeadStatus(status);

        showPicture(now, held);

        // the view toggles; Skin weights and Joints only for a rigged model
        std::vector<ssmodelv::ToggleV> toggles;
        auto toggle = [&](const char* key, const char* option)
        {
            toggles.push_back({ word(key), engine.viewing(option) });
            mToggleOptions.push_back(option);
        };
        mToggleOptions.clear();
        toggle("NewUIModelViewTextures", "show_textures");
        if (f.rigged)
        {
            toggle("NewUIModelViewSkinWeights", "show_skin_weight");
            toggle("NewUIModelViewJoints", "show_joint_positions");
        }
        toggle("NewUIModelViewEdges", "show_edges");
        toggle("NewUIModelViewPhysics", "show_physics");
        put(mV.toggles, toggles, "toggles");
        put(mV.rigged, f.rigged, "rigged");

        refreshDistance(held && f.read ? f : SSModelFacts());
        refreshDetail(held && f.read ? f : SSModelFacts(), engine.settings());
        refreshPhysics(held && f.read ? f : SSModelFacts(), engine.settings());
        refreshRest(held && f.read ? f : SSModelFacts(), engine.settings(), q);
        refreshMaterials(held && f.read ? f : SSModelFacts(), engine.settings(), q);

        // the land impact: always shown, the largest part marked
        const bool quoted = held && q.fee >= 0;
        put(mV.li, quoted ? llformat("%d", ssmodel::landImpactShown(q.landImpact)) : std::string("\xE2\x80\x93"), "li");
        put(mV.fee, quoted ? JVCurrency::prefix() + llformat("%d", q.fee) : std::string("\xE2\x80\x93"), "fee");
        std::vector<ssmodelv::PartV> parts;
        if (quoted)
        {
            const int sets = ssmodel::largestPart(q.download, q.physics, q.server);
            parts.push_back({ word("NewUIModelDownload"), num(q.download, 1), sets == 0 });
            parts.push_back({ word("NewUIModelPhysicsPart"), num(q.physics, 1), sets == 1 });
            parts.push_back({ word("NewUIModelServer"), num(q.server, 1), sets == 2 });
        }
        put(mV.parts, parts, "parts");
        // a rigged model's land impact counts when it is rezzed; worn, it counts as complexity
        put(mV.liNote, held && f.rigged ? word("NewUIModelLiWorn") : std::string(), "liNote");

        // the problems, each on its section
        std::vector<ssmodelv::ProbV> probs;
        if (held)
        {
            for (const ssmodel::Problem& p : f.problems)
                probs.push_back(problemView(p, engine.settings()));
        }
        put(mV.probs, probs, "probs");

        refreshFooter();
    }

    // A track per link on one scale (closer at the near end), the ticks, the handle at the distance, and the line over
    // the preview naming each link's level there.
    void refreshDistance(const SSModelFacts& f)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        std::vector<double> radii;
        for (const SSModelLink& link : f.links)
            radii.push_back(ssmodel::lodRadius(link.extent));
        mTrackEnd       = ssmodel::trackEnd(radii);
        const double d  = engine.distance();
        std::vector<ssmodelv::TrackV> tracks;
        std::string                   levels;
        for (size_t i = 0; i < f.links.size(); ++i)
        {
            const ssmodel::Switches sw = ssmodel::switchesFor(radii[i]);
            const double p3 = ssmodel::trackPos(sw.high, mTrackEnd);
            const double p2 = ssmodel::trackPos(sw.medium, mTrackEnd);
            const double p1 = ssmodel::trackPos(sw.low, mTrackEnd);
            ssmodelv::TrackV t;
            t.name   = f.links[i].name.empty() ? llformat("%d", int(i + 1)) : f.links[i].name;
            t.w3     = percent(p3);
            t.w2     = percent(p2 - p3);
            t.w1     = percent(p1 - p2);
            t.picked = engine.picked() == S32(i);
            t.cur    = ssmodel::lodAt(d, radii[i]);
            tracks.push_back(t);
            LLStringUtil::format_map_t a;
            a["[LINK]"]  = t.name;
            a["[LEVEL]"] = word(levelKey(t.cur));
            levels += (levels.empty() ? std::string() : std::string(", ")) + word("NewUIModelLinkLevel", a);
        }
        std::vector<ssmodelv::TickV> ticks;
        if (!tracks.empty())
        {
            const std::vector<double> at = ssmodel::trackTicks(mTrackEnd);
            for (size_t i = 0; i < at.size(); ++i)
            {
                const bool end = i + 1 == at.size();
                ticks.push_back({ metres(at[i]), end ? std::string("auto") : percent(ssmodel::trackPos(at[i], mTrackEnd)), end });
            }
        }
        std::string line;
        if (d > 0.0 && !tracks.empty())
        {
            LLStringUtil::format_map_t a;
            a["[DIST]"]   = metres(d);
            a["[LEVELS]"] = levels;
            line          = word("NewUIModelAtDistance", a);
        }
        put(mV.tracks, tracks, "tracks");
        put(mV.ticks, ticks, "ticks");
        put(mV.handle, percent(ssmodel::trackPos(d, mTrackEnd)), "handle");
        put(mV.atLine, line, "atLine");
    }
    // The distance at a place on the tracks (0 the near end, 1 the far one); the preview draws each link at its level.
    void setDistanceAt(float t)
    {
        const double at = t < 0.005f ? 0.0 : ssmodel::trackDistance(t, mTrackEnd);
        SSNewUIModelEngine::instance().setDistance(at);
    }

    // Detail: a row per level, High to Lowest, where it comes from, its triangles and its share of High; the note on
    // the link that reaches Lowest nearest; folded, one line.
    void refreshDetail(const SSModelFacts& f, const ssmodel::Settings& s)
    {
        std::vector<ssmodelv::LevelV> rows;
        std::string note, sum;
        if (f.read)
        {
            const int high = f.levels[LLModel::LOD_HIGH].tris;
            for (int lod = LLModel::LOD_HIGH; lod >= LLModel::LOD_IMPOSTOR; --lod)
            {
                const SSModelLevel& l = f.levels[lod];
                ssmodelv::LevelV v;
                v.name = word(levelKey(lod));
                v.tris = count(l.tris);
                if (lod == LLModel::LOD_HIGH)
                {
                    v.src = word("NewUIModelSourceFromFile"); // (the model itself: no choice)
                }
                else
                {
                    const ssmodel::LevelChoice& c = s.levels[LLModel::LOD_MEDIUM - lod];
                    const char* key = sourceKey(c.src);
                    v.src   = key ? word(key) : gDirUtilp->getBaseFileName(c.file);
                    v.menu  = true;
                    v.gen   = c.src == ssmodel::LevelChoice::Generated;
                    v.share = ssmodel::share(l.tris, high);
                    // (the dropdown's tooltip: the whole name, and how it was found)
                    if (c.src == ssmodel::LevelChoice::OwnFile && l.foundByName)
                    {
                        LLStringUtil::format_map_t a;
                        a["[FILE]"]  = gDirUtilp->getBaseFileName(c.file);
                        a["[MODEL]"] = gDirUtilp->getBaseFileName(mFile);
                        v.found      = word("NewUIModelFoundByName", a);
                    }
                    else if (c.src == ssmodel::LevelChoice::OwnFile)
                        v.found = gDirUtilp->getBaseFileName(c.file);
                }
                rows.push_back(v);
            }
            // the link that shows Lowest nearest: what it leaves, and from how far
            int    nearest = -1;
            double from    = 0.0;
            for (size_t i = 0; i < f.links.size(); ++i)
            {
                const double low = ssmodel::switchesFor(ssmodel::lodRadius(f.links[i].extent)).low;
                if (nearest < 0 || low < from)
                {
                    nearest = int(i);
                    from    = low;
                }
            }
            if (nearest >= 0)
            {
                LLStringUtil::format_map_t a;
                a["[LINK]"]  = f.links[size_t(nearest)].name.empty()
                                   ? (s.name.empty() ? gDirUtilp->getBaseFileName(mFile) : s.name)
                                   : f.links[size_t(nearest)].name;
                a["[COUNT]"] = count(f.links[size_t(nearest)].tris[LLModel::LOD_IMPOSTOR]);
                a["[DIST]"]  = metres(from);
                note         = word("NewUIModelLowestNote", a);
            }
            sum = ssNewUIModelDetailSum(f, s);
        }
        put(mV.levels, rows, "levels");
        put(mV.lowestNote, note, "lowestNote");
        put(mV.detailSum, sum, "detailSum");
    }
    // A level's own file: the source menu's Load a file..., or the button beside it (Medium, Low, Lowest).
    void pickLevelFile(int lod)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading() || lod < LLModel::LOD_IMPOSTOR || lod > LLModel::LOD_MEDIUM)
            return;
        const int i = LLModel::LOD_MEDIUM - lod;
        LLFilePickerReplyThread::startPicker(
            [this, alive = mAlive, i](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                if (*alive && !files.empty())
                    chooseLevel(i, { ssmodel::LevelChoice::OwnFile, 0, files.front() });
            },
            LLFilePicker::FFLOAD_MODEL, false);
    }
    // Physics from a file: Collides as's A file..., or the button beside it.
    void pickPhysicsFile()
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading())
            return;
        LLFilePickerReplyThread::startPicker(
            [this, alive = mAlive](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                if (*alive && !files.empty())
                {
                    const std::string file = files.front();
                    change([file](ssmodel::Settings& s)
                    {
                        s.collides    = ssmodel::Collides::File;
                        s.physicsFile = file;
                    });
                }
            },
            LLFilePicker::FFLOAD_MODEL, false);
    }

    // A level's source menu: From the file only for a level the model's own file has, Generated, Same as the level
    // above, Load a file... (each choice goes to the engine, which quotes again after it).
    void openSourceMenu(int lod, Rml::Element* at)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading() || lod < LLModel::LOD_IMPOSTOR || lod > LLModel::LOD_MEDIUM || !doc || !at)
            return;
        const SSModelFacts&         f   = engine.facts();
        const int                   i   = LLModel::LOD_MEDIUM - lod;
        const ssmodel::LevelChoice  cur = engine.settings().levels[i];
        std::vector<ssparts::MenuRow> rows;
        auto row = [&](const char* key, bool on, ssmodel::LevelChoice c)
        {
            ssparts::MenuRow r;
            r.label = word(key);
            r.check = true;
            r.on    = on;
            r.run   = [this, alive = mAlive, i, c]()
            {
                if (*alive)
                    chooseLevel(i, c);
            };
            rows.push_back(std::move(r));
        };
        if (f.inFile[lod])
        {
            row("NewUIModelSourceFromFile", cur.src == ssmodel::LevelChoice::FromFile, { ssmodel::LevelChoice::FromFile, 0, "" });
        }
        row("NewUIModelSourceGenerated", cur.src == ssmodel::LevelChoice::Generated,
            { ssmodel::LevelChoice::Generated, cur.src == ssmodel::LevelChoice::Generated ? cur.triangles : 0, "" });
        row("NewUIModelSourceSameAsAbove", cur.src == ssmodel::LevelChoice::SameAsAbove, { ssmodel::LevelChoice::SameAsAbove, 0, "" });
        ssparts::MenuRow load;
        load.label = word("NewUIModelSourceLoadFile");
        load.check = true;
        load.on    = cur.src == ssmodel::LevelChoice::OwnFile;
        load.run   = [this, alive = mAlive, lod]()
        {
            if (*alive)
                pickLevelFile(lod);
        };
        rows.push_back(std::move(load));
        const float r = ratio();
        const float x = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float y = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        showMenu(std::move(rows), x, y, {}, 200.f);
    }
    void chooseLevel(int i, const ssmodel::LevelChoice& c)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading() || i < 0 || i > 2)
            return;
        ssmodel::Settings s = engine.settings();
        s.levels[i]         = c;
        engine.apply(s, mNow);
    }
    // A generated level's triangles, typed (on Enter or leaving the field); a number above 0, else it shows the
    // level's own again.
    void typedTriangles(int row, Rml::Event& e)
    {
        if (e.GetType() == "change" && !e.GetParameter<bool>("linebreak", false))
            return;
        auto* input = dynamic_cast<Rml::ElementFormControl*>(e.GetTargetElement());
        const int lod = LLModel::LOD_HIGH - row;
        if (!input || lod < LLModel::LOD_IMPOSTOR || lod > LLModel::LOD_MEDIUM)
            return;
        std::string digits;
        for (char c : input->GetValue())
            if (c >= '0' && c <= '9')
                digits += c;
        const int n = digits.empty() || digits.size() > 7 ? 0 : std::stoi(digits);
        const int i = LLModel::LOD_MEDIUM - lod;
        if (n <= 0 || SSNewUIModelEngine::instance().settings().levels[i].src != ssmodel::LevelChoice::Generated)
        {
            dirty("levels"); // (the field shows the level's own again)
            return;
        }
        chooseLevel(i, { ssmodel::LevelChoice::Generated, n, "" });
    }

    // Physics (board 31c): chosen by what it does; Analyse and its result only for Convex hulls, its methods under
    // Advanced; while worn it is not used (the section stays: it counts when rezzed).
    void refreshPhysics(const SSModelFacts& f, const ssmodel::Settings& s)
    {
        const bool hulls = f.read && ssmodel::needsAnalyse(s.collides);
        std::string collides = f.read ? word(collidesKey(s.collides)) : std::string();
        if (f.read && s.collides == ssmodel::Collides::File && !s.physicsFile.empty())
            collides = gDirUtilp->getBaseFileName(s.physicsFile);
        std::string result;
        if (hulls && f.analysing)
        {
            result = word("NewUIModelAnalysing");
        }
        else if (hulls && f.hulls > 0)
        {
            LLStringUtil::format_map_t a;
            a["[HULLS]"]  = count(f.hulls);
            a["[POINTS]"] = count(f.hullPoints);
            result        = word("NewUIModelHulls", a);
        }
        else if (const char* key = hulls ? ssmodel::hullsNoteKey(s.collides, f.hulls, f.analysing) : nullptr)
        {
            LLStringUtil::format_map_t a; // (until Analyse, the level the hulls would be made from is the physics)
            a["[LEVEL]"] = word(levelKey(std::min(3, std::max(0, s.adv.shapeFrom))));
            result       = word(key, a);
        }
        const std::string sum = ssNewUIModelPhysicsSum(f, s);
        put(mV.collides, collides, "collides");
        put(mV.analyseOn, hulls, "analyseOn");
        put(mV.analyse, word(f.analysing ? "NewUIModelStopAnalyse" : "NewUIModelAnalyse"), "analyse");
        put(mV.hullsNote, result, "hullsNote");
        put(mV.physicsNote, f.read && f.rigged && s.skin ? word("NewUIModelPhysicsWorn") : std::string(), "physicsNote");
        put(mV.physicsSum, sum, "physicsSum");
        put(mV.shapeFromV, word(levelKey(std::min(3, std::max(0, s.adv.shapeFrom)))), "shapeFrom");
        put(mV.fitAt, percent(std::min(5, std::max(0, s.adv.fit)) / 5.0), "fitAt");
        put(mV.hullsMax, llformat("%d", s.adv.hullsAtMost), "hullsMax");
        put(mV.closeHoles, s.adv.closeHoles, "closeHoles");
        put(mV.simplifyAt, percent(ssmodel::simplifyStep(s.adv.pointsPerHull) / 5.0), "simplifyAt");
    }
    // Name and Root link, Rigging, Size and textures (boards 31b, 31e).
    // (read once: the level order comes from the model's files in its folder)
    const std::string& nameFromFile()
    {
        if (!mNameRead)
        {
            mNameOfFile = ssNewUIModelNameFromFile(mFile);
            mNameRead   = true;
        }
        return mNameOfFile;
    }
    void refreshRest(const SSModelFacts& f, const ssmodel::Settings& s, const SSModelQuote& q)
    {
        // Name: from the file's name until it is changed
        put(mV.nameOn, f.read, "nameOn");
        if (!mNameTyping)
            put(mV.name, s.name, "name");
        put(mV.nameNote, f.read && s.name == nameFromFile() ? word("NewUIModelNameFromFile") : std::string(), "nameNote");
        // Root link: the first name in byte order, as the grid links them (picking it waits for stage 3)
        std::string root, rest;
        if (f.links.size() > 1)
        {
            std::vector<std::string> labels;
            for (const SSModelLink& link : f.links)
                labels.push_back(link.name);
            // (#703 stage 3: the one picked in the Root link menu goes up first; none picked, the first in name order)
            const size_t first = s.root >= 0 && size_t(s.root) < labels.size() ? size_t(s.root) : ssmodel::rootLink(labels);
            root = labels[first];
            std::vector<std::string> others;
            for (size_t i = 0; i < labels.size(); ++i)
                if (i != first)
                    others.push_back(labels[i]);
            std::sort(others.begin(), others.end());
            for (size_t i = 0; i < others.size(); ++i)
                rest += (i ? std::string(", ") : std::string()) + others[i];
            LLStringUtil::format_map_t a;
            a["[NAMES]"] = rest;
            rest         = word("NewUIModelRootThen", a);
        }
        put(mV.rootOn, f.links.size() > 1, "rootOn");
        put(mV.root, root, "root");
        put(mV.rootNote, rest, "rootNote");

        // Rigging
        LLStringUtil::format_map_t a;
        a["[COUNT]"] = count(f.bones);
        put(mV.skin, s.skin, "skin");
        put(mV.skinNote, f.rigged ? word("NewUIModelSkinNote", a) : std::string(), "skinNote");
        a["[COUNT]"] = count(f.jointsMoved);
        put(mV.joints, s.joints, "joints");
        put(mV.jointsNote, f.rigged ? word(f.jointsMoved > 0 ? "NewUIModelJointsNote" : "NewUIModelJointsNone", a) : std::string(),
            "jointsNote");
        put(mV.lockScale, s.lockScale, "lockScale");
        std::string rigging;
        if (f.rigged)
        {
            a["[COUNT]"] = count(f.bones);
            rigging      = s.skin ? word(s.joints ? "NewUIModelRiggingSumJoints" : "NewUIModelRiggingSum", a)
                                  : word("NewUIModelRiggingSumOff");
        }
        put(mV.riggingSum, rigging, "riggingSum");

        // Size and textures: the scale and the size it gives; Include textures with what it costs
        if (!mScaleTyping)
            put(mV.scaleV, llformat("%.2f", s.scale), "scaleV");
        put(mV.sizeNote, ssNewUIModelSizeText(f), "sizeNote");
        put(mV.texturesRow, f.read && f.texturesInFile > 0, "texturesRow");
        put(mV.textures, s.textures, "textures");
        std::string textures;
        LLStringUtil::format_map_t t;
        t["[COUNT]"] = count(f.texturesInFile);
        if (f.texturesInFile > 0)
        {
            if (!s.textures)
            {
                t["[FEE]"] = count(f.texturesInFile * LLAgentBenefitsMgr::current().getTextureUploadCost());
                textures   = word("NewUIModelTexturesOff", t);
            }
            else if (q.fee >= 0)
            {
                t["[FEE]"] = count(q.textureFee);
                textures   = word("NewUIModelTexturesOn", t);
            }
        }
        put(mV.texturesNote, textures, "texturesNote");
        LLStringUtil::format_map_t m;
        m["[SCALE]"] = llformat("%.2f", s.scale);
        m["[COUNT]"] = count(f.texturesInFile);
        put(mV.sizeSum, f.read ? word(s.textures && f.texturesInFile > 0 ? "NewUIModelSizeSumTextures" : "NewUIModelSizeSum", m)
                               : std::string(), "sizeSum");
    }
    // A field's text, committed on Enter or on leaving it (a change event without Enter is typing).
    static bool committed(Rml::Event& e, std::string& text)
    {
        auto* input = dynamic_cast<Rml::ElementFormControl*>(e.GetTargetElement());
        if (!input)
            return false;
        text = input->GetValue();
        return e.GetType() != "change" || e.GetParameter<bool>("linebreak", false);
    }
    // Name: kept to what the grid takes (as the Upload window's name); empty, it shows the name again. A change of
    // name is a change of settings (the grid refuses a name changed after its quote).
    void typedName(Rml::Event& e)
    {
        std::string name;
        if (!committed(e, name))
        {
            mNameTyping = e.GetType() == "change";
            return;
        }
        mNameTyping = false;
        LLStringUtil::replaceNonstandardASCII(name, '?');
        LLStringUtil::replaceChar(name, '|', '?');
        LLStringUtil::stripNonprintable(name);
        LLStringUtil::trim(name);
        if (name.empty())
        {
            dirty("name"); // (the name it has shows again)
            return;
        }
        change([name](ssmodel::Settings& s) { s.name = name; });
    }
    // Scale: a number above 0; else it shows the scale again.
    void typedScale(Rml::Event& e)
    {
        std::string text;
        if (!committed(e, text))
        {
            mScaleTyping = e.GetType() == "change";
            return;
        }
        mScaleTyping = false;
        char*        end   = nullptr;
        const double scale = std::strtod(text.c_str(), &end);
        if (end == text.c_str() || !(scale > 0.0) || scale > 100.0)
        {
            dirty("scaleV");
            return;
        }
        change([scale](ssmodel::Settings& s) { s.scale = scale; });
    }

    // A change to the settings (a copy changed, then given to the engine, which quotes again after it).
    void change(const std::function<void(ssmodel::Settings&)>& edit)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading() || mSending)
            return;
        ssmodel::Settings s = engine.settings();
        edit(s);
        engine.apply(s, mNow);
    }
    // A menu under a dropdown of the document.
    void showMenuUnder(Rml::Element* at, std::vector<ssparts::MenuRow> rows)
    {
        if (!doc || !at)
            return;
        const float r = ratio();
        const float x = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float y = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        showMenu(std::move(rows), x, y, {}, 200.f);
    }
    // Collides as: exactly Lowest detail, A box, Convex hulls and A file... (the file picked, then chosen).
    void openCollidesMenu(Rml::Element* at)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading())
            return;
        const ssmodel::Collides cur = engine.settings().collides;
        std::vector<ssparts::MenuRow> rows;
        auto row = [&](const char* key, ssmodel::Collides c)
        {
            ssparts::MenuRow r;
            r.label = word(key);
            r.check = true;
            r.on    = cur == c;
            if (c == ssmodel::Collides::File)
            {
                r.run = [this, alive = mAlive]()
                {
                    if (*alive)
                        pickPhysicsFile();
                };
            }
            else
            {
                r.run = [this, alive = mAlive, c]()
                {
                    if (*alive)
                        change([c](ssmodel::Settings& s) { s.collides = c; });
                };
            }
            rows.push_back(std::move(r));
        };
        row("NewUIModelCollidesLowest", ssmodel::Collides::LowestDetail);
        row("NewUIModelCollidesBox", ssmodel::Collides::Box);
        row("NewUIModelCollidesHulls", ssmodel::Collides::ConvexHulls);
        row("NewUIModelCollidesFile", ssmodel::Collides::File);
        showMenuUnder(at, std::move(rows));
    }
    // Shape from: the level the hulls are made from.
    void openShapeMenu(Rml::Element* at)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading())
            return;
        std::vector<ssparts::MenuRow> rows;
        for (int lod = 3; lod >= 0; --lod)
        {
            ssparts::MenuRow r;
            r.label = word(levelKey(lod));
            r.check = true;
            r.on    = engine.settings().adv.shapeFrom == lod;
            r.run   = [this, alive = mAlive, lod]()
            {
                if (*alive)
                    change([lod](ssmodel::Settings& s) { s.adv.shapeFrom = lod; });
            };
            rows.push_back(std::move(r));
        }
        showMenuUnder(at, std::move(rows));
    }
    // Fit (Looser .. Closer) or Simplify (Less .. More) at a place along its slider, to the nearest of its six steps.
    void setStep(bool fit, float t)
    {
        const int step = int(std::lround(std::min(1.f, std::max(0.f, t)) * 5.f));
        change([fit, step](ssmodel::Settings& s)
        {
            if (fit)
                s.adv.fit = step;
            else
                s.adv.pointsPerHull = ssmodel::simplifyPoints(step);
        });
    }
    // Hulls at most, typed (Enter or leaving the field): 1 to 256, else it shows the setting again.
    void typedHulls(Rml::Event& e)
    {
        if (e.GetType() == "change" && !e.GetParameter<bool>("linebreak", false))
            return;
        auto* input = dynamic_cast<Rml::ElementFormControl*>(e.GetTargetElement());
        if (!input)
            return;
        std::string digits;
        for (char c : input->GetValue())
            if (c >= '0' && c <= '9')
                digits += c;
        const int n = digits.empty() || digits.size() > 3 ? 0 : std::stoi(digits);
        if (n < 1 || n > 256)
        {
            dirty("hullsMax");
            return;
        }
        change([n](ssmodel::Settings& s) { s.adv.hullsAtMost = n; });
    }
    // Opening Physics shows the physics shape in the preview; folding it again puts the view back as it was.
    void showPhysicsFor(bool open)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this))
            return;
        if (open && !engine.viewing("show_physics"))
        {
            engine.view("show_physics", true);
            mPhysicsShown = true;
        }
        else if (!open && mPhysicsShown)
        {
            mPhysicsShown = false;
            engine.view("show_physics", false);
        }
    }

    static const char* sectionName(ssmodel::Section s)
    {
        switch (s)
        {
        case ssmodel::Section::Detail: return "detail";
        case ssmodel::Section::Rigging: return "rigging";
        case ssmodel::Section::Physics: return "physics";
        case ssmodel::Section::Upload: return "upload";
        case ssmodel::Section::File:
        default: return "file";
        }
    }
    ssmodelv::ProbV problemView(const ssmodel::Problem& p, const ssmodel::Settings& s) const
    {
        const std::string model = s.name.empty() ? gDirUtilp->getBaseFileName(mFile) : s.name;
        const LLStringUtil::format_map_t args = problemArgs(p, model);
        ssmodelv::ProbV v;
        v.sec  = sectionName(ssmodel::sectionOf(p.what));
        v.bad  = ssmodel::blocks(p, s.skin);
        v.text = ssNewUIModelProblemText(p, model);
        if (v.bad)
            if (const char* fix = ssmodel::fixKey(p.what))
                v.fix = word(fix, args);
        return v;
    }

    // The footer: why Upload cannot be pressed, Try again, and Upload with the fee (ssmodel::gate).
    void refreshFooter()
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        std::string note, upload = word("NewUIModelUploadFree");
        bool        bad = false, retry = false, on = false, again = false;
        if (!engine.held(this))
        {
            note = mOpened ? std::string() : word("NewUIModelWaitClassic");
        }
        else
        {
            const SSModelFacts& f = engine.facts();
            const SSModelQuote& q = engine.quote();
            ssmodel::GateIn in{};
            in.read            = f.read;
            in.settled         = f.settled;
            in.uploading       = engine.uploading() || mSending;
            in.done            = engine.uploaded();
            in.permissionKnown = f.permissionKnown;
            in.blocking        = engine.blocking();
            in.fresh           = engine.clock().fresh();
            in.failed          = engine.clock().failed();
            in.held            = engine.clock().held() && !engine.uploaded();
            // #703 stage 3: with materials the button is the model's fee and each texture's, once
            const int fee      = materialsActive() && mFees.total >= 0 ? mFees.total : q.fee;
            in.fee             = fee;
            in.balance         = gStatusBar ? gStatusBar->getBalance() : -1;
            LLStringUtil::format_map_t args;
            args["[FEE]"]     = llformat("%d", fee);
            args["[BALANCE]"] = llformat("%d", in.balance);
            if (fee > 0)
                upload = word("NewUIModelUploadFor", args);
            switch (ssmodel::gate(in))
            {
            case ssmodel::Gate::Reading: note = word("NewUIModelGateReading"); break;
            case ssmodel::Gate::Working: note = word("NewUIModelGateWorking"); break;
            case ssmodel::Gate::Asking: note = word("NewUIModelGateAsking"); break;
            case ssmodel::Gate::Blocked:
            {
                bad = true;
                const ssmodel::Problem* first = nullptr;
                int count = 0;
                for (const ssmodel::Problem& p : f.problems)
                    if (ssmodel::blocks(p, engine.settings().skin))
                    {
                        first = first ? first : &p;
                        ++count;
                    }
                LLStringUtil::format_map_t n;
                if (first && first->what == ssmodel::What::UnknownBones)
                {
                    n["[COUNT]"] = llformat("%d", (int)first->names.size());
                    note = word(first->names.size() == 1 ? "NewUIModelGateBonesOne" : "NewUIModelGateBones", n);
                }
                else
                {
                    n["[COUNT]"] = llformat("%d", count);
                    note = word(count == 1 ? "NewUIModelGateProblemOne" : "NewUIModelGateProblems", n);
                }
                break;
            }
            case ssmodel::Gate::NoFee:
                args["[REASON]"] = q.error;
                note  = word("NewUIModelGateNoFee", args);
                bad   = true;
                retry = true;
                break;
            case ssmodel::Gate::Short: note = word("NewUIModelGateShort", args); bad = true; break;
            case ssmodel::Gate::Ready:
                on   = true;
                note = materialsActive() ? mItemsNote : std::string();
                break;
            case ssmodel::Gate::Uploading: note = word("NewUIModelGateUploading"); break;
            case ssmodel::Gate::Done: note = word("NewUIModelGateDone"); break;
            case ssmodel::Gate::MaybeCharged:
                // (as the Upload window's row that may have been charged: it says so; Upload stays off until asked)
                args["[REASON]"] = word("NewUIUploadFailed");
                note  = !mFailure.empty() ? mFailure : word("NewUIModelGateMaybeCharged", args);
                bad   = true;
                again = true;
                break;
            }
            if (!mFailure.empty() && !on && !in.uploading)
            {
                note = mFailure;
                bad  = true;
            }
            else if (!mFailure.empty() && on)
            {
                note = mFailure; // (Upload again, on the new quote)
                bad  = true;
            }
        }
        // opened from a row with other models listed: Same settings for the other N
        const int others = mHandoff ? mHandoff->others : 0;
        if (others > 0)
        {
            LLStringUtil::format_map_t n;
            n["[COUNT]"] = llformat("%d", others);
            put(mV.others, word(others == 1 ? "NewUIModelSameForOther" : "NewUIModelSameForOthers", n), "others");
        }
        put(mV.othersOn, others > 0 && !engine.uploading() && !engine.uploaded(), "othersOn");
        put(mV.sameOn, mSame, "sameOn");
        put(mV.footNote, note, "footNote");
        put(mV.footBad, bad, "footBad");
        put(mV.retryOn, retry, "retryOn");
        put(mV.reloadOn, engine.held(this) && engine.facts().read && !engine.uploading() && !engine.uploaded(), "reloadOn");
        put(mV.againOn, again, "againOn");
        put(mV.upload, upload, "upload");
        put(mV.uploadOn, on, "uploadOn");
    }

    // The uploader's own texture (drawn only when it changed), leased from the atlas and touched now and then.
    void showPicture(F64 now, bool held)
    {
        LLViewerTexture* texture = held ? SSNewUIModelEngine::instance().preview() : nullptr;
        if (!texture)
        {
            put(mV.picOn, false, "picOn");
            LLStringUtil::format_map_t args;
            args["[FILE]"] = gDirUtilp->getBaseFileName(mFile);
            put(mV.picNote, word("NewUIModelReadingFile", args), "picNote");
            return;
        }
        if (!mRetire.empty())
        {
            SSRmlUiAtlas::instance().forgetViewerImageSource(mRetire);
            mRetire.clear();
        }
        if (now < mNextTouch && !mSource.empty())
            return;
        const F32 area = F32(kPreviewSize) * F32(kPreviewSize);
        const std::string src = SSRmlUiAtlas::instance().viewerImageSource(SSNewUIModelEngine::instance().preview(), area);
        if (src.empty())
            return; // (not on the GPU yet)
        mNextTouch = now + kTouchPeriod;
        if (src != mSource)
        {
            if (!mSource.empty())
                mRetire = mSource;
            mSource = src;
            put(mV.pic, "llpicture('" + src + "' " + std::to_string(kPreviewSize) + " " + std::to_string(kPreviewSize) + ")", "pic");
        }
        put(mV.picOn, true, "picOn");
    }
    void forgetPicture()
    {
        if (!mRetire.empty())
            SSRmlUiAtlas::instance().forgetViewerImageSource(mRetire);
        if (!mSource.empty())
            SSRmlUiAtlas::instance().forgetViewerImageSource(mSource);
        mRetire.clear();
        mSource.clear();
    }

    // Upload: into a progress batch of its own, the fee on the button the consent (owner, 2026-12-06).
    void upload()
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!mV.uploadOn || !engine.held(this))
            return;
        if (materialsActive())
        {
            uploadBundle();
            return;
        }
        const std::string name  = engine.settings().name;
        const LLUploadTracker::batch_t batch = LLUploadTracker::instance().begin(name, 1, engine.quote().fee, true);
        std::shared_ptr<bool> alive = mAlive;
        mFailure.clear();
        mSending = true;
        // (the row hears how it went, the window open or not, and a row tied while it goes hears it too)
        std::shared_ptr<std::shared_ptr<SSModelHandoff>> slot = mSlot;
        const bool sent = engine.upload(batch, mInto, [this, alive, slot](const LLBulkUpload::FileOutcome& o)
        {
            if (*slot && (*slot)->outcome)
                (*slot)->outcome(o);
            if (*alive)
                outcome(o);
        });
        if (!sent)
        {
            mSending = false;
            LLUploadTracker::instance().cancelled(batch, 1);
        }
        // (the row hears Sent once, from the engine, with its cost)
    }
    // Closed, opened from a row: the row gets its settings back, with the quote when it is of exactly them and nothing
    // stops it (else the row asks again); Same settings for the other N gives them to the other models.
    void handBack()
    {
        if (!mHandoff)
            return;
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploaded())
            return; // (never had it, or uploaded: the row heard that)
        ssmodel::Settings s = engine.settings();
        s.materials     = mMatsOn; // #703 stage 3: carried to the row and back
        s.putOnFirstRez = mPutOn;
        SSModelQuote q = engine.quote();
        if (!engine.clock().fresh() || engine.blocking() > 0 || !engine.facts().settled)
            q.fee = -1;
        if (mHandoff->back)
            mHandoff->back(s, q, engine.facts());
        if (mSame && mHandoff->others > 0 && mHandoff->toOthers)
            mHandoff->toOthers(s);
    }
    void outcome(const LLBulkUpload::FileOutcome& o)
    {
        if (o.state == LLBulkUpload::FileOutcome::Sent)
            return;
        mSending = false;
        if (o.state == LLBulkUpload::FileOutcome::Done)
        {
            mUploadedHere = true;
            // uploaded: the window goes, as the classic uploader does; the bar says where it went
            doOnIdleOneTime([alive = mAlive, this]()
            {
                if (*alive)
                    SSNewUIWindows::instance().close(this);
            });
            return;
        }
        LLStringUtil::format_map_t args;
        args["[REASON]"] = o.reason;
        // the quote is spent either way: Upload comes back once quoted again; one that may have been charged says so
        mFailure = word(o.charge_unknown ? "NewUIModelGateMaybeCharged" : "NewUIModelGateFailed", args);
    }

    // ---- materials that come with the model (decision 27, stage 3; board 31e) ----
    // A .glb is read once on the upload pool, as the Upload window reads it, for its materials and the textures they make.
    void startScan()
    {
        const std::string ext = gDirUtilp->getExtension(mFile);
        if (mScan || (ext != "glb" && ext != "gltf"))
        {
            mScanned = true;
            return;
        }
        mScan        = std::make_shared<LLBulkUpload::FileScan>();
        mScan->mFile = mFile;
        if (!LLBulkUpload::classify(*mScan, true))
        {
            scanFinished();
            return;
        }
        const std::shared_ptr<LLBulkUpload::FileScan> scan  = mScan;
        const std::shared_ptr<bool>                    alive = mAlive;
        const bool posted = LLUploadQueue::instance().runOnWorker([scan]() { LLBulkUpload::scanOnWorker(*scan); },
                                                                  [this, alive, scan]()
                                                                  {
                                                                      LLBulkUpload::scanDone(*scan);
                                                                      if (*alive)
                                                                          scanFinished();
                                                                  });
        if (!posted)
            mScanned = true; // (no worker: the viewer is quitting)
    }
    void scanFinished()
    {
        mScanned = true;
        mHasMats = mScan && mScan->mKind == LLBulkUpload::KIND_MATERIAL && !mScan->mMaterials.empty() &&
                   ssupload::kindOfGltf(mScan->mGltf) == ssupload::Kind::ModelAndMaterials;
        // no materials: Include textures starts as Settings > Uploads says (a model opened from a row keeps its own)
        if (!mHasMats && !mTexturesTouched && !(mHandoff && mHandoff->hasSettings) && gSavedSettings.getBOOL("UploadFlatTextures"))
            change([](ssmodel::Settings& s) { s.textures = true; });
    }
    bool materialsActive() const { return mHasMats && mMatsOn; }
    std::vector<ssmat::MatIn> matIns() const
    {
        std::vector<ssmat::MatIn> ins;
        if (mScan)
            for (const LLBulkUpload::MaterialScan& m : mScan->mMaterials)
                ins.push_back(LLBulkUpload::matIn(m));
        return ins;
    }
    static std::string moneyOrFree(int fee) { return fee > 0 ? JVCurrency::prefix() + llformat("%d", fee) : std::string(); }
    static std::string plural(const std::string& one, const std::string& many, int n)
    {
        LLStringUtil::format_map_t a;
        a["[COUNT]"] = llformat("%d", n);
        return word(n == 1 ? one.c_str() : many.c_str(), a);
    }
    // The Materials section, the fees under the land impact, Into, Include textures' caption and the footer's items.
    void refreshMaterials(const SSModelFacts& f, const ssmodel::Settings& s, const SSModelQuote& q)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        const bool on     = mHasMats && f.read;
        const bool active = on && mMatsOn;
        put(mV.matsOn, on, "matsOn");
        put(mV.matsSwitch, mMatsOn, "matsSwitch");
        put(mV.intoOn, active, "intoOn");
        const std::vector<ssmat::MatIn> ins = matIns();
        // a flat texture a material uploads is not sent with the model (the engine's quote and upload both leave it out)
        std::vector<int> left;
        if (active && s.textures)
            left = ssmat::imagesLeftOutOfModel(ins);
        if (engine.held(this)) // (the engine may be the Upload window's: its textures are not this window's to set)
            engine.setLeftOutImages(left);
        mFees = ssmat::planFees(active && q.fee >= 0 ? q.fee : -1, ins);
        if (!on)
        {
            put(mV.matRows, std::vector<ssmodelv::MatRowV>(), "matRows");
            put(mV.feeParts, std::vector<ssmodelv::PartV>(), "feeParts");
            put(mV.matsSum, std::string(), "matsSum");
            put(mV.matFail, mMatFail, "matFail");
            put(mV.matRetryOn, mMatRetryOn, "matRetryOn");
            put(mV.matRetry, mMatRetry, "matRetry");
            return;
        }
        // a row each: its faces, its textures (one it shares is the first's: "Wood's normal, free") and its fee
        const std::vector<std::vector<int>> faces = SSModelBundle::facePositions(mScan->mMaterials, f.links);
        std::vector<std::string> linkNames;
        for (const SSModelLink& link : f.links)
            linkNames.push_back(link.name);
        const std::vector<std::string> face = ssmat::faceCells(faces, linkNames, mScan->mMaterials.size());
        const ssmat::FeePlan           plan = ssmat::planFees(0, ins);
        const char* const slot[4] = { "NewUIModelMatTexBase", "NewUIModelMatTexNormal", "NewUIModelMatTexOrm", "NewUIModelMatTexEmissive" };
        std::vector<ssmodelv::MatRowV> rows;
        int matsFee = 0;
        for (size_t m = 0; m < ins.size(); ++m)
        {
            std::string tex;
            auto add = [&](const std::string& what) { tex += (tex.empty() ? "" : ", ") + what; };
            for (const ssmat::TexUse& u : plan.textures)
                if (u.payer == int(m))
                    add(word(slot[u.slot]));
            for (int t : plan.borrowed[m])
            {
                LLStringUtil::format_map_t a;
                a["[MATERIAL]"] = ins[size_t(plan.textures[size_t(t)].payer)].name;
                a["[TEXTURE]"]  = word(slot[plan.textures[size_t(t)].slot]);
                add(word("NewUIModelMatTexOf", a));
            }
            const int fee = plan.materialFee[m];
            matsFee += fee;
            rows.push_back({ mScan->mMaterials[m].mName, face[m], tex, fee > 0 ? JVCurrency::prefix() + llformat("%d", fee) : word("NewUIModelMatFree") });
        }
        put(mV.matRows, rows, "matRows");
        put(mV.matCaption, word("NewUIModelMatCaption"), "matCaption");
        put(mV.putOn, word(mPutOn ? "NewUIModelPutOnFirst" : "NewUIModelPutOnNever"), "putOn");
        put(mV.matsNote, word(mMatsOn ? "NewUIModelMatsNoteOn" : "NewUIModelMatsNoteOff"), "matsNote");
        // folded
        std::string sum = word("NewUIModelMatsSumOff");
        if (mMatsOn)
        {
            LLStringUtil::format_map_t a;
            a["[COUNT]"] = llformat("%d", (int)ins.size());
            a["[FEE]"]   = matsFee > 0 ? JVCurrency::prefix() + llformat("%d", matsFee) : word("NewUIModelMatFree");
            sum          = word(mPutOn ? "NewUIModelMatsSumFirst" : "NewUIModelMatsSumNever", a);
        }
        put(mV.matsSum, sum, "matsSum");
        // the fees under the land impact
        std::vector<ssmodelv::PartV> fees;
        if (active && q.fee >= 0)
        {
            fees.push_back({ word("NewUIModelFeeModel"), JVCurrency::prefix() + llformat("%d", q.fee), false });
            fees.push_back({ word("NewUIModelFeeMats"), matsFee > 0 ? JVCurrency::prefix() + llformat("%d", matsFee) : word("NewUIModelMatFree"), false });
        }
        put(mV.feeParts, fees, "feeParts");
        // Into: a folder of its own, named after the file
        {
            const LLUUID folder = mInto.notNull() ? mInto : gInventory.findUserDefinedCategoryUUIDForType(LLFolderType::FT_OBJECT);
            const LLViewerInventoryCategory* cat = gInventory.getCategory(folder);
            LLStringUtil::format_map_t a;
            a["[FOLDER]"] = cat ? cat->getName() : std::string("Objects");
            a["[NAME]"]   = nameFromFile();
            put(mV.intoV, word("NewUIModelIntoOwn", a), "intoV");
        }
        // Include textures: with materials it starts off, "the materials replace them"
        if (active && f.texturesInFile > 0)
        {
            std::string note = word("NewUIModelTexturesMats");
            if (s.textures && !left.empty())
            {
                LLStringUtil::format_map_t a;
                a["[COUNT]"] = llformat("%d", (int)left.size());
                note         = word("NewUIModelTexturesMatsOn", a);
            }
            put(mV.texturesNote, note, "texturesNote");
        }
        // the footer says what goes: "5 items: the model, 2 materials and their 2 textures"
        {
            LLStringUtil::format_map_t a;
            a["[ITEMS]"]    = llformat("%d", mFees.items + (int)mFees.textures.size());
            a["[MATS]"]     = plural("NewUIModelMatOne", "NewUIModelMatMany", (int)ins.size());
            a["[TEXTURES]"] = plural("NewUIModelTexOne", "NewUIModelTexMany", (int)mFees.textures.size());
            mItemsNote      = word(mFees.textures.empty() ? "NewUIModelMatsItemsFree" : "NewUIModelMatsItems", a);
        }
        put(mV.matFail, mMatFail, "matFail");
        put(mV.matRetryOn, mMatRetryOn, "matRetryOn");
        put(mV.matRetry, mMatRetry, "matRetry");
    }

    // Root link: a menu of the links in the order they go up; the first in name order is what no pick means.
    void openRootMenu(Rml::Element* at)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (!engine.held(this) || engine.uploading() || mSending)
            return;
        const SSModelFacts& f = engine.facts();
        std::vector<std::string> labels;
        for (const SSModelLink& link : f.links)
            labels.push_back(link.name);
        const std::vector<size_t> order = ssmat::linkOrder(labels);
        const int cur = engine.settings().root >= 0 ? engine.settings().root : (order.empty() ? -1 : int(order[0]));
        std::vector<ssparts::MenuRow> rows;
        for (const size_t i : order)
        {
            ssparts::MenuRow r;
            r.label = labels[i];
            r.check = true;
            r.on    = int(i) == cur;
            const int pick = int(i) == int(order[0]) ? -1 : int(i); // the first in name order is no pick
            r.run   = [this, alive = mAlive, pick]()
            {
                if (*alive)
                    change([pick](ssmodel::Settings& s) { s.root = pick; });
            };
            rows.push_back(std::move(r));
        }
        showMenuUnder(at, std::move(rows));
    }
    // Put them on: when they go on their faces (the first rez, or never).
    void openPutOnMenu(Rml::Element* at)
    {
        std::vector<ssparts::MenuRow> rows;
        for (const bool first : { true, false })
        {
            ssparts::MenuRow r;
            r.label = word(first ? "NewUIModelPutOnFirst" : "NewUIModelPutOnNever");
            r.check = true;
            r.on    = mPutOn == first;
            r.run   = [this, alive = mAlive, first]()
            {
                if (*alive)
                    mPutOn = first;
            };
            rows.push_back(std::move(r));
        }
        showMenuUnder(at, std::move(rows));
    }

    // Upload with materials: one batch for the model and each material, the folder first; the button's fee is the
    // consent. The model goes on a quote of exactly these settings and no more than the fee (the engine's own check).
    void uploadBundle()
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (mFees.total < 0 || !mScan)
            return;
        SSModelBundleIn in;
        in.file      = mFile;
        in.into      = mInto.notNull() ? mInto : gInventory.findUserDefinedCategoryUUIDForType(LLFolderType::FT_OBJECT); // (no Into picked: Objects)
        in.name      = nameFromFile();
        in.materials = true;
        in.putOn     = mPutOn;
        in.fees      = mFees;
        in.plan.mats = mScan->mMaterials;
        in.links     = engine.facts().links;
        const LLUploadTracker::batch_t batch = LLUploadTracker::instance().begin(in.name, mFees.items, mFees.total, false);
        mFailure.clear();
        mMatFail.clear();
        mMatRetry.clear();
        mMatRetryOn = false;
        mSending    = true;
        mBundleIn   = in;
        mBundleHas  = true;
        if (!startBundle(in, batch, false))
            LLUploadTracker::instance().cancelled(batch, mFees.items);
    }
    // start (or retry) the bundle; what each item and the end tell is kept here, the window open or not
    bool startBundle(const SSModelBundleIn& in, U32 batch, bool retry)
    {
        const std::shared_ptr<bool>                              alive   = mAlive;
        const std::shared_ptr<std::shared_ptr<SSModelHandoff>>   slot    = mSlot;
        const std::shared_ptr<std::map<int, std::string>>        reasons = std::make_shared<std::map<int, std::string>>();
        auto item = [this, alive, slot, reasons](int which, const LLBulkUpload::FileOutcome& o)
        {
            if (which >= 0)
            {
                if (o.state == LLBulkUpload::FileOutcome::Failed)
                    (*reasons)[which] = o.reason;
                return;
            }
            // the model: its row hears it; a failure says why here; its Done waits for the materials
            if (*slot && (*slot)->outcome)
                (*slot)->outcome(o);
            if (*alive && o.state != LLBulkUpload::FileOutcome::Done)
                outcome(o);
        };
        auto done = [this, alive, reasons](const SSModelBundleOut& out)
        {
            if (*alive)
                bundleDone(out, *reasons);
        };
        mSending = true;
        const bool sent = retry ? SSModelBundle::retry(mBundleOut, in, batch, item, done) : SSModelBundle::start(in, batch, item, done);
        if (!sent)
            mSending = false;
        return sent;
    }
    // The bundle has ended: all of it up (the window goes, as the classic uploader's does), or what failed part way:
    // what was charged and for what, and Retry for the rest.
    void bundleDone(const SSModelBundleOut& out, const std::map<int, std::string>& reasons)
    {
        mSending   = false;
        mBundleOut = out;
        if (!out.modelUp)
            return; // (the model's own failure was told through outcome())
        bool all = true;
        for (const ssmat::MatState st : out.mats.mats)
            all = all && st == ssmat::MatState::Done;
        if (all)
        {
            mUploadedHere = true;
            doOnIdleOneTime([alive = mAlive, this]()
            {
                if (*alive)
                    SSNewUIWindows::instance().close(this);
            });
            return;
        }
        const std::vector<ssmat::MatIn> ins = matIns();
        const ssmat::FeePlan plan = ssmat::planFees(mBundleIn.fees.model, ins);
        auto nameOf = [&](int m) { return mScan->mMaterials[size_t(m)].mName; };
        std::string text, what;
        auto add = [&](const std::string& item) { what += (what.empty() ? "" : ", ") + item; };
        if (mBundleIn.fees.model > 0)
            add(mBundleIn.name);
        for (size_t t = 0; t < plan.textures.size() && t < out.mats.tex.size(); ++t)
            if (out.mats.tex[t] == ssmat::TexState::Up)
            {
                LLStringUtil::format_map_t a;
                a["[MATERIAL]"] = nameOf(plan.textures[t].payer);
                add(word("NewUIModelMatsTexturePaid", a));
            }
        LLStringUtil::format_map_t c;
        c["[FEE]"]  = llformat("%d", out.charged);
        c["[WHAT]"] = what;
        const std::string charged = out.charged > 0 ? word("NewUIModelMatsCharged", c) : word("NewUIModelMatsChargedNone");
        text = charged;
        for (size_t m = 0; m < out.mats.mats.size(); ++m)
        {
            if (out.mats.mats[m] == ssmat::MatState::Done)
                continue;
            bool paid = false; // one of its own textures went up and was charged before it failed
            for (size_t t = 0; t < plan.textures.size() && t < out.mats.tex.size(); ++t)
                paid = paid || (plan.textures[t].payer == int(m) && out.mats.tex[t] == ssmat::TexState::Up);
            LLStringUtil::format_map_t a;
            a["[NAME]"]   = nameOf(int(m));
            const auto why = reasons.find(int(m));
            a["[REASON]"] = why != reasons.end() ? why->second : std::string();
            text += " " + (paid ? word("NewUIModelMatsFailedAfter", a) : word("NewUIModelMatsFailed", a));
        }
        auto names = [&](const std::vector<int>& ms)
        {
            std::string n;
            for (const int m : ms)
                n += (n.empty() ? "" : ", ") + nameOf(m);
            return n;
        };
        if (!out.retry.blocked.empty())
        {
            LLStringUtil::format_map_t a;
            a["[NAMES]"] = names(out.retry.blocked);
            text += " " + word("NewUIModelMatsBlocked", a);
        }
        mMatFail    = text;
        mMatRetryOn = !out.retry.materials.empty();
        if (mMatRetryOn)
        {
            LLStringUtil::format_map_t a;
            a["[NAMES]"] = names(out.retry.materials);
            a["[COST]"]  = llformat("%d", out.retry.cost);
            mMatRetry    = word("NewUIModelMatsRetry", a);
        }
        mFailure = charged;
    }
    // Retry: only the materials that did not finish, into the same folder, with every texture already up reused.
    void retryMaterials()
    {
        if (!mBundleHas || mSending || mBundleOut.retry.materials.empty())
            return;
        const ssmat::RetryPlan& r = mBundleOut.retry;
        const LLUploadTracker::batch_t batch = LLUploadTracker::instance().begin(mBundleIn.name, (S32)r.materials.size(), r.cost, false);
        mMatFail.clear();
        mMatRetryOn = false;
        mFailure.clear();
        if (!startBundle(mBundleIn, batch, true))
            LLUploadTracker::instance().cancelled(batch, (S32)r.materials.size());
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.onLeft("toggle", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || size_t(i) >= mToggleOptions.size())
                return;
            const std::string   option = mToggleOptions[size_t(i)];
            SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
            engine.view(option, !engine.viewing(option));
        });
        mEvents.on("wheel", [](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            const float delta = a.real(0);
            SSNewUIModelEngine::instance().zoom(delta > 0.f ? 1 : delta < 0.f ? -1 : 0);
        });
        mEvents.onLeft("sec", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::string sec = a.str(0);
            bool* open = sec == "detail" ? &mV.openDetail : sec == "rigging" ? &mV.openRigging
                       : sec == "physics" ? &mV.openPhysics : sec == "mats" ? &mV.openMats
                       : sec == "size" ? &mV.openSize : nullptr;
            if (!open)
                return;
            *open = !*open; // each section on its own: opening one leaves the others as they are
            static const std::map<std::string, const char*> names = { { "detail", "openDetail" },
                { "rigging", "openRigging" }, { "physics", "openPhysics" }, { "mats", "openMats" }, { "size", "openSize" } };
            dirty(names.at(sec));
            if (sec == "physics")
                showPhysicsFor(*open);
        });
        mEvents.onLeft("cancel", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            SSNewUIWindows::instance().close(this); // as the window's close button
        });
        mEvents.onLeft("reload", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mFailure.clear();
            SSNewUIModelEngine::instance().reload();
        });
        mEvents.onLeft("retry", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            SSNewUIModelEngine::instance().retryQuote(mNow);
        });
        // after an upload that may have been charged: the person's choice to upload it again (a new quote, then Upload)
        mEvents.onLeft("again", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.againOn)
                return;
            mFailure.clear();
            SSNewUIModelEngine::instance().resumeQuote(mNow);
        });
        mEvents.onLeft("upload", [this](Rml::Event&, const ssparts::EvArgs&) { upload(); });
        mEvents.onLeft("others", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mHandoff && mHandoff->others > 0)
                mSame = !mSame; // (given to them when the window closes, with the settings as they are then)
        });
        // the distance: a press on the tracks puts it there (a drag carries on), on a track picks that link, on a
        // track's name only picks it (again: none)
        mEvents.onLeft("dist", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (!SSNewUIModelEngine::instance().held(this) || !pointerIn(e, "mticks", x, y, w, h) || w <= 0.f)
                return;
            mTrackX0 = x;
            mTrackW  = w;
            setDistanceAt(x / w);
        });
        mEvents.onLeft("track", [](Rml::Event&, const ssparts::EvArgs& a)
        {
            SSNewUIModelEngine::instance().pick(a.num(0));
        });
        mEvents.onLeft("pick", [](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
            engine.pick(engine.picked() == a.num(0) ? -1 : a.num(0));
        });
        // a click on the picture picks the link under it (a ray against the links' boxes, on the click only)
        mEvents.onLeft("pickAt", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (mOrbited || !SSNewUIModelEngine::instance().held(this) || !pointerIn(e, "mpreview", x, y, w, h))
                return;
            const ssimage::Size shown = ssimage::fit(kPreviewSize, kPreviewSize, w, h); // (as llpicture fits it)
            if (shown.w <= 0.f || shown.h <= 0.f)
                return;
            const float u = (x - 0.5f * (w - shown.w)) / shown.w, v = (y - 0.5f * (h - shown.h)) / shown.h;
            if (u >= 0.f && u <= 1.f && v >= 0.f && v <= 1.f)
                SSNewUIModelEngine::instance().pickAt(u, v);
        });
        // Detail: a level's source menu, a generated level's triangles
        mEvents.on("source", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            if (buttonOf(e) != 0)
                return;
            if (menuOpen())
            {
                closeMenu();
                return;
            }
            openSourceMenu(LLModel::LOD_HIGH - a.num(0), e.GetCurrentElement());
        });
        mEvents.onLeft("pickLevel", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            pickLevelFile(LLModel::LOD_HIGH - a.num(0));
        });
        mEvents.onLeft("pickPhysics", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            e.StopPropagation();
            pickPhysicsFile();
        });
        mEvents.on("tris", [this](Rml::Event& e, const ssparts::EvArgs& a) { typedTriangles(a.num(0), e); });
        // Physics: Collides as, Analyse (Stop while it runs), Advanced and its rows
        auto dropdown = [this](void (ModelWindow::*open)(Rml::Element*))
        {
            return [this, open](Rml::Event& e, const ssparts::EvArgs&)
            {
                e.StopPropagation();
                if (buttonOf(e) != 0)
                    return;
                if (menuOpen())
                {
                    closeMenu();
                    return;
                }
                (this->*open)(e.GetCurrentElement());
            };
        };
        mEvents.on("collides", dropdown(&ModelWindow::openCollidesMenu));
        mEvents.on("shape", dropdown(&ModelWindow::openShapeMenu));
        mEvents.onLeft("analyse", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
            if (!engine.held(this) || engine.uploading())
                return;
            if (engine.facts().analysing)
                engine.cancelAnalyse();
            else
                engine.analyse();
        });
        mEvents.onLeft("adv", [this](Rml::Event&, const ssparts::EvArgs&) { put(mV.advOpen, !mV.advOpen, "advOpen"); });
        mEvents.onLeft("step", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const std::string which = a.str(0);
            const std::string id    = "msl-" + which;
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (!pointerIn(e, id.c_str(), x, y, w, h) || w <= 0.f)
                return;
            mSliderX0 = x;
            mSliderW  = w;
            setStep(which == "fit", x / w);
        });
        mEvents.on("hulls", [this](Rml::Event& e, const ssparts::EvArgs&) { typedHulls(e); });
        // Name, Rigging, Size and textures
        mEvents.on("name", [this](Rml::Event& e, const ssparts::EvArgs&) { typedName(e); });
        mEvents.on("scale", [this](Rml::Event& e, const ssparts::EvArgs&) { typedScale(e); });
        mEvents.onLeft("skin", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            change([](ssmodel::Settings& s) { s.skin = !s.skin; });
        });
        mEvents.onLeft("joints", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            change([](ssmodel::Settings& s) { s.joints = !s.joints; });
        });
        mEvents.onLeft("lock", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            change([](ssmodel::Settings& s) { s.lockScale = !s.lockScale; });
        });
        // #703 stage 3: the materials (board 31e): the switch, Put them on, Root link, and Retry for what failed
        mEvents.onLeft("mats", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mHasMats && !mSending && !SSNewUIModelEngine::instance().uploading())
                mMatsOn = !mMatsOn;
        });
        mEvents.on("putOn", dropdown(&ModelWindow::openPutOnMenu));
        mEvents.on("root", dropdown(&ModelWindow::openRootMenu));
        mEvents.onLeft("matRetry", [this](Rml::Event&, const ssparts::EvArgs&) { retryMaterials(); });
        mEvents.onLeft("textures", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mTexturesTouched = true;
            change([](ssmodel::Settings& s) { s.textures = !s.textures; });
        });
        mEvents.onLeft("holes", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            change([](ssmodel::Settings& s) { s.adv.closeHoles = !s.adv.closeHoles; });
        });
    }

    std::string            mFile;
    LLUUID                 mInto;
    std::shared_ptr<SSModelHandoff> mHandoff; // opened from a row of the Upload window (or tied to one)
    bool                   mUploadedHere = false;
    // #703 stage 3: the file's materials (read once), their switch and Put them on, what the footer says goes, and what
    // a part-way failure charged
    std::shared_ptr<LLBulkUpload::FileScan> mScan;
    bool                   mScanned = false, mHasMats = false, mMatsOn = true, mPutOn = true, mTexturesTouched = false;
    bool                   mBundleHas = false, mMatRetryOn = false;
    ssmat::FeePlan         mFees;
    SSModelBundleIn        mBundleIn;
    SSModelBundleOut       mBundleOut;
    std::string            mItemsNote, mMatFail, mMatRetry;
    std::shared_ptr<std::shared_ptr<SSModelHandoff>> mSlot = std::make_shared<std::shared_ptr<SSModelHandoff>>();
    std::string            mNameOfFile;       // its name from the file (nameFromFile)
    bool                   mNameRead = false;
    bool                   mSame = false;     // Same settings for the other N
    ssmodelv::View         mV;
    ssparts::Events        mEvents;
    std::shared_ptr<bool>  mAlive = std::make_shared<bool>(true);
    bool                   mClosed = false, mOpened = false, mSending = false;
    std::vector<std::string>    mToggleOptions;
    std::string            mSource, mRetire, mFailure;
    F64                    mNextTouch = 0.0, mRecaptureUntil = 0.0, mNow = 0.0;
    S32                    mDragX = 0, mDragY = 0;
    enum class DragOn
    {
        Orbit,
        Distance,
        Fit,
        Simplify
    };
    DragOn                 mDragOn = DragOn::Orbit;
    bool                   mOrbited = false, mPhysicsShown = false, mNameTyping = false, mScaleTyping = false;
    float                  mSliderX0 = 0.f, mSliderW = 0.f; // the press on Fit or Simplify, and its width, in dp
    float                  mTrackX0 = 0.f, mTrackW = 0.f; // the press on the tracks, and their width, in dp
    double                 mTrackEnd = 10.0;
};

// A model window opened with this file and folder, or none.
ModelWindow* modelWindow()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    for (SSNewUIWindow* w : windows.windows())
        if (ModelWindow* m = dynamic_cast<ModelWindow*>(w))
            return m;
    return nullptr;
}

// The folder and the row the next window opens with (the factory's argument is one string).
LLUUID gNextInto;
std::shared_ptr<SSModelHandoff> gNextHandoff;
} // namespace

std::string ssNewUIModelDetailSum(const SSModelFacts& f, const ssmodel::Settings& s)
{
    if (!f.read)
        return std::string();
    std::vector<std::string> then; // the lower levels' sources, once each, after High's
    for (const ssmodel::LevelChoice& c : s.levels)
    {
        const char* key = c.src == ssmodel::LevelChoice::Generated   ? "NewUIModelSumGenerated"
                        : c.src == ssmodel::LevelChoice::SameAsAbove ? "NewUIModelSumSameAsAbove"
                        : c.src == ssmodel::LevelChoice::OwnFile     ? "NewUIModelSumOwnFile"
                                                                     : nullptr; // (from the file, as High)
        if (key && std::find(then.begin(), then.end(), word(key)) == then.end())
            then.push_back(word(key));
    }
    LLStringUtil::format_map_t a;
    a["[HIGH]"]   = count(f.levels[LLModel::LOD_HIGH].tris);
    a["[LOWEST]"] = count(f.levels[LLModel::LOD_IMPOSTOR].tris);
    a["[SOURCE]"] = a["[FIRST]"] = word("NewUIModelSourceFromFile");
    std::string rest;
    for (size_t i = 0; i < then.size(); ++i)
        rest += (i ? std::string(", ") : std::string()) + then[i];
    a["[REST]"] = rest;
    return word(then.empty() ? "NewUIModelDetailSumOne" : "NewUIModelDetailSum", a);
}

std::string ssNewUIModelPhysicsSum(const SSModelFacts& f, const ssmodel::Settings& s)
{
    if (!f.read)
        return std::string();
    std::string collides = word(collidesKey(s.collides));
    if (s.collides == ssmodel::Collides::File && !s.physicsFile.empty())
        collides = gDirUtilp->getBaseFileName(s.physicsFile);
    if (!ssmodel::needsAnalyse(s.collides) || f.hulls <= 0)
        return collides;
    LLStringUtil::format_map_t a;
    a["[COLLIDES]"] = collides;
    a["[HULLS]"]    = count(f.hulls);
    return word("NewUIModelPhysicsSumHulls", a);
}

std::string ssNewUIModelSizeText(const SSModelFacts& f)
{
    if (!f.read)
        return std::string();
    LLStringUtil::format_map_t z;
    z["[X]"] = llformat("%.2f", f.size.x);
    z["[Y]"] = llformat("%.2f", f.size.y);
    z["[Z]"] = llformat("%.2f", f.size.z);
    return word("NewUIModelSize", z);
}

std::string ssNewUIModelProblemText(const ssmodel::Problem& p, const std::string& model)
{
    return word(ssmodel::problemKey(p.what), problemArgs(p, model));
}

bool ssNewUIModelRoutes() { return SSNewUIWindows::instance().routes(kKind); }

bool ssNewUIShowModel(const std::string& file, const LLUUID& into)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    // (inside the classic row's bypass the classic uploader opens: SSNewUIClassicWindow)
    if (!windows.active() || file.empty() || !ssroute::opensNative(kKind, windows.routeState()))
        return false;
    // Opened at the next idle, never here: files come from inside clicks and drops.
    doOnIdleOneTime([file, into]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
            return;
        if (ModelWindow* open = modelWindow())
        {
            if (LLStringUtil::compareInsensitive(open->file(), file) == 0)
            {
                windows.bringToView(open);
                return;
            }
            // Ruling 7: the window holds another model, which stays; this one is listed in the Upload window. One
            // already uploaded is done: the new one takes the window.
            if (!open->uploadedHere())
            {
                ssNewUIShowUpload({ file }, into);
                return;
            }
            windows.close(open);
        }
        gNextInto = into;
        if (windows.open(kKind, file, true)) // (fresh: make() gets the file; one model window, so an open one is reused)
            ssNewUIUploadTieModel(file); // (a row listed for this file is the window's now: one file, one path)
    });
    return true;
}

bool ssNewUIModelTie(const SSModelHandoff& handoff)
{
    ModelWindow* open = modelWindow();
    if (!open || open->fromRow() || LLStringUtil::compareInsensitive(open->file(), handoff.file) != 0 ||
        open->uploadedHere())
        return false; // (the window's own state: the file it holds, and whether it uploaded it)
    open->adopt(std::make_shared<SSModelHandoff>(handoff));
    return true;
}

bool ssNewUIShowModelRow(const SSModelHandoff& handoff)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || handoff.file.empty() || !ssroute::opensNative(kKind, windows.routeState()))
        return false;
    std::shared_ptr<SSModelHandoff> row = std::make_shared<SSModelHandoff>(handoff);
    doOnIdleOneTime([row]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
        {
            if (row->closed)
                row->closed();
            return;
        }
        if (ModelWindow* open = modelWindow())
        {
            // the same file: that window; another one uploading: that one stays; else it hands its model back and goes
            const bool same = LLStringUtil::compareInsensitive(open->file(), row->file) == 0;
            if (same || SSNewUIModelEngine::instance().uploading())
            {
                windows.bringToView(open);
                if (same && !open->fromRow() && !open->uploadedHere())
                    open->adopt(row); // (its file, opened another way: the row is tied to it now)
                else if (!same || !open->fromRow())
                    if (row->closed)
                        row->closed(); // (not the window's: it stays the list's)
                return;
            }
            windows.close(open);
        }
        gNextInto    = row->into;
        gNextHandoff = row;
        if (!windows.open(kKind, row->file, true))
        {
            gNextHandoff.reset();
            if (row->closed)
                row->closed();
        }
    });
    return true;
}

void ssNewUIOpenClassicModel(SSNewUIWindow* w)
{
    if (ModelWindow* m = dynamic_cast<ModelWindow*>(w))
        m->openClassic();
}

void ssNewUIRegisterModel(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Model";
    k.place   = { 16.f, 40.f, kPanelW, kPanelH }; // at the left, under the bar, as the Upload window (board 31)
    k.minW    = 720.f;
    k.minH    = 480.f;
    k.multi   = false; // one hidden uploader (plan ruling 2)
    k.restore = false; // not reopened at login (its file was this session's)
    k.make    = [](const std::string& file) -> std::unique_ptr<SSNewUIWindow>
    {
        const LLUUID into = gNextInto;
        gNextInto.setNull();
        std::shared_ptr<SSModelHandoff> handoff = std::move(gNextHandoff);
        gNextHandoff.reset();
        return std::make_unique<ModelWindow>(file, into, std::move(handoff));
    };
    windows.registerKind(k);
}
