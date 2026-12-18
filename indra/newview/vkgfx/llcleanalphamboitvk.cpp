/**
 * @file llcleanalphamboitvk.cpp
 * @brief Moment-based order-independent transparency (RenderVKAlphaMBOIT): see llcleanalphamboitvk.h,
 *        clean_mboit.glsl, clean_mb_cutoff.frag and clean_mb_resolve.frag.
 */
#include "linden_common.h"

#include "llcleanalphamboitvk.h"
#include "llcleanpipeneeds.h"
#include "vk_world_shaders_spv.h"

#include "llerror.h"

#include <algorithm>
#include <chrono>
#include <cstring>

namespace
{
double mbClock()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

VkShaderModule mbModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(dev, &ci, nullptr, &m));
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

VkBufferMemoryBarrier2 mbBufBarrier(VkBuffer buf, VkDeviceSize offset, VkDeviceSize size,
                                    VkPipelineStageFlags2 src, VkAccessFlags2 srcA,
                                    VkPipelineStageFlags2 dst, VkAccessFlags2 dstA)
{
    VkBufferMemoryBarrier2 b{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
    b.srcStageMask = src; b.srcAccessMask = srcA;
    b.dstStageMask = dst; b.dstAccessMask = dstA;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = buf; b.offset = offset; b.size = size;
    return b;
}

VkImageMemoryBarrier2 mbImgBarrier(VkImage img, VkImageAspectFlags aspect,
                                   VkImageLayout oldL, VkImageLayout newL,
                                   VkPipelineStageFlags2 src, VkAccessFlags2 srcA,
                                   VkPipelineStageFlags2 dst, VkAccessFlags2 dstA)
{
    VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    b.srcStageMask = src; b.srcAccessMask = srcA;
    b.dstStageMask = dst; b.dstAccessMask = dstA;
    b.oldLayout = oldL; b.newLayout = newL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {aspect, 0, 1, 0, 1};
    return b;
}

void mbSubmitBarriers(VkCommandBuffer cmd,
                      const VkBufferMemoryBarrier2* bbs, uint32_t nb,
                      const VkImageMemoryBarrier2* ibs, uint32_t ni)
{
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.bufferMemoryBarrierCount = nb; d.pBufferMemoryBarriers = bbs;
    d.imageMemoryBarrierCount = ni;  d.pImageMemoryBarriers = ibs;
    vkCmdPipelineBarrier2(cmd, &d);
}

constexpr VkPipelineStageFlags2 kDepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
} // namespace

namespace
{
const char* const kPipeName[LLCleanAlphaMBOITVK::P_COUNT] = {
    "MBOIT moments", "MBOIT moments (half)", "MBOIT moments (rigged)", "MBOIT moments (rigged half)",
    "MBOIT moments (lean)", "MBOIT moments (half lean)", "MBOIT moments (rigged lean)", "MBOIT moments (rigged half lean)",
    "MBOIT moments (rigged avDepth)", "MBOIT moments (rigged avDepth lean)",
    "MBOIT depth push", "MBOIT tile scan", "MBOIT cutoff", "MBOIT cutoff (half)",
    "MBOIT shade clear", "MBOIT av depth merge", "MBOIT vis filter", "MBOIT resolve"};
}

bool LLCleanAlphaMBOITVK::pipelinesPending() const
{
    for (const PipelineJobSlot& j : mSlot) if (j.pending()) return true;
    return false;
}

void LLCleanAlphaMBOITVK::cancelJobs()
{
    for (PipelineJobSlot& j : mSlot) if (j.job) pipelineJobCancel(j.job);
}

