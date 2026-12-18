/**
 * @file jvlocalbake.h
 * @brief Viewer-side avatar baking for grids without server-side baking (OpenSim).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Jorvik Viewer Source Code
 * Copyright (C) 2026, Xuruh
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
 * $/LicenseInfo$
 */

#ifndef JV_LOCALBAKE_H
#define JV_LOCALBAKE_H

class LLViewerTexLayerSet;
class LLViewerTexLayerSetBuffer;

// Second Life bakes avatar textures on its servers; OpenSim grids do not (their
// regions report no central baking). There the viewer composites the skin,
// tattoo and clothing layers itself, uploads each bake through the region's
// UploadBakedTexture capability and announces them with AgentSetAppearance, as
// viewers did before server-side baking (Firestorm still does, for OpenSim).
//
// Flow: requestBake() enables the self layer sets and asks each for a fresh
// render; LLViewerTexLayerSetBuffer::doUpdate() reports the final (full
// detail) render through onCompositeFinal(), which reads the composite back
// from the GPU; an idle step encodes and uploads it; once every wanted bake
// has a new asset, the appearance message goes out.
namespace JVLocalBake
{
    // True on a region that wants viewer-side bakes and can take them.
    bool active();
    // (Re)bake and upload the current outfit. Cheap to call repeatedly.
    void requestBake();
    // The composite finished a full-detail render (from doUpdate()).
    void onCompositeFinal(LLViewerTexLayerSetBuffer* buffer, const LLViewerTexLayerSet* layer_set);
}

#endif // JV_LOCALBAKE_H
