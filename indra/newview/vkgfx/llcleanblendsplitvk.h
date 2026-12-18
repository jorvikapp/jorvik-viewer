/**
 * @file llcleanblendsplitvk.h
 * @brief Split transparency (RenderVKBlendSplit) for the Vulkan clean renderer's static alpha-blended surfaces:
 *        the per-layer forward lighting replaced by a translucency lighting volume, the front layer lit once
 *        per pixel.
 *
 * clean_bs_common.glsl has the stages and the data; per frame (outside any scope, before pass 2a):
 *   recordVolume   A  the translucency lighting volume (a fullscreen pass over a 2D layout of the froxel cells)
 *   beginPick / endPick, beginFront / endFront
 *                  B  the static alpha lists of both water sides: B1 the front layer's priority key (pickPipe(), depth
 *                     only: the nearest qualifying layer, else the nearest layer at all -- each pass draws the lists
 *                     twice, setPickClass; clean_bs_common.glsl THE FRONT PRIORITY), B2 the lists again EQUAL against it
 *                     into the front surface (frontPipe(): one decode and write per pixel, F5 the true depth). The
 *                     renderer draws the lists: its buffers, counters, VS streams, draw sets
 *   beginLight / endLight
 *                  C  the front layer lit once per pixel by the unified 2-pass auxiliary deferred split
 *                     (clean_deferred_light.comp AuxBase + AuxLocal with DEFER_FLAG_XLU; the renderer dispatches
 *                     them with xluSet() at set 2 -- this module's twin of the deferred set over the front surface):
 *                     no pipeline of its own
 * and inside pass 2, at the static lists' place: the renderer draws them with blendPipe() (stage D: every layer from
 * the volume, the front layer from C) -- or, under MBOIT, MBOIT's shade pass with blendMbPipe() -- and
 * recordSlice() for the volume slice view.
 *
 * PARAMS: a uniform block in the module's set, written in the command stream (writeParams: vkCmdUpdateBuffer,
 * outside any scope, before stage A) -- never by the host while a frame in flight may read it.
 *
 * MEMORY (bounded; freed after ~10 s unused, everything with the setting off): the volume W x H x D cells x
 * 8 B x 10 images (lighting ping-pong 2 x 4, the tail 2) -- resolution-independent; the front surface 44 B per render
 * pixel (F0 4 + F1 8 + F2 4 + F3 4 + F4 8 + F5 4 + the pick key depth 4 + the lit colour 8). Dedicated allocations: the G-buffer is NOT
 * dead in this window whenever one-frame-latency GI runs or DLSS Ray Reconstruction reads its guides (see
 * llcleanalphamboitvk.h). An allocation failure returns false (today's sorted path that frame), logged, retried in
 * 5 s.
 *
 * Never in stereo, snapshots, orthographic views, the transparent avatar layer, lit debug views / Highlight
 * Transparent (the renderer keeps the sorted path there, logged).
 */
#ifndef LL_LLCLEANBLENDSPLITVK_H
#define LL_LLCLEANBLENDSPLITVK_H

#include "vk_device.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"

#include <cstdint>