bool LLCleanAlphaMBOITVK::ensurePipelines(const Build& b)
{
    if (!b.ctx || !b.statDesc[0].layout) return false;
    VkDevice dev = b.ctx->device();
    // NEVER BLOCKS: each pipeline is its own background job; a finished one only logs (poll never waits).
    for (uint32_t i = 0; i < P_COUNT; ++i)
        if (mSlot[i].poll())
            LL_INFOS("VKAlphaMBOIT") << kPipeName[i] << ": " << (mStage[i] ? "compiled" : "FAILED") << " in "
                                     << (S32)((mbClock() - mSince[i]) * 1000.0) << " ms wall (background)" << LL_ENDL;
    if (mInRound && !pipelinesPending())
    {
        // The round is done: install it whole (the frame keeps the sorted path -- or the previous set -- until
        // then). The ray-query twin is optional (the plain full tier shades without it).
        mInRound = false;
        // (#1678: no lit shade of its own -- the split transparency's D shades every MBOIT frame; the rigged moments
        //  and lean twins are optional: without them the rigged lists stay sorted / RezFX moments stay live)
        const bool ok = mStage[P_MOMENTS] && mStage[P_MOMENTS_HALF] && mStage[P_DEPTH_PUSH]
                     && mStage[P_TILE_SCAN] && mStage[P_CUTOFF] && mStage[P_CUTOFF_HALF]
                     && mStage[P_SHADE_CLEAR] && mStage[P_AV_DEPTH_MERGE] && mStage[P_VIS_FILTER]
                     && mStage[P_RESOLVE];
        if (ok)
        {
            if (mReady) destroyPipelines(dev);   // (a key / mode change: the old set may be in flight -- one device wait)
            std::memcpy(mLive, mStage, sizeof(mLive));
            std::memset(mStage, 0, sizeof(mStage));
            mReady = true;
            mBuiltMode = mStageMode;
        }
        else
        {
            destroyStage(dev);
            mRetryBuildAt = mbClock() + 5.0;
        }
        LL_INFOS("VKAlphaMBOIT") << "MBOIT pipelines " << (ok ? "ready" : (mReady ? "FAILED (the previous set stays)" : "FAILED (the sorted path stays; retry in 5 s)"))
                                 << " after " << (S32)((mbClock() - mRoundSince) * 1000.0) << " ms wall"
                                 << (ok && (!mLive[P_MOMENTS_RIG] || !mLive[P_MOMENTS_RIG_HALF]) ? "; the rigged moments failed (rigged alpha stays sorted)" : "") << LL_ENDL;
    }
    const bool modeReady = mReady && mBuiltMode == b.mode;
    if (pipelinesPending() || mbClock() < mRetryBuildAt) return modeReady;
    const bool fmtChanged = mBuiltFormats[0] != b.hdrFormat || mBuiltFormats[1] != b.glowFormat
                         || mBuiltFormats[2] != b.reactFormat || mBuiltFormats[3] != b.depthFormat;
    const bool sameSel = mWantMode == b.mode;
    if (mBuiltKey == b.specKey && !fmtChanged && sameSel) return modeReady;
    if (mReady && !fmtChanged && b.generic && sameSel) { mBuiltKey = b.specKey; return modeReady; }
    if (fmtChanged && mReady) destroyPipelines(dev);
    if (fmtChanged && mDepth.image)
    {   // (the cutoff depth takes the scene depth's format)
        vkDeviceWaitIdle(dev);
        freeTargets();
    }
    mCtx = b.ctx;
    bool setDirty = false;
    if (!mDsl)
    {
        setDirty = true;
        // Prefer R16_UNORM for uMbNearFn (Fn in [0,1], 1.5e-5 uniform precision, 50% bandwidth/VRAM); fallback R32F.
        VkFormatProperties fp{};
        vkGetPhysicalDeviceFormatProperties(b.ctx->physicalDevice(), VK_FORMAT_R16_UNORM, &fp);
        const VkFormatFeatureFlags needF = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        mNearFnFormat = ((fp.optimalTilingFeatures & needF) == needF) ? VK_FORMAT_R16_UNORM : kNearFnFormat;
        // 0-4 the targets, 5 the params (VS+FS), 6 the nearest layer, 7 precomputed Fn, 8 half-res cutoff,
        // 9 active tile SSBO (VS), 10 moments->shade draw visibility bitset SSBO (FS).
        VkDescriptorSetLayoutBinding sb[11]{};
        for (uint32_t i = 0; i < 11; ++i)
        {
            sb[i].binding = i;
            if (i == 5u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                sb[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            else if (i == 9u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                sb[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
            }
            else if (i == 10u)
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            else
            {
                sb[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
                sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            }
            sb[i].descriptorCount = 1;
        }
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 11; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mDsl, "mDslAlphaMBOIT"));
        VK_CHECK(mPool.create(dev, "alphamboit", {{mDsl, 1}}));
        VKD_ALLOC_SOFT(mPool.allocate(mDsl, &mDset), { destroy(dev); return false; });
    }
    if (!mVisDsl)
    {
        VkDescriptorSetLayoutBinding vb[4]{};
        for (uint32_t i = 0; i < 4; ++i)
        {
            vb[i].binding = i;
            vb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            vb[i].descriptorCount = 1;
            vb[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 4; lci.pBindings = vb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mVisDsl, "mDslAlphaMBOITVis"));
        VkPushConstantRange vpr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 16u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mVisDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &vpr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mVisLayout, "mAlphaMBOITVisLayout"));
        VK_CHECK(mVisPool.create(dev, "alphamboit-vis", {{mVisDsl, 1}}));
        VKD_ALLOC_SOFT(mVisPool.allocate(mVisDsl, &mVisSet), { destroy(dev); return false; });
    }
    if (!mScanDsl)
    {
        setDirty = true;
        VkDescriptorSetLayoutBinding sb[2]{};
        sb[0].binding = 0; sb[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sb[0].descriptorCount = 1;
        sb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[1].binding = 1; sb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sb[1].descriptorCount = 1;
        sb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 2; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mScanDsl, "mDslAlphaMBOITScan"));
        VkPushConstantRange spr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 16u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mScanDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &spr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mScanLayout, "mAlphaMBOITScanLayout"));
        VK_CHECK(mScanPool.create(dev, "alphamboit-scan", {{mScanDsl, 1}}));
        VKD_ALLOC_SOFT(mScanPool.allocate(mScanDsl, &mScanSet), { destroy(dev); return false; });
    }
    if (!mParams.buffer)
    {
        if (!setDirty) vkDeviceWaitIdle(dev);
        setDirty = true;
        mParams = mCtx->createBuffer(sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!mParams.buffer) { mRetryBuildAt = mbClock() + 5.0; return false; }
    }
    if (!mLayout)
    {
        const VkDescriptorSetLayout sets[3] = {b.dslDraw0, b.dslDraw1, mDsl};
        VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, b.pushBytes};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayout, "mAlphaMBOITLayout"));
    }
    if (setDirty) writeSet();

    // ---- a new round: one job per pipeline ----
    const uint32_t bm = b.mode == 2u ? 2u : 1u;
    auto job = [&](uint32_t i, const auto& fill)
    {
        mSince[i] = mbClock();
        {
            PipelineBatchScope batchScope(dev);   // (modules are made per job: each batch destroys its own)
            fill();
            PipelineJobOpts o;
            o.prio = VKPIPE_PRIO_USER;
            o.gate = false;
            o.what = kPipeName[i];
            o.family = llpipeneeds::FAM_MBOIT;
            mSlot[i].start(pipelineBatchFlushAsync(dev, o));
        }
        LL_INFOS("VKAlphaMBOIT") << kPipeName[i] << ": " << (mSlot[i].pending() ? "compile started (background)" : "refused / nothing queued")
                                 << LL_ENDL;
    };
    auto mod = [&](const uint32_t* code, size_t bytes, const char* name) { return mbModule(dev, code, bytes, name); };
    auto drop = [&](VkShaderModule m) { if (m) destroyShaderModuleDeferred(dev, m, nullptr); };
    mInRound = true;
    mRoundSince = mbClock();
    mStageMode = bm;
    // Pass 1 for one list kind: lean moments VS (static world-only or rigged, exporting only the 8 FS inputs),
    // moments FS with early_fragment_tests, two additive float targets + nearest warped depth (MIN).
    // Full-res (!half): hardware Early-Z GEQUAL (depthWrite off) against P_DEPTH_PUSH's conservative pushed-back
    // opaque depth in mDepth; half-res: no depth attachment (FS tests 2x2 opaque depth in mbDepthKeep).
    const bool rigOk = b.rigDesc.layout != VK_NULL_HANDLE && !b.rigDesc.bindings.empty();
    auto moments = [&](bool rig, bool half, bool lean)
    {
      const uint32_t pi = lean
          ? (rig ? (half ? P_MOMENTS_RIG_HALF_LEAN : P_MOMENTS_RIG_LEAN)
                 : (half ? P_MOMENTS_HALF_LEAN : P_MOMENTS_LEAN))
          : (rig ? (half ? P_MOMENTS_RIG_HALF : P_MOMENTS_RIG)
                 : (half ? P_MOMENTS_HALF : P_MOMENTS));
      job(pi, [&]()
      {
        VkShaderModule vs = lean
            ? (rig ? mod(kWorldRiggedVertMbMomentsNoRezFxSpv, kWorldRiggedVertMbMomentsNoRezFxSpv_bytes, "RiggedVertMbMomentsNoRezFx")
                   : mod(kWorldVertMbMomentsNoRezFxSpv, kWorldVertMbMomentsNoRezFxSpv_bytes, "VertMbMomentsNoRezFx"))
            : (rig ? mod(kWorldRiggedVertMbMomentsSpv, kWorldRiggedVertMbMomentsSpv_bytes, "RiggedVertMbMoments")
                   : mod(kWorldVertMbMomentsSpv, kWorldVertMbMomentsSpv_bytes, "VertMbMoments"));
        VkShaderModule fs = lean
            ? (bm == 2u ? mod(kWorldFragMbMomentsLeanSpv, kWorldFragMbMomentsLeanSpv_bytes, "FragMbMomentsLean")
                        : mod(kWorldFragMbMoments4LeanSpv, kWorldFragMbMoments4LeanSpv_bytes, "FragMbMoments4Lean"))
            : mod(kWorldFragMbMomentsSpv, kWorldFragMbMomentsSpv_bytes, "FragMbMoments");
        GraphicsPipelineDesc d = rig ? b.rigDesc : b.statDesc[0];
        d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
        d.views = 1;
        if (!half)
        {
            d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
            d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
        }
        else
        {
            d.depthFormat = VK_FORMAT_UNDEFINED; d.depthTest = false; d.depthWrite = false;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
        }
        d.dynamicDepthCull = true;
        d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
        d.dynamicShadingRate = false; d.fsrAttachment = false;
        d.mrtCount = 3; d.mrtFormats[0] = kMomAFormat; d.mrtFormats[1] = bm == 2u ? kMomB2Format : kMomB1Format;
        d.mrtFormats[2] = kNearFormat;
        d.addMrt = true;
        d.minMrtMask = 1u << 2;
        createGraphicsPipelineInto(dev, d, &mStage[pi], kPipeName[pi]);
        drop(vs); drop(fs);
      });
    };
    moments(false, false, false);
    moments(false, true, false);
    moments(false, false, true);
    moments(false, true, true);
    if (rigOk)
    {
        moments(true, false, false);
        moments(true, true, false);
        moments(true, false, true);
        moments(true, true, true);
        auto momentsRigAv = [&](bool lean)
        {
            const uint32_t pi = lean ? P_MOMENTS_RIG_AV_LEAN : P_MOMENTS_RIG_AV;
            job(pi, [&]()
            {
                VkShaderModule vs = lean
                    ? mod(kWorldRiggedVertMbMomentsAvNoRezFxSpv, kWorldRiggedVertMbMomentsAvNoRezFxSpv_bytes, "RiggedVertMbMomentsAvNoRezFx")
                    : mod(kWorldRiggedVertMbMomentsAvSpv, kWorldRiggedVertMbMomentsAvSpv_bytes, "RiggedVertMbMomentsAv");
                VkShaderModule fs = lean
                    ? (bm == 2u ? mod(kWorldFragMbMomentsAvLeanSpv, kWorldFragMbMomentsAvLeanSpv_bytes, "FragMbMomentsAvLean")
                                : mod(kWorldFragMbMoments4AvLeanSpv, kWorldFragMbMoments4AvLeanSpv_bytes, "FragMbMoments4AvLean"))
                    : mod(kWorldFragMbMomentsAvSpv, kWorldFragMbMomentsAvSpv_bytes, "FragMbMomentsAv");
                GraphicsPipelineDesc d = b.rigDesc;
                d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
                d.views = 1;
                d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
                d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
                d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
                d.dynamicDepthCull = true;
                d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
                d.dynamicShadingRate = false; d.fsrAttachment = false;
                d.mrtCount = 3; d.mrtFormats[0] = kMomAFormat; d.mrtFormats[1] = bm == 2u ? kMomB2Format : kMomB1Format;
                d.mrtFormats[2] = kNearFormat;
                d.addMrt = true;
                d.minMrtMask = 1u << 2;
                createGraphicsPipelineInto(dev, d, &mStage[pi], kPipeName[pi]);
                drop(vs); drop(fs);
            });
        };
        momentsRigAv(false);
        momentsRigAv(true);
    }
    job(P_DEPTH_PUSH, [&]()
    {
        // Pre-moments full-res conservative opaque depth push into mDepth (compare ALWAYS, write on).
        VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
        VkShaderModule fs = mod(kWorldMbDepthPushFragSpv, kWorldMbDepthPushFragSpv_bytes, "MbDepthPushFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout;
        d.noColor = true; d.colorFormat = VK_FORMAT_UNDEFINED;
        d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = true;
        d.depthCompare = VK_COMPARE_OP_ALWAYS; d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_DEPTH_PUSH], kPipeName[P_DEPTH_PUSH]);
        drop(vs); drop(fs);
    });
    job(P_TILE_SCAN, [&]()
    {
        // Active-tile scan: scans uMbMomB per 16x16 render tile (10x10 moment window when half-res) and
        // builds the packed active-tile list + VkDrawIndirectCommand for P_CUTOFF_HALF / P_CUTOFF / P_RESOLVE.
        VkShaderModule cs = mod(kWorldMbTileScanSpv, kWorldMbTileScanSpv_bytes, "MbTileScan");
        createComputePipelineInto(dev, cs, mScanLayout, 0, nullptr, &mStage[P_TILE_SCAN], kPipeName[P_TILE_SCAN]);
        drop(cs);
    });
    job(P_CUTOFF, [&]()
    {
        // Pass 2: active-tile quads into cutoff depth (compare ALWAYS, write on) + precomputed near fraction Fn (render res).
        VkShaderModule vs = mod(kWorldMbTileVertSpv, kWorldMbTileVertSpv_bytes, "MbTileVert");
        VkShaderModule fs = bm == 2u
            ? mod(kWorldMbCutoffFragSpv, kWorldMbCutoffFragSpv_bytes, "MbCutoffFrag")
            : mod(kWorldMbCutoff4FragSpv, kWorldMbCutoff4FragSpv_bytes, "MbCutoff4Frag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout;
        d.noColor = false; d.colorFormat = mNearFnFormat;
        d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = true;
        d.depthCompare = VK_COMPARE_OP_ALWAYS; d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_CUTOFF], kPipeName[P_CUTOFF]);
        drop(vs); drop(fs);
    });
    job(P_CUTOFF_HALF, [&]()
    {
        // Pass 2a (half-res MBOIT): active 8x8 moment-tile quads precomputing per-moment-texel conservative cutoff ONCE.
        VkShaderModule vs = mod(kWorldMbTileHalfVertSpv, kWorldMbTileHalfVertSpv_bytes, "MbTileHalfVert");
        VkShaderModule fs = bm == 2u
            ? mod(kWorldMbCutoffHalfFragSpv, kWorldMbCutoffHalfFragSpv_bytes, "MbCutoffHalfFrag")
            : mod(kWorldMbCutoffHalf4FragSpv, kWorldMbCutoffHalf4FragSpv_bytes, "MbCutoffHalf4Frag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout;
        d.noColor = false; d.colorFormat = kHalfCutFormat;
        d.depthFormat = VK_FORMAT_UNDEFINED; d.depthTest = false; d.depthWrite = false;
        d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_CUTOFF_HALF], kPipeName[P_CUTOFF_HALF]);
        drop(vs); drop(fs);
    });
    job(P_SHADE_CLEAR, [&]()
    {
        // Active-tile shade clear: indirect 16x16 quads overwriting uMbSum=0, uMbGlow=0, uMbReveal=1 over LOAD_OP_DONT_CARE.
        VkShaderModule vs = mod(kWorldMbTileVertSpv, kWorldMbTileVertSpv_bytes, "MbTileVert");
        VkShaderModule fs = mod(kWorldMbShadeClearFragSpv, kWorldMbShadeClearFragSpv_bytes, "MbShadeClearFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout;
        d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = false; d.depthWrite = false;
        d.cullMode = VK_CULL_MODE_NONE; d.blend = false;
        d.mrtCount = 3;
        d.mrtFormats[0] = kSumFormat; d.mrtFormats[1] = kGlowFormat; d.mrtFormats[2] = kRevealFormat;
        createGraphicsPipelineInto(dev, d, &mStage[P_SHADE_CLEAR], kPipeName[P_SHADE_CLEAR]);
        drop(vs); drop(fs);
    });
    job(P_AV_DEPTH_MERGE, [&]()
    {
        // Active-tile depth merge: writes uAvatarSceneDepth into mDepth with GREATER (reversed-Z) over
        // P_CUTOFF's max(zO_pushed, zCutoff) -> produces exact max(mAvDepth, zCutoff) for rigged shade.
        VkShaderModule vs = mod(kWorldMbTileVertSpv, kWorldMbTileVertSpv_bytes, "MbTileVert");
        VkShaderModule fs = mod(kWorldMbAvDepthMergeFragSpv, kWorldMbAvDepthMergeFragSpv_bytes, "MbAvDepthMergeFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout;
        d.noColor = true; d.colorFormat = VK_FORMAT_UNDEFINED;
        d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = true;
        d.depthCompare = VK_COMPARE_OP_GREATER; d.reverseZ = false; d.cullMode = VK_CULL_MODE_NONE;
        createGraphicsPipelineInto(dev, d, &mStage[P_AV_DEPTH_MERGE], kPipeName[P_AV_DEPTH_MERGE]);
        drop(vs); drop(fs);
    });
    job(P_VIS_FILTER, [&]()
    {
        // Moments->Shade draw visibility filter: zeros instanceCount on draws with 0 surviving moments fragments.
        VkShaderModule cs = mod(kWorldMbVisFilterSpv, kWorldMbVisFilterSpv_bytes, "MbVisFilter");
        createComputePipelineInto(dev, cs, mVisLayout, 0, nullptr, &mStage[P_VIS_FILTER], kPipeName[P_VIS_FILTER]);
        drop(cs);
    });
    job(P_RESOLVE, [&]()
    {
        // Resolve: inside pass 2 -- active-tile quads: dst * revealage + value (ONE / SRC_ALPHA), glow likewise,
        // coverage MAX into the reactive mask (R).
        VkShaderModule vs = mod(kWorldMbTileVertSpv, kWorldMbTileVertSpv_bytes, "MbTileVert");
        VkShaderModule fs = mod(kWorldMbResolveFragSpv, kWorldMbResolveFragSpv_bytes, "MbResolveFrag");
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = mLayout;
        d.colorFormat = b.hdrFormat; d.glowFormat = b.glowFormat;
        d.reactFormat = b.reactFormat; d.reactWriteMask = VK_COLOR_COMPONENT_R_BIT;
        d.depthFormat = b.depthFormat; d.depthTest = false; d.depthWrite = false;
        d.customBlend = true; d.srcColor = VK_BLEND_FACTOR_ONE; d.dstColor = VK_BLEND_FACTOR_SRC_ALPHA;
        d.cullMode = VK_CULL_MODE_NONE;
        d.fsrAttachment = b.statDesc[0].fsrAttachment;
        createGraphicsPipelineInto(dev, d, &mStage[P_RESOLVE], kPipeName[P_RESOLVE]);
        drop(vs); drop(fs);
    });
    mWantMode = b.mode;
    mBuiltKey = b.specKey;
    mBuiltFormats[0] = b.hdrFormat; mBuiltFormats[1] = b.glowFormat;
    mBuiltFormats[2] = b.reactFormat; mBuiltFormats[3] = b.depthFormat;
    mDepthFormat = b.depthFormat;
    LL_INFOS("VKAlphaMBOIT") << "MBOIT pipelines (" << (bm == 2u ? "6" : "4") << " power moments"
                             << (rigOk ? ", + the rigged lists' moments" : "") << "; the shade is the split transparency's): "
                             << (12 + (rigOk ? 6 : 0))
                             << " background jobs; the " << (mReady ? "previous set" : "sorted path") << " until all land" << LL_ENDL;
    return modeReady;
}

bool LLCleanAlphaMBOITVK::ensureTargets(VkDeviceContext* ctx, uint32_t mode, uint32_t rw, uint32_t rh, bool half,
                                        VkFormat glowFormat)
{
    if (!ctx || !mDset || !mScanSet || !mParams.buffer || mDepthFormat == VK_FORMAT_UNDEFINED || rw < 2u || rh < 2u) return false;
    if (mode != 2u) mode = 1u;
    if (glowFormat == VK_FORMAT_UNDEFINED) glowFormat = kGlowFormat;
    const bool aliasStale = mTarget[0].image
                         && ((mColorAlias && mColorAlias->epoch() != mColorAliasEpoch)
                             || (mDepthAlias && mDepthAlias->epoch() != mDepthAliasEpoch));
    if (!aliasStale && mMode == mode && mW == rw && mH == rh && mHalf == half && mGlowFormat == glowFormat && mTarget[0].image && mTiles.buffer) return true;
    const double now = mbClock();
    if (now < mRetryAt) return false;
    mCtx = ctx;
    vkDeviceWaitIdle(ctx->device());   // the set / images may be in use by frames in flight
    freeTargets();
    const uint32_t mw = half ? (rw + 1u) / 2u : rw, mh = half ? (rh + 1u) / 2u : rh;
    const uint32_t tx = (rw + 15u) / 16u, ty = (rh + 15u) / 16u;
    bool ok = true;
    {
        VkMemScope memcat(VKMEM_TARGET);
        VkDeviceContext::SoftAllocScope soft(ctx);   // out of memory: the sorted path, not a crash
        const VkImageUsageFlags u = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        static const char* const kNames[kTargets] = {"mboitMomentsA", "mboitMomentsB", "mboitSum", "mboitGlow", "mboitReveal",
                                                     "mboitNear", "mboitNearFn", "mboitHalfCut"};
        const VkFormat fmt[kTargets] = {kMomAFormat, mode == 2u ? kMomB2Format : kMomB1Format, kSumFormat, glowFormat,
                                        kRevealFormat, kNearFormat, mNearFnFormat, kHalfCutFormat};
        // V14: alias active transient targets ([0..6], + [7] when half-res) in the color alias arena.
        // When !half, mTarget[7] is a 1x1 never-written placeholder and stays standalone.
        const uint32_t aliasCount = half ? kTargets : (kTargets - 1u);
        if (mColorAlias && mColorAlias->enabled())
        {
            if (!half) mColorAlias->forget(mTargetSlot0 + (kTargets - 1u), 1u);
            VkAliasArena::Desc ad[kTargets];
            GpuImage gi[kTargets];
            for (uint32_t i = 0; i < aliasCount; ++i)
            {
                const bool mom = i < 2u || i == 5u;
                ad[i].slot = mTargetSlot0 + i;
                ad[i].w = i == 7u ? mw : (mom ? mw : rw);
                ad[i].h = i == 7u ? mh : (mom ? mh : rh);
                ad[i].format = fmt[i];
                ad[i].usage = u;
                ad[i].aspect = VK_IMAGE_ASPECT_COLOR_BIT;
            }
            mColorAliased = mColorAlias->create(*ctx, ad, aliasCount, gi);
            if (mColorAliased)
                for (uint32_t i = 0; i < aliasCount; ++i) mTarget[i] = gi[i];
        }
        for (uint32_t i = 0; i < kTargets && ok; ++i)
        {
            const bool mom = i < 2u || i == 5u;   // (moment resolution)
            const uint32_t tw = i == 7u ? (half ? mw : 1u) : (mom ? mw : rw);
            const uint32_t th = i == 7u ? (half ? mh : 1u) : (mom ? mh : rh);
            if (!mColorAliased || i >= aliasCount)
                mTarget[i] = ctx->createImage2D(tw, th, fmt[i], u, VK_IMAGE_ASPECT_COLOR_BIT);
            ok = mTarget[i].image != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mTarget[i].image, kNames[i]);
        }
        if (ok)
        {
            if (mDepthAlias && mDepthAlias->enabled())
            {
                VkAliasArena::Desc dd{};
                dd.slot = mDepthSlot; dd.w = rw; dd.h = rh;
                dd.format = mDepthFormat;
                dd.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
                dd.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
                mDepthAliased = mDepthAlias->create(*ctx, &dd, 1u, &mDepth);
            }
            if (!mDepthAliased)
                mDepth = ctx->createImage2D(rw, rh, mDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
            ok = mDepth.image != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mDepth.image, "mboitCutoffDepth");
        }
        mColorAliasEpoch = mColorAlias ? mColorAlias->epoch() : 0u;
        mDepthAliasEpoch = mDepthAlias ? mDepthAlias->epoch() : 0u;
        if (ok)
        {
            const VkDeviceSize tileBytes = 16ull + (VkDeviceSize)tx * ty * sizeof(uint32_t);
            VkBufferUsageFlags tileUsage = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT
                                         | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            if (ctx->conditionalRenderingEnabled())
                tileUsage |= VK_BUFFER_USAGE_CONDITIONAL_RENDERING_BIT_EXT;
            mTiles = ctx->createBuffer(tileBytes, tileUsage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            ok = mTiles.buffer != VK_NULL_HANDLE;
            if (ok) ctx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)mTiles.buffer, "mboitActiveTiles");
        }
        if (ok && !mDrawVis.buffer)
        {
            const uint32_t initCap = 65536u;
            const uint32_t strideW = initCap;   // 1 uint32 per draw (32x less L2 contention across SMs; 2 MB for 64k cap)
            mDrawVis = ctx->createBuffer((VkDeviceSize)8u * strideW * sizeof(uint32_t),
                                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            ok = mDrawVis.buffer != VK_NULL_HANDLE;
            if (ok)
            {
                mDrawVisCap = initCap;
                mDrawVisStrideWords = strideW;
                ctx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)mDrawVis.buffer, "mboitDrawVis");
            }
        }
    }
    if (!ok)
    {
        freeTargets();
        mRetryAt = now + 5.0;
        LL_WARNS("VKAlphaMBOIT") << "MBOIT: target allocation failed (" << rw << "x" << rh << (half ? ", half-resolution moments" : "")
                                 << ", mode " << mode << "); the sorted path, retry in 5 s" << LL_ENDL;
        return false;
    }
    VkPhysicalDeviceProperties pp{};
    vkGetPhysicalDeviceProperties(ctx->physicalDevice(), &pp);
    mUseGeneral = (pp.vendorID == 0x10DEu);
    mMode = mode; mW = rw; mH = rh; mMw = mw; mMh = mh; mTilesX = tx; mTilesY = ty; mHalf = half; mGlowFormat = glowFormat;
    mFresh = true;
    writeSet();
    LL_INFOS("VKAlphaMBOIT") << "MBOIT targets: " << (mode == 2u ? "6" : "4") << " power moments at " << mw << "x" << mh
                             << (half ? " (half resolution)" : "") << ", render " << rw << "x" << rh << ": "
                             << (targetBytes() >> 20) << " MB (" << (mColorAliased || mDepthAliased ? "aliased" : "dedicated")
                             << ", freed when the mode is off)" << LL_ENDL;
    return true;
}

