/**
 * @file llvkchainchannels.h
 * @brief A texture's channel count when a GPU-ready cache (tier 2) chain stands in for its decode,
 *        and the late-alpha re-route of the faces that use it.
 *
 * Face alpha routing (llvovolume.cpp classifyCleanFace, via LLPipeline::getPoolTypeFromTE) reads the
 * texture's component count: 2 / 4 = has alpha -> alpha pool (blend, or mask after the auto-mask
 * analysis); 0 / 1 / 3 -> opaque. Before f2d2f206ad that count always came from LL's decode (LL decoded
 * every texture at a coarse level first, also when the GPU image came from a chain). Since then a
 * texture whose chain covers its demand is never decoded (setVKChainHold): its count stayed 0 for as
 * long as the hold lasted, so a plain alpha texture's faces were routed OPAQUE while the GPU image
 * (from the chain) did carry the alpha -- the texture's hidden RGB showed as a solid card. The chain
 * header knows the channels it represents (LLGpuTexHeader::comps); this is the rule for lending them
 * to the texture, and for refusing a chain that would drop an alpha a decode has shown.
 *
 * Pure (no viewer dependencies): the scripts/check fixture test_vk_chain_channels.cpp covers it.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLVKCHAINCHANNELS_H
#define LL_LLVKCHAINCHANNELS_H

#include <cstdint>

namespace LLVKChainChannels
{
    inline bool valid(int comps) { return comps >= 1 && comps <= 4; }
    inline bool hasAlpha(int comps) { return comps == 2 || comps == 4; }

    // The texture's channel count after a chain claiming `chain` channels stands in for its decode.
    // A count from a decode is authoritative and never replaced; an unknown count (0) or one lent by
    // an earlier chain takes the chain's. An invalid chain count changes nothing.
    inline int adopt(int current, bool current_from_decode, int chain)
    {
        if (current_from_decode && valid(current)) return current;
        return valid(chain) ? chain : current;
    }

    // A chain may serve a texture only if it keeps every channel the texture is known to have: a
    // 1 / 3-channel chain (BC1 / opaque) for a texture whose decode has alpha would draw it as an
    // opaque card. known = the decoded count (0 = none known: the chain's own count is all there is).
    inline bool chainKeepsAlpha(int known, int chain)
    {
        return !(hasAlpha(known) && !hasAlpha(chain));
    }

    // LL's decode may be skipped for a chain only while the texture has a channel count: routing
    // reads it, and nothing but the decode or the chain gives one.
    inline bool holdAllowed(int comps) { return valid(comps); }

    // What a face's alpha route was decided on (llvovolume.cpp registerCleanFace), kept on the face.
    enum : uint8_t { BUCKET_OPAQUE = 0, BUCKET_MASK = 1, BUCKET_BLEND = 2, BUCKET_NONE = 0xFF };
    struct FaceAlpha
    {
        uint64_t tex = 0;          // the judged texture's id digest (0 = none)
        int8_t   comps = -1;       // its component count
        int8_t   mask = -1;        // LL's strict alpha-mask bit
        int8_t   gclass = -2;      // the auto-mask gradient class (-1 = not analysed)
        uint8_t  bucket = BUCKET_NONE;
    };
    inline uint8_t bucketOf(bool blend, bool mask) { return blend ? BUCKET_BLEND : mask ? BUCKET_MASK : BUCKET_OPAQUE; }
    inline const char* bucketName(uint8_t b)
    {
        return b == BUCKET_BLEND ? "BLEND" : b == BUCKET_MASK ? "MASK" : b == BUCKET_OPAQUE ? "OPAQUE" : "none";
    }

    // The face changed bucket because its (same) texture's alpha facts arrived or changed: not a new
    // texture, not a first ingest, not a TE / material change that left the texture facts alone.
    inline bool lateAlphaReroute(const FaceAlpha& prev, const FaceAlpha& cur)
    {
        if (prev.bucket == BUCKET_NONE || cur.tex == 0 || prev.tex != cur.tex || prev.bucket == cur.bucket) return false;
        return prev.comps != cur.comps || prev.mask != cur.mask || prev.gclass != cur.gclass;
    }

    // At most `max_lines` lines per `window` seconds; the lines held back are reported with the
    // first line of a later window (suppressed_out).
    struct RateLimit
    {
        double   start = -1.e30;
        uint32_t lines = 0, held = 0;
        bool allow(double now, double window, uint32_t max_lines, uint32_t& suppressed_out)
        {
            suppressed_out = 0;
            if (now - start >= window) { start = now; lines = 0; }
            if (lines >= max_lines) { ++held; return false; }
            ++lines;
            suppressed_out = held;
            held = 0;
            return true;
        }
    };
}

#endif // LL_LLVKCHAINCHANNELS_H