class LLCleanBlendSplitVK
{
public:
    struct Build
    {
        VkDeviceContext* ctx = nullptr;
        GraphicsPipelineDesc alphaDesc;     // the live LIT_ALPHA state (plain, mDrawLayout): stage D's / B's template
        // the live LIT_RIG_ALPHA state (the rigged VS's vertex input, the exact depth test against the pass's depth --
        // the avatar alpha depth when built): the RIGGED copies' template (no module: the rigged VS is ours to make)
        GraphicsPipelineDesc rigDesc;
        bool rt = false;                    // build the ray-query twins (volume, front light)
        VkDescriptorSetLayout dslDraw0 = VK_NULL_HANDLE, dslDraw1 = VK_NULL_HANDLE;
        VkDescriptorSetLayout dslRt = VK_NULL_HANDLE;   // the RT consumer set (set 3 of the twins)
        VkDescriptorSetLayout dslMb = VK_NULL_HANDLE;   // MBOIT's set (set 2 of blendMbPipe; null: not built)
        VkDescriptorSetLayout dslDefer = VK_NULL_HANDLE;   // the deferred lighting set (stage C: its twin, xluSet())
        uint32_t pushBytes = 16;
        const VkSpecializationInfo* spec = nullptr;      // the lit FS's live specialization
        uint64_t specKey = 0;
        bool generic = false;
        VkFormat hdrFormat = VK_FORMAT_UNDEFINED, glowFormat = VK_FORMAT_UNDEFINED;
        VkFormat reactFormat = VK_FORMAT_UNDEFINED, depthFormat = VK_FORMAT_UNDEFINED;
        VkFormat mbGlowFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
        uint32_t mbMode = 1u;   // 1 = 4 power moments, 2 = 6 power moments (specializes lean MBOIT shade FS)
    };
    // The params block (clean_bs_common.glsl BsParamsBlock, std140).
    struct Params
    {
        float vp[16];
        float ivp[16];
        float pvp[16];
        float cam[4];
        float fwd[4];
        float grid[4];
        float pfwd[4];
        float knobs[4];
        uint32_t flags[4];
        uint32_t tile[4];
    };
    static_assert(sizeof(Params) == 304, "clean_bs_common.glsl BsParamsBlock");
    // clean_bs_common.glsl BSF_*
    static constexpr uint32_t kFlagFront = 1u, kFlagHistory = 2u, kFlagCascade = 4u, kFlagLocal = 8u, kFlagProbes = 16u,
                              kFlagTrace = 32u, kFlagPost = 64u, kFlagReflOnly = 128u;
    static constexpr uint32_t kDebugSlice = 2u;   // BSD_SLICE (the overlay pass)

    static constexpr VkFormat kVolFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr VkFormat kF0Format = VK_FORMAT_R8G8B8A8_SRGB;
    static constexpr VkFormat kF1Format = VK_FORMAT_R16G16B16A16_SFLOAT;
    static constexpr VkFormat kF2Format = VK_FORMAT_R8G8B8A8_UNORM;
    static constexpr VkFormat kF3Format = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    static constexpr VkFormat kF4Format = VK_FORMAT_R32G32_UINT;
    // F5: the front layer's TRUE reversed-Z depth (0 = none). The pick's depth attachment holds the priority key instead
    // (clean_bs_common.glsl THE FRONT PRIORITY): stage C, its scan and RT FRONT read F5.
    static constexpr VkFormat kF5Format = VK_FORMAT_R32_SFLOAT;
    // Winner-ID format aliased onto mFront[5] during g_bs_pick (0 extra VRAM; compatible 32-bit R32_UINT view).
    static constexpr VkFormat kPickIdFormat = VK_FORMAT_R32_UINT;
    static constexpr uint32_t kFrontCount = 6u;   // F0-F5
    // The fallback class's viewport depth range [0, kFallbackDepthMax] (clean_bs_common.glsl BS_FB_DEPTH_SCALE: 2^-64,
    // exact; the front depth is D32_SFLOAT)
    static constexpr float kFallbackDepthMax = 0x1p-64f;
    static constexpr VkFormat kLitFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

    LLCleanBlendSplitVK() = default;
    ~LLCleanBlendSplitVK() = default;   // destroy() is explicit
    LLCleanBlendSplitVK(const LLCleanBlendSplitVK&) = delete;
    LLCleanBlendSplitVK& operator=(const LLCleanBlendSplitVK&) = delete;

    // True when the pipelines are installed. NEVER BLOCKS: one background job per pipeline; the new set is
    // installed only when every job of the round finished (the frame keeps the sorted path until then).
    bool ensurePipelines(const Build& b);
    bool pipelinesPending() const;
    void cancelJobs();
    // The volume (W x H x D cells) and optional front surface (render size). False: the sorted path this frame.
    bool ensureTargets(VkDeviceContext* ctx, uint32_t w, uint32_t h, uint32_t d, uint32_t rw, uint32_t rh,
                       bool wantFront = true);
    // V14: optional multi-phase alias arenas for main-view (slot 0) transient front targets (mFront[0..5] + mLit)
    // and pick depth (mFrontDepth). Call once before ensureTargets; offscreen / mirror slots stay dedicated.
    void setAliasArenas(VkAliasArena* color, uint32_t frontSlot0, uint32_t litSlot,
                        VkAliasArena* depth, uint32_t depthSlot)
    {
        mColorAlias = color; mFrontSlot0 = frontSlot0; mLitSlot = litSlot;
        mDepthAlias = depth; mDepthSlot = depthSlot;
    }
    bool frontAliased() const { return mFrontAliased; }
    bool depthAliased() const { return mDepthAliased; }
    // Ensure aliased front / lit images hold their descriptor layouts on frames where stage B / C did not run
    // (called in E2, strictly after W0 lighting).
    void ensureFrontLayoutsForUnused(VkCommandBuffer cmd);
    // The 2D layout of the volume pass: tiles per row and the viewport.
    uint32_t tilesPerRow() const { return mTilesX; }

