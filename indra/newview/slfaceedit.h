// #703 The face model (decision 29, one model for classic Edit's texture panel and the new interface's Edit window):
// surface, Blinn-Phong maps, placement and media of the selected faces, read and sent the way classic's FSPanelFace
// does. The material edits keep classic's alpha-mode handling; isAlpha is the caller's reading of the diffuse texture
// (FSPanelFace::isAlpha, or State::isAlpha), as the panel's own edits used it. The PBR side sends the material, its
// overrides and its placement as classic does, and the Blinn-Phong preview is the world's own switch (LLSelectMgr's
// hideGLTFMaterial / showGLTFMaterial).
#pragma once

#include "llgltfmaterial.h"
#include "llmaterial.h"
#include "llmaterialmgr.h"
#include "llrender.h"
#include "llselectmgr.h"
#include "lltextureentry.h"
#include "lluuid.h"
#include "slbuildrules.h"
#include "stdtypes.h"
#include "v4color.h"

#include <functional>

class LLFace;
class LLInventoryItem;
class LLViewerObject;

template<typename DataType, typename SetValueType, void (LLMaterial::*MaterialEditFunc)(SetValueType data)>
class SLMaterialEditFunctor
{
public:
    SLMaterialEditFunctor(const DataType& data) : _data(data) {}
    virtual ~SLMaterialEditFunctor() {}
    virtual void apply(LLMaterialPtr& material) { (material->*(MaterialEditFunc))(_data); }
    DataType _data;
};

class SLFaceEdit
{
public:
    static LLMaterialPtr defaultMaterial(LLMaterialPtr current_material, bool is_alpha);

    template<typename DataType, typename SetValueType, void (LLMaterial::*MaterialEditFunc)(SetValueType data)>
    static void edit(bool is_alpha, DataType data, int te = -1, const LLUUID& only_for_object_id = LLUUID())
    {
        SLMaterialEditFunctor<DataType, SetValueType, MaterialEditFunc> edit(data);
        struct SelectedTEEditMaterial : public LLSelectedTEMaterialFunctor
        {
            SelectedTEEditMaterial(bool alpha, SLMaterialEditFunctor<DataType, SetValueType, MaterialEditFunc>* editp,
                                   const LLUUID& only_for_object_id)
                : _alpha(alpha), _edit(editp), _only_for_object_id(only_for_object_id)
            {
            }
            virtual ~SelectedTEEditMaterial() {}
            virtual LLMaterialPtr apply(LLViewerObject* object, S32 face, LLTextureEntry* tep, LLMaterialPtr& current_material)
            {
                if (_edit && (_only_for_object_id.isNull() || _only_for_object_id == object->getID()))
                {
                    LLMaterialPtr new_material = SLFaceEdit::defaultMaterial(current_material, _alpha);
                    llassert_always(new_material);

                    bool is_alpha_face = object->isImageAlphaBlended(face);
                    U8   original_default_alpha_mode =
                        is_alpha_face ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND : LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
                    U8 default_alpha_mode = original_default_alpha_mode;
                    if (!current_material.isNull())
                    {
                        default_alpha_mode = current_material->getDiffuseAlphaMode();
                    }
                    new_material->setDiffuseAlphaMode(default_alpha_mode);

                    _edit->apply(new_material);

                    U32    new_alpha_mode    = new_material->getDiffuseAlphaMode();
                    LLUUID new_normal_map_id = new_material->getNormalID();
                    LLUUID new_spec_map_id   = new_material->getSpecularID();

                    if ((new_alpha_mode == LLMaterial::DIFFUSE_ALPHA_MODE_BLEND) && !is_alpha_face)
                    {
                        new_alpha_mode = LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
                        new_material->setDiffuseAlphaMode(LLMaterial::DIFFUSE_ALPHA_MODE_NONE);
                    }

                    bool is_default_blend_mode = (new_alpha_mode == original_default_alpha_mode);
                    bool is_need_material = !is_default_blend_mode || !new_normal_map_id.isNull() || !new_spec_map_id.isNull();

                    if (!is_need_material)
                    {
                        LL_DEBUGS("Materials") << "Removing material from object " << object->getID() << " face " << face << LL_ENDL;
                        LLMaterialMgr::getInstance()->remove(object->getID(), face);
                        new_material = NULL;
                    }
                    else
                    {
                        LL_DEBUGS("Materials") << "Putting material on object " << object->getID() << " face " << face
                                               << ", material: " << new_material->asLLSD() << LL_ENDL;
                        LLMaterialMgr::getInstance()->put(object->getID(), face, *new_material);
                    }

                    object->setTEMaterialParams(face, new_material);
                    return new_material;
                }
                return NULL;
            }
            bool                                                         _alpha;
            SLMaterialEditFunctor<DataType, SetValueType, MaterialEditFunc>* _edit;
            const LLUUID&                                                _only_for_object_id;
        } editor(is_alpha, &edit, only_for_object_id);
        LLSelectMgr::getInstance()->selectionSetMaterialParams(&editor, te);
    }

