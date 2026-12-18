/**
 * @file llcleanblendsplitvk.cpp
 * @brief Split transparency (RenderVKBlendSplit): see llcleanblendsplitvk.h, clean_bs_common.glsl,
 *        clean_bs_volume.frag, clean_bs_light.frag, clean_bs_debug.frag and clean_draw.frag (CLEAN_BS_FRONT,
 *        CLEAN_BLEND_SPLIT).
 */
#include "linden_common.h"

#include "llcleanblendsplitvk.h"
#include "llcleanalphamboitvk.h"
#include "llcleanpipeneeds.h"
#include "vk_world_shaders_spv.h"

#include "llerror.h"

#include <algorithm>
#include <chrono>
#include <cstring>

namespace
{
double bsClock()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

VkShaderModule bsModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(dev, &ci, nullptr, &m));
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

void bsMemBarrier(VkCommandBuffer cmd, VkPipelineStageFlags2 src, VkAccessFlags2 srcA, VkPipelineStageFlags2 dst, VkAccessFlags2 dstA)
{
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = src; mb.srcAccessMask = srcA; mb.dstStageMask = dst; mb.dstAccessMask = dstA;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &d);
}

constexpr VkPipelineStageFlags2 kDepthStages = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;

// The set's bindings (clean_bs_common.glsl THE SET + binding 25: front-scan occ SSBO, binding 26: 3D volume work SSBO).
constexpr uint32_t kBindParams = 0, kBindVolRead = 1, kBindFront = 7, kBindDepth = 12, kBindLit = 13, kBindVolWrite = 14,
                   kBindHist = 20, kBindColFar = 24, kBindTileOcc = 25, kBindVolWork = 26, kBindCount = 27;

// CREATE-INFO GUARD (the first in-world run crashed in the driver, 2026-11-22: stage B / D took the LIT_ALPHA desc,
// which the renderer records WITHOUT its modules -- mLitDbgDesc keeps vert / frag / fragSpec null -- so the driver
// dereferenced a null VS). Every pipeline is checked before it is queued: a vertex (or mesh) and a fragment module,
// a layout, and no blending on an integer attachment. A refused desc is logged and not built (the round then fails
// and the sorted path stays).
bool bsIntegerFormat(VkFormat f)
{
    switch (f)
    {
    case VK_FORMAT_R8_UINT: case VK_FORMAT_R8G8_UINT: case VK_FORMAT_R8G8B8A8_UINT: case VK_FORMAT_R16_UINT:
    case VK_FORMAT_R16G16_UINT: case VK_FORMAT_R16G16B16A16_UINT: case VK_FORMAT_R32_UINT: case VK_FORMAT_R32G32_UINT:
    case VK_FORMAT_R32G32B32A32_UINT: case VK_FORMAT_R8_SINT: case VK_FORMAT_R16_SINT: case VK_FORMAT_R32_SINT:
    case VK_FORMAT_R32G32_SINT: case VK_FORMAT_R32G32B32A32_SINT:
        return true;
    default:
        return false;
    }
}
const char* bsDescProblem(const GraphicsPipelineDesc& d)
{
    if (!d.vert && !d.mesh) return "no vertex shader module";
    if (!d.frag) return "no fragment shader module";
    if (!d.layout) return "no pipeline layout";
    if (d.fragSpec && d.fragSpec->dataSize && !d.fragSpec->pData) return "specialization data size without data";
    if (d.fragSpec && d.fragSpec->mapEntryCount && !d.fragSpec->pMapEntries) return "specialization entries missing";
    if (!d.noColor)
    {
        const bool anyBlend = d.blend || d.additive || d.customBlend || d.oitMrt || d.addMrt || d.premultipliedOver;
        if (d.mrtCount > 0)
        {
            for (uint32_t i = 0; i < std::min<uint32_t>(d.mrtCount, GraphicsPipelineDesc::kMaxMrt); ++i)
            {
                if (d.mrtFormats[i] == VK_FORMAT_UNDEFINED) return "an MRT attachment without a format";
                if ((d.oitMrt || d.addMrt) && bsIntegerFormat(d.mrtFormats[i])) return "blending on an integer MRT attachment";
            }
        }
        else if (anyBlend && (bsIntegerFormat(d.colorFormat) || bsIntegerFormat(d.glowFormat) || bsIntegerFormat(d.reactFormat)))
            return "blending on an integer attachment";
    }
    return nullptr;
}
void bsCreate(VkDevice dev, const GraphicsPipelineDesc& d, VkPipeline* out, const char* name)
{
    if (const char* why = bsDescProblem(d))
    {
        LL_WARNS("VKBlendSplit") << name << ": pipeline NOT created -- invalid create info (" << why << ")" << LL_ENDL;
        return;
    }
    createGraphicsPipelineInto(dev, d, out, name);
}

const char* const kPipeName[LLCleanBlendSplitVK::P_COUNT] = {
    "split transparency volume", "split transparency volume (rayquery)", "split transparency column depth",
    "split transparency front scan", "split transparency front surface", "split transparency blend",
    "split transparency blend (MBOIT shade)", "split transparency slice view", "split transparency front pick",
    "split transparency front pick (rigged)", "split transparency front surface (rigged)", "split transparency blend (rigged)",
    "split transparency blend (MBOIT shade, rigged)",
    "split transparency front pick (lean)", "split transparency front pick (rigged, lean)",
    "split transparency front pick fallback (lean)", "split transparency front pick fallback (rigged, lean)",
    "split transparency front surface (lean)", "split transparency front surface (rigged, lean)",
    "split transparency blend (static av lean)",
    "split transparency blend (MBOIT shade, lean)", "split transparency blend (MBOIT shade, rigged, lean)",
    "split transparency pick depth seed",
    "split transparency pick winner scan", "split transparency pick winner compact",
    "split transparency volume occupancy", "split transparency volume compact"};
} // namespace

bool LLCleanBlendSplitVK::pipelinesPending() const
{
    for (const PipelineJobSlot& j : mSlot) if (j.pending()) return true;
    return false;
}

void LLCleanBlendSplitVK::cancelJobs()
{
    for (PipelineJobSlot& j : mSlot) if (j.job) pipelineJobCancel(j.job);
}