    // Inputs for Stage A (recordVolume): draw sets + view index for clean_bs_volume.comp, plus optional
    // 3D alpha AABB occupancy sources (static + rigged alpha lists, instances, slots, LOD groups, counters,
    // rig cache, avatar joints). Null instances/counters or forceFallback2D falls back to full 2D slices up
    // to column far depth zo (still indirect compute, still skips persistently-empty zero stores).
    struct VolumeInputs
    {
        VkDescriptorSet drawSet0 = VK_NULL_HANDLE;
        VkDescriptorSet drawSet1 = VK_NULL_HANDLE;
        uint32_t        viewIdx  = 0;
        VkBuffer instances = VK_NULL_HANDLE; uint64_t instancesSerial = 0;
        VkBuffer slots     = VK_NULL_HANDLE; uint64_t slotsSerial     = 0;
        VkBuffer lodGroups = VK_NULL_HANDLE; uint64_t lodGroupsSerial = 0;
        VkBuffer counters  = VK_NULL_HANDLE; uint64_t countersSerial  = 0;
        VkBuffer cmdA      = VK_NULL_HANDLE; uint64_t cmdASerial      = 0;
        VkBuffer cmdAP     = VK_NULL_HANDLE; uint64_t cmdAPSerial     = 0;
        VkBuffer cmdRA     = VK_NULL_HANDLE; uint64_t cmdRASerial     = 0;
        VkBuffer cmdRAP    = VK_NULL_HANDLE; uint64_t cmdRAPSerial    = 0;
        VkBuffer rigCache  = VK_NULL_HANDLE; uint64_t rigCacheSerial  = 0;
        VkBuffer avJoints  = VK_NULL_HANDLE; uint64_t avJointsSerial  = 0;
        VkBuffer materials = VK_NULL_HANDLE; uint64_t materialsSerial = 0;
        uint32_t bucketCap = 0;
        bool     hasRigged = false;
        bool     blendGbuf = false;
        bool     hlAlpha   = false;
        bool     forceFallback2D = false;
        float    palEye[3] = {};
        float    timeSec   = 0.f;
    };

