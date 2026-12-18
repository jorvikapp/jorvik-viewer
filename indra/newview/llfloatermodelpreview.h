/**
 * @file llfloatermodelpreview.h
 * @brief LLFloaterModelPreview class definition
 *
 * $LicenseInfo:firstyear=2004&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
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
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#ifndef LL_LLFLOATERMODELPREVIEW_H
#define LL_LLFLOATERMODELPREVIEW_H

#include "llfloaternamedesc.h"
#include "llfloatermodeluploadbase.h"
#include "llmeshrepository.h"

class LLComboBox;
class LLJoint;
class LLMeshFilePicker;
class LLModelPreview;
class LLTabContainer;
class LLViewerTextEditor;


class LLJointOverrideData
{
public:
    LLJointOverrideData() : mHasConflicts(false) {};
    std::map<std::string, LLVector3> mPosOverrides; // models with overrides
    std::set<std::string> mModelsNoOverrides; // models without defined overrides
    bool mHasConflicts;
};
typedef std::map<std::string, LLJointOverrideData> joint_override_data_map_t;

class LLFloaterModelPreview;

// #703: who drives the hidden uploader (bulk mode): the classic bulk list (#780, the adapter in
// llfloatermeshbulkupload.cpp, used when none is set) or the new interface's model engine
// (SSNewUIModelEngine). Every hook of the hidden uploader goes through LLFloaterModelPreview::uploadDriver().
class LLModelUploadDriver
{
public:
    virtual ~LLModelUploadDriver() = default;
    virtual bool onPreviewUploadRequested(LLFloaterModelPreview* fmp) = 0;  // false: hold the upload
    virtual void onPreviewFeeReceived(LLFloaterModelPreview* fmp) = 0;
    virtual void onPreviewFeeError(LLFloaterModelPreview* fmp, S32 status, const std::string& reason) = 0;
    virtual void onPreviewUploadDone(LLFloaterModelPreview* fmp, bool success, bool charge_unknown, const std::string& reason,
                                     const LLUUID& item) = 0;
    virtual void onPreviewClosed(LLFloaterModelPreview* fmp) = 0;
};

class LLFloaterModelPreview : public LLFloaterModelUploadBase
{
public:

    class DecompRequest : public LLPhysicsDecomp::Request
    {
    public:
        S32 mContinue;
        LLPointer<LLModel> mModel;

        DecompRequest(const std::string& stage, LLModel* mdl);
        virtual S32 statusCallback(const char* status, S32 p1, S32 p2);
        virtual void completed();

    };
    static LLFloaterModelPreview* sInstance;

    LLFloaterModelPreview(const LLSD& key);
    virtual ~LLFloaterModelPreview();

    virtual bool postBuild();
    /*virtual*/ void reshape(S32 width, S32 height, bool called_from_parent = true);

    void initModelPreview();
    void setUploadDestination(const LLUUID& dest_folder) { mDestinationFolderId = dest_folder; }
    static void showModelPreview(const LLUUID& dest_folder = LLUUID::null);

    bool handleMouseDown(S32 x, S32 y, MASK mask);
    bool handleMouseUp(S32 x, S32 y, MASK mask);
    bool handleHover(S32 x, S32 y, MASK mask);
    bool handleScrollWheel(S32 x, S32 y, S32 clicks);

    /*virtual*/ void onOpen(const LLSD& key);
    /*virtual*/ void onClose(bool app_quitting);

    static void onMouseCaptureLostModelPreview(LLMouseHandler*);
    static void setUploadAmount(S32 amount) { sUploadAmount = amount; }
    static void addStringToLog(const std::string& message, const LLSD& args, bool flash, S32 lod = -1);
    static void addStringToLog(const std::string& str, bool flash);
    static void addStringToLog(const std::ostringstream& strm, bool flash);
    void clearAvatarTab(); // clears table
    void updateAvatarTab(bool highlight_overrides); // populates table and data as nessesary

    void setDetails(F32 x, F32 y, F32 z);
    void setPreviewLOD(S32 lod);

    void onBrowseLOD(S32 lod);

    static void onReset(void* data);

    static void onUpload(void* data);

    void refresh();

    void            loadModel(S32 lod);
    void            loadModel(S32 lod, const std::string& file_name, bool force_disable_slm = false);

    void            loadHighLodModel();

    void onViewOptionChecked(LLUICtrl* ctrl);
    void onUploadOptionChecked(LLUICtrl* ctrl);
    bool isViewOptionChecked(const LLSD& userdata);
    bool isViewOptionEnabled(const LLSD& userdata);
    void setViewOptionEnabled(const std::string& option, bool enabled);
    void enableViewOption(const std::string& option);
    void disableViewOption(const std::string& option);
    void onShowSkinWeightChecked(LLUICtrl* ctrl);

    bool isModelLoading();

    // shows warning message if agent has no permissions to upload model
    /*virtual*/ void onPermissionsReceived(const LLSD& result);

    // called when error occurs during permissions request
    /*virtual*/ void setPermissonsErrorStatus(S32 status, const std::string& reason);

    /*virtual*/ void onModelPhysicsFeeReceived(const LLSD& result, std::string upload_url);
                void handleModelPhysicsFeeReceived();
    /*virtual*/ void setModelPhysicsFeeErrorStatus(S32 status, const std::string& reason, const LLSD& result);

    /*virtual*/ void onModelUploadSuccess();
    /*virtual*/ void onModelUploadSuccess(const LLUUID& item); // #703

    /*virtual*/ void onModelUploadFailure();

    /*virtual*/ void onModelUploadFailureReason(bool charge_unknown, const std::string& reason);

    bool isModelUploadAllowed();

    // A single model upload from a file (drag and drop, local assets): takes the uploader
    // over from a bulk run, loads the file and shows the uploader.
    static void showModelFile(const std::string& filename);

    // Bulk upload (#780), driven by LLFloaterMeshBulkUpload. The batch loads one model
    // at a time into this floater, which stays hidden (and never takes focus) unless the
    // user opens a model in it with the batch's Load.
    void loadBulkModel(const std::string& filename, const LLUUID& dest_folder, const std::string& title);
    void loadBulkCompanion(S32 lod, const std::string& filename, bool same_file);
    void pumpBulk();                    // each frame of a run: the preview's update when draw() does not run
    std::string getBulkLogTail() const; // the end of the uploader's log, for the batch log
    U32  getBulkInFileRoles() const;
    bool isBulkSettled();               // nothing loading, generating, analyzing or waiting for a refresh
    bool hasBulkLoadError();
    LLSD captureBulkSettings();
    // physics_fallback: LLMeshBulk::EPhysicsFallback, the shape for a model without a physics mesh
    void applyBulkSettings(const LLSD& settings, const bool lod_from_file[LLModel::LOD_HIGH + 1], bool physics_from_file,
                           S32 physics_fallback);
    bool startBulkAnalyze(const LLSD& settings);   // true if a decomposition was started
    bool canBulkQuote();
    std::string getBulkProblem();       // why canBulkQuote() is false, for the batch log
    void requestBulkFeeQuote();
    // #703: the quote out now is forgotten: its answer, when it comes, is dropped (each bulk request answers with its
    // own serial), and the address of the last answer is cleared (an upload needs a new quote).
    void forgetBulkFeeQuote();
    void onBulkFeeAnswer(U32 serial, const LLSD& result, const std::string& upload_url);
    void onBulkFeeError(U32 serial, S32 status, const std::string& reason, const LLSD& result);
    S32  getQuotedFee() const;          // -1 when there is no current quote
    F32  getQuotedLandImpact() const;
    void setBulkMode(bool enabled);
    bool isBulkMode() const { return mBulkMode; }
    void uploadNow() { onUpload(this); }
    // The next bulk upload reports into this progress bar (LLUploadTracker batch; 0 = its own).
    void setBulkProgressBatch(U32 batch) { mBulkProgressBatch = batch; }
    // The server has answered the upload-permission request (either way).
    bool isUploadPermissionKnown() const { return mUploadPermAnswered || mHasUploadPerm; }

    // #703: the hidden uploader's driver (null: the classic bulk list).
    static void setUploadDriver(LLModelUploadDriver* driver) { sUploadDriver = driver; }
    static LLModelUploadDriver* uploadDriver();

    // #703: what the model window reads from the hidden uploader...
    bool hasUploadPermission() const { return mHasUploadPerm; }
    bool rigValid() const;                  // the skin's joints are all known (rigged uploads allowed)
    S32  analysingCount() const { return (S32)mCurRequest.size(); }
    const LLSD& quoteResult() const { return mModelPhysicsFee; }
    LLModelPreview* modelPreview() const { return mModelPreview; }
    // ...and what it sets in it, as the classic controls would.
    void cancelAnalyse();
    bool startAnalyse();                    // Analyze with mDecompParams; false when one is running or nothing to analyse
    void setDecompParam(const std::string& name, const LLSD& value);
    void setViewOption(const std::string& option, bool on);
    void orbit(S32 dx, S32 dy);
    void zoomBy(S32 clicks);
    void setModelName(const std::string& name);   // the upload's name; a change needs a new quote (SL-4186)
    void setUploadOption(const std::string& option, bool on);  // upload_textures, upload_skin, upload_joints, lock_scale_if_joint_position
    void setImportScale(F32 scale);
    void applyPhysicsChoice(S32 combo_index, const std::string& file = std::string()); // From file: loads file as the physics
    void setLevel(S32 lod, S32 source, S32 triangles);  // source: LLModelPreview::eLoDMode

