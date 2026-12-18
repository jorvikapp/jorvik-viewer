/**
 * @file llcleanplacepreviewvk.cpp
 * @brief #703 placement previews (decision 29, boards 33g / 33i): the ghost of what a click places
 *        and the ring where an Inventory drag lands, drawn by the GPU from rows that change only
 *        when what is previewed does.
 *
 * The CPU half is newview/slplacepreview.cpp (SLPlacePreview): the rows (instance id, mesh-store
 * slot) in three parts -- the ghost, the ring, its disc -- and per frame one rigid fold per part
 * (LLVKPlacePreview). This file defines the LLCleanRendererVK members of its "PLACEMENT PREVIEWS"
 * block, on the physics shapes' pattern (llcleanphysshapevk.cpp):
 *
 *  - setPlacePreview: the rows into this frame slot's host buffer, only when their generation
 *    differs from the one that buffer holds; the folds (a few floats) for this frame;
 *  - recordPlacePreviewCmds (after the main cull, outside rendering): kWorldPlacePreviewSpv
 *    (clean_phys_shape.comp -DPLACE_PREVIEW) writes each row's DrawCmd from the instance, slot
 *    and LOD group tables as they are now -- a copy ghost's rows name their instance's own most
 *    detailed level -- or an empty one, in place;
 *  - recordPlacePreview (in the selection pass, against the display depth, before the physics
 *    shapes and the selection): per part one indirect draw over its range, through the world VS
 *    and the selection FS (the push's flat colour). The fold goes into the draw's view: the VS
 *    takes (world - pivot) as its camera-relative position (origin = pivot) and the view-projection
 *    is the camera's times [linear | target - camera], so every vertex lands at
 *    target + linear * (world - pivot) with no row moved. With HDR output on (#1451) the ordinary
 *    path uses the UI layer; admitted FG frames use world-format twins with paper-white
 *    conversion and raster depth / motion guides, as the physics shapes.
 *
 * After tonemapping, into the finished image or the UI layer: nothing here reaches the G-buffer,
 * motion, history, GI, the denoiser, shadows, RT or the cull. Three pipelines: the ghost's fill
 * (back faces culled: one layer of tint), the ring's flat fill (no culling) and the ghost's
 * edges (polygonMode LINE), all LEQUAL with one depth bias toward the camera and no depth write.
 * The buffers (2 x 128 KB rows, 2 x 160 KB commands at LLVKPlacePreview::kRowCap) and the pipelines
 * are made on first use -- the pipelines as a background batch, nothing drawn until they land --
 * and kept (high water). Off in stereo, like the selection outline.
 */

#include "linden_common.h"

#include "llcleanrenderervk.h"
#include "vk_pipeline.h"
#include "vk_world_shaders_spv.h"

#include <algorithm>
#include <chrono>
#include <cstring>

namespace
{
constexpr VkDeviceSize kDrawCmdBytes  = sizeof(VkDrawIndexedIndirectCommand);   // DrawCmd (20 B)
constexpr VkDeviceSize kRowBytes      = sizeof(LLVKPhysShapeRow);              // 16 B
constexpr VkDeviceSize kInstanceBytes = 224;   // Instance (llcleanrenderervk.cpp)
constexpr VkDeviceSize kSlotInfoBytes = 32;    // SlotInfo (llcleanrenderervk.cpp)
constexpr VkDeviceSize kGroupBytes    = 16;    // LodGroup (llcleanrenderervk.cpp)
constexpr float  kEdgeWidth = 2.f;             // the ghost's edges (px; 1 without wideLines)
constexpr float  kDepthBias = -1.f;            // toward the camera, constant and slope (as mSelVisPipe)
constexpr double kBufferRetrySec = 2.0;

enum PlacePass { PASS_FILL, PASS_FLAT, PASS_EDGES, PASS_COUNT };

// clean_phys_shape.comp PhysPush with PLACE_PREVIEW.
struct PlacePush
{
    uint32_t rows[2];
    uint32_t inst[2];
    uint32_t slots[2];
    uint32_t cmds[2];
    uint32_t n_rows, n_inst, n_slots, pad;
    uint32_t groups[2];
    uint32_t n_groups, pad1;
};
static_assert(sizeof(PlacePush) == 64, "PlacePush must match clean_phys_shape.comp -DPLACE_PREVIEW");

double steadySeconds()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

VkShaderModule placeModule(VkDevice dev, const uint32_t* code, size_t bytes, const char* name)
{
    VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(dev, &ci, nullptr, &m) != VK_SUCCESS) return VK_NULL_HANDLE;
    vkNoteShaderModule(m, code, bytes, name);
    return m;
}