    // (the _RIG pipelines: the same modules over the rigged VS / vertex input -- avatar alpha, the rigged lists; #1678)
    enum Pipe : uint32_t { P_VOLUME = 0, P_VOLUME_RT, P_COL_FAR, P_FRONT_SCAN, P_FRONT, P_BLEND, P_BLEND_MB, P_SLICE, P_PICK,
                           P_PICK_RIG, P_FRONT_RIG, P_BLEND_RIG, P_BLEND_MB_RIG,
                           P_PICK_LEAN, P_PICK_RIG_LEAN, P_PICK_FB_LEAN, P_PICK_RIG_FB_LEAN,
                           P_FRONT_LEAN, P_FRONT_RIG_LEAN,
                           P_BLEND_AV_LEAN, P_BLEND_MB_LEAN, P_BLEND_MB_RIG_LEAN, P_DEPTH_SEED,
                           P_PICK_SCAN, P_PICK_COMPACT, P_VOL_OCC, P_VOL_COMPACT, P_COUNT };
    bool ready() const { return mReady; }
    bool rtBuilt() const { return mReady && mLive[P_VOLUME_RT]; }
    void setLeanPipes(bool pickLean, bool frontLean, bool mbLean = false)
    {
        mPickLean = pickLean; mFrontLean = frontLean; mMbLean = mbLean;
    }
    VkPipeline pickPipe() const { return (mReady && mPickLean && mLive[P_PICK_LEAN]) ? mLive[P_PICK_LEAN] : (mReady ? mLive[P_PICK] : VK_NULL_HANDLE); }
    // The rigged lists' copies (null: that copy failed -- the rigged lists keep the sorted forward path)
    VkPipeline pickRigPipe() const { return (mReady && mPickLean && mLive[P_PICK_RIG_LEAN]) ? mLive[P_PICK_RIG_LEAN] : (mReady ? mLive[P_PICK_RIG] : VK_NULL_HANDLE); }
    // Lean Pass 2 fallback pick pipes (Full front mode only: drop bsPickReflects & v_uv_raw).
    VkPipeline pickFallbackPipe() const { return (mReady && mPickLean && mLive[P_PICK_FB_LEAN]) ? mLive[P_PICK_FB_LEAN] : pickPipe(); }
    VkPipeline pickRigFallbackPipe() const { return (mReady && mPickLean && mLive[P_PICK_RIG_FB_LEAN]) ? mLive[P_PICK_RIG_FB_LEAN] : pickRigPipe(); }
    VkPipeline frontRigPipe() const { return (mReady && mFrontLean && mLive[P_FRONT_RIG_LEAN]) ? mLive[P_FRONT_RIG_LEAN] : (mReady ? mLive[P_FRONT_RIG] : VK_NULL_HANDLE); }
    VkPipeline blendRigPipe() const { return mReady ? mLive[P_BLEND_RIG] : VK_NULL_HANDLE; }
    VkPipeline blendAvPipe() const { return (mReady && mMbLean && mLive[P_BLEND_AV_LEAN]) ? mLive[P_BLEND_AV_LEAN] : (mReady ? mLive[P_BLEND] : VK_NULL_HANDLE); }
    VkPipeline blendMbRigPipe(uint32_t mode = 1u) const
    {
        if (!mReady) return VK_NULL_HANDLE;
        const uint32_t m = mode == 2u ? 2u : 1u;
        if (mMbLean && mLiveMbMode == m && mLive[P_BLEND_MB_RIG_LEAN]) return mLive[P_BLEND_MB_RIG_LEAN];
        return mLive[P_BLEND_MB_RIG];
    }
    VkPipeline frontPipe() const { return (mReady && mFrontLean && mLive[P_FRONT_LEAN]) ? mLive[P_FRONT_LEAN] : (mReady ? mLive[P_FRONT] : VK_NULL_HANDLE); }
    VkPipeline pickPipeLean() const { return (mReady && mLive[P_PICK_LEAN]) ? mLive[P_PICK_LEAN] : (mReady ? mLive[P_PICK] : VK_NULL_HANDLE); }
    VkPipeline pickRigPipeLean() const { return (mReady && mLive[P_PICK_RIG_LEAN]) ? mLive[P_PICK_RIG_LEAN] : (mReady ? mLive[P_PICK_RIG] : VK_NULL_HANDLE); }
    VkPipeline frontPipeLean() const { return (mReady && mLive[P_FRONT_LEAN]) ? mLive[P_FRONT_LEAN] : (mReady ? mLive[P_FRONT] : VK_NULL_HANDLE); }
    VkPipeline frontRigPipeLean() const { return (mReady && mLive[P_FRONT_RIG_LEAN]) ? mLive[P_FRONT_RIG_LEAN] : (mReady ? mLive[P_FRONT_RIG] : VK_NULL_HANDLE); }
    VkPipeline blendPipe() const { return mReady ? mLive[P_BLEND] : VK_NULL_HANDLE; }
    VkPipeline blendMbPipe(uint32_t mode = 1u) const
    {
        if (!mReady) return VK_NULL_HANDLE;
        const uint32_t m = mode == 2u ? 2u : 1u;
        if (mMbLean && mLiveMbMode == m && mLive[P_BLEND_MB_LEAN]) return mLive[P_BLEND_MB_LEAN];
        return mLive[P_BLEND_MB];
    }
    VkFormat   liveMbGlowFormat() const { return mReady ? mLiveMbGlowFormat : VK_FORMAT_B10G11R11_UFLOAT_PACK32; }
    uint32_t   liveMbMode() const { return mReady ? mLiveMbMode : 0u; }