protected:
    friend class LLModelPreview;
    friend class LLMeshFilePicker;
    friend class LLPhysicsDecomp;
    friend class SSNewUIModelEngine;    // #703: the new interface's driver

    void        onDescriptionKeystroke(LLUICtrl*);

    static void     onImportScaleCommit(LLUICtrl*, void*);
    static void     onPelvisOffsetCommit(LLUICtrl*, void*);

    static void     onPreviewLODCommit(LLUICtrl*,void*);

    static void     onGenerateNormalsCommit(LLUICtrl*,void*);

    void toggleGenarateNormals();

    static void     onAutoFillCommit(LLUICtrl*,void*);

    void onLODParamCommit(S32 lod, bool enforce_tri_limit);
    void draw3dPreview();

    static void     onExplodeCommit(LLUICtrl*, void*);

    static void onPhysicsParamCommit(LLUICtrl* ctrl, void* userdata);
    static void onPhysicsStageExecute(LLUICtrl* ctrl, void* userdata);
    static void onCancel(LLUICtrl* ctrl, void* userdata);
    static void onPhysicsStageCancel(LLUICtrl* ctrl, void* userdata);

    static void onPhysicsBrowse(LLUICtrl* ctrl, void* userdata);
    static void onSelectUDPhysics(LLUICtrl* ctrl, void* userdata);
    static void onPhysicsUseLOD(LLUICtrl* ctrl, void* userdata);
    static void onSuffixStandardSelected(LLUICtrl* ctrl, void* userdata);

    void            draw();
    void            updateLoadStatus();     // the status line from the load state (draw() and pumpBulk())
    void            releaseModelPreview(); // lets go of mModelPreview (the picture first, then the floater's reference)
    std::string     modelStatusKey(U32 state) const; // a model error state's string name, unknown ones as a parse error

    void initDecompControls();

    // FIXME - this function and mStatusMessage have no visible effect, and the
    // actual status messages are managed by directly manipulation of
    // the UI element.
    void setStatusMessage(const std::string& msg);
    void addStringToLogTab(const std::string& str, bool flash);

    void setCtrlLoadFromFile(S32 lod);

    LLModelPreview* mModelPreview;

    LLPhysicsDecomp::decomp_params mDecompParams;
    LLPhysicsDecomp::decomp_params mDefaultDecompParams;

    S32             mLastMouseX;
    S32             mLastMouseY;
    LLRect          mPreviewRect;
    static S32      sUploadAmount;

    std::set<LLPointer<DecompRequest> > mCurRequest;
    std::string mStatusMessage;

    //use "disabled" as false by default
    std::map<std::string, bool> mViewOptionDisabled;

    //store which lod mode each LOD is using
    // See eLoDMode
    S32 mLODMode[4];

    LLMutex* mStatusLock;

    LLSD mModelPhysicsFee;

