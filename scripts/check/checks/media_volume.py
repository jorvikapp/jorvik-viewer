"""Regression guard for the media volume controls (#1610): the master Media slider and mute, a media's
own volume and its falloff with distance must reach the sound of web media (CEF) on every platform.

Chromium plays a page's sound from its audio service, a utility process the CEF browser process
(SLPlugin) launches -- not from SLPlugin itself. On Windows dullahan keeps the audio service in process
only with force_wave_audio, which #1538 turned off, so the volume catcher's sessions-of-this-pid match
found nothing and no media volume control did anything. The catchers now match the plugin's process
tree (the plugin and its descendants), per plugin, so each media keeps its own volume.

Tests (scripts/check/test_media_volume.cpp, built on the host):
  * volume_catcher_util.h isInProcessTree: the plugin, its audio-service child, a zygote grandchild
    match; another media's plugin tree, the viewer, unrelated apps, pid 0, cycles and over-deep chains
    do not; the rate-limited log the plugin sends to the viewer (per-key interval, held-back count,
    bounded queue and key table);
  * llmediavolume.h llmedia_effective_volume: master x media volume, mutes, MediaRollOffMin / Max,
    attenuation falling with distance and never above 1, "only audible" media.
Negative guard: PipeWire sets soft volumes, never the stream's master SPA_PROP_volume (WirePlumber stores and
restores that per stream key: one muted TV would mute every later CEF stream).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "media-volume"
STAGE = "source"
DESCRIPTION = "media volume: per-plugin process-tree stream matching, volume combine, catcher log (tests)"
GUARDS = ("Media volume slider, mute, a TV's own volume or its distance falloff doing nothing (the catcher "
          "matching no stream, #1610), one media's volume applied to another's, or volume problems that leave "
          "no trace in Slipstream.log.")

UTIL = "indra/media_plugins/cef/volume_catcher_util.h"
VOLUME = "indra/newview/llmediavolume.h"
TEST = "scripts/check/test_media_volume.cpp"
PIPEWIRE = "indra/media_plugins/cef/linux/volume_catcher_pipewire.cpp"


def _code(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        text = f.read()
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _wiring(ctx):
    """Negative guard: PipeWire never sets the stream's master SPA_PROP_volume."""
    problems = []
    pw = _code(ctx, PIPEWIRE)
    if re.search(r"\bSPA_PROP_volume\b", pw):
        problems.append("%s: set soft volumes, never SPA_PROP_volume (WirePlumber persists a stream's volume per "
                        "stream key: it would leak to every later CEF stream)" % PIPEWIRE)
    return problems


def run(ctx, result):
    missing = [p for p in (UTIL, VOLUME, TEST, PIPEWIRE)
               if not os.path.exists(ctx.path(p))]
    if missing:
        result.fail("missing: " + ", ".join(missing))
        result.summary = "files missing"
        return
    problems = _wiring(ctx)
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        for p in problems:
            result.fail(p)
        result.warn("no C++ compiler: media volume tests not run")
        result.summary = "skipped (no compiler)"
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_media_volume")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pthread",
                            "-I" + ctx.path("indra/media_plugins/cef"), "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), "-o", exe], capture_output=True, text=True)
        if c.returncode:
            problems.append("compile failed:\n" + c.stdout + c.stderr)
        else:
            r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
            if r.returncode:
                problems.append(r.stdout + r.stderr)
    for p in problems:
        result.fail(p)
    result.summary = ("%d problem(s)" % len(problems) if problems
                      else "process-tree matching, volume combine and catcher log tests pass; PipeWire sets no master volume")
