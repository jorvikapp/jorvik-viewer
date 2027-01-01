// #703 The Upload window (decision 27, boards 30 to 30e): any number of files of any kind in one list, each read for
// what it is (ssupload, ssnewuiuploadrules.h), several rows set at once, each kind's settings beside the list, and one
// Upload whose label carries the amount. On the window framework (ssnewuiwindow.h); the document
// SSNewUIUploadDocs::kUploadRml, its model ssnewuiuploadview.h.
//
// Data: the files are read by the bulk upload's own scan (LLBulkUpload::classify(scan, true) on the main thread, then
// scanOnWorker on the upload pool, at most two at a time: a sound is decoded in full to know its length), and priced by
// its quote. A row's kind is the person's choice among ssupload::choices of what the file was read as; the scan's kind
// follows it (a glTF's materials or its model, a text file's script or notecard), so the batch (LLBulkUpload::start, the
// Upload press) sends what the list shows. What only the selected row needs is read for it alone, when it is selected:
// a picture's transparency (the image decoded and classified on the upload pool, as the classic image uploader
// classifies it) and a script's check (the script window's, sslsl::Model with the region's built-in names). A file added
// again is read again in place unless it was sent (ssupload::addedAgain). "Open classic uploader" opens the selected
// file's own classic uploader, the list staying as it is.
//
// Where they go and uploading (boards 30d, 30e): Into is each kind's folder (LLUUID::null: each asset type's own, as the
// classic paths do) or a folder dropped on it. Upload sends the rows it counts, at most 256 (the rest wait for the next
// press), as one LLBulkUpload::start batch, each row told how its items went (FileOutcome, counted by
// ssupload::Progress). While it runs nothing in the list changes; the rows are their progress and the footer has Stop,
// the bar's own (LLUploadTracker::onCancelClicked on the window's batch). When every sent row has ended the footer says
// what was uploaded, what it cost and what failed (ssupload::endText, ssupload::sums of what each item was told to have
// cost), with Retry for the failures; rows Stop kept from going are listed again for the next press.
//
// The list (Session) is held apart from the window, and the reads and the outcomes come back to it: closing the window
// once a row was sent keeps it (the batch carries on, shown by the bar), and the next window shows its rows as they are,
// done, failed with Retry or still uploading (Review Focus 5). With nothing sent, closing drops it without asking.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "jvcurrency.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiconfirm.h"
#include "llnotificationsutil.h"
#include "ssnewuiuploaddocs.h"
#include "ssnewuiuploadrules.h"
#include "ssnewuiuploadview.h"
#include "ssnewuilslwords.h"
#include "ssnewuimodelengine.h"
#include "ssnewuimodelbundle.h"
#include "ssuploadmaterialrecord.h"
#include "ssrmluiatlas.h"
#include <optional>
#include "slsoundpreview.h"
#include "llaudiofiledecode.h"
#include "llviewertexture.h"
#include "ssuploadmaterialrules.h"

#include "llapp.h"
#include "llbulkupload.h"
#include "llcallbacklist.h"
#include "lldir.h"
#include "lldirpicker.h"
#include "llfile.h"
#include "llfilepicker.h"
#include "llclipboard.h"
#include "llfloatermodelpreview.h"
#include "llfloaterreg.h"
#include "llmodelpreview.h"
#include "llimage.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llsoundsplitupload.h"
#include "llstatusbar.h"
#include "lltrans.h"
#include "lluploadqueue.h"
#include "llviewerassetupload.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewermenufile.h"
#include "sluploadalpha.h"

#include <RmlUi/Core/Context.h>
#include <set>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <memory>

namespace
{
constexpr char  kKind[]         = "upload";
constexpr float kPanelW         = 820.f, kPanelH = 600.f; // board 30
constexpr int   kScansInFlight  = 2; // files read at once: the upload pool's two workers (a sound is decoded in full)
constexpr size_t kBatchMost     = 256; // rows one Upload sends (LLBulkUpload::start's most); the rest wait for the next
constexpr F64    kPreviewTouch  = 0.5;  // s: the picture preview's atlas lease kept (forgotten unused after 30 s)
constexpr float  kPreviewMaxW   = 300.f, kPreviewMaxH = 168.f; // dp: the preview fits in this, its shape kept (board 30f)
constexpr F64    kPollSeconds   = 0.25; // s: the batch's own state (Stop armed, preparing) read again while it uploads
constexpr F64    kModelRetry    = 0.5;  // s: the engine refused a row (held elsewhere): asked again after this
constexpr F64    kModelWait     = 90.0; // s: a model's read and quote, at most (else it says the fee could not be asked)

std::string word(const char* name) { return LLTrans::getString(name); }
std::string word(const char* name, const LLStringUtil::format_map_t& args) { return LLTrans::getString(name, args); }
std::string counted(const char* one, const char* many, long long n, const char* key = "[COUNT]")
{
    if (n == 1)
        return word(one);
    LLStringUtil::format_map_t args;
    args[key] = ssupload::thousands(n);
    return word(many, args);
}
std::string extensionOf(const std::string& file)
{
    std::string ext = gDirUtilp->getExtension(file);
    LLStringUtil::toLower(ext);
    return ext;
}
std::string fee(int lindens) { return lindens > 0 ? JVCurrency::prefix() + ssupload::thousands(lindens) : word("NewUIUploadFree"); }

// Files the classic row sent to their classic uploader, not taken back yet (ssNewUIUploadOpensClassic).
std::vector<std::string> gClassicFiles;

// One listed file: the scan the batch sends, the row the rules count, and what was read for it as the selected row.
struct Entry
{
    std::shared_ptr<LLBulkUpload::FileScan> scan = std::make_shared<LLBulkUpload::FileScan>();
    ssupload::Row row;
    std::string   ext;
    bool          read = false, reading = false, sel = false;
    // read only when it is the selected row
    bool        alphaAsked = false;
    int         alpha = -1; // LLImageAlpha::EClass once read; -2: it could not be decoded
    LLPointer<LLImageRaw> previewRaw; // a picture's preview, decoded with its transparency (made small on the pool)
    uint64_t    checkedWith = 0; // the built-in names' version its check used (0: not checked)
    int         problems = 0;
    int         reads = 0; // times its file was read again (Reload): a preview of an older read is not shown
    std::string firstProblem;
    // once an Upload sent it (board 30e): its row is its progress, nothing in it changes, it is not sent again
    bool               sent = false;
    ssupload::Progress up;
    F64                doneAt = 0.0;    // uploaded cleanly with its batch ended: when (it shows, then fades: ssupload::donePhase)
    int                fee = 0;         // L$ quoted for it when it was sent
    LLUUID             item, folder;    // the newest item it made; where it was sent (null: its kind's folder)
    std::string        reason;          // the last failure's
    bool               reasonUnknown = false; // ... after the file was sent: it may have been charged
    struct Retry
    {
        std::function<bool()> run;  // true when admitted
        int                   cost = 0; // L$ it uploads for
    };
    std::vector<Retry> retries; // the failed items' own retries
    // a model (board 31d): quoted through the model engine, one row at a time
    ssmodel::Settings model;              // its settings: as the engine first read them, handed back, or carried
    bool              modelSet = false;
    SSModelQuote      modelQuote;         // the quote of exactly `model` (fee -1: none)
    SSModelFacts      modelFacts;         // what the engine read of it (the pane)
    std::string       modelProblem;       // what stops it, or why its fee could not be asked
    bool              modelAsked = false; // worked out with `model` (quoted, or stopped by its problem)
    bool              modelAsking = false, modelQueued = false; // the engine on it now; sent by an Upload, waiting
    std::string       modelFrom;          // its settings are this model's (Same settings for the other models)
    int               modelGave = 0;      // its settings went to this many other models
    bool              modelInWindow = false; // open in the model window: that window uploads it (never the list too)
    std::string       modelDefaultName;   // its name from the file, read once (the folder is scanned for its order)
    // a file's materials: every one it has (as read), and those left out by their ticks (by MaterialScan::mIndex); the
    // scan's own list keeps only the ticked ones, so its fee, its items and its send all leave the others out
    std::vector<LLBulkUpload::MaterialScan> allMats;
    std::set<S32>                           skipMats;
    // a .glb sent with its materials (stage 3): what the bundle was sent as, how it ended, the failed materials' outcomes
    // held until it ends (their charge and retry are known only then)
    int                                      matFee = 0;
    std::shared_ptr<SSModelBundleIn>         bundleIn;
    SSModelBundleOut                         bundleOut;
    std::map<int, LLBulkUpload::FileOutcome> heldFails;
};
using EntryPtr = std::shared_ptr<Entry>;

ssupload::Kind kindOfScan(const Entry& e, const std::string& text_files_as)
{
    using LLBulkUpload::EKind;
    const LLBulkUpload::FileScan& s = *e.scan;
    const bool gltf = e.ext == "gltf" || e.ext == "glb";
    switch (s.mKind)
    {
    case LLBulkUpload::KIND_TEXTURE: return ssupload::Kind::Picture;
    case LLBulkUpload::KIND_SOUND: return ssupload::Kind::Sound;
    case LLBulkUpload::KIND_ANIMATION: return ssupload::Kind::Animation;
    case LLBulkUpload::KIND_MATERIAL: return ssupload::kindOfGltf(s.mGltf); // (with meshes: a model, with its materials or not)
    case LLBulkUpload::KIND_SCRIPT:
    case LLBulkUpload::KIND_NOTECARD: return ssupload::kindOfText(e.ext, s.mLines, text_files_as);
    case LLBulkUpload::KIND_MODEL: return gltf ? ssupload::kindOfGltf(s.mGltf) : ssupload::Kind::Model;
    case LLBulkUpload::KIND_ERROR: return ssupload::Kind::Error;
    case LLBulkUpload::KIND_UNSUPPORTED: return ssupload::Kind::Unsupported;
    default: return ssupload::kindFromExtension(e.ext); // (not read yet)
    }
}

// The scan's kind for the row's: what the batch sends (a model row sends nothing: the model uploader takes it).
void followKind(Entry& e)
{
    LLBulkUpload::FileScan& s = *e.scan;
    switch (e.row.kind)
    {
    case ssupload::Kind::Script: s.mKind = LLBulkUpload::KIND_SCRIPT; break;
    case ssupload::Kind::Notecard: s.mKind = LLBulkUpload::KIND_NOTECARD; break;
    case ssupload::Kind::Material: s.mKind = LLBulkUpload::KIND_MATERIAL; break;
    case ssupload::Kind::Model:
    case ssupload::Kind::ModelAndMaterials: s.mKind = LLBulkUpload::KIND_MODEL; break;
    default: break;
    }
}

// The size a picture uploads at: within 1024 x 1024, or the largest the viewer uploads with full size.
void uploadSize(const LLBulkUpload::FileScan& s, bool full, S32& w, S32& h)
{
    const S32 max_w = full ? gSavedSettings.getS32("max_texture_dimension_X") : 1024;
    const S32 max_h = full ? gSavedSettings.getS32("max_texture_dimension_Y") : 1024;
    LLNewFileResourceUploadInfo::bulkImageSize(s.mWidth, s.mHeight, max_w, max_h, w, h);
}

const char* kindWord(ssupload::Kind k)
{
    switch (k)
    {
    case ssupload::Kind::Picture: return "NewUIUploadKindPicture";
    case ssupload::Kind::Sound: return "NewUIUploadKindSound";
    case ssupload::Kind::Animation: return "NewUIUploadKindAnimation";
    case ssupload::Kind::Script: return "NewUIUploadKindScript";
    case ssupload::Kind::Notecard: return "NewUIUploadKindNotecard";
    case ssupload::Kind::Material: return "NewUIUploadKindMaterial";
    case ssupload::Kind::Model: return "NewUIUploadKindModel";
    case ssupload::Kind::ModelAndMaterials: return "NewUIUploadKindModelAndMaterials";
    default: return "NewUIUploadKindUnknown";
    }
}
const char* kindIcon(ssupload::Kind k)
{
    switch (k)
    {
    case ssupload::Kind::Picture: return "llimage(Inv_Texture)";
    case ssupload::Kind::Sound: return "llimage(Inv_Sound)";
    case ssupload::Kind::Animation: return "llimage(Inv_Animation)";
    case ssupload::Kind::Script: return "llimage(Inv_Script)";
    case ssupload::Kind::Notecard: return "llimage(Inv_Notecard)";
    case ssupload::Kind::Material: return "llimage(Inv_Material)";
    case ssupload::Kind::Model:
    case ssupload::Kind::ModelAndMaterials: return "llimage(Inv_Mesh)";
    default: return "llimage(Inv_Invalid)";
    }
}
// Each kind's own folder (where Into = Each kind's folder sends it).
LLFolderType::EType folderType(ssupload::Kind k)
{
    switch (k)
    {
    case ssupload::Kind::Picture: return LLFolderType::FT_TEXTURE;
    case ssupload::Kind::Sound: return LLFolderType::FT_SOUND;
    case ssupload::Kind::Animation: return LLFolderType::FT_ANIMATION;
    case ssupload::Kind::Script: return LLFolderType::FT_LSL_TEXT;
    case ssupload::Kind::Notecard: return LLFolderType::FT_NOTECARD;
    case ssupload::Kind::Material: return LLFolderType::FT_MATERIAL;
    default: return LLFolderType::FT_NONE;
    }
}
// "Timed out" from "timed out": a failure's reason begins the row's state.
std::string sentence(std::string s)
{
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = char(s[0] - 'a' + 'A');
    return s;
}
bool isModel(ssupload::Kind k) { return k == ssupload::Kind::Model || k == ssupload::Kind::ModelAndMaterials; }
// A model's name and settings before anyone set them: the file's name (its level suffix taken off), the defaults.
ssmodel::Settings modelDefaults(Entry& e)
{
    if (e.modelDefaultName.empty())
        e.modelDefaultName = ssNewUIModelNameFromFile(e.scan->mFile); // (once: it reads the folder)
    ssmodel::Settings s;
    s.name = e.modelDefaultName;
    // a .glb as model and materials: its materials go with it (the flat textures are theirs, so the model leaves them
    // out); any other model takes Settings > Uploads' flat textures
    const bool both = e.row.kind == ssupload::Kind::ModelAndMaterials;
    s.materials     = both;
    s.textures      = both ? false : gSavedSettings.getBOOL("UploadFlatTextures");
    s.putOnFirstRez = gSavedSettings.getString("UploadMaterialsGoOn") != "never"; // (a string setting)
    return s;
}
// A .glb sent as model and materials: its materials, their textures as the rules count them, the flat textures the model leaves out
// (Materials switched off in the model window: the row is the model alone, in its fee, its items and its send)
bool withMaterials(const Entry& e)
{
    return e.row.kind == ssupload::Kind::ModelAndMaterials && !e.scan->mMaterials.empty() && (!e.modelSet || e.model.materials);
}
std::vector<ssmat::MatIn> materialIns(const Entry& e)
{
    std::vector<ssmat::MatIn> ins;
    for (const LLBulkUpload::MaterialScan& m : e.scan->mMaterials)
        ins.push_back(LLBulkUpload::matIn(m));
    return ins;
}
// The scan's materials: the file's, without the unticked ones.
void keepMaterials(Entry& e)
{
    e.scan->mMaterials.clear();
    for (const LLBulkUpload::MaterialScan& m : e.allMats)
        if (!e.skipMats.count(m.mIndex))
            e.scan->mMaterials.push_back(m);
}
std::vector<int> imagesLeftOut(const Entry& e, const ssmodel::Settings& s)
{
    return withMaterials(e) && s.textures ? ssmat::imagesLeftOutOfModel(materialIns(e)) : std::vector<int>();
}
bool unreadable(ssupload::Kind k) { return k == ssupload::Kind::Error || k == ssupload::Kind::Unsupported; }
std::string textFilesAs()
{
    static LLCachedControl<std::string> as(gSavedSettings, "UploadTextFilesAs", "read");
    return as();
}
// #703 board 32: what a .glb or .gltf with materials starts as (UploadGltfAs: both, model, materials).
std::string gltfAs()
{
    static LLCachedControl<std::string> as(gSavedSettings, "UploadGltfAs", "both");
    return as();
}

// The list and where it goes (Review Focus 5): held here, not by the window, so that once a row was sent it outlives the
// window (gSession) and the next window shows its rows as they are. A file's read and a row's outcomes come back here,
// whether a window shows it or not; mStale tells the window showing it to look again.
struct Session : std::enable_shared_from_this<Session>
{
    std::vector<EntryPtr>    mEntries;
    LLUUID                   mInto, mDropped; // where the files go (null: each kind's folder); the folder last dropped
    LLUploadTracker::batch_t mBatch = 0;      // the last Upload's batch (its bar; it leaves the tracker after it ends)
    std::string              mNote, mFolderNote; // why the last Upload did not start; a folder with nothing to add
    int                      mInFlight = 0;   // files being read on the pool
    bool                     mStale = true;
    // the model rows (board 31d): the one the engine works on for this list, whether it is uploading, the idle pump
    std::shared_ptr<Entry>   mModelAt;
    bool                     mModelSending = false, mModelPumping = false;
    F64                      mModelSince = 0.0;
    F64                      mModelRetryAt = 0.0; // the engine refused: not asked again before this
    // the preview: the selected model row (the window's), and the row the engine keeps loaded to show it
    std::shared_ptr<Entry>   mLook, mShown;

