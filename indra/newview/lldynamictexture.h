/**
 * @file lldynamictexture.h
 * @brief Implementation of LLViewerDynamicTexture class
 *
 * $LicenseInfo:firstyear=2002&license=viewerlgpl$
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

#ifndef LL_LLDYNAMICTEXTURE_H
#define LL_LLDYNAMICTEXTURE_H

#include <functional>
#include <vector>
#include "llcamera.h"
#include "llgl.h"
#include "llcoord.h"
#include "llviewertexture.h"
#include "llcamera.h"

class LLViewerDynamicTexture : public LLViewerTexture
{
    LL_ALIGN_NEW
public:

    enum
    {
        LL_VIEWER_DYNAMIC_TEXTURE = LLViewerTexture::DYNAMIC_TEXTURE,
        LL_TEX_LAYER_SET_BUFFER = LLViewerTexture::INVALID_TEXTURE_TYPE + 1,
        LL_VISUAL_PARAM_HINT,
        LL_VISUAL_PARAM_RESET,
        LL_PREVIEW_ANIMATION,
        LL_IMAGE_PREVIEW_SCULPTED,
        LL_IMAGE_PREVIEW_AVATAR,
        INVALID_DYNAMIC_TEXTURE
    };

protected:
    /*virtual*/ ~LLViewerDynamicTexture();

public:
    enum EOrder { ORDER_FIRST = 0, ORDER_MIDDLE = 1, ORDER_LAST = 2, ORDER_RESET = 3, ORDER_COUNT = 4 };

    LLViewerDynamicTexture(S32 width,
                     S32 height,
                     S32 components,        // = 4,
                     EOrder order,          // = ORDER_MIDDLE,
                     bool clamp);

    /*virtual*/ S8 getType() const ;

    S32         getOriginX() const  { return mOrigin.mX; }
    S32         getOriginY() const  { return mOrigin.mY; }

    S32         getSize()       { return mFullWidth * mFullHeight * mComponents; }

    virtual bool needsRender() { return true; }
    virtual void preRender(bool clear_depth = true);
    virtual bool render();
    virtual void postRender(bool success);



    // ---- Vulkan (#83) ---------------------------------------------------------
    // Each dynamic texture owns a GPU render target (LLRenderVKBackend::createTarget) that its render() draws into through
    // the gGL facade as an offscreen segment, and that the UI / world sample
    // directly. Called once per frame at the top of the VK UI pass; costs a walk of
    // the (normally empty or idle) instance sets when no preview is open.
    static void updateAllInstancesVK();
    // begin target -> preRender -> render -> postRender -> end target, now. Used by
    // updateAllInstancesVK() and by the composite's requestUpdateImmediate() (which
    // the visual-param hints trigger from inside their own render: segments nest).
    bool renderVK(bool clear_depth = true);
    bool hasVKTarget() const { return mVKTarget != 0; }
    // #OpenSim local baking: read this texture's GPU target back (see
    // LLRenderVKBackend::readTarget). False when there is no target to read.
    bool requestVKReadback(std::function<void(std::vector<U8>&& rgba, U32 w, U32 h)> done);
    // Release the backing GPU render target while keeping this dynamic texture
    // registered as unrendered (target 0) so consumers never fetch its UUID as an
    // asset; the next renderVK() recreates mVKTarget on demand.
    void releaseVKTarget();
    static bool inVKPass() { return sVKPassActive; }
    // #1547 GPU-loss recovery: the facade the targets lived in is gone. Every instance forgets its target id (never
    // released: the new facade reuses the ids) and gets a new one on its next render. Main thread, between frames.
    static void vkEpochReset();
    // Render targets of 3D previews get a (conventional) depth buffer.
    virtual bool vkWantsDepth() const { return false; }
    // False for pure-CPU "renders" (LLVisualParamReset) that draw nothing.
    virtual bool vkNeedsTarget() const { return true; }
    // #1469: renderVK() drew at least one image that was still uploading (it sampled white).
    // A texture that must not keep those texels asks to be rendered again.
    virtual void onVKBindsPending() {}

protected:
    void generateTextureData();

protected:
    bool mClamp;
    LLCoordGL mOrigin;
    LL_ALIGN_16(LLCamera mCamera);

    // Vulkan (#83): facade render target (0 = none yet), its size, content generation.
    U32 mVKTarget = 0;
    S32 mVKTargetW = 0, mVKTargetH = 0;
    bool mVKTargetDepth = false;
    S32 mVKRenderGen = 0;
    static bool sVKPassActive;

    typedef std::set<LLViewerDynamicTexture*> instance_list_t;
    static instance_list_t sInstances[ LLViewerDynamicTexture::ORDER_COUNT ];
    static S32 sNumRenders;
};

#endif