bool LLCleanBlendSplitVK::ensurePipelines(const Build& b)
{
    if (!b.ctx || !b.alphaDesc.layout) return false;
    VkDevice dev = b.ctx->device();
    for (uint32_t i = 0; i < P_COUNT; ++i)
        if (mSlot[i].poll())
            LL_INFOS("VKBlendSplit") << kPipeName[i] << ": " << (mStage[i] ? "compiled" : "FAILED") << " in "
                                     << (S32)((bsClock() - mSince[i]) * 1000.0) << " ms wall (background)" << LL_ENDL;
    if (mInRound && !pipelinesPending())
    {
        // The round is done: install it whole. The ray-query volume and the MBOIT shade are optional (the plain
        // volume takes a traced frame's place; MBOIT frames keep MBOIT's own shade). Stage C has no pipeline here: it
        // is the deferred uber kernel.
        mInRound = false;
        const bool ok = mStage[P_VOLUME] && mStage[P_COL_FAR] && mStage[P_VOL_OCC] && mStage[P_VOL_COMPACT]
                     && mStage[P_PICK] && mStage[P_FRONT] && mStage[P_BLEND] && mStage[P_SLICE];
        if (ok)
        {
            if (mReady) destroyPipelines(dev);   // (a key change: the old set may be in flight -- one device wait)
            std::memcpy(mLive, mStage, sizeof(mLive));
            std::memset(mStage, 0, sizeof(mStage));
            mLiveMbGlowFormat = mStageMbGlowFormat;
            mLiveMbMode = mStageMbMode;
            mReady = true;
        }
        else
        {
            destroyStage(dev);
            mRetryBuildAt = bsClock() + 5.0;
        }
        LL_INFOS("VKBlendSplit") << "split transparency pipelines "
                                 << (ok ? "ready" : (mReady ? "FAILED (the previous set stays)" : "FAILED (the sorted path stays; retry in 5 s)"))
                                 << " after " << (S32)((bsClock() - mRoundSince) * 1000.0) << " ms wall"
                                 << (ok && mStageRt && !mLive[P_VOLUME_RT] ? "; the ray-query volume failed (the plain one runs)" : "")
                                 << LL_ENDL;
    }
    if (pipelinesPending() || bsClock() < mRetryBuildAt) return mReady;
    const VkFormat wantMbGlow = b.mbGlowFormat != VK_FORMAT_UNDEFINED ? b.mbGlowFormat : LLCleanAlphaMBOITVK::kGlowFormat;
    const uint32_t wantMbMode = b.mbMode == 2u ? 2u : 1u;
    const bool fmtChanged = mBuiltFormats[0] != b.hdrFormat || mBuiltFormats[1] != b.glowFormat
                         || mBuiltFormats[2] != b.reactFormat || mBuiltFormats[3] != b.depthFormat
                         || mBuiltMbGlowFormat != wantMbGlow;
    const bool wantMb = b.dslMb != VK_NULL_HANDLE;
    const bool sameSel = mWantRt == b.rt && mWantMb == wantMb && (!wantMb || mBuiltMbMode == wantMbMode);
    if (mBuiltKey == b.specKey && !fmtChanged && sameSel) return mReady;
    if (mReady && !fmtChanged && b.generic && sameSel) { mBuiltKey = b.specKey; return mReady; }
    if (fmtChanged && mReady) destroyPipelines(dev);
    if (fmtChanged && mFrontDepth.image)
    {   // (the front depth takes the scene depth's format)
        vkDeviceWaitIdle(dev);
        freeTargets();
    }
    mCtx = b.ctx;
    bool setDirty = false;
    if (!mDsl)
    {
        setDirty = true;
        VK_CHECK(createSetLayout(dev, &mDsl, "mDslBlendSplit"));
        VK_CHECK(mPool.create(dev, "blendsplit", {{mDsl, 2u * kSlots}}));   // (two sets per slot)
        VKD_ALLOC_SOFT(mPool.allocate(mDsl, &mDset[0]), { destroy(dev); return false; });
        VKD_ALLOC_SOFT(mPool.allocate(mDsl, &mDset[1]), { destroy(dev); return false; });
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VK_CHECK(vkCreateSampler(dev, &sci, nullptr, &mSampler));
    }
    mGlowFormat = b.glowFormat;
    if (!mXluSet && b.dslDefer)
    {
        // STAGE C's set: a twin of the deferred lighting set (the renderer's layout), one set -- the front surface is
        // not double-buffered (written and read inside one frame).
        mDslDefer = b.dslDefer;
        if (mXluPool.create(dev, "blendsplit-xlu", {{mDslDefer, kSlots}}) != VK_SUCCESS
            || mXluPool.allocate(mDslDefer, &mXluSet) != VK_SUCCESS)
        {
            mXluSet = VK_NULL_HANDLE;
            LL_WARNS("VKBlendSplit") << "split transparency: the front light's deferred set could not be allocated; every "
                                        "layer takes the volume (no front layer)" << LL_ENDL;
        }
        mXluWritten = false;
        mXluGen = ~0ull;
        setDirty = true;
    }
    if (!mParams.buffer)
    {
        if (!setDirty) vkDeviceWaitIdle(dev);
        setDirty = true;
        mParams = mCtx->createBuffer(sizeof(Params), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (!mParams.buffer) { mRetryBuildAt = bsClock() + 5.0; return false; }
    }
    if (!mScanDsl)
    {
        VkDescriptorSetLayoutBinding sb[2]{};
        sb[0].binding = 0; sb[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sb[0].descriptorCount = 1;
        sb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[1].binding = 1; sb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sb[1].descriptorCount = 1;
        sb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 2; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mScanDsl, "mDslBlendSplitScan"));
        VkPushConstantRange spr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 8u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mScanDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &spr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mScanLayout, "mBlendSplitScanLayout"));
        if (mScanPool.create(dev, "blendsplit-scan", {{mScanDsl, kSlots}}) == VK_SUCCESS)
        {
            if (mScanPool.allocate(mScanDsl, &mScanSet) != VK_SUCCESS) mScanSet = VK_NULL_HANDLE;
        }
        setDirty = true;
    }
    if (!mPickScanDsl)
    {
        VkDescriptorSetLayoutBinding sb[2]{};
        sb[0].binding = 0; sb[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sb[0].descriptorCount = 1;
        sb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[1].binding = 1; sb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sb[1].descriptorCount = 1;
        sb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 2; lci.pBindings = sb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mPickScanDsl, "mDslBlendSplitPickScan"));
        VkPushConstantRange spr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 16u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mPickScanDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &spr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mPickScanLayout, "mBlendSplitPickScanLayout"));
        if (mPickScanPool.create(dev, "blendsplit-pick-scan", {{mPickScanDsl, kSlots}}) == VK_SUCCESS)
        {
            if (mPickScanPool.allocate(mPickScanDsl, &mPickScanSet) != VK_SUCCESS) mPickScanSet = VK_NULL_HANDLE;
        }
        mPickScanBoundView = VK_NULL_HANDLE;
        mPickScanBoundWinBits = VK_NULL_HANDLE;
    }
    if (!mPickCompactDsl)
    {
        VkDescriptorSetLayoutBinding cb[3]{};
        for (uint32_t i = 0; i < 3u; ++i)
        {
            cb[i].binding = i; cb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; cb[i].descriptorCount = 1;
            cb[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 3; lci.pBindings = cb;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mPickCompactDsl, "mDslBlendSplitPickCompact"));
        VkPushConstantRange cpr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 8u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mPickCompactDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &cpr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mPickCompactLayout, "mBlendSplitPickCompactLayout"));
        if (mPickCompactPool.create(dev, "blendsplit-pick-compact", {{mPickCompactDsl, 1u}}) == VK_SUCCESS)
        {
            if (mPickCompactPool.allocate(mPickCompactDsl, &mPickCompactSet) != VK_SUCCESS) mPickCompactSet = VK_NULL_HANDLE;
        }
        mPickCompactBoundWinBits = VK_NULL_HANDLE;
        mPickCompactBoundCmd = VK_NULL_HANDLE;
        mPickCompactBoundCtr = VK_NULL_HANDLE;
    }
    if (!mVolOccDsl)
    {
        VkDescriptorSetLayoutBinding ob[13]{};
        for (uint32_t i = 0; i < 13u; ++i)
        {
            ob[i].binding = i;
            ob[i].descriptorType = (i == 0u) ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            ob[i].descriptorCount = 1;
            ob[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        }
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 13; lci.pBindings = ob;
        VK_CHECK(vkdCreateSetLayout(dev, &lci, &mVolOccDsl, "mDslBlendSplitVolOcc"));
        VkPushConstantRange opr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 32u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mVolOccDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &opr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mVolOccLayout, "mBlendSplitVolOccLayout"));
        if (mVolOccPool.create(dev, "blendsplit-vol-occ", {{mVolOccDsl, kSlots}}) == VK_SUCCESS)
        {
            if (mVolOccPool.allocate(mVolOccDsl, &mVolOccSet) != VK_SUCCESS) mVolOccSet = VK_NULL_HANDLE;
        }
        mVolOccWritten = false;
        setDirty = true;
    }
    if (!mVolCompactLayout && mDsl)
    {
        VkPushConstantRange cpr{VK_SHADER_STAGE_COMPUTE_BIT, 0, 8u};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 1; pli.pSetLayouts = &mDsl;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &cpr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mVolCompactLayout, "mBlendSplitVolCompactLayout"));
    }
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, b.pushBytes};
    VkPushConstantRange cpr{VK_SHADER_STAGE_COMPUTE_BIT, 0, b.pushBytes};
    if (!mLayout)
    {
        const VkDescriptorSetLayout sets[3] = {b.dslDraw0, b.dslDraw1, mDsl};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayout, "mBlendSplitLayout"));
    }
    if (!mVolCompLayout)
    {
        const VkDescriptorSetLayout sets[3] = {b.dslDraw0, b.dslDraw1, mDsl};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &cpr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mVolCompLayout, "mBlendSplitVolCompLayout"));
    }
    if (!mVolCompLayoutRt && b.dslRt)
    {
        const VkDescriptorSetLayout sets[4] = {b.dslDraw0, b.dslDraw1, mDsl, b.dslRt};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 4; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &cpr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mVolCompLayoutRt, "mBlendSplitVolCompLayoutRt"));
    }
    if (!mLayoutMb && b.dslMb)
    {
        const VkDescriptorSetLayout sets[4] = {b.dslDraw0, b.dslDraw1, b.dslMb, mDsl};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 4; pli.pSetLayouts = sets;
        pli.pushConstantRangeCount = 1; pli.pPushConstantRanges = &pr;
        VK_CHECK(vkdCreatePipelineLayout(dev, &pli, &mLayoutMb, "mBlendSplitLayoutMb"));
    }
    if (setDirty) writeSets();

    // ---- a new round: one job per pipeline ----
    const bool rt = b.rt && mVolCompLayoutRt;
    VkFormatProperties d32s8Props{};
    vkGetPhysicalDeviceFormatProperties(b.ctx->physicalDevice(), VK_FORMAT_D32_SFLOAT_S8_UINT, &d32s8Props);
    const bool useStencil = (d32s8Props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0u;
    const VkFormat pickDepthFmt = useStencil ? VK_FORMAT_D32_SFLOAT_S8_UINT : b.depthFormat;
    auto job = [&](uint32_t i, const auto& fill)
    {
        mSince[i] = bsClock();
        {
            PipelineBatchScope batchScope(dev);   // (modules are made per job: each batch destroys its own)
            fill();
            PipelineJobOpts o;
            o.prio = VKPIPE_PRIO_USER;
            o.gate = false;
            o.what = kPipeName[i];
            o.family = i == P_VOLUME_RT ? llpipeneeds::FAM_BLEND_SPLIT_RT : llpipeneeds::FAM_BLEND_SPLIT;
            mSlot[i].start(pipelineBatchFlushAsync(dev, o));
        }
        LL_INFOS("VKBlendSplit") << kPipeName[i] << ": " << (mSlot[i].pending() ? "compile started (background)" : "refused / nothing queued")
                                 << LL_ENDL;
    };
    auto mod = [&](const uint32_t* code, size_t bytes, const char* name) { return bsModule(dev, code, bytes, name); };
    auto drop = [&](VkShaderModule m) { if (m) destroyShaderModuleDeferred(dev, m, nullptr); };
    // A fullscreen pass (the MBOIT fullscreen VS): no vertex input.
    auto fullscreen = [&](VkShaderModule vs, VkShaderModule fs, VkPipelineLayout lay)
    {
        GraphicsPipelineDesc d;
        d.vert = vs; d.frag = fs; d.layout = lay; d.fragSpec = b.spec;
        d.cullMode = VK_CULL_MODE_NONE; d.depthTest = false; d.depthWrite = false;
        return d;
    };
    mInRound = true;
    mRoundSince = bsClock();
    mStageRt = rt;
    mStageMbGlowFormat = wantMbGlow;
    mStageMbMode = wantMbMode;
    auto volume = [&](uint32_t i, const uint32_t* code, size_t bytes, const char* name, VkPipelineLayout lay)
    {
        job(i, [&]()
        {
            // A (Pass V3): indirect compute lighting over compacted active froxels.
            VkShaderModule cs = mod(code, bytes, name);
            createComputePipelineInto(dev, cs, lay, 0, b.spec, &mStage[i], kPipeName[i]);
            drop(cs);
        });
    };
    volume(P_VOLUME, kWorldBsVolumeCompSpv, kWorldBsVolumeCompSpv_bytes, "BsVolumeComp", mVolCompLayout);
    if (rt) volume(P_VOLUME_RT, kWorldBsVolumeCompRtSpv, kWorldBsVolumeCompRtSpv_bytes, "BsVolumeCompRt", mVolCompLayoutRt);
    if (mVolOccLayout)
        job(P_VOL_OCC, [&]()
        {
            VkShaderModule cs = mod(kWorldBsVolOccSpv, kWorldBsVolOccSpv_bytes, "BsVolOcc");
            createComputePipelineInto(dev, cs, mVolOccLayout, 0, nullptr, &mStage[P_VOL_OCC], kPipeName[P_VOL_OCC]);
            drop(cs);
        });
    if (mVolCompactLayout)
        job(P_VOL_COMPACT, [&]()
        {
            VkShaderModule cs = mod(kWorldBsVolCompactSpv, kWorldBsVolCompactSpv_bytes, "BsVolCompact");
            createComputePipelineInto(dev, cs, mVolCompactLayout, 0, nullptr, &mStage[P_VOL_COMPACT], kPipeName[P_VOL_COMPACT]);
            drop(cs);
        });
    job(P_COL_FAR, [&]()
    {
        VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
        VkShaderModule fs = mod(kWorldBsColFarSpv, kWorldBsColFarSpv_bytes, "BsColFar");
        GraphicsPipelineDesc d = fullscreen(vs, fs, mLayout);
        d.fragSpec = nullptr;
        d.noColor = false; d.colorFormat = VK_FORMAT_R32_SFLOAT;
        d.depthFormat = VK_FORMAT_UNDEFINED;
        bsCreate(dev, d, &mStage[P_COL_FAR], kPipeName[P_COL_FAR]);
        drop(vs); drop(fs);
    });
    if (mScanLayout)
        job(P_FRONT_SCAN, [&]()
        {
            VkShaderModule cs = mod(kWorldBsFrontScanSpv, kWorldBsFrontScanSpv_bytes, "BsFrontScan");
            createComputePipelineInto(dev, cs, mScanLayout, 0, nullptr, &mStage[P_FRONT_SCAN], kPipeName[P_FRONT_SCAN]);
            drop(cs);
        });
    if (mPickScanLayout)
        job(P_PICK_SCAN, [&]()
        {
            VkShaderModule cs = mod(kWorldBsPickScanSpv, kWorldBsPickScanSpv_bytes, "BsPickScan");
            createComputePipelineInto(dev, cs, mPickScanLayout, 0, nullptr, &mStage[P_PICK_SCAN], kPipeName[P_PICK_SCAN]);
            drop(cs);
        });
    if (mPickCompactLayout)
        job(P_PICK_COMPACT, [&]()
        {
            VkShaderModule cs = mod(kWorldBsPickCompactSpv, kWorldBsPickCompactSpv_bytes, "BsPickCompact");
            createComputePipelineInto(dev, cs, mPickCompactLayout, 0, nullptr, &mStage[P_PICK_COMPACT], kPipeName[P_PICK_COMPACT]);
            drop(cs);
        });
    if (useStencil)
        job(P_DEPTH_SEED, [&]()
        {
            // Fullscreen depth seed: populates mFrontDepth with #731-pushed-back opaque depth (stencil cleared to 0)
            // before g_bs_pick so hardware Early-Z / ZCULL rejects occluded alpha before launching bsPickMain.
            VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
            VkShaderModule fs = mod(kWorldBsDepthSeedSpv, kWorldBsDepthSeedSpv_bytes, "BsDepthSeed");
            GraphicsPipelineDesc d = fullscreen(vs, fs, mLayout);
            d.fragSpec = nullptr;
            d.noColor = true;
            d.depthFormat = pickDepthFmt;
            d.stencilFormat = pickDepthFmt;
            d.depthTest = true; d.depthWrite = true;
            d.depthCompare = VK_COMPARE_OP_ALWAYS; d.reverseZ = false;
            bsCreate(dev, d, &mStage[P_DEPTH_SEED], kPipeName[P_DEPTH_SEED]);
            drop(vs); drop(fs);
        });
    // B1 / B2 / D / D-MBOIT for one list kind: the STATIC lists (the LIT_ALPHA state, the static world VS) or the
    // RIGGED lists (#1678, avatar alpha: the LIT_RIG_ALPHA state -- its vertex input, the exact depth test -- and the
    // rigged VS; the same fragment modules). The recorded descs carry NO modules (mLitDbgDesc): the VS is ours to make.
    const bool rigOk = b.rigDesc.layout != VK_NULL_HANDLE && !b.rigDesc.bindings.empty();
    auto listPipes = [&](bool rig)
    {
        const GraphicsPipelineDesc& base = rig ? b.rigDesc : b.alphaDesc;
        // Dedicated lean VS twins (bit-identical invariant gl_Position):
        // P_PICK* uses dedicated -DCLEAN_VS_BS_PICK (+ -DCLEAN_NO_REZFX lean twin): strips dead tangent (and normal/pos on rigged);
        // P_FRONT_LEAN uses -DCLEAN_NO_WEATHER -DCLEAN_NO_REZFX -DCLEAN_GBUFFER_LEAN_OUT (keeping v_inst at loc 12);
        // P_FRONT / P_BLEND / P_BLEND_MB_RIG use GbufVS (which now also exports v_inst at loc 12 for rigged bsKey).
        const uint32_t* pickVsCode     = rig ? kWorldRiggedVertBsPickSpv : kWorldVertBsPickSpv;
        const size_t    pickVsBytes    = rig ? kWorldRiggedVertBsPickSpv_bytes : kWorldVertBsPickSpv_bytes;
        const char*     pickVsName     = rig ? "kWorldRiggedVertBsPickSpv" : "kWorldVertBsPickSpv";
        const uint32_t* pickLeanVsCode = rig ? kWorldRiggedVertBsPickLeanSpv : kWorldVertBsPickLeanSpv;
        const size_t    pickLeanVsBytes= rig ? kWorldRiggedVertBsPickLeanSpv_bytes : kWorldVertBsPickLeanSpv_bytes;
        const char*     pickLeanVsName = rig ? "kWorldRiggedVertBsPickLeanSpv" : "kWorldVertBsPickLeanSpv";
        const uint32_t* pickFbVsCode   = rig ? kWorldRiggedVertBsPickFbLeanSpv : kWorldVertBsPickFbLeanSpv;
        const size_t    pickFbVsBytes  = rig ? kWorldRiggedVertBsPickFbLeanSpv_bytes : kWorldVertBsPickFbLeanSpv_bytes;
        const char*     pickFbVsName   = rig ? "kWorldRiggedVertBsPickFbLeanSpv" : "kWorldVertBsPickFbLeanSpv";
        const uint32_t* pickFsCode     = rig ? kWorldFragBsPickRigSpv : kWorldFragBsPickSpv;
        const size_t    pickFsBytes    = rig ? kWorldFragBsPickRigSpv_bytes : kWorldFragBsPickSpv_bytes;
        const char*     pickFsName     = rig ? "FragBsPickRig" : "FragBsPick";
        const uint32_t* pickLeanFsCode = rig ? kWorldFragBsPickRigLeanSpv : kWorldFragBsPickLeanSpv;
        const size_t    pickLeanFsBytes= rig ? kWorldFragBsPickRigLeanSpv_bytes : kWorldFragBsPickLeanSpv_bytes;
        const char*     pickLeanFsName = rig ? "FragBsPickRigLean" : "FragBsPickLean";
        const uint32_t* pickFbFsCode   = rig ? kWorldFragBsPickRigFbLeanSpv : kWorldFragBsPickFbLeanSpv;
        const size_t    pickFbFsBytes  = rig ? kWorldFragBsPickRigFbLeanSpv_bytes : kWorldFragBsPickFbLeanSpv_bytes;
        const char*     pickFbFsName   = rig ? "FragBsPickRigFbLean" : "FragBsPickFbLean";
        const uint32_t* vsCode         = rig ? kWorldRiggedVertGbufSpv : kWorldVertGbufSpv;
        const size_t    vsBytes        = rig ? kWorldRiggedVertGbufSpv_bytes : kWorldVertGbufSpv_bytes;
        const char*     vsName         = rig ? "kWorldRiggedVertGbufSpv" : "kWorldVertGbufSpv";
        const uint32_t* frontLeanVsCode  = rig ? kWorldRiggedVertGbufLeanSpv : kWorldVertGbufFrontLeanSpv;
        const size_t    frontLeanVsBytes = rig ? kWorldRiggedVertGbufLeanSpv_bytes : kWorldVertGbufFrontLeanSpv_bytes;
        const char*     frontLeanVsName  = rig ? "kWorldRiggedVertGbufLeanSpv" : "kWorldVertGbufFrontLeanSpv";
        const uint32_t pPick = rig ? P_PICK_RIG : P_PICK, pFront = rig ? P_FRONT_RIG : P_FRONT;
        const uint32_t pPickLean = rig ? P_PICK_RIG_LEAN : P_PICK_LEAN;
        const uint32_t pPickFbLean = rig ? P_PICK_RIG_FB_LEAN : P_PICK_FB_LEAN;
        const uint32_t pFrontLean = rig ? P_FRONT_RIG_LEAN : P_FRONT_LEAN;
        const uint32_t pBlend = rig ? P_BLEND_RIG : P_BLEND, pBlendMb = rig ? P_BLEND_MB_RIG : P_BLEND_MB;
        const uint32_t pBlendMbLean = rig ? P_BLEND_MB_RIG_LEAN : P_BLEND_MB_LEAN;
        job(pPick, [&]()
        {
            // B1 THE PICK: the pick FS (the qualifying / fallback test alone) writing mFrontDepth (reversed-Z GREATER)
            // plus 1 R32_UINT winner-ID colour attachment (mPickIdView, aliased over mFront[5]) so clean_bs_pick_scan +
            // clean_bs_pick_compact reduce g_bs_front to winning draws only.
            VkShaderModule vs = mod(pickVsCode, pickVsBytes, pickVsName);
            VkShaderModule fs = mod(pickFsCode, pickFsBytes, pickFsName);
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = pickDepthFmt;
            d.stencilFormat = useStencil ? pickDepthFmt : VK_FORMAT_UNDEFINED;
            d.stencilMode = useStencil ? 3u : 0u;
            d.depthTest = true; d.depthWrite = true;
            d.depthCompare = VK_COMPARE_OP_LESS; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = true;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            d.noColor = false; d.mrtCount = 1; d.mrtFormats[0] = kPickIdFormat;
            d.colorFormat = VK_FORMAT_UNDEFINED; d.glowFormat = VK_FORMAT_UNDEFINED;
            bsCreate(dev, d, &mStage[pPick], kPipeName[pPick]);
            drop(vs); drop(fs);
        });
        job(pPickLean, [&]()
        {
            // (F15) Lean B1 pick twin (-DCLEAN_NO_REZFX + lean BS pick VS): bound when no RezFX slots are active.
            VkShaderModule vs = mod(pickLeanVsCode, pickLeanVsBytes, pickLeanVsName);
            VkShaderModule fs = mod(pickLeanFsCode, pickLeanFsBytes, pickLeanFsName);
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = pickDepthFmt;
            d.stencilFormat = useStencil ? pickDepthFmt : VK_FORMAT_UNDEFINED;
            d.stencilMode = useStencil ? 3u : 0u;
            d.depthTest = true; d.depthWrite = true;
            d.depthCompare = VK_COMPARE_OP_LESS; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = true;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            d.noColor = false; d.mrtCount = 1; d.mrtFormats[0] = kPickIdFormat;
            d.colorFormat = VK_FORMAT_UNDEFINED; d.glowFormat = VK_FORMAT_UNDEFINED;
            bsCreate(dev, d, &mStage[pPickLean], kPipeName[pPickLean]);
            drop(vs); drop(fs);
        });
        job(pPickFbLean, [&]()
        {
            // Lean Full-mode Pass 2 fallback pick twin (-DCLEAN_BS_PICK_FALLBACK -DCLEAN_NO_REZFX):
            // drops bsPickReflects + v_uv_raw (used when !mBsFrontReflOnly && !mRezFxActive).
            VkShaderModule vs = mod(pickFbVsCode, pickFbVsBytes, pickFbVsName);
            VkShaderModule fs = mod(pickFbFsCode, pickFbFsBytes, pickFbFsName);
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = pickDepthFmt;
            d.stencilFormat = useStencil ? pickDepthFmt : VK_FORMAT_UNDEFINED;
            d.stencilMode = useStencil ? 3u : 0u;
            d.depthTest = true; d.depthWrite = true;
            d.depthCompare = VK_COMPARE_OP_LESS; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = true;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            d.noColor = false; d.mrtCount = 1; d.mrtFormats[0] = kPickIdFormat;
            d.colorFormat = VK_FORMAT_UNDEFINED; d.glowFormat = VK_FORMAT_UNDEFINED;
            bsCreate(dev, d, &mStage[pPickFbLean], kPipeName[pPickFbLean]);
            drop(vs); drop(fs);
        });
        job(pFront, [&]()
        {
            // B2: the same state and VS, the front-surface FS (early_fragment_tests), EQUAL against the pick's key
            // and not written (the same two class draws): only the picked layer launches (one decode and write per
            // pixel); six attachments (F5 the true depth).
            VkShaderModule vs = mod(vsCode, vsBytes, vsName);
            VkShaderModule fs = mod(kWorldFragBsFrontSpv, kWorldFragBsFrontSpv_bytes, "FragBsFront");
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = pickDepthFmt;
            d.stencilFormat = useStencil ? pickDepthFmt : VK_FORMAT_UNDEFINED;
            d.stencilMode = useStencil ? 4u : 0u;
            d.depthTest = true; d.depthWrite = false;
            d.depthCompare = VK_COMPARE_OP_EQUAL; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = true;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            static_assert(kFrontCount <= GraphicsPipelineDesc::kMaxMrt, "B2 writes F0-F5");
            d.mrtCount = kFrontCount;
            d.mrtFormats[0] = kF0Format; d.mrtFormats[1] = kF1Format; d.mrtFormats[2] = kF2Format;
            d.mrtFormats[3] = kF3Format; d.mrtFormats[4] = kF4Format; d.mrtFormats[5] = kF5Format;
            bsCreate(dev, d, &mStage[pFront], kPipeName[pFront]);
            drop(vs); drop(fs);
        });
        job(pFrontLean, [&]()
        {
            // (F15) Lean B2 front twin (-DCLEAN_NO_WEATHER -DCLEAN_NO_REZFX + lean Front VS): bound when weather & RezFX are idle.
            VkShaderModule vs = mod(frontLeanVsCode, frontLeanVsBytes, frontLeanVsName);
            VkShaderModule fs = mod(kWorldFragBsFrontLeanSpv, kWorldFragBsFrontLeanSpv_bytes, "FragBsFrontLean");
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            d.views = 1; d.depthFormat = pickDepthFmt;
            d.stencilFormat = useStencil ? pickDepthFmt : VK_FORMAT_UNDEFINED;
            d.stencilMode = useStencil ? 4u : 0u;
            d.depthTest = true; d.depthWrite = false;
            d.depthCompare = VK_COMPARE_OP_EQUAL; d.reverseZ = true;
            d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
            d.dynamicDepthCull = true;
            d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
            d.dynamicShadingRate = false; d.fsrAttachment = false;
            static_assert(kFrontCount <= GraphicsPipelineDesc::kMaxMrt, "B2 writes F0-F5");
            d.mrtCount = kFrontCount;
            d.mrtFormats[0] = kF0Format; d.mrtFormats[1] = kF1Format; d.mrtFormats[2] = kF2Format;
            d.mrtFormats[3] = kF3Format; d.mrtFormats[4] = kF4Format; d.mrtFormats[5] = kF5Format;
            bsCreate(dev, d, &mStage[pFrontLean], kPipeName[pFrontLean]);
            drop(vs); drop(fs);
        });
        job(pBlend, [&]()
        {
            // D: the sorted pipeline's state exactly (attachments, blend, dynamic raster, depth test -- the rigged
            // list's exact test against the avatar alpha depth too), the split FS and the module's layout.
            // Rigged D uses the lean BS/MBOIT VS (drops cel_skin_meta / v_wx_rest, gates tangent on VSI_HAS_NMAP).
            VkShaderModule vs = rig ? mod(kWorldRiggedVertBsMbSpv, kWorldRiggedVertBsMbSpv_bytes, "RiggedVertBsMb")
                                    : mod(vsCode, vsBytes, vsName);
            VkShaderModule fs = mod(kWorldFragBsBlendSpv, kWorldFragBsBlendSpv_bytes, "FragBsBlend");
            GraphicsPipelineDesc d = base;
            d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
            bsCreate(dev, d, &mStage[pBlend], kPipeName[pBlend]);
            drop(vs); drop(fs);
        });
        if (!rig)
            job(P_BLEND_AV_LEAN, [&]()
            {
                // Lean Stage D twin for g_p2_*_static_av (MBOIT + BlendSplit, worn-rigid attachments, !mRezFxActive):
                // pairs kWorldVertGbufFrontLeanSpv (drops #901 wxAcRestJoint/v_wx_rest/v_rez/v_akdraw) with
                // kWorldFragBsBlendAvLeanSpv (1x1 exact uAvatarSceneDepth check, no dFdx/dFdy/VRS/akCover/gl_SampleMask).
                VkShaderModule vs = mod(kWorldVertGbufFrontLeanSpv, kWorldVertGbufFrontLeanSpv_bytes, "VertGbufFrontLean");
                VkShaderModule fs = mod(kWorldFragBsBlendAvLeanSpv, kWorldFragBsBlendAvLeanSpv_bytes, "FragBsBlendAvLean");
                GraphicsPipelineDesc d = base;
                d.vert = vs; d.frag = fs; d.layout = mLayout; d.fragSpec = b.spec;
                bsCreate(dev, d, &mStage[P_BLEND_AV_LEAN], kPipeName[P_BLEND_AV_LEAN]);
                drop(vs); drop(fs);
            });
        if (b.dslMb && mLayoutMb)
        {
            job(pBlendMb, [&]()
            {
                // D under MBOIT: its shade pass's state (llcleanalphamboitvk.cpp shadeDesc), the split FS, one pass.
                // (the static list: the world-only VS -- avatar faces collapse, drawn sorted after the resolve; the
                //  rigged list: the lean rigged BS/MBOIT VS)
                VkShaderModule vs = rig ? mod(kWorldRiggedVertBsMbSpv, kWorldRiggedVertBsMbSpv_bytes, "RiggedVertBsMb")
                                        : mod(kWorldVertMbWorldSpv, kWorldVertMbWorldSpv_bytes, "VertMbWorld");
                VkShaderModule fs = mod(kWorldFragBsBlendMbSpv, kWorldFragBsBlendMbSpv_bytes, "FragBsBlendMb");
                GraphicsPipelineDesc d = base;
                d.vert = vs; d.frag = fs; d.layout = mLayoutMb; d.fragSpec = b.spec;
                d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
                d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
                d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
                d.dynamicDepthCull = true;
                d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
                d.dynamicShadingRate = false; d.fsrAttachment = false;
                d.mrtCount = 3;
                d.mrtFormats[0] = LLCleanAlphaMBOITVK::kSumFormat; d.mrtFormats[1] = wantMbGlow;
                d.mrtFormats[2] = LLCleanAlphaMBOITVK::kRevealFormat;
                d.oitMrt = true;
                bsCreate(dev, d, &mStage[pBlendMb], kPipeName[pBlendMb]);
                drop(vs); drop(fs);
            });
            job(pBlendMbLean, [&]()
            {
                // Lean MBOIT shade twin (-DCLEAN_NO_REZFX -DCLEAN_NO_WEATHER, + -DCLEAN_MB_4MOM in 4-moment mode)
                // paired with no-RezFX lean static/rigged VS: bound when !mRezFxActive.
                VkShaderModule vs = rig
                    ? mod(kWorldRiggedVertBsMbNoRezFxSpv, kWorldRiggedVertBsMbNoRezFxSpv_bytes, "RiggedVertBsMbNoRezFx")
                    : mod(kWorldVertMbWorldNoRezFxSpv, kWorldVertMbWorldNoRezFxSpv_bytes, "VertMbWorldNoRezFx");
                VkShaderModule fs = (wantMbMode == 2u)
                    ? mod(kWorldFragBsBlendMbLeanSpv, kWorldFragBsBlendMbLeanSpv_bytes, "FragBsBlendMbLean")
                    : mod(kWorldFragBsBlendMb4LeanSpv, kWorldFragBsBlendMb4LeanSpv_bytes, "FragBsBlendMb4Lean");
                GraphicsPipelineDesc d = base;
                d.vert = vs; d.frag = fs; d.layout = mLayoutMb; d.fragSpec = b.spec;
                d.views = 1; d.depthFormat = b.depthFormat; d.depthTest = true; d.depthWrite = false;
                d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL; d.reverseZ = true;
                d.relaxedDepthCompare = VK_COMPARE_OP_NEVER;
                d.dynamicDepthCull = true;
                d.cullMode = VK_CULL_MODE_NONE; d.blend = false; d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
                d.dynamicShadingRate = false; d.fsrAttachment = false;
                d.mrtCount = 3;
                d.mrtFormats[0] = LLCleanAlphaMBOITVK::kSumFormat; d.mrtFormats[1] = wantMbGlow;
                d.mrtFormats[2] = LLCleanAlphaMBOITVK::kRevealFormat;
                d.oitMrt = true;
                bsCreate(dev, d, &mStage[pBlendMbLean], kPipeName[pBlendMbLean]);
                drop(vs); drop(fs);
            });
        }
    };
    listPipes(false);
    if (rigOk) listPipes(true);
    job(P_SLICE, [&]()
    {
        // The slice view: inside pass 2 (its attachments; colour blended over, glow / reactive masked).
        VkShaderModule vs = mod(kWorldMbFullscreenVertSpv, kWorldMbFullscreenVertSpv_bytes, "MbFullscreenVert");
        VkShaderModule fs = mod(kWorldBsDebugSpv, kWorldBsDebugSpv_bytes, "BsDebug");
        GraphicsPipelineDesc d = fullscreen(vs, fs, mLayout);
        d.fragSpec = nullptr;
        d.colorFormat = b.hdrFormat; d.glowFormat = b.glowFormat; d.glowWrite = false;
        d.reactFormat = b.reactFormat; d.reactWriteMask = 0;
        d.depthFormat = b.depthFormat; d.blend = true;
        d.fsrAttachment = b.alphaDesc.fsrAttachment;
        bsCreate(dev, d, &mStage[P_SLICE], kPipeName[P_SLICE]);
        drop(vs); drop(fs);
    });
    mWantRt = b.rt;
    mWantMb = wantMb;
    mBuiltKey = b.specKey;
    mBuiltFormats[0] = b.hdrFormat; mBuiltFormats[1] = b.glowFormat;
    mBuiltFormats[2] = b.reactFormat; mBuiltFormats[3] = b.depthFormat;
    mBuiltMbGlowFormat = wantMbGlow;
    mBuiltMbMode = wantMbMode;
    mDepthFormat = b.depthFormat;
    mPickDepthFormat = pickDepthFmt;
    mUseStencilClass = useStencil;
    LL_INFOS("VKBlendSplit") << "split transparency pipelines" << (rt ? " (+ ray-query twins)" : "") << (wantMb ? " (+ MBOIT shade)" : "")
                             << ": background jobs; the " << (mReady ? "previous set" : "sorted path") << " until all land" << LL_ENDL;
    return mReady;
}