    ~Session()
    {
        if ((mModelAt || mShown) && !LLApp::isExiting())
            SSNewUIModelEngine::instance().release(this); // (a row it was quoting; at quitting the uploader is gone)
    }

    // A file read (or known from its extension): what it was read as, and what it becomes until the person says otherwise.
    void readDone(Entry& e)
    {
        e.read             = true;
        e.row.detected     = kindOfScan(e, textFilesAs());
        e.row.kind         = ssupload::startKind(e.row.detected, gltfAs());
        e.row.error        = e.scan->mError;
        e.allMats          = e.scan->mMaterials; // (a Reload keeps the ticks: they go by the material's place in the file)
        keepMaterials(e);
        followKind(e);
        price(e);
        if (isModel(e.row.kind))
        {
            for (const EntryPtr& x : mEntries) // (the model window may hold its file already)
                if (x.get() == &e)
                    tieToWindow(x);
            wakeModels();
        }
    }
    // The row's fee and items from the batch's quote, its size, length and parts.
    void price(Entry& e)
    {
        ssupload::Row& r = e.row;
        r.ticked = e.read && !e.sent; // (a file still being read is not counted, nor one already sent)
        if (e.read && isModel(r.kind))
        {
            // its quote, once worked out with its settings; a problem keeps it out (board 31d)
            r.parts        = 1;
            r.modelBlocked = !e.modelProblem.empty();
            r.modelOpen    = e.modelInWindow;
            r.modelReady   = e.modelAsked && e.modelQuote.fee >= 0 && r.modelBlocked == false;
            r.fee          = r.modelReady ? e.modelQuote.fee : 0;
            r.materialFee = r.materialItems = 0;
            if (r.modelReady && withMaterials(e))
            {
                const ssmat::FeePlan plan = ssmat::planFees(e.modelQuote.fee, materialIns(e));
                for (const int f : plan.materialFee)
                    r.materialFee += f;
                r.materialItems = int(plan.materialFee.size());
            }
            r.landImpact   = r.modelReady ? ssmodel::landImpactShown(e.modelQuote.landImpact) : -1;
            return;
        }
        if (!e.read || unreadable(r.kind) || isModel(r.kind))
        {
            r.fee   = 0;
            r.parts = 1;
            return;
        }
        const LLBulkUpload::Quote q = LLBulkUpload::quote(*e.scan, false);
        r.fee   = q.mCost;
        r.parts = std::max(1, int(q.mItems));
        if (r.kind == ssupload::Kind::Picture)
        {
            S32 w = 0, h = 0;
            uploadSize(*e.scan, e.scan->mFullSize, w, h);
            r.width  = w;
            r.height = h;
        }
        r.seconds = r.kind == ssupload::Kind::Sound || r.kind == ssupload::Kind::Animation ? e.scan->mSeconds : 0.0;
    }
    // The next files to read, at most kScansInFlight at once (on the upload pool). A read comes back to this list (gone
    // with it); a row whose file was added again meanwhile (its scan replaced) is read anew, not from the old read.
    void pumpScans()
    {
        for (const EntryPtr& e : mEntries)
        {
            if (mInFlight >= kScansInFlight)
                return;
            if (e->read || e->reading)
                continue;
            e->reading = true;
            ++mInFlight;
            std::shared_ptr<LLBulkUpload::FileScan> scan = e->scan;
            std::weak_ptr<Session> session = shared_from_this();
            const bool posted = LLUploadQueue::instance().runOnWorker([scan]() { LLBulkUpload::scanOnWorker(*scan); },
                                                                      [session, e, scan]()
                                                                      {
                                                                          const std::shared_ptr<Session> s = session.lock();
                                                                          if (!s)
                                                                              return;
                                                                          --s->mInFlight;
                                                                          LLBulkUpload::scanDone(*scan);
                                                                          if (e->scan == scan)
                                                                          {
                                                                              e->reading = false;
                                                                              s->readDone(*e);
                                                                          }
                                                                          s->pumpScans();
                                                                          s->mStale = true;
                                                                      });
            if (!posted) // (no worker: the viewer is quitting)
            {
                --mInFlight;
                e->reading       = false;
                e->scan->mKind   = LLBulkUpload::KIND_ERROR;
                e->scan->mError  = "the viewer is shutting down";
                readDone(*e);
            }
        }
    }
    // ---- models (board 31d) ----
    // The model rows go through the model engine one at a time: each is quoted with its settings once read (and again
    // after they change), and an Upload's ready models are sent one after another in its batch. While the model window
    // (or the classic uploader) holds the engine they wait. Pumped on idle while there is work, the window open or not.
    void wakeModels()
    {
        if (mModelPumping)
            return;
        mModelPumping = true;
        std::weak_ptr<Session> weak = shared_from_this();
        doOnIdleRepeating([weak]() -> bool
        {
            const std::shared_ptr<Session> s = weak.lock();
            if (!s)
                return true;
            if (!s->pumpModels(LLTimer::getTotalSeconds()))
                return false;
            s->mModelPumping = false;
            return true;
        });
    }
    // The window's selected model row (null: none): the engine shows it once nothing else needs the engine.
    void look(const std::shared_ptr<Entry>& e)
    {
        if (e == mLook)
            return;
        mLook = e;
        wakeModels();
    }
    // The preview's hold on the engine: let go when the row is no longer selected, sent, or another row needs it;
    // taken (the model read again, for its picture) when a worked-out model is selected and the engine is free.
    // True while the preview is still being read (the pump keeps going).
    bool showLook(F64 now, bool othersWait)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        if (mShown && (mShown != mLook || mShown->sent || mShown->modelInWindow || othersWait || !engine.held(this)))
        {
            if (engine.held(this))
                engine.release(this);
            mShown.reset();
            mStale = true;
        }
        if (mShown || othersWait || !mLook || mLook->sent || mLook->modelInWindow || !mLook->modelAsked ||
            !mLook->modelProblem.empty() || now < mModelRetryAt)
        {
            if (mShown && !engine.facts().read)
            {
                engine.pump(now);
                return true;
            }
            return false;
        }
        if (!engine.claim(this, false))
        {
            mModelRetryAt = now + kModelRetry;
            return false;
        }
        if (!engine.open(mLook->scan->mFile, mLook->model))
        {
            engine.release(this);
            mModelRetryAt = now + kModelRetry;
            return false;
        }
        mShown = mLook;
        mStale = true;
        return true;
    }
    // The next model row for the engine: one an Upload sent, else one not worked out with its settings yet.
    // A model goes by one path, once (ssupload::modelTurn): never one open in the model window, nor one sent on or ended.
    std::shared_ptr<Entry> nextModel() const
    {
        for (const ssupload::ModelTurn want : { ssupload::ModelTurn::Send, ssupload::ModelTurn::Ask })
            for (const EntryPtr& e : mEntries)
                if (ssupload::modelTurn(e->row, e->read, e->sent, e->modelQueued, e->modelAsked, e->up) == want)
                    return e;
        return nullptr;
    }
    // True when nothing is left to do.
    bool pumpModels(F64 now)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        stopModels();
        if (mModelAt)
        {
            Entry& e = *mModelAt;
            if (!engine.held(this))
            {
                // the model window took it: this row is asked again later (one sent waits for it)
                e.modelAsking = false;
                mModelAt.reset();
                mModelSending = false;
                mStale = true;
                return false;
            }
            engine.pump(now);
            if (mModelSending)
                return false; // (its outcome comes from the engine)
            const SSModelFacts& f = engine.facts();
            const bool timedOut = now - mModelSince > kModelWait;
            const bool worked = f.read && (engine.clock().fresh() || engine.clock().failed() ||
                                           (f.settled && engine.blocking() > 0));
            if (worked || timedOut)
                modelWorked(e, timedOut && !worked);
            return false;
        }
        const std::shared_ptr<Entry> next = nextModel();
        if (showLook(now, next != nullptr))
            return false;
        if (!next)
            return true;
        if (now < mModelRetryAt)
            return false; // (refused a moment ago: asked again in a while, not every frame)
        if (!engine.claim(this, false))
        {
            mModelRetryAt = now + kModelRetry; // (the model window, or the classic uploader, has it)
            return false;
        }
        mShown.reset(); // (the preview's model, if any, gives way to this row's)
        const ssmodel::Settings first = next->modelSet ? next->model : modelDefaults(*next);
        if (engine.open(next->scan->mFile, first))
            engine.setLeftOutImages(imagesLeftOut(*next, first));
        else
        {
            engine.release(this);
            mModelRetryAt = now + kModelRetry;
            return false;
        }
        mModelAt          = next;
        mModelSince       = now;
        next->modelAsking = true;
        mStale            = true;
        return false;
    }
    // The engine has read and quoted the row (or found what stops it): kept for the row, or, sent by an Upload, sent.
    void modelWorked(Entry& e, bool timedOut)
    {
        SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        const SSModelFacts& f = engine.facts();
        e.model        = engine.settings();
        e.modelSet     = true;
        e.modelFacts   = f;
        e.modelAsking  = false;
        e.modelAsked   = true;
        e.modelQuote   = engine.quote();
        e.modelProblem.clear();
        for (const ssmodel::Problem& p : f.problems)
            if (ssmodel::blocks(p, e.model.skin))
            {
                e.modelProblem = ssNewUIModelProblemText(p, e.model.name);
                break;
            }
        if (e.modelProblem.empty() && (timedOut || !engine.clock().fresh()))
        {
            LLStringUtil::format_map_t args;
            args["[REASON]"] = timedOut || e.modelQuote.error.empty() ? word("NewUIUploadModelTimedOut") : e.modelQuote.error;
            e.modelProblem   = word("NewUIUploadModelNoFee", args);
        }
        if (!e.modelProblem.empty())
            e.modelQuote.fee = -1;
        if (e.modelQueued)
        {
            e.modelQueued = false;
            // sent only on a quote of exactly its settings, for no more than the fee the Upload was pressed for
            std::string why = e.modelProblem;
            ssmat::FeePlan plan;
            if (why.empty() && withMaterials(e))
            {
                // the materials go on the quote they were pressed for too: a texture dearer than it was is not charged
                plan = ssmat::planFees(e.modelQuote.fee, materialIns(e));
                int mats = 0;
                for (const int f : plan.materialFee)
                    mats += f;
                if (mats > e.matFee)
                {
                    LLStringUtil::format_map_t args;
                    args["[FEE]"] = ssupload::thousands(e.modelQuote.fee + mats);
                    why           = word("NewUIUploadModelFeeRose", args);
                }
            }
            if (why.empty() && e.modelQuote.fee > e.fee - e.matFee)
            {
                LLStringUtil::format_map_t args;
                args["[FEE]"] = ssupload::thousands(e.modelQuote.fee);
                why           = word("NewUIUploadModelFeeRose", args);
            }
            if (why.empty())
            {
                const std::weak_ptr<Session> session = shared_from_this();
                const std::weak_ptr<Entry>   weak    = mModelAt;
                if (withMaterials(e))
                {
                    // a folder of its own, the model, then its materials, in this batch
                    auto in       = std::make_shared<SSModelBundleIn>();
                    in->file      = e.scan->mFile;
                    in->into      = e.folder.notNull() ? e.folder : gInventory.findUserDefinedCategoryUUIDForType(LLFolderType::FT_OBJECT);
                    in->name      = e.model.name;
                    in->materials = true;
                    in->putOn     = e.model.putOnFirstRez;
                    in->fees      = plan;
                    in->plan.mats = e.scan->mMaterials;
                    in->links     = engine.facts().links;
                    e.bundleIn    = in;
                    e.bundleOut   = SSModelBundleOut();
                    e.heldFails.clear();
                    mModelSending = runBundle(mModelAt, false, mBatch);
                }
                else
                    mModelSending = engine.upload(mBatch, e.folder, [session, weak](const LLBulkUpload::FileOutcome& o)
                    {
                        const std::shared_ptr<Session> s = session.lock();
                        const EntryPtr row = weak.lock();
                        if (s && row)
                            s->modelOutcome(*row, o);
                    });
                if (mModelSending)
                    return; // (its Sent, with its cost, comes from the engine)
                why = word("NewUIUploadModelNotSent");
            }
            failModel(e, why);
        }
        if (mLook == mModelAt && !e.sent && !nextModel())
            mShown = mModelAt; // (kept loaded: its picture is the pane's preview)
        else
            engine.release(this);
        mModelAt.reset();
        price(e);
        mStale = true;
    }
    // A sent model that could not go: failed in the batch, nothing charged.
    void failModel(Entry& e, const std::string& why)
    {
        LLUploadTracker::Failure failure;
        failure.mName   = e.scan->mName;
        failure.mReason = why;
        LLUploadTracker::instance().failed(mBatch, failure);
        LLBulkUpload::FileOutcome o;
        o.state  = LLBulkUpload::FileOutcome::Failed;
        o.reason = why;
        hear(e, o);
        // its materials were never sent: stopped, nothing charged for them
        const int rest = e.up.items - 1;
        if (rest > 0)
        {
            LLUploadTracker::instance().cancelled(mBatch, rest);
            LLBulkUpload::FileOutcome c;
            c.state = LLBulkUpload::FileOutcome::Cancelled;
            for (int i = 0; i < rest; ++i)
                hear(e, c);
        }
    }
    // The bundle (stage 3): the file's folder, its model, then its materials, each heard on the row. A retry sends only
    // the materials that did not finish, into the same folder, never the model.
    bool runBundle(const EntryPtr& row, bool retry, U32 batch)
    {
        const std::weak_ptr<Session> session = shared_from_this();
        const std::weak_ptr<Entry>   weak    = row;
        auto item = [session, weak](int which, const LLBulkUpload::FileOutcome& o)
        {
            const std::shared_ptr<Session> s = session.lock();
            const EntryPtr x = weak.lock();
            if (s && x)
                s->bundleItem(*x, which, o);
        };
        auto done = [session, weak](const SSModelBundleOut& out)
        {
            const std::shared_ptr<Session> s = session.lock();
            const EntryPtr x = weak.lock();
            if (s && x)
                s->bundleDone(*x, out);
        };
        return retry ? SSModelBundle::retry(row->bundleOut, *row->bundleIn, batch, item, done)
                     : SSModelBundle::start(*row->bundleIn, batch, item, done);
    }
    // -1 is the model (as a model alone is heard); a failed material waits for the end, which knows whether it was charged
    void bundleItem(Entry& e, int which, const LLBulkUpload::FileOutcome& o)
    {
        if (which < 0)
        {
            modelOutcome(e, o);
            return;
        }
        if (o.state == LLBulkUpload::FileOutcome::Failed)
        {
            e.heldFails[which] = o;
            return;
        }
        hear(e, o);
    }
    void bundleDone(Entry& e, const SSModelBundleOut& out)
    {
        e.bundleOut = out;
        const std::weak_ptr<Session> session = shared_from_this();
        std::map<int, LLBulkUpload::FileOutcome> held;
        held.swap(e.heldFails);
        const auto started = std::make_shared<bool>(false); // (one Retry sends every unfinished material: the first run does it)
        bool first = true;
        for (auto& [which, o] : held)
        {
            const bool blocked   = std::find(out.retry.blocked.begin(), out.retry.blocked.end(), which) != out.retry.blocked.end();
            const bool retryable = std::find(out.retry.materials.begin(), out.retry.materials.end(), which) != out.retry.materials.end();
            // the plan knows what was charged: a texture up is reused, so "failed after its texture" can be retried; only a
            // texture of unknown outcome blocks (a material the plan does not retry keeps what the job said)
            o.charge_unknown = blocked || (!retryable && o.charge_unknown);
            o.retry          = nullptr;
            o.retry_cost     = 0;
            if (retryable && !o.charge_unknown)
            {
                for (const EntryPtr& x : mEntries)
                    if (x.get() == &e)
                    {
                        const std::weak_ptr<Entry> self = x;
                        o.retry = [session, self, started]() -> bool
                        {
                            if (*started)
                                return true;
                            const std::shared_ptr<Session> s = session.lock();
                            const EntryPtr x2 = self.lock();
                            if (!s || !x2 || !x2->bundleIn || x2->bundleOut.retry.materials.empty())
                                return false;
                            const ssmat::RetryPlan& r = x2->bundleOut.retry;
                            const U32 batch = LLUploadTracker::instance().begin(x2->scan->mName, S32(r.materials.size()), r.cost, false);
                            if (!s->runBundle(x2, true, batch))
                            {
                                LLUploadTracker::instance().cancelled(batch, S32(r.materials.size()));
                                return false;
                            }
                            *started = true;
                            return true;
                        };
                        o.retry_cost = first ? out.retry.cost : 0; // (the one retry's cost, counted once)
                        first        = false;
                        break;
                    }
            }
            hear(e, o);
        }
    }
    // How a sent model went (the engine's word); the next one goes.
    void modelOutcome(Entry& e, const LLBulkUpload::FileOutcome& o)
    {
        hear(e, o);
        if (o.state == LLBulkUpload::FileOutcome::Sent)
            return;
        if (mModelAt.get() == &e)
        {
            mModelSending = false;
            SSNewUIModelEngine::instance().release(this);
            mModelAt.reset();
        }
        wakeModels();
    }
    // Stop on the batch: the sent models still waiting are cancelled (one already uploading finishes).
    void stopModels()
    {
        if (!mBatch || !LLUploadTracker::instance().isCancelled(mBatch))
            return;
        for (const EntryPtr& e : mEntries)
        {
            if (!e->modelQueued)
                continue;
            e->modelQueued = false;
            const int items = std::max(1, e->up.items); // (a .glb with materials: each is stopped too)
            LLUploadTracker::instance().cancelled(mBatch, items);
            LLBulkUpload::FileOutcome o;
            o.state = LLBulkUpload::FileOutcome::Cancelled;
            for (int i = 0; i < items; ++i)
                hear(*e, o);
            if (mModelAt == e && !mModelSending)
            {
                e->modelAsking = false;
                SSNewUIModelEngine::instance().release(this);
                mModelAt.reset();
            }
        }
    }
    // A model uploaded from the model window holding its row: the row is that upload (board 31d). Uploaded again from
    // the window after a failure, it is that attempt: its one item counted once, its fee the one charged.
    void heardFromWindow(Entry& e, const LLBulkUpload::FileOutcome& o)
    {
        if (!e.sent || (o.state == LLBulkUpload::FileOutcome::Sent && e.up.ended()))
        {
            e.sent = true;
            e.item.setNull();
            e.reason.clear();
            e.reasonUnknown = false;
            e.retries.clear();
            price(e);
        }
        if (o.state == LLBulkUpload::FileOutcome::Sent)
            e.fee = std::max(0, o.cost);
        using State = LLBulkUpload::FileOutcome::State;
        const ssupload::Heard heard = o.state == State::Sent     ? ssupload::Heard::Sent
                                      : o.state == State::Done   ? ssupload::Heard::Done
                                      : o.state == State::Failed ? ssupload::Heard::Failed
                                                                 : ssupload::Heard::Cancelled;
        e.up.items = 1;
        e.up.hearAttempt(heard, o.state == State::Failed && o.charge_unknown, o.cost);
        if (o.state == State::Done && o.item.notNull())
            e.item = o.item;
        if (o.state == State::Failed)
        {
            e.reason        = o.reason;
            e.reasonUnknown = o.charge_unknown; // (no Retry here: the model window offers Upload again)
        }
        mStale = true;
    }
    // What the model window gets for a row: the file and its settings, how many other models there are, and what comes
    // back (settings and quote, Same settings for the others, how an upload from the window went, when it lets go).
    SSModelHandoff handoffFor(const EntryPtr& row, const LLUUID& into)
    {
        SSModelHandoff h;
        h.file        = row->scan->mFile;
        h.into        = into;
        h.settings    = row->modelSet ? row->model : modelDefaults(*row);
        h.hasSettings = row->modelSet;
        for (const EntryPtr& x : mEntries)
            h.others += x != row && x->read && isModel(x->row.kind) && !x->sent ? 1 : 0;
        const std::weak_ptr<Session> session = shared_from_this();
        const std::weak_ptr<Entry>   weak    = row;
        h.back = [session, weak](const ssmodel::Settings& s, const SSModelQuote& q, const SSModelFacts& f)
        {
            const std::shared_ptr<Session> ss = session.lock();
            const EntryPtr x = weak.lock();
            if (!ss || !x || x->sent)
                return;
            x->model    = s;
            x->modelSet = true;
            x->modelProblem.clear();
            x->modelQuote = q;
            x->modelFacts = f;
            x->modelAsked = q.fee >= 0; // (else it is asked again with these settings)
            x->modelFrom.clear();
            ss->price(*x);
            ss->mStale = true;
            ss->wakeModels();
        };
        h.toOthers = [session, weak](const ssmodel::Settings& s)
        {
            const std::shared_ptr<Session> ss = session.lock();
            const EntryPtr x = weak.lock();
            if (ss && x)
                ss->carryModel(*x, s);
        };
        h.outcome = [session, weak](const LLBulkUpload::FileOutcome& o)
        {
            const std::shared_ptr<Session> ss = session.lock();
            const EntryPtr x = weak.lock();
            if (ss && x)
                ss->heardFromWindow(*x, o);
        };
        // the window has the row until it closes (or never opens for it): only then is it the list's again
        h.closed = [session, weak]()
        {
            const std::shared_ptr<Session> ss = session.lock();
            const EntryPtr x = weak.lock();
            if (!ss || !x || !x->modelInWindow)
                return;
            x->modelInWindow = false;
            ss->price(*x);
            ss->mStale = true;
            ss->wakeModels();
        };
        return h;
    }
    // The row is the model window's now: out of the list's Upload and quoting (one path, once).
    void giveToWindow(const EntryPtr& row)
    {
        row->modelInWindow = true;
        if (mModelAt == row && !mModelSending)
        {
            SSNewUIModelEngine::instance().release(this); // (the window takes the engine)
            row->modelAsking = false;
            mModelAt.reset();
        }
        price(*row);
        mStale = true;
    }
    // The model window holds this row's file (opened any way): the row is tied to it as if opened from the row.
    void tieToWindow(const EntryPtr& row)
    {
        if (!row->read || !isModel(row->row.kind) || row->sent || row->modelInWindow)
            return;
        if (ssNewUIModelTie(handoffFor(row, mInto)))
            giveToWindow(row);
    }
    // Same settings for the other models: each other model row not sent takes them, keeping its own name, level files
    // and physics file (ssmodel::carried), and is asked again.
    void carryModel(Entry& from, const ssmodel::Settings& s)
    {
        int gave = 0;
        for (const EntryPtr& e : mEntries)
        {
            if (e.get() == &from || !e->read || !isModel(e->row.kind) || e->sent || e->modelQueued)
                continue;
            e->model        = ssmodel::carried(s, e->modelSet ? e->model : modelDefaults(*e));
            e->modelSet     = true;
            e->modelAsked   = false;
            e->modelProblem.clear();
            e->modelQuote   = SSModelQuote();
            e->modelFrom    = gDirUtilp->getBaseFileName(from.scan->mFile);
            price(*e);
            ++gave;
        }
        from.modelGave = gave;
        mStale         = true;
        wakeModels();
    }

    // One item of a sent row: sent, done (the item it made, what it cost), failed (why, whether something was charged,
    // its retry and what that costs) or cancelled by Stop.
    void hear(Entry& e, const LLBulkUpload::FileOutcome& o)
    {
        using State = LLBulkUpload::FileOutcome::State;
        const ssupload::Heard heard = o.state == State::Sent     ? ssupload::Heard::Sent
                                      : o.state == State::Done   ? ssupload::Heard::Done
                                      : o.state == State::Failed ? ssupload::Heard::Failed
                                                                 : ssupload::Heard::Cancelled;
        e.up.hear(heard, o.state == State::Failed && o.charge_unknown, o.cost);
        if (o.state == State::Done && o.item.notNull())
            e.item = o.item;
        if (o.state == State::Failed)
        {
            e.reason        = o.reason;
            e.reasonUnknown = o.charge_unknown;
            if (o.retry && !o.charge_unknown)
                e.retries.push_back({ o.retry, o.retry_cost });
        }
        mStale = true;
    }
};
// The list kept for the next window (null: none; a new window starts one).
std::shared_ptr<Session> gSession;
std::shared_ptr<Session> adoptSession()
{
    if (!gSession)
        gSession = std::make_shared<Session>();
    // (what only a window read, a picture's transparency, is read again by this one)
    for (const EntryPtr& e : gSession->mEntries)
        e->alphaAsked = e->alphaAsked && e->alpha != -1;
    gSession->mStale = true;
    return gSession;
}