    // Once per frame, outside any scope, before stage A: flips the parity (this frame's volume images), then the
    // params update. history: the previous build is a valid history for this one (the caller's knowledge: grid,
    // range and camera continuity).
    void beginFrame(VkCommandBuffer cmd, const Params& p);
    // Sync Pass V1's 3D alpha occupancy descriptor set when any alpha SSBO handle/serial or mVolWork moved
    // (rare buffer growth: one device wait, matching syncDeferSet).
    void syncVolumeOcc(const VolumeInputs& in);
    // A: Stage A0 (column far opaque depth) + Pass V0 (clear occ/counters) + Pass V1 (3D alpha AABB froxel
    // occupancy) + Pass V2 (compaction + per-parity stale clear) + Pass V3 (indirect compute lighting).
    // Graphics draw set 0 must still be bound by caller for Stage A0 (P_COL_FAR); compute sets come from `in`.
    void recordVolume(VkCommandBuffer cmd, const VolumeInputs& in, VkDescriptorSet rtSet);
    // B1 THE PICK: prepPick transitions the front depth to DEPTH[_STENCIL]_ATTACHMENT_OPTIMAL; recordPickDepthSeed
    // (when D32S8 stencil class mode is active) seeds depth with #731-pushed-back opaque depth and clears stencil to 0
    // so hardware Early-Z rejects occluded alpha before bsPickMain; beginPick opens the pick scope (LOAD if seeded,
    // CLEAR otherwise); endPick ends the scope.
    void prepPick(VkCommandBuffer cmd);
    bool canSeedPickDepth() const { return mReady && mUseStencilClass && mLive[P_DEPTH_SEED] != VK_NULL_HANDLE; }
    void recordPickDepthSeed(VkCommandBuffer cmd);
    void beginPick(VkCommandBuffer cmd, bool seeded = false);
    void endPick(VkCommandBuffer cmd);
    // B1 -> B2 WINNER COMPACTION: scans mPickIdView (R32_UINT view of mFront[5]) into winBits and compacts
    // the 16 pre-filtered pick command lists in-place so g_bs_front submits only winning draws per class.
    void syncPickCompactBuffers(VkBuffer winBits, VkBuffer pickCmd, VkBuffer splitCtr);
    bool canCompactPick() const;
    void recordPickCompact(VkCommandBuffer cmd, VkBuffer winBits, uint32_t cap);
    // THE FRONT PRIORITY (clean_bs_common.glsl): inside the pick's and the front surface's scopes the renderer draws the
    // lists twice -- setPickClass/setFrontClass(false) (the qualifying class), then true (the fallback class). With
    // D32_SFLOAT_S8_UINT both classes run at full [0, 1] depth precision distinguished by stencil bits (0x02 qualifying,
    // 0x01 fallback, 0x00 empty); without D32S8, fallback falls back to viewport depth range [0, kFallbackDepthMax].
    void setPickClass(VkCommandBuffer cmd, bool fallback) const;
    void setFrontClass(VkCommandBuffer cmd, bool fallback) const;
    bool useStencilClass() const { return mUseStencilClass; }
    bool fallbackClassOk() const
    {
        return mUseStencilClass || mDepthFormat == VK_FORMAT_D32_SFLOAT || mDepthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT;
    }
    // B2: prepFront synchronizes B1's depth/stencil writes -> B2's EQUAL reads in DEPTH[_STENCIL]_ATTACHMENT_OPTIMAL
    // (no layout transition / decompression before B2) plus last frame's surface reads -> B2's writes; beginFront opens
    // the front surface's scope (F2 / F4 / F5 cleared, depth/stencil LOAD+STORE_OP_NONE); endFront ends it; publishFront
    // publishes F0-F5 -> SHADER_READ_ONLY_OPTIMAL (mFrontDepth is never sampled).
    void prepFront(VkCommandBuffer cmd);
    void beginFront(VkCommandBuffer cmd);
    void endFront(VkCommandBuffer cmd);
    void publishFront(VkCommandBuffer cmd);
    // C: the deferred set's twin -- b0-b3 the front surface (F0-F3 hold the G-buffer's encoding), b4 the front depth (F5),
    // b5 the lit colour (storage, 2D array view), b6 a 1 x 1 placeholder (the kernel stores no glow under XLU), b7-b12
    // copied from the renderer's deferred set (syncDeferSet: when its generation moved -- one device wait). Null: C
    // cannot run (the caller keeps BSF_FRONT off: every layer from the volume).
    VkDescriptorSet xluSet() const { return (mXluSet && mXluWritten && mXluGen != ~0ull) ? mXluSet : VK_NULL_HANDLE; }
    void syncDeferSet(VkDescriptorSet src, uint64_t gen, bool clock);
    // C's front-depth scan: builds the compacted active 16x16 tile list + 3 indirect dispatch commands
    // (offset 0: AuxBase {active16, 4, 1}, offset 12: AuxLocal froxel {active16, 1, 1}, offset 24: AuxLocal 2D bbox)
    // + 1-bit-per-16x16-tile occupancy mask for clean_bs_col_far.frag.
    void recordFrontScan(VkCommandBuffer cmd);
    VkBuffer lightCmdBuffer() const
    {
        return (mReady && mLive[P_FRONT_SCAN] && mScanSet && mLightCmd.buffer
                && mScanMaxTiles16 > 0u && mScanMaxTiles16 <= 65535u) ? mLightCmd.buffer : VK_NULL_HANDLE;
    }
    // C's barriers around the renderer's dispatch: the surface's / the depth's writes and last frame's D reads of the
    // lit colour -> the compute; the compute's stores -> D's sampled reads.
    void beginLight(VkCommandBuffer cmd);
    void endLight(VkCommandBuffer cmd);
    // The module's set at 2 for blendPipe() / frontPipe(), at 3 (after MBOIT's) for blendMbPipe().
    void bindSet(VkCommandBuffer cmd) const;
    void bindSetMb(VkCommandBuffer cmd) const;
    // Inside pass 2: the volume slice view (RenderVKBlendSplitDebug 2).
    void recordSlice(VkCommandBuffer cmd);

