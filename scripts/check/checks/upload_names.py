"""Level-of-detail names for model uploads (decision 27, board 32; 2026-12-07).

  RULES   ssuploadnames (ssuploadnames.h, host-tested by scripts/check/test_upload_names.cpp): Automatic reads
          the order from the whole set of names (a _LOD3, or _LOD0 on the picked file with no bare base beside
          it, is the game-engine order; a _LOD0 beside it, or beside the bare base, SL standard; only
          _LOD1/_LOD2 is unsure), keeping the names' own spelling of LOD; presets, custom patterns, Try a name
          and the one-time migration of classic's suffixes.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "upload-names"
STAGE = "source"
DESCRIPTION = "model uploads read their level-of-detail order from the file names (MeshLodNaming)"
GUARDS = ("A model's levels matched with the wrong order (a game-engine _LOD3 set read as SL standard), or "
          "classic's suffix settings lost or overridden by the new naming.")

DRIVER = "scripts/check/test_upload_names.cpp"


def run_driver(ctx, result, bad):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: ssuploadnames not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_upload_names")
        comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                               ctx.path(DRIVER), "-o", exe], capture_output=True, text=True)
        if comp.returncode:
            bad.append("RULES: compile failed:\n%s%s" % (comp.stdout, comp.stderr))
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            bad.append("RULES: %s%s" % (r.stdout, r.stderr))


def run(ctx, result):
    bad = []
    run_driver(ctx, result, bad)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "level-of-detail order read from the names; presets, patterns and migration host-tested"