uint64_t LLCleanAlphaMBOITVK::targetBytes() const
{
    if (!mTarget[0].image) return 0;
    const uint64_t mpx = (uint64_t)mMw * mMh, px = (uint64_t)mW * mH;
    const uint64_t glowB = mGlowFormat == kGlowFormat ? 4u : 8u;
    const uint64_t fnB = mNearFnFormat == VK_FORMAT_R16_UNORM ? 2u : 4u;
    const uint64_t tileB = mTiles.buffer ? (16u + (uint64_t)mTilesX * mTilesY * 4u) : 0u;
    const uint64_t visB  = mDrawVis.buffer ? ((uint64_t)8u * mDrawVisStrideWords * 4u) : 0u;
    return mpx * (16u + (mMode == 2u ? 16u : 8u) + 4u + (mHalf ? 4u : 0u)) + px * (8u + glowB + 2u + fnB + 4u) + tileB + visB;
}

bool LLCleanAlphaMBOITVK::ensureDrawVis(VkDeviceContext* ctx, uint32_t bucketCap)
{
    if (!ctx || !mDset || bucketCap == 0u) return false;
    if (mDrawVis.buffer && mDrawVisCap >= bucketCap) return true;
    mCtx = ctx;
    vkDeviceWaitIdle(ctx->device());
    if (mDrawVis.buffer) { ctx->destroyBuffer(mDrawVis); mDrawVis = GpuBuffer{}; }
    mDrawVisCap = mDrawVisStrideWords = 0u;
    for (VkBuffer& b : mVisBound) b = VK_NULL_HANDLE;
    const uint32_t strideW = bucketCap;   // 1 uint32 per draw (zero-contention per-draw flag)
    {
        VkMemScope memcat(VKMEM_TARGET);
        VkDeviceContext::SoftAllocScope soft(ctx);
        mDrawVis = ctx->createBuffer((VkDeviceSize)8u * strideW * sizeof(uint32_t),
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }
    if (!mDrawVis.buffer) return false;
    mDrawVisCap = bucketCap;
    mDrawVisStrideWords = strideW;
    ctx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)mDrawVis.buffer, "mboitDrawVis");
    writeSet();
    return true;
}

