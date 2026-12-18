/**
 * @file fspanelface.h
 * @brief Consolidated materials/texture panel in the tools floater
 *
 * $LicenseInfo:firstyear=2001&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2010, Linden Research, Inc.
 * Copyright (C) 2024, Zi Ree@Second Life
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

#ifndef FS_FSPANELFACE_H
#define FS_FSPANELFACE_H

#include "v4color.h"
#include "llpanel.h"
#include "llgltfmaterial.h"
#include "llmaterial.h"
#include "llmaterialmgr.h"
#include "lltextureentry.h"
#include "llselectmgr.h"
#include "slfaceedit.h"

#include <memory>
#include <vector>

class LLButton;
class LLCheckBoxCtrl;
class LLColorSwatchCtrl;
class LLComboBox;
class LLInventoryItem;
class LLLineEditor;
class LLRadioGroup;
class LLSpinCtrl;
class LLTextBox;
class LLTextureCtrl;
class LLUICtrl;
class LLViewerObject;
class LLFloater;
class LLMaterialID;
class LLMediaCtrl;
class LLMenuButton;

class PBRPickerAgentListener;
class PBRPickerObjectListener;

class LLTabContainer;

//
// main class
//

class FSPanelFace : public LLPanel
{
public:
    FSPanelFace();
    virtual ~FSPanelFace();

    virtual bool postBuild();

    void refresh();
    void refreshMedia();
    void unloadMedia();
    void changePrecision(S32 decimal_precision);    // <FS:CR> Adjustable decimal precision

    static void onMaterialOverrideReceived(const LLUUID& object_id, S32 side);

    /*virtual*/ void onVisibilityChange(bool new_visibility);
    /*virtual*/ void draw();

    LLMaterialPtr createDefaultMaterial(LLMaterialPtr current_material);

    LLRender::eTexIndex getTextureChannelToEdit();
    LLRender::eTexIndex getTextureDropChannel();

    LLGLTFMaterial::TextureInfo getPBRDropChannel();

