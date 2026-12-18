"""Regression guard for falling precipitation under frame generation (#1517: geometry behind snow / rain warps).

The weather particles (clean_weather.vert / .frag) write neither depth nor motion vectors. Blended into the
scene they reach the generator's world input (the hudless colour), and the generator's flow follows the
flakes while the motion under them says "background": the scene behind falling snow and rain warps and
drags. The fix: on every frame that feeds the generator -- DLSS-G and FSR FG alike, HDR10 and the SDR
layer -- the falling particles leave pass 2b and are drawn after the post chain into the UI layer, through
the scene's own tonemap tail (LLCleanRendererVK::wxLateWanted, LLCleanWeatherVK::recordDrawLate).

Check (glslc -E on the real shaders): the base variants of the weather vertex and fragment shaders (and the splash
and stream twins) hold none of the late-only code -- every late-only line is inside #ifdef WEATHER_LATE -- so frame
generation off keeps its SPIR-V, and the late fragment variant goes through the scene's tonemapTail.
"""
import os
import shutil
import subprocess

NAME = "framegen-weather"
STAGE = "source"
DESCRIPTION = "weather shaders: the base variants hold no frame-generation late code (glslc -E)"
GUARDS = ("#1517: the late precipitation shader code leaking into the base weather SPIR-V (frame generation off "
          "would change), or the late fragment variant losing the scene's tonemap tail.")

FRAG = "indra/vkclean/shaders/clean_weather.frag"
VERT = "indra/vkclean/shaders/clean_weather.vert"


def _preprocess(ctx, path, stage, defines):
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if not glslc:
        return None
    r = subprocess.run([glslc, "-E", "-fshader-stage=" + stage, "--target-env=vulkan1.3", *defines, path],
                       capture_output=True, text=True)
    if r.returncode:
        return "ERROR:" + r.stderr
    return r.stdout


def rules_shaders(ctx, result):
    problems = []
    # The base variants (frame generation off, and the splash / stream twins) must hold no late code.
    late_markers = ("uLateWorld", "uLateExposure", "tonemapTail", "unjitter", "WeatherLateVsPush")
    ran = False
    for rel, stage in ((FRAG, "frag"), (VERT, "vert")):
        for defs in ([], ["-DWEATHER_SPLASH"], ["-DWEATHER_STREAM"]):
            text = _preprocess(ctx, ctx.path(rel), stage, defs)
            if text is None:
                continue
            ran = True
            if text.startswith("ERROR:"):
                problems.append("%s %s: glslc -E failed:\n%s" % (rel, " ".join(defs), text[6:]))
                continue
            leaked = [m for m in late_markers if m in text]
            if leaked:
                problems.append("%s %s: the base variant holds late-only code (%s): frame generation off would "
                                "change its SPIR-V" % (rel, " ".join(defs) or "(base)", ", ".join(leaked)))
        late = _preprocess(ctx, ctx.path(rel), stage, ["-DWEATHER_LATE"])
        if late is not None and not late.startswith("ERROR:") and stage == "frag" and "tonemapTail" not in late:
            problems.append("%s -DWEATHER_LATE: the late variant does not call tonemapTail" % rel)
    if not ran:
        result.warn("no glslc: the base weather variants were not preprocessed (late code leak not checked)")
    return problems


def run(ctx, result):
    for rel in (FRAG, VERT):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            result.summary = "source missing"
            return
    problems = rules_shaders(ctx, result)
    for p in problems:
        result.fail(p)
    result.summary = "base weather variants hold no late code" if not problems else "%d rule(s) broken" % len(problems)
