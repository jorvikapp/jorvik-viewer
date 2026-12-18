/**
 * @file ssnewuimodelengine.h
 * @brief The new interface's model engine (decision 27, boards 31 to 31e): the classic model uploader, kept hidden,
 *        driven for the model window and the Upload window's model rows. It loads a file with the companions found
 *        beside it, applies ssmodel::Settings as the classic controls would, quotes once when read and then about a
 *        second after the last change (one request at a time), and uploads only on a quote of exactly the current
 *        settings.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SS_NEWUIMODELENGINE_H
#define SS_NEWUIMODELENGINE_H

#include "llbulkupload.h"
#include "llfloatermodelpreview.h"
#include "llmeshbulkupload.h"
#include "ssnewuimodelrules.h"

#include <functional>
#include <set>
#include <string>
#include <vector>

class LLViewerTexture;

// One link of the model (an instance of the upload data): its name, its scaled size, its box in the preview's space
// and its triangles per level.
struct SSModelLink
{
    std::string     name;
    ssmodel::Extent extent;
    LLVector3       lo, hi;
    int             tris[4] = {};
    // #703: the material name of each face, in the order the importer stored them (sorted by material name, case ignored)
    std::vector<std::string> faceMaterials;
};

// One level of detail (0 Lowest .. 3 High): where it comes from (LLModelPreview::eLoDMode), its file, whether that
// file was found beside the model by its name, and its triangles.
struct SSModelLevel
{
    int         source = 0;
    std::string file;
    bool        foundByName = false;
    int         tris = 0;
};

// What the window shows about the model, refreshed on every pump.
struct SSModelFacts
{
    bool read = false, settled = false, analysing = false, rigged = false;
    int  bones = 0, jointsMoved = 0, texturesInFile = 0, hulls = 0, hullPoints = 0;
    ssmodel::Extent           size;
    std::vector<SSModelLink>  links;
    SSModelLevel              levels[4];
    bool                      inFile[4] = {};   // the levels the model's own file has (High always)
    std::vector<ssmodel::Problem> problems;
    bool permissionKnown = false, permitted = false;
};

// The last fee quote's answer (fee -1: none yet).
struct SSModelQuote
{
    int         fee = -1;
    double      landImpact = 0, download = 0, physics = 0, server = 0;
    int         textureFee = 0;
    std::string error;
};

class SSNewUIModelEngine : public LLModelUploadDriver
{
public:
    static SSNewUIModelEngine& instance();

    // The engine has one hidden uploader, so one holder. The model window claims with priority (it takes the engine
    // from an Upload-window row that is only quoting); an Upload-window claim waits while another holds it. Refused
    // while the classic uploader is shown or the classic bulk list is running in it.
    bool claim(const void* owner, bool priority);
    void release(const void* owner);
    const void* owner() const { return mOwner; }
    bool held(const void* owner) const { return owner && mOwner == owner; }
    bool busy() const { return mOwner != nullptr || mReleaseAfterUpload; }

    // Loads the file, then the level and physics files found beside it, then applies the settings once settled; the
    // first quote is due when it is read.
    bool open(const std::string& file, const ssmodel::Settings& s);
    void reload();                                  // Load again: every file read again, the settings kept
    void apply(const ssmodel::Settings& s, double now);
    // #703: the glTF images a material uploads: the model leaves them out as flat textures. A change is quoted again.
    void setLeftOutImages(const std::vector<int>& images);
    void pump(double now);

    const std::string&       file() const { return mFile; }
    const ssmodel::Settings& settings() const { return mSettings; }
    const SSModelFacts&      facts() const { return mFacts; }
    const SSModelQuote&      quote() const { return mQuote; }
    const ssmodel::QuoteClock& clock() const { return mClock; }
    void retryQuote(double now) { mClock.retry(now); }
    // Upload again after an upload that may have been charged: the person asks for a new quote (only then).
    void resumeQuote(double now) { mClock.resume(now); }
    bool uploading() const { return mUploading; }
    // Still reading the model or its level and physics files (the fee is worked out after).
    bool reading() const { return mStep == Step::WaitModel || mStep == Step::Companions; }
    bool uploaded() const { return mUploaded; }
    int  blocking() const;                          // the problems that stop the upload with the current settings

    void analyse();
    void cancelAnalyse();

    // The preview: each link at the level it shows from this far away (the camera stays framed), a link picked out,
    // the view options, orbit and zoom.
    void setDistance(double d);
    double distance() const { return mDistance; }
    void pick(S32 link);
    S32  picked() const { return mPicked; }
    // A click on the picture at (u, v), 0..1 from its top left: picks the smallest link whose box the ray meets (a
    // link inside another's box, a cushion on a chair, is found), or none; true when one was.
    bool pickAt(float u, float v);
    void view(const std::string& option, bool on);
    bool viewing(const std::string& option) const;   // the preview's view option as it is now
    void orbit(S32 dx, S32 dy);
    void zoom(S32 clicks);
    void frame(); // the camera back where it started, the model framed
    LLViewerTexture* preview() const;

    // Sends the model into the caller's progress batch; false unless the quote is of exactly these settings and
    // nothing stops it.
    bool upload(U32 batch, const LLUUID& into, std::function<void(const LLBulkUpload::FileOutcome&)> done);

    // Open classic model uploader: the same model with its settings, shown; the engine lets go of it.
    void showClassic();

    // LLModelUploadDriver
    bool onPreviewUploadRequested(LLFloaterModelPreview* fmp) override;
    void onPreviewFeeReceived(LLFloaterModelPreview* fmp) override;
    void onPreviewFeeError(LLFloaterModelPreview* fmp, S32 status, const std::string& reason) override;
    void onPreviewUploadDone(LLFloaterModelPreview* fmp, bool success, bool charge_unknown, const std::string& reason,
                             const LLUUID& item) override;
    void onPreviewClosed(LLFloaterModelPreview* fmp) override;

private:
    enum class Step
    {
        Idle,
        WaitModel,      // the model's own file is loading
        Companions,     // its level and physics files, one at a time
        Apply,          // the settings, once everything is in
        Ready
    };
    struct Companion
    {
        S32         lod;
        std::string file;
        bool        sameFile;
    };

    LLFloaterModelPreview* uploader() const;   // the hidden classic uploader, when the engine drives it
    void applyAll();
    void applyPhysics(LLFloaterModelPreview* fmp);
    void applyAdvanced(LLFloaterModelPreview* fmp);
    void loadLevel(LLFloaterModelPreview* fmp, int i);
    void refreshFacts();
    // The quote of the model let go is forgotten: the clock's generation moves on and the hidden uploader drops the
    // answer still out (fmp: the uploader this engine drives, null when the classic one took it over).
    void forgetQuote(LLFloaterModelPreview* fmp);
    // A key of what would be uploaded now (each level's triangles, the hulls, the physics level, the links), for
    // QuoteClock::content; and a snapshot of the uploader's cheap state, for the FactsGate.
    uint64_t contentKey() const;
    uint64_t stateSnapshot(LLFloaterModelPreview* fmp) const;
    void refreshProblems(LLFloaterModelPreview* fmp);
    void finishRelease();
    void pushExtras(LLFloaterModelPreview* fmp);   // #703: the root link and the left-out images, for the next quote or upload

    std::set<S32> mLeftOut;                         // #703
    const void*  mOwner = nullptr;
    bool         mOwnerPriority = false;
    bool         mReleaseAfterUpload = false;
    Step         mStep = Step::Idle;
    int          mSettleFrames = 0;
    std::string  mFile;
    ssmodel::Settings mSettings;
    std::vector<Companion> mCompanions;
    LLMeshBulk::Group      mGroup; // the open model's files by their names, and its level order (#703 stage 4)
    bool         mLodFromFile[4] = {};
    bool         mFoundByName[4] = {};
    bool         mPhysicsFromFile = false;
    bool         mHullsStale = false;
    double       mNow = 0;
    SSModelFacts mFacts;
    SSModelQuote mQuote;
    ssmodel::QuoteClock mClock;
    uint32_t     mQuoteGen = 0;
    ssmodel::FactsGate mGate;  // when the facts are read again (on a change, not every frame)
    uint64_t     mContentKey = 0; // what would be uploaded, as of the last read of the facts
    double       mDistance = 0;
    S32          mPicked = -1;
    bool         mUploading = false, mUploaded = false;
    std::function<void(const LLBulkUpload::FileOutcome&)> mDone;
};

// A model row of the Upload window opened in the model window (board 31d): the file with the row's settings and its
// folder, how many other model rows there are, and what comes back: the settings, quote and what was read when the
// window closes (back), its settings for the other models (toOthers, Same settings for the other N), and how an upload from the
// window went (outcome).
struct SSModelHandoff
{
    std::string file;
    LLUUID into;
    ssmodel::Settings settings;
    bool hasSettings = false;
    int others = 0;
    std::function<void(const ssmodel::Settings&, const SSModelQuote&, const SSModelFacts&)> back;
    std::function<void(const ssmodel::Settings&)> toOthers;
    std::function<void(const LLBulkUpload::FileOutcome&)> outcome;
    // the window has closed (after back), or never opened for this row: the row is the list's again
    std::function<void()> closed;
};
bool ssNewUIShowModelRow(const SSModelHandoff& handoff);
// A model's name before anyone set it: the file's name with its High level's suffix taken off, in the level order read
// from that model's own files (stage 4's MeshLodNaming). Reads the folder: once per model, not per frame.
std::string ssNewUIModelNameFromFile(const std::string& file);
// One file, one path: the model window holding `handoff.file` (opened any way but from a row) takes this Upload-window
// row as if opened from it; false when it does not hold that file (or already holds a row). ssnewuimodel.cpp.
bool ssNewUIModelTie(const SSModelHandoff& handoff);
// The model window now holds `file`: the Upload window's row for it, if any, is tied to it. ssnewuiupload.cpp.
void ssNewUIUploadTieModel(const std::string& file);

// The words the model window and the Upload window's model pane share (ssnewuimodel.cpp): Detail folded to one line
// ("From the file, then generated: 4,812 to 72 triangles"), Physics ("Convex hulls, 14 hulls"), the size
// ("0.62 x 0.58 x 1.04 m"), and a problem's text ([MODEL]: the model's name).
std::string ssNewUIModelDetailSum(const SSModelFacts& f, const ssmodel::Settings& s);
std::string ssNewUIModelPhysicsSum(const SSModelFacts& f, const ssmodel::Settings& s);
std::string ssNewUIModelSizeText(const SSModelFacts& f);
std::string ssNewUIModelProblemText(const ssmodel::Problem& p, const std::string& model);

#endif // SS_NEWUIMODELENGINE_H
