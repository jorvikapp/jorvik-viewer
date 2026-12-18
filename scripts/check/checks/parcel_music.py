"""Parcel music across region and parcel crossings (#1761 / #1655).

Adjacent regions (Bodega Bay) share one music stream. Crossing used to fade it out and back in, ask
again in ask mode, or stop it outright in "do not autoplay" mode (the default) when the stream was
started from the status bar's media button, which does not set the nearby-media panel's
"auto start": optionallyStartMusic stopped whenever the parcel switched, same URL or not.

Compiles and runs scripts/check/test_parcel_music.cpp (slparcelmusic.h): the keep rule (the parcel's
trimmed music URL is the live stream's target; a stopped or fading-out stream is never kept), the
handoff grace for a stop just after a region change, and the deferred stop that fires only if
nothing decided since.
"""
import os
import subprocess
import tempfile

NAME = 'parcel-music'
STAGE = 'source'
DESCRIPTION = 'parcel music: same-URL crossings keep the stream, handoff stops wait a grace, deferred stops cancel'
GUARDS = ('Parcel music that fades out and back in, asks again, or stops when crossing into a region or parcel '
          'with the same stream; a stream that stops for good during a region handoff.')


def run(ctx, result):
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='parcelmusic-', dir=scratch) as directory:
        executable = os.path.join(directory, 'parcelmusic')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                '-I' + ctx.path('indra/newview'),
                                ctx.path('scripts/check/test_parcel_music.cpp'), '-o', executable],
                               text=True, capture_output=True, env=dict(os.environ, TMPDIR=directory))
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
    result.summary = 'keep rule, handoff grace and deferred stop PASS'
