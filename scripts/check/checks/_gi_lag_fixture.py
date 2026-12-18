"""Shared runner for gi-lag-edge / gi-lag-mover: BASE's own deferGiFetchLag in scripts/check/test_gi_lag.cpp.

Every clean_deferred_light.comp variant of the lighting's BASE passes (CLEAN_DEFER_PASS 7 / 18) is preprocessed with its
own flags; where it compiles deferGiFetchLag, the function and everything it calls (but the image / cache / guide
accessors the fixture stands in for) is cut, turned into C++ and run on the fixture's case set ("edge" or "mover").
"""
from concurrent.futures import ThreadPoolExecutor
import os

from checks import _glsl_fixture as gf

HEAD = "vec3 deferGiFetchLag("
# (the fixture's stand-ins: last frame's GI image, its normal guide, the motion target, the radiance cache)
SHIMS = ("deferGiGuideY", "pdnUnpackN", "giCacheSlots", "giCellLevel", "giCellAxis", "giCellBucket", "giCellKeyQ",
         "giCacheFind", "giCacheReadLag")
PASSES = ("-DCLEAN_DEFER_PASS=7", "-DCLEAN_DEFER_PASS=18")


def run_cases(ctx, result, mode):
    """Runs the fixture's `mode` cases on every BASE variant with the late GI; returns the variants run."""
    cxx, glslc, glm = gf.tools(ctx)
    if not cxx or not glslc or not glm:
        result.warn("no C++ compiler / glslc / glm package headers: the late GI not run")
        result.summary = "skipped (tools)"
        return None
    rg = gf.regen(ctx)
    names = [e[2] for e in rg.SHADERS if e[0] == "clean_deferred_light.comp"
             and any(p in (e[3] if len(e) > 3 else ()) for p in PASSES)]

    def one(name):
        text, err = gf.preprocess(glslc, rg, name)
        if text is None:
            return name, err
        fn = gf.cut_with_callees(text, [HEAD], skip=SHIMS)
        if fn is None:
            return name, None   # (a BASE without the late GI)
        rc, out = gf.build_run(cxx, glm, ctx.path("scripts/check/test_gi_lag.cpp"), {"FN_FILE": gf.to_cpp(fn)},
                               args=(mode,))
        if rc is None:
            return name, "the fixture does not compile against this deferGiFetchLag (a new input needs a stand-in?):\n" \
                + out[:3000]
        return name, (out.strip() if rc else "")

    with ThreadPoolExecutor(max_workers=max(1, min(len(names), os.cpu_count() or 1))) as ex:
        res = list(ex.map(one, names))
    ran = []
    for name, err in res:
        if err is None:
            continue
        if err:
            result.fail("%s:\n%s" % (name, err))
        else:
            ran.append(name[6:-3])
    if result.passed and not ran:
        result.fail("no BASE variant compiles %s...): the late GI's fixture covers nothing" % HEAD)
    return ran
