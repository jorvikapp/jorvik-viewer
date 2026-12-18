"""Settings owner round3: the generated range table is current, the removed credit lists stay gone, and the CPU fixture passes."""
import os,subprocess,tempfile
NAME='settings-round3'
STAGE='source'
DESCRIPTION='Settings round3: generated ranges current, removed credit lists gone, CPU fixture'
GUARDS='A stale generated range table and removed credit lists coming back.'
def run(ctx,result):
    generated=subprocess.run(['python3',ctx.path('scripts/ui/settings_round3_ranges.py'),'--check'],capture_output=True,text=True)
    if generated.returncode:result.fail(generated.stderr or generated.stdout)
    source=open(ctx.path('indra/newview/ssnewuisettingspanels.cpp')).read()
    about=source[source.index('    void about('):source.index('    void debug(')]
    for forbidden in ('alchemy_supporter_names','contrib_names','alchemy_credits_tab','sl_credits_tab'):
        if forbidden in about or forbidden in open(ctx.path('indra/newview/skins/default/xui/en/floater_about.xml')).read():result.fail('Removed credit list returned: '+forbidden)
    scratch=os.path.expanduser('~/.cache/slipstream-build-tmp/settings-round3');os.makedirs(scratch,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch,prefix='cpu-') as directory:
        executable=os.path.join(directory,'round3')
        build=subprocess.run(['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-Wall','-Wextra','-Werror','-I'+ctx.path('indra/newview'),'-I'+ctx.path('indra/llcommon'),ctx.path('scripts/check/test_settings_round3.cpp'),'-o',executable],env=dict(os.environ,TMPDIR=directory),capture_output=True,text=True)
        if build.returncode:result.fail(build.stderr);return
        fixture=subprocess.run(['nice','-n','19',executable],capture_output=True,text=True)
        if fixture.returncode:result.fail(fixture.stderr+fixture.stdout);return
        result.summary=fixture.stdout.strip()
