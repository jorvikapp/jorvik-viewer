#include "llviewerprecompiledheaders.h"

#include "slfaceedit.h"

#include "llavatarappearancedefines.h"
#include "llface.h"
#include "llfloaterreg.h"
#include "llgltfmateriallist.h"
#include "llinventory.h"
#include "llmediaentry.h"
#include "llpixelformat.h"
#include "llpluginclassmedia.h"
#include "llsdutil.h"
#include "llprimitive.h"
#include "llviewerstats.h"
#include "sluploadalpha.h"
#include "slpbrtoblinn.h"
#include "lltooldraganddrop.h"
#include "llviewercontrol.h"
#include "llviewermedia.h"
#include "llviewerobject.h"
#include "llviewertexturelist.h"
#include "llvovolume.h"

LLMaterialPtr SLFaceEdit::defaultMaterial(LLMaterialPtr current_material, bool is_alpha)
{
    LLMaterialPtr new_material(current_material.notNull() ? new LLMaterial(current_material->asLLSD()) : new LLMaterial());
    llassert_always(new_material);
    new_material->setDiffuseAlphaMode(current_material.isNull()
                                          ? (is_alpha ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND : LLMaterial::DIFFUSE_ALPHA_MODE_NONE)
                                          : current_material->getDiffuseAlphaMode());
    return new_material;
}

namespace
{
struct SetTEFunctor : public LLSelectedTEFunctor
{
    SetTEFunctor(const SLFaceEdit::Placement& placement, bool planar_half, bool align_planar, bool is_alpha)
        : mPlacement(placement), mPlanarHalf(planar_half), mAlignPlanar(align_planar), mIsAlpha(is_alpha)
    {
    }

    bool send(SLFaceEdit::PlacementField field, F32& value) const
    {
        value = mPlacement.value[field];
        return mPlacement.set[field] && (!mPlacement.tentative[field] || mAlignPlanar);
    }

    virtual bool apply(LLViewerObject* object, S32 te)
    {
        llassert(object);
        using M = SLFaceEdit::SelectedTEMaterial;
        F32 value = 0.f;
        if (send(SLFaceEdit::ScaleU, value))
        {
            if (mPlanarHalf)
            {
                value *= 0.5f;
            }
            object->setTEScaleS(te, value);
            if (mAlignPlanar)
            {
                M::setNormalRepeatX(mIsAlpha, value, te, object->getID());
                M::setSpecularRepeatX(mIsAlpha, value, te, object->getID());
            }
        }
        if (send(SLFaceEdit::ScaleV, value))
        {
            if (mPlanarHalf)
            {
                value *= 0.5f;
            }
            object->setTEScaleT(te, value);
            if (mAlignPlanar)
            {
                M::setNormalRepeatY(mIsAlpha, value, te, object->getID());
                M::setSpecularRepeatY(mIsAlpha, value, te, object->getID());
            }
        }
        if (send(SLFaceEdit::OffsetU, value))
        {
            object->setTEOffsetS(te, value);
            if (mAlignPlanar)
            {
                M::setNormalOffsetX(mIsAlpha, value, te, object->getID());
                M::setSpecularOffsetX(mIsAlpha, value, te, object->getID());
            }
        }
        if (send(SLFaceEdit::OffsetV, value))
        {
            object->setTEOffsetT(te, value);
            if (mAlignPlanar)
            {
                M::setNormalOffsetY(mIsAlpha, value, te, object->getID());
                M::setSpecularOffsetY(mIsAlpha, value, te, object->getID());
            }
        }
        if (send(SLFaceEdit::Rotation, value))
        {
            value *= DEG_TO_RAD;
            object->setTERotation(te, value);
            if (mAlignPlanar)
            {
                M::setNormalRotation(mIsAlpha, value, te, object->getID());
                M::setSpecularRotation(mIsAlpha, value, te, object->getID());
            }
        }
        return true;
    }

    SLFaceEdit::Placement mPlacement;
    bool                  mPlanarHalf;
    bool                  mAlignPlanar;
    bool                  mIsAlpha;
};

struct SetAlignedTEFunctor : public LLSelectedTEFunctor
{
    SetAlignedTEFunctor(LLFace* center_face, const SetTEFunctor& fallback, bool is_alpha)
        : mCenterFace(center_face), mFallback(fallback), mIsAlpha(is_alpha)
    {
    }

    virtual bool apply(LLViewerObject* object, S32 te)
    {
        LLFace* facep = object->mDrawable->getFace(te);
        if (!facep)
        {
            return true;
        }
        if (facep->getViewerObject()->getVolume()->getNumVolumeFaces() <= te)
        {
            return true;
        }

        bool set_aligned = facep != mCenterFace;
        if (set_aligned)
        {
            LLVector2 uv_offset, uv_scale;
            F32       uv_rot;
            set_aligned = facep->calcAlignedPlanarTE(mCenterFace, &uv_offset, &uv_scale, &uv_rot);
            if (set_aligned)
            {
                using M = SLFaceEdit::SelectedTEMaterial;
                object->setTEOffset(te, uv_offset.mV[VX], uv_offset.mV[VY]);
                object->setTEScale(te, uv_scale.mV[VX], uv_scale.mV[VY]);
                object->setTERotation(te, uv_rot);

                M::setNormalRotation(mIsAlpha, uv_rot, te, object->getID());
                M::setSpecularRotation(mIsAlpha, uv_rot, te, object->getID());

                M::setNormalOffsetX(mIsAlpha, uv_offset.mV[VX], te, object->getID());
                M::setNormalOffsetY(mIsAlpha, uv_offset.mV[VY], te, object->getID());
                M::setNormalRepeatX(mIsAlpha, uv_scale.mV[VX], te, object->getID());
                M::setNormalRepeatY(mIsAlpha, uv_scale.mV[VY], te, object->getID());

                M::setSpecularOffsetX(mIsAlpha, uv_offset.mV[VX], te, object->getID());
                M::setSpecularOffsetY(mIsAlpha, uv_offset.mV[VY], te, object->getID());
                M::setSpecularRepeatX(mIsAlpha, uv_scale.mV[VX], te, object->getID());
                M::setSpecularRepeatY(mIsAlpha, uv_scale.mV[VY], te, object->getID());
            }

            S32       gltf_info_index = 0;
            LLVector2 gltf_offset, gltf_scale;
            F32       gltf_rot;
            if (facep->calcAlignedPlanarGLTF(mCenterFace, &gltf_offset, &gltf_scale, &gltf_rot, gltf_info_index))
            {
                LLGLTFMaterial        new_override;
                const LLTextureEntry* tep = object->getTE(te);
                if (tep && tep->getGLTFMaterialOverride())
                {
                    new_override = *tep->getGLTFMaterialOverride();
                }

                LLGLTFMaterial::TextureTransform& transform = new_override.mTextureTransform[gltf_info_index];
                transform.mOffset.set(gltf_offset.mV[0], gltf_offset.mV[1]);
                transform.mScale.set(gltf_scale.mV[0], gltf_scale.mV[1]);
                transform.mRotation = gltf_rot;

                LLGLTFMaterialList::queueModify(object, te, &new_override);
            }
        }
        if (!set_aligned)
        {
            SetTEFunctor setfunc(mFallback);
            setfunc.apply(object, te);
        }
        return true;
    }