class UploadWindow final : public SSNewUIWindow
{
public:
    ~UploadWindow() override { *mAlive = false; }

    const char* rml() const override { return SSNewUIUploadDocs::kUploadRml; }
    const char* model() const override { return "upload"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        fillWords();
        return ssuploadv::bind(m, mV, mEvents.dispatcher());
    }
    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        // the balance the footer compares with ("L$44, you have L$30"): read each time, so the label stays true
        const S32 balance = gStatusBar ? gStatusBar->getBalance() : 0;
        if (balance != mBalance)
        {
            mBalance = balance;
            mStale   = true;
        }
        if (busy())
        {
            // the batch's own state (Stop armed, the item being prepared) is the tracker's: read again now and then
            if (now - mPolled >= kPollSeconds)
            {
                mPolled = now;
                mStale  = true;
            }
        }
        ageDone(now);
        showPreview(now);
        showSound();
        if (mStale)
        {
            mStale = false;
            refresh();
        }
        scrollToAdded();
        return false; // (dirty() marks the window changed)
    }
    // Once a row was sent the list is kept for the next window (its reads and outcomes keep coming back to it); with
    // nothing sent it is dropped without asking (nothing was spent).
    // The rows that uploaded cleanly, once their batch has ended: where they went shows a while, then they fade and
    // leave, the rows under them moving up (ssupload::donePhase; owner, 2026-12-07), held while the pointer is on the list. Not while a batch uploads: its
    // footer counts its rows.
    void ageDone(F64 now)
    {
        if (busy())
            return;
        // nothing moves under the pointer (ssupload::listHeld)
        Rml::Element* list    = doc ? doc->GetElementById("ulist") : nullptr;
        const bool    hovered = list && list->IsPseudoClassSet("hover");
        if (hovered)
            mListLeftAt = now;
        const bool            held = ssupload::listHeld(hovered, mListLeftAt, now);
        std::vector<EntryPtr> gone;
        for (const EntryPtr& e : mEntries)
        {
            if (!ssupload::uploadedCleanly(e->sent, e->up))
            {
                e->doneAt = 0.0;
                continue;
            }
            if (e->doneAt <= 0.0)
            {
                e->doneAt = now;
                continue;
            }
            e->doneAt = ssupload::heldDoneAt(e->doneAt, now, mAgedAt, held);
            const ssupload::DonePhase was = ssupload::donePhase(std::max(0.0, mAgedAt - e->doneAt));
            const ssupload::DonePhase is  = ssupload::donePhase(now - e->doneAt);
            if (is == ssupload::DonePhase::Gone)
                gone.push_back(e);
            else if (is != was)
                mStale = true; // (its row fades)
        }
        mAgedAt = now;
        removeEntries(gone);
    }
    // The engine shows the selected model's picture for this window (drag, wheel and Frame it again act on it).
    bool previewHeld() const
    {
        const SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
        const Entry*              e      = const_cast<UploadWindow*>(this)->focusedEntry();
        return e && engine.held(mS.get()) && (mS->mShown.get() == e || mS->mModelAt.get() == e) && engine.facts().read;
    }
    bool wantsDrag(Rml::Element* hover) override
    {
        for (Rml::Element* el = hover; el && el != doc; el = el->GetParentNode())
            if (el->IsClassSet("ufr"))
                return false; // (Frame it again is a click)
            else if (el->GetId() == "umprev")
            {
                mOrbitX = mOrbitY = 0;
                return previewHeld();
            }
        return false;
    }
    void dragMove(S32 dx, S32 dy) override
    {
        if (previewHeld())
            SSNewUIModelEngine::instance().orbit(dx - mOrbitX, dy - mOrbitY);
        mOrbitX = dx;
        mOrbitY = dy;
    }
    void dragEnd() override { mOrbitX = mOrbitY = 0; }
    // The selected row's preview, fitted into the pane with its shape kept. A picture is read from its file (a texture
    // of its own, not the cache's: a Reload shows the new pixels). A model is the model engine's own picture, while the
    // engine holds that row (Session::showLook). Leased from the atlas and touched now and then, as the model window's.
    void showPreview(F64 now)
    {
        Entry*     e       = focusedEntry();
        const bool open    = e && !e->sent && e->read && !busy();
        const bool picture = open && e->row.kind == ssupload::Kind::Picture;
        const bool model   = open && isModel(e->row.kind);
        EntryPtr   look;
        for (const EntryPtr& p : mEntries)
            if (model && p.get() == e)
                look = p;
        mS->look(look);
        LLViewerTexture* tex = nullptr;
        std::string      key;
        if (picture)
            key = e->scan->mFile + "#" + std::to_string(e->reads);
        else if (model)
        {
            const SSNewUIModelEngine& engine = SSNewUIModelEngine::instance();
            const bool mine = engine.held(mS.get()) && (mS->mShown.get() == e || mS->mModelAt.get() == e);
            tex = mine && engine.facts().read ? engine.preview() : nullptr;
            key = "model#" + std::to_string(reinterpret_cast<uintptr_t>(tex));
        }
        put(mV.prevNote, model && !tex && e->modelAsked && e->modelProblem.empty() ? word("NewUIUploadPreviewReading") : std::string(),
            "prevNote");
        if (key != mPrevKey)
        {
            dropPreview();
            mPrevKey = key;
        }
        // a picture: made from its own decode (the transparency read), once that is back
        if (picture && mPrevTex.isNull() && e->previewRaw.notNull())
        {
            mPrevTex = LLViewerTextureManager::getLocalTexture(e->previewRaw.get(), false);
            if (mPrevTex.notNull())
                mPrevTex->setBoostLevel(LLGLTexture::BOOST_PREVIEW);
        }
        if (picture)
            tex = mPrevTex;
        if (!tex || (now < mPrevTouch && !mPrevSource.empty()))
            return;
        Rml::Vector2i     dims(0, 0);
        const std::string src = SSRmlUiAtlas::instance().viewerImageSource(tex, kPreviewMaxW * kPreviewMaxH, &dims);
        if (src.empty() || dims.x <= 0 || dims.y <= 0)
            return; // (not read or not on the GPU yet)
        mPrevTouch = now + kPreviewTouch;
        if (src != mPrevSource)
        {
            if (!mPrevSource.empty())
                SSRmlUiAtlas::instance().forgetViewerImageSource(mPrevSource);
            mPrevSource = src;
            const float fit = std::min(kPreviewMaxW / float(dims.x), kPreviewMaxH / float(dims.y));
            put(mV.prevW, int(dims.x * fit), "prevW");
            put(mV.prevH, int(dims.y * fit), "prevH");
            put(mV.prev, "llpicture('" + src + "' " + std::to_string(dims.x) + " " + std::to_string(dims.y) + ")", "prev");
        }
        put(mV.prevOn, true, "prevOn");
    }
    // The selected sound, played just for you (SLSoundPreview: a local clip, nothing in-world), decoded from its file
    // on the upload pool when Play is first pressed. Another row, a Reload or closing stops it.
    void showSound()
    {
        Entry*            e    = focusedEntry();
        const bool        want = e && !e->sent && e->read && e->row.kind == ssupload::Kind::Sound;
        const std::string key  = want ? e->scan->mFile + "#" + std::to_string(e->reads) : std::string();
        if (key != mSndKey)
        {
            mSnd.reset();
            mSndKey      = key;
            mSndDecoding = false;
            put(mV.sndNote, std::string(), "sndNote");
        }
        mSnd.forgetStaleEngine();
        if (mSnd.hasWork())
            mSnd.idle();
        put(mV.sndPlaying, mSnd.playing() || mSndDecoding, "sndPlaying");
        const U32 rate = std::max<U32>(1, mSnd.rate());
        put(mV.sndTime, mSnd.frames() ? clock(mSnd.cursor() / rate) + " / " + clock(mSnd.frames() / rate) : std::string(), "sndTime");
    }
    static std::string clock(U32 seconds) { return llformat("%u:%02u", seconds / 60, seconds % 60); }
    void playSound()
    {
        if (mSndKey.empty() || mSndDecoding)
            return;
        if (mSnd.state() == SLSoundPreview::READY)
        {
            if (mSnd.playing())
                mSnd.pause();
            else
            {
                if (mSnd.frames() && mSnd.cursor() + 1 >= mSnd.frames())
                    mSnd.seek(0); // (from the start again once it ended)
                mSnd.play();
            }
            return;
        }
        Entry* e = focusedEntry();
        if (!e)
            return;
        auto              clip  = std::make_shared<LLAudioClip>();
        auto              error = std::make_shared<std::string>();
        auto              ok    = std::make_shared<bool>(false);
        const std::string file  = e->scan->mFile, key = mSndKey;
        const std::shared_ptr<bool> alive = mAlive;
        mSndDecoding = true;
        const bool posted = LLUploadQueue::instance().runOnWorker(
            [clip, error, ok, file]() { *ok = llaudio_decode_file(file, *clip, *error) == LLAUDIO_DEC_OK; },
            [this, alive, clip, ok, key]()
            {
                if (!*alive || key != mSndKey)
                    return;
                mSndDecoding = false;
                if (!*ok || clip->mSamples.empty())
                {
                    put(mV.sndNote, word("NewUIUploadSoundCantPlay"), "sndNote");
                    return;
                }
                mSnd.setPCM(std::make_shared<const std::vector<S16>>(std::move(clip->mSamples)), 1, LLAUDIO_UPLOAD_SAMPLE_RATE);
                mSnd.play();
                if (mSnd.state() == SLSoundPreview::NO_AUDIO)
                    put(mV.sndNote, word("NewUIUploadSoundNoAudio"), "sndNote");
            });
        if (!posted)
            mSndDecoding = false;
    }
    // Lets go of the preview: its atlas lease, and a picture's own texture (a model's picture is the engine's: its
    // uploader tells the atlas when it goes).
    void dropPreview()
    {
        if (!mPrevSource.empty())
            SSRmlUiAtlas::instance().forgetViewerImageSource(mPrevSource);
        if (mPrevTex.notNull())
            SSRmlUiAtlas::instance().forgetViewerTexture(mPrevTex);
        mPrevSource.clear();
        mPrevTex = nullptr;
        mPrevTouch = 0.0;
        put(mV.prevOn, false, "prevOn");
    }
    // The first file added, once its row is in the list: into view.
    void scrollToAdded()
    {
        if (!mScrollTo || !doc)
            return;
        const auto       at   = std::find(mEntries.begin(), mEntries.end(), mScrollTo);
        Rml::Element*    list = doc->GetElementById("ulist");
        Rml::ElementList rows;
        if (list)
            list->QuerySelectorAll(rows, ".urow");
        if (at == mEntries.end() || !list)
            mScrollTo.reset();
        else if (rows.size() == mEntries.size())
        {
            rows[size_t(at - mEntries.begin())]->ScrollIntoView(false);
            mScrollTo.reset();
        }
    }
    void onClosed() override
    {
        *mAlive = false; // (what only this window asked, a picture's transparency, comes back to nothing)
        mClosed = true;
        dropPreview();
        mSnd.reset();
        mS->look(nullptr); // (the engine is let go once no window shows the preview)
        // the rows that uploaded go; the rest stay for the next window (ssupload::keptAfterClose)
        const bool up = busy();
        mEntries.erase(std::remove_if(mEntries.begin(), mEntries.end(), [up](const EntryPtr& e)
                                      { return !ssupload::keptAfterClose(e->sent, e->up, up); }),
                       mEntries.end());
        if (mEntries.empty() && gSession == mS)
            gSession.reset();
    }
    // Closing it while it uploads leaves the batch running: the bar at the top right shows it, and its toast says how it
    // ended (board 30e); the next window shows the rows as they are.
    bool closeRequested() override
    {
        return true;
    }
    // An inventory folder dropped on Into: the files go there (board 30d).
    void inventoryDropAt(Rml::Element* hover, MASK, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                         std::string&) override
    {
        *accept = ACCEPT_NO;
        bool overInto = false;
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            overInto |= e->GetId() == "uinto";
        if (!overInto || busy() || type != DAD_CATEGORY || !cargo)
            return;
        const LLUUID id = static_cast<LLInventoryCategory*>(cargo)->getUUID();
        if (!ssNewUIUploadFolderOk(id))
            return; // (the library, the Trash, Current Outfit, Marketplace listings)
        *accept = ACCEPT_YES_SINGLE;
        if (drop)
        {
            takeFolder(id);
        }
    }
    bool onReturn(Rml::Element* field, MASK) override
    {
        if (!field || field->GetId() != "uname")
            return false;
        commitName();
        return true;
    }
    bool onKey(KEY key, MASK mask) override
    {
        const bool control = (mask & MASK_CONTROL) != 0;
        if (control && key == 'A')
        {
            for (const EntryPtr& e : mEntries)
                e->sel = true;
            mStale = true;
            return true;
        }
        // Shift+F10: the selected rows' menu, as a right-click on them
        if (mask == MASK_SHIFT && key == KEY_F10)
        {
            if (focused() < 0)
                return false;
            openRowMenu(nullptr);
            return true;
        }
        if (mask != MASK_NONE)
            return false;
        if (key == KEY_DELETE)
        {
            removeSelected();
            return true;
        }
        if ((key == KEY_UP || key == KEY_DOWN) && !mEntries.empty())
        {
            const int at = focused();
            const int to = at < 0 ? 0 : std::clamp(at + (key == KEY_UP ? -1 : 1), 0, int(mEntries.size()) - 1);
            selectOnly(size_t(to));
            return true;
        }
        return false;
    }
    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows(4);
        rows[0].label = word("NewUIUploadAddFiles");
        rows[0].off   = busy();
        rows[0].run   = [this, alive = mAlive]() { if (*alive) addFilesPicked(); };
        rows[1].label = word("NewUIUploadAddFolder");
        rows[1].off   = busy();
        rows[1].run   = [this, alive = mAlive]() { if (*alive) addFolderPicked(); };
        rows[2].label = word("NewUIUploadClear");
        rows[2].off   = mEntries.empty() || busy();
        rows[2].run   = [this, alive = mAlive]() { if (*alive) clearList(); };
        rows[3].label = word("NewUIUploadSettings");   // #703 board 31d: Settings › Uploads (board 32)
        rows[3].run   = []() { ssNewUIShowUploadSettings(); };
        return rows;
    }

    // ---- what Task 5 (uploading) and Task 6 (the ways in) use ----
    // `files` join the list; `into` the folder they go to (offered again in Into's menu). A file already listed, by any
    // spelling, is one row: read again in place when it was not sent (the person fixed it, as the error note says), left
    // as it is when it was (ssupload::addedAgain). While the list uploads they are listed for the next Upload, settable
    // once it ends.
    void addFiles(const std::vector<std::string>& files, const LLUUID& into = LLUUID::null)
    {
        if (into.notNull() && !busy()) // (while it uploads Into is greyed: the files join, the folder is not taken)
            takeFolder(into);
        mFolderNote.clear();
        EntryPtr                 firstAdded;
        std::vector<std::string> listed;
        std::vector<bool>        sent;
        for (const EntryPtr& e : mEntries)
        {
            listed.push_back(e->scan->mFile);
            sent.push_back(e->sent);
        }
        const size_t thisAdd = listed.size(); // (a file given twice in this add: the row it made, one read)
        for (const std::string& f : ssupload::onceEach(files))
        {
            if (f.empty())
                continue;
            size_t at = 0;
            const ssupload::Again again = ssupload::addedAgain(listed, sent, f, at, thisAdd);
            if (again == ssupload::Again::Reread && at < mEntries.size())
                reread(*mEntries[at]);
            if (again != ssupload::Again::Add)
                continue;
            listed.push_back(f);
            sent.push_back(false);
            EntryPtr e  = std::make_shared<Entry>();
            e->scan->mFile = f;
            e->ext      = extensionOf(f);
            e->row.file = f;
            e->row.name = gDirUtilp->getBaseFileName(f, false);
            // a picture starts at its own size (up to 2048 x 2048) unless Settings says 1024 x 1024; each row can change it
            e->scan->mFullSize = gSavedSettings.getBOOL("BulkUpload2KTextures");
            if (!LLBulkUpload::classify(*e->scan, true))
                readDone(*e); // (the extension says all: a model, a file that cannot upload)
            mEntries.push_back(e);
            if (!firstAdded)
                firstAdded = e;
        }
        // the rows that did not upload go below the files just added, under their heading (ssupload::groupNotUploaded)
        if (!busy())
        {
            std::vector<bool> notUp;
            for (const EntryPtr& x : mEntries)
                notUp.push_back(ssupload::notUploaded(x->sent, x->up));
            ssupload::groupNotUploaded(mEntries, notUp);
            mAnchor = -1;
        }
        // the first file added is selected, its settings beside the list, the list scrolled to it (owner, 2026-12-07)
        if (firstAdded)
            if (auto at = std::find(mEntries.begin(), mEntries.end(), firstAdded); at != mEntries.end())
            {
                selectOnly(size_t(at - mEntries.begin()));
                mScrollTo = firstAdded;
            }
        pumpScans();
        mStale = true;
    }
    // A listed file read again (added again): a fresh scan (a read of the old one still on the pool is not taken), the
    // name typed for it kept, what only the selected row read asked again.
    // What a model row not worked out yet is waiting on: the engine reading its files, its fee, or its turn.
    std::string modelWait(const Entry& e) const
    {
        if (!e.modelAsking)
            return word("NewUIUploadModelWaiting");
        return word(SSNewUIModelEngine::instance().reading() ? "NewUIUploadModelReading" : "NewUIUploadModelAsking");
    }
    // Reload: the file read again as it is on disk now (re-exported), its settings kept; a model is worked out again.
    void reloadRow(Entry& e)
    {
        if (e.sent || busy())
            return;
        if (mS->mShown.get() == &e)
        {
            SSNewUIModelEngine::instance().release(mS.get());
            mS->mShown.reset();
        }
        if (mS->mModelAt.get() == &e)
        {
            SSNewUIModelEngine::instance().release(mS.get());
            mS->mModelAt.reset();
            mS->mModelSending = false;
        }
        e.modelAsking = e.modelAsked = false;
        e.modelQuote   = SSModelQuote();
        e.modelFacts   = SSModelFacts();
        e.modelProblem.clear();
        reread(e);
        mS->wakeModels();
        mStale = true;
    }
    void reread(Entry& e)
    {
        if (e.sent)
            return;
        const std::string name = e.scan->mName;
        auto scan    = std::make_shared<LLBulkUpload::FileScan>();
        scan->mFile  = e.scan->mFile;
        ++e.reads;
        scan->mFullSize      = e.scan->mFullSize; // (the row's own choices stay)
        scan->mLossless      = e.scan->mLossless;
        scan->mMusicNotecard = e.scan->mMusicNotecard;
        e.scan       = scan;
        e.read       = e.reading = false;
        e.alphaAsked = false;
        e.alpha      = -1;
        e.previewRaw = nullptr;
        e.checkedWith = 0;
        e.problems    = 0;
        e.firstProblem.clear();
        e.row.kind = e.row.detected = ssupload::Kind::Unsupported;
        e.row.error.clear();
        e.row.fee   = 0;
        e.row.parts = 1;
        const bool read = LLBulkUpload::classify(*scan, true);
        if (!name.empty())
            scan->mName = name;
        if (!read)
            readDone(e);
    }
    // Where the files go (null: each kind's folder) and the rows the next Upload sends, each scan's kind following its
    // row's: the first kBatchMost the footer counts (a sent row is not counted again); the rest wait for the next press.
    const LLUUID& into() const { return mInto; }
    std::vector<std::shared_ptr<LLBulkUpload::FileScan>> sending() const
    {
        std::vector<std::shared_ptr<LLBulkUpload::FileScan>> out;
        for (const EntryPtr& e : mEntries)
            if (out.size() < kBatchMost && e->read && ssupload::sends(e->row))
                out.push_back(e->scan);
        return out;
    }
    // "Open classic uploader": the focused row's own classic uploader, with that one file (ssupload::classicPath): a
    // picture's, a sound's, an animation's, the model uploader, a material's the classic bulk list with that file alone
    // (never the whole list: what is listed here would be uploaded twice); none for a script or a notecard (greyed: the
    // classic bulk list cannot upload text). The list stays.
    void openClassic()
    {
        const Entry* e = classicEntry();
        if (!e)
            return;
        const std::vector<std::string> files{ e->scan->mFile };
        switch (ssupload::classicPath(e->row.kind, e->ext))
        {
        case ssupload::Classic::Model:
        {
            // (not while a model is being sent through the hidden uploader: the classic one is that same uploader)
            if (SSNewUIModelEngine::instance().uploading())
                return;
            SSNewUIClassicWindow classic; // (the classic uploader, not the model window)
            LLFloaterModelPreview::showModelFile(e->scan->mFile);
            return;
        }
        case ssupload::Classic::Image:
        {
            SSNewUIClassicWindow classic; // (what opens now opens classic)
            upload_single_file(files, LLFilePicker::FFLOAD_IMAGE, mInto); // upload_image
            return;
        }
        case ssupload::Classic::Sound:
        {
            gClassicFiles.push_back(files.front()); // (the sound's uploader opens after its decode, outside the guard)
            SSNewUIClassicWindow classic;
            upload_single_file(files, LLFilePicker::FFLOAD_WAV, mInto); // upload_sound
            return;
        }
        case ssupload::Classic::Animation:
        {
            SSNewUIClassicWindow classic;
            upload_single_file(files, LLFilePicker::FFLOAD_ANIM, mInto); // upload_anim_bvh, upload_anim_anim
            return;
        }
        case ssupload::Classic::Bulk:
        {
            SSNewUIClassicWindow classic;
            upload_bulk(files, LLFilePicker::FFLOAD_ALL, true, mInto); // bulk_upload, with this file alone
            return;
        }
        case ssupload::Classic::None:
            return;
        }
    }
    // Greyed while no row is focused, or the focused one's file has no classic uploader.
    bool classicOff() const override
    {
        const Entry* e = classicEntry();
        return !e || ssupload::classicPath(e->row.kind, e->ext) == ssupload::Classic::None;
    }
    // Files from outside the viewer dragged over the window (`on`) or not: the empty window's drop area lights (board 30d).
    void dragOver(bool on) { put(mV.dropOn, on, "dropOn"); }

