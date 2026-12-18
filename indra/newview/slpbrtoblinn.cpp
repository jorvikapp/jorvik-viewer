/**
 * @file slpbrtoblinn.cpp
 * @brief A face's PBR material copied onto its Blinn-Phong side (see slpbrtoblinn.h).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slpbrtoblinn.h"

#include "llmaterial.h"
#include "llmaterialmgr.h"
#include "lltextureentry.h"
#include "llviewerobject.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"

void slpbr::gltfTransformToTE(const LLGLTFMaterial::TextureTransform& t, F32& repeat_s, F32& repeat_t, F32& offset_s,
                              F32& offset_t, F32& rotation)
{
    const F32 c = cosf(t.mRotation), s = sinf(t.mRotation);
    const F32 sx = t.mScale[VX], sy = t.mScale[VY];
    const F32 m00 = c * sx, m01 = -s * sy, m02 = s * sy + t.mOffset[VX];
    const F32 m10 = s * sx, m11 = c * sy,  m12 = 1.f - c * sy - t.mOffset[VY];
    const F32 a0 = atan2f(m01, m00);
    const F32 a1 = atan2f(m11, m10) - F_PI_BY_TWO;
    const F32 half_diff = 0.5f * atan2f(sinf(a1 - a0), cosf(a1 - a0));
    rotation = atan2f(sinf(a0 + half_diff), cosf(a0 + half_diff));
    const F32 rc = cosf(rotation), rs = sinf(rotation);
    repeat_s = m00 * rc + m01 * rs;
    repeat_t = m11 * rc - m10 * rs;
    offset_s = 0.5f * (m00 + m01) + m02 - 0.5f;
    offset_t = 0.5f * (m10 + m11) + m12 - 0.5f;
    offset_s -= roundf(offset_s);
    offset_t -= roundf(offset_t);
}

bool slpbr::copyToBlinnPhong(LLViewerObject* object, S32 te, const LLGLTFMaterial* mat)
{
    LLTextureEntry* tep = object && mat ? object->getTE(te) : nullptr;
    if (!tep)
        return false;
    const U8 face = U8(te);

    // the diffuse map: the base colour's texture, tint and placement
    F32 rs, rt, os, ot, rot;
    const LLUUID& base_id = mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR];
    if (base_id.notNull())
    {
        LLViewerTexture* image = LLViewerTextureManager::getFetchedTexture(base_id, FTT_DEFAULT, true,
            LLGLTexture::BOOST_NONE, LLViewerTexture::LOD_TEXTURE);
        object->setTEImage(face, image);
    }
    LLColor4 tint = srgbColor4(mat->mBaseColor);
    tint.mV[VALPHA] = mat->mBaseColor.mV[VALPHA];
    object->setTEColor(face, tint);
    gltfTransformToTE(mat->mTextureTransform[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR], rs, rt, os, ot, rot);
    object->setTEScale(face, rs, rt);
    object->setTEOffset(face, os, ot);
    object->setTERotation(face, rot);

    // the Blinn-Phong material: alpha mode and cutoff, the normal map; the face's specular map is kept
    const LLMaterialPtr current = tep->getMaterialParams();
    LLMaterialPtr       blinn(current.notNull() ? new LLMaterial(current->asLLSD()) : new LLMaterial());
    U8 alpha_mode = LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
    if (mat->mAlphaMode == LLGLTFMaterial::ALPHA_MODE_BLEND)
        alpha_mode = LLMaterial::DIFFUSE_ALPHA_MODE_BLEND;
    else if (mat->mAlphaMode == LLGLTFMaterial::ALPHA_MODE_MASK)
        alpha_mode = LLMaterial::DIFFUSE_ALPHA_MODE_MASK;
    blinn->setDiffuseAlphaMode(alpha_mode);
    if (alpha_mode == LLMaterial::DIFFUSE_ALPHA_MODE_MASK)
        blinn->setAlphaMaskCutoff(U8(llclamp(ll_round(mat->mAlphaCutoff * 255.f), 0, 255)));
    const LLUUID& normal_id = mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL];
    if (normal_id.notNull())
    {
        gltfTransformToTE(mat->mTextureTransform[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL], rs, rt, os, ot, rot);
        blinn->setNormalID(normal_id);
        blinn->setNormalRepeat(rs, rt);
        blinn->setNormalOffset(os, ot);
        blinn->setNormalRotation(rot);
    }

    // as the texture panel's material edit: a face whose alpha mode is its texture's own default and that has no
    // normal or specular map needs no material (a texture with an alpha channel defaults to blend)
    const U8 face_default = object->isImageAlphaBlended(face) ? LLMaterial::DIFFUSE_ALPHA_MODE_BLEND
                                                              : LLMaterial::DIFFUSE_ALPHA_MODE_NONE;
    if (alpha_mode == face_default && blinn->getNormalID().isNull() && blinn->getSpecularID().isNull())
    {
        if (current.notNull())
            LLMaterialMgr::getInstance()->remove(object->getID(), face);
        object->setTEMaterialParams(face, nullptr);
    }
    else
    {
        LLMaterialMgr::getInstance()->put(object->getID(), face, *blinn);
        object->setTEMaterialParams(face, blinn);
    }
    return true;
}
