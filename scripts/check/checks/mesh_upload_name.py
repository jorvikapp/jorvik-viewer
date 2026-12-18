"""The name a model uploads under has no LOD suffix (2026-12-06).

  NAME      LLMeshBulk::uploadName drops the High LOD suffix the loaders add to a model's label for LOD
            matching (MeshHighLodSuffix: empty in the SL standard, "_LOD0" in the game-engine preset), and
            nothing else (scripts/check/test_mesh_upload_name.cpp).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "mesh-upload-name"
STAGE = "source"
DESCRIPTION = "the upload name drops the High LOD suffix (MeshHighLodSuffix) and nothing else (compiled fixture)"
GUARDS = ("Models and their links uploading as \"chair_LOD0\" with the game-engine LOD naming preset (the High "
          "suffix the loaders add for matching left in the name).")

DRIVER = "scripts/check/test_mesh_upload_name.cpp"


def run_driver(ctx, result, bad):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: LLMeshBulk::uploadName not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_mesh_upload_name")
        comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                               ctx.path(DRIVER), "-o", exe], capture_output=True, text=True)
        if comp.returncode:
            bad.append("NAME: compile failed:\n%s%s" % (comp.stdout, comp.stderr))
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            bad.append("NAME: %s%s" % (r.stdout, r.stderr))


def run(ctx, result):
    bad = []
    run_driver(ctx, result, bad)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "upload names drop the High LOD suffix; links keep the base name"