private:
    ssuploadv::View         mV;
    ssparts::Events         mEvents;
    // the list and where it goes: the session's (kept for the next window once a row was sent)
    std::shared_ptr<Session>  mS = adoptSession();
    SLSoundPreview                    mSnd;              // the selected sound, played just for you
    std::string                       mSndKey;
    bool                              mSndDecoding = false;
    S32                               mOrbitX = 0, mOrbitY = 0; // a drag on the model's picture, so far
    LLPointer<LLViewerTexture> mPrevTex;                 // the selected picture's preview
    std::string                       mPrevKey, mPrevSource;
    F64                               mPrevTouch = 0.0;
    std::optional<bool>       mMatsOpen;            // the model pane's Materials, folded or opened here (else by their count)
    std::vector<EntryPtr>&    mEntries    = mS->mEntries;
    LLUUID&                   mInto       = mS->mInto;
    LLUUID&                   mDropped    = mS->mDropped;
    LLUploadTracker::batch_t& mBatch      = mS->mBatch;
    std::string&              mNote       = mS->mNote;
    std::string&              mFolderNote = mS->mFolderNote;
    bool&                     mStale      = mS->mStale;
    F64                     mPolled = 0.0;
    int                     mAnchor = -1;
    S32                     mBalance = 0; // the balance last shown
    bool                    mClosed = false, mDetailBusy = false;
    const Entry*            mNameFor = nullptr; // the row the name field was last written for
    EntryPtr                mScrollTo;          // a row to bring into view once the list shows it (the first file added)
    F64                     mAgedAt = 0.0;      // when ageDone last ran
    F64                     mListLeftAt = -1e9; // the pointer last on the list (ageDone)
    std::shared_ptr<bool>   mAlive = std::make_shared<bool>(true);

    template <typename T> void put(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }
    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }
    void fillWords()
    {
        ssuploadv::Words& w = mV.w;
        w.addFiles      = word("NewUIUploadAddFiles");
        w.clear         = word("NewUIUploadClearButton");
        w.cancel        = word("NewUIUploadCancel");
        w.pickOne       = word("NewUIUploadPickOne");
        w.dropHere      = word("NewUIUploadDropHere");
        w.empty         = word("NewUIUploadEmpty");
        w.name          = word("NewUIUploadName");
        w.transparency  = word("NewUIUploadTransparency");
        w.size          = word("NewUIUploadSize");
        w.fullSize      = word("NewUIUploadFullSize");
        w.lossless      = word("NewUIUploadLossless");
        w.length        = word("NewUIUploadLength");
        w.parts         = word("NewUIUploadParts");
        w.music         = word("NewUIUploadMusic");
        w.openAnimation = word("NewUIUploadOpenAnimation");
        w.animationNote = word("NewUIUploadAnimationNote");
        w.problems      = word("NewUIUploadProblems");
        w.stillUploads  = word("NewUIUploadStillUploads");
        w.lines         = word("NewUIUploadLines");
        w.materials     = word("NewUIUploadMaterials");
        w.materialsNote = word("NewUIUploadMaterialsNote");
        w.materialKind  = word("NewUIUploadKidKind");
        w.modelMats     = word("NewUIUploadMaterials");
        w.modelMatsNote = word("NewUIUploadModelMatsNote");
        w.openModel       = word("NewUIUploadOpenModel");
        w.modelLandImpact = word("NewUIUploadModelLandImpact");
        w.modelFee        = word("NewUIUploadModelFee");
        w.modelDetail     = word("NewUIUploadModelDetail");
        w.collidesAs      = word("NewUIUploadModelCollidesAs");
        w.modelSize       = word("NewUIUploadModelSize");
        w.modelSettings   = word("NewUIUploadModelSettings");
        w.uploadAs      = word("NewUIUploadAs");
        w.into            = word("NewUIUploadInto");
        w.retry           = word("NewUIUploadRetry");
        w.remove          = word("NewUIUploadRemove");
        w.inWord          = word("NewUIUploadIn");
        w.showInInventory = word("NewUIUploadShowInInventory");
        w.copyKey         = word("NewUIUploadCopyKey");
        w.putOnSelected   = word("NewUIUploadPutOnSelected");
        w.reload          = word("NewUIUploadReload");
        w.matLeaveOut     = word("NewUIUploadMatLeaveOut");
        w.matPutBack      = word("NewUIUploadMatPutBack");
        w.previewHint     = word("NewUIUploadPreviewHint");
        w.frameAgain      = word("NewUIUploadFrameAgain");
        w.play            = word("NewUIUploadPlay");
        w.stop            = word("NewUIUploadStopSound");
        w.afterUpload     = word("NewUIUploadAfterUpload");
    }

    // ---- reading the files (the session's: its reads come back to it) ----
    void readDone(Entry& e) { mS->readDone(e); }
    void price(Entry& e) { mS->price(e); }
    void pumpScans() { mS->pumpScans(); }
    // What only the selected row needs, read for it alone on the upload pool: a picture's transparency.
    void readDetail(const EntryPtr& e)
    {
        if (mDetailBusy || !e->read)
            return;
        const std::string file = e->scan->mFile;
        if (e->row.kind == ssupload::Kind::Picture && !e->alphaAsked)
        {
            e->alphaAsked = true;
            mDetailBusy   = true;
            const U32 pct = SLUploadAlpha::maskMaxGradientPct(); // (a setting: read here, not on the pool)
            const std::string ext = e->ext;
            const std::shared_ptr<LLBulkUpload::FileScan> scan = e->scan;
            struct Out { int alpha = -2; LLPointer<LLImageRaw> pic; };
            auto out = std::make_shared<Out>();
            const bool posted = LLUploadQueue::instance().runOnWorker(
                [file, ext, pct, out]()
                {
                    try
                    {
                        LLPointer<LLImageFormatted> image = LLImageFormatted::createFromType((S8)LLImageBase::getCodecFromExtension(ext));
                        LLPointer<LLImageRaw>       raw   = new LLImageRaw;
                        if (image.notNull() && image->load(file) && image->decode(raw, 0.0f))
                        {
                            out->alpha = int(raw->classifyAlpha(pct));
                            // the preview: the picture itself, at most twice the box it shows in (its shape kept)
                            const S32   w = raw->getWidth(), h = raw->getHeight();
                            const float f = w > 0 && h > 0 ? std::min(1.f, std::min(2.f * kPreviewMaxW / w, 2.f * kPreviewMaxH / h)) : 0.f;
                            if (f > 0.f && (f >= 1.f || raw->scale(std::max(1, S32(w * f)), std::max(1, S32(h * f)))))
                                out->pic = raw;
                        }
                    }
                    catch (const std::bad_alloc&)
                    {
                        out->alpha = -2;
                        out->pic   = nullptr;
                    }
                },
                [this, alive = mAlive, e, scan, out]()
                {
                    if (!*alive)
                        return;
                    mDetailBusy = false;
                    if (e->scan == scan) // (not when the file was added again meanwhile: it is read again)
                    {
                        e->alpha      = out->alpha;
                        e->previewRaw = out->pic;
                    }
                    mStale = true;
                });
            if (!posted)
                mDetailBusy = false;
        }
    }

    // ---- selection ----
    // The row the classic row opens: the focused one, once read (a row still being read has no kind yet).
    const Entry* classicEntry() const
    {
        const int at = focused();
        const Entry* e = at >= 0 ? mEntries[size_t(at)].get() : nullptr;
        return e && e->read ? e : nullptr;
    }
    int focused() const
    {
        if (mAnchor >= 0 && size_t(mAnchor) < mEntries.size() && mEntries[size_t(mAnchor)]->sel)
            return mAnchor;
        for (size_t i = 0; i < mEntries.size(); ++i)
            if (mEntries[i]->sel)
                return int(i);
        return -1;
    }
    std::vector<size_t> selected() const
    {
        std::vector<size_t> out;
        for (size_t i = 0; i < mEntries.size(); ++i)
            if (mEntries[i]->sel)
                out.push_back(i);
        return out;
    }
    void selectOnly(size_t i)
    {
        commitName();
        for (size_t j = 0; j < mEntries.size(); ++j)
            mEntries[j]->sel = j == i;
        mAnchor = int(i);
        mStale  = true;
    }
    // A press on a row: only it, Ctrl adds or takes it away, Shift the rows from the last one pressed.
    void press(size_t i, bool ctrl, bool shift)
    {
        if (i >= mEntries.size())
            return;
        commitName();
        if (shift && mAnchor >= 0 && size_t(mAnchor) < mEntries.size())
        {
            const size_t a = std::min(size_t(mAnchor), i), b = std::max(size_t(mAnchor), i);
            for (size_t j = 0; j < mEntries.size(); ++j)
                mEntries[j]->sel = (ctrl && mEntries[j]->sel) || (j >= a && j <= b);
        }
        else if (ctrl)
        {
            mEntries[i]->sel = !mEntries[i]->sel;
            mAnchor          = int(i);
        }
        else
            selectOnly(i);
        mStale = true;
    }
    void removeSelected()
    {
        if (busy())
            return;
        std::vector<EntryPtr> which;
        for (size_t i : selected())
            which.push_back(mEntries[i]);
        removeEntries(which);
    }
    // The rows `which` (those still listed) leave the list; never while it uploads.
    void removeEntries(const std::vector<EntryPtr>& which)
    {
        if (busy() || which.empty())
            return;
        commitName();
        // a model row the engine is asking about: let go (the next one is asked)
        if (mS->mModelAt && !mS->mModelSending && std::find(which.begin(), which.end(), mS->mModelAt) != which.end())
        {
            SSNewUIModelEngine::instance().release(mS.get());
            mS->mModelAt.reset();
        }
        mEntries.erase(std::remove_if(mEntries.begin(), mEntries.end(), [&which](const EntryPtr& e)
                                      { return std::find(which.begin(), which.end(), e) != which.end(); }),
                       mEntries.end());
        mAnchor  = -1;
        mNameFor = nullptr;
        mStale   = true;
    }
    // A row's right-click menu (decision 26, as the other windows' rows): Remove, for every selected row (the row pressed
    // is selected first when it was not among them), greyed while the list uploads. At the pointer, else (Shift+F10) near
    // the list's top.
    void openRowMenu(const Rml::Event* event)
    {
        if (!doc)
            return;
        std::vector<EntryPtr> which; // (the files themselves: the menu stays open while keys change the list)
        for (size_t i : selected())
            which.push_back(mEntries[i]);
        if (which.empty())
            return;
        float x = 40.f, y = 20.f, w = 0.f, h = 0.f;
        if (event)
            pointerIn(*event, "ulist", x, y, w, h);
        if (Rml::Element* list = doc->GetElementById("ulist")) // (the list's place in the window)
        {
            const float r = ratio();
            x += (list->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
            y += (list->GetAbsoluteTop() - doc->GetAbsoluteTop()) / r;
        }
        std::vector<ssparts::MenuRow> rows(1);
        rows[0].label = word("NewUIUploadRemove");
        rows[0].keys  = "Del";
        rows[0].off   = busy();
        rows[0].run   = [this, alive = mAlive, which]()
        {
            if (*alive)
                removeEntries(which);
        };
        showMenu(std::move(rows), x, y, {}, 160.f, event == nullptr);
    }
    void clearList()
    {
        if (busy())
            return;
        mEntries.clear(); // (reads on the pool come back to entries no longer listed: they only count themselves out)
        mAnchor = -1;
        mBatch  = 0;
        mFolderNote.clear();
        mNote.clear();
        mNameFor = nullptr;
        mStale   = true;
    }

    // ---- kinds ----
    std::vector<ssupload::Row> rows() const
    {
        std::vector<ssupload::Row> out;
        out.reserve(mEntries.size());
        for (const EntryPtr& e : mEntries)
            out.push_back(e->row);
        return out;
    }
    // The kind `k` for the rows `which` (several selected: each row whose menu offers it, ssupload::setKind).
    void setKinds(const std::vector<size_t>& which, ssupload::Kind k)
    {
        if (busy())
            return;
        std::vector<ssupload::Row> all = rows();
        ssupload::setKind(all, which, k);
        for (size_t i : which)
        {
            if (i >= mEntries.size())
                continue;
            Entry& e = *mEntries[i];
            if (!e.read || e.sent || e.row.kind == all[i].kind)
                continue;
            e.row.kind = all[i].kind;
            followKind(e);
            price(e);
            if (isModel(e.row.kind))
                mS->wakeModels(); // (now a model: its fee is asked)
        }
        mStale = true;
    }
    // A row's kind menu: what the file can be (ssupload::choices of what it was read as); with the row among several
    // selected, the choice is theirs.
    void openKindMenu(size_t i, Rml::Element* at)
    {
        if (busy() || i >= mEntries.size() || !mEntries[i]->read || mEntries[i]->sent || !doc || !at)
            return;
        if (!mEntries[i]->sel)
            selectOnly(i);
        // (the files themselves, not their places: the menu stays open while Delete or Clear changes the list)
        std::vector<EntryPtr> which;
        for (size_t j : selected())
            which.push_back(mEntries[j]);
        std::vector<ssparts::MenuRow> view;
        for (ssupload::Kind k : ssupload::choices(mEntries[i]->row.detected))
        {
            ssparts::MenuRow r;
            r.label = word(kindWord(k));
            r.check = true;
            r.on    = mEntries[i]->row.kind == k;
            r.run   = [this, alive = mAlive, which, k]()
            {
                if (!*alive)
                    return;
                std::vector<size_t> places; // where those still listed are now
                for (const EntryPtr& e : which)
                {
                    const auto it = std::find(mEntries.begin(), mEntries.end(), e);
                    if (it != mEntries.end())
                        places.push_back(size_t(it - mEntries.begin()));
                }
                setKinds(places, k);
            };
            view.push_back(std::move(r));
        }
        const float r = ratio();
        const float x = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float y = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        showMenu(std::move(view), x, y, {}, 200.f);
    }
    // Several rows: As read, or a kind any of them can be (each row that offers it takes it).
    std::vector<ssupload::Kind> manyKinds(const std::vector<size_t>& which) const
    {
        std::vector<ssupload::Kind> out;
        for (size_t i : which)
            if (mEntries[i]->read)
                for (ssupload::Kind k : ssupload::choices(mEntries[i]->row.detected))
                    if (std::find(out.begin(), out.end(), k) == out.end())
                        out.push_back(k);
        std::sort(out.begin(), out.end());
        return out;
    }
    void pickManyKind(int index)
    {
        if (busy())
            return;
        const std::vector<size_t> which = selected();
        if (index == 0) // As read
        {
            for (size_t i : which)
            {
                Entry& e = *mEntries[i];
                if (e.read && !e.sent && e.row.kind != e.row.detected)
                {
                    e.row.kind = e.row.detected;
                    followKind(e);
                    price(e);
                }
            }
            mStale = true;
            return;
        }
        const std::vector<ssupload::Kind> kinds = manyKinds(which);
        if (index > 0 && size_t(index) <= kinds.size())
            setKinds(which, kinds[size_t(index) - 1]);
    }

    // ---- the settings ----
    Entry* single()
    {
        const std::vector<size_t> which = selected();
        return which.size() == 1 ? mEntries[which[0]].get() : nullptr;
    }
    // The name it uploads under (FileScan::mName), cleaned and clipped as a file's (LLBulkUpload::itemName); an empty one
    // keeps the old.
    void commitName()
    {
        if (busy() || !mNameFor || !doc)
            return;
        Entry* e = nullptr;
        for (const EntryPtr& x : mEntries)
            if (x.get() == mNameFor)
                e = x.get();
        if (!e || e->sent)
            return;
        const std::string name = LLBulkUpload::itemName(mV.fName);
        if (!name.empty())
            e->scan->mName = name;
        put(mV.fName, e->scan->mName, "fName");
    }
    void toggleFull(bool full)
    {
        Entry* e = busy() ? nullptr : single();
        if (!e || e->sent || e->row.kind != ssupload::Kind::Picture)
            return;
        e->scan->mFullSize = full;
        price(*e);
        e->scan->mLossless = e->scan->mLossless && ssupload::losslessAllowed(e->row.width, e->row.height);
        mStale = true;
    }
    // A material's tick under its row: left out of (or back in) the upload, its fee and its item count with it. A material
    // file keeps one at least; nothing changes once the row was sent.
    void toggleMaterial(int row, int kid)
    {
        if (busy() || row < 0 || size_t(row) >= mEntries.size())
            return;
        Entry& e = *mEntries[size_t(row)];
        if (e.sent || kid < 0 || size_t(kid) >= e.allMats.size())
            return;
        const S32 index = e.allMats[size_t(kid)].mIndex;
        if (!e.skipMats.erase(index))
        {
            if (e.row.kind == ssupload::Kind::Material && e.scan->mMaterials.size() <= 1)
                return;
            e.skipMats.insert(index);
        }
        keepMaterials(e);
        price(e);
        mStale = true;
    }
    void toggleLossless()
    {
        Entry* e = busy() ? nullptr : single();
        if (!e || e->sent || e->row.kind != ssupload::Kind::Picture || !ssupload::losslessAllowed(e->row.width, e->row.height))
            return;
        e->scan->mLossless = !e->scan->mLossless;
        mStale = true;
    }
    // The music notecard: a sound in parts, or several sounds selected.
    void toggleMusic()
    {
        if (busy())
            return;
        std::vector<Entry*> sounds;
        for (size_t i : selected())
            if (mEntries[i]->read && !mEntries[i]->sent && mEntries[i]->row.kind == ssupload::Kind::Sound)
                sounds.push_back(mEntries[i].get());
        const bool on = !std::all_of(sounds.begin(), sounds.end(), [](const Entry* e) { return e->scan->mMusicNotecard; });
        for (Entry* e : sounds)
            e->scan->mMusicNotecard = on;
        mStale = true;
    }

    // ---- the view ----
    ssuploadv::RowV rowView(const Entry& e) const
    {
        const ssupload::Row& r = e.row;
        ssuploadv::RowV v;
        v.name = r.name;
        v.sel  = e.sel;
        v.dim  = !e.read;
        // (still being read: what its extension says, not Unknown)
        const ssupload::Kind shown = ssupload::shownKind(e.read, r.kind, e.ext);
        v.kind = word(kindWord(shown));
        v.icon = kindIcon(e.read && r.kind == ssupload::Kind::Error ? ssupload::Kind::Error : shown);
        v.menu = e.read && ssupload::choices(r.detected).size() > 1;
        // its reload button (board 30f): on the pointer's row; turning while the file, or the model, is read
        v.reload = !e.sent;
        v.spin   = !e.sent && (e.reading || (isModel(r.kind) && e.modelAsking)); // (its files, then its fee)
        v.wait   = !e.sent && !v.spin && e.read && isModel(r.kind) && !e.modelAsked && e.modelProblem.empty();
        if (e.sent)
        {
            progressOf(e, v);
            return v;
        }
        if (!e.read)
        {
            v.fact = word("NewUIUploadReading");
            return v;
        }
        switch (r.kind)
        {
        case ssupload::Kind::Error: v.fact = r.error; v.bad = true; break;
        case ssupload::Kind::Unsupported: v.fact = word("NewUIUploadCannotUpload"); v.bad = true; break;
        case ssupload::Kind::Picture: v.fact = ssupload::sizeText(r.width, r.height); break;
        case ssupload::Kind::Sound:
            if (r.parts > 1)
            {
                LLStringUtil::format_map_t args;
                args["[LENGTH]"] = ssupload::lengthText(r.seconds);
                args["[COUNT]"]  = std::to_string(r.parts);
                v.fact = word("NewUIUploadPartsFact", args);
            }
            else
                v.fact = ssupload::lengthText(r.seconds);
            break;
        case ssupload::Kind::Animation: v.fact = r.seconds > 0.0 ? ssupload::animationText(r.seconds) : std::string(); break;
        case ssupload::Kind::Script:
            v.fact = e.checkedWith && e.problems ? counted("NewUIUploadProblemsOne", "NewUIUploadProblemsCount", e.problems)
                                                 : word(e.ext == "lsl" ? "NewUIUploadLsl" : "NewUIUploadReadsLsl");
            break;
        case ssupload::Kind::Notecard: v.fact = word("NewUIUploadReadsText"); break;
        case ssupload::Kind::Material: v.fact = counted("NewUIUploadMaterialsOne", "NewUIUploadMaterialsCount", r.parts); break;
        case ssupload::Kind::ModelAndMaterials:
        case ssupload::Kind::Model:
            // its land impact once worked out with its settings, or what stops it (board 31d)
            if (!e.modelProblem.empty())
            {
                v.fact = e.modelProblem;
                v.bad  = true;
            }
            else if (!e.modelAsked)
                v.fact = modelWait(e);
            else
            {
                LLStringUtil::format_map_t args;
                args["[COUNT]"] = std::to_string(std::max(0, r.landImpact));
                v.fact = word("NewUIUploadLandImpact", args);
                if (r.materialItems > 0)
                {
                    // "Model, 2 materials": the model's land impact, then what comes with it
                    LLStringUtil::format_map_t with;
                    with["[LAND]"]  = v.fact;
                    with["[COUNT]"] = std::to_string(r.materialItems);
                    v.fact = word(r.materialItems == 1 ? "NewUIUploadModelWithOne" : "NewUIUploadModelWithMany", with);
                }
            }
            break;
        }
        v.fee = ssupload::sends(r) ? fee(r.fee + r.materialFee) : std::string();
        kidsOf(e, v);
        return v;
    }
    // Whether a row lists its materials under it, each with a tick: a .glb sent with its materials, or a material
    // file with more than one.
    static bool listsMaterials(const Entry& e)
    {
        if (e.row.kind == ssupload::Kind::ModelAndMaterials)
            return e.row.modelReady && !e.allMats.empty() && (!e.modelSet || e.model.materials);
        return e.row.kind == ssupload::Kind::Material && e.allMats.size() > 1;
    }
    // A file's materials under its row: "Wood  Material  2 textures  L$20", "Cushion  Material  Wood's textures  free";
    // an unticked one stays listed, dimmed, without textures or a fee (it is not sent).
    void kidsOf(const Entry& e, ssuploadv::RowV& v) const
    {
        if (!listsMaterials(e))
            return;
        const ssmat::FeePlan plan = ssmat::planFees(e.row.kind == ssupload::Kind::Material ? 0 : e.row.fee, materialIns(e));
        const std::vector<ssmat::MatIn> ins = materialIns(e);
        const bool lastOne = e.row.kind == ssupload::Kind::Material && ins.size() == 1; // (a material file sends one at least)
        size_t m = 0;
        for (const LLBulkUpload::MaterialScan& all : e.allMats)
        {
            if (e.skipMats.count(all.mIndex))
            {
                ssuploadv::MatV off;
                off.name  = all.mName;
                off.on    = false;
                off.fixed = e.sent;
                v.kids.push_back(off);
                continue;
            }
            if (m >= ins.size())
                break;
            // its textures, counted whole; those another material already brings are "shared" (sent and paid
            // once), and which material on hover (owner, 2026-12-08: "Pot Forest Glaze's textures" read as a puzzle)
            int own = 0;
            for (const ssmat::TexUse& u : plan.textures)
                own += u.payer == int(m);
            const int lent = int(plan.borrowed[m].size());
            std::string tex = own + lent ? counted("NewUIUploadTexturesOne", "NewUIUploadTextures", own + lent)
                                         : word("NewUIUploadTexturesNone");
            std::string shared;
            if (lent > 0)
            {
                LLStringUtil::format_map_t a;
                a["[TEXTURES]"] = tex;
                a["[COUNT]"]    = std::to_string(lent);
                tex             = word(own ? "NewUIUploadTexturesSomeShared" : "NewUIUploadTexturesShared", a);
                a["[MATERIAL]"] = ins[size_t(plan.textures[size_t(plan.borrowed[m].front())].payer)].name;
                shared          = word("NewUIUploadTexturesSharedTip", a);
            }
            const int mf = plan.materialFee[m];
            ssuploadv::MatV kid{ ins[m].name, tex, mf > 0 ? fee(mf) : word("NewUIModelMatFree"), shared };
            kid.fixed = e.sent || lastOne;
            v.kids.push_back(kid);
            ++m;
        }
    }
    // A sent row's state (board 30e): waiting, being prepared, its share in flight, done with where it went, failed with
    // why (and that it was not charged) and Retry, or stopped.
    void progressOf(const Entry& e, ssuploadv::RowV& v) const
    {
        const ssupload::Progress& p = e.up;
        v.up = true;
        LLStringUtil::format_map_t args;
        args["[DONE]"]  = std::to_string(p.done);
        args["[COUNT]"] = std::to_string(p.items);
        if (!p.ended())
        {
            if (p.items > 1 && (p.sent > 0 || p.finished() > 0))
            {
                v.prog = true;
                v.pct  = std::clamp(100 * p.finished() / std::max(1, p.items), 0, 100);
                v.st   = word(e.row.kind == ssupload::Kind::Material ? "NewUIUploadMaterialsOf" : "NewUIUploadPartsOf", args);
            }
            else if (p.retrying > 0 ? p.retrySent > 0 : p.sent > 0)
                v.st = word("NewUIUploadSending");
            else
            {
                const LLUploadTracker::Batch* b = batchNow();
                const bool preparing = b && p.retrying == 0 && b->mPhase == LLUploadTracker::PHASE_PREPARING &&
                                       b->mCurrent == e.scan->mName;
                v.st = word(preparing ? "NewUIUploadPreparing" : "NewUIUploadWaiting");
            }
            return;
        }
        if (p.failed > 0)
        {
            v.stc   = "bad";
            v.st    = failText(e);
            v.retry = retryable(e);
            return;
        }
        if (p.stopped >= p.items)
        {
            v.st = word("NewUIUploadStopped");
            return;
        }
        if (p.stopped > 0)
            v.st = word("NewUIUploadStoppedAfter", args);
        else
            v.stc = "ok";
        v.link = whereText(e);
    }
    std::string failText(const Entry& e) const
    {
        const std::string why = e.reason.empty() ? word("NewUIUploadFailed") : sentence(e.reason);
        if (e.reasonUnknown)
            return why; // (failed after it was sent: it may have been charged)
        LLStringUtil::format_map_t args;
        args["[REASON]"] = why;
        return word("NewUIUploadNotCharged", args);
    }
    // A file that cannot upload, under the list: what is wrong and what to do (the first one).
    std::string listNote() const
    {
        if (!mNote.empty())
            return mNote;
        if (!mFolderNote.empty())
            return mFolderNote;
        for (const EntryPtr& e : mEntries)
            if (e->read && unreadable(e->row.kind))
                return noteOf(*e);
        return std::string();
    }
    std::string noteOf(const Entry& e) const
    {
        LLStringUtil::format_map_t args;
        args["[NAME]"]   = e.row.name;
        args["[REASON]"] = e.row.error;
        return word(e.row.kind == ssupload::Kind::Error ? "NewUIUploadErrorNote" : "NewUIUploadUnsupportedNote", args);
    }
    // The script window's check of a script row (built again when the region's names come).
    void check(Entry& e)
    {
        const uint64_t with = sswords::version() + 1;
        if (e.checkedWith == with)
            return;
        const sslsl::Model model = sslsl::Model::build(e.scan->mLines, sslsl::lslBuiltins());
        e.checkedWith = with;
        e.problems    = int(model.problems().size());
        e.firstProblem.clear();
        if (!model.problems().empty())
        {
            const sslsl::Problem& p = model.problems().front();
            LLStringUtil::format_map_t args;
            args["[LINE]"]    = std::to_string(p.at.a.line + 1);
            args["[PROBLEM]"] = sslsl::lslProblemWords(p);
            e.firstProblem = word("NewUIUploadProblemLine", args);
        }
    }
    void fillPane(ssuploadv::View& n)
    {
        const std::vector<size_t> which = selected();
        const bool frozen = busy() || std::any_of(which.begin(), which.end(), [this](size_t i) { return mEntries[i]->sent; });
        if (which.size() > 1 && frozen) // (several rows, some sent or the list uploading: nothing to set together)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(which.size());
            n.pane     = "many";
            n.manyHead = word("NewUIUploadSelected", args);
            return;
        }
        if (which.size() == 1 && mEntries[which[0]]->sent)
        {
            sentPane(*mEntries[which[0]], n);
            return;
        }
        if (which.size() == 1 && busy())
        {
            n.paneTitle = mEntries[which[0]]->row.name;
            n.pane      = "wait";
            return;
        }
        if (which.size() > 1)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(which.size());
            n.pane     = "many";
            n.manyHead = word("NewUIUploadSelected", args);
            const std::vector<ssupload::Kind> kinds = manyKinds(which);
            bool asRead = true;
            for (size_t i : which)
                asRead &= mEntries[i]->row.kind == mEntries[i]->row.detected;
            n.kinds.push_back({ word("NewUIUploadAsRead"), asRead });
            for (ssupload::Kind k : kinds)
            {
                bool all = !asRead;
                for (size_t i : which)
                {
                    const std::vector<ssupload::Kind> c = ssupload::choices(mEntries[i]->row.detected);
                    if (mEntries[i]->read && std::find(c.begin(), c.end(), k) != c.end())
                        all &= mEntries[i]->row.kind == k;
                }
                n.kinds.push_back({ word(kindWord(k)), all });
            }
            if (kinds.size() < 2)
                n.kinds.clear();
            const bool sounds = std::all_of(which.begin(), which.end(), [this](size_t i)
                                            { return mEntries[i]->read && mEntries[i]->row.kind == ssupload::Kind::Sound; });
            n.musicOn   = sounds;
            n.music     = sounds && std::all_of(which.begin(), which.end(), [this](size_t i) { return mEntries[i]->scan->mMusicNotecard; });
            n.musicNote = word("NewUIUploadMusicNoteMany");
            return;
        }
        if (which.empty())
            return;
        const EntryPtr& p = mEntries[which[0]];
        Entry& e = *p;
        const ssupload::Row& r = e.row;
        n.paneTitle = r.name;
        if (!e.read)
            return; // (its row's button turns while it is read: board 30f)
        // (a material file's materials each keep their own name, decision 27: no Name for the file)
        n.nameOn = !unreadable(r.kind) && !isModel(r.kind) && r.kind != ssupload::Kind::Material;
        switch (r.kind)
        {
        case ssupload::Kind::Error:
        case ssupload::Kind::Unsupported:
            n.pane     = "error";
            n.paneNote = noteOf(e);
            break;
        case ssupload::Kind::Picture:
        {
            n.pane = "picture";
            readDetail(p);
            static const char* const alphaWord[] = { "NewUIUploadAlphaOpaque", "NewUIUploadAlphaOpaque", "NewUIUploadAlphaOpaque",
                                                     "NewUIUploadAlphaNearlyOpaque", "NewUIUploadAlphaMask", "NewUIUploadAlphaBlend" };
            static const char* const alphaNote[] = { "", "NewUIUploadDetectedNone", "NewUIUploadDetectedEmpty",
                                                     "NewUIUploadDetectedNear", "NewUIUploadDetectedMask", "NewUIUploadDetectedBlend" };
            if (e.alpha == -1)
                n.alpha = word("NewUIUploadReading");
            else if (e.alpha < 1 || e.alpha > 5)
                n.alpha = word("NewUIUploadAlphaUnread");
            else
            {
                n.alpha     = word(alphaWord[e.alpha]);
                n.alphaNote = word(alphaNote[e.alpha]);
            }
            S32 lw = 0, lh = 0, fw = 0, fh = 0;
            uploadSize(*e.scan, false, lw, lh);
            uploadSize(*e.scan, true, fw, fh);
            n.sizeLimit  = ssupload::sizeText(lw, lh);
            n.sizeFull   = ssupload::sizeText(fw, fh);
            n.sizeChoice = fw * fh > lw * lh;
            n.full       = e.scan->mFullSize;
            LLStringUtil::format_map_t args;
            args["[SIZE]"] = ssupload::sizeText(e.scan->mWidth, e.scan->mHeight);
            n.fullNote     = word("NewUIUploadFullSizeNote", args);
            n.losslessOn   = ssupload::losslessAllowed(r.width, r.height);
            n.lossless     = n.losslessOn && e.scan->mLossless;
            n.losslessNote = word("NewUIUploadLosslessAbsent");
            break;
        }
        case ssupload::Kind::Sound:
        {
            n.pane   = "sound";
            n.length = ssupload::lengthText(r.seconds);
            if (r.parts > 1)
            {
                LLStringUtil::format_map_t args;
                args["[COUNT]"]   = std::to_string(r.parts);
                args["[SECONDS]"] = llformat("%.1f", LLSoundSplitUpload::getSegmentSeconds());
                n.partsText = word("NewUIUploadPartsText", args);
                LLStringUtil::format_map_t each;
                each["[FEE]"] = ssupload::thousands(r.fee / r.parts);
                n.partsNote = word("NewUIUploadPartsNote", each);
            }
            else
                n.partsText = word("NewUIUploadOnePart");
            n.musicOn   = r.parts > 1;
            n.music     = n.musicOn && e.scan->mMusicNotecard;
            n.musicNote = word("NewUIUploadMusicNote");
            break;
        }
        case ssupload::Kind::Animation:
            n.pane     = "animation";
            n.animOpen = e.ext == "bvh";
            n.length   = n.animOpen && r.seconds > 0.0 ? ssupload::animationText(r.seconds) : std::string(); // (read with the file)
            break;
        case ssupload::Kind::Script:
            n.pane = "script";
            check(e);
            n.problemCount = e.problems ? counted("NewUIUploadProblemsOne", "NewUIUploadProblemsCount", e.problems) : std::string();
            n.problem      = e.problems ? e.firstProblem : word("NewUIUploadNoProblems");
            n.problemBad   = e.problems > 0;
            break;
        case ssupload::Kind::Notecard:
            n.pane  = "notecard";
            n.lines = ssupload::thousands((long long)e.scan->mLines.size());
            break;
        case ssupload::Kind::Material:
            n.pane = "material";
            for (const LLBulkUpload::MaterialScan& m : e.scan->mMaterials)
            {
                int textures = 0;
                for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS; ++k)
                    textures += m.mW[k] > 0 && m.mH[k] > 0;
                n.mats.push_back({ m.mName, textures ? counted("NewUIUploadTexturesOne", "NewUIUploadTextures", textures)
                                                     : word("NewUIUploadTexturesNone"),
                                   fee(LLBulkUpload::materialCost(m)) });
            }
            break;
        case ssupload::Kind::Model:
        case ssupload::Kind::ModelAndMaterials:
        {
            // the summary (board 31d): land impact and fee, Detail, Collides as, Size, whose settings it has
            n.pane     = "model";
            const bool ready = r.modelReady;
            n.modelLi  = ready ? std::to_string(r.landImpact) : std::string("\xE2\x80\x93");
            n.modelFee = ready ? fee(r.fee) : (e.modelAsked ? std::string("\xE2\x80\x93") : word("NewUIUploadModelAsking"));
            n.modelDetail  = ssNewUIModelDetailSum(e.modelFacts, e.model);
            n.modelPhysics = ssNewUIModelPhysicsSum(e.modelFacts, e.model);
            n.modelDetailFull  = n.modelDetail; // (cut short in the row, whole on hover)
            n.modelPhysicsFull = n.modelPhysics;
            n.modelSize    = ssNewUIModelSizeText(e.modelFacts);
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(e.modelGave);
            args["[MODEL]"] = e.modelFrom;
            n.modelSettings = e.modelGave > 0 ? word(e.modelGave == 1 ? "NewUIUploadModelSettingsUsedOne" : "NewUIUploadModelSettingsUsed", args)
                            : !e.modelFrom.empty() ? word("NewUIUploadModelSettingsFrom", args)
                                                   : word("NewUIUploadModelSettingsOwn");
            n.modelProblem = e.modelProblem;
            if (ready && withMaterials(e))
            {
                ssuploadv::RowV k;
                kidsOf(e, k);
                n.mats = k.kids; // (read only: the materials' own settings are made after upload)
                // folded once there are more than eight, unless folded or opened here (board 30f)
                n.matsOpen = mMatsOpen.value_or(n.mats.size() <= 8);
            }
            break;
        }
        }
    }
    // A sent row selected (board 30e): how it went, its name, where it is, Show in Inventory and Copy its key.
    void sentPane(const Entry& e, ssuploadv::View& n) const
    {
        n.pane      = "sent";
        n.paneTitle = e.row.name;
        n.sentName  = e.scan->mName;
        ssuploadv::RowV v;
        progressOf(e, v);
        n.sentState = v.stc;
        if (v.stc == "ok")
        {
            LLStringUtil::format_map_t args;
            args["[FEE]"] = fee(e.up.spent); // (what its items were told to have cost)
            n.sentHead    = word("NewUIUploadUploaded", args);
        }
        else
            n.sentHead = v.st;
        n.sentRetry = v.retry;
        if (e.up.done > 0)
        {
            n.sentIn   = whereText(e);
            n.sentShow = whereOf(e).notNull();
            n.sentKey  = e.item.notNull();
        }
        // a model that went up with its materials: they can be put on the rezzed copy again, from here (the session's)
        n.sentPutOn = e.bundleOut.modelItem.notNull() && SSUploadMaterialRecord::instance().canPutOn(e.bundleOut.modelItem.asString());
    }
    // The footer while the list uploads: the progress and Stop (armed: what a second press does; stopping: greyed),
    // when the batch is still the tracker's.
    // The sent rows as the sums count them: their progress, their fees, what their retries cost.
    std::vector<ssupload::SentRow> sentRows() const
    {
        std::vector<ssupload::SentRow> out;
        for (const EntryPtr& e : mEntries)
            if (e->sent)
            {
                ssupload::SentRow r;
                r.up  = e->up;
                r.fee = e->fee;
                for (const Entry::Retry& again : e->retries)
                    r.retryCosts.push_back(again.cost);
                out.push_back(std::move(r));
            }
        return out;
    }
    void busyFooter(ssuploadv::View& n) const
    {
        const ssupload::Sums s = ssupload::sums(sentRows());
        LLStringUtil::format_map_t args;
        args["[DONE]"]  = ssupload::thousands(s.done);
        args["[TOTAL]"] = ssupload::thousands(s.items);
        args["[SPENT]"] = ssupload::thousands(s.spent);
        args["[COST]"]  = ssupload::thousands(s.quoted);
        n.count       = word(s.quoted > 0 ? "NewUIUploadProgress" : "NewUIUploadProgressFree", args);
        n.busy        = true;
        const LLUploadTracker::Batch* b = batchNow();
        if (!b || b->mFinishedAt > 0.0)
            return; // (a retry, on a bar of its own: nothing to stop here)
        n.stopShown = true;
        n.stopOn    = !b->mCancelRequested;
        if (b->mCancelRequested)
        {
            n.stop  = word("NewUIUploadStopping");
            n.count = word("NewUIUploadStoppingNote");
        }
        else if (LLUploadTracker::instance().cancelArmed(*b))
        {
            LLStringUtil::format_map_t armed;
            armed["[COUNT]"] = std::to_string(std::max(b->mTotal - b->finished() - b->mInFlight, 0));
            n.stop  = word("NewUIUploadStopAgain");
            n.count = word("NewUIUploadStopArmed", armed);
        }
        else
            n.stop = word("NewUIUploadStop");
    }
    // When it has ended: what was uploaded and what it cost, what failed (ssupload::endText); Retry for the failures.
    // (each item's L$ as the engine told it, never a share of the row's fee: ssupload::sums)
    void endFooter(ssuploadv::View& n) const
    {
        const ssupload::Sums s = ssupload::sums(sentRows());
        n.count = ssupload::endText(s.done, s.spent, s.failed, s.unknown);
        if (s.again > 0)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(s.again);
            args["[TOTAL]"] = ssupload::thousands(s.againCost);
            n.retryAll      = word(s.againCost > 0 ? "NewUIUploadRetryAll" : "NewUIUploadRetryAllFree", args);
        }
    }
    void refresh()
    {
        settle();
        ssuploadv::View n;
        fillPane(n); // (first: a script's check made for it shows on its row too)
        std::vector<bool> notUp;
        const F64         now = LLTimer::getTotalSeconds();
        for (const EntryPtr& e : mEntries)
        {
            n.rows.push_back(rowView(*e));
            n.rows.back().fade = e->doneAt > 0.0 && ssupload::donePhase(now - e->doneAt) != ssupload::DonePhase::Showing;
            notUp.push_back(ssupload::notUploaded(e->sent, e->up));
        }
        if (const size_t head = ssupload::notUploadedHead(notUp); head < n.rows.size())
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(std::count(notUp.begin(), notUp.end(), true));
            n.rows[head].head = word("NewUIUploadNotUploaded", args);
        }
        n.listNote = listNote();
        // the footer: the items the next Upload makes, the total, the balance; Upload with the amount on it
        const std::vector<ssupload::Row> all = rows();
        const ssupload::Footer f = ssupload::footer(all);
        const S32 balance = gStatusBar ? gStatusBar->getBalance() : 0;
        const bool reading = std::any_of(mEntries.begin(), mEntries.end(), [](const EntryPtr& e) { return !e->read; });
        if (f.items > 0)
        {
            LLStringUtil::format_map_t args;
            args["[ITEMS]"]   = ssupload::thousands(f.items);
            args["[TOTAL]"]   = ssupload::thousands(f.total);
            args["[BALANCE]"] = ssupload::thousands(balance);
            n.count = word(f.items == 1 ? "NewUIUploadCountOne" : "NewUIUploadCount", args);
        }
        n.upload   = ssupload::uploadLabel(f, balance);
        n.uploadOn = f.items > 0 && f.total <= balance && !reading && !busy(); // (always shown, greyed with nothing to send)
        if (mEntries.empty()) // (board 30d: nothing listed yet)
        {
            n.count  = word("NewUIUploadNothingYet");
            n.upload = word("NewUIUploadButton");
        }
        const bool uploading = busy();
        if (uploading)
            busyFooter(n);
        else if (anySent())
            endFooter(n);
        n.intoOn   = !uploading;
        n.intoName = intoFolder().isNull() ? word("NewUIUploadEachKind") : folderName(intoFolder());

        put(mV.rows, n.rows, "rows");
        put(mV.listNote, n.listNote, "listNote");
        put(mV.pane, n.pane, "pane");
        put(mV.paneTitle, n.paneTitle, "paneTitle");
        put(mV.paneNote, n.paneNote, "paneNote");
        put(mV.nameOn, n.nameOn, "nameOn");
        put(mV.alpha, n.alpha, "alpha");
        put(mV.alphaNote, n.alphaNote, "alphaNote");
        put(mV.sizeLimit, n.sizeLimit, "sizeLimit");
        put(mV.sizeFull, n.sizeFull, "sizeFull");
        put(mV.fullNote, n.fullNote, "fullNote");
        put(mV.losslessNote, n.losslessNote, "losslessNote");
        put(mV.sizeChoice, n.sizeChoice, "sizeChoice");
        put(mV.full, n.full, "full");
        put(mV.losslessOn, n.losslessOn, "losslessOn");
        put(mV.lossless, n.lossless, "lossless");
        put(mV.length, n.length, "length");
        put(mV.partsText, n.partsText, "partsText");
        put(mV.partsNote, n.partsNote, "partsNote");
        put(mV.musicNote, n.musicNote, "musicNote");
        put(mV.musicOn, n.musicOn, "musicOn");
        put(mV.music, n.music, "music");
        put(mV.animOpen, n.animOpen, "animOpen");
        put(mV.problemCount, n.problemCount, "problemCount");
        put(mV.problem, n.problem, "problem");
        put(mV.problemBad, n.problemBad, "problemBad");
        put(mV.lines, n.lines, "lines");
        put(mV.mats, n.mats, "mats");
        put(mV.modelLi, n.modelLi, "modelLi");
        put(mV.modelFee, n.modelFee, "modelFee");
        put(mV.modelDetail, n.modelDetail, "modelDetail");
        put(mV.modelPhysics, n.modelPhysics, "modelPhysics");
        put(mV.modelSize, n.modelSize, "modelSize");
        put(mV.modelSettings, n.modelSettings, "modelSettings");
        put(mV.modelProblem, n.modelProblem, "modelProblem");
        put(mV.manyHead, n.manyHead, "manyHead");
        put(mV.kinds, n.kinds, "kinds");
        put(mV.count, n.count, "count");
        put(mV.upload, n.upload, "upload");
        put(mV.uploadOn, n.uploadOn, "uploadOn");
        put(mV.sentHead, n.sentHead, "sentHead");
        put(mV.sentState, n.sentState, "sentState");
        put(mV.sentName, n.sentName, "sentName");
        put(mV.sentIn, n.sentIn, "sentIn");
        put(mV.sentShow, n.sentShow, "sentShow");
        put(mV.sentKey, n.sentKey, "sentKey");
        put(mV.sentRetry, n.sentRetry, "sentRetry");
        put(mV.intoName, n.intoName, "intoName");
        put(mV.intoOn, n.intoOn, "intoOn");
        put(mV.stop, n.stop, "stop");
        put(mV.retryAll, n.retryAll, "retryAll");
        put(mV.busy, n.busy, "busy");
        put(mV.stopShown, n.stopShown, "stopShown");
        put(mV.stopOn, n.stopOn, "stopOn");
        // the name field: written when another row is selected, never while it is typed in
        Entry* one = single();
        const Entry* nameFor = one && n.nameOn ? one : nullptr;
        if (nameFor != mNameFor)
        {
            mNameFor = nameFor;
            put(mV.fName, nameFor ? nameFor->scan->mName : std::string(), "fName");
        }
        // (the header is the icon and the title: the list shows the files, the footer the progress)
    }

    // ---- adding files ----
    void addFilesPicked()
    {
        if (busy())
            return;
        LLFilePickerReplyThread::startPicker(
            [this, alive = mAlive](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                if (*alive)
                    addFiles(files);
            },
            LLFilePicker::FFLOAD_ALL, true);
    }
    // A folder: its files of the kinds the window knows, not its folders.
    void addFolderPicked()
    {
        if (busy())
            return;
        (new LLDirPickerThread(
             [this, alive = mAlive](const std::vector<std::string>& dirs, std::string)
             {
                 if (!*alive || dirs.empty() || dirs[0].empty())
                     return;
                 std::vector<std::string> files;
                 for (const std::string& name : gDirUtilp->getFilesInDir(dirs[0]))
                     if (ssupload::kindFromExtension(extensionOf(name)) != ssupload::Kind::Unsupported)
                         files.push_back(gDirUtilp->add(dirs[0], name));
                 std::sort(files.begin(), files.end());
                 addFiles(files);
                 if (files.empty())
                 {
                     LLStringUtil::format_map_t args;
                     args["[FOLDER]"] = gDirUtilp->getBaseFileName(dirs[0], false);
                     mFolderNote      = word("NewUIUploadFolderEmpty", args);
                     mStale           = true;
                 }
             },
             std::string()))
            ->getFile();
    }
    // ---- where they go (board 30d) ----
    // The folder the next Upload sends to: the one chosen while it is still there, else each kind's own (null).
    LLUUID intoFolder() const { return mInto.notNull() && gInventory.getCategory(mInto) ? mInto : LLUUID::null; }
    std::string folderName(const LLUUID& id) const
    {
        const LLViewerInventoryCategory* cat = id.notNull() ? gInventory.getCategory(id) : nullptr;
        return cat ? cat->getName() : std::string();
    }
    // The folder the files go to from now on (dropped, brought, picked, made): it heads Recent.
    void takeFolder(const LLUUID& id)
    {
        mInto = mDropped = id;
        mStale = true;
        gSavedPerAccountSettings.setString(
            "UploadRecentFolders", ssupload::recentJoin(ssupload::recentAdd(ssupload::recentSplit(gSavedPerAccountSettings.getString("UploadRecentFolders")), id.asString())));
    }
    // The last folders used, newest first: those still there and allowed (not the library, the Trash...).
    std::vector<LLUUID> recentFolders() const
    {
        std::vector<LLUUID> out;
        for (const std::string& text : ssupload::recentKeep(ssupload::recentSplit(gSavedPerAccountSettings.getString("UploadRecentFolders")),
                                                            [](const std::string& t) { LLUUID id; return id.set(t) && ssNewUIUploadFolderOk(id); }))
            out.emplace_back(text);
        return out;
    }
    // A new folder: asked its name (the kit's card), made in My Inventory, and Into from then on.
    void newFolderInto()
    {
        const LLUUID root = gInventory.getRootFolderID();
        if (root.isNull())
            return;
        LLSD args;
        args["DESC"] = LLTrans::getString("New Folder");
        LLNotificationsUtil::add("CreateSubfolder", args, LLSD(),
            [this, alive = mAlive, root](const LLSD& notification, const LLSD& response)
            {
                if (LLNotificationsUtil::getSelectedOption(notification, response) != 0)
                    return;
                std::string name = response["message"].asString();
                LLInventoryObject::correctInventoryName(name);
                if (name.empty())
                    name = LLTrans::getString("New Folder");
                // (a refused admission is reported by inventory_operation_admitted; the callback never runs)
                const auto admission = gInventory.createNewCategory(root, LLFolderType::FT_NONE, name,
                    [this, alive](const LLUUID& folder)
                    {
                        if (*alive && folder.notNull() && !busy())
                            takeFolder(folder);
                    },
                    LLUUID::null, sizeof(*this) + name.capacity() + 4096);
                inventory_operation_admitted(admission);
            });
    }
    // Choose a folder: the card's list of every folder Upload may go into, by its path in My Inventory.
    void chooseFolder()
    {
        const LLUUID root = gInventory.getRootFolderID();
        if (root.isNull() || !SSNewUIConfirm::instance().canShow())
            return;
        LLInventoryModel::cat_array_t  cats;
        LLInventoryModel::item_array_t items;
        gInventory.collectDescendents(root, cats, items, false);
        std::vector<std::pair<std::string, LLUUID>> found;
        for (const LLPointer<LLViewerInventoryCategory>& cat : cats)
        {
            if (!ssNewUIUploadFolderOk(cat->getUUID()))
                continue;
            std::string path = cat->getName();
            for (LLUUID up = cat->getParentUUID(); up.notNull() && up != root;)
            {
                const LLViewerInventoryCategory* parent = gInventory.getCategory(up);
                if (!parent)
                    break;
                path = parent->getName() + " / " + path;
                up   = parent->getParentUUID();
            }
            found.emplace_back(std::move(path), cat->getUUID());
        }
        if (found.empty())
            return;
        // what is listed: the recent folders first when the field is empty, else what the typed words match (at most
        // kChooseMost rows are built per keystroke)
        struct Pick
        {
            std::vector<std::string> paths, names;
            std::vector<LLUUID>      ids, shown;
            std::vector<size_t>      recent;
        };
        auto pick = std::make_shared<Pick>();
        const std::vector<LLUUID> recents = recentFolders();
        for (const auto& f : found)
        {
            pick->paths.push_back(f.first);
            pick->ids.push_back(f.second);
            const size_t cut = f.first.rfind(" / ");
            pick->names.push_back(cut == std::string::npos ? f.first : f.first.substr(cut + 3));
        }
        for (const LLUUID& id : recents)
        {
            const auto at = std::find(pick->ids.begin(), pick->ids.end(), id);
            if (at != pick->ids.end())
                pick->recent.push_back(size_t(at - pick->ids.begin()));
        }
        auto card = std::make_shared<SSNewUIConfirm::Card>();
        card->window      = key; // (out in an OS window of its own: asked there)
        card->title       = word("NewUIUploadChooseTitle");
        card->hasField    = true;
        card->placeholder = word("NewUIUploadChooseFind");
        card->choiceLabel = word("NewUIUploadChooseLabel");
        card->narrow      = [pick](const std::string& query, std::vector<SSNewUIConfirm::Card::Row>& rows, std::string& more)
        {
            constexpr size_t kChooseMost = 200;
            size_t           total       = 0;
            // (an empty field lists the recent ones first, then the rest; a typed one lists what matches)
            const std::vector<size_t> at = ssupload::narrowFolders(pick->paths, pick->recent, query, kChooseMost, total);
            pick->shown.clear();
            for (const size_t i : at)
            {
                const std::string& path = pick->paths[i];
                const std::string& name = pick->names[i];
                rows.push_back({ name, path.size() > name.size() ? path.substr(0, path.size() - name.size()) : std::string() });
                pick->shown.push_back(pick->ids[i]);
            }
            if (total == 0)
                more = word("NewUIUploadChooseNone");
            else if (total > at.size())
            {
                LLStringUtil::format_map_t args;
                args["[COUNT]"] = ssupload::thousands((long long)(total - at.size()));
                more            = word("NewUIUploadChooseMore", args);
            }
        };
        card->buttons.push_back({ word("NewUIUploadCancel"), false, true, false });
        card->buttons.push_back({ word("NewUIUploadChooseGo"), true, false, false });
        card->onAnswer = [this, alive = mAlive, pick](const SSNewUIConfirm::Card::Answer& a)
        {
            if (a.button != 1)
                return true; // Cancel (Esc)
            if (a.choice < 0 || a.choice >= S32(pick->shown.size()))
                return false; // nothing matches: it asks again
            if (*alive && !busy())
                takeFolder(pick->shown[size_t(a.choice)]);
            return true;
        };
        SSNewUIConfirm::instance().show(card);
    }
    // Into's menu (board 30d): Each kind's folder, A new folder, the Recent folders, Choose a folder.
    void openIntoMenu(Rml::Element* at)
    {
        if (busy() || !doc || !at)
            return;
        std::vector<ssparts::MenuRow> view(2);
        view[0].label   = word("NewUIUploadEachKind");
        view[0].caption = word("NewUIUploadEachKindCaption");
        view[0].check   = true;
        view[0].on      = intoFolder().isNull();
        view[0].run     = [this, alive = mAlive]()
        {
            if (!*alive || busy())
                return;
            mInto = LLUUID::null; // (each asset type's own folder, as the classic paths do)
            mStale = true;
        };
        view[1].label = word("NewUIUploadNewFolder");
        view[1].run   = [this, alive = mAlive]() { if (*alive && !busy()) newFolderInto(); };
        std::vector<LLUUID> recent = recentFolders();
        if (mDropped.notNull() && ssNewUIUploadFolderOk(mDropped) && std::find(recent.begin(), recent.end(), mDropped) == recent.end())
            recent.insert(recent.begin(), mDropped);
        if (!recent.empty())
        {
            ssparts::MenuRow head;
            head.label = word("NewUIUploadRecent");
            head.head  = true;
            head.off   = true;
            view.push_back(std::move(head));
        }
        for (const LLUUID& id : recent)
        {
            ssparts::MenuRow r;
            r.label = folderName(id);
            r.check = true;
            r.on    = intoFolder() == id;
            r.run   = [this, alive = mAlive, id]()
            {
                if (*alive && !busy() && ssNewUIUploadFolderOk(id))
                    takeFolder(id);
            };
            view.push_back(std::move(r));
        }
        ssparts::MenuRow choose;
        choose.label = word("NewUIUploadChooseFolder");
        choose.sep   = true;
        choose.run   = [this, alive = mAlive]() { if (*alive && !busy()) chooseFolder(); };
        view.push_back(std::move(choose));
        const float r = ratio();
        const float x = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float y = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        showMenu(std::move(view), x, y, {}, 240.f);
    }

    // ---- uploading (board 30e) ----
    // Some sent row has not ended (its items, or a retry of them, still going): nothing in the list changes meanwhile.
    bool busy() const
    {
        return std::any_of(mEntries.begin(), mEntries.end(), [](const EntryPtr& e) { return e->sent && !e->up.ended(); });
    }
    bool anySent() const
    {
        return std::any_of(mEntries.begin(), mEntries.end(), [](const EntryPtr& e) { return e->sent; });
    }
    // The last Upload's batch as the tracker has it (gone a few seconds after it ended).
    const LLUploadTracker::Batch* batchNow() const
    {
        if (!mBatch)
            return nullptr;
        for (const LLUploadTracker::Batch& b : LLUploadTracker::instance().batches())
            if (b.mId == mBatch)
                return &b;
        return nullptr;
    }
    // Upload: the rows it counts (sending(), at most kBatchMost) as one batch into Into's folder, each told how its items
    // went. The rows are their progress from here; a refused start leaves them as they were, with why.
    void upload()
    {
        if (busy())
            return;
        commitName();
        // the batch's files, and the ready models, which go after them one at a time through the model engine
        std::vector<std::shared_ptr<LLBulkUpload::FileScan>> scans;
        std::vector<EntryPtr> rows, models;
        for (const auto& scan : sending())
            for (const EntryPtr& e : mEntries)
                if (e->scan == scan)
                {
                    if (isModel(e->row.kind))
                        models.push_back(e);
                    else
                    {
                        scans.push_back(scan);
                        rows.push_back(e);
                    }
                    break;
                }
        if (scans.empty() && models.empty())
            return;
        const LLUUID dest = intoFolder();
        // (set before the batch starts: an outcome may come at once; it goes to the list, which outlives the window)
        const std::weak_ptr<Session> session = mS;
        for (const EntryPtr& e : rows)
        {
            std::weak_ptr<Entry> weak = e; // (the scan holds this callback, and the row the scan)
            e->scan->mOnOutcome = [session, weak](const LLBulkUpload::FileOutcome& o)
            {
                const std::shared_ptr<Session> s = session.lock();
                const EntryPtr row = weak.lock();
                if (s && row)
                    s->hear(*row, o);
            };
            e->sent     = true;
            e->up       = ssupload::Progress();
            e->up.items = std::max(1, e->row.parts);
            e->fee      = e->row.fee;
            e->folder   = dest;
            e->item.setNull();
            e->reason.clear();
            e->reasonUnknown = false;
            e->retries.clear();
        }
        mNote.clear();
        if (!scans.empty())
        {
            const LLAdmission admission = LLBulkUpload::start(scans, false, dest, &mBatch);
            if (!admission.accepted())
            {
                for (const EntryPtr& e : rows)
                {
                    e->scan->mOnOutcome = nullptr;
                    e->sent = false;
                    e->up   = ssupload::Progress();
                    price(*e);
                }
                mNote  = word("NewUIUploadNotStarted");
                mStale = true;
                return; // (the models stay too: nothing of this press went)
            }
            for (const EntryPtr& e : rows)
                price(*e); // (not counted again)
        }
        if (!models.empty())
        {
            // the models join the batch (its bar counts them), each sent on a quote of exactly its settings
            int fees = 0, items = 0;
            for (const EntryPtr& e : models)
            {
                fees += e->row.fee + e->row.materialFee;
                items += 1 + e->row.materialItems; // (a .glb's materials are items of the batch too)
            }
            if (scans.empty())
                mBatch = LLUploadTracker::instance().begin(models.size() == 1 ? models[0]->scan->mName : word("NewUIUploadBatchName"),
                                                           S32(items), fees, models.size() == 1 && items == 1);
            else
                LLUploadTracker::instance().addItems(mBatch, S32(items), fees);
            for (const EntryPtr& e : models)
            {
                e->sent        = true;
                e->up          = ssupload::Progress();
                e->up.items    = 1 + e->row.materialItems;
                e->fee         = e->row.fee + e->row.materialFee;
                e->matFee      = e->row.materialFee;
                e->folder      = dest;
                e->modelQueued = true;
                e->item.setNull();
                e->reason.clear();
                e->reasonUnknown = false;
                e->retries.clear();
                price(*e);
            }
            mS->wakeModels();
        }
        mStale = true;
    }
    // Retry on an ended row: its failed items that were not charged go again, each by its FileOutcome::retry, which says
    // at the press whether it was admitted. An admitted one is used up and its item told again however long it takes to
    // be sent; a refused one sent nothing: its item is failed again at once and its retry kept for another press.
    bool retryable(const Entry& e) const { return e.sent && ssupload::retryCount(e.up, e.retries.size()) > 0; }
    void retryRow(Entry& e)
    {
        if (!retryable(e))
            return;
        std::vector<Entry::Retry> run;
        run.swap(e.retries);
        for (const Entry::Retry& again : run)
        {
            if (!again.run)
                continue;
            if (e.up.retry(1) == 0) // (no failed item left for it)
            {
                e.retries.push_back(again);
                continue;
            }
            // (on its way before it runs: its item may be told at once, inside the call)
            if (!again.run())
            {
                e.up.refused(1);
                e.retries.push_back(again);
            }
        }
        mStale = true;
    }
    void retryAll()
    {
        for (const EntryPtr& e : mEntries)
            retryRow(*e);
    }
    // Stop: the bar's own (what is not sent yet is cancelled; with an upload in flight the first press arms it). Greyed
    // ("Stopping..."), a press does nothing.
    void stop()
    {
        if (mBatch && mV.stopShown && mV.stopOn)
            LLUploadTracker::instance().onCancelClicked(mBatch);
        mStale = true;
    }
    // Once every sent row has ended: a row Stop kept from going (all its items cancelled) is listed again.
    void settle()
    {
        if (busy())
            return;
        for (const EntryPtr& e : mEntries)
            if (e->sent && e->up.done == 0 && e->up.failed == 0 && e->up.stopped >= e->up.items)
            {
                e->sent = false;
                e->up   = ssupload::Progress();
                price(*e);
            }
    }
    // Where a sent row went: its item, else its folder (a material's items are not known: its folder).
    LLUUID whereOf(const Entry& e) const
    {
        if (e.item.notNull() && gInventory.getItem(e.item))
            return e.item;
        return e.folder.notNull() ? e.folder : gInventory.findUserDefinedCategoryUUIDForType(folderType(e.row.kind));
    }
    std::string whereText(const Entry& e) const
    {
        const LLUUID at = whereOf(e);
        const LLViewerInventoryItem* item = at.notNull() ? gInventory.getItem(at) : nullptr;
        const std::string name = folderName(item ? item->getParentUUID() : at);
        if (name.empty())
            return word("NewUIUploadInInventory");
        LLStringUtil::format_map_t args;
        args["[FOLDER]"] = name;
        return word("NewUIUploadInFolder", args);
    }
    // The new Inventory shows it selected (its folders open), else the classic one.
    void reveal(const Entry& e)
    {
        const LLUUID at = whereOf(e);
        if (at.notNull())
            show_item_original(at);
    }
    void copyKey(const Entry& e)
    {
        if (e.item.isNull())
            return;
        const LLWString text = utf8str_to_wstring(e.item.asString());
        LLClipboard::instance().copyToClipboard(text, 0, S32(text.size()));
    }
    // Open in the model window (greyed while the list uploads): the row's model with its settings; what is set there
    // comes back to the row when that window closes, and Same settings there goes to the other model rows.
    void openModelRow()
    {
        Entry* e = focusedEntry();
        if (busy() || !e || !e->read || !isModel(e->row.kind) || e->sent)
            return;
        EntryPtr row;
        for (const EntryPtr& x : mEntries)
            if (x.get() == e)
                row = x;
        SSModelHandoff h = mS->handoffFor(row, intoFolder());
        mS->giveToWindow(row);
        if (!ssNewUIShowModelRow(h))
            h.closed();
    }
    Entry* focusedEntry()
    {
        const int at = focused();
        return at >= 0 ? mEntries[size_t(at)].get() : nullptr;
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {}); // (a press anywhere: the frame closes an open menu)
        mEvents.onLeft("add", [this](Rml::Event&, const ssparts::EvArgs&) { addFilesPicked(); });
        // a row's remove button (shown on hover): that row leaves the list, not the selection; never while it uploads
        mEvents.on("rm", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation(); // (not the row's press: it would select it)
            const int i = a.num(0);
            if (buttonOf(e) != 0 || i < 0 || size_t(i) >= mEntries.size())
                return;
            removeEntries({ mEntries[size_t(i)] });
        });
        mEvents.on("row", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || size_t(i) >= mEntries.size())
                return;
            if (buttonOf(e) != 0) // (another button: the row is selected, the selection kept when it is in it)
            {
                if (!mEntries[size_t(i)]->sel)
                    selectOnly(size_t(i));
                if (buttonOf(e) == 1) // (the right one: its menu, Remove for the rows selected)
                    openRowMenu(&e);
                return;
            }
            press(size_t(i), e.GetParameter<int>("ctrl_key", 0) != 0, e.GetParameter<int>("shift_key", 0) != 0);
        });
        mEvents.on("kind", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation(); // (the row's press would select it alone)
            if (buttonOf(e) != 0)
                return;
            if (menuOpen())
            {
                closeMenu();
                return;
            }
            const int i = a.num(0);
            if (i >= 0)
                openKindMenu(size_t(i), e.GetCurrentElement());
        });
        mEvents.on("name", [this](Rml::Event&, const ssparts::EvArgs&) { commitName(); });
        mEvents.onLeft("full", [this](Rml::Event&, const ssparts::EvArgs& a) { toggleFull(a.num(0) == 1); });
        mEvents.onLeft("mat", [this](Rml::Event&, const ssparts::EvArgs& a) { toggleMaterial(a.num(0), a.num(1)); });
        mEvents.onLeft("lossless", [this](Rml::Event&, const ssparts::EvArgs&) { toggleLossless(); });
        mEvents.onLeft("music", [this](Rml::Event&, const ssparts::EvArgs&) { toggleMusic(); });
        mEvents.onLeft("asKind", [this](Rml::Event&, const ssparts::EvArgs& a) { pickManyKind(a.num(0)); });
        mEvents.onLeft("openAnimation", [this](Rml::Event&, const ssparts::EvArgs&) { openClassic(); });
        // a model's pane: the model window, where its detail, physics and fee are set (boards 31, 31d)
        mEvents.onLeft("openModel", [this](Rml::Event&, const ssparts::EvArgs&) { openModelRow(); });
        mEvents.onLeft("clear", [this](Rml::Event&, const ssparts::EvArgs&) { clearList(); });
        // Cancel (owner, 2026-12-07): left of Upload, where a dialog's Cancel is (Clear sat there and was pressed to
        // close); closes the window as its X does. Not while it uploads (Stop is the footer's then).
        mEvents.onLeft("cancel", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!busy())
                SSNewUIWindows::instance().close(this); // (its model goes next frame, not inside this event)
        });
        mEvents.onLeft("upload", [this](Rml::Event&, const ssparts::EvArgs&) { if (mV.uploadOn) upload(); });
        mEvents.on("into", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (buttonOf(e) != 0)
                return;
            if (menuOpen())
            {
                closeMenu();
                return;
            }
            openIntoMenu(e.GetCurrentElement());
        });
        mEvents.onLeft("stop", [this](Rml::Event&, const ssparts::EvArgs&) { stop(); });
        mEvents.onLeft("retryAll", [this](Rml::Event&, const ssparts::EvArgs&) { retryAll(); });
        mEvents.onLeft("retry", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i >= 0 && size_t(i) < mEntries.size())
                retryRow(*mEntries[size_t(i)]);
        });
        mEvents.onLeft("retryOne", [this](Rml::Event&, const ssparts::EvArgs&) { if (Entry* e = focusedEntry()) retryRow(*e); });
        mEvents.onLeft("where", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i >= 0 && size_t(i) < mEntries.size() && mEntries[size_t(i)]->sent)
                reveal(*mEntries[size_t(i)]);
        });
        mEvents.onLeft("show", [this](Rml::Event&, const ssparts::EvArgs&) { if (Entry* e = focusedEntry()) reveal(*e); });
        mEvents.onLeft("copyKey", [this](Rml::Event&, const ssparts::EvArgs&) { if (Entry* e = focusedEntry()) copyKey(*e); });
        mEvents.onLeft("reload", [this](Rml::Event& ev, const ssparts::EvArgs& a)
        {
            ev.StopPropagation(); // (not the row's own press under it)
            const int at = a.num(0);
            if (at >= 0 && size_t(at) < mEntries.size())
                reloadRow(*mEntries[size_t(at)]);
        });
        mEvents.onLeft("playSound", [this](Rml::Event&, const ssparts::EvArgs&) { playSound(); });
        mEvents.onLeft("matsFold", [this](Rml::Event&, const ssparts::EvArgs&) { mMatsOpen = !mV.matsOpen; mStale = true; });
        // the model's picture (board 30f): the wheel zooms, its corner button frames it again; a drag turns it (wantsDrag)
        mEvents.on("wheel", [this](Rml::Event& ev, const ssparts::EvArgs& a)
        {
            ev.StopPropagation();
            const float delta = a.real(0);
            if (previewHeld())
                SSNewUIModelEngine::instance().zoom(delta > 0.f ? 1 : delta < 0.f ? -1 : 0);
        });
        mEvents.onLeft("frame", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (previewHeld())
                SSNewUIModelEngine::instance().frame();
        });
        mEvents.onLeft("putOn", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (Entry* e = focusedEntry(); e && e->bundleOut.modelItem.notNull())
                SSUploadMaterialRecord::instance().putOnSelected(e->bundleOut.modelItem.asString());
        });
    }
};
} // namespace