void putAddress(VkDevice dev, VkBuffer b, uint32_t out[2])
{
    VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO};
    ai.buffer = b;
    const VkDeviceAddress a = vkGetBufferDeviceAddress(dev, &ai);
    out[0] = (uint32_t)(a & 0xFFFFFFFFull);
    out[1] = (uint32_t)(a >> 32);
}

void memBarrier(VkCommandBuffer cmd, VkPipelineStageFlags2 ss, VkAccessFlags2 sa, VkPipelineStageFlags2 ds, VkAccessFlags2 da)
{
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    mb.srcStageMask = ss; mb.srcAccessMask = sa; mb.dstStageMask = ds; mb.dstAccessMask = da;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}

// The draw pipelines' common state: the lit pass's vertex input, depth format and reversed-Z with
// every attachment and blend extra stripped (as the selection and physics-shape pipelines).
GraphicsPipelineDesc placeDesc(const GraphicsPipelineDesc& lit, VkShaderModule vs, VkShaderModule fs, VkPipelineLayout layout,
                               VkFormat color)
{
    GraphicsPipelineDesc d = lit;
    d.views = 1;   // (one view: off in stereo)
    d.task = d.mesh = VK_NULL_HANDLE;
    d.glowFormat = VK_FORMAT_UNDEFINED; d.glowWrite = false;
    d.reactFormat = VK_FORMAT_UNDEFINED; d.reactWriteMask = 0;
    d.mrtCount = 0;
    d.colorWrite = true; d.noColor = false;
    d.additive = false; d.customBlend = false; d.partAccum = false; d.glowAdditive = false;
    d.fragSpec = nullptr; d.fsrAttachment = false; d.dynamicShadingRate = false;
    d.vert = vs; vkWorldStaticVI(d);
    d.frag = fs;
    d.layout = layout;
    d.colorFormat = color;
    d.blend = true;   // colour over; coverage ONE / ONE_MINUS_SRC_ALPHA (the UI layer's premultiplied coverage in HDR)
    d.depthTest = true; d.depthWrite = false; d.depthClamp = false;
    d.depthCompare = VK_COMPARE_OP_LESS_OR_EQUAL;
    d.depthBiasConstant = kDepthBias; d.depthBiasSlope = kDepthBias;
    d.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;   // (the lit pass's)
    return d;
}

void passState(GraphicsPipelineDesc& d, int pass, float lineWidth)
{
    d.cullMode = pass == PASS_FILL ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    d.polygonMode = pass == PASS_EDGES ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
    d.lineWidth = pass == PASS_EDGES ? lineWidth : 1.f;
}

const char* const kPassNames[PASS_COUNT] = {"placement ghost fill", "placement ring", "placement ghost edges"};

// out = a * b, column-major 4x4.
void mul4(const float a[16], const float b[16], float out[16])
{
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
        {
            float v = 0.f;
            for (int k = 0; k < 4; ++k) v += a[k * 4 + r] * b[c * 4 + k];
            out[c * 4 + r] = v;
        }
}
} // namespace

struct LLCleanPlacePreviewVK
{
    GpuBuffer rows[2]{};        // host-visible: the CPU writes a frame slot's when the rows change
    GpuBuffer cmds[2]{};        // device-local: the compute pass writes them every frame
    uint64_t  rowsGen[2] = {~0ull, ~0ull};
    double    bufferRetryAt = 0.0;