    // (rt-front-split) the current slot's front surface for RT FRONT (the renderer's set 5 of the RT layout): F0-F2 and the
    // identity F4 (GENERAL), the front depth (F5: the true depth, GENERAL). Null before the targets exist.
    VkImageView frontView(uint32_t i) const { return i < kFrontCount ? mFront[i].view : VK_NULL_HANDLE; }
    VkImageView frontDepthView() const { return mFront[5].view; }
    uint64_t volumeBytes() const;
    uint64_t frontBytes() const;
    uint32_t volW() const { return mVw; }
    uint32_t volH() const { return mVh; }
    uint32_t volD() const { return mVd; }
    bool volumeFresh() const { return mFresh; }
    void freeTargets();
    void destroy(VkDevice dev);

    // TARGET SLOTS (#1678: the split runs in snapshots / live capture / the transparent avatar layer too): slot 0 the
    // main view, slot 1 the offscreen renders, slot 2 the planar mirror's view (split-followup-4) -- each its own
    // volume, front surface, lit colour and descriptor sets, so a view alternating with the main view never
    // reallocates. selectSlot swaps the active one in (cheap: no GPU work; the sets of a slot are allocated on its
    // first use). Call it before ensureTargets; a secondary view selects slot 0 again when it is done.
    static constexpr uint32_t kSlotOffscreen = 1u, kSlotMirror = 2u, kSlots = 3u;
    void selectSlot(uint32_t slot);
    // The set D binds at set 2 this recording (the cluster LOD alpha lists bind it in their own layout).
    VkDescriptorSet currentSet() const { return mDset[mParity]; }
    // A descriptor set layout IDENTICAL to the split's (pipeline-layout compatible by definition): for the layouts
    // other modules build around the split's set (the cluster LOD alpha lists). The caller owns it.
    static VkResult createSetLayout(VkDevice dev, VkDescriptorSetLayout* out, const char* name);
    uint32_t slot() const { return mActiveSlot; }
    // An INACTIVE slot's bytes / free (the renderer frees the offscreen slot after ~10 s unused, the mirror's with the
    // mirror's 30 s release). The active slot reports 0 / is not freed (freeTargets frees it).
    uint64_t slotBytes(uint32_t slot) const;
    void freeSlot(uint32_t slot);
    uint64_t otherSlotBytes() const { return slotBytes(kSlotOffscreen); }
    void freeOtherSlot() { freeSlot(kSlotOffscreen); }

private:
    void destroyPipelines(VkDevice dev);
    void destroyStage(VkDevice dev);
    void writeSets();

    VkDeviceContext*      mCtx = nullptr;
    VkDescriptorSetLayout mDsl = VK_NULL_HANDLE;
    VkDescPool            mPool;
    VkDescriptorSet       mDset[2] = {};
    VkPipelineLayout      mLayout = VK_NULL_HANDLE;        // {draw0, draw1, mDsl} (graphics)
    VkPipelineLayout      mVolCompLayout = VK_NULL_HANDLE; // {draw0, draw1, mDsl} (compute: P_VOLUME)
    VkPipelineLayout      mVolCompLayoutRt = VK_NULL_HANDLE; // {draw0, draw1, mDsl, RT} (compute: P_VOLUME_RT)
    VkPipelineLayout      mVolCompactLayout = VK_NULL_HANDLE; // {mDsl} (compute: P_VOL_COMPACT)
    VkDescriptorSetLayout mVolOccDsl = VK_NULL_HANDLE;     // Pass V1 3D occupancy descriptor set layout
    VkPipelineLayout      mVolOccLayout = VK_NULL_HANDLE;  // {mVolOccDsl} (compute: P_VOL_OCC)
    VkDescPool            mVolOccPool;
    VkPipelineLayout      mLayoutMb = VK_NULL_HANDLE;      // {draw0, draw1, MBOIT, mDsl}
    VkSampler             mSampler = VK_NULL_HANDLE;
    GpuBuffer             mParams;

