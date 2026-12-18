"""Regression guard for Pose Studio's IK geometry (#530, #1566).

  Compiles scripts/check/test_pose_ik.cpp against indra/newview/slposeikmath.h with the host
    C++ compiler and runs it: two-bone limbs keep their lengths, reach or stretch straight and
    never flip the knee / elbow while the goal moves (the bend plane captured at mouse down is
    held); a placed pole wins; FABRIK chains (tail, the neck + head + nose reach) keep their
    links and reach; the gaze turn goes to the eyes first, then the head, then the neck; an eye
    aims from its own rest axis within its cone; "Auto" eye bones pick by the worn rigging;
    pupil eyes (#1567, the Open Pony) slide and turn like the dev kit's eye rig.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "pose-ik"
STAGE = "source"
DESCRIPTION = "Pose Studio IK geometry: stable limb bend, FABRIK chains, gaze shares (#1566)"
GUARDS = ("Knees / elbows flipping or twisting while an IK handle is dragged; a chain that stretches "
          "a bone or misses a reachable goal; the gaze turning the neck before the eyes.")


def run_fixture(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: pose IK fixtures not run")
        return False
    src = ctx.path("scripts/check/test_pose_ik.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_pose_ik")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return False
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return False
    return True


def run(ctx, result):
    for rel in ("indra/newview/slposeikmath.h", "scripts/check/test_pose_ik.cpp"):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing (Pose Studio IK)" % rel)
            result.summary = "pose IK missing"
            return
    ran = run_fixture(ctx, result)
    result.summary = "IK fixtures pass" if ran else "no compiler"