    LLFace*      mCenterFace;
    SetTEFunctor mFallback;
    bool         mIsAlpha;
};

struct SetAlignedConcreteTEFunctor : public LLSelectedTEFunctor
{
    SetAlignedConcreteTEFunctor(LLFace* center_face, LLRender::eTexIndex map, bool is_alpha)
        : mChefFace(center_face), mMap(map), mIsAlpha(is_alpha)
    {
    }

    virtual bool apply(LLViewerObject* object, S32 te)
    {
        LLFace* facep = object->mDrawable->getFace(te);
        if (!facep)
        {
            return true;
        }
        if (facep->getViewerObject()->getVolume()->getNumVolumeFaces() <= te)
        {
            return true;
        }

        if (mChefFace != facep)
        {
            LLVector2 uv_offset, uv_scale;
            F32       uv_rot;
            if (facep->calcAlignedPlanarTE(mChefFace, &uv_offset, &uv_scale, &uv_rot, mMap))
            {
                using M = SLFaceEdit::SelectedTEMaterial;
                switch (mMap)
                {
                    case LLRender::DIFFUSE_MAP:
                        object->setTEOffset(te, uv_offset.mV[VX], uv_offset.mV[VY]);
                        object->setTEScale(te, uv_scale.mV[VX], uv_scale.mV[VY]);
                        object->setTERotation(te, uv_rot);
                        break;

                    case LLRender::NORMAL_MAP:
                        M::setNormalRotation(mIsAlpha, uv_rot, te, object->getID());
                        M::setNormalOffsetX(mIsAlpha, uv_offset.mV[VX], te, object->getID());
                        M::setNormalOffsetY(mIsAlpha, uv_offset.mV[VY], te, object->getID());
                        M::setNormalRepeatX(mIsAlpha, uv_scale.mV[VX], te, object->getID());
                        M::setNormalRepeatY(mIsAlpha, uv_scale.mV[VY], te, object->getID());
                        break;

                    case LLRender::SPECULAR_MAP:
                        M::setSpecularRotation(mIsAlpha, uv_rot, te, object->getID());
                        M::setSpecularOffsetX(mIsAlpha, uv_offset.mV[VX], te, object->getID());
                        M::setSpecularOffsetY(mIsAlpha, uv_offset.mV[VY], te, object->getID());
                        M::setSpecularRepeatX(mIsAlpha, uv_scale.mV[VX], te, object->getID());
                        M::setSpecularRepeatY(mIsAlpha, uv_scale.mV[VY], te, object->getID());
                        break;

                    default:
                        break;
                }
            }
        }
        return true;
    }

    LLFace*             mChefFace;
    LLRender::eTexIndex mMap;
    bool                mIsAlpha;
};

struct SendFunctor : public LLSelectedObjectFunctor
{
    virtual bool apply(LLViewerObject* object)
    {
        object->sendTEUpdate();
        return true;
    }
};

struct SetMediaFunctor : public LLSelectedTEFunctor
{
    virtual bool apply(LLViewerObject* object, S32 te)
    {
        viewer_media_t pMediaImpl;

        const LLTextureEntry& tep = *object->getTE(te);
        const LLMediaEntry*   mep = tep.hasMedia() ? tep.getMediaData() : NULL;
        if (mep)
        {
            pMediaImpl = LLViewerMedia::getInstance()->getMediaImplFromTextureID(mep->getMediaID());
        }

        if (pMediaImpl.isNull())
        {
            pMediaImpl = LLViewerMedia::getInstance()->getMediaImplFromTextureID(tep.getID());
        }

        if (pMediaImpl.notNull())
        {
            LLPluginClassMedia* media = pMediaImpl->getMediaPlugin();
            if (media)
            {
                S32 media_width    = media->getWidth();
                S32 media_height   = media->getHeight();
                S32 texture_width  = media->getTextureWidth();
                S32 texture_height = media->getTextureHeight();
                F32 scale_s        = (F32)media_width / (F32)texture_width;
                F32 scale_t        = (F32)media_height / (F32)texture_height;

                object->setTEScaleS(te, scale_s);
                object->setTEScaleT(te, scale_t);
                object->setTEOffsetS(te, -(1.0f - scale_s) / 2.0f);
                object->setTEOffsetT(te, -(1.0f - scale_t) / 2.0f);
            }
        }
        return true;
    }
};
} // namespace

bool SLFaceEdit::setTexture(const LLUUID& item_or_asset_id, bool pbr)
{
    return LLSelectMgr::getInstance()->selectionSetImage(item_or_asset_id, pbr);
}

bool SLFaceEdit::setPickedDiffuse(const LLUUID& item_or_asset_id)
{
    add(LLStatViewer::EDIT_TEXTURE, 1);
    const SLUploadAlpha::face_list_t faces_without_material = SLUploadAlpha::selectedFacesWithoutMaterial();
    const bool was_alpha = selectionIsAlpha(); // (classic's panel state from before the pick)
    saveTextures();
    const bool sent = setTexture(item_or_asset_id, false);

    LLPixelFormat image_format;
    bool identical_image_format = false;
    bool missing_asset = false;
    SelectedTE::getImageFormat(image_format, identical_image_format, missing_asset);
    if (!missing_asset) // (classic keeps its alpha box's value while the texture loads; the faces keep theirs here)
    {
        const bool alpha = image_format == LLPixelFormat::RGBA || image_format == LLPixelFormat::ALPHA;
        SelectedTEMaterial::setDiffuseAlphaMode(was_alpha, alpha ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND : LLMaterial::DIFFUSE_ALPHA_MODE_NONE);
    }
    SLUploadAlpha::applyFaceDefaultsForCurrentTextures(faces_without_material);
    return sent;
}

void SLFaceEdit::copyPbrToBlinnPhong()
{
    // the copy itself is shared with an uploaded model's first rez (Settings, Uploads, Also set Blinn-Phong)
    struct CopyFunctor : public LLSelectedTEFunctor
    {
        bool apply(LLViewerObject* objectp, S32 te) override
        {
            if (!objectp || !objectp->permModify()) return true;
            LLTextureEntry* tep = objectp->getTE(te);
            if (!tep) return true;
            const LLGLTFMaterial* mat = tep->getGLTFRenderMaterial();
            if (!mat) mat = tep->getGLTFMaterial();
            slpbr::copyToBlinnPhong(objectp, te, mat);
            return true;
        }
    } copy_func;
    LLObjectSelectionHandle selected_objects = LLSelectMgr::getInstance()->getSelection();
    selected_objects->applyToTEs(&copy_func);
    SendFunctor sendfunc;
    selected_objects->applyToObjects(&sendfunc);
}

bool SLFaceEdit::dropAcceptable(LLInventoryItem* item)
{
    for (LLObjectSelection::root_iterator iter = LLSelectMgr::getInstance()->getSelection()->root_begin();
         iter != LLSelectMgr::getInstance()->getSelection()->root_end(); iter++)
    {
        LLSelectNode*   node = *iter;
        LLViewerObject* obj  = node->getObject();
        if (!LLToolDragAndDrop::isInventoryDropAcceptable(obj, item))
        {
            return false;
        }
    }
    return true;
}

