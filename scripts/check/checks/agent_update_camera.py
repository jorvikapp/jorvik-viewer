"""AgentUpdate camera rules (indra/newview/slagentupdatecamera.h, used by llviewermessage.cpp).

Compiles scripts/check/test_agent_update_camera.cpp with the host C++ compiler and runs it: the
#1515 AgentUpdate sent to a crossing destination before AgentMovementComplete has its
CameraCenter rebased from the agent frame (still the region we left) into the destination's
frame; the once-per-change log gates hold in their hysteresis band.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "agent-update-camera"
STAGE = "source"
DESCRIPTION = "AgentUpdate CameraCenter in the receiving region's frame; camera log gates"
GUARDS = ("the crossing AgentUpdate told the new region a camera one region width (256 m) from the "
          "truth.")


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: AgentUpdate camera fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_agent_update_camera.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_agent_update_camera")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Werror", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "crossing rebase and log gates hold"
