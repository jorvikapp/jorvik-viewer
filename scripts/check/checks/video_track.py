"""Regression guard for Video Studio (#1668): the track math, the ride, the recorder's clock, and three invariants.

Compiles scripts/check/test_video_track.cpp and scripts/check/test_video_frames.cpp (the no-encoder path's
Motion-JPEG AVI: frame order, RIFF / idx1 sizes, JPEG chunks, optional PNGs) with the host C++ compiler and
runs them. The track test covers: straight and curved rails
(both sides, tilted), the bend handle's radius, easing (continuous, monotonic, the right cruise speed), repeat
modes, the cart's aim (along / target / blend, no roll), the gizmos' drag math, the recorder's clock (preroll,
fixed step, dropped frames, the end of a ride).

Source rules (negative guards and a default):
  LOCAL    the track is client-local: the studio's files never send to the region or touch the selection
           (no message system, no LLSelectMgr calls, no object updates).
  REPLAY   SLInstantReplay stays default off (settings.xml and the code's cached default).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "video-track"
STAGE = "source"
DESCRIPTION = "Video Studio: track / ride / aim / recorder clock tests (compiled); track never sent; replay off"
GUARDS = "A camera track sent to the region, instant replay on by default, or ride / clock math that drifts."

HEADER = "indra/newview/slvideotrack.h"
TEST = "scripts/check/test_video_track.cpp"
STUDIO = "indra/newview/slvideostudio.cpp"
VIEW = "indra/newview/slvideostudioview.cpp"
RECORDER_H = "indra/newview/slvideorecorder.h"
RECORDER = "indra/newview/slvideorecorder.cpp"
REPLAY = "indra/newview/llinstantreplay.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"
FRAMES_TEST = "scripts/check/test_video_frames.cpp"
FRAMES = "indra/newview/slvideoframes.cpp"

# Anything that reaches the region or the object selection.
SENDS = [r"gMessageSystem", r"sendReliableMessage", r"\bnewMessage(?:Fast)?\s*\(", r"sendMultipleUpdate",
         r"LLSelectMgr::getInstance\(\)\s*->", r"LLSelectMgr::instance\(\)", r"\bsendUpdate\s*\(", r"\bselectObject",
         r"LLCoreHttpUtil", r"\bgAgent\.send", r"\bsendObjectUpdate"]


def _code(ctx, rel):
    """The file without comments ("" when it is missing)."""
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return re.sub(r"//[^\n]*|/\*.*?\*/", "", f.read(), flags=re.S)
    except OSError:
        return ""


def source_rules(ctx):
    bad = []
    for rel in (HEADER, STUDIO, VIEW, RECORDER_H, RECORDER):
        c = _code(ctx, rel)
        if not c:
            bad.append("LOCAL: %s is missing" % rel)
            continue
        for pat in SENDS:
            if re.search(pat, c):
                bad.append("LOCAL: %s uses %s (the track and its recording never reach the region or the selection)"
                           % (rel, pat))
    try:
        with open(ctx.path(SETTINGS), encoding="utf-8") as f:
            settings = f.read()
    except OSError:
        settings = ""
    m = re.search(r"<key>SLInstantReplay</key>\s*<map>(.*?)</map>", settings, flags=re.S)
    if not m or not re.search(r"<key>Value</key>\s*<integer>0</integer>", m.group(1)):
        bad.append("REPLAY: SLInstantReplay must stay default off in settings.xml")
    if 'LLCachedControl<bool> s_on(gSavedSettings, "SLInstantReplay", false)' not in _code(ctx, REPLAY):
        bad.append("REPLAY: %s must read SLInstantReplay with a false default" % REPLAY)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        result.summary = "header missing"
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: video track tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_video_track")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
        # The no-encoder path's video writer (needs libjpeg and libpng on the host; a warning without them).
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_video_frames")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(FRAMES_TEST), ctx.path(FRAMES), "-lpng", "-ljpeg", "-lpthread", "-o", exe],
                               capture_output=True, text=True)
            if c.returncode:
                if "jpeglib.h" in c.stderr or "png.h" in c.stderr or "cannot find -l" in c.stderr:
                    result.warn("libjpeg / libpng not on this host: the AVI writer's tests not run")
                else:
                    result.fail("frames test compile failed:\n" + c.stdout + c.stderr)
                    return
            else:
                r = subprocess.run([exe, tmp], capture_output=True, text=True)
                if r.returncode:
                    result.fail(r.stdout + r.stderr)
                    return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "tests pass; the track stays local, replay is off by default"