void SLFaceEdit::setBump(U32 bumpiness, const LLUUID& normal_map_id, const LLUUID& normal_item_id, bool is_alpha)
{
    U8 bump = (U8)bumpiness & TEM_BUMP_MASK;
    if (!normal_map_id.isNull())
    {
        bump = 0;
    }
    SelectedTEMaterial::setNormalID(is_alpha, normal_map_id);
    LLSelectMgr::getInstance()->selectionSetBumpmap(bump, normal_item_id);
}

void SLFaceEdit::setShiny(U32 shininess, const LLUUID& specular_map_id, const LLUUID& specular_item_id, bool is_alpha)
{
    U8 shiny = (U8)shininess & TEM_SHINY_MASK;
    if (!specular_map_id.isNull())
    {
        shiny = 0;
    }
    SelectedTEMaterial::setSpecularID(is_alpha, specular_map_id);
    LLSelectMgr::getInstance()->selectionSetShiny(shiny, specular_item_id);
}

void SLFaceEdit::setTexGen(S32 texgen_index)
{
    U8 tex_gen = (U8)texgen_index << TEM_TEX_GEN_SHIFT;
    LLSelectMgr::getInstance()->selectionSetTexGen(tex_gen);
}

void SLFaceEdit::setFullbright(bool fullbright)
{
    LLSelectMgr::getInstance()->selectionSetFullbright(fullbright ? TEM_FULLBRIGHT_MASK : 0);
}

void SLFaceEdit::setColour(const LLColor4& colour)
{
    LLSelectMgr::getInstance()->selectionSetColorOnly(colour);
}

void SLFaceEdit::setTransparency(F32 percent)
{
    LLSelectMgr::getInstance()->selectionSetAlphaOnly((100.0f - percent) / 100.0f);
}

void SLFaceEdit::setGlow(F32 glow)
{
    LLSelectMgr::getInstance()->selectionSetGlow(glow);
}

void SLFaceEdit::applyHideWater(bool is_alpha)
{
    LLSelectMgr::getInstance()->selectionSetAlphaOnly(1.f);
    LLSelectMgr::getInstance()->selectionSetImage(IMG_ALPHA_GRAD);
    SelectedTEMaterial::setDiffuseAlphaMode(is_alpha, LLMaterial::DIFFUSE_ALPHA_MODE_BLEND);
}

void SLFaceEdit::setHideWater(bool hide, bool is_alpha)
{
    if (hide)
    {
        setBump(0, LLUUID::null, LLUUID::null, is_alpha);
        setShiny(0, LLUUID::null, LLUUID::null, is_alpha);
        applyHideWater(is_alpha);
    }
    else
    {
        LLSelectMgr::getInstance()->selectionSetImage(DEFAULT_OBJECT_TEXTURE);
    }
}

void SLFaceEdit::applyPlacement(const Placement& placement, bool planar_half, bool align_planar, bool is_alpha, bool send)
{
    SetTEFunctor setfunc(placement, planar_half, align_planar, is_alpha);
    if (align_planar)
    {
        LLFace* last_face      = NULL;
        bool    identical_face = false;
        SelectedTE::getFace(last_face, identical_face);
        SetAlignedTEFunctor alignfunc(last_face, setfunc, is_alpha);
        LLSelectMgr::getInstance()->getSelection()->applyToTEs(&alignfunc);
    }
    else
    {
        LLSelectMgr::getInstance()->getSelection()->applyToTEs(&setfunc);
    }

    if (send)
    {
        SendFunctor sendfunc;
        LLSelectMgr::getInstance()->getSelection()->applyToObjects(&sendfunc);
    }
}

void SLFaceEdit::alignLayer(LLRender::eTexIndex map, bool is_alpha)
{
    LLFace* last_face      = NULL;
    bool    identical_face = false;
    SelectedTE::getFace(last_face, identical_face);
    SetAlignedConcreteTEFunctor setfunc(last_face, map, is_alpha);
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&setfunc);
}

void SLFaceEdit::setRepeatsPerMeter(LLRender::eTexIndex map, F32 repeats_per_meter, bool synchronized, bool is_alpha)
{
    if (synchronized)
    {
        LLSelectMgr::getInstance()->selectionTexScaleAutofit(repeats_per_meter);
        SelectedTEMaterial::selectionNormalScaleAutofit(is_alpha, repeats_per_meter);
        SelectedTEMaterial::selectionSpecularScaleAutofit(is_alpha, repeats_per_meter);
        return;
    }
    switch (map)
    {
        case LLRender::DIFFUSE_MAP:
            LLSelectMgr::getInstance()->selectionTexScaleAutofit(repeats_per_meter);
            break;
        case LLRender::NORMAL_MAP:
            SelectedTEMaterial::selectionNormalScaleAutofit(is_alpha, repeats_per_meter);
            break;
        case LLRender::SPECULAR_MAP:
            SelectedTEMaterial::selectionSpecularScaleAutofit(is_alpha, repeats_per_meter);
            break;
        default:
            break;
    }
}

void SLFaceEdit::fitMediaToFace()
{
    SetMediaFunctor setfunc;
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&setfunc);

    SendFunctor sendfunc;
    LLSelectMgr::getInstance()->getSelection()->applyToObjects(&sendfunc);
}

void SLFaceEdit::removeMedia()
{
    LLSelectMgr::getInstance()->selectionSetMedia(0, LLSD());
    if (LLFloaterReg::instanceVisible("media_settings"))
    {
        LLFloaterReg::hideInstance("media_settings");
    }
}

void SLFaceEdit::saveColours()
{
    LLSelectMgr::getInstance()->saveSelectedObjectColors();
}

void SLFaceEdit::revertColours()
{
    LLSelectMgr::getInstance()->selectionRevertColors();
}

void SLFaceEdit::saveShinyColours()
{
    LLSelectMgr::getInstance()->saveSelectedShinyColors();
}

void SLFaceEdit::revertShinyColours()
{
    LLSelectMgr::getInstance()->selectionRevertShinyColors();
}

void SLFaceEdit::saveTextures()
{
    LLSelectMgr::getInstance()->saveSelectedObjectTextures();
}

void SLFaceEdit::revertTextures()
{
    LLSelectMgr::getInstance()->selectionRevertTextures();
}

bool SLFaceEdit::synchronized()
{
    return gSavedSettings.getBOOL("SyncMaterialSettings");
}

bool SLFaceEdit::planarTexgen()
{
    LLTextureEntry::e_texgen selected_texgen  = LLTextureEntry::TEX_GEN_DEFAULT;
    bool                     identical_texgen = false;
    SelectedTE::getTexGen(selected_texgen, identical_texgen);
    return identical_texgen && selected_texgen == LLTextureEntry::TEX_GEN_PLANAR;
}

bool SLFaceEdit::mediaSelected()
{
    LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->getFirstNode();
    if (!node)
    {
        return false;
    }
    if (LLViewerObject* objectp = node->getObject())
    {
        S32 num_tes = llmin((S32)objectp->getNumTEs(), (S32)objectp->getNumFaces());
        for (S32 te = 0; te < num_tes; ++te)
        {
            if (node->isTESelected(te) && objectp->getTE(te) && objectp->getTE(te)->hasMedia())
            {
                return true;
            }
        }
    }
    return false;
}