    template<typename DataType, typename ReturnType, ReturnType (LLMaterial::*const MaterialGetFunc)() const>
    static void getTEMaterialValue(DataType& data_to_return, bool& identical, DataType default_value, bool has_tolerance = false,
                                   DataType tolerance = DataType())
    {
        DataType data_value = default_value;
        struct GetTEMaterialVal : public LLSelectedTEGetFunctor<DataType>
        {
            GetTEMaterialVal(DataType default_value) : _default(default_value) {}
            virtual ~GetTEMaterialVal() {}
            DataType get(LLViewerObject* object, S32 face)
            {
                DataType        ret = _default;
                LLTextureEntry* tep = object ? object->getTE(face) : NULL;
                if (tep)
                {
                    LLMaterialPtr material_ptr = tep->getMaterialParams();
                    if (!material_ptr.isNull())
                    {
                        ret = (material_ptr->*(MaterialGetFunc))();
                    }
                }
                return ret;
            }
            DataType _default;
        } GetFunc(default_value);
        identical      = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&GetFunc, data_value, has_tolerance, tolerance);
        data_to_return = data_value;
    }

    template<typename DataType, typename ReturnType, ReturnType (LLTextureEntry::*const TEGetFunc)() const>
    static void getTEValue(DataType& data_to_return, bool& identical, DataType default_value, bool has_tolerance = false,
                           DataType tolerance = DataType())
    {
        DataType data_value = default_value;
        struct GetTEVal : public LLSelectedTEGetFunctor<DataType>
        {
            GetTEVal(DataType default_value) : _default(default_value) {}
            virtual ~GetTEVal() {}
            DataType get(LLViewerObject* object, S32 face)
            {
                LLTextureEntry* tep = object ? object->getTE(face) : NULL;
                return tep ? ((tep->*(TEGetFunc))()) : _default;
            }
            DataType _default;
        } GetTEValFunc(default_value);
        identical      = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&GetTEValFunc, data_value, has_tolerance, tolerance);
        data_to_return = data_value;
    }

#define SL_DEF_GET_MAT_STATE(DataType, ReturnType, MaterialMemberFunc, DefaultValue, HasTolerance, Tolerance)                     \
    static void MaterialMemberFunc(DataType& data, bool& identical, bool has_tolerance = HasTolerance, DataType tolerance = Tolerance) \
    {                                                                                                                             \
        getTEMaterialValue<DataType, ReturnType, &LLMaterial::MaterialMemberFunc>(data, identical, DefaultValue, has_tolerance, tolerance); \
    }

