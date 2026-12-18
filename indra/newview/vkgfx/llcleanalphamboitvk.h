/**
 * @file llcleanalphamboitvk.h
 * @brief Moment-based order-independent transparency (RenderVKAlphaMBOIT) for the Vulkan clean
 *        renderer's STATIC (non-avatar) alpha-blended surfaces.
 *
 * After Muenstermann, Krumpen, Klein and Peters 2018, "Moment-Based Order-Independent Transparency"
 * (Proc. ACM CGIT 1(1)), implemented from the paper (clean_mboit.glsl has the passes and the maths).
 * Per water side, outside the pass-2 scope:
 *   beginMoments / endMoments   pass 1: the static alpha list into the moment targets (additive, render
 *                               or half resolution; the scene depth is tested in the FS: #731 tolerance)
 *                               + the nearest layer's warped depth (MIN): every T is relative to it
 *   recordCutoff                pass 2: fullscreen, the cutoff depth (shaded T below eps) (+ the opaque depth)
 *   beginShade / endShade       pass 3: the alpha lists again with the split transparency's D under MBOIT
 *                               (LLCleanBlendSplitVK), early-Z against the cutoff depth, into the colour / glow
 *                               sums and the multiplicative revealage (#1678: no lit shade of MBOIT's own)
 * and inside the pass-2 scope, at the static list's place in the blend order:
 *   recordResolve               the composite over the scene (+ glow, + the reactive mask)
 * The renderer draws the lists (its buffers, counters, VS streams, draw sets) with momentsPipe() / momentsRigPipe()
 * (#1678: the RIGGED lists -- avatar alpha -- too, the rigged VS) and the split's D; the static lists' world-only VS
 * (CLEAN_VS_MB_WORLD) collapses the worn rigid attachments, which the renderer draws sorted (AVD_PREPASS_PUSH) after
 * the resolve.
 *
 * PARAMS: a 64-byte uniform block in the module's set, written in the command stream (writeParams:
 * vkCmdUpdateBuffer, outside any scope, before the first pass of the frame) -- never by the host while
 * a frame in flight may read it.
 *
 * MEMORY (bounded, render size; freed after ~10 s unused and with the mode off): moments 24 B / moment px
 * (mode 1: RGBA32F + RG32F) or 32 B (mode 2: 2 x RGBA32F), + 4 B the nearest layer (R32F, MIN), at render or
 * half resolution, + 4 B cutoff
 * depth + 18 B shade sums (2 x RGBA16F + R16F) per render px. Dedicated allocations: the G-buffer --
 * the obvious dead target -- is NOT dead in this window whenever one-frame-latency GI runs (its async
 * q_gi_lag segment samples G0..G3 until after pass 2) or DLSS Ray Reconstruction reads its guides after
 * the resolve; see agents/claude_mboit_report.md. An allocation failure returns false (the sorted path
 * that frame), logged, retried in 5 s.
 *
 * Never in stereo, snapshots, debug views / Highlight Transparent or orthographic views (the renderer
 * keeps the sorted path there).
 */
#ifndef LL_LLCLEANALPHAMBOITVK_H
#define LL_LLCLEANALPHAMBOITVK_H

#include "vk_device.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"

#include <cstdint>

class LLCleanAlphaMBOITVK
{
public:
    struct Build
    {
        VkDeviceContext* ctx = nullptr;
        GraphicsPipelineDesc statDesc[1];   // the live LIT_ALPHA state (plain, mDrawLayout)
        // (#1678) the live LIT_RIG_ALPHA state: the rigged lists' moments (avatar alpha in MBOIT); no layout: not built
        GraphicsPipelineDesc rigDesc;
        uint32_t mode = 1;                  // 1 = 4 power moments, 2 = 6 power moments
        VkDescriptorSetLayout dslDraw0 = VK_NULL_HANDLE, dslDraw1 = VK_NULL_HANDLE;
        uint32_t pushBytes = 16;
        const VkSpecializationInfo* spec = nullptr;      // the lit FS's live specialization
        uint64_t specKey = 0;
        bool generic = false;
        VkFormat hdrFormat = VK_FORMAT_UNDEFINED, glowFormat = VK_FORMAT_UNDEFINED;
        VkFormat reactFormat = VK_FORMAT_UNDEFINED, depthFormat = VK_FORMAT_UNDEFINED;
    };
    // The params block (clean_mboit.glsl MbParamsBlock, std140).
    struct Params
    {
        float warp[4];
        float knobs[4];
        uint32_t sizes[4];
        uint32_t flags[4];
    };
    static_assert(sizeof(Params) == 64, "clean_mboit.glsl MbParamsBlock");

