"""#703 decision 16: the default interface size (Automatic) rule and its wiring."""
import os
import subprocess
import tempfile

NAME = 'newui-interface-size'
STAGE = 'source'
DESCRIPTION = ("Automatic interface size: screen / system-scale rule, migration, row choices and caption (compiled tests, "
               "plain and fast-math)")
GUARDS = ("A 4K screen at 100% left at a 2 mm interface, a saved size lost on update, a garbage scale reaching a NaN "
          "compare.")

def run(ctx, result):
    scratch = os.path.expanduser('~/.cache/slipstream-build-tmp')
    os.makedirs(scratch, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='interface-size-', dir=scratch) as directory:
        # Plain and fast-math (the viewer's /fp:fast): a garbage scale must never reach a NaN compare.
        for tag, flags in (('plain', ['-O0']), ('fast-math', ['-O2', '-ffast-math'])):
            executable = os.path.join(directory, 'interface-size-' + tag)
            command = ['nice', '-n', '19', os.environ.get('CXX', 'c++'), '-std=c++17', '-Wall', '-Werror'] + flags + [
                       '-I' + ctx.path('indra/newview'), ctx.path('scripts/check/test_newui_interface_size.cpp'), '-o', executable]
            build = subprocess.run(command, capture_output=True, text=True)
            if build.returncode:
                result.fail(tag + ': ' + build.stdout + build.stderr)
                return
            fixture = subprocess.run(['nice', '-n', '19', executable], capture_output=True, text=True, timeout=60)
            if fixture.returncode:
                result.fail(tag + ': ' + (fixture.stdout + fixture.stderr)[-4000:])
                return
    result.summary = fixture.stdout.strip() + ' (plain and fast-math)'
