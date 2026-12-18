"""Split transparency (RenderVKBlendSplit): setting 0 untouched, the blend shader free of the forward lighting.

RenderVKBlendSplit lights every static alpha-blend layer from a translucency lighting volume and the front layer once
per pixel (llcleanblendsplitvk.h, clean_bs_common.glsl). Its point is a SMALL blend shader -- the compile-size win
(the forward lit blend FS is ~0.73M / ~0.98M SPIR-V words and OOMs some AMD drivers, #1678) and a fixed lighting
cost whatever the layer depth. This check:
  1. compiles the split blend variants exactly as regen_world_spv.py does (glslc -O) and reads the SPIR-V: no
     RayQuery capability / ray-query instruction, and none of the forward lighting's bindings survive -- the local
     light records / cluster lists (draw set 0 bindings 3-5), the probes (10-14), the RT forward reflection (48), the
     GI state (53);
  2. keeps setting 0 the old pipelines: every pre-existing variant of the files the split touched preprocesses
     without any of its code (glslc -E: no split identifier), and the split variants are appended after every
     existing entry (RT_DIAG_K is the table index: an insertion renumbers every RT kernel);
  3. there is no off switch (RenderVKBlendSplit is gone, #1678).
"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

NAME = "blend-split"
STAGE = "source"
DESCRIPTION = "split transparency: no ray query / light loop / probe walk / GI read in its blend FS; setting 0 untouched"
GUARDS = ("The split blend shader growing the forward lighting back (its compile size and per-layer cost), an old "
          "pipeline changed by the split's code, a renumbered RT kernel table, the removed off switch returning.")

BLEND_VARIANTS = ("kWorldFragBsBlendSpv", "kWorldFragBsBlendMbSpv")
SPLIT_VARIANTS = BLEND_VARIANTS + ("kWorldFragBsFrontSpv", "kWorldBsVolumeSpv", "kWorldBsVolumeRtSpv", "kWorldBsDebugSpv")
# (the follow-up's variants: appended after the combined denoiser's block -- the last entries of the table)
FOLLOWUP_VARIANTS = ("kWorldFragBsPickSpv",)
LEAN_BS_VARIANTS = ("kWorldFragBsFrontLeanSpv", "kWorldFragBsPickLeanSpv",
                    "kWorldFragBsPickRigSpv", "kWorldFragBsPickRigLeanSpv",
                    "kWorldFragBsBlendMbLeanSpv", "kWorldFragBsBlendMb4LeanSpv",
                    "kWorldFragBsPickFbLeanSpv", "kWorldFragBsPickRigFbLeanSpv",
                    "kWorldFragBsBlendAvLeanSpv")
# STAGE C IS THE UNIFIED 2-PASS AUXILIARY DEFERRED SPLIT (clean_deferred_light.comp AuxBase + AuxLocal with
# DEFER_FLAG_XLU): no module of its own (the 505k / 711k-word fullscreen FS and the 575 KB deferred uber kernel
# are both gone), and the shared AuxBase / AuxLocal kernels must stay within these ceilings.
AUX_BASE_VARIANT = "kWorldDeferAuxBaseSpv"
AUX_BASE_MAX_WORDS = 145000
AUX_LOCAL_VARIANT = "kWorldDeferAuxLocalSpv"
AUX_LOCAL_MAX_WORDS = 45000
GONE = ("kWorldBsLightSpv", "kWorldBsLightRtSpv", "kWorldDeferredLightSpv")
# (set, binding) of the forward lighting's data: local lights / clusters, probes, the RT forward reflection, GI state
DENY = {(0, 3): "local light records", (0, 4): "light cluster counts", (0, 5): "light cluster lists",
        (0, 10): "probe records", (0, 11): "probe cluster counts", (0, 12): "probe cluster lists",
        (0, 13): "probe radiance cubes", (0, 14): "probe irradiance cubes", (0, 48): "RT forward reflection",
        (0, 53): "GI state"}
# identifiers only the split's code has (a pre-existing variant's preprocessed text must name none of them)
MARKERS = ("BsParamsBlock", "bsShade(", "bsFrontMain(", "bsPickMain(", "uBsKey", "bsVolumeLight(", "bsTailApply(")


def _spirv_problems(words):
    """Ray-query capability / instructions and denied bindings in a SPIR-V module."""
    out = []
    if len(words) < 5 or words[0] != 0x07230203:
        return ["not a SPIR-V module"]
    i = 5
    sets, binds = {}, {}
    while i < len(words):
        wc, op = words[i] >> 16, words[i] & 0xFFFF
        if wc == 0:
            return out + ["malformed instruction stream"]
        if op == 17 and words[i + 1] == 4472:   # OpCapability RayQueryKHR
            out.append("RayQueryKHR capability")
        if 4472 <= op <= 4479 or 6016 <= op <= 6031:   # OpRayQuery*
            out.append("a ray-query instruction (opcode %d)" % op)
        if op == 71 and wc >= 4:   # OpDecorate target decoration literal
            if words[i + 2] == 34: sets[words[i + 1]] = words[i + 3]    # DescriptorSet
            if words[i + 2] == 33: binds[words[i + 1]] = words[i + 3]   # Binding
        i += wc
    for v, b in binds.items():
        key = (sets.get(v, -1), b)
        if key in DENY:
            out.append("set %d binding %d (%s)" % (key[0], key[1], DENY[key]))
    return sorted(set(out))


def run(ctx, result):
    bad = []

    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    # (#1678) the split is THE static alpha path: no switch back to the forward-lit sorted path
    if "<key>RenderVKBlendSplit</key>" in read("indra/newview/app_settings/settings.xml") \
            or '"RenderVKBlendSplit"' in read("indra/newview/vkgfx/llcleanrenderervk.cpp"):
        bad.append("RenderVKBlendSplit is back: the split has no off switch (it selected the forward-lit sorted path)")

    # 2a. the split variants appended after every existing entry
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    names = [e[2] for e in regen.SHADERS]
    idx = {n: i for i, n in enumerate(names)}
    # (occ-wave B4) the fused MAT + REQ + later appended world shaders sit after the miss-sky block, LAST (RT_DIAG_K of everything before stays)
    post = ["kWorldHitMatReqSpv", "kWorldUpscaleSpatialSpv", "kWorldWaterCullSpv",
            "kWorldBsFrontScanSpv", "kWorldBsColFarSpv", "kWorldMbCutoffHalfFragSpv",
            "kWorldVertShadowSpv", "kWorldVertShadowMaskSpv",
            "kWorldRiggedVertShadowSpv", "kWorldRiggedVertShadowMaskSpv",
            "kWorldCullPhase0Spv", "kWorldCullPhase1Spv", "kWorldCullPhase2Spv",
            "kWorldWeatherGbufSpv", "kWorldFragGbufWxSpv", "kWorldFragGbufNtWxSpv",
            "kWorldFragGbufBlendWxSpv", "kWorldFragGbufClusterWxSpv",
            "kWorldFragGbufRezFxSpv", "kWorldFragGbufNtRezFxSpv", "kWorldFragGbufBlendRezFxSpv",
            "kWorldPrepassMaskRezFxFragSpv", "kWorldPrepassBlendRezFxFragSpv",
            "kWorldPrepassMotionOnlyMaskRezFxFragSpv", "kWorldPrepassMotionOnlyBlendRezFxFragSpv",
            "kWorldVertMotionOpaqueSpv", "kWorldVertDepthNoRezFxSpv",
            "kWorldPrepassMotionOnlyRtFragSpv",
            "kWorldStaticMotionSpv", "kWorldStaticMotionRg16fSpv",
            "kWorldVertDepthMaskNoRezFxSpv", "kWorldVertGbufRezFxSpv",
            "kWorldVertGbufSkipTerrRezFxSpv", "kWorldVertMotionRezFxSpv",
            "kWorldBloomDownSpv", "kWorldTonemapLeanFragSpv", "kWorldUpscaleSpatialLdrSpv",
            "kWorldSkyMirrorFragSpv",
            "kWorldMbTileScanSpv", "kWorldMbTileVertSpv", "kWorldMbTileHalfVertSpv",
            "kWorldHitMatReqGiSpv", "kWorldHitLightGiSpv",
            "kWorldDeferAuxBaseSpv", "kWorldDeferAuxLocalSpv",
            "kWorldDeferVisWalkGiSpv", "kWorldVolCloudAerialSpv",
            "kWorldFragGbufNtOpaqueSpv", "kWorldVertGbufSkipTerrWxSpv",
            "kWorldDeferVisWalkGiReuseSpv", "kWorldDeferVisWalkRtSpv",
            "kWorldFragBsFrontLeanSpv", "kWorldFragBsPickLeanSpv", "kWorldSkyLeanFragSpv",
            "kWorldBsDepthSeedSpv",
            "kWorldVertMbMomentsSpv", "kWorldRiggedVertMbMomentsSpv",
            "kWorldMbDepthPushFragSpv", "kWorldMbShadeClearFragSpv",
            "kWorldAlphaCullSplitSpv", "kWorldFgDilateSpv",
            "kWorldBsPickScanSpv", "kWorldBsPickCompactSpv",
            "kWorldVertBsPickSpv", "kWorldVertBsPickLeanSpv",
            "kWorldRiggedVertBsPickSpv", "kWorldRiggedVertBsPickLeanSpv",
            "kWorldFragBsPickRigSpv", "kWorldFragBsPickRigLeanSpv",
            "kWorldVertGbufFrontLeanSpv", "kWorldRiggedVertGbufLeanSpv",
            "kWorldBsVolOccSpv", "kWorldBsVolCompactSpv",
            "kWorldBsVolumeCompSpv", "kWorldBsVolumeCompRtSpv",
            "kWorldHitLayerLightSpv",
            "kWorldMbAvDepthMergeFragSpv", "kWorldMbVisFilterSpv",
            "kWorldMbCutoff4FragSpv", "kWorldMbCutoffHalf4FragSpv",
            "kWorldVertMbMomentsNoRezFxSpv", "kWorldRiggedVertMbMomentsNoRezFxSpv",
            "kWorldFragMbMomentsLeanSpv", "kWorldFragMbMoments4LeanSpv",
            "kWorldVertMbWorldNoRezFxSpv", "kWorldRiggedVertBsMbSpv",
            "kWorldRiggedVertBsMbNoRezFxSpv", "kWorldFragBsBlendMbLeanSpv",
            "kWorldFragBsBlendMb4LeanSpv", "kWorldRiggedVertDepthMaskNoRezFxSpv",
            "kWorldVertTermTriSpv", "kWorldRiggedVertTermTriSpv",
            "kWorldVertGbufLeanSpv", "kWorldRiggedVertMotionOpaqueSpv",
            "kWorldRiggedVertMotionRezFxSpv",
            "kWorldAvAlphaPrepSpv",
            "kWorldVertBsPickFbLeanSpv", "kWorldRiggedVertBsPickFbLeanSpv",
            "kWorldFragBsPickFbLeanSpv", "kWorldFragBsPickRigFbLeanSpv",
            "kWorldFragBsBlendAvLeanSpv",
            "kWorldRiggedVertMbMomentsAvSpv", "kWorldRiggedVertMbMomentsAvNoRezFxSpv",
            "kWorldFragMbMomentsAvSpv", "kWorldFragMbMomentsAvLeanSpv",
            "kWorldFragMbMoments4AvLeanSpv",
            "kWorldRtInstancesPrepareSpv"]
    if names[-len(post):] == post:
        names = names[:-len(post)]
    elif "kWorldHitMatReqSpv" in idx:
        bad.append("kWorldHitMatReqSpv / kWorldUpscaleSpatialSpv / kWorldWaterCullSpv / Pass-2 / Shadow-VS helper shaders must be the LAST entries of regen_world_spv.py (after the miss-sky block)")
    # (#1713) the miss-sky table's bake (miss-sky-lut) is appended after the frozen tail
    if names[-1:] == ["kWorldMissSkyLutSpv"]:
        names = names[:-1]
    for n in GONE:
        if n in idx:
            bad.append(n + " is built again: stage C is the deferred uber kernel (DEFER_FLAG_XLU), no fullscreen FS of its own")
    # (#1678 round 8) the shared hit wavefront's ray path follows the frozen follow-up entries, preserving every existing
    # RT_DIAG_K / compiler cache key. Only this explicit ordered tail is allowed.
    tail = list(FOLLOWUP_VARIANTS) + ["kWorldHitReqSpv", "kWorldHitLayersSpv", "kWorldDeferVisWalkSpv"]
    if names[-len(tail):] != tail:
        bad.append("the follow-up's variants (" + ", ".join(FOLLOWUP_VARIANTS) + ") and then the shared hit ray path "
                   "(REQ, LAYERS, DeferVisWalk) must be the last entries of regen_world_spv.py")
    missing = [n for n in SPLIT_VARIANTS if n not in idx]
    if missing:
        bad.append("regen_world_spv.py builds no " + ", ".join(missing))
    else:
        first = min(idx[n] for n in SPLIT_VARIANTS)
        last = max(idx[n] for n in SPLIT_VARIANTS)
        # (one contiguous block; a LATER block appended after it -- RenderVKDenoiseCombined's -- renumbers nothing)
        if any(n not in SPLIT_VARIANTS for n in names[first:last + 1]):
            bad.append("the split variants must be one block appended at the end of regen_world_spv.py (RT_DIAG_K renumbering)")
        for n in BLEND_VARIANTS:
            e = regen.SHADERS[idx[n]]
            if "-DCLEAN_PROJ_SHADOW_RAYQUERY" in (e[3] if len(e) > 3 else ()):
                bad.append(n + " must not be built with ray queries")

    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if not glslc:
        for b in bad: result.fail(b)
        if not bad:
            result.warn("no glslc: the SPIR-V / preprocessed checks not run")
            result.summary = "table order only (no glslc)"
        return

    # 1. the blend variants' SPIR-V
    def compile_one(n):
        path, stage, flags = regen.variant(regen.SHADERS[idx[n]])
        with tempfile.TemporaryDirectory() as td:
            out = os.path.join(td, "o.spv")
            r = subprocess.run([glslc, "--target-env=vulkan1.3", "-O", "-fshader-stage=" + stage, *flags, path, "-o", out],
                               capture_output=True, text=True)
            if r.returncode:
                return n, None, r.stderr[:2000]
            with open(out, "rb") as f:
                data = f.read()
        return n, list(struct.unpack("<%dI" % (len(data) // 4), data)), None

    # 2b. every pre-existing variant of a file the split touched: none of its code
    touched = ("clean_draw.frag", "clean_oit_resolve.frag", "clean_water.frag")
    old = [e for e in regen.SHADERS if e[0] in touched and e[2] not in SPLIT_VARIANTS + FOLLOWUP_VARIANTS + LEAN_BS_VARIANTS]

    def pre(e):
        path, stage, flags = regen.variant(e)
        r = subprocess.run([glslc, "-E", "-fshader-stage=" + stage, "--target-env=vulkan1.3",
                            *[f for f in flags if f.startswith(("-D", "-I"))], path], capture_output=True, text=True)
        if r.returncode:
            return e[2], ["glslc -E failed: " + r.stderr[:500]]
        return e[2], [m for m in MARKERS if m in r.stdout]

    with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
        comp = list(ex.map(compile_one, [n for n in BLEND_VARIANTS + (AUX_BASE_VARIANT, AUX_LOCAL_VARIANT) if n in idx]))
        pres = list(ex.map(pre, old))
    sizes = []
    for n, words, err in comp:
        if words is None:
            bad.append("%s does not compile:\n%s" % (n, err)); continue
        sizes.append("%s %dk words" % (n, len(words) // 1000))
        if n == AUX_BASE_VARIANT:
            if len(words) > AUX_BASE_MAX_WORDS:
                bad.append("%s is %d words (> %d): AuxBase grew past its ceiling" % (n, len(words), AUX_BASE_MAX_WORDS))
            continue
        if n == AUX_LOCAL_VARIANT:
            if len(words) > AUX_LOCAL_MAX_WORDS:
                bad.append("%s is %d words (> %d): AuxLocal grew past its ceiling" % (n, len(words), AUX_LOCAL_MAX_WORDS))
            continue
        for p in _spirv_problems(words):
            bad.append("%s: %s -- the split blend shader must not carry the forward lighting" % (n, p))
    for n, hits in pres:
        if hits:
            bad.append("%s (a pre-existing variant) contains the split's code: %s" % (n, ", ".join(hits)))
    for b in bad: result.fail(b)
    if not bad:
        result.summary = "blend FS free of the forward lighting (%s); %d old variants untouched" % (
            ", ".join(sizes), len(old))
