"""Regression guard for #1544 FSR 3.1 frame generation.

Source rules (vendoring hygiene):
  VENDOR  AMD's FSR 3.1 frame interpolation and optical flow GPU sources are vendored as source, as the
          upscaler is (indra/vkclean/third_party/fidelityfx): every vendored file under the two new
          gpu/ folders and shaders/ folders starts with the SDK's MIT notice; the README names the tag,
          the commit and both new folders; a change to a vendored file is marked SLIPSTREAM PATCH; no
          binaries (.dll / .so / .lib) and no HLSL callback files are vendored; the regen script builds
          every pass (FSR_SHADERS), and each kFsrFg* name the FSR backend (llvkframegenfsr.cpp) uses has
          an entry there.
  MATH    the host maths (indra/newview/vkgfx/llvkframegenfsrmath.h) is pure -- it includes standard headers
          only -- and is the one derivation: the FSR upscaler (llcleanfsr3vk.cpp) takes its device-depth
          factors from llfsr::deviceToViewDepth, not from a copy of it.

Compiles and runs scripts/check/test_framegen_fsr.cpp on the host (the maths header alone): the constant
buffers' layouts and contents, sizes, dispatch counts, the ping-pong selection, the pass order, the reset
rule, the camera-pan motion-units case (and its mis-stated-units cases, which must fail) and the memory figures.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "framegen-fsr"
STAGE = "source"
DESCRIPTION = "FSR frame generation: vendored AMD sources and their build, the host maths (tests)"
GUARDS = ("AMD binaries or HLSL-only files slipping into the tree, a vendored file losing its licence notice, "
          "an unmarked change to AMD's code, a frame generation pass the backend uses but the build never "
          "compiles; a constant buffer, dispatch size or pass order that drifts from AMD's host code; motion "
          "vectors handed to FSR in the wrong units (every generated frame warps).")

FFX = "indra/vkclean/third_party/fidelityfx"
README = FFX + "/README.md"
REGEN = "indra/vkclean/regen_world_spv.py"
BACKEND = "indra/newview/vkgfx/llvkframegenfsr.cpp"
MATH = "indra/newview/vkgfx/llvkframegenfsrmath.h"
UPSCALER = "indra/newview/vkgfx/llcleanfsr3vk.cpp"
TEST = "scripts/check/test_framegen_fsr.cpp"
FOLDERS = ("gpu/frameinterpolation", "gpu/opticalflow", "shaders/frameinterpolation", "shaders/opticalflow")
TAG = "v1.1.4"
COMMIT = "c6efa6bf7f2027b3ec94f28578bb5965eabb9e55"
MIT = "Permission is hereby granted, free of charge"
PASSES = {
    "frameinterpolation": ("setup", "reconstruct_and_dilate", "reconstruct_previous_depth",
                           "game_motion_vector_field", "optical_flow_vector_field", "disocclusion_mask",
                           "compute_game_vector_field_inpainting_pyramid", "compute_inpainting_pyramid",
                           "inpainting", "debug_view", ""),   # ("": ffx_frameinterpolation_pass.glsl)
    "opticalflow": ("prepare_luma", "compute_luminance_pyramid", "generate_scd_histogram",
                    "compute_scd_divergence", "compute_optical_flow_advanced", "filter_optical_flow",
                    "scale_optical_flow_advanced"),
}


def _read(ctx, rel):
    p = ctx.path(rel)
    if not os.path.exists(p):
        return None
    with open(p, encoding="utf-8", errors="replace") as f:
        return f.read()


def source_rules(ctx):
    bad = []
    for folder in FOLDERS:
        d = ctx.path(FFX + "/" + folder)
        files = sorted(os.listdir(d)) if os.path.isdir(d) else []
        if not files:
            bad.append("VENDOR: %s/%s is missing or empty" % (FFX, folder))
            continue
        for name in files:
            rel = "%s/%s/%s" % (FFX, folder, name)
            if name.endswith("_hlsl.h") or name.endswith(".hlsl"):
                bad.append("VENDOR: %s is an HLSL file (the Vulkan build uses the GLSL callbacks only)" % rel)
            text = _read(ctx, rel) or ""
            if MIT not in text[:3000]:
                bad.append("VENDOR: %s does not start with the SDK's MIT notice" % rel)
    for root, _dirs, names in os.walk(ctx.path(FFX)):
        for name in names:
            if name.lower().endswith((".dll", ".so", ".lib", ".a", ".dylib", ".exe")):
                bad.append("VENDOR: binary %s under %s" % (name, FFX))
    readme = _read(ctx, README) or ""
    for need in (TAG, COMMIT) + FOLDERS:
        if need not in readme:
            bad.append("VENDOR: %s does not name %s" % (README, need))
    if "SLIPSTREAM PATCH" not in readme or "FFX_FRAMEINTERPOLATION_OUTPUT_FORMAT" not in readme:
        bad.append("VENDOR: %s lists the frame interpolation output-format patch" % README)
    cb = _read(ctx, FFX + "/gpu/frameinterpolation/ffx_frameinterpolation_callbacks_glsl.h") or ""
    if "SLIPSTREAM PATCH" not in cb or "FFX_FRAMEINTERPOLATION_OUTPUT_FORMAT" not in cb:
        bad.append("VENDOR: the output-format patch in ffx_frameinterpolation_callbacks_glsl.h is not marked "
                   "SLIPSTREAM PATCH")
    regen = _read(ctx, REGEN) or ""
    quoted = {q for line in regen.splitlines() for q in re.findall(r'"([^"\n]*)"', line.split("#", 1)[0])}
    for kind in ("frameinterpolation", "opticalflow"):
        d = ctx.path(FFX + "/shaders/" + kind)
        for name in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if not name.endswith(".glsl"):
                continue
            stem = name[:-5]
            short = stem[len("ffx_%s_" % kind):] if stem.startswith("ffx_%s_" % kind) else ""
            names = {name, stem, short, short[:-5] if short.endswith("_pass") else short,
                     "" if stem == "ffx_frameinterpolation_pass" else None}
            if not any(n is not None and n in quoted for n in names):
                bad.append("VENDOR: %s does not build %s" % (REGEN, name))
    for kind, names in PASSES.items():
        d = ctx.path(FFX + "/shaders/" + kind)
        present = set(os.listdir(d)) if os.path.isdir(d) else set()
        for n in names:
            fname = "ffx_%s%s_pass" % (kind, "_" + n if n else "")
            if fname + ".glsl" not in present and fname + "_v5.glsl" not in present:
                bad.append("VENDOR: %s/shaders/%s has no %s.glsl" % (FFX, kind, fname))
    backend = _read(ctx, BACKEND)
    if backend is not None:
        built = set(re.findall(r"\"(kFsrFg\w+)\"", regen))
        for used in sorted(set(re.findall(r"\b(kFsrFg\w+?)Spv\b", backend))):
            if used + "Spv" not in built:
                bad.append("VENDOR: %s uses %sSpv, which %s does not build" % (BACKEND, used, REGEN))
    return bad


def _code(text):
    """C++ / GLSL source without comments (newlines kept) and with string contents kept."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        elif c == '"':
            j = i + 1
            while j < n and text[j] != '"' and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def math_rules(ctx):
    bad = []
    math = _read(ctx, MATH)
    if math is None:
        return ["missing: %s" % MATH]
    for inc in re.findall(r"#\s*include\s*([<\"][^>\"]+[>\"])", _code(math)):
        if not inc.startswith("<") or "vulkan" in inc or "/" in inc:
            bad.append("MATH: %s includes %s (standard headers only: the host test compiles it alone)" % (MATH, inc))
    up = _code(_read(ctx, UPSCALER) or "")
    if "llfsr::deviceToViewDepth(" not in up or re.search(r"invProj\s*\[\s*1[145]\s*\]", up):
        bad.append("MATH: %s must take its device-depth factors from llfsr::deviceToViewDepth (one derivation, "
                   "shared with frame generation), not from its own copy" % UPSCALER)
    return bad


def run_tests(ctx, result):
    """Compiles and runs the host maths test. True: it ran and passed."""
    missing = [p for p in (MATH, TEST) if not os.path.exists(ctx.path(p))]
    if missing:
        result.fail("missing: %s" % ", ".join(missing))
        return False
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: FSR frame generation maths tests not run")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_framegen_fsr")
        # (the header alone: no Vulkan, no viewer headers, no stubs on the include path)
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview/vkgfx"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return False
        try:
            r = subprocess.run([exe], capture_output=True, text=True, timeout=120)
        except subprocess.TimeoutExpired:
            result.fail("the test timed out after 120 s")
            return False
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return False
    return True


def run(ctx, result):
    bad = source_rules(ctx) + math_rules(ctx)
    for b in bad:
        result.fail(b)
    ran = run_tests(ctx, result)
    if not bad and ran:
        result.summary = "tests pass; vendored sources and their build hold"
    elif bad:
        result.summary = "%d problem(s)" % len(bad)