void LLCleanAlphaMBOITVK::clearDrawVis(VkCommandBuffer cmd)
{
    if (!mDrawVis.buffer) return;
    const VkBufferMemoryBarrier2 pre = mbBufBarrier(
        mDrawVis.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    mbSubmitBarriers(cmd, &pre, 1, nullptr, 0);
    vkCmdFillBuffer(cmd, mDrawVis.buffer, 0, VK_WHOLE_SIZE, 0u);
    const VkBufferMemoryBarrier2 post = mbBufBarrier(
        mDrawVis.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    mbSubmitBarriers(cmd, &post, 1, nullptr, 0);
}

void LLCleanAlphaMBOITVK::recordVisFilter(VkCommandBuffer cmd, VkBuffer splitCtr, VkBuffer cmd1S, VkBuffer cmd2S,
                                          uint32_t bucketCap, uint32_t maxDraws, uint32_t regionMask)
{
    if (!canVisFilter() || !splitCtr || !cmd1S || !cmd2S || bucketCap == 0u || regionMask == 0u) return;
    const VkBuffer want[4] = {mDrawVis.buffer, splitCtr, cmd1S, cmd2S};
    if (std::memcmp(want, mVisBound, sizeof(want)) != 0)
    {
        VkDescriptorBufferInfo bi[4]{};
        VkWriteDescriptorSet wr[4]{};
        for (uint32_t i = 0; i < 4u; ++i)
        {
            bi[i] = {want[i], 0, VK_WHOLE_SIZE};
            wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            wr[i].dstSet = mVisSet;
            wr[i].dstBinding = i;
            wr[i].descriptorCount = 1;
            wr[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            wr[i].pBufferInfo = &bi[i];
            mVisBound[i] = want[i];
        }
        vkUpdateDescriptorSets(mCtx->device(), 4, wr, 0, nullptr);
    }
    const VkBufferMemoryBarrier2 visRaw = mbBufBarrier(
        mDrawVis.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    VkMemoryBarrier2 cmdWar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    cmdWar.srcStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    cmdWar.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    cmdWar.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    cmdWar.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo preDep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    preDep.memoryBarrierCount = 1; preDep.pMemoryBarriers = &cmdWar;
    preDep.bufferMemoryBarrierCount = 1; preDep.pBufferMemoryBarriers = &visRaw;
    vkCmdPipelineBarrier2(cmd, &preDep);

    struct { uint32_t cap, visStride, regionMask, pad; } pc{bucketCap, mDrawVisStrideWords, regionMask, 0u};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_VIS_FILTER]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVisLayout, 0, 1, &mVisSet, 0, nullptr);
    vkCmdPushConstants(cmd, mVisLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
    const uint32_t groups = std::max((std::min(maxDraws, bucketCap) + 255u) / 256u, 1u);
    vkCmdDispatch(cmd, groups, 4u, 1u);

    VkMemoryBarrier2 postMb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    postMb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    postMb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    postMb.dstStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
    postMb.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
    VkDependencyInfo postDep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    postDep.memoryBarrierCount = 1; postDep.pMemoryBarriers = &postMb;
    vkCmdPipelineBarrier2(cmd, &postDep);
}

void LLCleanAlphaMBOITVK::writeSet()
{
    if (!mCtx || !mDset) return;
    VkDescriptorImageInfo ii[kTargets]{};
    VkDescriptorImageInfo scanImg{};
    VkDescriptorBufferInfo bi{mParams.buffer, 0, sizeof(Params)};
    VkDescriptorBufferInfo ti{mTiles.buffer, 0, VK_WHOLE_SIZE};
    VkDescriptorBufferInfo vi{mDrawVis.buffer, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet wr[kTargets + 5]{};
    uint32_t n = 0;
    const VkImageLayout rLayout = readLayout();
    if (mTarget[0].image)
    {
        for (uint32_t i = 0; i < kTargets; ++i)
        {
            ii[i] = {VK_NULL_HANDLE, mTarget[i].view, rLayout};
            // (binding 5 is the params block: target 5 uMbNear -> binding 6, target 6 uMbNearFn -> binding 7, target 7 uMbHalfCut -> binding 8)
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset; wr[n].dstBinding = i < 5u ? i : (i + 1u);
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; wr[n].pImageInfo = &ii[i];
            ++n;
        }
    }
    if (mParams.buffer)
    {
        wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset; wr[n].dstBinding = 5;
        wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; wr[n].pBufferInfo = &bi;
        ++n;
    }
    if (mTiles.buffer)
    {
        wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset; wr[n].dstBinding = 9;
        wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &ti;
        ++n;
    }
    if (mDrawVis.buffer)
    {
        wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset; wr[n].dstBinding = 10;
        wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &vi;
        ++n;
    }
    if (mScanSet && mTarget[1].image && mTiles.buffer)
    {
        scanImg = {VK_NULL_HANDLE, mTarget[1].view, rLayout};
        wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mScanSet; wr[n].dstBinding = 0;
        wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; wr[n].pImageInfo = &scanImg;
        ++n;
        wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mScanSet; wr[n].dstBinding = 1;
        wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &ti;
        ++n;
    }
    if (n) vkUpdateDescriptorSets(mCtx->device(), n, wr, 0, nullptr);
}

void LLCleanAlphaMBOITVK::writeParams(VkCommandBuffer cmd, const Params& p)
{
    // Once per frame before the first MBOIT pass: arm first-use-of-frame UNDEFINED alias barriers.
    mFrameFirstMom = mFrameFirstCut = mFrameFirstShade = mFrameFirstDepth = true;
    mShadeCondActive = false;
    if (!mParams.buffer) return;
    // last frame's uniform reads (VS + FS) -> this update -> this frame's reads (VS + FS)
    const VkBufferMemoryBarrier2 pre = mbBufBarrier(
        mParams.buffer, 0, sizeof(Params),
        VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    mbSubmitBarriers(cmd, &pre, 1, nullptr, 0);
    vkCmdUpdateBuffer(cmd, mParams.buffer, 0, sizeof(Params), &p);
    const VkBufferMemoryBarrier2 post = mbBufBarrier(
        mParams.buffer, 0, sizeof(Params),
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_UNIFORM_READ_BIT);
    mbSubmitBarriers(cmd, &post, 1, nullptr, 0);
}

void LLCleanAlphaMBOITVK::bindSet(VkCommandBuffer cmd) const
{
    if (!mDset) return;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
}

void LLCleanAlphaMBOITVK::beginMoments(VkCommandBuffer cmd)
{
    // Full-res (!mHalf): pre-compute the conservative pushed-back opaque depth into mDepth so hardware Early-Z
    // (reversed-Z GEQUAL, depthWrite off) rejects occluded alpha geometry before launching mbMomentsMain().
    // Caller has bound draw sets 0/1 and pushed the main view (as for recordCutoff).
    const bool useEarlyZ = !mHalf && mReady && mLive[P_DEPTH_PUSH] && mDepth.image && mDset;
    if (useEarlyZ)
    {
        const bool firstAliasD = mDepthAliased && mFrameFirstDepth;
        mFrameFirstDepth = false;
        const VkPipelineStageFlags2 depSrcS = firstAliasD ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : kDepthStages;
        const VkAccessFlags2 depSrcA = firstAliasD
            ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT)
            : (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
        const VkImageMemoryBarrier2 prePush = mbImgBarrier(
            mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            depSrcS, depSrcA,
            kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
        mbSubmitBarriers(cmd, nullptr, 0, &prePush, 1);

        VkRenderingAttachmentInfo pda{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        pda.imageView = mDepth.view; pda.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        pda.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; pda.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo pri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        pri.renderArea = {{0, 0}, {mW, mH}}; pri.layerCount = 1;
        pri.pDepthAttachment = &pda;
        vkCmdBeginRendering(cmd, &pri);
        const VkViewport pvp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
        const VkRect2D psc{{0, 0}, {mW, mH}};
        vkCmdSetViewport(cmd, 0, 1, &pvp);
        vkCmdSetScissor(cmd, 0, 1, &psc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_DEPTH_PUSH]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }

    // Transition moment targets [0, 1, 5] UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL so LOAD_OP_CLEAR uses hardware fast-clear.
    // On freshly allocated targets also transition remaining sampled targets into readLayout so every bound descriptor in
    // mDset holds a valid layout from the first frame (when V14-aliased, NEVER touch [2,3,4] here -- they alias W0/BS in E0
    // and transition in beginShade at E3; only the standalone 1x1 mTarget[7] when !mHalf needs the one-time init here).
    const bool firstAlias = mColorAliased && mFrameFirstMom;
    mFrameFirstMom = false;
    VkImageMemoryBarrier2 ib[kTargets + 1u]{};
    uint32_t ni = 0;
    const VkPipelineStageFlags2 srcS = firstAlias
        ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
        : (mFresh ? VK_PIPELINE_STAGE_2_NONE
                  : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                     | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT));
    const VkAccessFlags2 srcA = firstAlias
        ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT)
        : (mFresh ? 0 : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout rLayout = readLayout();
    const VkImageLayout oldMomLayout = (firstAlias || mFresh || !mUseGeneral) ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    const uint32_t momIdx[3] = {0u, 1u, 5u};
    for (uint32_t t : momIdx)
        ib[ni++] = mbImgBarrier(mTarget[t].image, VK_IMAGE_ASPECT_COLOR_BIT,
                                oldMomLayout, cLayout,
                                srcS, srcA,
                                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    if (useEarlyZ)
        ib[ni++] = mbImgBarrier(mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                                VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                                kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    if (mFresh)
    {
        if (mColorAliased)
        {
            if (!mHalf && mTarget[7].image)
                ib[ni++] = mbImgBarrier(mTarget[7].image, VK_IMAGE_ASPECT_COLOR_BIT,
                                        VK_IMAGE_LAYOUT_UNDEFINED, rLayout,
                                        VK_PIPELINE_STAGE_2_NONE, 0,
                                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        else
        {
            const uint32_t restIdx[5] = {2u, 3u, 4u, 6u, 7u};
            for (uint32_t t : restIdx)
                ib[ni++] = mbImgBarrier(mTarget[t].image, VK_IMAGE_ASPECT_COLOR_BIT,
                                        VK_IMAGE_LAYOUT_UNDEFINED, rLayout,
                                        VK_PIPELINE_STAGE_2_NONE, 0,
                                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        }
        mFresh = false;
    }
    mbSubmitBarriers(cmd, nullptr, 0, ib, ni);
    // the moments (0, 1) cleared to 0; the nearest layer (target 5) to 2, beyond the warp's [-1, 1] (no layer)
    VkRenderingAttachmentInfo ca[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
    {
        const uint32_t t = momIdx[i];
        const float c = i < 2u ? 0.f : 2.f;
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mTarget[t].view;
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ca[i].clearValue.color = {{c, c, c, c}};
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mMw, mMh}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 3; ri.pColorAttachments = ca;
    if (useEarlyZ) ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mMw, mMh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanAlphaMBOITVK::endMoments(VkCommandBuffer cmd, bool publish)
{
    vkCmdEndRendering(cmd);
    if (!publish) return;
    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout rLayout = readLayout();
    const uint32_t momIdx[3] = {0u, 1u, 5u};
    VkImageMemoryBarrier2 ib[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
        ib[i] = mbImgBarrier(mTarget[momIdx[i]].image, VK_IMAGE_ASPECT_COLOR_BIT,
                             cLayout, rLayout,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                             VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, 3);
}

void LLCleanAlphaMBOITVK::resumeMomentsOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout)
{
    const VkImageLayout cLayout = colorLayout();
    const uint32_t momIdx[3] = {0u, 1u, 5u};
    // Static moments' additive/MIN writes -> rigged moments' additive/MIN loads & writes; targets stay in cLayout.
    VkImageMemoryBarrier2 ib[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
        ib[i] = mbImgBarrier(mTarget[momIdx[i]].image, VK_IMAGE_ASPECT_COLOR_BIT,
                             cLayout, cLayout,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, 3);
    VkRenderingAttachmentInfo ca[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mTarget[momIdx[i]].view;
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = depth; da.imageLayout = depthLayout;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mMw, mMh}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 3; ri.pColorAttachments = ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mMw, mMh}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void LLCleanAlphaMBOITVK::recordCutoff(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_TILE_SCAN] || !mLive[P_CUTOFF] || !mDepth.image || !mTiles.buffer || !mScanSet) return;
    // Step 1: reset indirect draw command {vertexCount=6, instanceCount=0, firstVertex=0, firstInstance=0}
    // after any previous chain's indirect/VS/conditional-rendering reads of mTiles.
    const bool condRend = mCtx && mCtx->conditionalRenderingEnabled();
    const VkPipelineStageFlags2 condStage = condRend ? VK_PIPELINE_STAGE_2_CONDITIONAL_RENDERING_BIT_EXT : 0u;
    const VkAccessFlags2 condAccess = condRend ? VK_ACCESS_2_CONDITIONAL_RENDERING_READ_BIT_EXT : 0u;
    const VkBufferMemoryBarrier2 tilePreUpd = mbBufBarrier(
        mTiles.buffer, 0, 16u,
        VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT
            | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | condStage,
        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    mbSubmitBarriers(cmd, &tilePreUpd, 1, nullptr, 0);
    const uint32_t initCmd[4] = {6u, 0u, 0u, 0u};
    vkCmdUpdateBuffer(cmd, mTiles.buffer, 0, sizeof(initCmd), initCmd);
    const VkBufferMemoryBarrier2 tilePostUpd = mbBufBarrier(
        mTiles.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT
            | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | condStage,
        VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
        VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    mbSubmitBarriers(cmd, &tilePostUpd, 1, nullptr, 0);

    // Step 2: 16x16 active-tile scan over uMbMomB -> emits packed tile coords + instanceCount.
    struct { uint32_t mw, mh, mode, halfRes; } scanPc{mMw, mMh, mMode, mHalf ? 1u : 0u};
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_TILE_SCAN]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mScanLayout, 0, 1, &mScanSet, 0, nullptr);
    vkCmdPushConstants(cmd, mScanLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(scanPc), &scanPc);
    vkCmdDispatch(cmd, mTilesX, mTilesY, 1);

    const VkBufferMemoryBarrier2 tileReady = mbBufBarrier(
        mTiles.buffer, 0, VK_WHOLE_SIZE,
        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
        VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | condStage,
        VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | condAccess);

    const VkImageLayout cLayout = colorLayout();
    const VkImageLayout rLayout = readLayout();
    const bool firstAliasC = mColorAliased && mFrameFirstCut;
    const bool firstAliasD = mDepthAliased && mFrameFirstDepth;
    mFrameFirstCut = false;
    mFrameFirstDepth = false;
    const VkImageLayout preWriteOld = (firstAliasC || !mUseGeneral) ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    const VkPipelineStageFlags2 cutSrcS = firstAliasC ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
                                                      : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    const VkAccessFlags2 cutSrcA = firstAliasC ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT)
                                               : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    const VkPipelineStageFlags2 depSrcS = firstAliasD ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : kDepthStages;
    const VkAccessFlags2 depSrcA = firstAliasD
        ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT)
        : (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);

    if (mHalf && mLive[P_CUTOFF_HALF] && mTarget[7].image)
    {
        // Pass 2a: active 8x8 moment tiles into mTarget[7] (fast-cleared to 3.0 = empty).
        const VkImageMemoryBarrier2 halfToAtt = mbImgBarrier(
            mTarget[7].image, VK_IMAGE_ASPECT_COLOR_BIT,
            preWriteOld, cLayout,
            cutSrcS, cutSrcA,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        mbSubmitBarriers(cmd, &tileReady, 1, &halfToAtt, 1);

        VkRenderingAttachmentInfo ha{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ha.imageView = mTarget[7].view; ha.imageLayout = cLayout;
        ha.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; ha.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ha.clearValue.color = {{3.f, 3.f, 3.f, 3.f}};
        VkRenderingInfo hri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        hri.renderArea = {{0, 0}, {mMw, mMh}}; hri.layerCount = 1;
        hri.colorAttachmentCount = 1; hri.pColorAttachments = &ha;
        vkCmdBeginRendering(cmd, &hri);
        const VkViewport hvp{0.f, 0.f, (float)mMw, (float)mMh, 0.f, 1.f};
        const VkRect2D hsc{{0, 0}, {mMw, mMh}};
        vkCmdSetViewport(cmd, 0, 1, &hvp);
        vkCmdSetScissor(cmd, 0, 1, &hsc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_CUTOFF_HALF]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
        vkCmdDrawIndirect(cmd, mTiles.buffer, 0, 1, 16u);
        vkCmdEndRendering(cmd);

        const VkImageMemoryBarrier2 preCut[3] = {
            mbImgBarrier(mTarget[7].image, VK_IMAGE_ASPECT_COLOR_BIT,
                         cLayout, rLayout,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
            mbImgBarrier(mTarget[6].image, VK_IMAGE_ASPECT_COLOR_BIT,
                         preWriteOld, cLayout,
                         cutSrcS, cutSrcA,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT),
            mbImgBarrier(mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                         depSrcS, depSrcA,
                         kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT),
        };
        mbSubmitBarriers(cmd, nullptr, 0, preCut, 3);
    }
    else
    {
        const VkImageMemoryBarrier2 preCut[2] = {
            mbImgBarrier(mTarget[6].image, VK_IMAGE_ASPECT_COLOR_BIT,
                         preWriteOld, cLayout,
                         cutSrcS, cutSrcA,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT),
            mbImgBarrier(mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                         VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                         depSrcS, depSrcA,
                         kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT),
        };
        mbSubmitBarriers(cmd, &tileReady, 1, preCut, 2);
    }

    // Pass 2: active 16x16 render tiles into mTarget[6] (uMbNearFn, DONT_CARE on untouched tiles which are never
    // read by P_SHADE/P_RESOLVE) and mDepth (fast-cleared to 1.0 = reversed-Z near plane so Early-Z rejects all
    // fragments in inactive tiles).
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = mTarget[6].view; ca.imageLayout = cLayout;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {1.f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_CUTOFF]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
    vkCmdDrawIndirect(cmd, mTiles.buffer, 0, 1, 16u);
    vkCmdEndRendering(cmd);

    // Publish mTarget[6] -> rLayout and mDepth -> DEPTH_READ_ONLY_OPTIMAL for P_SHADE.
    // kDepthStages on src covers both LOAD_OP_CLEAR (EARLY_FRAGMENT_TESTS) and gl_FragDepth (LATE_FRAGMENT_TESTS).
    const VkImageMemoryBarrier2 pub[2] = {
        mbImgBarrier(mTarget[6].image, VK_IMAGE_ASPECT_COLOR_BIT,
                     cLayout, rLayout,
                     VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT),
        mbImgBarrier(mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
                     VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
                     kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                     kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT),
    };
    mbSubmitBarriers(cmd, nullptr, 0, pub, 2);
}

void LLCleanAlphaMBOITVK::beginShade(VkCommandBuffer cmd)
{
    const VkImageLayout cLayout = colorLayout();
    const bool firstAliasS = mColorAliased && mFrameFirstShade;
    mFrameFirstShade = false;
    const VkImageLayout preWriteOld = (firstAliasS || !mUseGeneral) ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    const VkPipelineStageFlags2 srcS = firstAliasS ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
                                                   : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    const VkAccessFlags2 srcA = firstAliasS ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT)
                                            : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
    VkImageMemoryBarrier2 ib[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
        ib[i] = mbImgBarrier(mTarget[2u + i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                             preWriteOld, cLayout,
                             srcS, srcA,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, 3);
    // Gate all shade draws (including resumeShadeOver) on mTiles.instanceCount (offset 4) when
    // VK_EXT_conditional_rendering is available: 0 active tiles => 0 shade draws executed on GPU.
    if (mCtx && mCtx->conditionalRenderingEnabled() && mTiles.buffer)
    {
        mCtx->cmdBeginConditionalRendering(cmd, mTiles.buffer, sizeof(uint32_t));
        mShadeCondActive = true;
    }
    // Normal frames (kGlowFormat): avoid clearing all 112 MB of shade targets via LOAD_OP_CLEAR;
    // instead clear ONLY active 16x16 tiles via P_SHADE_CLEAR driven by mTiles (0 quads when empty,
    // exact coverage match with P_RESOLVE when active). Debug modes (RGBA16F glow) keep LOAD_OP_CLEAR.
    const bool tileClear = (mGlowFormat == kGlowFormat) && mReady && mLive[P_SHADE_CLEAR] && mTiles.buffer && mDset;
    VkRenderingAttachmentInfo ca[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mTarget[2u + i].view;
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = tileClear ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_CLEAR;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        const float c = i == 2u ? 1.f : 0.f;   // sums 0, revealage 1
        ca[i].clearValue.color = {{c, c, c, c}};
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;   // (tested, never written)
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 3; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    if (tileClear)
    {
        const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
        const VkRect2D sc{{0, 0}, {mW, mH}};
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_SHADE_CLEAR]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
        vkCmdDrawIndirect(cmd, mTiles.buffer, 0, 1, 16u);
    }
}

void LLCleanAlphaMBOITVK::endShade(VkCommandBuffer cmd, bool publish)
{
    vkCmdEndRendering(cmd);
    if (publish)
    {
        if (mShadeCondActive)
        {
            if (mCtx) mCtx->cmdEndConditionalRendering(cmd);
            mShadeCondActive = false;
        }
        const VkImageLayout cLayout = colorLayout();
        const VkImageLayout rLayout = readLayout();
        VkImageMemoryBarrier2 ib[3]{};
        for (uint32_t i = 0; i < 3u; ++i)
            ib[i] = mbImgBarrier(mTarget[2u + i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                                 cLayout, rLayout,
                                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
        mbSubmitBarriers(cmd, nullptr, 0, ib, 3);
    }
}

void LLCleanAlphaMBOITVK::resumeShadeOver(VkCommandBuffer cmd, VkImageView depth, VkImageLayout depthLayout)
{
    const VkImageLayout cLayout = colorLayout();
    // the first shade round's blends -> this round's (LOAD + blend); targets stay in cLayout.
    VkImageMemoryBarrier2 ib[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
        ib[i] = mbImgBarrier(mTarget[2u + i].image, VK_IMAGE_ASPECT_COLOR_BIT,
                             cLayout, cLayout,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                             VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, ib, 3);
    VkRenderingAttachmentInfo ca[3]{};
    for (uint32_t i = 0; i < 3u; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mTarget[2u + i].view;
        ca[i].imageLayout = cLayout;
        ca[i].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = depth; da.imageLayout = depthLayout;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;   // (tested, never written)
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = 3; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
}

void LLCleanAlphaMBOITVK::resumeShadeOverAvDepth(VkCommandBuffer cmd, VkImageView fallbackAvDepth)
{
    if (!mReady || !mLive[P_AV_DEPTH_MERGE] || !mDepth.image || !mTiles.buffer || !mDset)
    {
        resumeShadeOver(cmd, fallbackAvDepth, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL);
        return;
    }
    // Merge uAvatarSceneDepth (set 0 binding 69, already in DEPTH_READ_ONLY_OPTIMAL) into mDepth
    // (which currently holds max(zO_pushed, zCutoff) on active tiles and 1.0 on inactive tiles) via
    // reversed-Z GREATER depth write -> produces exact max(mAvDepth, zCutoff) at 0 extra VRAM.
    const VkImageMemoryBarrier2 toAtt = mbImgBarrier(
        mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, &toAtt, 1);

    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mDepth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo mri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    mri.renderArea = {{0, 0}, {mW, mH}}; mri.layerCount = 1;
    mri.pDepthAttachment = &da;
    vkCmdBeginRendering(cmd, &mri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_AV_DEPTH_MERGE]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
    vkCmdDrawIndirect(cmd, mTiles.buffer, 0, 1, 16u);
    vkCmdEndRendering(cmd);

    const VkImageMemoryBarrier2 toRo = mbImgBarrier(
        mDepth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
        kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    mbSubmitBarriers(cmd, nullptr, 0, &toRo, 1);

    resumeShadeOver(cmd, mDepth.view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL);
}

void LLCleanAlphaMBOITVK::recordResolve(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_RESOLVE] || !mDset || !mTiles.buffer) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_RESOLVE]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset, 0, nullptr);
    vkCmdDrawIndirect(cmd, mTiles.buffer, 0, 1, 16u);
}

void LLCleanAlphaMBOITVK::freeTargets()
{
    if (!mCtx) return;
    for (GpuImage& t : mTarget)
        if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (mDepth.image) { mCtx->destroyImage(mDepth); mDepth = GpuImage{}; }
    if (mTiles.buffer) { mCtx->destroyBuffer(mTiles); mTiles = GpuBuffer{}; }
    if (mDrawVis.buffer) { mCtx->destroyBuffer(mDrawVis); mDrawVis = GpuBuffer{}; }
    mDrawVisStrideWords = mDrawVisCap = 0u;
    for (VkBuffer& b : mVisBound) b = VK_NULL_HANDLE;
    mColorAliased = mDepthAliased = false;
    mColorAliasEpoch = mDepthAliasEpoch = 0u;
    mMode = 0; mW = mH = mMw = mMh = mTilesX = mTilesY = 0;
    mHalf = false;
    mShadeCondActive = false;
}

void LLCleanAlphaMBOITVK::destroyStage(VkDevice dev)
{
    for (VkPipeline& p : mStage)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
}

void LLCleanAlphaMBOITVK::destroyPipelines(VkDevice dev)
{
    vkDeviceWaitIdle(dev);
    for (VkPipeline& p : mLive)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
    mReady = false;
}

void LLCleanAlphaMBOITVK::destroy(VkDevice dev)
{
    if (!dev) return;
    // (the renderer calls this only with no job running, except at shutdown: stop them starting more compiles,
    //  then wait for the ones already in the driver -- the stage pipelines they write are ours)
    cancelJobs();
    for (PipelineJobSlot& j : mSlot) j.wait();
    mInRound = false;
    destroyStage(dev);
    destroyPipelines(dev);   // (waits for the device)
    if (mLayout) { vkDestroyPipelineLayout(dev, mLayout, nullptr); mLayout = VK_NULL_HANDLE; }
    if (mScanLayout) { vkDestroyPipelineLayout(dev, mScanLayout, nullptr); mScanLayout = VK_NULL_HANDLE; }
    if (mVisLayout) { vkDestroyPipelineLayout(dev, mVisLayout, nullptr); mVisLayout = VK_NULL_HANDLE; }
    mBuiltKey = ~0ull;
    for (VkFormat& f : mBuiltFormats) f = VK_FORMAT_UNDEFINED;
    mWantMode = mBuiltMode = 0;
    freeTargets();
    if (mParams.buffer && mCtx) { mCtx->destroyBuffer(mParams); mParams = GpuBuffer{}; }
    mVisPool.destroy();
    if (mVisDsl) vkdDestroySetLayout(dev, mVisDsl);
    mVisDsl = VK_NULL_HANDLE; mVisSet = VK_NULL_HANDLE;
    mScanPool.destroy();
    if (mScanDsl) vkdDestroySetLayout(dev, mScanDsl);
    mScanDsl = VK_NULL_HANDLE; mScanSet = VK_NULL_HANDLE;
    mPool.destroy();
    if (mDsl) vkdDestroySetLayout(dev, mDsl);
    mDsl = VK_NULL_HANDLE; mDset = VK_NULL_HANDLE;
}
