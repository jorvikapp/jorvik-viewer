"""Regression guard for choppy audio from media on prims (web pages, video on in-world TVs).

The CEF plugin plays a page's sound itself, inside SLPlugin. It used to force Chromium onto the old
waveOut output (force_wave_audio), only because the volume catcher set the TV's volume with
waveOutSetVolume, which reaches waveOut streams alone. waveOut keeps a few short buffers queued, so a
brief stall in the plugin process emptied them and the sound broke up; a live stream also fell
further behind with every gap. Chromium now uses its normal (WASAPI) output, and the Windows volume
catcher sets the volume of the audio sessions of this plugin's process tree (ISimpleAudioVolume),
caught again on pump() so a stream that starts later gets the volume too. Without force_wave_audio
dullahan no longer disables AudioServiceOutOfProcess, so the sessions belong to Chromium's audio
service, a child of SLPlugin: matching the plugin's own pid alone found none (#1610; the
media-volume check guards the process-tree match).

  * media_plugin_cef.cpp never sets force_wave_audio = true (negative guard);
  * windows_volume_catcher.cpp never calls waveOutSetVolume (negative guard).
"""
import re

NAME = "media-audio"
STAGE = "source"
DESCRIPTION = "media audio: Chromium is not forced onto waveOut, the volume catcher never uses waveOutSetVolume"
GUARDS = ("Choppy sound from media on prims (and a live stream drifting behind) because Chromium was forced "
          "onto waveOut for the volume control; a TV volume slider that stops working.")

PLUGIN = "indra/media_plugins/cef/media_plugin_cef.cpp"
CATCHER = "indra/media_plugins/cef/windows_volume_catcher.cpp"


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def _code(text):
    # comments out, so a mention in a comment never satisfies or breaks a rule
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def run(ctx, result):
    problems = []
    plugin = _code(_read(ctx, PLUGIN))
    if re.search(r"force_wave_audio\s*=\s*true", plugin):
        problems.append("%s: force_wave_audio = true puts Chromium on waveOut (choppy sound)" % PLUGIN)

    catcher = _code(_read(ctx, CATCHER))
    if "waveOutSetVolume" in catcher:
        problems.append("%s: waveOutSetVolume reaches waveOut streams only" % CATCHER)

    for p in problems:
        result.fail(p)
    result.summary = "%d problem(s)" % len(problems) if problems else "no forced waveOut, no waveOutSetVolume"