bool SLFaceEdit::selectionIsAlpha(bool* missing_asset)
{
    LLPixelFormat image_format          = LLPixelFormat::RGB;
    bool          identical_image_format = false;
    bool          missing                = false;
    SelectedTE::getImageFormat(image_format, identical_image_format, missing);
    if (missing_asset)
    {
        *missing_asset = missing;
    }
    if (missing)
    {
        return true;
    }
    return image_format == LLPixelFormat::RGBA || image_format == LLPixelFormat::ALPHA;
}

void SLFaceEdit::SelectedTE::getFace(LLFace*& face_to_return, bool& identical_face)
{
    struct GetFace : public LLSelectedTEGetFunctor<LLFace*>
    {
        LLFace* get(LLViewerObject* object, S32 te) { return (object->mDrawable) ? object->mDrawable->getFace(te) : NULL; }
    } get_te_face_func;

    identical_face = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&get_te_face_func, face_to_return, false, (LLFace*)nullptr);
}

void SLFaceEdit::SelectedTE::getImageFormat(LLPixelFormat& image_format_to_return, bool& identical_face, bool& missing_asset)
{
    struct GetFormat : public LLSelectedTEFunctor
    {
        bool apply(LLViewerObject* object, S32 te_index) override
        {
            LLViewerTexture* image   = object ? object->getTEImage(te_index) : nullptr;
            LLPixelFormat    format  = LLPixelFormat::RGB;
            bool             missing = false;
            if (image)
            {
                format  = image->getPrimaryFormat();
                missing = image->isMissingAsset();
            }

            if (mFirstRun)
            {
                mFirstRun     = false;
                mImageFormat  = format;
                mMissingAsset = missing;
            }
            else
            {
                mIdentical &= (mImageFormat == format);
                mIdentical &= (mMissingAsset == missing);
            }
            return true;
        }
        LLPixelFormat mImageFormat  = LLPixelFormat::RGB;
        bool          mIdentical    = true;
        bool          mMissingAsset = false;
        bool          mFirstRun     = true;
    } func;
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&func);

    image_format_to_return = func.mImageFormat;
    identical_face         = func.mIdentical;
    missing_asset          = func.mMissingAsset;
}

void SLFaceEdit::SelectedTE::getTexId(LLUUID& id, bool& identical)
{
    struct GetTexId : public LLSelectedTEGetFunctor<LLUUID>
    {
        LLUUID get(LLViewerObject* object, S32 te_index)
        {
            LLTextureEntry* te = object->getTE(te_index);
            if (te && LLAvatarAppearanceDefines::LLAvatarAppearanceDictionary::isBakedImageId(te->getID()))
            {
                return te->getID();
            }

            LLUUID           id;
            LLViewerTexture* image = object->getTEImage(te_index);
            if (image)
            {
                id = image->getID();
            }

            if (!id.isNull() && LLViewerMedia::getInstance()->textureHasMedia(id))
            {
                if (te)
                {
                    LLViewerTexture* tex = te->getID().notNull() ? gTextureList.findImage(te->getID(), TEX_LIST_STANDARD) : NULL;
                    if (!tex)
                    {
                        tex = LLViewerFetchedTexture::sDefaultImagep;
                    }
                    if (tex)
                    {
                        id = tex->getID();
                    }
                }
            }
            return id;
        }
    } func;

    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&func, id);
}

void SLFaceEdit::SelectedTE::getObjectScaleS(F32& scale_s, bool& identical)
{
    struct GetObjectScaleS : public LLSelectedTEGetFunctor<F32>
    {
        F32 get(LLViewerObject* object, S32 face)
        {
            U32 s_axis = VX;
            U32 t_axis = VY;
            LLPrimitive::getTESTAxes(face, &s_axis, &t_axis);
            return object->getScale().mV[s_axis];
        }
    } scale_s_func;

    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&scale_s_func, scale_s);
}

void SLFaceEdit::SelectedTE::getObjectScaleT(F32& scale_t, bool& identical)
{
    struct GetObjectScaleT : public LLSelectedTEGetFunctor<F32>
    {
        F32 get(LLViewerObject* object, S32 face)
        {
            U32 s_axis = VX;
            U32 t_axis = VY;
            LLPrimitive::getTESTAxes(face, &s_axis, &t_axis);
            return object->getScale().mV[t_axis];
        }
    } scale_t_func;

    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&scale_t_func, scale_t);
}

void SLFaceEdit::SelectedTE::getMaxDiffuseRepeats(F32& repeats, bool& identical)
{
    struct GetMaxDiffuseRepeats : public LLSelectedTEGetFunctor<F32>
    {
        F32 get(LLViewerObject* object, S32 face)
        {
            U32 s_axis = VX;
            U32 t_axis = VY;
            LLPrimitive::getTESTAxes(face, &s_axis, &t_axis);
            F32 repeats_s = object->getTE(face)->mScaleS / object->getScale().mV[s_axis];
            F32 repeats_t = object->getTE(face)->mScaleT / object->getScale().mV[t_axis];
            return llmax(repeats_s, repeats_t);
        }
    } max_diff_repeats_func;

    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&max_diff_repeats_func, repeats);
}

void SLFaceEdit::SelectedTEMaterial::getCurrent(LLMaterialPtr& material_ptr, bool& identical_material)
{
    struct MaterialFunctor : public LLSelectedTEGetFunctor<LLMaterialPtr>
    {
        LLMaterialPtr get(LLViewerObject* object, S32 te_index) { return object->getTE(te_index)->getMaterialParams(); }
    } func;

    identical_material = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&func, material_ptr);
}

void SLFaceEdit::SelectedTEMaterial::getMaxSpecularRepeats(F32& repeats, bool& identical)
{
    struct GetMaxSpecRepeats : public LLSelectedTEGetFunctor<F32>
    {
        F32 get(LLViewerObject* object, S32 face)
        {
            LLMaterial* mat    = object->getTE(face)->getMaterialParams().get();
            U32         s_axis = VX;
            U32         t_axis = VY;
            LLPrimitive::getTESTAxes(face, &s_axis, &t_axis);
            F32 repeats_s = 1.0f;
            F32 repeats_t = 1.0f;
            if (mat)
            {
                mat->getSpecularRepeat(repeats_s, repeats_t);
                repeats_s /= object->getScale().mV[s_axis];
                repeats_t /= object->getScale().mV[t_axis];
            }
            return llmax(repeats_s, repeats_t);
        }
    } max_spec_repeats_func;

    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&max_spec_repeats_func, repeats);
}

void SLFaceEdit::SelectedTEMaterial::getMaxNormalRepeats(F32& repeats, bool& identical)
{
    struct GetMaxNormRepeats : public LLSelectedTEGetFunctor<F32>
    {
        F32 get(LLViewerObject* object, S32 face)
        {
            LLMaterial* mat    = object->getTE(face)->getMaterialParams().get();
            U32         s_axis = VX;
            U32         t_axis = VY;
            LLPrimitive::getTESTAxes(face, &s_axis, &t_axis);
            F32 repeats_s = 1.0f;
            F32 repeats_t = 1.0f;
            if (mat)
            {
                mat->getNormalRepeat(repeats_s, repeats_t);
                repeats_s /= object->getScale().mV[s_axis];
                repeats_t /= object->getScale().mV[t_axis];
            }
            return llmax(repeats_s, repeats_t);
        }
    } max_norm_repeats_func;

    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&max_norm_repeats_func, repeats);
}

