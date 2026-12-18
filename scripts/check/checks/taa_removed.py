"""Regression guard for the removal of our TAA resolve: FSR 3.1 / DLSS are the only temporal anti-aliasing.

Compiles scripts/check/test_taa_removed.cpp with the host C++ compiler and runs it: the upscaler mode the
renderer runs for each setting / device combination (indra/newview/vkgfx/llupscalermode.h, llups::effectiveMode:
a legacy RenderFSAAType 3 is FSR Native AA, an upscaler that cannot run is off) and the one-time move of TAA
users (llups::migrate: DLAA where DLSS is available, else FSR Native AA; Antialiasing becomes SMAA).

Source rules (negative guards only):
  GLOW    no glowLowResWanted / mTaaGlowLo / mGlowUpscalerRan / RenderVKGlowTemporalLowRes; the glow temporal and
          sharpening pipelines are not built inside a TAA block.
  GONE    our TAA resolve is gone: no clean_taa.comp (file or SPIR-V manifest row), no recordTAA / ensureTAA / TAA
          history / sets / pipeline / param-ring region / its settings, and no "p_taa" GPU timer.
  UI      the Antialiasing lists (Preferences "fsaa", Photo Studio catalog) offer no TAA (value 3); no tooltip says an
          upscaler "turns TAA on"; the Preferences, the bug report, the perf capture and the GPU-lost settings line
          no longer name RenderVKTAA.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "taa-removed"
STAGE = "source"
DESCRIPTION = "FSR / DLSS are the only temporal anti-aliasing: mode rules (compiled tests); the removed TAA resolve stays gone"
GUARDS = ("The TAA resolve or its settings coming back, a TAA user left without anti-aliasing, or a legacy "
          "RenderFSAAType 3 meaning no AA.")

HEADER = "indra/newview/vkgfx/llupscalermode.h"
TEST = "scripts/check/test_taa_removed.cpp"


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


RENDERER = "indra/newview/vkgfx/llcleanrenderervk.cpp"
RENDERER_H = "indra/newview/vkgfx/llcleanrenderervk.h"


def source_rules(ctx):
    """Negative guards only: the removed TAA's code, settings and UI do not come back."""
    bad = []
    cpp = read(ctx, RENDERER)
    hdr = read(ctx, RENDERER_H)
    app = read(ctx, "indra/newview/llappviewer.cpp")
    xml = read(ctx, "indra/newview/app_settings/settings.xml")

    # GLOW
    for name in ("glowLowResWanted", "mTaaGlowLo", "mGlowUpscalerRan", "RenderVKGlowTemporalLowRes"):
        if name in cpp or name in hdr or name in xml:
            bad.append("GLOW: %s is still referenced" % name)
    if "// ---- TAA resolve" in cpp:
        bad.append("GLOW: the glow temporal / sharpening pipelines still sit in the TAA resolve's init block")

    # GONE
    if os.path.exists(ctx.path("indra/vkclean/shaders/clean_taa.comp")):
        bad.append("GONE: indra/vkclean/shaders/clean_taa.comp still exists")
    if "clean_taa" in read(ctx, "indra/vkclean/regen_world_spv.py"):
        bad.append("GONE: regen_world_spv.py still builds clean_taa.comp")
    for name in ("recordTAA", "ensureTAA", "mTaaHist", "mTaaAcc", "mTaaPipe", "mDslTaa", "mDsetTaa", "kWorldTaa",
                 "mTaaRgn", "kTaaParams", "RenderVKTAADebug", "RenderVKTAAStability"):
        if name in cpp or name in hdr:
            bad.append("GONE: %s is still in the renderer" % name)
    for key in ("RenderVKTAADebug", "RenderVKTAAStability"):
        if "<key>%s</key>" % key in xml:
            bad.append("GONE: settings.xml still declares %s" % key)
    for root, _dirs, files in os.walk(ctx.path("indra/newview")):
        for f in files:
            if f.endswith((".cpp", ".h")):
                with open(os.path.join(root, f), encoding="utf-8", errors="replace") as fh:
                    if '"p_taa"' in fh.read():
                        bad.append("GONE: \"p_taa\" is still named in %s" % os.path.relpath(os.path.join(root, f), ctx.path(".")))

    # UI
    xui = "indra/newview/skins/default/xui/en/"
    # Photo Studio's Scene page is the catalog's now (#1669): no item of any of its lists is TAA
    if '{ "TAA",' in read(ctx, "indra/newview/slphotostudiocatalog.h"):
        bad.append("UI: Photo Studio's catalog still offers TAA")
    t = read(ctx, xui + "floater_preferences_graphics_advanced.xml")
    m = re.search(r'<combo_box[^>]*name="fsaa".*?</combo_box>', t, re.S)
    if m and (re.search(r'value="3"', m.group(0)) or ">TAA<" in m.group(0) or 'label="TAA"' in m.group(0)):
        bad.append("UI: floater_preferences_graphics_advanced.xml's fsaa still offers TAA")
    for root, _dirs, files in os.walk(ctx.path(xui)):
        for f in files:
            with open(os.path.join(root, f), encoding="utf-8", errors="replace") as fh:
                if "turns TAA on" in fh.read():
                    bad.append("UI: %s still says an upscaler turns TAA on" % f)
    for f in ("indra/newview/llfloaterpreferencesgraphicsadvanced.cpp", "indra/newview/llfloaterreportbug.cpp",
              "indra/newview/llvkperfcapture.cpp"):
        if '"RenderVKTAA"' in read(ctx, f):
            bad.append("UI: %s still names RenderVKTAA" % f)
    gpu_lost = re.search(r"static const char\* const kSettings\[\] = \{(.*?)\};", app, re.S)
    if gpu_lost and '"RenderVKTAA"' in gpu_lost.group(1):
        bad.append("UI: llappviewer.cpp's GPU-lost settings line still names RenderVKTAA")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: upscaler mode tests not run")
        result.summary = "not run"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_taa_removed")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "tests pass; the removed TAA stays gone"