protected:
    void navigateToTitleMedia(const std::string url);
    bool selectedMediaEditable();
    void clearMediaSettings();
    void updateMediaSettings();
    void updateMediaTitle();

    bool isMediaTexSelected();

    void getState();

    void sendTexture();         // applies and sends texture
    void sendTextureInfo();     // applies and sends texture scale, offset, etc.
    void sendColor();           // applies and sends color
    void sendAlpha();           // applies and sends transparency
    void sendBump(U32 bumpiness);               // applies and sends bump map
    void sendTexGen();              // applies and sends bump map
    void sendShiny(U32 shininess);          // applies and sends shininess
    void sendFullbright();      // applies and sends full bright
    void sendGlow();
    void alignTextureLayer();

    void updateCopyTexButton();

    // #729: read-only display for objects the agent cannot modify
    void restoreReadOnlyDisabledCtrls();
    void applyReadOnlyView(bool read_only);

    //
    // UI Callbacks
    //

    // common controls and parameters for Blinn-Phong and PBR
    void onCopyFaces();     // <FS> Extended copy & paste buttons
    void onPasteFaces();
    void onCommitHideWater();
    void onCommitGlow();
    void onCommitRepeatsPerMeter();

    // Blinn-Phong alpha parameters
    void onCommitAlpha();
    void onCommitAlphaMode();
    void onCommitMaterialMaskCutoff();
    void onCommitFullbright();

    // Blinn-Phong texture transforms and controls
    void onCommitTexGen();
    void onCommitPlanarAlign();
    void onCommitBump();
    void onCommitShiny();
    void onCommitTextureScaleX();
    void onCommitTextureScaleY();
    void onCommitTextureOffsetX();
    void onCommitTextureOffsetY();
    void onCommitTextureRot();
    void onCommitMaterialBumpyScaleX();
    void onCommitMaterialBumpyScaleY();
    void onCommitMaterialBumpyOffsetX();
    void onCommitMaterialBumpyOffsetY();
    void onCommitMaterialBumpyRot();
    void onCommitMaterialShinyScaleX();
    void onCommitMaterialShinyScaleY();
    void onCommitMaterialShinyOffsetX();
    void onCommitMaterialShinyOffsetY();
    void onCommitMaterialShinyRot();
    void onCommitMaterialGloss();
    void onCommitMaterialEnv();

    // Blinn-Phong Diffuse tint color swatch
    void onCommitColor();
    void syncBlinnPhongTintToPbr(); // #516
    void syncPbrTintToBlinnPhong(); // #516
    void onCancelBaseTintPbr();     // #516
    bool mSyncingTints = false;     // #516: a select/cancel handler is running; do not mirror the swatch
    void onSelectBaseTintPbr();     // #516
    void onCancelColor();
    void onSelectColor();

    // Blinn-Phong Diffuse texture swatch
    void onSelectTexture();
    void onCommitTexture();
    void onCancelTexture();
    bool onDragTexture(const LLUICtrl* texture_ctrl, LLInventoryItem* item);  // this function is to return true if the drag should succeed.
    void onCloseTexturePicker();

    // Blinn-Phong Normal texture swatch
    void onCommitNormalTexture();
    void onCancelNormalTexture();

    // Blinn-Phong Specular texture swatch
    void onCommitSpecularTexture();
    void onCancelSpecularTexture();

    // Blinn-Phong Specular tint color swatch
    void onCommitShinyColor();
    void onCancelShinyColor();
    void onSelectShinyColor();

    // Texture alignment and maps synchronization
    void onClickAutoFix();
    void onAlignTexture();
    void onClickMapsSync();

    /*
     * Checks whether the selected texture from the LLFloaterTexturePicker can be applied to the currently selected object.
     * If agent selects texture which is not allowed to be applied for the currently selected object,
     * all controls of the floater texture picker which allow to apply the texture will be disabled.
     */
    void onTextureSelectionChanged(LLTextureCtrl* texture_ctrl);

    // Media
    void onClickBtnEditMedia();
    void onClickBtnDeleteMedia();
    void onClickBtnAddMedia();

    void alignMaterialsProperties();

    //
    // PBR
    //

    // PBR Material
    void onCommitPbr();
    void onCancelPbr();
    void onSelectPbr();
    bool onDragPbr(LLInventoryItem* item);  // this function is to return true if the drag should succeed.

    void onPbrSelectionChanged(LLInventoryItem* itemp);
    void onClickBtnSavePBR();
    void onClickBtnCopyPBRToBP();

    void updatePBROverrideDisplay();

    // PBR texture maps
    void onCommitPbr(const LLUICtrl* pbr_ctrl);
    void onCancelPbr(const LLUICtrl* pbr_ctrl);
    void onSelectPbr(const LLUICtrl* pbr_ctrl);

    void getGLTFMaterial(LLGLTFMaterial* mat);

    //
    // other
    //

    bool deleteMediaConfirm(const LLSD& notification, const LLSD& response);
    bool multipleFacesSelectedConfirm(const LLSD& notification, const LLSD& response);

    // Make UI reflect state of currently selected material (refresh)
    // and UI mode (e.g. editing normal map v diffuse map)
    //
    // @param force_set_values forces spinners to set value even if they are focused
    void updateUI(bool force_set_values = false);

    // Convenience func to determine if all faces in selection have
    // identical planar texgen settings during edits
    //
    bool isIdenticalPlanarTexgen();

    // Callback funcs for individual controls
    //
    static void syncRepeatX(FSPanelFace* self, F32 scaleU);
    static void syncRepeatY(FSPanelFace* self, F32 scaleV);
    static void syncOffsetX(FSPanelFace* self, F32 offsetU);
    static void syncOffsetY(FSPanelFace* self, F32 offsetV);
    static void syncMaterialRot(FSPanelFace* self, F32 rot, int te = -1);

    // unify all GLTF spinners with no switching around required -Zi
    void onCommitGLTFUVSpinner(LLUICtrl* ctrl, const LLSD& user_data);

    void onClickBtnSelectSameTexture(const LLUICtrl* ctrl, const LLSD& user_data);  // Find all faces with same texture
    void onShowFindAllButton(LLUICtrl* ctrl, const LLSD& user_data);    // Find all faces with same texture
    void onHideFindAllButton(LLUICtrl* ctrl, const LLSD& user_data);    // Find all faces with same texture

public: // needs to be accessible to selection manager
    void onCopyColor(); // records all selected faces
    void onPasteColor(); // to specific face
    void onPasteColor(LLViewerObject* objectp, S32 te); // to specific face
    void onCopyTexture();
    void onPasteTexture();
    void onPasteTexture(LLViewerObject* objectp, S32 te);

protected:
    bool validateInventoryItem(const LLSD& te, const std::string& prefix);
    bool validatePasteTexture();

