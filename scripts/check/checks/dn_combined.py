"""Guards for THE COMBINED DENOISER (RenderVKDenoiseCombined, live A/B; #1670 / #1671).

With the setting on, one shared surface stage (pass 15's CLEAN_DN_SURF kernel) writes every render pixel's guides once
per frame and the projector / GI denoisers take THE COMBINED LAYOUT through their own pass variants (-DDN_COMBINED).
With it off (the default) the legacy variants run, and they must be exactly the old code: none of the combined
layout's bindings or helpers may reach them.

The check preprocesses every legacy denoiser variant with its own regen_world_spv.py flags (glslc -E: every #if
resolved, comments gone) and fails when one carries a combined name; the combined twins are preprocessed too and must
carry them (else the scan is blind). And the combined block is appended after the split transparency's last variant
(the RT_DIAG_K each variant is built with: an insertion would renumber -- and change the SPIR-V of -- every kernel after).
"""
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

NAME = "dn-combined"
STAGE = "source"
DESCRIPTION = "RenderVKDenoiseCombined off = the legacy denoiser variants with no combined code; the combined block appended last"
GUARDS = ("The combined denoiser A/B: a legacy (setting-off) denoiser pass compiling a combined binding or helper, or the "
          "combined variants inserted mid-manifest (renumbering every RT kernel after them).")

LEGACY = ("kWorldDnTemporalSpv", "kWorldDnAtrousSpv", "kWorldDnTemporalGiSpv", "kWorldDnAtrousGiSpv", "kWorldDnNoiseSpv")
COMBINED = ("kWorldDnTemporalCombSpv", "kWorldDnAtrousCombSpv", "kWorldDnTemporalGiCombSpv", "kWorldDnAtrousGiCombSpv",
            "kWorldDnNoiseCombSpv")
NAMES = re.compile(r"\b(uDnSurf|uDnSunAge|dnCSplitLoad|dnCSplitStore|dnGeomC|dnGuidePx|dnSurfViewZ|dnSurfGrad"
                   r"|dnSunAgeImg|dnSplitImg|dnSplitWide|dnSplitAgeStoreC)\b")
LAST_BEFORE = "kWorldBsDebugSpv"   # (the split transparency's last variant: the combined block follows it)


def _diag_k(regen, entry):
    for f in regen.variant(entry)[2]:
        m = re.fullmatch(r"-DRT_DIAG_K=(\d+)u", f)
        if m:
            return int(m.group(1))
    return None


def run(ctx, result):
    sys.path.insert(0, ctx.path("indra/vkclean"))
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    entries = {e[2]: e for e in list(regen.SHADERS) + list(getattr(regen, "DEV_SHADERS", []))}
    bad = ["regen_world_spv.py builds no %s" % n for n in LEGACY + COMBINED if n not in entries]

    # the combined block's place in the manifest
    world = {e[2]: e for e in regen.SHADERS}
    ks = {n: _diag_k(regen, world[n]) for n in COMBINED + (LAST_BEFORE,) if n in world}
    if ks.get(LAST_BEFORE) is None:
        bad.append("regen_world_spv.py builds no %s (update this check's anchor)" % LAST_BEFORE)
    else:
        early = [n for n in COMBINED if ks.get(n) is not None and ks[n] < ks[LAST_BEFORE]]
        if early:
            bad.append("the combined variants %s are numbered before %s: an insertion renumbers every RT kernel after it"
                       % (", ".join(early), LAST_BEFORE))

    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if not glslc:
        for b in bad:
            result.fail(b)
        if not bad:
            result.warn("no glslc: the legacy variants not preprocessed (the manifest checked)")
            result.summary = "manifest only"
        return

    def pre(name):
        path, stage, flags = regen.variant(entries[name])
        r = subprocess.run([glslc, "-E", "-fshader-stage=" + stage, "--target-env=vulkan1.3",
                            *[f for f in flags if f.startswith(("-D", "-I"))], path], capture_output=True, text=True)
        if r.returncode:
            return name, None, r.stderr[:2000]
        return name, sorted(set(NAMES.findall(r.stdout))), None

    with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
        res = list(ex.map(pre, [n for n in LEGACY + COMBINED if n in entries]))
    for name, found, err in res:
        if found is None:
            bad.append("glslc -E failed for %s:\n%s" % (name, err))
        elif name in LEGACY and found:
            bad.append("%s (the setting-off variant) compiles combined code: %s" % (name, ", ".join(found)))
        elif name in COMBINED and not found:
            bad.append("%s carries none of the combined names: the scan no longer sees the combined layout "
                       "(update NAMES)" % name)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d legacy variants free of combined code, %d combined twins carry it, appended after %s" % (
            len(LEGACY), len(COMBINED), LAST_BEFORE)