bool LLCleanBlendSplitVK::ensureTargets(VkDeviceContext* ctx, uint32_t w, uint32_t h, uint32_t d, uint32_t rw, uint32_t rh,
                                        bool wantFront)
{
    if (!ctx || !mDset[0] || !mParams.buffer || mDepthFormat == VK_FORMAT_UNDEFINED || rw < 2u || rh < 2u) return false;
    const bool needVol   = !(mVw == w && mVh == h && mVd == d && mVol[0][0].image);
    const bool hasFront  = mFront[0].image != VK_NULL_HANDLE;
    const bool frontStale = wantFront && (mActiveSlot == 0u) && hasFront
                         && ((mColorAlias && mColorAlias->epoch() != mFrontAliasEpoch)
                             || (mDepthAlias && mDepthAlias->epoch() != mDepthAliasEpoch));
    const bool dropFront = !wantFront && hasFront;
    const bool allocFront = wantFront && (!(mW == rw && mH == rh && hasFront) || frontStale);
    const bool needStubs = !wantFront && (!mFrontStubF.image || !mFrontStubU.image || !mFrontStubLit.image);
    if (!needVol && !allocFront && !dropFront && !needStubs) return true;
    const double now = bsClock();
    if (now < mRetryAt) return false;
    mCtx = ctx;
    vkDeviceWaitIdle(ctx->device());   // the sets / images may be in use by frames in flight
    if (needVol)
    {
        for (auto& row : mVol) for (GpuImage& t : row) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
        for (GpuImage& t : mPost) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
        if (mColFar.image) { mCtx->destroyImage(mColFar); mColFar = GpuImage{}; }
        if (mVolWork.buffer) { mCtx->destroyBuffer(mVolWork); mVolWork = GpuBuffer{}; }
        mVolOccWords = 0;
        mOccInitMask = 0x3u;
        mVolOccWritten = false;
        std::memset(mVolOccBound, 0, sizeof(mVolOccBound));
        std::memset(mVolOccSerial, 0, sizeof(mVolOccSerial));
        mVw = mVh = mVd = 0;
    }
    if (dropFront || allocFront)
    {
        if (mPickIdView) { vkDestroyImageView(mCtx->device(), mPickIdView, nullptr); mPickIdView = VK_NULL_HANDLE; }
        mPickScanBoundView = VK_NULL_HANDLE;
        mPickScanBoundWinBits = VK_NULL_HANDLE;
        for (GpuImage& t : mFront) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
        if (mFrontDepth.image) { mCtx->destroyImage(mFrontDepth); mFrontDepth = GpuImage{}; }
        if (mLit.image) { mCtx->destroyImage(mLit); mLit = GpuImage{}; }
        if (mGlowDummy.image) { mCtx->destroyImage(mGlowDummy); mGlowDummy = GpuImage{}; }
        if (mLightCmd.buffer) { mCtx->destroyBuffer(mLightCmd); mLightCmd = GpuBuffer{}; }
        if (dropFront && mActiveSlot == 0u)
        {
            if (mColorAlias) { mColorAlias->forget(mFrontSlot0, kFrontCount); mColorAlias->forget(mLitSlot, 1u); }
            if (mDepthAlias) mDepthAlias->forget(mDepthSlot, 1u);
            mFrontAliasEpoch = mDepthAliasEpoch = 0u;
        }
        mFrontAliased = mDepthAliased = false;
        mScanMaxTiles16 = 0;
        mXluWritten = false;
        mW = mH = 0;
    }
    bool ok = true;
    {
        VkMemScope memcat(VKMEM_TARGET);
        VkDeviceContext::SoftAllocScope soft(ctx);   // out of memory: the sorted path, not a crash
        if (needVol)
        {
            const VkImageUsageFlags u3 = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            for (uint32_t p = 0; p < 2u && ok; ++p)
                for (uint32_t i = 0; i < 4u && ok; ++i)
                {
                    mVol[p][i] = ctx->createImage3D(w, h, d, kVolFormat, u3);
                    ok = mVol[p][i].image != VK_NULL_HANDLE;
                    if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mVol[p][i].image, "blendSplitVolume");
                }
            for (uint32_t i = 0; i < 2u && ok; ++i)
            {
                mPost[i] = ctx->createImage3D(w, h, d, kVolFormat, u3);
                ok = mPost[i].image != VK_NULL_HANDLE;
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mPost[i].image, "blendSplitTail");
            }
            if (ok)
            {
                mColFar = ctx->createImage2D(w, h, VK_FORMAT_R32_SFLOAT,
                                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                             VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mColFar.image != VK_NULL_HANDLE;
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mColFar.image, "blendSplitColFar");
            }
            if (ok)
            {
                const uint32_t zWords = (d + 31u) / 32u;
                const uint32_t occWords = w * h * zWords;
                const VkDeviceSize workBytes = (VkDeviceSize)(16ull + 3ull * (uint64_t)occWords + (uint64_t)w * h * d) * sizeof(uint32_t);
                mVolWork = ctx->createBuffer(workBytes,
                                             VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT
                                                 | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                             VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                ok = mVolWork.buffer != VK_NULL_HANDLE;
                if (ok)
                {
                    mVolOccWords = occWords;
                    mOccInitMask = 0x3u;
                    ctx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)mVolWork.buffer, "blendSplitVolWork");
                }
            }
        }
        if (needStubs && ok)
        {
            if (!mFrontStubF.image)
            {
                mFrontStubF = ctx->createImage2D(1u, 1u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                if (mFrontStubF.image) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFrontStubF.image, "blendSplitFrontStubF");
            }
            if (!mFrontStubU.image)
            {
                mFrontStubU = ctx->createImage2D(1u, 1u, kF4Format, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                if (mFrontStubU.image) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFrontStubU.image, "blendSplitFrontStubU");
            }
            if (!mFrontStubLit.image)
            {
                mFrontStubLit = ctx->createImage2D(1u, 1u, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                if (mFrontStubLit.image) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFrontStubLit.image, "blendSplitFrontStubLit");
            }
            ok = mFrontStubF.image && mFrontStubU.image && mFrontStubLit.image;
            if (ok)
            {
                ctx->submitImmediate([&](VkCommandBuffer c)
                {
                    VkImageMemoryBarrier2 sb[3]{};
                    const VkImage ims[3] = {mFrontStubF.image, mFrontStubU.image, mFrontStubLit.image};
                    const VkImageLayout lay[3] = {VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                                  VK_IMAGE_LAYOUT_GENERAL};
                    for (uint32_t i = 0; i < 3u; ++i)
                    {
                        sb[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                        sb[i].srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
                        sb[i].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                        sb[i].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
                        sb[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                        sb[i].newLayout = lay[i];
                        sb[i].image = ims[i];
                        sb[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    }
                    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
                    dep.imageMemoryBarrierCount = 3u;
                    dep.pImageMemoryBarriers = sb;
                    vkCmdPipelineBarrier2(c, &dep);
                });
            }
        }
        if (allocFront)
        {
            const VkFormat ff[kFrontCount] = {kF0Format, kF1Format, kF2Format, kF3Format, kF4Format, kF5Format};
            const VkImageUsageFlags u2 = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            const VkImageUsageFlags us = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
            // C's output (the deferred kernel stores it: storage + a 2D_ARRAY view, its image2DArray) and its glow
            // placeholder (b6: bound, never stored to under XLU)
            auto arrayView = [&](GpuImage& im) -> bool
            {
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vi.image = im.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; vi.format = im.format;
                vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                return vkCreateImageView(ctx->device(), &vi, nullptr, &im.arrayView) == VK_SUCCESS;
            };
            // V14: alias main-view (slot 0) transient front targets (mFront[0..5] + mLit) in the color alias arena.
            if (ok && mActiveSlot == 0u && mColorAlias && mColorAlias->enabled())
            {
                VkAliasArena::Desc ad[kFrontCount + 1u];
                GpuImage gi[kFrontCount + 1u];
                for (uint32_t i = 0; i < kFrontCount; ++i)
                {
                    ad[i].slot = mFrontSlot0 + i;
                    ad[i].w = rw; ad[i].h = rh;
                    ad[i].format = ff[i]; ad[i].usage = u2;
                    ad[i].aspect = VK_IMAGE_ASPECT_COLOR_BIT;
                    if (i == 5u) ad[i].mutableAltFormat = kPickIdFormat;   // R32_SFLOAT <-> R32_UINT winner-ID view
                }
                ad[kFrontCount].slot = mLitSlot;
                ad[kFrontCount].w = rw; ad[kFrontCount].h = rh;
                ad[kFrontCount].format = kLitFormat; ad[kFrontCount].usage = us;
                ad[kFrontCount].aspect = VK_IMAGE_ASPECT_COLOR_BIT;
                mFrontAliased = mColorAlias->create(*ctx, ad, kFrontCount + 1u, gi);
                if (mFrontAliased)
                {
                    for (uint32_t i = 0; i < kFrontCount; ++i) mFront[i] = gi[i];
                    mLit = gi[kFrontCount];
                }
            }
            for (uint32_t i = 0; i < kFrontCount && ok; ++i)
            {
                if (!mFrontAliased)
                    mFront[i] = ctx->createImage2D(rw, rh, ff[i], u2, VK_IMAGE_ASPECT_COLOR_BIT, 1,
                                                   i == 5u ? kPickIdFormat : VK_FORMAT_UNDEFINED);
                ok = mFront[i].image != VK_NULL_HANDLE;
                // (F0-F3, F5: + a 2D_ARRAY view -- stage C's set 2 b0-b4, clean_deferred_light.comp's texture2DArray
                //  uG0-uG3 / uDepthG; VUID-vkCmdDispatchIndirect-viewType-07752)
                if (ok && i != 4u) ok = ctx->addArrayView(mFront[i], VK_IMAGE_ASPECT_COLOR_BIT);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFront[i].image, "blendSplitFront");
            }
            if (ok && mFront[5].image)
            {
                VkImageViewCreateInfo pvi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                pvi.image = mFront[5].image;
                pvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
                pvi.format = kPickIdFormat;
                pvi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                ok = (vkCreateImageView(ctx->device(), &pvi, nullptr, &mPickIdView) == VK_SUCCESS);
            }
            if (ok)
            {
                if (!mFrontAliased)
                    mLit = ctx->createImage2D(rw, rh, kLitFormat, us, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mLit.image != VK_NULL_HANDLE && arrayView(mLit);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mLit.image, "blendSplitLit");
            }
            if (ok && mGlowFormat != VK_FORMAT_UNDEFINED)
            {
                mGlowDummy = ctx->createImage2D(1, 1, mGlowFormat, VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
                ok = mGlowDummy.image != VK_NULL_HANDLE && arrayView(mGlowDummy);
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mGlowDummy.image, "blendSplitGlowPlaceholder");
            }
            if (ok)
            {
                // (the pick's priority KEY -- B1 / B2's attachment only; every reader takes F5, the true depth)
                // V14: alias main-view (slot 0) pick depth in the depth/stencil alias arena (disjoint from MBOIT cutoff depth & SMAA stencil).
                const VkFormat pickFmt = mPickDepthFormat != VK_FORMAT_UNDEFINED ? mPickDepthFormat : mDepthFormat;
                const VkImageAspectFlags pickAspect = mUseStencilClass
                    ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
                    : VK_IMAGE_ASPECT_DEPTH_BIT;
                if (mActiveSlot == 0u && mDepthAlias && mDepthAlias->enabled())
                {
                    VkAliasArena::Desc dd{};
                    dd.slot = mDepthSlot; dd.w = rw; dd.h = rh;
                    dd.format = pickFmt;
                    dd.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
                    dd.aspect = pickAspect;
                    mDepthAliased = mDepthAlias->create(*ctx, &dd, 1u, &mFrontDepth);
                }
                if (!mDepthAliased)
                    mFrontDepth = ctx->createImage2D(rw, rh, pickFmt, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                                     pickAspect);
                ok = mFrontDepth.image != VK_NULL_HANDLE;
                if (ok) ctx->setObjectName(VK_OBJECT_TYPE_IMAGE, (uint64_t)mFrontDepth.image, "blendSplitFrontDepth");
            }
            if (mActiveSlot == 0u)
            {
                mFrontAliasEpoch = mColorAlias ? mColorAlias->epoch() : 0u;
                mDepthAliasEpoch = mDepthAlias ? mDepthAlias->epoch() : 0u;
            }
            if (ok)
            {
                const uint32_t tx16 = (rw + 15u) / 16u, ty16 = (rh + 15u) / 16u;
                const uint32_t maxT16 = tx16 * ty16;
                const uint32_t occWords = (maxT16 + 31u) / 32u;
                const VkDeviceSize cmdBytes = (VkDeviceSize)(12u + maxT16 + occWords) * sizeof(uint32_t);
                mLightCmd = ctx->createBuffer(cmdBytes,
                                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT
                                                  | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                              VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                ok = mLightCmd.buffer != VK_NULL_HANDLE;
                if (ok)
                {
                    mScanMaxTiles16 = maxT16;
                    ctx->setObjectName(VK_OBJECT_TYPE_BUFFER, (uint64_t)mLightCmd.buffer, "blendSplitLightTiles");
                }
            }
        }
    }
    if (!ok)
    {
        freeTargets();
        mRetryAt = now + 5.0;
        LL_WARNS("VKBlendSplit") << "split transparency: target allocation failed (volume " << w << "x" << h << "x" << d
                                 << ", render " << rw << "x" << rh << "); the sorted path, retry in 5 s" << LL_ENDL;
        return false;
    }
    if (needVol)
    {
        mVw = w; mVh = h; mVd = d;
        // The volume pass's 2D layout: as many slices per row as the 16384-pixel viewport limit allows.
        mTilesX = std::max<uint32_t>(1u, std::min<uint32_t>(d, 16384u / std::max(w, 1u)));
        mTilesY = (d + mTilesX - 1u) / mTilesX;
        mFresh = true;
        mParity = 0;
    }
    if (allocFront)
    {
        mW = rw; mH = rh;
        mFrontFresh = true;
    }
    writeSets();
    LL_INFOS("VKBlendSplit") << "split transparency targets: volume " << w << "x" << h << "x" << d << " ("
                             << (volumeBytes() >> 20) << " MB" << (needVol ? "" : ", kept") << "), front surface "
                             << (wantFront ? (std::to_string(rw) + "x" + std::to_string(rh) + " ("
                                              + std::to_string(frontBytes() >> 20) + " MB"
                                              + (allocFront ? "" : ", kept") + "); "
                                              + (mFrontAliased || mDepthAliased ? "aliased" : "dedicated"))
                                           : std::string("off (0 MB, stubs)"))
                             << ", freed when the mode is off" << LL_ENDL;
    return true;
}

uint64_t LLCleanBlendSplitVK::volumeBytes() const
{
    return mVol[0][0].image ? (uint64_t)mVw * mVh * mVd * 8u * 10u + (uint64_t)mVolWork.size : 0u;
}

uint64_t LLCleanBlendSplitVK::frontBytes() const
{
    return mFront[0].image ? (uint64_t)mW * mH * (4u + 8u + 4u + 4u + 8u + 4u + 4u + 8u) : 0u;
}

void LLCleanBlendSplitVK::writeSets()
{
    if (!mCtx || !mDset[0]) return;
    for (uint32_t p = 0; p < 2u; ++p)
    {
        VkDescriptorImageInfo ii[kBindCount]{};
        VkWriteDescriptorSet wr[kBindCount]{};
        uint32_t n = 0;
        auto img = [&](uint32_t binding, VkDescriptorType type, VkImageView view, VkImageLayout layout, VkSampler smp)
        {
            ii[binding] = {smp, view, layout};
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset[p]; wr[n].dstBinding = binding;
            wr[n].descriptorCount = 1; wr[n].descriptorType = type; wr[n].pImageInfo = &ii[binding];
            ++n;
        };
        if (mVol[0][0].image)
        {
            for (uint32_t i = 0; i < 4u; ++i)
            {
                img(kBindVolRead + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mVol[p][i].view, VK_IMAGE_LAYOUT_GENERAL, mSampler);
                img(kBindVolWrite + i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, mVol[p][i].view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
                img(kBindHist + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mVol[p ^ 1u][i].view, VK_IMAGE_LAYOUT_GENERAL, mSampler);
            }
            for (uint32_t i = 0; i < 2u; ++i)
            {
                img(kBindVolRead + 4u + i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, mPost[i].view, VK_IMAGE_LAYOUT_GENERAL, mSampler);
                img(kBindVolWrite + 4u + i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, mPost[i].view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
            }
            if (mFront[0].image)
            {
                for (uint32_t i = 0; i < 5u; ++i)
                    img(kBindFront + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFront[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindDepth, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFront[5].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindLit, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mLit.view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
            }
            else if (mFrontStubF.view && mFrontStubU.view && mFrontStubLit.view)
            {
                for (uint32_t i = 0; i < 4u; ++i)
                    img(kBindFront + i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFrontStubF.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindFront + 4u, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFrontStubU.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindDepth, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFrontStubF.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_NULL_HANDLE);
                img(kBindLit, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mFrontStubLit.view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
            }
            if (mColFar.view)
                img(kBindColFar, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, mColFar.view, VK_IMAGE_LAYOUT_GENERAL, VK_NULL_HANDLE);
        }
        VkDescriptorBufferInfo bi{mParams.buffer, 0, sizeof(Params)};
        const VkBuffer occBuf = mLightCmd.buffer ? mLightCmd.buffer : mVolWork.buffer;
        VkDescriptorBufferInfo oi{occBuf, 0, VK_WHOLE_SIZE};
        VkDescriptorBufferInfo wi{mVolWork.buffer, 0, VK_WHOLE_SIZE};
        if (mParams.buffer)
        {
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset[p]; wr[n].dstBinding = kBindParams;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; wr[n].pBufferInfo = &bi;
            ++n;
        }
        if (occBuf)
        {
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset[p]; wr[n].dstBinding = kBindTileOcc;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &oi;
            ++n;
        }
        if (mVolWork.buffer)
        {
            wr[n].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[n].dstSet = mDset[p]; wr[n].dstBinding = kBindVolWork;
            wr[n].descriptorCount = 1; wr[n].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[n].pBufferInfo = &wi;
            ++n;
        }
        if (n) vkUpdateDescriptorSets(mCtx->device(), n, wr, 0, nullptr);
    }
    // STAGE C's set (the deferred set's twin): b0-b3 the front surface (G0-G3's encoding), b4 its depth, b5 the lit
    // colour, b6 the glow placeholder, b8 the compacted active-tile buffer (XLU never uses the opaque light grid).
    mXluWritten = false;
    if (mXluSet && mFront[0].image && mLit.arrayView && mGlowDummy.arrayView)
    {
        VkDescriptorImageInfo ii[7]{};
        VkDescriptorBufferInfo xbi{mLightCmd.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wr[8]{};
        uint32_t nw = 7u;
        for (uint32_t i = 0; i < 7u; ++i)
        {
            const bool storage = i >= 5u;
            // (every binding the 2D_ARRAY view: the deferred kernel's texture2DArray / image2DArray)
            ii[i].imageView = i < 4u ? mFront[i].arrayView : i == 4u ? mFront[5].arrayView   // (b4: F5, the true depth)
                            : i == 5u ? mLit.arrayView : mGlowDummy.arrayView;
            ii[i].imageLayout = storage ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[i].dstSet = mXluSet; wr[i].dstBinding = i;
            wr[i].descriptorCount = 1;
            wr[i].descriptorType = storage ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            wr[i].pImageInfo = &ii[i];
        }
        if (mLightCmd.buffer)
        {
            wr[nw].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; wr[nw].dstSet = mXluSet; wr[nw].dstBinding = 8u;
            wr[nw].descriptorCount = 1; wr[nw].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[nw].pBufferInfo = &xbi;
            ++nw;
        }
        vkUpdateDescriptorSets(mCtx->device(), nw, wr, 0, nullptr);
        mXluWritten = true;
    }
    if (mScanSet && mFront[5].view && mLightCmd.buffer)
    {
        VkDescriptorImageInfo si{VK_NULL_HANDLE, mFront[5].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};   // (F5: 0 = no front layer)
        VkDescriptorBufferInfo sb{mLightCmd.buffer, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet sw[2]{};
        sw[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; sw[0].dstSet = mScanSet; sw[0].dstBinding = 0;
        sw[0].descriptorCount = 1; sw[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; sw[0].pImageInfo = &si;
        sw[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; sw[1].dstSet = mScanSet; sw[1].dstBinding = 1;
        sw[1].descriptorCount = 1; sw[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; sw[1].pBufferInfo = &sb;
        vkUpdateDescriptorSets(mCtx->device(), 2, sw, 0, nullptr);
    }
}

void LLCleanBlendSplitVK::syncDeferSet(VkDescriptorSet src, uint64_t gen, bool clock)
{
    if (!mXluSet || !src || !mCtx || gen == mXluGen) return;
    // The renderer rewrote its deferred set (a new froxel / grid / reservoir buffer, the view ring): copy b7-b12
    // again (b11 retired, #1713: the deferred set layout leaves it out). Rare (resize, a feature's first buffer); the set may be in flight -- one device wait.
    if (mXluGen != ~0ull) vkDeviceWaitIdle(mCtx->device());
    VkCopyDescriptorSet cp[6]{};
    uint32_t n = 0;
    for (uint32_t bnd = 7; bnd <= 12; ++bnd)
    {
        if (bnd == 7 && !clock) continue;   // (b7 exists only with the shader clock on)
        if (bnd == 8u) continue;            // (b8 on mXluSet holds mLightCmd: compacted active tiles; XLU never reads opaque light grid)
        if (bnd == 11u) continue;           // (#1713: retired -- LLCleanRendererVK::kDeferBindingRetired)
        cp[n].sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
        cp[n].srcSet = src; cp[n].srcBinding = bnd;
        cp[n].dstSet = mXluSet; cp[n].dstBinding = bnd;
        cp[n].descriptorCount = 1;
        ++n;
    }
    vkUpdateDescriptorSets(mCtx->device(), 0, nullptr, n, cp);
    mXluGen = gen;
}

void LLCleanBlendSplitVK::syncVolumeOcc(const VolumeInputs& in)
{
    if (in.forceFallback2D || !mCtx || !mVolOccSet || !mParams.buffer || !mVolWork.buffer
        || !in.instances || !in.slots || !in.lodGroups || !in.counters || !in.cmdA || !in.cmdAP)
        return;
    const bool rigCacheOk  = in.rigCache != VK_NULL_HANDLE;
    const bool avJointsOk  = in.avJoints != VK_NULL_HANDLE;
    const bool materialsOk = in.materials != VK_NULL_HANDLE;
    const VkBuffer bound[13] = {
        mParams.buffer, mVolWork.buffer,
        in.instances, in.slots, in.lodGroups, in.counters,
        in.cmdA, in.cmdAP,
        in.cmdRA ? in.cmdRA : in.counters,
        in.cmdRAP ? in.cmdRAP : in.counters,
        rigCacheOk ? in.rigCache : in.counters,
        avJointsOk ? in.avJoints : in.counters,
        materialsOk ? in.materials : in.counters
    };
    const uint64_t serial[13] = {
        mParams.serial, mVolWork.serial,
        in.instancesSerial, in.slotsSerial, in.lodGroupsSerial, in.countersSerial,
        in.cmdASerial, in.cmdAPSerial,
        in.cmdRA ? in.cmdRASerial : in.countersSerial,
        in.cmdRAP ? in.cmdRAPSerial : in.countersSerial,
        rigCacheOk ? in.rigCacheSerial : in.countersSerial,
        avJointsOk ? in.avJointsSerial : in.countersSerial,
        materialsOk ? in.materialsSerial : in.countersSerial
    };
    if (mVolOccWritten && mVolOccRigCacheValid == rigCacheOk && mVolOccAvJointsValid == avJointsOk
        && mVolOccMaterialsValid == materialsOk
        && std::memcmp(bound, mVolOccBound, sizeof(bound)) == 0
        && std::memcmp(serial, mVolOccSerial, sizeof(serial)) == 0)
        return;
    // Rare (first use or buffer growth): wait before rewriting descriptors that an in-flight frame may reference.
    if (mVolOccWritten) vkDeviceWaitIdle(mCtx->device());
    VkDescriptorBufferInfo bi[13]{};
    VkWriteDescriptorSet wr[13]{};
    for (uint32_t i = 0; i < 13u; ++i)
    {
        bi[i] = {bound[i], 0, (i == 0u) ? sizeof(Params) : VK_WHOLE_SIZE};
        wr[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        wr[i].dstSet = mVolOccSet;
        wr[i].dstBinding = i;
        wr[i].descriptorCount = 1;
        wr[i].descriptorType = (i == 0u) ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        wr[i].pBufferInfo = &bi[i];
    }
    vkUpdateDescriptorSets(mCtx->device(), 13u, wr, 0, nullptr);
    std::memcpy(mVolOccBound, bound, sizeof(bound));
    std::memcpy(mVolOccSerial, serial, sizeof(serial));
    mVolOccRigCacheValid = rigCacheOk;
    mVolOccAvJointsValid = avJointsOk;
    mVolOccMaterialsValid = materialsOk;
    mVolOccWritten = true;
}

void LLCleanBlendSplitVK::beginFrame(VkCommandBuffer cmd, const Params& p)
{
    if (!mParams.buffer) return;
    mParity ^= 1u;
    // last frame's uniform reads (fragment + compute) -> this update -> this frame's reads
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, 0,
                 VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdUpdateBuffer(cmd, mParams.buffer, 0, sizeof(Params), &p);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_UNIFORM_READ_BIT);
    if (mFresh || mFrontFresh)
    {
        // New targets: their one layout transition (GENERAL for life; the front depth goes per frame).
        VkImageMemoryBarrier2 b[20]{};   // (8 volume + 2 tail + 1 colFar + 6 front + the lit colour + the glow placeholder = 19)
        uint32_t n = 0;
        auto toGeneral = [&](const GpuImage& im)
        {
            b[n].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            b[n].srcStageMask = VK_PIPELINE_STAGE_2_NONE;
            b[n].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                              | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            b[n].dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
                               | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            b[n].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b[n].newLayout = VK_IMAGE_LAYOUT_GENERAL;
            b[n].image = im.image;
            b[n].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            ++n;
        };
        if (mFresh)
        {
            for (uint32_t q = 0; q < 2u; ++q) for (uint32_t i = 0; i < 4u; ++i) toGeneral(mVol[q][i]);
            for (uint32_t i = 0; i < 2u; ++i) toGeneral(mPost[i]);
            if (mColFar.image) toGeneral(mColFar);
            mFresh = false;
        }
        if (mFrontFresh)
        {
            if (!mFrontAliased && mFront[0].image)
            {
                for (uint32_t i = 0; i < kFrontCount; ++i)
                {
                    b[n].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                    b[n].srcStageMask = VK_PIPELINE_STAGE_2_NONE;
                    b[n].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                    b[n].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
                    b[n].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
                    b[n].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    b[n].image = mFront[i].image;
                    b[n].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    ++n;
                }
                if (mLit.image) toGeneral(mLit);
            }
            if (mGlowDummy.image) toGeneral(mGlowDummy);
            mFrontFresh = false;
        }
        if (n)
        {
            VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = n; d.pImageMemoryBarriers = b;
            vkCmdPipelineBarrier2(cmd, &d);
        }
    }
}

void LLCleanBlendSplitVK::bindSet(VkCommandBuffer cmd) const
{
    if (mDset[mParity]) vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
}

void LLCleanBlendSplitVK::bindSetMb(VkCommandBuffer cmd) const
{
    if (mDset[mParity] && mLayoutMb)
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayoutMb, 3, 1, &mDset[mParity], 0, nullptr);
}

void LLCleanBlendSplitVK::recordVolume(VkCommandBuffer cmd, const VolumeInputs& in, VkDescriptorSet rtSet)
{
    if (!mReady || !mVol[0][0].image || !mColFar.image || !mVolWork.buffer
        || !mLive[P_COL_FAR] || !mLive[P_VOL_COMPACT] || !mLive[P_VOLUME]
        || !in.drawSet0 || !in.drawSet1)
        return;
    const bool rt = rtSet && mLive[P_VOLUME_RT] && mVolCompLayoutRt;
    const bool runOcc = !in.forceFallback2D && mLive[P_VOL_OCC] && mVolOccLayout
                     && mVolOccSet && mVolOccWritten && in.bucketCap > 0u;
    const uint32_t occWords = mVolOccWords;
    const uint32_t p = mParity & 1u;

    // 1. Previous readers of this parity's lighting / tail / mColFar / mVolWork + Pass-1 alpha list writers
    //    -> this frame's fills / writes / occupancy reads.
    bsMemBarrier(cmd,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                     | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT
                     | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT
                     | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT
                     | VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

    // 2. Pass V0: clear header (64 B) + current-frame 3D occupancy bitmask (occCur) to 0.
    //    On a parity's first frame after allocation, seed occWritten[p] = ~0 so Pass V2 zeroes all
    //    initially-UNDEFINED inactive cells of mVol[p] once.
    const VkDeviceSize clearBytes = (VkDeviceSize)(16u + (runOcc ? occWords : 0u)) * sizeof(uint32_t);
    vkCmdFillBuffer(cmd, mVolWork.buffer, 0, clearBytes, 0u);
    if ((mOccInitMask & (1u << p)) != 0u && occWords > 0u)
    {
        const VkDeviceSize prevOff = (VkDeviceSize)(16u + (1u + p) * occWords) * sizeof(uint32_t);
        vkCmdFillBuffer(cmd, mVolWork.buffer, prevOff, (VkDeviceSize)occWords * sizeof(uint32_t), 0xFFFFFFFFu);
        mOccInitMask &= ~(1u << p);
    }

    // 3. Stage A0: precompute each (x, y) column's 3x3 farthest opaque view depth ONCE (W x H).
    {
        VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        ca.imageView = mColFar.view; ca.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        ca.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo cri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        cri.renderArea = {{0, 0}, {mVw, mVh}}; cri.layerCount = 1;
        cri.colorAttachmentCount = 1; cri.pColorAttachments = &ca;
        vkCmdBeginRendering(cmd, &cri);
        const VkViewport cvp{0.f, 0.f, (float)mVw, (float)mVh, 0.f, 1.f};
        const VkRect2D csc{{0, 0}, {mVw, mVh}};
        vkCmdSetViewport(cmd, 0, 1, &cvp);
        vkCmdSetScissor(cmd, 0, 1, &csc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_COL_FAR]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
    }

    // 4. Pass V1: project visible static & rigged alpha AABBs onto the 3D froxel occupancy bitmask (+-1 cell dilation).
    if (runOcc)
    {
        bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        struct OccPush
        {
            uint32_t cap;
            uint32_t flags;
            float    time;
            uint32_t pad;
            float    palEye[4];
        } op{};
        static_assert(sizeof(OccPush) == 32, "clean_bs_vol_occ.comp Push");
        op.cap = in.bucketCap;
        op.flags = (in.hasRigged ? 1u : 0u)
                 | (mVolOccRigCacheValid ? 2u : 0u)
                 | (mVolOccAvJointsValid ? 4u : 0u)
                 | (mVolOccMaterialsValid ? 8u : 0u)
                 | (in.blendGbuf ? 16u : 0u)
                 | (in.hlAlpha ? 32u : 0u);
        op.time = in.timeSec;
        op.palEye[0] = in.palEye[0]; op.palEye[1] = in.palEye[1]; op.palEye[2] = in.palEye[2]; op.palEye[3] = 0.f;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_VOL_OCC]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVolOccLayout, 0, 1, &mVolOccSet, 0, nullptr);
        vkCmdPushConstants(cmd, mVolOccLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(op), &op);
        vkCmdDispatch(cmd, 32u, in.hasRigged ? 4u : 2u, 1u);
    }

    // 5. Barrier: mColFar write + Pass V0/V1 mVolWork writes -> Pass V2 reads/writes.
    bsMemBarrier(cmd,
                 VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT
                     | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT
                     | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT
                     | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

    // 6. Pass V2: intersect 3D occupancy with mColFar, zero newly-empty cells of mVol[p], emit 2x2x4 brick activeCells[] + indirect.
    {
        const uint32_t cp[2] = {p, runOcc ? 0u : 1u};
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_VOL_COMPACT]);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mVolCompactLayout, 0, 1, &mDset[mParity], 0, nullptr);
        vkCmdPushConstants(cmd, mVolCompactLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(cp), cp);
        vkCmdDispatch(cmd, (mVw + 7u) / 8u, (mVh + 7u) / 8u, 1u);
    }

    // 7. Barrier: Pass V2 writes -> Pass V3 indirect dispatch + activeCells[] reads + disjoint mVol[p] stores.
    bsMemBarrier(cmd,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT
                     | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);

    // 8. Pass V3: indirect compute lighting over ONLY the compacted active froxels.
    {
        const VkPipelineLayout lay = rt ? mVolCompLayoutRt : mVolCompLayout;
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rt ? mLive[P_VOLUME_RT] : mLive[P_VOLUME]);
        if (rt)
        {
            const VkDescriptorSet s[4] = {in.drawSet0, in.drawSet1, mDset[mParity], rtSet};
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, lay, 0, 4, s, 0, nullptr);
        }
        else
        {
            const VkDescriptorSet s[3] = {in.drawSet0, in.drawSet1, mDset[mParity]};
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, lay, 0, 3, s, 0, nullptr);
        }
        const uint32_t dp[4] = {in.viewIdx, 0u, 0u, 0u};   // matches VKDrawViewPush (clean_draw_view.glsl)
        vkCmdPushConstants(cmd, lay, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(dp), dp);
        vkCmdDispatchIndirect(cmd, mVolWork.buffer, 0);
    }

    // 9. Barrier: Pass V2 stale clears + Pass V3 stores -> Stage D sampled reads + next frame's compute history reads.
    bsMemBarrier(cmd,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void LLCleanBlendSplitVK::prepPick(VkCommandBuffer cmd)
{
    // Previous frame's B1/B2 depth/stencil use -> this round's seed/clear + writes; its contents are dropped
    // (UNDEFINED: cleared or fully overwritten by recordPickDepthSeed). Also transition mFront[5] (which hosts
    // the R32_UINT winner-ID view mPickIdView during g_bs_pick, dead until beginFront) -> COLOR_ATTACHMENT_OPTIMAL.
    const VkImageAspectFlags aspect = mUseStencilClass
        ? (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT)
        : VK_IMAGE_ASPECT_DEPTH_BIT;
    VkImageMemoryBarrier2 b[2]{};
    uint32_t n = 0;
    b[n].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    b[n].srcStageMask = mDepthAliased ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : kDepthStages;
    b[n].srcAccessMask = mDepthAliased
        ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT)
        : (VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT);
    b[n].dstStageMask = kDepthStages;
    b[n].dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    b[n].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    b[n].newLayout = mUseStencilClass ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                      : VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    b[n].image = mFrontDepth.image;
    b[n].subresourceRange = {aspect, 0, 1, 0, 1};
    ++n;
    if (mFront[5].image)
    {
        b[n].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        b[n].srcStageMask = mFrontAliased ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
                                          : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        b[n].srcAccessMask = mFrontAliased ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT) : 0u;
        b[n].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        b[n].dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        b[n].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b[n].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        b[n].image = mFront[5].image;
        b[n].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        ++n;
    }
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; d.imageMemoryBarrierCount = n; d.pImageMemoryBarriers = b;
    vkCmdPipelineBarrier2(cmd, &d);
}

void LLCleanBlendSplitVK::recordPickDepthSeed(VkCommandBuffer cmd)
{
    if (!canSeedPickDepth() || !mFrontDepth.view || !mW || !mH) return;
    // Fullscreen pass: writes #731-pushed-back opaque depth to every pixel (DONT_CARE + ALWAYS write) and clears
    // stencil to 0x00, priming hardware Early-Z / ZCULL before g_bs_pick runs.
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mFrontDepth.view;
    da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo sa{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    sa.imageView = mFrontDepth.view;
    sa.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    sa.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    sa.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    sa.clearValue.depthStencil = {0.f, 0u};
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.pDepthAttachment = &da;
    ri.pStencilAttachment = &sa;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_DEPTH_SEED]);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);
    bsMemBarrier(cmd, kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 kDepthStages, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
}

void LLCleanBlendSplitVK::beginPick(VkCommandBuffer cmd, bool seeded)
{
    VkRenderingAttachmentInfo ca{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    ca.imageView = mPickIdView;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ca.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    ca.clearValue.color.uint32[0] = 0u;
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mFrontDepth.view;
    da.imageLayout = mUseStencilClass ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                      : VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = (mUseStencilClass && seeded) ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
    da.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    da.clearValue.depthStencil = {0.f, 0u};   // (reversed-Z: the far plane; stencil 0 = empty / opaque seed)
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    if (mPickIdView != VK_NULL_HANDLE)
    {
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ca;
    }
    ri.pDepthAttachment = &da;
    if (mUseStencilClass) ri.pStencilAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    if (mUseStencilClass) setPickClass(cmd, false);
}

void LLCleanBlendSplitVK::endPick(VkCommandBuffer cmd)
{
    vkCmdEndRendering(cmd);
}

void LLCleanBlendSplitVK::syncPickCompactBuffers(VkBuffer winBits, VkBuffer pickCmd, VkBuffer splitCtr)
{
    if (!mCtx) return;
    if (mPickScanSet && mPickIdView && winBits
        && (mPickScanBoundView != mPickIdView || mPickScanBoundWinBits != winBits))
    {
        VkDescriptorImageInfo si{VK_NULL_HANDLE, mPickIdView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorBufferInfo sb{winBits, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet w[2]{};
        w[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[0].dstSet = mPickScanSet; w[0].dstBinding = 0;
        w[0].descriptorCount = 1; w[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; w[0].pImageInfo = &si;
        w[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[1].dstSet = mPickScanSet; w[1].dstBinding = 1;
        w[1].descriptorCount = 1; w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[1].pBufferInfo = &sb;
        vkUpdateDescriptorSets(mCtx->device(), 2, w, 0, nullptr);
        mPickScanBoundView = mPickIdView;
        mPickScanBoundWinBits = winBits;
    }
    if (mPickCompactSet && winBits && pickCmd && splitCtr
        && (mPickCompactBoundWinBits != winBits || mPickCompactBoundCmd != pickCmd || mPickCompactBoundCtr != splitCtr))
    {
        VkDescriptorBufferInfo bi[3] = {
            {winBits, 0, VK_WHOLE_SIZE},
            {pickCmd, 0, VK_WHOLE_SIZE},
            {splitCtr, 0, VK_WHOLE_SIZE},
        };
        VkWriteDescriptorSet w[3]{};
        for (uint32_t i = 0; i < 3u; ++i)
        {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w[i].dstSet = mPickCompactSet; w[i].dstBinding = i;
            w[i].descriptorCount = 1; w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; w[i].pBufferInfo = &bi[i];
        }
        vkUpdateDescriptorSets(mCtx->device(), 3, w, 0, nullptr);
        mPickCompactBoundWinBits = winBits;
        mPickCompactBoundCmd = pickCmd;
        mPickCompactBoundCtr = splitCtr;
    }
}

bool LLCleanBlendSplitVK::canCompactPick() const
{
    return mReady && mLive[P_PICK_SCAN] && mLive[P_PICK_COMPACT]
        && mPickScanLayout && mPickScanSet && mPickCompactLayout && mPickCompactSet
        && mPickIdView && mPickScanBoundView == mPickIdView && mPickScanBoundWinBits != VK_NULL_HANDLE
        && mPickCompactBoundWinBits != VK_NULL_HANDLE && mPickCompactBoundCmd != VK_NULL_HANDLE
        && mPickCompactBoundCtr != VK_NULL_HANDLE && mW > 0u && mH > 0u;
}

void LLCleanBlendSplitVK::recordPickCompact(VkCommandBuffer cmd, VkBuffer winBits, uint32_t cap)
{
    if (!canCompactPick() || !winBits || !cap || !mFront[5].image) return;
    const uint32_t wordStride = (cap + 31u) / 32u;
    const VkDeviceSize winBytes = (VkDeviceSize)16u * wordStride * sizeof(uint32_t);
    // 1. Transition mFront[5] (mPickIdView) COLOR_ATTACHMENT_OPTIMAL -> SHADER_READ_ONLY_OPTIMAL for scan,
    //    and order winBits fill after previous frame's compact read.
    {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.srcAccessMask = 0u;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        VkImageMemoryBarrier2 ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        ib.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        ib.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        ib.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        ib.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        ib.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ib.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib.image = mFront[5].image;
        ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.memoryBarrierCount = 1; dep.pMemoryBarriers = &mb;
        dep.imageMemoryBarrierCount = 1; dep.pImageMemoryBarriers = &ib;
        vkCmdPipelineBarrier2(cmd, &dep);
    }
    vkCmdFillBuffer(cmd, winBits, 0, winBytes, 0u);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    // 2. Scan mPickIdView (32x32 px/wg) -> winBits bitset.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_PICK_SCAN]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPickScanLayout, 0, 1, &mPickScanSet, 0, nullptr);
    const uint32_t scanPush[4] = {mW, mH, cap, wordStride};
    vkCmdPushConstants(cmd, mPickScanLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(scanPush), scanPush);
    vkCmdDispatch(cmd, (mW + 31u) / 32u, (mH + 31u) / 32u, 1u);
    // 3. Synchronize winBits RAW + g_bs_pick DRAW_INDIRECT WAR before in-place compaction of mBsPickCmd.
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
                 VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                 VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    // 4. Compact 16 lists in-place -> ctrs[24..39].
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_PICK_COMPACT]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mPickCompactLayout, 0, 1, &mPickCompactSet, 0, nullptr);
    const uint32_t compactPush[2] = {cap, wordStride};
    vkCmdPushConstants(cmd, mPickCompactLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(compactPush), compactPush);
    vkCmdDispatch(cmd, 16u, 1u, 1u);
    // 5. Publish compacted DrawCmds + winner counts to g_bs_front indirect draws.
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
}

void LLCleanBlendSplitVK::setPickClass(VkCommandBuffer cmd, bool fallback) const
{
    if (mUseStencilClass)
    {
        // Stencil class bits at full fp32 [0, 1] depth precision (no 2^-64 ZCULL underflow):
        //   Pass 1 (qualifying): compareMask 0x00 (always passes), writeMask 0x03, ref 0x02 -> writes 0x02.
        //   Pass 2 (fallback):   compareMask 0x02, writeMask 0x01, ref 0x01 -> passes iff (stencil & 0x02) == 0,
        //                        writes bit 0 = 1 (0x01), allowing nearer fallback pixels to overwrite earlier ones.
        vkCmdSetStencilCompareMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, fallback ? 0x02u : 0x00u);
        vkCmdSetStencilWriteMask(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, fallback ? 0x01u : 0x03u);
        vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, fallback ? 0x01u : 0x02u);
        return;
    }
    // Non-D32S8 fallback: qualifying at [0, 1], fallback at [0, kFallbackDepthMax] (2^-64).
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, fallback ? kFallbackDepthMax : 1.f};
    vkCmdSetViewport(cmd, 0, 1, &vp);
}

void LLCleanBlendSplitVK::setFrontClass(VkCommandBuffer cmd, bool fallback) const
{
    if (mUseStencilClass)
    {
        // Read-only stencil EQUAL on bits [1:0]: 0x02 = qualifying winner, 0x01 = fallback winner; 0x00 rejected early.
        vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, fallback ? 0x01u : 0x02u);
        return;
    }
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, fallback ? kFallbackDepthMax : 1.f};
    vkCmdSetViewport(cmd, 0, 1, &vp);
}

void LLCleanBlendSplitVK::prepFront(VkCommandBuffer cmd)
{
    // B1's depth writes -> B2's EQUAL depth tests (staying in DEPTH_ATTACHMENT_OPTIMAL: no layout transition, depth
    // decompression or ZCULL teardown before B2), plus F0-F5 UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL (F15: enables
    // hardware DCC / lossless colour compression on RDNA3 & Blackwell) ordered after last frame's C/D/RT reads.
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = kDepthStages; mb.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    mb.dstStageMask = kDepthStages; mb.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    VkImageMemoryBarrier2 ib[kFrontCount]{};
    const VkPipelineStageFlags2 frontSrcStage = mFrontAliased ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
                                                              : (VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    const VkAccessFlags2 frontSrcAcc = mFrontAliased ? (VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT) : 0u;
    for (uint32_t i = 0; i < kFrontCount; ++i)
    {
        ib[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        if (i == 5u)
        {
            // mFront[5] hosted mPickIdView during g_bs_pick (COLOR_ATTACHMENT_OUTPUT) and optional pick scan (COMPUTE).
            ib[i].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            ib[i].srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        }
        else
        {
            ib[i].srcStageMask = frontSrcStage;
            ib[i].srcAccessMask = frontSrcAcc;
        }
        ib[i].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        ib[i].dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        ib[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ib[i].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ib[i].image = mFront[i].image;
        ib[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    }
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
    d.imageMemoryBarrierCount = kFrontCount; d.pImageMemoryBarriers = ib;
    vkCmdPipelineBarrier2(cmd, &d);
}

void LLCleanBlendSplitVK::beginFront(VkCommandBuffer cmd)
{
    VkRenderingAttachmentInfo ca[kFrontCount]{};
    for (uint32_t i = 0; i < kFrontCount; ++i)
    {
        ca[i].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        ca[i].imageView = mFront[i].view;
        ca[i].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        // (F2, surface flags = SURF_NONE, F4, the identity = 0, and F5, the depth = 0, are cleared so stale pixels from
        //  earlier frames never pass deferHasSurface in stage C, match an identity in stage D or enter C's scan)
        ca[i].loadOp = (i == 2u || i == 4u || i == 5u) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        ca[i].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ca[i].clearValue.color = {{0.f, 0.f, 0.f, 0.f}};
    }
    // the pick's depth/stencil stays in DEPTH[_STENCIL]_ATTACHMENT_OPTIMAL (EQUAL, read-only: STORE_OP_NONE)
    VkRenderingAttachmentInfo da{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    da.imageView = mFrontDepth.view;
    da.imageLayout = mUseStencilClass ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                      : VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    da.storeOp = VK_ATTACHMENT_STORE_OP_NONE;
    VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
    ri.renderArea = {{0, 0}, {mW, mH}}; ri.layerCount = 1;
    ri.colorAttachmentCount = kFrontCount; ri.pColorAttachments = ca; ri.pDepthAttachment = &da;
    if (mUseStencilClass) ri.pStencilAttachment = &da;
    vkCmdBeginRendering(cmd, &ri);
    const VkViewport vp{0.f, 0.f, (float)mW, (float)mH, 0.f, 1.f};
    const VkRect2D sc{{0, 0}, {mW, mH}};
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    if (mUseStencilClass) setFrontClass(cmd, false);
}

void LLCleanBlendSplitVK::endFront(VkCommandBuffer cmd)
{
    vkCmdEndRendering(cmd);
}

void LLCleanBlendSplitVK::publishFront(VkCommandBuffer cmd)
{
    // B2's F0-F5 COLOR_ATTACHMENT_OPTIMAL -> SHADER_READ_ONLY_OPTIMAL for C (compute), D (fragment), front scan,
    // and RT FRONT sampled reads. mFrontDepth is never sampled (every consumer reads F5) and is dead after endFront.
    VkImageMemoryBarrier2 ib[kFrontCount]{};
    for (uint32_t i = 0; i < kFrontCount; ++i)
    {
        ib[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        ib[i].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        ib[i].srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        ib[i].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        ib[i].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib[i].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        ib[i].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib[i].image = mFront[i].image;
        ib[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    }
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.imageMemoryBarrierCount = kFrontCount; d.pImageMemoryBarriers = ib;
    vkCmdPipelineBarrier2(cmd, &d);
}

void LLCleanBlendSplitVK::recordFrontScan(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_FRONT_SCAN] || !mScanLayout || !mScanSet || !mLightCmd.buffer || !mW || !mH || !mScanMaxTiles16) return;
    // Previous frame's indirect / compute / fragment (col_far) reads -> fill zero -> scan write -> consumers.
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                 0, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdFillBuffer(cmd, mLightCmd.buffer, 0, 36u, 0u);
    const VkDeviceSize occOff = (VkDeviceSize)(12u + mScanMaxTiles16) * sizeof(uint32_t);
    const VkDeviceSize occBytes = (VkDeviceSize)((mScanMaxTiles16 + 31u) / 32u) * sizeof(uint32_t);
    vkCmdFillBuffer(cmd, mLightCmd.buffer, occOff, occBytes, 0u);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mLive[P_FRONT_SCAN]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, mScanLayout, 0, 1, &mScanSet, 0, nullptr);
    const uint32_t wh[2] = {mW, mH};
    vkCmdPushConstants(cmd, mScanLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(wh), wh);
    vkCmdDispatch(cmd, (mW + 31u) / 32u, (mH + 31u) / 32u, 1u);
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                 VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
}

void LLCleanBlendSplitVK::beginLight(VkCommandBuffer cmd)
{
    // last frame's reads of the lit colour (D) -> this frame's stores; the front depth -> the kernel's sampled reads
    // (endPick published it to the fragment stage only); pass 14's RT forward reflection and the light pass's froxel
    // masks, written by compute earlier this frame -> this compute's reads.
    // V14 aliased: mLit starts UNDEFINED in E2 behind ALL_COMMANDS (covers W0 lighting / prior aliased phases).
    if (mFrontAliased && mLit.image)
    {
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                        | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
        VkImageMemoryBarrier2 lb{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        lb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        lb.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
        lb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        lb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        lb.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        lb.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        lb.image = mLit.image;
        lb.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount = 1; d.pMemoryBarriers = &mb;
        d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &lb;
        vkCmdPipelineBarrier2(cmd, &d);
        return;
    }
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT
                      | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                 VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT);
}

void LLCleanBlendSplitVK::ensureFrontLayoutsForUnused(VkCommandBuffer cmd)
{
    if (!mFrontAliased || !mFront[0].image || !mLit.image) return;
    VkImageMemoryBarrier2 ib[kFrontCount + 1u]{};
    for (uint32_t i = 0; i < kFrontCount; ++i)
    {
        ib[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        ib[i].srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        ib[i].srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
        ib[i].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        ib[i].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        ib[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ib[i].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ib[i].image = mFront[i].image;
        ib[i].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    }
    ib[kFrontCount].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    ib[kFrontCount].srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    ib[kFrontCount].srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
    ib[kFrontCount].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    ib[kFrontCount].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    ib[kFrontCount].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ib[kFrontCount].newLayout = VK_IMAGE_LAYOUT_GENERAL;
    ib[kFrontCount].image = mLit.image;
    ib[kFrontCount].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.imageMemoryBarrierCount = kFrontCount + 1u; d.pImageMemoryBarriers = ib;
    vkCmdPipelineBarrier2(cmd, &d);
}

void LLCleanBlendSplitVK::endLight(VkCommandBuffer cmd)
{
    // the kernel's stores of the lit colour -> D's sampled reads
    bsMemBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void LLCleanBlendSplitVK::recordSlice(VkCommandBuffer cmd)
{
    if (!mReady || !mLive[P_SLICE] || !mVol[0][0].image) return;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLive[P_SLICE]);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, mLayout, 2, 1, &mDset[mParity], 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void LLCleanBlendSplitVK::freeTargets()
{
    if (!mCtx) return;
    for (auto& row : mVol) for (GpuImage& t : row) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    for (GpuImage& t : mPost) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (mColFar.image) { mCtx->destroyImage(mColFar); mColFar = GpuImage{}; }
    if (mPickIdView) { vkDestroyImageView(mCtx->device(), mPickIdView, nullptr); mPickIdView = VK_NULL_HANDLE; }
    mPickScanBoundView = VK_NULL_HANDLE;
    mPickScanBoundWinBits = VK_NULL_HANDLE;
    if (mVolWork.buffer) { mCtx->destroyBuffer(mVolWork); mVolWork = GpuBuffer{}; }
    for (GpuImage& t : mFront) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (mFrontDepth.image) { mCtx->destroyImage(mFrontDepth); mFrontDepth = GpuImage{}; }
    if (mLit.image) { mCtx->destroyImage(mLit); mLit = GpuImage{}; }
    if (mGlowDummy.image) { mCtx->destroyImage(mGlowDummy); mGlowDummy = GpuImage{}; }
    if (mLightCmd.buffer) { mCtx->destroyBuffer(mLightCmd); mLightCmd = GpuBuffer{}; }
    if (mActiveSlot == 0u)
    {
        if (mColorAlias) { mColorAlias->forget(mFrontSlot0, kFrontCount); mColorAlias->forget(mLitSlot, 1u); }
        if (mDepthAlias) mDepthAlias->forget(mDepthSlot, 1u);
    }
    mFrontAliased = mDepthAliased = false;
    mFrontAliasEpoch = mDepthAliasEpoch = 0u;
    mScanMaxTiles16 = 0;
    mVolOccWords = 0;
    mOccInitMask = 0x3u;
    mVolOccWritten = false;
    std::memset(mVolOccBound, 0, sizeof(mVolOccBound));
    std::memset(mVolOccSerial, 0, sizeof(mVolOccSerial));
    mXluWritten = false;
    mVw = mVh = mVd = mW = mH = 0;
    mFresh = true;
    mFrontFresh = true;
}

VkResult LLCleanBlendSplitVK::createSetLayout(VkDevice dev, VkDescriptorSetLayout* out, const char* name)
{
    VkDescriptorSetLayoutBinding sb[kBindCount]{};
    for (uint32_t i = 0; i < kBindCount; ++i)
    {
        sb[i].binding = i;
        sb[i].descriptorCount = 1;
        sb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        if (i == kBindParams) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        else if (i == kBindTileOcc || i == kBindVolWork) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        else if (i < kBindFront || (i >= kBindHist && i < kBindColFar)) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        else if (i < kBindVolWrite || i == kBindColFar) sb[i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        else sb[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    }
    VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    lci.bindingCount = kBindCount; lci.pBindings = sb;
    return vkdCreateSetLayout(dev, &lci, out, name);
}

void LLCleanBlendSplitVK::swapSlot(SlotState& o)
{
    std::swap(mDset[0], o.dset[0]); std::swap(mDset[1], o.dset[1]);
    std::swap(mXluSet, o.xluSet); std::swap(mScanSet, o.scanSet); std::swap(mVolOccSet, o.volOccSet);
    std::swap(mPickScanSet, o.pickScanSet);
    std::swap(mPickScanBoundView, o.pickScanBoundView); std::swap(mPickScanBoundWinBits, o.pickScanBoundWinBits);
    std::swap(mXluWritten, o.xluWritten); std::swap(mXluGen, o.xluGen);
    for (uint32_t p = 0; p < 2u; ++p) for (uint32_t i = 0; i < 4u; ++i) std::swap(mVol[p][i], o.vol[p][i]);
    for (uint32_t i = 0; i < 2u; ++i) std::swap(mPost[i], o.post[i]);
    std::swap(mColFar, o.colFar);
    std::swap(mVolWork, o.volWork); std::swap(mVolOccWords, o.volOccWords); std::swap(mOccInitMask, o.occInitMask);
    for (uint32_t i = 0; i < 13u; ++i)
    {
        std::swap(mVolOccBound[i], o.volOccBound[i]);
        std::swap(mVolOccSerial[i], o.volOccSerial[i]);
    }
    std::swap(mVolOccWritten, o.volOccWritten);
    std::swap(mVolOccRigCacheValid, o.volOccRigCacheValid);
    std::swap(mVolOccAvJointsValid, o.volOccAvJointsValid);
    std::swap(mVolOccMaterialsValid, o.volOccMaterialsValid);
    for (uint32_t i = 0; i < kFrontCount; ++i) std::swap(mFront[i], o.front[i]);
    std::swap(mPickIdView, o.pickIdView);
    std::swap(mFrontDepth, o.frontDepth); std::swap(mLit, o.lit); std::swap(mGlowDummy, o.glowDummy);
    std::swap(mLightCmd, o.lightCmd); std::swap(mScanMaxTiles16, o.scanMaxTiles16);
    std::swap(mVw, o.vw); std::swap(mVh, o.vh); std::swap(mVd, o.vd);
    std::swap(mTilesX, o.tilesX); std::swap(mTilesY, o.tilesY); std::swap(mW, o.w); std::swap(mH, o.h);
    std::swap(mParity, o.parity); std::swap(mFresh, o.fresh); std::swap(mFrontFresh, o.frontFresh); std::swap(mRetryAt, o.retryAt);
    std::swap(mFrontAliased, o.frontAliased); std::swap(mDepthAliased, o.depthAliased);
    std::swap(mFrontAliasEpoch, o.frontAliasEpoch); std::swap(mDepthAliasEpoch, o.depthAliasEpoch);
}

void LLCleanBlendSplitVK::selectSlot(uint32_t slot)
{
    slot = std::min(slot, kSlots - 1u);
    if (slot == mActiveSlot) return;
    swapSlot(mStore[mActiveSlot]);   // the members -> the old slot's store (the members are an empty husk now)
    swapSlot(mStore[slot]);          // the new slot's store -> the members (its store keeps the husk)
    mActiveSlot = slot;
    // (a slot's first use: its own sets -- never in flight yet; the params binding written now, the images by
    //  ensureTargets once they exist)
    if (mDsl && !mDset[0] && mCtx)
    {
        if (mPool.allocate(mDsl, &mDset[0]) != VK_SUCCESS || mPool.allocate(mDsl, &mDset[1]) != VK_SUCCESS)
        {
            mDset[0] = mDset[1] = VK_NULL_HANDLE;
            LL_WARNS("VKBlendSplit") << "split transparency: slot " << slot << "'s sets could not be allocated" << LL_ENDL;
        }
        if (mDslDefer && !mXluSet && mXluPool.allocate(mDslDefer, &mXluSet) != VK_SUCCESS) mXluSet = VK_NULL_HANDLE;
        if (mScanDsl && !mScanSet && mScanPool.allocate(mScanDsl, &mScanSet) != VK_SUCCESS) mScanSet = VK_NULL_HANDLE;
        if (mPickScanDsl && !mPickScanSet && mPickScanPool.allocate(mPickScanDsl, &mPickScanSet) != VK_SUCCESS) mPickScanSet = VK_NULL_HANDLE;
        mPickScanBoundView = VK_NULL_HANDLE;
        mPickScanBoundWinBits = VK_NULL_HANDLE;
        if (mVolOccDsl && !mVolOccSet && mVolOccPool.allocate(mVolOccDsl, &mVolOccSet) != VK_SUCCESS) mVolOccSet = VK_NULL_HANDLE;
        mVolOccWritten = false;
        mXluWritten = false;
        mXluGen = ~0ull;
        writeSets();
    }
}

uint64_t LLCleanBlendSplitVK::slotBytes(uint32_t slot) const
{
    if (slot >= kSlots || slot == mActiveSlot) return 0;
    const SlotState& o = mStore[slot];
    const uint64_t vol = o.vol[0][0].image ? (uint64_t)o.vw * o.vh * o.vd * 8u * 10u + (uint64_t)o.volWork.size : 0u;
    const uint64_t fr = o.front[0].image ? (uint64_t)o.w * o.h * (4u + 8u + 4u + 4u + 8u + 4u + 4u + 8u) : 0u;
    return vol + fr;
}

void LLCleanBlendSplitVK::freeSlot(uint32_t slot)
{
    if (!mCtx || slot >= kSlots || slot == mActiveSlot) return;
    SlotState& o = mStore[slot];
    for (auto& row : o.vol) for (GpuImage& t : row) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    for (GpuImage& t : o.post) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (o.colFar.image) { mCtx->destroyImage(o.colFar); o.colFar = GpuImage{}; }
    if (o.pickIdView) { vkDestroyImageView(mCtx->device(), o.pickIdView, nullptr); o.pickIdView = VK_NULL_HANDLE; }
    o.pickScanBoundView = VK_NULL_HANDLE;
    o.pickScanBoundWinBits = VK_NULL_HANDLE;
    if (o.volWork.buffer) { mCtx->destroyBuffer(o.volWork); o.volWork = GpuBuffer{}; }
    for (GpuImage& t : o.front) if (t.image) { mCtx->destroyImage(t); t = GpuImage{}; }
    if (o.frontDepth.image) { mCtx->destroyImage(o.frontDepth); o.frontDepth = GpuImage{}; }
    if (o.lit.image) { mCtx->destroyImage(o.lit); o.lit = GpuImage{}; }
    if (o.glowDummy.image) { mCtx->destroyImage(o.glowDummy); o.glowDummy = GpuImage{}; }
    if (o.lightCmd.buffer) { mCtx->destroyBuffer(o.lightCmd); o.lightCmd = GpuBuffer{}; }
    o.scanMaxTiles16 = 0;
    o.volOccWords = 0;
    o.occInitMask = 0x3u;
    o.volOccWritten = false;
    std::memset(o.volOccBound, 0, sizeof(o.volOccBound));
    std::memset(o.volOccSerial, 0, sizeof(o.volOccSerial));
    o.xluWritten = false;
    o.vw = o.vh = o.vd = o.w = o.h = 0;
    o.fresh = true;
    o.frontFresh = true;
}

void LLCleanBlendSplitVK::destroyStage(VkDevice dev)
{
    for (VkPipeline& p : mStage)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
}

void LLCleanBlendSplitVK::destroyPipelines(VkDevice dev)
{
    vkDeviceWaitIdle(dev);
    for (VkPipeline& p : mLive)
    {
        if (p) { vkForgetPipeline(p); vkDestroyPipeline(dev, p, nullptr); }
        p = VK_NULL_HANDLE;
    }
    mReady = false;
}

void LLCleanBlendSplitVK::destroy(VkDevice dev)
{
    if (!dev) return;
    cancelJobs();
    for (PipelineJobSlot& j : mSlot) j.wait();
    mInRound = false;
    destroyStage(dev);
    destroyPipelines(dev);   // (waits for the device)
    if (mLayout) { vkDestroyPipelineLayout(dev, mLayout, nullptr); mLayout = VK_NULL_HANDLE; }
    if (mVolCompLayout) { vkDestroyPipelineLayout(dev, mVolCompLayout, nullptr); mVolCompLayout = VK_NULL_HANDLE; }
    if (mVolCompLayoutRt) { vkDestroyPipelineLayout(dev, mVolCompLayoutRt, nullptr); mVolCompLayoutRt = VK_NULL_HANDLE; }
    if (mVolCompactLayout) { vkDestroyPipelineLayout(dev, mVolCompactLayout, nullptr); mVolCompactLayout = VK_NULL_HANDLE; }
    if (mVolOccLayout) { vkDestroyPipelineLayout(dev, mVolOccLayout, nullptr); mVolOccLayout = VK_NULL_HANDLE; }
    if (mLayoutMb) { vkDestroyPipelineLayout(dev, mLayoutMb, nullptr); mLayoutMb = VK_NULL_HANDLE; }
    mBuiltKey = ~0ull;
    for (VkFormat& f : mBuiltFormats) f = VK_FORMAT_UNDEFINED;
    mWantRt = mWantMb = false;
    freeTargets();
    if (mCtx)
    {
        if (mFrontStubF.image) { mCtx->destroyImage(mFrontStubF); mFrontStubF = GpuImage{}; }
        if (mFrontStubU.image) { mCtx->destroyImage(mFrontStubU); mFrontStubU = GpuImage{}; }
        if (mFrontStubLit.image) { mCtx->destroyImage(mFrontStubLit); mFrontStubLit = GpuImage{}; }
    }
    for (uint32_t k = 0; k < kSlots; ++k)
    {
        freeSlot(k);
        mStore[k] = SlotState{};   // (its sets die with the pools below)
    }
    mActiveSlot = 0;
    if (mParams.buffer && mCtx) { mCtx->destroyBuffer(mParams); mParams = GpuBuffer{}; }
    if (mLightCmd.buffer && mCtx) { mCtx->destroyBuffer(mLightCmd); mLightCmd = GpuBuffer{}; }
    if (mVolWork.buffer && mCtx) { mCtx->destroyBuffer(mVolWork); mVolWork = GpuBuffer{}; }
    if (mScanLayout) { vkDestroyPipelineLayout(dev, mScanLayout, nullptr); mScanLayout = VK_NULL_HANDLE; }
    mScanPool.destroy();
    if (mScanDsl) { vkdDestroySetLayout(dev, mScanDsl); mScanDsl = VK_NULL_HANDLE; }
    mScanSet = VK_NULL_HANDLE;
    if (mPickScanLayout) { vkDestroyPipelineLayout(dev, mPickScanLayout, nullptr); mPickScanLayout = VK_NULL_HANDLE; }
    mPickScanPool.destroy();
    if (mPickScanDsl) { vkdDestroySetLayout(dev, mPickScanDsl); mPickScanDsl = VK_NULL_HANDLE; }
    mPickScanSet = VK_NULL_HANDLE;
    mPickScanBoundView = VK_NULL_HANDLE;
    mPickScanBoundWinBits = VK_NULL_HANDLE;
    if (mPickCompactLayout) { vkDestroyPipelineLayout(dev, mPickCompactLayout, nullptr); mPickCompactLayout = VK_NULL_HANDLE; }
    mPickCompactPool.destroy();
    if (mPickCompactDsl) { vkdDestroySetLayout(dev, mPickCompactDsl); mPickCompactDsl = VK_NULL_HANDLE; }
    mPickCompactSet = VK_NULL_HANDLE;
    mPickCompactBoundWinBits = VK_NULL_HANDLE;
    mPickCompactBoundCmd = VK_NULL_HANDLE;
    mPickCompactBoundCtr = VK_NULL_HANDLE;
    mVolOccPool.destroy();
    if (mVolOccDsl) { vkdDestroySetLayout(dev, mVolOccDsl); mVolOccDsl = VK_NULL_HANDLE; }
    mVolOccSet = VK_NULL_HANDLE;
    if (mSampler) { vkDestroySampler(dev, mSampler, nullptr); mSampler = VK_NULL_HANDLE; }
    mPool.destroy();
    mXluPool.destroy();
    mXluSet = VK_NULL_HANDLE;
    mXluGen = ~0ull;
    mDslDefer = VK_NULL_HANDLE;   // (the renderer's: not destroyed here)
    if (mDsl) vkdDestroySetLayout(dev, mDsl);
    mDsl = VK_NULL_HANDLE; mDset[0] = mDset[1] = VK_NULL_HANDLE;
}
