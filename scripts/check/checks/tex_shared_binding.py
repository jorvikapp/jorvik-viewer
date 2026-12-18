"""Regression guard for faces that share a texture getting it one at a time.

2026-12-15 (owner): every body piece of the owner's avatar uses one Bakes-on-Mesh bake, yet the pieces got
textured one piece at a time. Two per-face gates (texture loading plan, phase 3):

  * a material got the texture's bindless slot only once the texture had pixels, each material retrying on
    its own cadence -- the image reached them one retry at a time. Now the slot is reserved on first sight
    (an imageless placeholder row), the image is built per texture, and its first image publishes to every
    material holding the slot in one frame (indra/newview/vkgfx/llcleanrenderervk.cpp, resolve_tex /
    mTexAwait / mSlotWaiters).
  * a texture's alpha facts or channel count landing re-routed each face on its own changed-queue visit.
    Now every object showing the texture re-ingests in one batch, self / HUD first
    (LLCleanIngest::noteTextureFactsChanged).

The policy containers live in indra/newview/llcleantexbinding.h (fixture scripts/check/test_tex_shared_binding.cpp).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "tex-shared-binding"
STAGE = "source"
DESCRIPTION = ("Faces sharing a texture switch together: slot waiters, the first-image await list, per-texture "
               "re-ingest batches and the timeline log gate behave and stay bounded")
GUARDS = ("Bakes-on-Mesh body pieces (one bake) textured one piece at a time after login.")


def run(ctx, result):
    hdr = ctx.path("indra/newview/llcleantexbinding.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/llcleantexbinding.h is missing: shared textures reach their faces one at a time again")
        return
    renderer = ctx.path("indra/newview/vkgfx/llcleanrenderervk.cpp")
    try:
        with open(renderer, encoding="utf-8", errors="replace") as f:
            src = f.read()
    except OSError:
        src = ""
    for needle, why in (("mTexAwait", "placeholder rows have no per-texture await list"),
                        ("mSlotWaiters", "materials waiting on a slot's first image are not woken together"),
                        ("VKTexBind", "the per-texture bind timeline log is gone")):
        if needle not in src:
            result.fail("llcleanrenderervk.cpp: " + why + " (" + needle + " not found)")
    ingest = ctx.path("indra/newview/llcleaningest.cpp")
    try:
        with open(ingest, encoding="utf-8", errors="replace") as f:
            if "noteTextureFactsChanged" not in f.read():
                result.fail("llcleaningest.cpp: texture facts no longer re-ingest a texture's faces in one batch")
    except OSError:
        result.fail("llcleaningest.cpp unreadable")
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the shared-binding fixture not run")
        result.summary = "no compiler"
        return
    test = ctx.path("scripts/check/test_tex_shared_binding.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_tex_shared_binding")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.dirname(hdr),
                            test, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("test_tex_shared_binding.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_tex_shared_binding failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    result.summary = "slot waiters, await list, per-texture batches (self first, no split under budget), log gate"
