"""COMPILE ONLY WHAT IS NEEDED (indra/newview/vkgfx/llcleanpipeneeds.h).

Compiles scripts/check/test_pipeline_needs.cpp against the real header and runs it: with every
ray-traced setting off (or no RT foundation) no ray-traced pipeline family is requested; each RT
consumer needs the kernels and only ray-traced sun / projector shadows need the ray-query lit
variant; speculative spec sets are off by default (#1678: WBOIT is gone; no WBOIT family may return).
Source guard (negative only): the retired forward-lit FS family, its blend twin and WBOIT stay gone.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "pipeline-needs"
STAGE = "source"
DESCRIPTION = ("no ray-traced / speculative pipeline compiles while its settings are off (compiled fixture); retired "
               "families stay gone")
GUARDS = ("RT and ray-query families, both WBOIT modes and speculative spec sets compiled whatever the settings "
          "(2026-11-19: ~150 s of summed compile in unselected WBOIT mode 1 alone; ~750 s of spec prewarm per "
          "session).")

REN = "indra/newview/vkgfx/llcleanrenderervk.cpp"
SPEC = "indra/newview/vkgfx/llcleanspecvk.cpp"


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _source_guard(ctx, result):
    ren = _strip_comments(open(ctx.path(REN), encoding="utf-8").read())
    spec = _strip_comments(open(ctx.path(SPEC), encoding="utf-8").read())
    # #1678 the forward-lit FS family is DELETED (the planar mirror is a deferred chain, the probes the capture FS):
    # no lazy job, no family bit, no spec module (startup_spirv fails on a regen entry for its modules)
    if "mFwdLitJob" in ren or "FAM_FWD_LIT" in ren or "vkPipelineUpgradeModuleLazy(" in ren:
        result.fail("the forward-lit FS family's lazy job is back (#1678: the forward lit FS is deleted)")
    if "kWorldFragBlendSpv" in ren or "kWorldFragBlendRtSpv" in ren:
        result.fail("the forward-lit blend FS is back (#1678: deleted -- the split transparency draws every alpha frame)")
    if re.search(r"vkPipelineUpgradeModule\((fs|bfs),", ren):
        result.fail("the forward lit FS / its blend twin are registered with the login upgrade group again")
    if re.search(r"\bSM_FRAG(_RT)?\b", spec):
        result.fail("the spec sets name the forward lit FS again (llcleanspecvk.cpp SM_FRAG / SM_FRAG_RT, #1678)")
    if os.path.exists(ctx.path("indra/newview/vkgfx/llcleanalphaoitvk.cpp")) or "FAM_WBOIT" in ren:
        result.fail("WBOIT is back (#1678: rigged alpha is the split transparency's / MBOIT's)")


def run(ctx, result):
    _source_guard(ctx, result)
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: pipeline-needs fixtures not run")
        result.summary = "negative source guard only (no compiler)"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "pipeline_needs")
        proc = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                               "-I" + ctx.path("indra/newview/vkgfx"),
                               ctx.path("scripts/check/test_pipeline_needs.cpp"), "-o", exe],
                              capture_output=True, text=True)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
        proc = subprocess.run([exe], capture_output=True, text=True)
        if proc.returncode:
            result.fail(proc.stdout + proc.stderr)
            return
    result.summary = "RT off -> no RT family; per-consumer RT; no WBOIT; no speculative sets; retired families stay gone"
