"""Regression guard for the media mip lock (#1025): media on prims stay sharp, and their unused mips are not rebuilt.

Media (video, web pages) used to be sampled trilinearly over a mip chain rebuilt from every frame, so a TV a few
metres away read 1 - 3 mips down (blurry next to other viewers, which sample media without mips) and every frame
paid 10 blits + 20 barriers for 1080p. The fixture (indra/newview/vkgfx/llvkmediamip.h, tested by
scripts/check/test_media_mip.cpp): an in-place media update rebuilds the chain only when the media's nearest face
may sample below mip 0, or every kNearInterval-th update; a dirty rectangle into a current chain rebuilds only its
texels; a paused media whose chain is behind catches up once.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "media-mip"
STAGE = "source"
DESCRIPTION = "media mip lock rules: rebuild the mip chain only when it can be sampled (llvkmediamip.h fixture)"
GUARDS = "Blurry TVs / web pages on prims (#1025); a media mip chain rebuilt every frame or rebuilt too rarely."

HEADER = "indra/newview/vkgfx/llvkmediamip.h"
FIXTURE = "scripts/check/test_media_mip.cpp"


def run(ctx, result):
    if not os.path.isfile(ctx.path(HEADER)):
        result.fail(HEADER + " is missing: the media mip rules are gone")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if cxx:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_media_mip")
            c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(ctx.path(HEADER)),
                                ctx.path(FIXTURE), "-o", exe], capture_output=True, text=True)
            if c.returncode != 0:
                result.fail("test_media_mip.cpp did not compile:\n" + c.stderr[-2000:])
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode != 0:
                result.fail("test_media_mip failed:\n" + r.stdout[-2000:])
                return
    if not cxx:
        result.warn("no C++ compiler found: the fixture not run")
        result.summary = "skipped (no compiler)"
        return
    result.summary = "lock / chain / dirty-rectangle rules tested"