    static constexpr VkFormat kMomAFormat   = VK_FORMAT_R32G32B32A32_SFLOAT;
    static constexpr VkFormat kMomB1Format  = VK_FORMAT_R32G32_SFLOAT;          // mode 1: b0, count
    static constexpr VkFormat kMomB2Format  = VK_FORMAT_R32G32B32A32_SFLOAT;    // mode 2: b0, b5, b6, count
    static constexpr VkFormat kSumFormat    = VK_FORMAT_R16G16B16A16_SFLOAT;
    // Compact glow sum format for normal frames (4 B/px vs 8 B/px RGBA16F; clean_mb_resolve.frag detects
    // touched pixels via S.a > 0 || R < 1 || any(G.rgb > 0)). MBD_TRANS/MBD_COUNT debug views use kSumFormat.
    static constexpr VkFormat kGlowFormat   = VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    static constexpr VkFormat kRevealFormat = VK_FORMAT_R16_SFLOAT;
    // The nearest layer's warped depth per moment texel (MIN blend; clean_mboit.glsl mbNearRef): fp32, an fp16
    // depth drifts the reference by up to half an ulp of the warp.
    static constexpr VkFormat kNearFormat   = VK_FORMAT_R32_SFLOAT;
    // Per-pixel precomputed near fraction Fn = mbNearFraction(zn) (written by P_CUTOFF at render resolution).
    // R16_UNORM is preferred when supported by the device (50% bandwidth/VRAM, 1.5e-5 uniform precision in [0,1]);
    // kNearFnFormat is the fp32 fallback.
    static constexpr VkFormat kNearFnFormat  = VK_FORMAT_R32_SFLOAT;
    static constexpr VkFormat kHalfCutFormat = VK_FORMAT_R32_SFLOAT;
    static constexpr uint32_t kTargets = 8;   // (the cutoff depth apart)

    LLCleanAlphaMBOITVK() = default;
    ~LLCleanAlphaMBOITVK() = default;   // destroy() is explicit
    LLCleanAlphaMBOITVK(const LLCleanAlphaMBOITVK&) = delete;
    LLCleanAlphaMBOITVK& operator=(const LLCleanAlphaMBOITVK&) = delete;

    // True when the set for b.mode is installed (background compile on first use / key change).
    // NEVER BLOCKS: one background job per pipeline (a log line at each start and finish, with its wall time);
    // the new set is installed only when every job of the round finished.
    bool ensurePipelines(const Build& b);
    bool pipelinesPending() const;
    // Stop the running jobs from starting more compiles (a compile already in the driver finishes).
    void cancelJobs();
    // half: the moments at half resolution. glowFormat: kGlowFormat (B10G11R11) normally, kSumFormat for MBD_TRANS/MBD_COUNT.
    // False: the sorted path this frame.
    bool ensureTargets(VkDeviceContext* ctx, uint32_t mode, uint32_t rw, uint32_t rh, bool half,
                       VkFormat glowFormat = kGlowFormat);
    // V14: optional multi-phase alias arenas for transient moment/shade targets and cutoff depth.
    void setAliasArenas(VkAliasArena* color, uint32_t targetSlot0, VkAliasArena* depth, uint32_t depthSlot)
    {
        mColorAlias = color; mTargetSlot0 = targetSlot0;
        mDepthAlias = depth; mDepthSlot = depthSlot;
    }
    bool colorAliased() const { return mColorAliased; }
    bool depthAliased() const { return mDepthAliased; }
    // (#1678: no lit shade of its own -- pass 3 is the split transparency's D under MBOIT, LLCleanBlendSplitVK
    //  blendMbPipe / blendMbRigPipe; the lit tiers -- full, cheap, ray-query, 0.71-0.95M SPIR-V words each -- are gone)
    enum Pipe : uint32_t
    {
        P_MOMENTS = 0, P_MOMENTS_HALF, P_MOMENTS_RIG, P_MOMENTS_RIG_HALF,
        P_MOMENTS_LEAN, P_MOMENTS_HALF_LEAN, P_MOMENTS_RIG_LEAN, P_MOMENTS_RIG_HALF_LEAN,
        P_MOMENTS_RIG_AV, P_MOMENTS_RIG_AV_LEAN,
        P_DEPTH_PUSH, P_TILE_SCAN, P_CUTOFF, P_CUTOFF_HALF, P_SHADE_CLEAR,
        P_AV_DEPTH_MERGE, P_VIS_FILTER, P_RESOLVE, P_COUNT
    };
    void setLeanPipes(bool momentsLean) { mMomentsLean = momentsLean; }
    VkPipeline momentsPipe() const
    {
        if (!mReady) return VK_NULL_HANDLE;
        const uint32_t lean = mHalf ? P_MOMENTS_HALF_LEAN : P_MOMENTS_LEAN;
        if (mMomentsLean && mLive[lean]) return mLive[lean];
        return mLive[mHalf ? P_MOMENTS_HALF : P_MOMENTS];
    }
    // the rigged lists' moments (null: not built -- the rigged lists stay sorted on the split's D)
    VkPipeline momentsRigPipe() const
    {
        if (!mReady) return VK_NULL_HANDLE;
        const uint32_t lean = mHalf ? P_MOMENTS_RIG_HALF_LEAN : P_MOMENTS_RIG_LEAN;
        if (mMomentsLean && mLive[lean]) return mLive[lean];
        return mLive[mHalf ? P_MOMENTS_RIG_HALF : P_MOMENTS_RIG];
    }
    // full-res rigged moments over existing mAvDepth (skips mbDepthKeep & v_world_normal; null in half-res)
    VkPipeline momentsRigAvPipe() const
    {
        if (!mReady || mHalf) return VK_NULL_HANDLE;
        if (mMomentsLean && mLive[P_MOMENTS_RIG_AV_LEAN]) return mLive[P_MOMENTS_RIG_AV_LEAN];
        return mLive[P_MOMENTS_RIG_AV];
    }
    // The module's set layout (split transparency's MBOIT shade pipeline takes it at set 2).
    VkDescriptorSetLayout setLayout() const { return mDsl; }
    bool ready() const { return mReady; }
    uint32_t width() const { return mW; }
    uint32_t height() const { return mH; }
    VkFormat glowFormat() const { return mGlowFormat; }
    uint32_t momentW() const { return mMw; }
    uint32_t momentH() const { return mMh; }

