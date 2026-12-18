"""SPIR-V guard: the big helpers stay at ONE inlined call site, and the RDNA3 scratch fixes stay in (shader audit 2).

glslc -O inlines every function call, so each call site of a large helper is a full copy of it in the module. Batch 1
of the shader-size cuts folded these to one site each; a second call site silently brings the copy back. And a
function-local array indexed by a per-lane value is placed in scratch on RDNA3 (the horizon clip's q[n], the hit NEE
slot loops left rolled: 384 B per lane in the shared hit wave's REQ).

The check compiles the modules exactly as regen_world_spv.py builds them (glslc -O with their flags) and measures:
  WORDS    the module's SPIR-V word count against a ceiling below its size + one more copy of the guarded helper:
           cull (cullOne ~36k), particle light (partHaze ~50k), the hit wave's LIGHT (the hit sky ~22k);
  SCRATCH  the dynamically indexed function-local array accesses (OpAccessChain into a Function-storage array with a
           non-constant index) against a ceiling: 0 in the pass-15 SELECT / VIS / SHADE kernels (the horizon clip
           writes its slots through emClipPut), today's count in BASE and in the hit wave's REQ (its slot loops
           unrolled).
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

NAME = "shader-call-sites"
STAGE = "source"
DESCRIPTION = "cull / particle light / hit LIGHT under one-copy word ceilings; no new dynamically indexed local arrays (RDNA3 scratch)"
GUARDS = ("Cull back to several inlined cullOne copies, PartLight's second partHaze copy (+50k each), HitLight's second "
          "sky copy (+22k); per-lane scratch back in the pass-15 kernels, BASE and the hit wave's REQ.")

# symbol: (ceiling words or None, ceiling dynamically indexed local-array accesses or None, what a breach means)
LIMITS = {
    "kWorldCullSpv":                  (60000, None, "a second inlined cullOne (~36k words)"),
    "kWorldPartLightSpv":             (54000, None, "a second inlined partHaze (~9k words)"),
    "kWorldPartLightRtSpv":           (58000, None, "a second inlined partHaze (~9k words)"),
    "kWorldHitLightSpv":              (100000, None, "a second inlined hit sky (~22k words)"),
    "kWorldDeferProjStochSelectSpv":  (None, 0, "the horizon clip's local array (emClipPut) back in SELECT"),
    "kWorldDeferProjStochSelectHkSpv": (None, 0, "the horizon clip's local array back in SELECT (high K)"),
    "kWorldDeferShadowMergeSelectSpv": (None, 0, "the horizon clip's local array back in the merged SELECT"),
    "kWorldDeferShadowSplitVisSpv":   (None, 0, "the horizon clip's local array back in VIS"),
    "kWorldDeferShadowMergeSunVisSpv": (None, 0, "a local array indexed per lane in the merged VIS"),
    "kWorldDeferShadowSplitShadeSpv": (None, 0, "the horizon clip's local array back in SHADE"),
    "kWorldDeferBaseSpv":             (None, 14, "the horizon clip's local array back in BASE"),
    "kWorldHitReqSpv":                (None, 55, "the hit NEE slot loops rolled (HN_UNROLL) in REQ"),
}


def dynamic_local_arrays(dis):
    """OpAccessChain into a Function-storage array variable with a non-constant first index."""
    consts = set(re.findall(r"^\s*(%\w+) = OpConstant\b", dis, re.M))
    arrays = set(re.findall(r"^\s*(%\w+) = OpTypeArray\b", dis, re.M))
    ptrs = {m.group(1) for m in re.finditer(r"^\s*(%\w+) = OpTypePointer Function (%\w+)", dis, re.M)
            if m.group(2) in arrays}
    local = {m.group(1) for m in re.finditer(r"^\s*(%\w+) = OpVariable (%\w+) Function", dis, re.M)
             if m.group(2) in ptrs}
    return sum(1 for m in re.finditer(r"OpAccessChain %\w+ (%\w+) (%\w+)", dis)
               if m.group(1) in local and m.group(2) not in consts)


def run(ctx, result):
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    dis = shutil.which("spirv-dis")
    if not glslc or not dis:
        result.warn("no glslc / spirv-dis: the call-site / scratch ceilings not measured")
        result.summary = "skipped (tools)"
        return
    sys.path.insert(0, ctx.path("indra/vkclean"))
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    idx = {e[2]: e for e in regen.SHADERS}
    bad = ["%s: missing from regen_world_spv.py (update this table)" % n for n in LIMITS if n not in idx]

    def build(name):
        path, stage, flags = regen.variant(idx[name])
        with tempfile.TemporaryDirectory() as td:
            out = os.path.join(td, "o.spv")
            r = subprocess.run([glslc, "--target-env=vulkan1.3", "-O", "-fshader-stage=" + stage, *flags, path, "-o", out],
                               capture_output=True, text=True)
            if r.returncode:
                return name, None, r.stderr[-2000:]
            d = subprocess.run([dis, "--raw-id", out], capture_output=True, text=True)
            return name, (os.path.getsize(out) // 4, dynamic_local_arrays(d.stdout)), None

    with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
        res = list(ex.map(build, [n for n in LIMITS if n in idx]))
    rows = []
    for name, got, err in res:
        if got is None:
            bad.append("%s: glslc failed:\n%s" % (name, err))
            continue
        words, dyn = got
        max_words, max_dyn, why = LIMITS[name]
        if max_words is not None:
            rows.append("%s %dk" % (name[6:-3], words // 1000))
            if words > max_words:
                bad.append("%s: %d SPIR-V words > %d (%s?)" % (name, words, max_words, why))
        if max_dyn is not None:
            rows.append("%s dyn %d" % (name[6:-3], dyn))
            if dyn > max_dyn:
                bad.append("%s: %d dynamically indexed local-array accesses > %d (%s: RDNA3 scratch)"
                           % (name, dyn, max_dyn, why))
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ", ".join(sorted(rows))
