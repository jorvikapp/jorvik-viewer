"""Native Preferences retains the frozen design inventory and every current source addition."""
import os
import subprocess
import tempfile

NAME = 'newui-prefs'
STAGE = 'source'
DESCRIPTION = 'Preferences catalog, universal navigation, scopes and CPU behavior'
GUARDS = 'Missing Preferences placements, silently lost additions, incorrect scope filters or search boundaries.'


def run(ctx, result):
    catalog = subprocess.run(['nice', '-n', '19', 'python3', ctx.path('scripts/ui/prefs_catalog.py'), '--check'],
                             text=True, capture_output=True)
    if catalog.returncode:
        result.fail(catalog.stdout + catalog.stderr)
        return
    # r4: every visible Settings row has its tip card text, short enough for the card (settings_tips.py
    # lists any justified exception in EXEMPT).
    tips = subprocess.run(['python3', ctx.path('scripts/ui/settings_tips.py'), '--check'], text=True, capture_output=True)
    if tips.returncode:
        result.fail(tips.stdout + tips.stderr)
    # Small, serial, dependency-free CPU fixture; never a viewer object or configured build.
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='prefs-check-', dir=scratch) as directory:
        executable = os.path.join(directory, 'prefs-model')
        command = ['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0',
                   '-I' + ctx.path('indra/newview'), ctx.path('scripts/check/test_newui_prefs.cpp'), '-o', executable]
        build = subprocess.run(command, text=True, capture_output=True)
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        fixture = subprocess.run(['nice', '-n', '19', executable], text=True, capture_output=True)
        if fixture.returncode:
            result.fail(fixture.stdout + fixture.stderr)
            return
        searcher = os.path.join(directory, 'prefs-search')
        build = subprocess.run(['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-O0', '-Wall', '-Wextra',
                                '-I' + ctx.path('indra/newview'), ctx.path('scripts/check/test_newui_prefs_search.cpp'), '-o', searcher],
                               text=True, capture_output=True)
        if build.returncode:
            result.fail(build.stdout + build.stderr)
            return
        searched = subprocess.run(['nice', '-n', '19', searcher], text=True, capture_output=True)
        if searched.returncode:
            result.fail(searched.stdout + searched.stderr)
            return
    result.summary = catalog.stdout.strip() + '; ' + fixture.stdout.strip() + '; ' + searched.stdout.strip()