    // This frame (setPlacePreview).
    uint32_t count = 0;
    bool     recorded = false;   // this recordWorld's commands were written (recordPlacePreviewCmds)
    std::shared_ptr<const LLVKPlacePreview::Set> set;   // its part ranges (rows as uploaded)
    LLVKPlacePreview::Fold fold[LLVKPlacePreview::kParts];

    VkPipeline       draw[PASS_COUNT] = {}, fgDraw[PASS_COUNT] = {};
    VkFormat         fgFormat = VK_FORMAT_UNDEFINED;
    VkPipeline       fixup = VK_NULL_HANDLE;
    VkPipelineLayout fixupLayout = VK_NULL_HANDLE;
    VkPipeline       stage[PASS_COUNT + 1] = {};   // the background batch's outputs (fixup last)
    PipelineJobSlot  job;
    VkFormat         format = VK_FORMAT_UNDEFINED;
    bool             pipesFailed = false;

    void destroyPipelines(VkDevice dev)
    {
        job.wait();
        for (VkPipeline& p : stage) { if (p) vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; }
        for (VkPipeline& p : draw) { if (p) vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; }
        for (VkPipeline& p : fgDraw) { vkPipelineCancelDestination(&p); if (p) vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; }
        fgFormat = VK_FORMAT_UNDEFINED;
        if (fixup) vkDestroyPipeline(dev, fixup, nullptr);
        fixup = VK_NULL_HANDLE;
    }
};

void LLCleanRendererVK::setPlacePreview(const LLVKWorldFrame& wf)
{
    const LLVKPlacePreview& in = wf.place;
    bool any = false;
    for (const LLVKPlacePreview::Fold& f : in.fold) any = any || f.on;
    const uint32_t count = in.set && any ? (uint32_t)std::min<size_t>(in.set->rows.size(), LLVKPlacePreview::kRowCap) : 0u;
    if (!mPlacePreview)
    {
        if (!count || !mCtx) return;   // never used: nothing made
        mPlacePreview = new LLCleanPlacePreviewVK();
    }
    LLCleanPlacePreviewVK& s = *mPlacePreview;
    s.count = 0;
    s.set.reset();
    if (!count || !placePreviewEnsure()) return;
    const uint32_t slot = mFrameSlot & 1u;
    if (s.rowsGen[slot] != in.gen)
    {
        std::memcpy(s.rows[slot].mapped, in.set->rows.data(), count * kRowBytes);
        s.rowsGen[slot] = in.gen;
    }
    s.count = count;
    s.set = in.set;
    std::memcpy(s.fold, in.fold, sizeof(s.fold));
}