    VkPipeline mLive[P_COUNT] = {};
    VkPipeline mStage[P_COUNT] = {};
    PipelineJobSlot mSlot[P_COUNT];
    double     mSince[P_COUNT] = {};
    bool       mInRound = false;
    double     mRoundSince = 0.0;
    bool       mReady = false;
    bool       mPickLean = false, mFrontLean = false, mMbLean = false;
    uint64_t   mBuiltKey = ~0ull;
    bool       mWantRt = false, mStageRt = false;
    bool       mWantMb = false;
    VkFormat   mBuiltFormats[4] = {};
    VkFormat   mBuiltMbGlowFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    VkFormat   mStageMbGlowFormat = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    VkFormat   mLiveMbGlowFormat  = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    uint32_t   mBuiltMbMode = 1u, mStageMbMode = 1u, mLiveMbMode = 0u;
    double     mRetryBuildAt = 0.0;

    // The volume: [p][0..3] the lighting (SH R, G, B, sun) of parity p, [2][0 / 1] the tail (offset, slope),
    // mColFar (W x H R32F: column 3x3 farthest opaque depth), and mVolWork (header + occCur + occWritten[2] + activeCells).
    GpuImage   mVol[2][4];
    GpuImage   mPost[2];
    GpuImage   mColFar;
    GpuBuffer  mVolWork;
    uint32_t   mVolOccWords = 0;
    uint32_t   mOccInitMask = 0x3u;
    VkDescriptorSet mVolOccSet = VK_NULL_HANDLE;
    VkBuffer   mVolOccBound[13] = {};
    uint64_t   mVolOccSerial[13] = {};
    bool       mVolOccWritten = false;
    bool       mVolOccRigCacheValid = false;
    bool       mVolOccAvJointsValid = false;
    bool       mVolOccMaterialsValid = false;
    // The front surface F0-F5 (F5 its true depth), the pick key depth (B1 / B2's attachment), the lit colour.
    GpuImage   mFront[kFrontCount];
    VkImageView mPickIdView = VK_NULL_HANDLE;   // R32_UINT mutable view of mFront[5] during g_bs_pick -> pick scan
    GpuImage   mFrontDepth;
    GpuImage   mLit;          // (storage + sampled; arrayView: the kernel's image2DArray)
    GpuImage   mGlowDummy;    // (1 x 1, the glow target's format; arrayView bound at b6, never stored to)
    VkFormat   mGlowFormat = VK_FORMAT_UNDEFINED;
    VkDescriptorSetLayout mDslDefer = VK_NULL_HANDLE;   // (the renderer's: not owned)
    VkDescPool mXluPool;
    VkDescriptorSet mXluSet = VK_NULL_HANDLE;
    bool       mXluWritten = false;   // b0-b6 written for the current targets
    uint64_t   mXluGen = ~0ull;       // the deferred set's generation b7-b12 were copied from
    // Stage C indirect dispatch scan (clean_bs_front_scan.comp): scans F5 -> mLightCmd (header + compacted 16x16 tiles + occ bitmask).
    VkDescriptorSetLayout mScanDsl = VK_NULL_HANDLE;
    VkPipelineLayout      mScanLayout = VK_NULL_HANDLE;
    VkDescPool            mScanPool;
    VkDescriptorSet       mScanSet = VK_NULL_HANDLE;
    GpuBuffer             mLightCmd;
    uint32_t              mScanMaxTiles16 = 0;
    // Stage B1 winner scan + in-place compaction (clean_bs_pick_scan.comp + clean_bs_pick_compact.comp).
    VkDescriptorSetLayout mPickScanDsl = VK_NULL_HANDLE;
    VkPipelineLayout      mPickScanLayout = VK_NULL_HANDLE;
    VkDescPool            mPickScanPool;
    VkDescriptorSet       mPickScanSet = VK_NULL_HANDLE;
    VkImageView           mPickScanBoundView = VK_NULL_HANDLE;
    VkBuffer              mPickScanBoundWinBits = VK_NULL_HANDLE;
    VkDescriptorSetLayout mPickCompactDsl = VK_NULL_HANDLE;
    VkPipelineLayout      mPickCompactLayout = VK_NULL_HANDLE;
    VkDescPool            mPickCompactPool;
    VkDescriptorSet       mPickCompactSet = VK_NULL_HANDLE;
    VkBuffer              mPickCompactBoundWinBits = VK_NULL_HANDLE;
    VkBuffer              mPickCompactBoundCmd = VK_NULL_HANDLE;
    VkBuffer              mPickCompactBoundCtr = VK_NULL_HANDLE;
    VkFormat   mDepthFormat = VK_FORMAT_UNDEFINED;
    VkFormat   mPickDepthFormat = VK_FORMAT_UNDEFINED;
    bool       mUseStencilClass = false;
    uint32_t   mVw = 0, mVh = 0, mVd = 0, mTilesX = 1, mTilesY = 1, mW = 0, mH = 0;
    uint32_t   mParity = 0;
    bool       mFresh = true;
    bool       mFrontFresh = true;
    double     mRetryAt = 0.0;
    // V14: multi-phase alias arena state (slot 0 only).
    VkAliasArena* mColorAlias = nullptr;
    VkAliasArena* mDepthAlias = nullptr;
    uint32_t      mFrontSlot0 = 0, mLitSlot = 0, mDepthSlot = 0;
    bool          mFrontAliased = false, mDepthAliased = false;
    uint64_t      mFrontAliasEpoch = 0, mDepthAliasEpoch = 0;
    // Shared 1x1 stub views bound in mDset[p] when a slot runs without front targets (RenderVKBlendSplitFront 0 / mirror).
    GpuImage      mFrontStubF;     // RGBA8_UNORM (SHADER_READ_ONLY_OPTIMAL): F0-F3, F5
    GpuImage      mFrontStubU;     // RG32_UINT   (SHADER_READ_ONLY_OPTIMAL): F4 (uBsKey)
    GpuImage      mFrontStubLit;   // RGBA8_UNORM (GENERAL): uBsLit