void SLFaceEdit::SelectedTEMaterial::getCurrentDiffuseAlphaMode(U8& diffuse_alpha_mode, bool& identical)
{
    struct GetDiffuseAlphaMode : public LLSelectedTEGetFunctor<U8>
    {
        U8 get(LLViewerObject* object, S32 face)
        {
            LLTextureEntry* tep = object->getTE(face);
            if (tep)
            {
                LLMaterial* mat = tep->getMaterialParams().get();
                if (mat)
                {
                    return mat->getDiffuseAlphaMode();
                }
            }

            bool             has_alpha = false;
            LLViewerTexture* image     = object->getTEImage(face);
            if (image)
            {
                LLPixelFormat format = image->getPrimaryFormat();
                if (format == LLPixelFormat::RGBA || format == LLPixelFormat::ALPHA)
                {
                    has_alpha = true;
                }
            }
            return has_alpha ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND : LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
        }
    } get_diff_mode;
    identical = LLSelectMgr::getInstance()->getSelection()->getSelectedTEValue(&get_diff_mode, diffuse_alpha_mode);
}

void SLFaceEdit::SelectedTEMaterial::selectionNormalScaleAutofit(bool is_alpha, F32 repeats_per_meter)
{
    struct f : public LLSelectedTEFunctor
    {
        bool mIsAlpha;
        F32  mRepeatsPerMeter;
        f(bool alpha, F32 repeats) : mIsAlpha(alpha), mRepeatsPerMeter(repeats) {}
        bool apply(LLViewerObject* object, S32 te)
        {
            if (object->permModify())
            {
                U32 s_axis, t_axis;
                if (!LLPrimitive::getTESTAxes(te, &s_axis, &t_axis))
                    return true;

                F32 new_s = object->getScale().mV[s_axis] * mRepeatsPerMeter;
                F32 new_t = object->getScale().mV[t_axis] * mRepeatsPerMeter;

                setNormalRepeatX(mIsAlpha, new_s, te);
                setNormalRepeatY(mIsAlpha, new_t, te);
            }
            return true;
        }
    } setfunc(is_alpha, repeats_per_meter);
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&setfunc);
}

void SLFaceEdit::SelectedTEMaterial::selectionSpecularScaleAutofit(bool is_alpha, F32 repeats_per_meter)
{
    struct f : public LLSelectedTEFunctor
    {
        bool mIsAlpha;
        F32  mRepeatsPerMeter;
        f(bool alpha, F32 repeats) : mIsAlpha(alpha), mRepeatsPerMeter(repeats) {}
        bool apply(LLViewerObject* object, S32 te)
        {
            if (object->permModify())
            {
                U32 s_axis, t_axis;
                if (!LLPrimitive::getTESTAxes(te, &s_axis, &t_axis))
                    return true;

                F32 new_s = object->getScale().mV[s_axis] * mRepeatsPerMeter;
                F32 new_t = object->getScale().mV[t_axis] * mRepeatsPerMeter;

                setSpecularRepeatX(mIsAlpha, new_s, te);
                setSpecularRepeatY(mIsAlpha, new_t, te);
            }
            return true;
        }
    } setfunc(is_alpha, repeats_per_meter);
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&setfunc);
}


bool SLFaceEdit::syncTints()
{
    return gSavedSettings.getBOOL("SlipstreamSyncFaceColors");
}

namespace
{
//
// keep LLRenderMaterialOverrideFunctor in sync with llmaterialeditor.cpp just take out the
// reverting functionality of non texture and color related GLTF settings as it makes no
// real sense with all the texture controls visible for the material at all times.
// TODO: look at how to handle local textures, especially when saving materials
// - Would be nice if we had this in its own file so we could include it from both sides ... -Zi
//
class PbrOverrideFunctor : public LLSelectedNodeFunctor
{
public:
    PbrOverrideFunctor(
        LLGLTFMaterial* material_to_apply,
        U32 unsaved_changes,
        U32 reverted_changes
    )
    : mMaterialToApply(material_to_apply)
    , mUnsavedChanges(unsaved_changes)
    , mRevertedChanges(reverted_changes)
    {
    }

    virtual bool apply(LLSelectNode* nodep) override
    {
        LLViewerObject* objectp = nodep->getObject();
        if (!objectp || !objectp->permModify() || !objectp->getVolume())
        {
            LL_DEBUGS("APPLY_GLTF_CHANGES") << 10001 << " skipped object" << LL_ENDL;
            return false;
        }
        S32 num_tes = llmin((S32)objectp->getNumTEs(), (S32)objectp->getNumFaces()); // avatars have TEs but no faces
        LL_DEBUGS("APPLY_GLTF_CHANGES") << 10002 << " " << num_tes << LL_ENDL;

        // post override from given object and te to the simulator
        // requestData should have:
        //  object_id - UUID of LLViewerObject
        //  side - S32 index of texture entry
        //  gltf_json - String of GLTF json for override data

        for (S32 te = 0; te < num_tes; ++te)
        {
            if (!nodep->isTESelected(te))
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << 10003 << " skipping unselected te " << te << LL_ENDL;
                continue;
            }

            LL_DEBUGS("APPLY_GLTF_CHANGES") << 10004 << " te " << te << LL_ENDL;
            // Get material from object
            // Selection can cover multiple objects, and live editor is
            // supposed to overwrite changed values only
            LLTextureEntry* tep = objectp->getTE(te);

            if (tep->getGLTFMaterial() == nullptr
                && !(objectp->isGLTFMaterialHidden() && objectp->getRenderMaterialID(te).notNull()))
            {
                // overrides are not supposed to work or apply if
                // there is no base material to work from
                LL_DEBUGS("APPLY_GLTF_CHANGES") << 10004 << " skipping te with no base material " << te << LL_ENDL;
                continue;
            }

            LLPointer<LLGLTFMaterial> material = tep->getGLTFMaterialOverride();
            LL_DEBUGS("APPLY_GLTF_CHANGES") << "10004b" << " material is null? " << material.isNull() << LL_ENDL;
            // make a copy to not invalidate existing
            // material for multiple objects
            if (material.isNull())
            {
                // Start with a material override which does not make any changes
                material = new LLGLTFMaterial();
            }
            else
            {
                material = new LLGLTFMaterial(*material);
            }

            LLPointer<LLGLTFMaterial> revert_mat;
            if (nodep->mSavedGLTFOverrideMaterials.size() > te)
            {
                if (nodep->mSavedGLTFOverrideMaterials[te].notNull())
                {
                    revert_mat = nodep->mSavedGLTFOverrideMaterials[te];
                }
                else
                {
                    // mSavedGLTFOverrideMaterials[te] being present but null
                    // means we need to use a default value
                    revert_mat = new LLGLTFMaterial();
                }
            }
            // else can not revert at all

            // Override object's values with values from editor where appropriate
            if (mUnsavedChanges & SLFaceEdit::PbrBaseColour)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_BASE_COLOR_DIRTY" << LL_ENDL;
                material->setBaseColorFactor(mMaterialToApply->mBaseColor, true);
            }
            else if ((mRevertedChanges & SLFaceEdit::PbrBaseColour) && revert_mat.notNull())
            {
                material->setBaseColorFactor(revert_mat->mBaseColor, false);
            }

