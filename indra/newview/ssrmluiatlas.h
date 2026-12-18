// #703 UI on RmlUi: the skin image atlas and the "llimage" decorator.
//
// Skin images (textures.xml, LLUIImage) are packed on first use into one fixed-size atlas
// texture owned by the RmlUi backend, so the whole classic UI samples a single image and
// nothing is uploaded again unless a new image appears. RCSS draws them with
//     decorator: llimage(<LLUIImage name>);   image-color: <tint>;
// which reproduces LLUIImage::draw (scale-9 borders from the image's scale region,
// borders shrunk when the box is smaller than them). Fixed cost, bounded memory: one
// 2048x2048 RGBA page (16 MB GPU + its 16 MB host mirror); an image that does not fit is
// refused (the caller falls back to the LLView renderer), never an allocation crash.
#pragma once

#include "lluiimage.h"

class LLImageRaw;
#include <RmlUi/Core/Types.h>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class SSRmlUiVK;
class LLViewerTexture;

class SSRmlUiAtlas
{
public:
    ~SSRmlUiAtlas();
    static constexpr uint32_t kSize = 2048;
    static constexpr uint32_t kMaxImage = 256; // larger images are not atlased
    struct Entry
    {
        uint16_t x = 0, y = 0, w = 0, h = 0; // atlas pixels, top-left origin, padding excluded
        LLRectf  scale{ 0.f, 1.f, 1.f, 0.f }; // LLUIImage scale region (normalized, y up)
        bool     ok = false;
    };

    static SSRmlUiAtlas& instance();

    // Install the "llui:atlas" texture source on a backend and register the decorators
    // (after every Rml::Initialise: the instancers live for that RmlUi session, ssrmluisession.h).
    // reset() forgets all packing (the backend went away; its texture with it).
    // forgetDevice() drops the viewer images' Vulkan handles without any RmlUi call (a device
    // loss while RmlUi is poisoned: close() made no reset()).
    void attach(SSRmlUiVK& backend);
    // #1013 A pop-out window's backend (one RmlUi context per target) samples its own copy of the atlas page:
    // the main page's pixels at attach, then every region packed after. The same entries, so the decorators'
    // texture coordinates hold in either. Detach before that backend goes; reset() forgets every mirror.
    bool attachMirror(SSRmlUiVK& backend);
    void detachMirror(SSRmlUiVK& backend);
    void registerDecorator();
    void reset();
    void forgetDevice();

    // The atlas entry for a UI image, packing it on first use. Null: not atlasable (no
    // local file, too large, undecodable, atlas full); the caller must fall back.
    const Entry* find(const LLUIImage* image);
    const Entry* find(const std::string& name);
    bool         canPresent(const LLUIImage* image) { return image && find(image); }
    // #1056 vector icons (classic icons off): the image's vector source rasterised at exactly
    // this pixel size, drawn as one quad. Null: no vector source, or the vector budget is spent
    // (then the bitmap entry is used, as LLUIImage does when its rasterizer fails).
    const Entry* findVector(const LLUIImage* image, uint32_t pixelW, uint32_t pixelH);

