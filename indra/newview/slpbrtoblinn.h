/**
 * @file slpbrtoblinn.h
 * @brief A face's PBR material copied onto its Blinn-Phong side: the Copy to Blinn-Phong button's copy, shared with
 *        the first rez of an uploaded model (#703, Settings › Uploads › Also set Blinn-Phong).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SL_PBRTOBLINN_H
#define SL_PBRTOBLINN_H

#include "llgltfmaterial.h"

class LLViewerObject;

namespace slpbr
{
// A GLTF texture transform as the Blinn-Phong side's repeats, offsets and rotation.
void gltfTransformToTE(const LLGLTFMaterial::TextureTransform& t, F32& repeat_s, F32& repeat_t, F32& offset_s,
                       F32& offset_t, F32& rotation);

// Copies `mat` onto face `te`'s Blinn-Phong side: the base colour texture, tint and placement as the diffuse map,
// the alpha mode and cutoff, and the normal map with its placement. Metallic-roughness and emissive have no
// Blinn-Phong match and are left. Changes the object locally and sends the Blinn-Phong material; the caller sends
// the object's faces once afterwards (sendTEUpdate). False when nothing was copied (no object, face or material).
bool copyToBlinnPhong(LLViewerObject* object, S32 te, const LLGLTFMaterial* mat);
}

#endif