    // Moments->Shade draw visibility bitset (zero-loss culling on full-res split draws).
    bool ensureDrawVis(VkDeviceContext* ctx, uint32_t bucketCap);
    uint32_t drawVisStrideWords() const { return mDrawVis.buffer ? mDrawVisStrideWords : 0u; }
    bool canVisFilter() const { return mReady && mLive[P_VIS_FILTER] != VK_NULL_HANDLE && mVisSet != VK_NULL_HANDLE && mDrawVis.buffer != VK_NULL_HANDLE; }
    void clearDrawVis(VkCommandBuffer cmd);
    void recordVisFilter(VkCommandBuffer cmd, VkBuffer splitCtr, VkBuffer cmd1S, VkBuffer cmd2S,
                         uint32_t bucketCap, uint32_t maxDraws, uint32_t regionMask);

    // Outside any scope, once per frame before the first pass.
    void writeParams(VkCommandBuffer cmd, const Params& p);
    // Destroys everything. Never while a job runs except at shutdown (it cancels, then waits for the compiles
    // already in the driver): the renderer parks the module until pipelinesPending() is false.
    // Binds the module's set (set 2 of its layout).
    void bindSet(VkCommandBuffer cmd) const;
    void beginMoments(VkCommandBuffer cmd);   // sets viewport / scissor to the moment size
    void endMoments(VkCommandBuffer cmd, bool publish = true);
    // Resumes the full-res moments targets (LOAD, no clear) over existing mAvDepth (read-only GEQUAL Early-Z).
    void resumeMomentsOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout);
    void recordCutoff(VkCommandBuffer cmd);   // the draw sets 0 / 1 and the main view push are the caller's
    void beginShade(VkCommandBuffer cmd);     // viewport / scissor: the caller's (render size)
    void endShade(VkCommandBuffer cmd, bool publish = true);
    // #1678 the rigged lists' share of the shade pass, on ANOTHER depth (the avatar alpha depth: the exact test that
    // keeps eyes behind eyelids out): resumes the shade targets (LOAD, no clear) after endShade. Same extent.
    void resumeShadeOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout);
    // Merges uAvatarSceneDepth (set 0 b69) into mDepth (max(zO_pushed, zCutoff) -> max(mAvDepth, zCutoff)) on active
    // tiles via GREATER depth write, then calls resumeShadeOver(cmd, mDepth.view, DEPTH_READ_ONLY_OPTIMAL).
    // Falls back to resumeShadeOver(cmd, fallbackAvDepth, ...) if P_AV_DEPTH_MERGE is unavailable.
    void resumeShadeOverAvDepth(VkCommandBuffer cmd, VkImageView fallbackAvDepth);
    void recordResolve(VkCommandBuffer cmd);  // inside the pass-2 scope; rebinds nothing else

    uint64_t targetBytes() const;
    uint32_t mode() const { return mMode; }
    bool half() const { return mHalf; }
    void freeTargets();
    void destroy(VkDevice dev);

