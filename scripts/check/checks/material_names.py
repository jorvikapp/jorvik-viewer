"""Materials and their textures upload under the names in the file (2026-12-06).

  NAMES   LLMaterialNames (llmaterialnames.h, host-tested by scripts/check/test_material_names.cpp): a material
          is its own name, else the scene's, else the file's; a texture the image's name, else its file's, else
          "<material> (Base Color)"; UploadMaterialNames = "file" keeps the classic "<file> (<material>)" and
          "<material>: <part>".
"""
import os
import shutil
import subprocess
import tempfile

NAME = "material-names"
STAGE = "source"
DESCRIPTION = "materials and textures upload under the names in the glTF file (UploadMaterialNames)"
GUARDS = ("Materials from a .glb named after the file (\"PolarisSpire_Materials (Spire Brass)\") and their textures "
          "\"...: Base Color\" whatever the file calls them, or a texture named after another image.")

DRIVER = "scripts/check/test_material_names.cpp"


def run_driver(ctx, result, bad):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: LLMaterialNames not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_material_names")
        comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                               ctx.path(DRIVER), "-o", exe], capture_output=True, text=True)
        if comp.returncode:
            bad.append("NAMES: compile failed:\n%s%s" % (comp.stdout, comp.stderr))
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            bad.append("NAMES: %s%s" % (r.stdout, r.stderr))


def run(ctx, result):
    bad = []
    run_driver(ctx, result, bad)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "LLMaterialNames tests pass"
