"""AO script protocol v2: reversible names and bounded private error replies."""
import os
import shutil
import subprocess
import tempfile

NAME = "ao-wire"
STAGE = "source"
DESCRIPTION = "AO name escaping in both directions; invalid-channel errors share reply budget"
GUARDS = "Commas/equal signs break AO set selection or status parsing; invalid channels fail silently"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for AO CPU fixtures")
        return
    with tempfile.TemporaryDirectory(dir=ctx.root) as tmp:
        exe = os.path.join(tmp, "ao_wire")
        compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                   "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_ao_wire.cpp"),
                                   "-o", exe], capture_output=True, text=True)
        if compiled.returncode:
            result.fail(compiled.stdout + compiled.stderr)
            return
        ran = subprocess.run([exe], capture_output=True, text=True)
        if ran.returncode:
            result.fail(ran.stdout + ran.stderr)
    result.summary = "strict CPU escaping/channel fixtures"
