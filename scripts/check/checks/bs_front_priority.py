"""Split transparency's front layer: the alpha threshold is a PRIORITY, not a gate (clean_bs_common.glsl THE FRONT PRIORITY).

The owner saw a hard contour on a soft avatar blush (one alpha-blend layer over skin) exactly where its alpha crossed
RenderVKBlendSplitFrontAlpha (0.35): inside, the layer was the front layer (stage C, the full deferred lighting);
outside, nothing qualified and it was lit from the coarse volume -- two lightings meeting at an alpha contour. Moving the
setting moved the edge. The fix: per pixel the front layer is the nearest QUALIFYING layer when there is one, else the
nearest layer at all (the sorted pass's floor). Stage B draws its lists twice per pass, the fallback class at the
viewport depth range [0, 2^-64] so every qualifying key beats every fallback key under the pick's reversed-Z GREATER, and
B2 repeats the same two draws so its EQUAL matches bit for bit. The pick depth is therefore a key: B2 writes the true
depth to F5, which every reader takes. This check keeps the constants honest: the fallback range is an exact power of two below the class split, the
floor is no gate, and the C++ and GLSL constants agree.
"""
import re
import struct

NAME = "bs-front-priority"
STAGE = "source"
DESCRIPTION = "split front layer priority range: exact power-of-two fallback key range, C++ / GLSL constants agree"
GUARDS = ("The fallback pick-key range drifting between C++ and GLSL or losing its exact power-of-two scale (the "
          "avatar blush contour where a soft blend layer's alpha crossed the front threshold).")

SH = "indra/vkclean/shaders/"
VK = "indra/newview/vkgfx/"


def f32(x):
    return struct.unpack("<f", struct.pack("<f", x))[0]


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    bad = []
    com = read(SH + "clean_bs_common.glsl")
    hdr = read(VK + "llcleanblendsplitvk.h")

    # 2a. the constants: an exact power-of-two fallback range far below the class split, the same on both sides
    consts = {}
    for name in ("BS_FB_DEPTH_SCALE", "BS_FB_DEPTH_UNSCALE", "BS_FB_CLASS_MAX", "BS_FRONT_FLOOR"):
        m = re.search(r"const float %s\s*=\s*([^;]+);" % name, com)
        if not m:
            bad.append("clean_bs_common.glsl: %s is missing" % name)
            continue
        txt = m.group(1).strip()
        consts[name] = 1.0 / 255.0 if txt == "1.0 / 255.0" else float(txt)
    if len(consts) == 4:
        if f32(consts["BS_FB_DEPTH_SCALE"]) != 2.0 ** -64:
            bad.append("BS_FB_DEPTH_SCALE is not exactly 2^-64 as a float (the fallback key must be an exact scale)")
        if f32(consts["BS_FB_DEPTH_UNSCALE"]) != 2.0 ** 64:
            bad.append("BS_FB_DEPTH_UNSCALE is not exactly 2^64")
        cls = f32(consts["BS_FB_CLASS_MAX"])
        # every fallback key (<= 2^-64) must sit below the split, and the split far below any real reversed-Z depth:
        # near / view depth stays above it out to near x 2^32 metres (>4e8 m at a 0.1 m near plane)
        if not (2.0 ** -64 < cls <= 2.0 ** -32):
            bad.append("BS_FB_CLASS_MAX must lie in (2^-64, 2^-32]: the class split between the fallback and qualifying keys")
        if consts["BS_FRONT_FLOOR"] > 2.0 / 255.0:
            bad.append("BS_FRONT_FLOOR is above the sorted pass's transparent-texel floor: a gate again")
    if "static constexpr float kFallbackDepthMax = 0x1p-64f;" not in hdr:
        bad.append("llcleanblendsplitvk.h: kFallbackDepthMax must be 0x1p-64f (clean_bs_common.glsl BS_FB_DEPTH_SCALE)")

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "fallback class keyed at [0, 2^-64] below the 2^-32 split; C++ and GLSL constants agree"