private:
    // #703: in bulk mode each fee request answers through its own observer, with its serial; only the latest
    // serial's answer is taken. Each observer goes once its answer (taken or dropped) has come back.
    U32 mBulkFeeSerial = 0;
    std::vector<std::pair<U32, std::unique_ptr<LLWholeModelFeeObserver>>> mBulkFeeAnswers;
    void dropBulkFeeAnswer(U32 serial);

    void onClickCalculateBtn();
    void onJointListSelection();

    void onLoDSourceCommit(S32 lod);

    void modelUpdated(bool calculate_visible);

    // Toggles between "Calculate weights & fee" and "Upload" buttons.
    void toggleCalculateButton();
    void toggleCalculateButton(bool visible);

    // resets display options of model preview to their defaults.
    void resetDisplayOptions();

    void resetUploadOptions();
    // #703: the root link (by label; empty: none picked) and the glTF images a material uploads, for the next quote and
    // upload
    void setUploadRoot(const std::string& label) { mUploadRoot = label; }
    void setLeftOutImages(const std::set<S32>& images) { mLeftOutImages = images; }
    void applyBulkCarried(const LLSD& settings, const bool lod_from_file[LLModel::LOD_HIGH + 1]);
    void clearLogTab();
    void prepareToLoadModel(S32 lod);

    void createSmoothComboBox(LLComboBox* combo_box, float min, float max);

    static std::string getBoundingBoxCubePath();
    typedef std::map<std::string, std::string> lod_sources_map_t;
    void fillLODSourceStatistics(lod_sources_map_t& lod_sources) const;

    LLUUID mDestinationFolderId;
    LLButton* mUploadBtn;
    LLButton* mCalculateBtn;
    LLViewerTextEditor* mUploadLogText;
    LLTabContainer* mTabContainer;

    S32         mAvatarTabIndex; // just to avoid any issues in case of xml changes
    std::string mSelectedJointName;

    joint_override_data_map_t mJointOverrides[LLModel::NUM_LODS];

    static LLModelUploadDriver* sUploadDriver;  // #703
    bool mBulkMode = false;
    bool mBulkUploadPending = false;    // an upload started in bulk mode has not reported back yet
    bool mBulkPermsRequested = false;   // the hidden uploader asked for upload permission this bulk session
    U32  mBulkProgressBatch = 0;
    std::string mUploadRoot;        // #703
    std::set<S32> mLeftOutImages;   // #703
    bool mUploadPermAnswered = false;   // onPermissionsReceived / setPermissonsErrorStatus came
    std::string mBaseTitle;
};

#endif  // LL_LLFLOATERMODELPREVIEW_H