protected:
    //
    // Constant definitions for tabs and combo boxes
    // Must match the commbobox definitions in panel_tools_texture.xml  // Not anymore -Zi
    //
    static constexpr S32 MATMEDIA_MATERIAL = 0;             // Material
    static constexpr S32 MATMEDIA_PBR = 1;                  // PBR
    static constexpr S32 MATMEDIA_MEDIA = 2;                // Media

    static constexpr S32 BUMPY_TEXTURE = 18;                // use supplied normal map   (index of "Use Texture" in combo box)
    static constexpr S32 SHINY_TEXTURE = 4;                 // use supplied specular map (index of "Use Texture" in combo box)

public:
    // public because ... functors? -Zi
    void onCommitFlip(const LLSD& user_data);

    // Blinn-Phong texture transforms and controls
    // public because ... functors? -Zi
    LLSpinCtrl* mCtrlTexScaleU;
    LLSpinCtrl* mCtrlTexScaleV;
    LLSpinCtrl* mCtrlBumpyScaleU;
    LLSpinCtrl* mCtrlBumpyScaleV;
    LLSpinCtrl* mCtrlShinyScaleU;
    LLSpinCtrl* mCtrlShinyScaleV;
    LLSpinCtrl* mCtrlTexOffsetU;
    LLSpinCtrl* mCtrlTexOffsetV;
    LLSpinCtrl* mCtrlBumpyOffsetU;
    LLSpinCtrl* mCtrlBumpyOffsetV;
    LLSpinCtrl* mCtrlShinyOffsetU;
    LLSpinCtrl* mCtrlShinyOffsetV;
    LLSpinCtrl* mCtrlTexRot;
    LLSpinCtrl* mCtrlBumpyRot;
    LLSpinCtrl* mCtrlShinyRot;

    // Blinn-Phong texture transforms and controls
    // public to give functors access -Zi
    LLComboBox* mComboTexGen;
    LLCheckBoxCtrl* mCheckPlanarAlign;

    // Tab controls
    // public to give functors access -Zi
    LLTabContainer* mTabsMatChannel;
    void onMatTabChange();
    void updateGLTFMaterialPreview(bool visible);
    void onMatChannelTabChange();
    void onPBRChannelTabChange();