            if (mUnsavedChanges & SLFaceEdit::PbrBaseTexture)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_BASE_COLOR_TEX_DIRTY" << LL_ENDL;
                material->setBaseColorId(mMaterialToApply->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR], true);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrBaseTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }
            else if ((mRevertedChanges & SLFaceEdit::PbrBaseTexture) && revert_mat.notNull())
            {
                material->setBaseColorId(revert_mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR], false);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrBaseTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }

            if (mUnsavedChanges & SLFaceEdit::PbrNormalTexture)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_NORMAL_TEX_DIRTY" << LL_ENDL;
                material->setNormalId(mMaterialToApply->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL], true);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrNormalTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }
            else if ((mRevertedChanges & SLFaceEdit::PbrNormalTexture) && revert_mat.notNull())
            {
                material->setNormalId(revert_mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL], false);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrNormalTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }

            if (mUnsavedChanges & SLFaceEdit::PbrMetalRoughTexture)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_METALLIC_ROUGHTNESS_TEX_DIRTY" << LL_ENDL;
                material->setOcclusionRoughnessMetallicId(mMaterialToApply->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS], true);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrMetalRoughTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }
            else if ((mRevertedChanges & SLFaceEdit::PbrMetalRoughTexture) && revert_mat.notNull())
            {
                material->setOcclusionRoughnessMetallicId(revert_mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS], false);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrMetalRoughTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }

            if (mUnsavedChanges & SLFaceEdit::PbrMetallic)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_METALLIC_ROUGHTNESS_METALNESS_DIRTY" << LL_ENDL;
                material->setMetallicFactor(mMaterialToApply->mMetallicFactor, true);
            }

            if (mUnsavedChanges & SLFaceEdit::PbrRoughness)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_METALLIC_ROUGHTNESS_ROUGHNESS_DIRTY" << LL_ENDL;
                material->setRoughnessFactor(mMaterialToApply->mRoughnessFactor, true);
            }

            if (mUnsavedChanges & SLFaceEdit::PbrEmissive)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_EMISIVE_COLOR_DIRTY" << LL_ENDL;
                material->setEmissiveColorFactor(LLColor3(mMaterialToApply->mEmissiveColor), true);
            }
            else if ((mRevertedChanges & SLFaceEdit::PbrEmissive) && revert_mat.notNull())
            {
                material->setEmissiveColorFactor(revert_mat->mEmissiveColor, false);
            }

            if (mUnsavedChanges & SLFaceEdit::PbrEmissiveTexture)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_EMISIVE_TEX_DIRTY" << LL_ENDL;
                material->setEmissiveId(mMaterialToApply->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE], true);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrEmissiveTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }
            else if ((mRevertedChanges & SLFaceEdit::PbrEmissiveTexture) && revert_mat.notNull())
            {
                material->setEmissiveId(revert_mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE], false);
                /*
                LLUUID tracking_id = mEditor->getLocalTextureTrackingIdFromFlag(SLFaceEdit::PbrEmissiveTexture);
                if (tracking_id.notNull())
                {
                    LLLocalBitmapMgr::getInstance()->associateGLTFMaterial(tracking_id, material);
                }
                */
            }

            if (mUnsavedChanges & SLFaceEdit::PbrDoubleSided)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_DOUBLE_SIDED_DIRTY" << LL_ENDL;
                material->setDoubleSided(mMaterialToApply->mDoubleSided, true);
            }

            if (mUnsavedChanges & SLFaceEdit::PbrAlphaMode)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_ALPHA_MODE_DIRTY" << LL_ENDL;
                material->setAlphaMode(mMaterialToApply->mAlphaMode, true);
            }

            if (mUnsavedChanges & SLFaceEdit::PbrAlphaCutoff)
            {
                LL_DEBUGS("APPLY_GLTF_CHANGES") << "applying MATERIAL_ALPHA_CUTOFF_DIRTY" << LL_ENDL;
                material->setAlphaCutoff(mMaterialToApply->mAlphaCutoff, true);
            }

            LL_DEBUGS("APPLY_GLTF_CHANGES") << 10100 << " queueing material update " << te << LL_ENDL;
            LLGLTFMaterialList::queueModify(objectp, te, material);
        }
        return true;
    }

private:
    LLGLTFMaterial* mMaterialToApply;
    U32 mUnsavedChanges;
    U32 mRevertedChanges;
};

// What a picker opening saves for Cancel (classic's FSPanelFace::onSelectPbr): the field in each selected face's saved
// override. `mDirtyFlag` is the panel's pending flags, so only a single pending field matches a case, as classic.
struct SavePbrOverrideFunctor : public LLSelectedNodeFunctor
{
    SavePbrOverrideFunctor(const LLSD& value, U32 dirty_flag) : mValue(value), mDirtyFlag(dirty_flag) {}

    virtual bool apply(LLSelectNode* nodep)
    {
        LLViewerObject* objectp = nodep->getObject();
        if (!objectp)
        {
            return false;
        }
        S32 num_tes = llmin((S32)objectp->getNumTEs(), (S32)objectp->getNumFaces()); // avatars have TEs but no faces
        for (S32 te = 0; te < num_tes; ++te)
        {
            if (nodep->isTESelected(te) && nodep->mSavedGLTFOverrideMaterials.size() > te)
            {
                if (nodep->mSavedGLTFOverrideMaterials[te].isNull())
                {
                    // populate with default values, default values basically mean 'not in use'
                    nodep->mSavedGLTFOverrideMaterials[te] = new LLGLTFMaterial();
                }

                switch (mDirtyFlag)
                {
                // Textures
                case SLFaceEdit::PbrBaseTexture:
                {
                    nodep->mSavedGLTFOverrideMaterials[te]->setBaseColorId(mValue.asUUID(), true);
                    break;
                }
                case SLFaceEdit::PbrMetalRoughTexture:
                {
                    nodep->mSavedGLTFOverrideMaterials[te]->setOcclusionRoughnessMetallicId(mValue.asUUID(), true);
                    break;
                }
                case SLFaceEdit::PbrEmissiveTexture:
                {
                    nodep->mSavedGLTFOverrideMaterials[te]->setEmissiveId(mValue.asUUID(), true);
                    break;
                }
                case SLFaceEdit::PbrNormalTexture:
                {
                    nodep->mSavedGLTFOverrideMaterials[te]->setNormalId(mValue.asUUID(), true);
                    break;
                }
                // Colors
                case SLFaceEdit::PbrBaseColour:
                {
                    LLColor4 ret = linearColor4(LLColor4(mValue));
                    // except transparency
                    ret.mV[3] = nodep->mSavedGLTFOverrideMaterials[te]->mBaseColor.mV[3];
                    nodep->mSavedGLTFOverrideMaterials[te]->setBaseColorFactor(ret, true);
                    break;
                }
                case SLFaceEdit::PbrEmissive:
                {
                    nodep->mSavedGLTFOverrideMaterials[te]->setEmissiveColorFactor(LLColor3(mValue), true);
                    break;
                }
                default:
                    break;
                }
            }
        }
        return true;
    }