#define SL_DEF_EDIT_MAT_STATE(DataType, ReturnType, MaterialMemberFunc)                                                  \
    static void MaterialMemberFunc(bool is_alpha, DataType data, int te = -1, const LLUUID& only_for_object_id = LLUUID()) \
    {                                                                                                                    \
        edit<DataType, ReturnType, &LLMaterial::MaterialMemberFunc>(is_alpha, data, te, only_for_object_id);              \
    }

#define SL_DEF_GET_TE_STATE(DataType, ReturnType, TexEntryMemberFunc, DefaultValue, HasTolerance, Tolerance)                       \
    static void TexEntryMemberFunc(DataType& data, bool& identical, bool has_tolerance = HasTolerance, DataType tolerance = Tolerance) \
    {                                                                                                                              \
        getTEValue<DataType, ReturnType, &LLTextureEntry::TexEntryMemberFunc>(data, identical, DefaultValue, has_tolerance, tolerance); \
    }

    class SelectedTEMaterial
    {
    public:
        static void getCurrent(LLMaterialPtr& material_ptr, bool& identical_material);
        static void getMaxSpecularRepeats(F32& repeats, bool& identical);
        static void getMaxNormalRepeats(F32& repeats, bool& identical);
        static void getCurrentDiffuseAlphaMode(U8& diffuse_alpha_mode, bool& identical);
        static void selectionNormalScaleAutofit(bool is_alpha, F32 repeats_per_meter);
        static void selectionSpecularScaleAutofit(bool is_alpha, F32 repeats_per_meter);

        SL_DEF_GET_MAT_STATE(LLUUID, const LLUUID&, getNormalID, LLUUID::null, false, LLUUID::null);
        SL_DEF_GET_MAT_STATE(LLUUID, const LLUUID&, getSpecularID, LLUUID::null, false, LLUUID::null);
        SL_DEF_GET_MAT_STATE(F32, F32, getSpecularRepeatX, 1.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getSpecularRepeatY, 1.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getSpecularOffsetX, 0.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getSpecularOffsetY, 0.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getSpecularRotation, 0.0f, true, 0.001f);

        SL_DEF_GET_MAT_STATE(F32, F32, getNormalRepeatX, 1.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getNormalRepeatY, 1.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getNormalOffsetX, 0.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getNormalOffsetY, 0.0f, true, 0.001f);
        SL_DEF_GET_MAT_STATE(F32, F32, getNormalRotation, 0.0f, true, 0.001f);

        SL_DEF_EDIT_MAT_STATE(U8, U8, setDiffuseAlphaMode);
        SL_DEF_EDIT_MAT_STATE(U8, U8, setAlphaMaskCutoff);

        SL_DEF_EDIT_MAT_STATE(F32, F32, setNormalOffsetX);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setNormalOffsetY);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setNormalRepeatX);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setNormalRepeatY);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setNormalRotation);

        SL_DEF_EDIT_MAT_STATE(F32, F32, setSpecularOffsetX);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setSpecularOffsetY);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setSpecularRepeatX);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setSpecularRepeatY);
        SL_DEF_EDIT_MAT_STATE(F32, F32, setSpecularRotation);

        SL_DEF_EDIT_MAT_STATE(U8, U8, setEnvironmentIntensity);
        SL_DEF_EDIT_MAT_STATE(U8, U8, setSpecularLightExponent);

        SL_DEF_EDIT_MAT_STATE(LLUUID, const LLUUID&, setNormalID);
        SL_DEF_EDIT_MAT_STATE(LLUUID, const LLUUID&, setSpecularID);
        SL_DEF_EDIT_MAT_STATE(LLColor4U, const LLColor4U&, setSpecularLightColor);
    };

    class SelectedTE
    {
    public:
        static void getFace(LLFace*& face_to_return, bool& identical_face);
        static void getImageFormat(LLPixelFormat& image_format_to_return, bool& identical_face, bool& missing_asset);
        static void getTexId(LLUUID& id, bool& identical);
        static void getObjectScaleS(F32& scale_s, bool& identical);
        static void getObjectScaleT(F32& scale_t, bool& identical);
        static void getMaxDiffuseRepeats(F32& repeats, bool& identical);

        SL_DEF_GET_TE_STATE(U8, U8, getBumpmap, 0, false, 0)
        SL_DEF_GET_TE_STATE(U8, U8, getShiny, 0, false, 0)
        SL_DEF_GET_TE_STATE(U8, U8, getFullbright, 0, false, 0)
        SL_DEF_GET_TE_STATE(F32, F32, getRotation, 0.0f, true, 0.001f)
        SL_DEF_GET_TE_STATE(F32, F32, getOffsetS, 0.0f, true, 0.001f)
        SL_DEF_GET_TE_STATE(F32, F32, getOffsetT, 0.0f, true, 0.001f)
        SL_DEF_GET_TE_STATE(F32, F32, getScaleS, 1.0f, true, 0.001f)
        SL_DEF_GET_TE_STATE(F32, F32, getScaleT, 1.0f, true, 0.001f)
        SL_DEF_GET_TE_STATE(F32, F32, getGlow, 0.0f, true, 0.001f)
        SL_DEF_GET_TE_STATE(LLTextureEntry::e_texgen, LLTextureEntry::e_texgen, getTexGen, LLTextureEntry::TEX_GEN_DEFAULT, false,
                            LLTextureEntry::TEX_GEN_DEFAULT)
        SL_DEF_GET_TE_STATE(LLColor4, const LLColor4&, getColor, LLColor4::white, false, LLColor4::black);
    };