private:
    bool isAlpha() { return mIsAlpha; }
    SLFaceEdit::Placement placementFromCtrls();

    // Update visibility of controls to match current UI mode
    // (e.g. materials vs media editing)
    //
    // Do NOT call updateUI from within this function.
    //
    void updateVisibility(LLViewerObject* objectp = nullptr);

    // Convenience funcs to keep the visual flack to a minimum
    //
    LLUUID  getCurrentNormalMap() const;
    LLUUID  getCurrentSpecularMap() const;
    U32     getCurrentShininess();
    U32     getCurrentBumpiness();
    U8      getCurrentDiffuseAlphaMode();
    U8      getCurrentAlphaMaskCutoff();
    U8      getCurrentEnvIntensity();
    U8      getCurrentGlossiness();
    F32     getCurrentBumpyRot();
    F32     getCurrentBumpyScaleU();
    F32     getCurrentBumpyScaleV();
    F32     getCurrentBumpyOffsetU();
    F32     getCurrentBumpyOffsetV();
    F32     getCurrentShinyRot();
    F32     getCurrentShinyScaleU();
    F32     getCurrentShinyScaleV();
    F32     getCurrentShinyOffsetU();
    F32     getCurrentShinyOffsetV();

    // <FS:Zi> map tab states to various values
    // TODO: should be done with tab-change signals and flags, really
    S32     getCurrentMaterialType() const;
    LLRender::eTexIndex getCurrentMatChannel() const;
    LLRender::eTexIndex getCurrentPBRChannel() const;
    LLGLTFMaterial::TextureInfo getCurrentPBRType(LLRender::eTexIndex pbr_channel) const;

    void    selectMaterialType(S32 material_type);
    void    selectMatChannel(LLRender::eTexIndex mat_channel);
    void    selectPBRChannel(LLRender::eTexIndex pbr_channel);

    F32     getCurrentTextureRot();
    F32     getCurrentTextureScaleU();
    F32     getCurrentTextureScaleV();
    F32     getCurrentTextureOffsetU();
    F32     getCurrentTextureOffsetV();

    //
    // Build tool controls
    //

    // private Tab controls
    LLTabContainer*     mTabsPBRMatMedia;
    LLTabContainer*     mTabsPBRChannel;
    bool                mSetChannelTab = false;
    S32                 mLastMaterialType = -1;

    // common controls and parameters for Blinn-Phong and PBR
    LLButton*           mBtnCopyFaces;
    LLButton*           mBtnPasteFaces;
    LLSpinCtrl*         mCtrlGlow;
    LLSpinCtrl*         mCtrlRpt;

    // Blinn-Phong alpha parameters
    LLSpinCtrl*         mCtrlColorTransp;       // transparency = 1 - alpha
    LLView*             mColorTransPercent;
    LLTextBox*          mLabelAlphaMode;
    LLComboBox*         mComboAlphaMode;
    LLSpinCtrl*         mCtrlMaskCutoff;
    LLTextBox*          mAlphaBlendHint = nullptr;   // upload alpha rules: shown while Blend is picked
    LLCheckBoxCtrl*     mCheckFullbright;
    LLCheckBoxCtrl*     mCheckHideWater;

    // private Blinn-Phong texture transforms and controls
    LLView*             mLabelBumpiness;
    LLComboBox*         mComboBumpiness;
    LLView*             mLabelShininess;
    LLComboBox*         mComboShininess;
    // others are above in the public section
    LLSpinCtrl*         mCtrlGlossiness;
    LLSpinCtrl*         mCtrlEnvironment;

    // Blinn-Phong Diffuse tint color swatch
    LLColorSwatchCtrl*  mColorSwatch;

    // Blinn-Phong Diffuse texture swatch
    LLTextureCtrl*      mTextureCtrl;

    // Blinn-Phong Normal texture swatch
    LLTextureCtrl*      mBumpyTextureCtrl;

    // Blinn-Phong Specular texture swatch
    LLTextureCtrl*      mShinyTextureCtrl;

    // Blinn-Phong Specular tint color swatch
    LLColorSwatchCtrl*  mShinyColorSwatch;

    // Texture alignment and maps synchronization
    LLButton*           mBtnAlignMedia;
    LLButton*           mBtnAlignTextures;
    LLCheckBoxCtrl*     mCheckSyncMaterials;

    // Media
    LLButton*           mBtnDeleteMedia;
    LLButton*           mBtnAddMedia;
    LLMediaCtrl*        mTitleMedia;
    LLTextBox*          mTitleMediaText;

    // PBR
    LLTextureCtrl*      mMaterialCtrlPBR;
    LLColorSwatchCtrl*  mBaseTintPBR;
    LLTextureCtrl*      mBaseTexturePBR;
    LLTextureCtrl*      mNormalTexturePBR;
    LLTextureCtrl*      mORMTexturePBR;
    LLTextureCtrl*      mEmissiveTexturePBR;
    LLColorSwatchCtrl*  mEmissiveTintPBR;
    LLCheckBoxCtrl*     mCheckDoubleSidedPBR;
    LLSpinCtrl*         mAlphaPBR;
    LLTextBox*          mLabelAlphaModePBR;
    LLComboBox*         mAlphaModePBR;
    LLSpinCtrl*         mMaskCutoffPBR;
    LLSpinCtrl*         mMetallicFactorPBR;
    LLSpinCtrl*         mRoughnessFactorPBR;
    LLButton*           mBtnSavePBR;
    LLButton*           mBtnPBRToBP;

    struct
    {
        std::array<LLUUID, LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT> mMap;
        LLColor4 mBaseColorTint;
        F32 mMetallic;
        F32 mRoughness;
        LLColor4 mEmissiveTint;
        LLGLTFMaterial::AlphaMode mAlphaMode;
        F32 mAlphaCutoff;
        bool mDoubleSided;
    } mPBRBaseMaterialParams;

    // Dirty flags - taken from llmaterialeditor.cpp ... LL please put this in a .h! -Zi
    U32 mUnsavedChanges; // flags to indicate individual changed parameters
    U32 mRevertedChanges; // flags to indicate individual reverted parameters

    // Update vis and enabling of specific subsets of controls based on material params
    // (e.g. hide the spec controls if no spec texture is applied)
    //
    void updateShinyControls(bool is_setting_texture = false, bool mess_with_combobox = false);
    void updateBumpyControls(bool is_setting_texture = false, bool mess_with_combobox = false);
    void updateAlphaControls();
    std::vector<LLHandle<LLView>> mReadOnlyDisabledCtrls;
    void updateUIGLTF(LLViewerObject* objectp, bool& has_pbr_material, bool& has_faces_without_pbr, bool force_set_values);

    void setMaterialOverridesFromSelection();

    bool mIsAlpha;
    bool mExcludeWater;

    LLSD mClipboardParams;

    LLSD mMediaSettings;
    bool mNeedMediaTitle;

    class Selection
    {
    public:
        void connect();

        // Returns true if the selected objects or sides have changed since
        // this was last called, and no object update is pending
        bool update();

        // Prevents update() returning true until the provided object is
        // updated. Necessary to prevent controls updating when the mouse is
        // held down.
        void setDirty() { mChanged = true; };

        // Callbacks
        void onSelectionChanged() { mNeedsSelectionCheck = true; }
        void onSelectedObjectUpdated(const LLUUID &object_id, S32 side);

    protected:
        bool compareSelection();

        bool mChanged = false;

        boost::signals2::scoped_connection mSelectConnection;
        bool mNeedsSelectionCheck = true;
        S32 mSelectedObjectCount = 0;
        S32 mSelectedTECount = 0;
        LLUUID mSelectedObjectID;
        S32 mLastSelectedSide = -1;
    };

    static Selection sMaterialOverrideSelection;

    std::unique_ptr<PBRPickerAgentListener> mAgentInventoryListener;
    std::unique_ptr<PBRPickerObjectListener> mVOInventoryListener;

