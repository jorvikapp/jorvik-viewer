"""hop:// links, and links given to the Linux launcher.

Compiles scripts/check/test_hop_link.cpp with the host C++ compiler and runs it, then runs the launcher's
argument part with links that hold shell code: they must reach the viewer unchanged and never run.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "hop-link"
STAGE = "source"
DESCRIPTION = "hop:// links read and written; the launcher passes links on without running them"
GUARDS = "A hop link that loses its grid; a web link running commands through the Linux launcher."

HEADER = "indra/newview/jvhoplink.h"
TEST = "scripts/check/test_hop_link.cpp"
WRAPPER = "indra/newview/linux_tools/wrapper.sh"


def run(ctx, result):
    with tempfile.TemporaryDirectory() as tmp:
        cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
        if not cxx:
            result.warn("no C++ compiler: the link rules not run")
        else:
            exe = os.path.join(tmp, "test_hop_link")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return

        bash = shutil.which("bash")
        if not bash:
            result.warn("no bash: the launcher not run")
            return
        with open(ctx.path(WRAPPER), encoding="utf-8") as f:
            source = f.read()
        begin = source.index("ARGS=()\n")
        loop = source[begin:source.index("\ndone\n", begin) + 6]
        launch = [line for line in source.splitlines() if "bin/do-not-directly-run-jorvik-viewer-bin" in line and "ARGS" in line]
        if len(launch) != 1 or "eval" in launch[0]:
            result.fail("the launcher's start line is not the one expected: %r" % launch)
            return
        os.mkdir(os.path.join(tmp, "bin"))
        viewer = os.path.join(tmp, "bin", "do-not-directly-run-jorvik-viewer-bin")
        with open(viewer, "w", encoding="utf-8") as f:
            f.write("#!/bin/bash\nprintf '%s\\n' \"$@\"\n")
        os.chmod(viewer, 0o700)
        links = ["hop://example.org:8002/A$(touch ran)`touch ran`/1/2/3", 'hop://example.org/A"; touch ran; "', "two words"]
        r = subprocess.run([bash, "-c", loop + launch[0], "wrapper", "--skip-gridargs", "-url"] + links,
                           cwd=tmp, capture_output=True, text=True, env={"PATH": os.environ.get("PATH", "")})
        if os.path.exists(os.path.join(tmp, "ran")):
            result.fail("a link ran a command through the launcher")
        elif r.stdout.splitlines() != ["-url"] + links:
            result.fail("the launcher changed its arguments: %r %s" % (r.stdout, r.stderr))
        else:
            result.summary = "link rules pass; the launcher passes links on unchanged"
