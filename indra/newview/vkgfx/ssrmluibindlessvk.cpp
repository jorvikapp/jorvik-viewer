// #703 external UI slots. No ownership of world textures or mutable world sets.
#include "linden_common.h"
#include "llcleanrenderervk.h"
#include "vk_ui_texture_host.h"
#include "llrendervk/llrendervk.h"
#include "llrendervkbackend.h"
#include "llrender.h"

#include <algorithm>
#include <new>

LLCleanRendererVK::UITextureLease LLCleanRendererVK::reserveUITexture(VkImageView view, VkSampler sampler, uint64_t bytes) noexcept
{
    // The UI's textures need the renderer's bindless set (made by init), NOT its world pipelines:
    // waiting for mReady held UIRenderer 2's interface back until the world batch compiled (owner
    // log: the classic UI for ~36 s after login on a cold cache). Init done = ready or compiling.
    if (!(mReady || mPipelineJob) || !view || !sampler || !bytes || bytes > uiTextureBudget() || mUITextureBytes > uiTextureBudget() - bytes)
        return {};
    // #1794: a UI image takes NO slot of the world's bindless table. The RmlUi backend samples
    // its own descriptor sets (its own layout, element = its texture index), so the world slot
    // a reservation used to take was never sampled -- yet it came out of the world's slots, and
    // once streaming world textures filled the table every new UI image (font glyph pages
    // among them) was refused: all UI text drew as solid blocks. The lease names the
    // reservation entry instead; the UI's own limits (kUITextureReservations, the byte budget)
    // are unchanged and nothing the world does can refuse it.
    uint32_t index = kUITextureReservations;
    for (uint32_t i = 0; i < kUITextureReservations; ++i)
        if (!mUITextures[i].lease.generation)
        {
            index = i;
            break;
        }
    if (index == kUITextureReservations || mUITextureGeneration == UINT32_MAX)
        return {};
    UITextureReservation* entry = &mUITextures[index];
    entry->lease   = { index, ++mUITextureGeneration };
    entry->info    = { sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    entry->bytes   = bytes;
    entry->lastUse = 0;
    mUITextureBytes += bytes;
    return entry->lease;
}

bool LLCleanRendererVK::pinUITexture(UITextureLease lease, uint64_t serial) noexcept
{
    if (!serial || !lease.generation || lease.slot >= kUITextureReservations)
        return false;
    UITextureReservation& item = mUITextures[lease.slot];
    if (item.lease.generation != lease.generation)
        return false;
    item.lastUse = (std::max)(item.lastUse, serial);
    return true;
}

bool LLCleanRendererVK::releaseUITexture(UITextureLease lease, uint64_t completedSerial) noexcept
{
    if (!lease.generation || lease.slot >= kUITextureReservations)
        return false;
    UITextureReservation& item = mUITextures[lease.slot];
    if (item.lease.generation != lease.generation || item.lastUse > completedSerial)
        return false;
    // (#1794: no world slot to return -- the lease is the reservation entry itself)
    mUITextureBytes -= item.bytes;
    item = {};
    return true;
}

bool LLCleanRendererVK::uiTextureDescriptor(UITextureLease lease, VkDescriptorImageInfo& info) const noexcept
{
    if (!lease.generation || lease.slot >= kUITextureReservations)
        return false;
    const UITextureReservation& item = mUITextures[lease.slot];
    if (item.lease.generation != lease.generation)
        return false;
    info = item.info;
    return true;
}

namespace
{
class WorldUITextureHost final : public VkUITextureHost
{
public:
    LLCleanRendererVK* world = nullptr;
    Lease reserve(VkImageView view, VkSampler sampler, uint64_t bytes) noexcept override
    {
        const auto l = world->reserveUITexture(view, sampler, bytes);
        return { l.slot, l.generation };
    }
    bool pin(Lease l, uint64_t serial) noexcept override { return world->pinUITexture({ l.slot, l.generation }, serial); }
    bool release(Lease l, uint64_t completed) noexcept override { return world->releaseUITexture({ l.slot, l.generation }, completed); }
    bool descriptor(Lease l, VkDescriptorImageInfo& info) const noexcept override
    {
        return world->uiTextureDescriptor({ l.slot, l.generation }, info);
    }
    VkDescriptorSetLayout layout() const noexcept override { return world->uiTextureLayout(); }
    uint32_t              capacity() const noexcept override { return world->uiTextureCapacity(); }
    uint64_t              bytes() const noexcept override { return world->uiTextureBytes(); }
    uint64_t              budget() const noexcept override { return LLCleanRendererVK::uiTextureBudget(); }
    void                  targetExtent(uint32_t w, uint32_t h, uint32_t samples) noexcept override
    {
        LLCleanRendererVK::setUITargetExtent(w, h, samples);
    }
};

// #1013 a pop-out window's backend: the world's slots, its targets' allowance kept apart from the main window's.
constexpr uint32_t kAuxHosts = 16;
uint64_t gAuxTargetBytes[kAuxHosts] = {};

void publishAuxAllowance() noexcept
{
    uint64_t bytes = 0;
    for (uint64_t b : gAuxTargetBytes)
        bytes += b;
    LLCleanRendererVK::setUIAuxTargetBytes(bytes);
}

class AuxUITextureHost final : public VkUITextureHost
{
public:
    WorldUITextureHost world;
    uint32_t           index = 0;
    Lease reserve(VkImageView view, VkSampler sampler, uint64_t bytes) noexcept override { return world.reserve(view, sampler, bytes); }
    bool pin(Lease l, uint64_t serial) noexcept override { return world.pin(l, serial); }
    bool release(Lease l, uint64_t completed) noexcept override { return world.release(l, completed); }
    bool descriptor(Lease l, VkDescriptorImageInfo& info) const noexcept override { return world.descriptor(l, info); }
    VkDescriptorSetLayout layout() const noexcept override { return world.layout(); }
    uint32_t              capacity() const noexcept override { return world.capacity(); }
    uint64_t              bytes() const noexcept override { return world.bytes(); }
    uint64_t              budget() const noexcept override { return world.budget(); }
    void                  targetExtent(uint32_t w, uint32_t h, uint32_t samples) noexcept override
    {
        gAuxTargetBytes[index] = LLCleanRendererVK::uiTargetBytes(w, h, samples); // (its anti-aliased targets too)
        publishAuxAllowance();
    }
};
} // namespace

VkUITextureHost& slWorldUITextureHost(LLCleanRendererVK& world) noexcept
{
    static WorldUITextureHost host;
    host.world = &world;
    return host;
}

VkUITextureHost& slAuxUITextureHost(LLCleanRendererVK& world, uint32_t index) noexcept
{
    static AuxUITextureHost hosts[kAuxHosts];
    AuxUITextureHost& host = hosts[index < kAuxHosts ? index : kAuxHosts - 1];
    host.world.world = &world;
    host.index       = index < kAuxHosts ? index : kAuxHosts - 1;
    return host;
}

void slAuxUITextureHostDone(uint32_t index) noexcept
{
    if (index >= kAuxHosts)
        return;
    gAuxTargetBytes[index] = 0;
    publishAuxAllowance();
}

size_t slUIMarkExternalLayer() noexcept
{
    return gVK.markExternalLayer();
}
size_t slUIBatchCount() noexcept
{
    return gVK.uiBatchCount();
}

bool slUIExternalImage(LLTextureData* data, VkImage& image, VkImageView& view, VkExtent2D& extent, uint32_t& texId) noexcept
{
    auto* backend = dynamic_cast<LLRenderVKBackend*>(LLRender::sBackend);
    if (!data || !backend)
        return false;
    texId = backend->uiTextureId(data);
    return texId && gVK.textureInfo(texId, image, view, extent);
}