bool ssNewUIShowUpload(const std::vector<std::string>& files, const LLUUID& into)
{
    if (!SSNewUIWindows::instance().active())
        return false;
    // Opened at the next idle, never here: files come from inside clicks (the pin, a menu row) and drops, and opening a
    // window there changes documents while the event still runs.
    doOnIdleOneTime([files, into]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
            return;
        if (UploadWindow* u = dynamic_cast<UploadWindow*>(windows.open(kKind)))
            u->addFiles(files, into);
    });
    return true;
}

bool ssNewUIOpenUpload()
{
    if (!ssNewUIUploadRoutes())
        return true; // (the classic way: the picker alone)
    SSNewUIWindows::instance().open(kKind);
    return !gSession || gSession->mEntries.empty();
}

void ssNewUICloseUploadIfEmpty()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (SSNewUIWindow* w = windows.find(kKind); w && (!gSession || gSession->mEntries.empty()))
        windows.close(w);
}

void ssNewUIShowUploadSettings(const std::string& card)
{
    if (!LLFloaterReg::canShowInstance("preferences", LLSD()))
        return; // (RLVa: as the Settings command would be refused)
    // Opened at the next idle: the ⋯ menu's row runs inside its click.
    doOnIdleOneTime([card]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
        {
            LLFloaterReg::showInstance("preferences");
            return;
        }
        if (SSNewUIWindow* settings = windows.open("preferences"))
            settings->reveal("group:Building and uploads|" + card);
    });
}

