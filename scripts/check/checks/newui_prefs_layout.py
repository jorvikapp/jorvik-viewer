"""Compact Settings tabs, dependencies, original actions and existing GPU work badges."""
import csv,importlib.util,json,os,subprocess,tempfile
NAME='newui-prefs-layout'
STAGE='source'
DESCRIPTION='compact Settings reachability, dependencies, numeric sliders and cost accounting'
GUARDS='Hidden-tab targets, lost controls, wrong parent gates and additive GPU claims.'

def run(ctx,result):
    catalog=json.load(open(ctx.path('design/prefs-impl/catalog.json')))
    if any(not row.get('tab') for row in catalog['controls']):result.fail('Placement missing a tab')
    spec=importlib.util.spec_from_file_location('settings_layout',ctx.path('scripts/ui/settings_layout.py'));module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    registry={row['raw_id']:row['kind'] for row in csv.DictReader(open(ctx.path('design/perfstats-options/gpu-scopes.csv')))}
    for key,passes,_ in module.COSTS:
        for scope in passes.split('|'):
            if not scope or scope=='$graphics-span':continue
            if scope not in registry:result.fail('Unknown cost scope '+scope)
            elif 'boundary' in registry[scope] or 'derived sum' in registry[scope]:result.fail('Non-duration source used for cost '+scope)
    scratch=os.path.expanduser('~/.cache/slipstream-build-tmp');os.makedirs(scratch,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='prefs-layout-',dir=scratch) as directory:
        exe=os.path.join(directory,'layout')
        build=subprocess.run(['nice','-n','19',os.environ.get('CXX','c++'),'-std=c++17','-O0','-I'+ctx.path('indra/newview'),ctx.path('scripts/check/test_newui_prefs_layout.cpp'),'-o',exe],text=True,capture_output=True,env=dict(os.environ,TMPDIR=directory))
        if build.returncode:result.fail(build.stdout+build.stderr);return
        fixture=subprocess.run(['nice','-n','19',exe],text=True,capture_output=True)
        if fixture.returncode:result.fail(fixture.stdout+fixture.stderr);return
    result.summary=fixture.stdout.strip()
