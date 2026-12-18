"""A mesh face EMPTY at the drawn LOD draws nothing there (#1387).

Impostor meshes swap their content between faces across LODs: face 0 the full model at High / Medium and a speck at
Low, face 1 the reverse (a far box). A face that decoded empty at the drawn level was treated as "not loaded" and drew
another level's geometry, so the far box was drawn around the near model.

The check runs both halves of the production rule in scripts/check/test_lod_empty_face.cpp:
  GPU   each cull variant's static LOD select (glslc -E with its flags; from the drawn level's slot to the end of the
        static branch, with the slot helpers it calls): an empty-by-content level draws nothing, a non-resident level
        falls back to a resident one, a resident level draws itself;
  CPU   llvovolume.cpp's structural-gap fallback (from groupBestSlot to the end of its branch): a mesh face empty at the
        level publishes the shared empty slot, a merely missing face (and a prim) the best resident level.
"""
import os

from checks import _glsl_fixture as gf

NAME = "lod-empty-face"
STAGE = "source"
DESCRIPTION = "a mesh face empty at the drawn LOD draws nothing, not another LOD's geometry (the cull's and the CPU's own code)"
GUARDS = "#1387: an impostor mesh's low-LOD box drawn around its high-LOD model."

VOL = "indra/newview/llvovolume.cpp"
CULLS = ("kWorldCullSpv", "kWorldCullPhase0Spv", "kWorldCullPhase1Spv", "kWorldCullPhase2Spv")
GPU_ANCHOR = "slot_id = lod_groups[group_id].slot[_level];"   # (the static branch's level pick: the cut starts here)
CPU_ANCHOR = "const U32 best = LLCleanMeshAsset::instance().groupBestSlot("


def run(ctx, result):
    cxx, glslc, glm = gf.tools(ctx)
    if not cxx or not glslc or not glm:
        result.warn("no C++ compiler / glslc / glm package headers: the LOD select not run")
        result.summary = "skipped (tools)"
        return
    with open(ctx.path(VOL), encoding="utf-8", errors="replace") as f:
        cpu = gf.block_from(f.read(), CPU_ANCHOR)
    if cpu is None:
        result.fail("%s: the structural-gap fallback (%s...) not found: update this check's cut" % (VOL, CPU_ANCHOR))
        return
    rg = gf.regen(ctx)
    done = []
    for name in CULLS:
        text, err = gf.preprocess(glslc, rg, name)
        if text is None:
            result.fail(err)
            continue
        block = gf.block_from(text, GPU_ANCHOR)
        if block is None:
            continue   # (a phase without the static select)
        fns = gf.callees(text, block, skip=("dbgAdd",))
        rc, out = gf.build_run(cxx, glm, ctx.path("scripts/check/test_lod_empty_face.cpp"),
                               {"GPU_FN_FILE": gf.to_cpp(fns), "GPU_BLOCK_FILE": gf.to_cpp(block),
                                "CPU_BLOCK_FILE": cpu})
        if rc is None:
            result.fail("%s: the fixture does not compile against this LOD select (a new dependency needs a "
                        "stand-in?):\n%s" % (name, out[:3000]))
        elif rc:
            result.fail("%s:\n%s" % (name, out.strip()))
        else:
            done.append(name[6:-3])
    if result.passed and not done:
        result.fail("no cull variant has the static LOD select (%s): the fixture covers nothing" % GPU_ANCHOR)
    if result.passed:
        result.summary = "empty level draws nothing in %s; the CPU publishes the empty slot" % ", ".join(done)
