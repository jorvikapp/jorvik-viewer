"""Memory hold-backs: the registry's add / remove / minimum-display / empty no-op behaviour (test_holdbacks.cpp)."""
import os
import subprocess
import tempfile

NAME = 'holdbacks'
STAGE = 'source'
DESCRIPTION = 'Memory hold-back registry (add/remove, minimum display, empty no-op)'
GUARDS = 'Invisible memory hold-backs, flickering notes and empty banners.'

def run(ctx, result):
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='holdbacks-', dir=scratch) as directory:
        executable = os.path.join(directory, 'holdbacks')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra', '-Werror',
                                '-I' + ctx.path('indra/newview'), '-I' + ctx.path('indra/llcommon'),
                                ctx.path('scripts/check/test_holdbacks.cpp'), '-o', executable],
                               text=True, capture_output=True, env=dict(os.environ, TMPDIR=directory))
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
    result.summary = fixture.stdout.strip()
