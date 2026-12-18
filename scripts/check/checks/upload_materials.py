"""Materials that come with the model (decision 27, stage 3).

  RULES    ssuploadmaterialrules.h (namespace ssmat): faces to materials, shared textures sent once, the fee sum, link
           order, the retry plan, the session record and which rez it is, host-tested (test_upload_materials.cpp).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "upload-materials"
STAGE = "source"
DESCRIPTION = "Materials with their model: shared textures once, the fee sum, retry plan, first-rez matching"
GUARDS = ("A texture charged twice, a total that differs from what is charged, a retry that sends the model again, "
          "or the materials put on the wrong object.")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for the materials rules")
        return
    with tempfile.TemporaryDirectory(dir=ctx.root) as tmp:
        exe = os.path.join(tmp, "upload_materials")
        compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                   "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_upload_materials.cpp"),
                                   "-o", exe], capture_output=True, text=True)
        if compiled.returncode:
            result.fail(compiled.stdout + compiled.stderr)
            return
        ran = subprocess.run([exe], capture_output=True, text=True)
        if ran.returncode:
            result.fail(ran.stdout + ran.stderr)
    result.summary = "host rules pass"
