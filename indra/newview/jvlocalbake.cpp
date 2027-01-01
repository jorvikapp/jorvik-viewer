/**
 * @file jvlocalbake.cpp
 * @brief Viewer-side avatar baking for grids without server-side baking (OpenSim).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Jorvik Viewer Source Code
 * Copyright (C) 2026, Xuruh
 *
 * The upload and AgentSetAppearance parts follow the Firestorm viewer's legacy
 * bake code (LLViewerTexLayerSetBuffer::doUpload, FSTexlayerUpload,
 * LLAgent::sendAgentSetAppearance), Copyright (C) Linden Research, Inc. and
 * the Phoenix Firestorm Project, LGPL 2.1.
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

#include "llviewerprecompiledheaders.h"

#include "jvlocalbake.h"

#include "llagent.h"
#include "llagentwearables.h"
#include "llviewercontrol.h"
#include "llavatarappearancedefines.h"
#include "llcallbacklist.h"
#include "llfilesystem.h"
#include "llimagej2c.h"
#include "llquantize.h"
#include "llviewerassetupload.h"
#include "llviewerregion.h"
#include "llviewertexlayer.h"
#include "llviewervisualparam.h"
#include "llvoavatarself.h"
#include "message.h"

#include <mutex>
#include <vector>

using namespace LLAvatarAppearanceDefines;

namespace
{
constexpr F32 BAKE_TIMEOUT_SECONDS = 120.f;

struct Slot
{
    bool wanted = false;      // part of this bake round
    bool readback = false;    // final composite asked for
    bool uploading = false;
    bool done = false;
    U32 retries = 0;          // empty readbacks re-rendered so far
    LLUUID asset;
};

struct ReadyImage
{
    U32 generation = 0;
    S32 baked = 0;
    std::vector<U8> rgba;
    U32 w = 0, h = 0;
};

Slot sSlots[BAKED_NUM_INDICES];
U32 sGeneration = 0;
bool sPending = false;
bool sIdleAdded = false;
bool sRequested = false;        // requestBake() was called; the idle step starts it
U32 sSerial = 0;
LLFrameTimer sTimer;
bool sSendPending = false;      // appearance message waiting for the outfit to load
LLFrameTimer sSendTimer;
std::mutex sReadyMutex;
std::vector<ReadyImage> sReady;   // filled on the frame-recording path

S32 numBakes()
{
    const LLViewerRegion* region = gAgent.getRegion();
    return (region && region->bakesOnMeshEnabled()) ? (S32)BAKED_NUM_INDICES : (S32)BAKED_LEFT_ARM;
}

bool wantsBake(S32 baked)
{
    if (baked == BAKED_SKIRT && !gAgentAvatarp->isWearingWearableType(LLWearableType::WT_SKIRT)) return false;
    if (baked >= BAKED_LEFT_ARM && !gAgentAvatarp->isWearingWearableType(LLWearableType::WT_UNIVERSAL)) return false;
    return true;
}

S32 bakedIndexOf(const LLViewerTexLayerSet* layer_set)
{
    for (S32 i = 0; i < BAKED_NUM_INDICES; ++i)
        if (gAgentAvatarp->getLayerSet((EBakedTextureIndex)i) == layer_set) return i;
    return -1;
}

const char* bakedName(S32 baked)
{
    static const char* names[BAKED_NUM_INDICES] = { "head", "upper", "lower", "eyes", "skirt", "hair",
                                                    "leftarm", "leftleg", "aux1", "aux2", "aux3" };
    return (baked >= 0 && baked < BAKED_NUM_INDICES) ? names[baked] : "?";
}

// AgentSetAppearance (after LLAgent::sendAgentSetAppearance in Firestorm). No
// WearableData cache blocks: the bakes are made again at each login.
void sendAppearance()
{
    if (!isAgentAvatarValid() || !gAgent.getRegion() || !gMessageSystem) return;

    LLMessageSystem* msg = gMessageSystem;
    msg->newMessageFast(_PREHASH_AgentSetAppearance);
    msg->nextBlockFast(_PREHASH_AgentData);
    msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
    msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
    msg->addU32Fast(_PREHASH_SerialNum, ++sSerial);   // the first one (1) resets the server's count
    // OpenSim has no Havok hover offset: the plain body size.
    msg->addVector3Fast(_PREHASH_Size, gAgentAvatarp->mBodySize);

    msg->nextBlockFast(_PREHASH_ObjectData);
    gAgentAvatarp->sendAppearanceMessage(msg);

    for (LLViewerVisualParam* param = (LLViewerVisualParam*)gAgentAvatarp->getFirstVisualParam(); param;
         param = (LLViewerVisualParam*)gAgentAvatarp->getNextVisualParam())
    {
        if (param->getGroup() == VISUAL_PARAM_GROUP_TWEAKABLE
            || param->getGroup() == VISUAL_PARAM_GROUP_TRANSMIT_NOT_TWEAKABLE)
        {
            msg->nextBlockFast(_PREHASH_VisualParam);
            msg->addU8Fast(_PREHASH_ParamValue, F32_to_U8(param->getWeight(), param->getMinWeight(), param->getMaxWeight()));
        }
    }
    gAgent.sendReliableMessage();
    LL_INFOS("Avatar") << "Local bake: sent AgentSetAppearance #" << sSerial << LL_ENDL;
}

void finishIfComplete()
{
    if (!sPending) return;
    for (S32 i = 0; i < BAKED_NUM_INDICES; ++i)
        if (sSlots[i].wanted && !sSlots[i].done) return;
    sPending = false;
    LL_INFOS("Avatar") << "Local bake: all bakes uploaded in " << sTimer.getElapsedTimeF32() << " s" << LL_ENDL;
    sendAppearance();
}

// UploadBakedTexture: POST {} -> "uploader" URL -> POST the J2C -> "new_asset"
// (LLViewerAssetUpload's two-stage coroutine; after Firestorm's FSTexlayerUpload).
class BakeUploadInfo : public LLBufferedAssetUploadInfo
{
public:
    BakeUploadInfo(const LLUUID& asset_id, std::string j2c, U32 generation, S32 baked)
        : LLBufferedAssetUploadInfo(LLUUID::null, LLAssetType::AT_TEXTURE, std::move(j2c), nullptr, nullptr)
        , mGeneration(generation), mBaked(baked)
    {
        setAssetId(asset_id);
    }

    LLSD prepareUpload() override
    {
        // The exact J2C bytes (the base class appends a terminator for text assets).
        LLFileSystem file(getAssetId(), LLAssetType::AT_TEXTURE, LLFileSystem::WRITE);
        if (!file.write((const U8*)mJ2C().data(), (S32)mJ2C().size()))
            return LLSD().with("success", LLSD::Boolean(false)).with("error", "cache write failed");
        return LLSD().with("success", LLSD::Boolean(true));
    }

    LLSD generatePostBody() override { return LLSD::emptyMap(); }

    LLUUID finishUpload(LLSD& result) override
    {
        const LLUUID new_asset = result["new_asset"].asUUID();
        const bool ok = new_asset.notNull() && (!result.has("state") || result["state"].asString() == "complete");
        complete(ok ? new_asset : LLUUID::null);
        return new_asset;
    }

    bool failedUpload(LLSD& result, std::string& reason) override
    {
        LL_WARNS("Avatar") << "Local bake: upload of " << bakedName(mBaked) << " failed: " << reason << LL_ENDL;
        complete(LLUUID::null);
        return true;   // handled: no upload-failed notification for a bake
    }

    bool tracksProgress() const override { return false; }
    bool showInventoryPanel() const override { return false; }

private:
    const std::string& mJ2C() const { return getContents(); }

    void complete(const LLUUID& asset)
    {
        if (mCompleted) return;
        mCompleted = true;
        if (mGeneration != sGeneration || !isAgentAvatarValid()) return;   // a newer bake round started
        Slot& slot = sSlots[mBaked];
        slot.uploading = false;
        if (asset.isNull())
        {
            // Let the round finish without it rather than hang (the old bake stays).
            slot.done = true;
        }
        else
        {
            slot.done = true;
            slot.asset = asset;
            const ETextureIndex te = LLAvatarAppearance::getDictionary()->bakedToLocalTextureIndex((EBakedTextureIndex)mBaked);
            gAgentAvatarp->setTETexture((U8)te, asset);
            LL_INFOS("Avatar") << "Local bake: uploaded " << bakedName(mBaked) << " as " << asset << LL_ENDL;
        }
        finishIfComplete();
    }

    U32 mGeneration;
    S32 mBaked;
    bool mCompleted = false;
};

void uploadImage(ReadyImage& img)
{
    if (img.rgba.empty() || !img.w || !img.h)
    {
        // The composite's GPU target was gone before the copy ran (released while idle):
        // render it again and read the next final render, a few times at most.
        Slot& slot = sSlots[img.baked];
        slot.readback = false;
        if (++slot.retries > 3)
        {
            LL_WARNS("Avatar") << "Local bake: readback of " << bakedName(img.baked) << " kept coming back empty; skipped" << LL_ENDL;
            slot.done = true;
            finishIfComplete();
            return;
        }
        LL_INFOS("Avatar") << "Local bake: readback of " << bakedName(img.baked) << " came back empty; rendering it again" << LL_ENDL;
        if (LLViewerTexLayerSet* layer_set = gAgentAvatarp->getLayerSet((EBakedTextureIndex)img.baked))
            layer_set->requestUpdate();
        return;
    }
    LLPointer<LLImageRaw> raw = new LLImageRaw(img.rgba.data(), (U16)img.w, (U16)img.h, 4);
    // OpenSim expects 1024 bakes at most (512 for the eyes), as Firestorm sends.
    const S32 cap = (img.baked == BAKED_EYES) ? 512 : 1024;
    if ((S32)img.w > cap || (S32)img.h > cap)
        raw->scale(llmin((S32)img.w, cap), llmin((S32)img.h, cap));

    LLPointer<LLImageJ2C> j2c = new LLImageJ2C;
    if (!j2c->encode(raw, 0.f))
    {
        LL_WARNS("Avatar") << "Local bake: J2C encode of " << bakedName(img.baked) << " failed" << LL_ENDL;
        sSlots[img.baked].done = true;
        finishIfComplete();
        return;
    }
    const std::string url = gAgent.getRegionCapability("UploadBakedTexture");
    if (url.empty()) return;

    LLTransactionID tid;
    tid.generate();
    const LLAssetID asset_id = tid.makeAssetID(gAgent.getSecureSessionID());
    std::string data(reinterpret_cast<const char*>(j2c->getData()), j2c->getDataSize());
    LLResourceUploadInfo::ptr_t info(new BakeUploadInfo(asset_id, std::move(data), img.generation, img.baked));
    sSlots[img.baked].uploading = true;
    const LLAdmission status = LLViewerAssetUpload::EnqueueInventoryUpload(url, info);
    if (!status.accepted())
    {
        LL_WARNS("Avatar") << "Local bake: upload of " << bakedName(img.baked) << " not admitted" << LL_ENDL;
        sSlots[img.baked].uploading = false;
        sSlots[img.baked].readback = false;
        return;
    }
    LL_INFOS("Avatar") << "Local bake: uploading " << bakedName(img.baked) << " (" << raw->getWidth() << "x"
                       << raw->getHeight() << ", " << j2c->getDataSize() << " bytes)" << LL_ENDL;
}

void startBake();

void idle(void*)
{
    if (sRequested && JVLocalBake::active())
    {
        sRequested = false;
        startBake();
    }

    if (sSendPending && isAgentAvatarValid() && gAgentWearables.areWearablesLoaded()
        && sSendTimer.getElapsedTimeF32() > 2.f)
    {
        // The outfit (and with it the shape's visual params) is in place.
        sSendPending = false;
        sendAppearance();
    }

    std::vector<ReadyImage> ready;
    {
        std::lock_guard<std::mutex> lock(sReadyMutex);
        ready.swap(sReady);
    }
    for (ReadyImage& img : ready)
        if (img.generation == sGeneration && sPending && isAgentAvatarValid()) uploadImage(img);

    if (sPending && sTimer.getElapsedTimeF32() > BAKE_TIMEOUT_SECONDS)
    {
        LL_WARNS("Avatar") << "Local bake: timed out; sending the bakes that are done" << LL_ENDL;
        for (Slot& s : sSlots) if (s.wanted) s.done = true;
        finishIfComplete();
    }
}

void startBake()
{
    // Your own avatar: show the locally drawn composites (as pre-server-baking
    // viewers always did). The grid makes bakes for everyone else but does not send
    // the new ones back to you, so without this you kept the bakes from login.
    gAgentAvatarp->setLocalPeek(true, true);

    if (!gSavedSettings.getBOOL("JorvikLocalBakeUpload"))
    {
        // Neverworld (and other OpenSim grids with server-side bake modules) bake the
        // outfit themselves once they get AgentSetAppearance: send it as soon as the
        // outfit has loaded, no upload needed.
        sSendPending = true;
        sSendTimer.reset();
        sSendTimer.start();
        LL_INFOS("Avatar") << "Local bake: appearance message queued for when the outfit has loaded" << LL_ENDL;
        return;
    }
    ++sGeneration;
    sPending = true;
    sTimer.reset();
    sTimer.start();
    S32 wanted = 0;
    const S32 count = numBakes();
    for (S32 i = 0; i < BAKED_NUM_INDICES; ++i)
    {
        sSlots[i] = Slot();
        if (i >= count || !wantsBake(i)) continue;
        LLViewerTexLayerSet* layer_set = gAgentAvatarp->getLayerSet((EBakedTextureIndex)i);
        if (!layer_set) continue;
        sSlots[i].wanted = true;
        ++wanted;
        layer_set->setUpdatesEnabled(true);
        layer_set->requestUpdate();
    }
    LL_INFOS("Avatar") << "Local bake: baking " << wanted << " of " << count << " bakes (round " << sGeneration << ")" << LL_ENDL;
    if (!wanted) sPending = false;
}
} // namespace

bool JVLocalBake::active()
{
    LLViewerRegion* region = gAgent.getRegion();
    return region && isAgentAvatarValid() && region->getCentralBakeVersion() == 0
        && !region->getCapability("UploadBakedTexture").empty();
}

void JVLocalBake::requestBake()
{
    if (!active()) return;
    if (!sIdleAdded)
    {
        gIdleCallbacks.addFunction(idle, nullptr);
        sIdleAdded = true;
    }
    // Often called from a coroutine, which can run while the main loop is paused halfway
    // through drawing a frame. Starting a bake there re-enters the renderer (a freeze on
    // 2026-12-27), so the idle step, between frames, does it.
    sRequested = true;
}

void JVLocalBake::onCompositeFinal(LLViewerTexLayerSetBuffer* buffer, const LLViewerTexLayerSet* layer_set)
{
    if (!sPending || !buffer || !layer_set || !isAgentAvatarValid()) return;
    const S32 baked = bakedIndexOf(layer_set);
    if (baked < 0) return;
    Slot& slot = sSlots[baked];
    if (!slot.wanted || slot.readback || slot.done) return;
    slot.readback = true;
    const U32 generation = sGeneration;
    if (!buffer->requestVKReadback([generation, baked](std::vector<U8>&& rgba, U32 w, U32 h)
        {
            std::lock_guard<std::mutex> lock(sReadyMutex);
            sReady.push_back(ReadyImage{ generation, baked, std::move(rgba), w, h });
        }))
    {
        slot.readback = false;   // no GPU target yet: the next final render asks again
    }
}