    // The inactive slots (selectSlot swaps these with the members above, field by field; mStore[mActiveSlot] is the
    // empty husk of the slot the members hold).
    struct SlotState
    {
        VkDescriptorSet dset[2] = {};
        VkDescriptorSet xluSet = VK_NULL_HANDLE;
        VkDescriptorSet scanSet = VK_NULL_HANDLE;
        VkDescriptorSet pickScanSet = VK_NULL_HANDLE;
        VkImageView pickScanBoundView = VK_NULL_HANDLE;
        VkBuffer    pickScanBoundWinBits = VK_NULL_HANDLE;
        VkDescriptorSet volOccSet = VK_NULL_HANDLE;
        bool       xluWritten = false;
        uint64_t   xluGen = ~0ull;
        GpuImage   vol[2][4];
        GpuImage   post[2];
        GpuImage   colFar;
        GpuBuffer  volWork;
        uint32_t   volOccWords = 0;
        uint32_t   occInitMask = 0x3u;
        VkBuffer   volOccBound[13] = {};
        uint64_t   volOccSerial[13] = {};
        bool       volOccWritten = false;
        bool       volOccRigCacheValid = false;
        bool       volOccAvJointsValid = false;
        bool       volOccMaterialsValid = false;
        GpuImage   front[kFrontCount];
        VkImageView pickIdView = VK_NULL_HANDLE;
        GpuImage   frontDepth;
        GpuImage   lit;
        GpuImage   glowDummy;
        GpuBuffer  lightCmd;
        uint32_t   scanMaxTiles16 = 0;
        uint32_t   vw = 0, vh = 0, vd = 0, tilesX = 1, tilesY = 1, w = 0, h = 0;
        uint32_t   parity = 0;
        bool       fresh = true;
        bool       frontFresh = true;
        double     retryAt = 0.0;
        bool       frontAliased = false, depthAliased = false;
        uint64_t   frontAliasEpoch = 0, depthAliasEpoch = 0;
    };
    SlotState  mStore[kSlots];
    uint32_t   mActiveSlot = 0;
    void swapSlot(SlotState& o);
};

#endif
