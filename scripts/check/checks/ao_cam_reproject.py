"""Regression guard for camera-only AO temporal reprojection (#843; RenderVKAOCameraReproject;
indra/newview/vkgfx/llaocamreproject.h).

Compiles scripts/check/test_ao_cam_reproject.cpp with the host C++ compiler and runs it: with the
setting off the AO accumulator keeps the motion path exactly as before; with it on, the motion path
is dropped ONLY when the accumulator is its sole reader -- the upscaler (and frame generation), motion
blur, the RT shadow / radiance denoisers, the RT passes that track moving casters or reuse along the
motion vectors, the motion debug view, an FX motion input or an armed live snapshot each keep it.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "ao-cam-reproject"
STAGE = "source"
DESCRIPTION = ("camera-only AO reprojection drops the motion path only when the AO accumulator is its "
               "sole reader; every other motion reader keeps it")
GUARDS = ("the motion vectors / previous rows silently vanishing under FSR / DLSS, motion blur, the RT "
          "denoisers, GI or an FX motion input because the AO stopped forcing them")

def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: camera-only AO fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_ao_cam_reproject.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_ao_cam_reproject")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Werror", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    result.summary = "AO-only drops the motion path; each of 8 other readers keeps it"