    uint32_t usedPixels() const { return mUsed; }
    SSRmlUiVK* backend() const { return mBackend; }
    // "llext:" texture sources (viewer textures, ssrmluiclassic) are resolved by this.
    using ExternalSource = std::function<Rml::TextureHandle(SSRmlUiVK&, Rml::Vector2i&, const std::string&)>;
    void setExternalSource(ExternalSource source) { mExternal = std::move(source); }
    // A source for the "llext:" names under one prefix ("llext:camshot/"), asked before the
    // default one; an empty source removes it.
    void setExternalSource(const std::string& prefix, ExternalSource source);
    // Existing resident viewer images, sampled in place by classic and native UI.
    // Fixed 128-entry shared lease pool; no second pixel copy or upload route.
    std::string viewerImageSource(LLViewerTexture* texture, F32 area, Rml::Vector2i* dimensions = nullptr);
    void forgetViewerImageSource(const std::string& source);
    // Lets go of `texture` wherever it is held (shown or still uploading): for a texture whose owner deletes it
    // itself (the model uploader's preview), so the last reference never ends here.
    void forgetViewerTexture(const LLViewerTexture* texture);
    bool touchViewerImageSource(const std::string& source, F32 area);
    bool syncViewerImages(); // validate/touch once per frame, before either UI captures
    bool viewerImagesChanged() const; // O(1) read of syncViewerImages()'s result for this frame
    uint32_t refused() const { return mRefused; }

private:
    SSRmlUiAtlas();
    struct ViewerImages;
    std::unique_ptr<ViewerImages> mViewerImages;
    bool pack(uint32_t w, uint32_t h, uint32_t& x, uint32_t& y);
    // Pack LLImageRaw pixels (bottom-up rows, 1-4 components) premultiplied, edges extruded.
    bool place(const LLImageRaw& raw, Entry& entry);
    static constexpr uint32_t kVectorBudget = kSize * kSize / 4; // atlas pixels for rasters
    static constexpr uint32_t kVectorSizesPerImage = 16;
    uint32_t                  mVectorUsed = 0;
    std::unordered_map<std::string, uint32_t> mVectorSizes; // image -> sizes rasterised

    // The named texture sources ("llui:atlas", "llext:...") for any backend: the main one's page or a mirror's.
    Rml::TextureHandle source(SSRmlUiVK& vk, Rml::Vector2i& size, const Rml::String& name);
    // A region just packed into the main page, written to every mirror too.
    void mirrorRegion(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint8_t* rgba, uint32_t strideBytes);

    SSRmlUiVK*         mBackend = nullptr;
    struct Mirror
    {
        SSRmlUiVK*         backend = nullptr;
        Rml::TextureHandle texture = 0;
    };
    std::vector<Mirror> mMirrors; // at most one per pop-out window (16)
    ExternalSource     mExternal;
    std::vector<std::pair<std::string, ExternalSource>> mPrefixed;
    Rml::TextureHandle mTexture = 0;
    struct Shelf
    {
        uint32_t y = 0, h = 0, x = 0;
    };
    std::vector<Shelf>                     mShelves;
    uint32_t                               mNextY = 0, mUsed = 0, mRefused = 0;
    std::unordered_map<std::string, Entry> mEntries; // by LLUIImage name; failures cached too
};

// A picture that changes in place (an animated chat image's frames, ssnewuiimagepreview.cpp and the chat cards): the
// resident viewer image shown now, and the ones it replaced, whose leases go only once a capture has drawn what replaced
// them (retireDrawn in a later frame: one replaced this frame may still be on an element until its window's sync). Three
// leases at most, whatever the frame count. The owner releases it (release()); nothing happens at destruction, so a
// static one never reaches a gone atlas.
class SSRmlUiFrameLease
{
public:
    // Each sync before anything new is shown: the pictures replaced in an earlier frame have been drawn over; their
    // leases go.
    void retireDrawn();
    // `texture` as the picture now: true when the source changed. Asked again for the same texture, its lease is only
    // touched every kTouch seconds (`force`: at once, after the atlas changed). A texture not on the GPU yet changes
    // nothing: the picture shown stays until it is.
    bool show(LLViewerTexture* texture, F32 area, F64 now, bool force = false);
    // Shows nothing any more: the current picture is replaced (its lease goes at the next retireDrawn).
    void hide();
    // Every lease at once (the owner goes; nothing shows it any more).
    void release();
    const std::string& source() const { return mSource; }

private:
    void retire(std::string source); // replaced now: its lease goes at a retireDrawn in a later frame
    static constexpr F64 kTouch = 0.5; // the atlas forgets a lease unused for 30 s
    struct Retired
    {
        std::string source;
        U32         frame = 0; // when it was replaced (LLFrameTimer's frame count)
    };
    std::string            mSource;
    Retired                mRetire[2]; // (the first replaced in a frame may have been captured; any later one not)
    const LLViewerTexture* mTexture   = nullptr; // (identity only: the lease holds the texture)
    F64                    mNextTouch = 0.0;
};