    LLSD mValue;
    U32  mDirtyFlag;
};
} // namespace

bool SLFaceEdit::setPbrMaterial(const LLUUID& item_or_asset_id)
{
    return LLSelectMgr::getInstance()->selectionSetGLTFMaterial(item_or_asset_id);
}

void SLFaceEdit::revertPbrMaterial()
{
    LLSelectMgr::getInstance()->selectionRevertGLTFMaterials();
}

void SLFaceEdit::applyPbrOverrides(LLGLTFMaterial* values, U32 changed, U32 reverted)
{
    LLObjectSelectionHandle selected_objects = LLSelectMgr::getInstance()->getSelection();
    PbrOverrideFunctor      override_func(values, changed, reverted);
    selected_objects->applyToNodes(&override_func);

    LLGLTFMaterialList::flushUpdates();
}

void SLFaceEdit::setPbrOverride(PbrField field, const LLSD& value)
{
    LLPointer<LLGLTFMaterial> mat = new LLGLTFMaterial();
    switch (field)
    {
        case PbrBaseColour:
        {
            // as classic's panel builds it: the linear tint, the alpha as it is
            LLColor4 colour(value);
            mat->mBaseColor            = linearColor4(colour);
            mat->mBaseColor.mV[VALPHA] = colour.mV[VALPHA];
            break;
        }
        case PbrBaseTexture:
            mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR] = value.asUUID();
            break;
        case PbrNormalTexture:
            mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL] = value.asUUID();
            break;
        case PbrMetalRoughTexture:
            mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS] = value.asUUID();
            break;
        case PbrEmissiveTexture:
            mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE] = value.asUUID();
            break;
        case PbrMetallic:
            mat->mMetallicFactor = (F32)value.asReal();
            break;
        case PbrRoughness:
            mat->mRoughnessFactor = (F32)value.asReal();
            break;
        case PbrEmissive:
            mat->mEmissiveColor = linearColor4(LLColor4(value));
            break;
        case PbrDoubleSided:
            mat->mDoubleSided = value.asBoolean();
            break;
        case PbrAlphaMode:
            mat->setAlphaMode(value.asString());
            break;
        case PbrAlphaCutoff:
            mat->mAlphaCutoff = (F32)value.asReal();
            break;
    }
    applyPbrOverrides(mat, field, 0);
}

void SLFaceEdit::revertPbrOverride(PbrField field)
{
    LLPointer<LLGLTFMaterial> mat = new LLGLTFMaterial();
    applyPbrOverrides(mat, 0, field);
}

void SLFaceEdit::savePbrOverride(U32 field, const LLSD& value)
{
    SavePbrOverrideFunctor func(value, field);
    LLSelectMgr::getInstance()->getSelection()->applyToNodes(&func);
}

void SLFaceEdit::setPbrPlacement(LLGLTFMaterial::TextureInfo map, PlacementField field, F32 value)
{
    switch (field)
    {
        case ScaleU:
            updateGLTFTextureTransform(map, [&](LLGLTFMaterial::TextureTransform* new_transform)
            {
                new_transform->mScale.mV[VX] = value;
            });
            break;
        case ScaleV:
            updateGLTFTextureTransform(map, [&](LLGLTFMaterial::TextureTransform* new_transform)
            {
                new_transform->mScale.mV[VY] = value;
            });
            break;
        case Rotation:
            updateGLTFTextureTransform(map, [&](LLGLTFMaterial::TextureTransform* new_transform)
            {
                new_transform->mRotation = value * DEG_TO_RAD;
            });
            break;
        case OffsetU:
            updateGLTFTextureTransform(map, [&](LLGLTFMaterial::TextureTransform* new_transform)
            {
                new_transform->mOffset.mV[VX] = value;
            });
            break;
        case OffsetV:
            updateGLTFTextureTransform(map, [&](LLGLTFMaterial::TextureTransform* new_transform)
            {
                new_transform->mOffset.mV[VY] = value;
            });
            break;
        default:
            break;
    }
}

void SLFaceEdit::setPbrRepeatsPerMeter(LLGLTFMaterial::TextureInfo map, F32 repeats_per_meter)
{
    updateGLTFTextureTransformWithScale(map, [&](LLGLTFMaterial::TextureTransform* new_transform, F32 scale_s, F32 scale_t)
    {
        new_transform->mScale.mV[VX] = scale_s * repeats_per_meter;
        new_transform->mScale.mV[VY] = scale_t * repeats_per_meter;
    });
}

void SLFaceEdit::updateSelectedGLTFMaterials(std::function<void(LLGLTFMaterial*)> func)
{
    struct LLSelectedTEGLTFMaterialFunctor : public LLSelectedTEFunctor
    {
        LLSelectedTEGLTFMaterialFunctor(std::function<void(LLGLTFMaterial*)> func) : mFunc(func) {}
        virtual ~LLSelectedTEGLTFMaterialFunctor() {};
        bool apply(LLViewerObject* object, S32 face) override
        {
            LLGLTFMaterial new_override;
            const LLTextureEntry* tep = object->getTE(face);
            if (tep->getGLTFMaterialOverride())
            {
                new_override = *tep->getGLTFMaterialOverride();
            }
            mFunc(&new_override);
            LLGLTFMaterialList::queueModify(object, face, &new_override);

            return true;
        }

        std::function<void(LLGLTFMaterial*)> mFunc;
    } select_func(func);

    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&select_func);
}

void SLFaceEdit::updateSelectedGLTFMaterialsWithScale(std::function<void(LLGLTFMaterial*, const F32, const F32)> func)
{
    struct LLSelectedTEGLTFMaterialFunctor : public LLSelectedTEFunctor
    {
        LLSelectedTEGLTFMaterialFunctor(std::function<void(LLGLTFMaterial*, const F32, const F32)> func) : mFunc(func) {}
        virtual ~LLSelectedTEGLTFMaterialFunctor() {};
        bool apply(LLViewerObject* object, S32 face) override
        {
            LLGLTFMaterial new_override;
            const LLTextureEntry* tep = object->getTE(face);
            if (tep->getGLTFMaterialOverride())
            {
                new_override = *tep->getGLTFMaterialOverride();
            }

            U32 s_axis = VX;
            U32 t_axis = VY;
            LLPrimitive::getTESTAxes(face, &s_axis, &t_axis);
            mFunc(&new_override, object->getScale().mV[s_axis], object->getScale().mV[t_axis]);
            LLGLTFMaterialList::queueModify(object, face, &new_override);

            return true;
        }

        std::function<void(LLGLTFMaterial*, const F32, const F32)> mFunc;
    } select_func(func);

    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&select_func);
}

