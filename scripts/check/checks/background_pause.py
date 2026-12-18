"""Background pause ("Pause rendering while not focused", BackgroundPauseRendering; #1516 workaround).

Compiles and runs scripts/check/test_background_pause.cpp (slbackgroundpause.h + llcleanassetlife.h):
the decision and its exceptions, the frame phases (the last frame renders, then none; the resume work
once), the housekeeping cadence, the pause-excluded clock under the asset release grace and the
texture age clock, and the paused retire drain (polled, once per pause, never the current slot).
The paused VRAM ladder (step-down only) is fixture 7 of the vram-ladder check.
"""
import os
import subprocess
import tempfile

NAME = 'background-pause'
STAGE = 'source'
DESCRIPTION = 'Pause rendering while not focused: decision, phases, liveness-clock freeze, paused retire drain'
GUARDS = ('A paused viewer that still renders or spins a core; a pause that evicts the scene it froze (the asset '
          'grace or texture ages counting paused time) and reloads it on resume; freed memory that never goes '
          'back to the driver while no frame retires it; a ladder that restores, exhausts or hard-steps while '
          'paused.')

def run(ctx, result):
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='bgpause-', dir=scratch) as directory:
        executable = os.path.join(directory, 'bgpause')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                '-I' + ctx.path('indra/newview'), '-I' + ctx.path('indra/llcommon'),
                                ctx.path('scripts/check/test_background_pause.cpp'), '-o', executable],
                               text=True, capture_output=True, env=dict(os.environ, TMPDIR=directory))
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
    result.summary = 'decision, phases, cadence, liveness-clock freeze and paused retire drain PASS'