bool LLCleanRendererVK::placePreviewEnsure()
{
    LLCleanPlacePreviewVK& s = *mPlacePreview;
    VkDevice dev = mCtx->device();

    if (!s.cmds[1].buffer)
    {
        const double now = steadySeconds();
        if (now < s.bufferRetryAt) return false;
        {
            VkDeviceContext::SoftAllocScope soft(mCtx);   // a refused allocation is retried, never fatal
            VkMemScope mem(VKMEM_CULL);                    // (indirect command buffers)
            for (int r = 0; r < 2; ++r)
            {
                s.rows[r] = mCtx->createBuffer(LLVKPlacePreview::kRowCap * kRowBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
                s.cmds[r] = mCtx->createBuffer(LLVKPlacePreview::kRowCap * kDrawCmdBytes,
                    VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                    VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            }
        }
        bool ok = true;
        for (int r = 0; r < 2; ++r) ok = ok && s.rows[r].buffer && s.rows[r].mapped && s.cmds[r].buffer;
        if (!ok)
        {
            for (int r = 0; r < 2; ++r)
            {
                if (s.rows[r].buffer) mCtx->destroyBuffer(s.rows[r]);
                if (s.cmds[r].buffer) mCtx->destroyBuffer(s.cmds[r]);
                s.rows[r] = GpuBuffer{};
                s.cmds[r] = GpuBuffer{};
            }
            s.bufferRetryAt = now + kBufferRetrySec;
            LL_WARNS_ONCE("VKPlacePreview") << "placement-preview buffers ("
                << 2 * LLVKPlacePreview::kRowCap * (kRowBytes + kDrawCmdBytes) / 1024
                << " KB) refused; retrying every " << kBufferRetrySec << " s" << LL_ENDL;
            return false;
        }
        s.rowsGen[0] = s.rowsGen[1] = ~0ull;
    }

    if (s.job.pending())
    {
        if (!s.job.poll()) return false;   // still compiling
        for (int p = 0; p < PASS_COUNT; ++p) { s.draw[p] = s.stage[p]; s.stage[p] = VK_NULL_HANDLE; }
        s.fixup = s.stage[PASS_COUNT];
        s.stage[PASS_COUNT] = VK_NULL_HANDLE;
        bool ok = s.fixup != VK_NULL_HANDLE;
        for (VkPipeline p : s.draw) ok = ok && p;
        if (!ok)
        {
            s.destroyPipelines(dev);
            s.pipesFailed = true;
            LL_WARNS("VKPlacePreview") << "placement-preview pipelines failed to build; the previews are not drawn" << LL_ENDL;
            return false;
        }
        LL_INFOS("VKPlacePreview") << "placement-preview pipelines built (background)" << LL_ENDL;
    }
    // The target: the world image in SDR, the UI layer in HDR (#1451).
    if (s.fixup && s.format == uiLayerFormat()) return true;
    if (s.pipesFailed && s.format == uiLayerFormat()) return false;
    if (s.fixup || s.draw[0])
    {
        vkDeviceWaitIdle(dev);   // the target format changed (an SDR <-> HDR switch): rebuild
        s.destroyPipelines(dev);
    }
    s.format = uiLayerFormat();
    s.pipesFailed = false;

    PipelineBatchScope batch(dev);   // (queued here, compiled in the background)
    if (!s.fixupLayout)
    {
        VkPushConstantRange pr{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PlacePush)};
        VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        li.pushConstantRangeCount = 1;
        li.pPushConstantRanges = &pr;
        if (vkdCreatePipelineLayout(dev, &li, &s.fixupLayout, "mPlacePreviewFixupLayout") != VK_SUCCESS)
        {
            s.fixupLayout = VK_NULL_HANDLE;
            s.pipesFailed = true;
            return false;
        }
    }
    VkShaderModule cs = placeModule(dev, kWorldPlacePreviewSpv, kWorldPlacePreviewSpv_bytes, "kWorldPlacePreviewSpv");
    VkShaderModule vs = placeModule(dev, kWorldVertSpv, kWorldVertSpv_bytes, "kWorldVertSpv");
    VkShaderModule fs = placeModule(dev, kWorldSelectFragSpv, kWorldSelectFragSpv_bytes, "kWorldSelectFragSpv");
    if (cs && vs && fs)
    {
        createComputePipelineInto(dev, cs, s.fixupLayout, 0, nullptr, &s.stage[PASS_COUNT], "placement preview draws");
        GraphicsPipelineDesc d = placeDesc(mLitDesc, vs, fs, mDrawLayout, uiLayerFormat());
        const float lw = mCtx->wideLinesEnabled() ? std::max(1.f, std::min(kEdgeWidth, mCtx->lineWidthMax())) : 1.f;
        for (int p = 0; p < PASS_COUNT; ++p)
        {
            passState(d, p, lw);
            createGraphicsPipelineInto(dev, d, &s.stage[p], kPassNames[p]);
        }
    }
    else
    {
        s.pipesFailed = true;
    }
    for (VkShaderModule m : {cs, vs, fs}) if (m) destroyShaderModuleDeferred(dev, m, nullptr);
    if (s.pipesFailed) return false;
    PipelineJobOpts o;
    o.prio = VKPIPE_PRIO_USER;   // the user is placing something and is looking
    o.gate = false;
    o.what = "placement previews";
    s.job.start(pipelineBatchFlushAsync(dev, o));
    return false;
}

bool LLCleanRendererVK::placePreviewFgEnsure()
{
    if (!placePreviewWanted()) return true;
    auto& s = *mPlacePreview;
    const VkDevice dev = mCtx->device();
    if (s.fgFormat != selectionFormat()) {
        if (s.fgFormat != VK_FORMAT_UNDEFINED) vkDeviceWaitIdle(dev);
        for (auto& p : s.fgDraw) { vkPipelineCancelDestination(&p); if (p) vkDestroyPipeline(dev, p, nullptr); p = VK_NULL_HANDLE; }
        s.fgFormat = selectionFormat();
    }
    for (auto& p : s.fgDraw) if (vkPipelinePending(&p)) return false;
    if (s.fgDraw[0]) { for (auto p : s.fgDraw) if (!p) return false; return true; }
    VkShaderModule vs = placeModule(dev, kWorldVertSpv, kWorldVertSpv_bytes, "placement FG vertex");
    VkShaderModule fs = placeModule(dev, kWorldSelectFragSpv, kWorldSelectFragSpv_bytes, "placement FG colour");
    if (vs && fs) {
        // hdr-late: allow selection world twin specializes linear output below
        GraphicsPipelineDesc d = placeDesc(mLitDesc, vs, fs, mDrawLayout, selectionFormat());
        const VkBool32 linear = displayLinearOutput();
        const VkSpecializationMapEntry entry{0u, 0u, sizeof(linear)};
        const VkSpecializationInfo spec{1u, &entry, sizeof(linear), &linear};
        d.fragSpec = &spec;
        const float lw = mCtx->wideLinesEnabled() ? std::max(1.f, std::min(kEdgeWidth, mCtx->lineWidthMax())) : 1.f;
        for (int p = 0; p < PASS_COUNT; ++p)
        {
            passState(d, p, lw);
            requestGraphicsPipeline(dev, d, &s.fgDraw[p], kPassNames[p]);
        }
    }
    for (auto m : {vs, fs}) if (m) destroyShaderModuleDeferred(dev, m, nullptr);
    for (auto p : s.fgDraw) if (!p) return false;
    return true;
}

bool LLCleanRendererVK::placePreviewWanted() const
{
    // (never bound in another target's format: a mode switch rebuilds them first)
    return mPlacePreview && mPlacePreview->recorded && mPlacePreview->format == uiLayerFormat();
}

void LLCleanRendererVK::recordPlacePreviewCmds(VkCommandBuffer cmd)
{
    if (!mPlacePreview) return;
    LLCleanPlacePreviewVK& s = *mPlacePreview;
    s.recorded = false;
    // (not multiview, like the selection outline: off in stereo)
    if (!s.count || !s.fixup || !mInstanceSSBO.buffer || !mSlotSSBO.buffer || !mLodGroupSSBO.buffer) return;
    const uint32_t slot = mFrameSlot & 1u;
    VkDevice dev = mCtx->device();
    PlacePush pp{};
    putAddress(dev, s.rows[slot].buffer, pp.rows);
    putAddress(dev, mInstanceSSBO.buffer, pp.inst);
    putAddress(dev, mSlotSSBO.buffer, pp.slots);
    putAddress(dev, s.cmds[slot].buffer, pp.cmds);
    putAddress(dev, mLodGroupSSBO.buffer, pp.groups);
    pp.n_rows = s.count;
    pp.n_inst = (uint32_t)(mInstanceSSBO.size / kInstanceBytes);
    pp.n_slots = (uint32_t)(mSlotSSBO.size / kSlotInfoBytes);
    pp.n_groups = (uint32_t)(mLodGroupSSBO.size / kGroupBytes);
    // (the instance / slot / group uploads are visible to compute since the main cull; this only
    // orders the rewrite after any earlier frame's indirect reads of these commands)
    memBarrier(cmd, VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, 0,
               VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, s.fixup);
    VK_PUSH_BUDGET_CHECK(pp);
    vkCmdPushConstants(cmd, s.fixupLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pp), &pp);
    vkCmdDispatch(cmd, (s.count + 63u) / 64u, 1, 1);
    memBarrier(cmd, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
               VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT);
    s.recorded = true;
}