private:
    void destroyPipelines(VkDevice dev);
    void destroyStage(VkDevice dev);
    void writeSet();

    VkDeviceContext*      mCtx = nullptr;
    VkDescriptorSetLayout mDsl = VK_NULL_HANDLE;   // 0-4,6-8 targets (sampled), 5 params, 9 active-tile SSBO, 10 draw-vis SSBO
    VkDescPool            mPool;
    VkDescriptorSet       mDset = VK_NULL_HANDLE;
    VkPipelineLayout      mLayout = VK_NULL_HANDLE;     // {draw0, draw1, mDsl}
    VkDescriptorSetLayout mScanDsl = VK_NULL_HANDLE;    // 0 uMbMomB (sampled), 1 active-tile SSBO/indirect
    VkDescPool            mScanPool;
    VkDescriptorSet       mScanSet = VK_NULL_HANDLE;
    VkPipelineLayout      mScanLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout mVisDsl = VK_NULL_HANDLE;     // 0 mDrawVis, 1 splitCtr, 2 cmd1S, 3 cmd2S (clean_mb_vis_filter.comp)
    VkDescPool            mVisPool;
    VkDescriptorSet       mVisSet = VK_NULL_HANDLE;
    VkPipelineLayout      mVisLayout = VK_NULL_HANDLE;
    VkBuffer              mVisBound[4] = {};
    GpuBuffer             mParams;
    GpuBuffer             mTiles;                       // 16B VkDrawIndirectCommand + packed active tile coords
    GpuBuffer             mDrawVis;                     // 8 sub-lists x mDrawVisStrideWords uint32 bitset
    uint32_t              mDrawVisStrideWords = 0;
    uint32_t              mDrawVisCap = 0;

    VkPipeline mLive[P_COUNT] = {};
    VkPipeline mStage[P_COUNT] = {};      // written by the background jobs; installed when the round is done
    PipelineJobSlot mSlot[P_COUNT];
    double     mSince[P_COUNT] = {};
    bool       mInRound = false;          // a round of jobs was started and not yet installed / dropped
    double     mRoundSince = 0.0;
    bool       mReady = false;
    bool       mMomentsLean = false;
    uint64_t   mBuiltKey = ~0ull;
    uint32_t   mBuiltMode = 0, mWantMode = 0, mStageMode = 0;
    VkFormat   mBuiltFormats[4] = {};
    double     mRetryBuildAt = 0.0;

    // [0] moments A, [1] moments B, [2] colour sum, [3] glow sum, [4] revealage, [5] the nearest layer (moment
    // resolution), [6] precomputed near fraction Fn (render resolution, written by P_CUTOFF), [7] precomputed
    // half-res cutoff depth (moment resolution when mHalf, 1x1 placeholder otherwise); mDepth the cutoff depth.
    GpuImage   mTarget[kTargets];
    GpuImage   mDepth;
    VkFormat   mDepthFormat = VK_FORMAT_UNDEFINED;
    VkFormat   mNearFnFormat = kNearFnFormat;
    VkFormat   mGlowFormat = kGlowFormat;
    uint32_t   mMode = 0, mW = 0, mH = 0, mMw = 0, mMh = 0, mTilesX = 0, mTilesY = 0;
    VkImageLayout colorLayout() const { return mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL; }
    VkImageLayout readLayout() const  { return mUseGeneral ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }
    bool       mHalf = false;
    bool       mUseGeneral = false; // NVIDIA: stay in GENERAL to avoid per-chain ROP fast-clear reset / 4K decompress
    bool       mFresh = true;     // new targets: unused placeholders need initial layout transition
    double     mRetryAt = 0.0;
    // V14: multi-phase alias arena state.
    VkAliasArena* mColorAlias = nullptr;
    VkAliasArena* mDepthAlias = nullptr;
    uint32_t      mTargetSlot0 = 0, mDepthSlot = 0;
    bool          mColorAliased = false, mDepthAliased = false;
    uint64_t      mColorAliasEpoch = 0, mDepthAliasEpoch = 0;
    bool          mFrameFirstMom = true, mFrameFirstCut = true, mFrameFirstShade = true, mFrameFirstDepth = true;
    bool          mShadeCondActive = false;
};

#endif