#undef SL_DEF_GET_MAT_STATE
#undef SL_DEF_EDIT_MAT_STATE
#undef SL_DEF_GET_TE_STATE

    // A placement typed in classic's spinners: a field that is set is sent when it is not tentative, or always while
    // Align planar faces is on. Rotation is in degrees, as the spinner shows it.
    enum PlacementField { ScaleU, ScaleV, OffsetU, OffsetV, Rotation, PlacementFieldCount };
    struct Placement
    {
        bool set[PlacementFieldCount]       = {};
        bool tentative[PlacementFieldCount] = {};
        F32  value[PlacementFieldCount]     = {};
    };

    static bool setTexture(const LLUUID& item_or_asset_id, bool pbr);
    // A diffuse texture chosen in the picker (classic's onSelectTexture): the faces take Alpha blending for a texture
    // with alpha and None without, then the upload alpha defaults. Returns setTexture's result.
    static bool setPickedDiffuse(const LLUUID& item_or_asset_id);
    static bool dropAcceptable(LLInventoryItem* item);
    // Copy to Blinn: each face's PBR base colour and normal (tint, alpha mode, transforms) into its Blinn-Phong slots
    static void copyPbrToBlinnPhong();
    static void setBump(U32 bumpiness, const LLUUID& normal_map_id, const LLUUID& normal_item_id, bool is_alpha);
    static void setShiny(U32 shininess, const LLUUID& specular_map_id, const LLUUID& specular_item_id, bool is_alpha);
    static void setTexGen(S32 texgen_index);
    static void setFullbright(bool fullbright);
    static void setColour(const LLColor4& colour);
    static void setTransparency(F32 percent);
    static void setGlow(F32 glow);
    static void applyHideWater(bool is_alpha);
    static void setHideWater(bool hide, bool is_alpha);
    static void applyPlacement(const Placement& placement, bool planar_half, bool align_planar, bool is_alpha, bool send = true);
    static void alignLayer(LLRender::eTexIndex map, bool is_alpha);
    static void setRepeatsPerMeter(LLRender::eTexIndex map, F32 repeats_per_meter, bool synchronized, bool is_alpha);
    static void fitMediaToFace();
    static void removeMedia();

    static void saveColours();
    static void revertColours();
    static void saveShinyColours();
    static void revertShinyColours();
    static void saveTextures();
    static void revertTextures();

    static bool synchronized();
    static bool planarTexgen();
    static bool mediaSelected();
    static bool selectionIsAlpha(bool* missing_asset = nullptr);
    static bool syncTints(); // #516 "Sync tints": the Blinn-Phong tint and the PBR base colour tint follow each other

    // PBR. A field of the material's override is one of classic's dirty flags (llmaterialeditor.cpp's); classic's panel
    // collects the flags of what was edited or cancelled and sends them together, at most every 100 ms
    // (FSPanelFace::draw -> applyPbrOverrides). Transparency is the base colour's alpha and goes with PbrBaseColour, as
    // in classic.
    enum PbrField : U32
    {
        PbrBaseColour        = 1 << 0,
        PbrBaseTexture       = 1 << 1,
        PbrNormalTexture     = 1 << 2,
        PbrMetalRoughTexture = 1 << 3,
        PbrMetallic          = 1 << 4,
        PbrRoughness         = 1 << 5,
        PbrEmissive          = 1 << 6,
        PbrEmissiveTexture   = 1 << 7,
        PbrDoubleSided       = 1 << 8,
        PbrAlphaMode         = 1 << 9,
        PbrAlphaCutoff       = 1 << 10
    };

    // The material (an inventory item, or an asset id): false when the selection refused it (the caller re-reads).
    static bool setPbrMaterial(const LLUUID& item_or_asset_id);
    static void revertPbrMaterial();
    // Sends the `changed` fields of `values` and reverts the `reverted` ones to what the picker saved
    // (savePbrOverride), on every selected face that has a PBR material.
    static void applyPbrOverrides(LLGLTFMaterial* values, U32 changed, U32 reverted);
    // One field, sent at once. Value: textures an asset id; PbrBaseColour the sRGB tint with the material's alpha as
    // its alpha (classic's PBR "transparency" spinner holds that alpha, 1 = opaque); PbrEmissive the sRGB tint;
    // metallic, roughness and alpha cutoff a real; double sided a boolean; alpha mode "OPAQUE", "BLEND" or "MASK".
    static void setPbrOverride(PbrField field, const LLSD& value);
    static void revertPbrOverride(PbrField field);
    // What a picker opening saves for Cancel: `field` (classic passes its pending flags) set to `value` in each selected
    // face's saved override.
    static void savePbrOverride(U32 field, const LLSD& value);
    // A placement on one PBR map, or all four (GLTF_TEXTURE_INFO_COUNT). Rotation in degrees, as the spinner shows it.
    static void setPbrPlacement(LLGLTFMaterial::TextureInfo map, PlacementField field, F32 value);
    static void setPbrRepeatsPerMeter(LLGLTFMaterial::TextureInfo map, F32 repeats_per_meter);

    static void updateSelectedGLTFMaterials(std::function<void(LLGLTFMaterial*)> func);
    static void updateSelectedGLTFMaterialsWithScale(std::function<void(LLGLTFMaterial*, const F32, const F32)> func);
    static void updateGLTFTextureTransform(const LLGLTFMaterial::TextureInfo texture_info,
                                           std::function<void(LLGLTFMaterial::TextureTransform*)> edit);
    static void updateGLTFTextureTransformWithScale(const LLGLTFMaterial::TextureInfo texture_info,
                                                    std::function<void(LLGLTFMaterial::TextureTransform*, const F32, const F32)> edit);

    // Reset changed (the new interface's Edit window): snapshot() keeps each selected face as it is when the selection
    // is made; resetChanged() puts every selected face that differs back as it was (its texture entry, its Blinn-Phong
    // material and its PBR material with its override), sent as the revert functions above send.
    static void snapshot();
    static void resetChanged();

    // The Blinn-Phong preview: the selected faces show their Blinn-Phong fallback while their PBR material stays
    // applied. Blinn-Phong hides the PBR material, PBR shows it again.
    static void          setPreview(slbuild::Side side);
    static slbuild::Side previewing();
    static void          endPreview();
};