void LLCleanRendererVK::recordPlacePreview(VkCommandBuffer cmd, const VKDrawPush& push)
{
    if (!placePreviewWanted()) return;
    LLCleanPlacePreviewVK& s = *mPlacePreview;
    s.recorded = false;   // (consumed: a later recordWorld writes its own)
    const VkBuffer cmds = s.cmds[mFrameSlot & 1u].buffer;
    const LLVKPlacePreview::Set& set = *s.set;
    VkPipeline bound = VK_NULL_HANDLE;
    for (uint32_t part = 0; part < LLVKPlacePreview::kParts; ++part)
    {
        const LLVKPlacePreview::Fold& f = s.fold[part];
        const uint32_t first = std::min(set.first[part], s.count);
        const uint32_t n = std::min(set.n[part], s.count - first);
        if (!f.on || !n) continue;
        // The fold into the view: the VS's camera-relative position is (world - pivot); the
        // camera's projection of (target - camera) + linear * that is where the vertex lands.
        const float fold[16] = {f.linear[0], f.linear[1], f.linear[2], 0.f,
                                f.linear[3], f.linear[4], f.linear[5], 0.f,
                                f.linear[6], f.linear[7], f.linear[8], 0.f,
                                f.target[0] - push.cam_time[0], f.target[1] - push.cam_time[1], f.target[2] - push.cam_time[2], 1.f};
        VKDrawPush p = push;
        mul4(selViewProjRel(), fold, p.view_proj);
        p.origin[0] = f.pivot[0]; p.origin[1] = f.pivot[1]; p.origin[2] = f.pivot[2]; p.origin[3] = 0.f;
        const bool ghost = part == LLVKPlacePreview::PART_GHOST;
        for (int pass = 0; pass < PASS_COUNT; ++pass)
        {
            if ((pass == PASS_FLAT) == ghost) continue;   // the ghost: fill + edges; the ring and disc: flat
            const float* colour = pass == PASS_EDGES ? f.edge : f.fill;
            if (colour[3] <= 0.f) continue;
            const VkPipeline pipe = mSelectionWorld ? s.fgDraw[pass] : s.draw[pass];
            if (pipe != bound)
            {
                bindGraphicsPipeline(cmd, pipe);
                bound = pipe;
            }
            std::memcpy(p.water_fog, colour, sizeof(p.water_fog));   // (the colour)
            pushSelectionView(cmd, mDrawLayout, p);
            LLCleanRendererVK::GpuPassScope scope(*this, cmd, "g_place_preview");
            vkCmdDrawIndexedIndirect(cmd, cmds, first * kDrawCmdBytes, n, (uint32_t)kDrawCmdBytes);
        }
    }
}

void LLCleanRendererVK::destroyPlacePreview()
{
    if (!mPlacePreview) return;
    LLCleanPlacePreviewVK& s = *mPlacePreview;
    if (mCtx)
    {
        VkDevice dev = mCtx->device();
        vkDeviceWaitIdle(dev);
        s.destroyPipelines(dev);
        if (s.fixupLayout) vkDestroyPipelineLayout(dev, s.fixupLayout, nullptr);
        for (int r = 0; r < 2; ++r)
        {
            if (s.rows[r].buffer) mCtx->destroyBuffer(s.rows[r]);
            if (s.cmds[r].buffer) mCtx->destroyBuffer(s.cmds[r]);
        }
    }
    delete mPlacePreview;
    mPlacePreview = nullptr;
}
