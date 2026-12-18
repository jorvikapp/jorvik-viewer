// Fixture for indra/llrender/llvkchainchannels.h (check: vk-chain-channels). A texture whose
// GPU-ready chain stands in for LL's decode must get the chain's channel count (face alpha
// routing reads it: 0 components routed alpha textures opaque -- solid cards showing the hidden
// RGB), a decode's count is never replaced, a chain that drops a decoded alpha is refused, and a
// face that changes bucket because its texture's alpha arrived late is recognised.
#include "llvkchainchannels.h"

#include <cstdio>

static int sFailures = 0;
static void require(bool ok, const char* what)
{
    if (!ok) { std::printf("FAIL: %s\n", what); ++sFailures; }
}

int main()
{
    using namespace LLVKChainChannels;
    // ---- adopt ----
    require(adopt(0, false, 4) == 4, "an undecoded texture takes the chain's 4 channels");
    require(adopt(0, false, 3) == 3, "an undecoded texture takes the chain's 3 channels");
    require(adopt(0, false, 0) == 0, "an unknown chain count leaves the texture unknown");
    require(adopt(0, false, 7) == 0, "an invalid chain count changes nothing");
    require(adopt(4, true, 3) == 4, "a decode's count is never replaced by a chain's");
    require(adopt(3, true, 4) == 3, "a decode's count is never replaced, also upward");
    require(adopt(3, false, 4) == 4, "a count lent by an earlier chain follows the chain now serving");
    // ---- channel check before serving ----
    require(!chainKeepsAlpha(4, 3), "a 3-channel chain for a decoded RGBA texture is refused");
    require(!chainKeepsAlpha(2, 1), "a 1-channel chain for a decoded luminance-alpha texture is refused");
    require(chainKeepsAlpha(4, 4), "same channels serve");
    require(chainKeepsAlpha(3, 4), "a chain with more channels than the decode serves");
    require(chainKeepsAlpha(0, 3), "no decode known: the chain's own count stands");
    require(chainKeepsAlpha(0, 4), "no decode known: an alpha chain serves");
    // ---- the decode may be skipped only with a channel count ----
    require(!holdAllowed(0), "no channel count, no hold (the decode gives one)");
    for (int c = 1; c <= 4; ++c) require(holdAllowed(c), "any real channel count allows the hold");
    // ---- the hold scenario end to end: undecoded, chain lends 4 -> routing sees alpha ----
    {
        int comps = 0;
        bool from_decode = false;
        require(!hasAlpha(comps), "before: an undecoded texture reads as no alpha (the bug's opaque route)");
        comps = adopt(comps, from_decode, 4);
        require(hasAlpha(comps) && holdAllowed(comps), "after the chain serves: alpha, and the hold may skip the decode");
        // the decode lands later with 4: authoritative, unchanged
        comps = 4; from_decode = true;
        require(adopt(comps, from_decode, 3) == 4, "a later chain can't take the decoded alpha away");
    }
    // ---- late alpha re-route ----
    {
        FaceAlpha a; a.tex = 42; a.comps = 0; a.mask = 0; a.gclass = -1; a.bucket = BUCKET_OPAQUE;
        FaceAlpha b = a; b.comps = 4; b.bucket = BUCKET_BLEND;
        require(lateAlphaReroute(a, b), "same texture, components 0 -> 4, opaque -> blend: a late re-route");
        FaceAlpha c = b; c.mask = 1; c.bucket = BUCKET_MASK;
        require(lateAlphaReroute(b, c), "the strict mask arriving demotes blend -> mask: a late re-route");
        FaceAlpha d = b; d.gclass = 1; d.bucket = BUCKET_MASK;
        require(lateAlphaReroute(b, d), "the gradient class arriving: a late re-route");
        FaceAlpha e = b; e.tex = 43;
        require(!lateAlphaReroute(a, e), "another texture is not a late alpha");
        FaceAlpha f = a; f.bucket = BUCKET_BLEND;
        require(!lateAlphaReroute(a, f), "a bucket change with the same facts (TE / material) is not a late alpha");
        FaceAlpha g = b; g.bucket = BUCKET_OPAQUE;
        require(!lateAlphaReroute(a, g), "facts changed but the bucket did not: nothing to log");
        FaceAlpha first;   // never ingested
        require(!lateAlphaReroute(first, b), "a first ingest is not a re-route");
        FaceAlpha none = b; none.tex = 0;
        FaceAlpha none2 = none; none2.comps = 3; none2.bucket = BUCKET_OPAQUE;
        require(!lateAlphaReroute(none, none2), "no texture: nothing to attribute");
        require(bucketOf(true, true) == BUCKET_BLEND && bucketOf(false, true) == BUCKET_MASK
                && bucketOf(false, false) == BUCKET_OPAQUE, "bucket order: blend over mask over opaque");
    }
    // ---- rate limit ----
    {
        RateLimit rl;
        uint32_t held = 0, printed = 0;
        for (int i = 0; i < 100; ++i) if (rl.allow(10.0 + i * 0.1, 60.0, 10u, held)) ++printed;
        require(printed == 10, "at most 10 lines per window");
        require(rl.allow(71.0, 60.0, 10u, held) && held == 90, "the next window's first line reports the 90 held back");
        require(rl.allow(71.5, 60.0, 10u, held) && held == 0, "held is reported once");
    }
    if (sFailures) { std::printf("%d failure(s)\n", sFailures); return 1; }
    std::printf("ok\n");
    return 0;
}