std::vector<std::string> ssNewUIUploadFilesOf(const LLSD& key)
{
    std::vector<std::string> out;
    const LLSD& list = key.isMap() ? (key.has("files") ? key["files"] : key["filename"]) : key;
    if (list.isString() && !list.asString().empty())
        out.push_back(list.asString());
    else if (list.isArray())
        for (LLSD::array_const_iterator it = list.beginArray(); it != list.endArray(); ++it)
            if (it->isString() && !it->asString().empty())
                out.push_back(it->asString());
    return out;
}

void ssNewUIOpenClassicUpload(SSNewUIWindow* w)
{
    if (UploadWindow* u = dynamic_cast<UploadWindow*>(w))
        u->openClassic();
}

bool ssNewUIUploadOpensClassic(const std::string& file)
{
    const auto it = std::find_if(gClassicFiles.begin(), gClassicFiles.end(), [&file](const std::string& f) { return ssupload::sameFile(f, file); });
    if (it == gClassicFiles.end())
        return false;
    gClassicFiles.erase(it);
    return true;
}

bool ssNewUIUploadRoutes() { return SSNewUIWindows::instance().routes(kKind); }

void ssNewUIUploadTieModel(const std::string& file)
{
    if (!gSession || file.empty())
        return;
    const std::shared_ptr<Session> s = gSession;
    for (const EntryPtr& e : std::vector<EntryPtr>(s->mEntries))
        if (LLStringUtil::compareInsensitive(e->scan->mFile, file) == 0)
            s->tieToWindow(e);
}