public:
    // The helpers live in the face model (slfaceedit.h); the panel's material edits pass its own reading of the
    // diffuse texture's alpha, as they always did.
    using LLSelectedTE = SLFaceEdit::SelectedTE;

#define FS_DEF_EDIT_MAT_STATE(DataType, MaterialMemberFunc)                                                            \
    static void MaterialMemberFunc(FSPanelFace* p, DataType data, int te = -1, const LLUUID& only_for_object_id = LLUUID()) \
    {                                                                                                                  \
        SLFaceEdit::SelectedTEMaterial::MaterialMemberFunc(p->isAlpha(), data, te, only_for_object_id);                 \
    }

    class LLSelectedTEMaterial : public SLFaceEdit::SelectedTEMaterial
    {
    public:
        static void selectionNormalScaleAutofit(FSPanelFace* p, F32 repeats_per_meter)
        {
            SLFaceEdit::SelectedTEMaterial::selectionNormalScaleAutofit(p->isAlpha(), repeats_per_meter);
        }
        static void selectionSpecularScaleAutofit(FSPanelFace* p, F32 repeats_per_meter)
        {
            SLFaceEdit::SelectedTEMaterial::selectionSpecularScaleAutofit(p->isAlpha(), repeats_per_meter);
        }

        FS_DEF_EDIT_MAT_STATE(U8, setDiffuseAlphaMode);
        FS_DEF_EDIT_MAT_STATE(U8, setAlphaMaskCutoff);

        FS_DEF_EDIT_MAT_STATE(F32, setNormalOffsetX);
        FS_DEF_EDIT_MAT_STATE(F32, setNormalOffsetY);
        FS_DEF_EDIT_MAT_STATE(F32, setNormalRepeatX);
        FS_DEF_EDIT_MAT_STATE(F32, setNormalRepeatY);
        FS_DEF_EDIT_MAT_STATE(F32, setNormalRotation);

        FS_DEF_EDIT_MAT_STATE(F32, setSpecularOffsetX);
        FS_DEF_EDIT_MAT_STATE(F32, setSpecularOffsetY);
        FS_DEF_EDIT_MAT_STATE(F32, setSpecularRepeatX);
        FS_DEF_EDIT_MAT_STATE(F32, setSpecularRepeatY);
        FS_DEF_EDIT_MAT_STATE(F32, setSpecularRotation);

        FS_DEF_EDIT_MAT_STATE(U8, setEnvironmentIntensity);
        FS_DEF_EDIT_MAT_STATE(U8, setSpecularLightExponent);

        FS_DEF_EDIT_MAT_STATE(const LLUUID&, setNormalID);
        FS_DEF_EDIT_MAT_STATE(const LLUUID&, setSpecularID);
        FS_DEF_EDIT_MAT_STATE(const LLColor4U&, setSpecularLightColor);
    };

#undef FS_DEF_EDIT_MAT_STATE
};

#endif