void SLFaceEdit::updateGLTFTextureTransform(const LLGLTFMaterial::TextureInfo texture_info,
                                            std::function<void(LLGLTFMaterial::TextureTransform*)> edit)
{
    if (texture_info == LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT)
    {
        updateSelectedGLTFMaterials([&](LLGLTFMaterial* new_override)
        {
            for (U32 i = 0; i < LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT; ++i)
            {
                LLGLTFMaterial::TextureTransform& new_transform = new_override->mTextureTransform[(LLGLTFMaterial::TextureInfo)i];
                edit(&new_transform);
            }
        });
    }
    else
    {
        updateSelectedGLTFMaterials([&](LLGLTFMaterial* new_override)
        {
            LLGLTFMaterial::TextureTransform& new_transform = new_override->mTextureTransform[texture_info];
            edit(&new_transform);
        });
    }
}

void SLFaceEdit::updateGLTFTextureTransformWithScale(const LLGLTFMaterial::TextureInfo texture_info,
                                                     std::function<void(LLGLTFMaterial::TextureTransform*, const F32, const F32)> edit)
{
    if (texture_info == LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT)
    {
        updateSelectedGLTFMaterialsWithScale([&](LLGLTFMaterial* new_override, const F32 scale_s, const F32 scale_t)
        {
            for (U32 i = 0; i < LLGLTFMaterial::GLTF_TEXTURE_INFO_COUNT; ++i)
            {
                LLGLTFMaterial::TextureTransform& new_transform = new_override->mTextureTransform[(LLGLTFMaterial::TextureInfo)i];
                edit(&new_transform, scale_s, scale_t);
            }
        });
    }
    else
    {
        updateSelectedGLTFMaterialsWithScale([&](LLGLTFMaterial* new_override, const F32 scale_s, const F32 scale_t)
        {
            LLGLTFMaterial::TextureTransform& new_transform = new_override->mTextureTransform[texture_info];
            edit(&new_transform, scale_s, scale_t);
        });
    }
}

namespace
{
// A selected face as it was when the selection was made (SLFaceEdit::snapshot).
struct SavedFace
{
    LLUUID                    object;
    S32                       te = 0;
    LLTextureEntry            entry;
    LLMaterialPtr             material;
    LLUUID                    renderMaterial;
    LLPointer<LLGLTFMaterial> pbrOverride;
};
std::vector<SavedFace> gSavedFaces;

const SavedFace* savedFace(const LLUUID& object, S32 te)
{
    for (const SavedFace& f : gSavedFaces)
    {
        if (f.object == object && f.te == te)
        {
            return &f;
        }
    }
    return nullptr;
}

bool sameMaterial(const LLMaterialPtr& a, const LLMaterialPtr& b)
{
    if (a.isNull() || b.isNull())
    {
        return a.isNull() == b.isNull();
    }
    return llsd_equals(a->asLLSD(), b->asLLSD());
}

bool sameOverride(const LLGLTFMaterial* a, const LLGLTFMaterial* b)
{
    if (!a || !b)
    {
        return !a == !b;
    }
    return *a == *b;
}
} // namespace

void SLFaceEdit::snapshot()
{
    gSavedFaces.clear();
    struct f : public LLSelectedTEFunctor
    {
        bool apply(LLViewerObject* object, S32 te) override
        {
            const LLTextureEntry* tep = object ? object->getTE(te) : nullptr;
            if (!tep)
            {
                return true;
            }
            SavedFace saved;
            saved.object = object->getID();
            saved.te     = te;
            saved.entry  = *tep;
            if (tep->getMaterialParams().notNull())
            {
                saved.material = new LLMaterial(tep->getMaterialParams()->asLLSD());
            }
            saved.renderMaterial = object->getRenderMaterialID(te);
            if (const LLGLTFMaterial* over = tep->getGLTFMaterialOverride())
            {
                saved.pbrOverride = new LLGLTFMaterial(*over);
            }
            gSavedFaces.push_back(saved);
            return true;
        }
    } func;
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&func);
}

void SLFaceEdit::resetChanged()
{
    struct f : public LLSelectedTEFunctor
    {
        bool apply(LLViewerObject* object, S32 te) override
        {
            const SavedFace* saved = object ? savedFace(object->getID(), te) : nullptr;
            const LLTextureEntry* tep = object ? object->getTE(te) : nullptr;
            if (!saved || !tep || !object->permModify())
            {
                return true;
            }
            const LLTextureEntry& was = saved->entry;
            if (tep->getID() != was.getID() && was.getID().notNull())
            {
                object->setTEImage(te, LLViewerTextureManager::getFetchedTexture(was.getID(), FTT_DEFAULT, true, LLGLTexture::BOOST_NONE,
                                                                                LLViewerTexture::LOD_TEXTURE));
            }
            object->setTEColor(te, was.getColor());
            object->setTEScale(te, was.getScaleS(), was.getScaleT());
            object->setTEOffset(te, was.getOffsetS(), was.getOffsetT());
            object->setTERotation(te, was.getRotation());
            object->setTEBumpmap(te, was.getBumpmap());
            object->setTEShiny(te, was.getShiny());
            object->setTEFullbright(te, was.getFullbright());
            object->setTETexGen(te, was.getTexGen());
            object->setTEGlow(te, was.getGlow());

            if (!sameMaterial(tep->getMaterialParams(), saved->material))
            {
                if (saved->material.isNull())
                {
                    LLMaterialMgr::getInstance()->remove(object->getID(), te);
                    object->setTEMaterialParams(te, nullptr);
                }
                else
                {
                    LLMaterialPtr material = new LLMaterial(saved->material->asLLSD());
                    LLMaterialMgr::getInstance()->put(object->getID(), te, *material);
                    object->setTEMaterialParams(te, material);
                }
            }

            // as selectionRevertGLTFMaterials
            const LLUUID now = object->getRenderMaterialID(te);
            if (now != saved->renderMaterial)
            {
                object->setRenderMaterialID(te, saved->renderMaterial, false /*wait for LLGLTFMaterialList update*/);
                LLPointer<LLGLTFMaterial> over = saved->pbrOverride.notNull() ? new LLGLTFMaterial(*saved->pbrOverride) : nullptr;
                if (over.notNull())
                {
                    object->setTEGLTFMaterialOverride(te, over);
                }
                LLGLTFMaterialList::queueApply(object, te, saved->renderMaterial, over.get());
            }
            else if (!sameOverride(tep->getGLTFMaterialOverride(), saved->pbrOverride.get()))
            {
                LLGLTFMaterialList::queueModify(object, te, saved->pbrOverride.get());
            }
            return true;
        }
    } setfunc;
    LLSelectMgr::getInstance()->getSelection()->applyToTEs(&setfunc);

    SendFunctor sendfunc;
    LLSelectMgr::getInstance()->getSelection()->applyToObjects(&sendfunc);
}

void SLFaceEdit::setPreview(slbuild::Side side)
{
    if (side == slbuild::Side::BlinnPhong)
    {
        LLSelectMgr::getInstance()->hideGLTFMaterial();
    }
    else
    {
        LLSelectMgr::getInstance()->showGLTFMaterial();
    }
}

slbuild::Side SLFaceEdit::previewing()
{
    return LLSelectMgr::getInstance()->isGLTFMaterialHidden() ? slbuild::Side::BlinnPhong : slbuild::Side::PBR;
}

void SLFaceEdit::endPreview()
{
    LLSelectMgr::getInstance()->showGLTFMaterial();
}