bool ssNewUIUploadFolderOk(const LLUUID& id)
{
    if (id.isNull() || !gInventory.getCategory(id) || !gInventory.isObjectDescendentOf(id, gInventory.getRootFolderID()))
        return false; // (the library)
    for (const LLFolderType::EType type : { LLFolderType::FT_TRASH, LLFolderType::FT_CURRENT_OUTFIT, LLFolderType::FT_MARKETPLACE_LISTINGS })
    {
        const LLUUID system = gInventory.findCategoryUUIDForType(type);
        if (system.notNull() && gInventory.isObjectDescendentOf(id, system))
            return false;
    }
    return true;
}

void ssNewUIUploadDragOver(bool tracking, S32 x, S32 y)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active())
        return;
    const SSNewUIWindow* over = tracking ? windows.windowOf(windows.elementAt(x, y)) : nullptr;
    for (SSNewUIWindow* w : windows.windows())
        if (UploadWindow* u = dynamic_cast<UploadWindow*>(w))
            u->dragOver(u == over);
}

void ssNewUIRegisterUpload(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Upload";
    k.place   = { 16.f, 40.f, kPanelW, kPanelH }; // at the left, under the bar (board 30; principles: Upload is left)
    k.minW    = 600.f;
    k.minH    = 320.f;
    k.multi   = false; // one list
    k.restore = false; // not reopened at login (its files were this session's)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<UploadWindow>(); };
    windows.registerKind(k);
}
