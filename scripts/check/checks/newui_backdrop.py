"""One shared blurred backdrop for every glass surface (#703, decision 11, rules 10.2 / 10.3).

Compiles scripts/check/test_newui_backdrop.cpp with the host C++ compiler and runs it: the size
and radius of the one blur per frame (quarter size for the kit's 12 dp, half below 8 px, the
radius following the UI scale, nothing for a zero target or a NaN / infinite / negative radius),
which composites are RmlUi's backdrop-filter (they sample the shared blur) and how a glass
surface samples it (its own shape, the scissor, or the clip mask).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-backdrop"
STAGE = "source"
DESCRIPTION = ("glass surfaces share one blur of the world per frame: size / radius / sampling rules (compiled tests) and "
               "the RmlUi shaders compile")
GUARDS = ("A blur that ignores the UI scale or a zero / NaN target; glass sampling the shared blur the wrong way; "
          "RmlUi shaders that stop compiling.")

HEADER = "indra/newview/vkgfx/ssrmluibackdrop.h"
TEST = "scripts/check/test_newui_backdrop.cpp"
FRAG = "indra/vkclean/shaders/clean_rmlui.frag"
POST = "indra/vkclean/shaders/clean_rmlui_post.frag"


def compile_shaders(ctx, result):
    glslc = shutil.which("glslc")
    if not glslc:
        result.warn("no glslc: the RmlUi shaders not compiled")
        return []
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        for rel in (FRAG, POST):
            c = subprocess.run([glslc, "--target-env=vulkan1.3", "-fshader-stage=frag", "-I", ctx.path("indra/vkclean/shaders"),
                                ctx.path(rel), "-o", os.path.join(tmp, "out.spv")], capture_output=True, text=True)
            if c.returncode:
                bad.append("SHADER: %s does not compile:\n%s" % (rel, c.stdout + c.stderr))
    return bad


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the backdrop tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_backdrop")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview/vkgfx"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = compile_shaders(ctx, result)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("backdrop tests pass; " if tested else "") + "RmlUi shaders compile"
