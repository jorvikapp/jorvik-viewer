"""Inventory UUID selection, actual input handlers and classic selection/menu adapter fixtures."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

NAME = 'inventory-multiselect'
STAGE = 'source'
DESCRIPTION = 'inventory UUID ranges, actual pointer/keyboard handlers, classic mixed selection filters and async ownership'
GUARDS = ('Selection retargeted by virtualisation/reorder, modifier mistakes, disabled submenu bypass, or pending operation losing its snapshot; '
          'Restore to Last Position on several objects losing its any-qualifies enable, or bulk-sending no-copy items.')


def function(source, signature, body_only=False):
    start = source.index(signature)
    opening = source.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[opening:end] if body_only else source[start:end]


def run(ctx, result):
    root = Path(ctx.path('.'))
    cxx = os.environ.get('CXX') or shutil.which('c++')
    if not cxx:
        result.fail('C++ compiler required for standalone inventory fixtures')
        return
    inventory = (root / 'indra/newview/ssnewuiinventory.cpp').read_text()
    bridges = (root / 'indra/newview/llinventorybridge.cpp').read_text()
    folder = (root / 'indra/llui/llfolderview.cpp').read_text()
    classic = (root / 'scripts/check/inventory_classic_fixture.cpp.in').read_text()
    classic = classic.replace('// ACTUAL_HIDE_CONTEXT', function(bridges, 'void disable_context_entries_if_present(') + '\n' + function(bridges, 'void hide_context_entries('))
    classic = classic.replace('// ACTUAL_GROUP_FILTER', function(bridges, 'void LLFolderViewGroupedItemBridge::groupFilterContextMenu('))
    classic = classic.replace('// ACTUAL_UPDATE_MENU', function(folder, 'void LLFolderView::updateMenuOptions('))
    classic = classic.replace('// ACTUAL_ANCHOR_ENTRY', function(inventory, 'static LLMenuItemGL* entry('))
    classic = classic.replace('// ACTUAL_ANCHOR_GATE', function(inventory, 'bool canCreateAtAnchor('))
    inputs = (root / 'scripts/check/inventory_input_fixture.cpp.in').read_text()
    for marker, signature in [
        ('SYNC', 'bool sync(F64 now)'), ('REBUILD_ORDER', 'void rebuildOrder()'),
        ('KEY', 'bool onKey(KEY key, MASK mask)'), ('FIELD_KEY', 'bool onFieldKey('),
        ('WANTS_DRAG', 'bool wantsDrag('), ('DRAG_MOVE', 'void dragMove('), ('DRAG_END', 'void dragEnd(')]:
        inputs = inputs.replace('// ACTUAL_' + marker, function(inventory, signature).replace(' override', ''))
    inputs = inputs.replace('// ACTUAL_PRESS', function(inventory, 'void pressRow(Rml::Event& e, int slot)', True))
    drag = (root / 'scripts/check/inventory_drag_fixture.cpp.in').read_text()
    drag = drag.replace('// ACTUAL_MODEL_DRAG', function((root / 'indra/newview/llfolderviewmodelinventory.cpp').read_text(), 'bool LLFolderViewModelInventory::startDrag('))
    drag = drag.replace('// ACTUAL_ROOT_DRAG', function(folder, 'bool LLFolderView::startDrag('))
    outputs = root / 'agents/inv-multiselect-artifacts/checks'
    outputs.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='cpu-', dir=outputs) as temporary:
        directory = Path(temporary)
        paths = [('selection', (root / 'scripts/check/test_inventory_selection.cpp').read_text()), ('classic', classic), ('input', inputs), ('drag', drag)]
        for name, source in paths:
            src = directory / (name + '.cpp')
            exe = directory / name
            src.write_text(source)
            compiled = subprocess.run([cxx, '-std=c++17', '-O1', '-Wall', '-Wextra', '-Werror', '-pedantic', '-I' + str(root / 'indra/newview'), str(src), '-o', str(exe)], capture_output=True, text=True)
            if compiled.returncode:
                result.fail(name + ' CPU fixture compile:\n' + compiled.stdout + compiled.stderr)
                return
            ran = subprocess.run([str(exe)], capture_output=True, text=True)
            (outputs / (name + '.log')).write_text(ran.stdout + ran.stderr)
            if ran.returncode:
                result.fail(name + ' CPU fixture:\n' + ran.stdout + ran.stderr)
                return
    # Inventory safety (no-copy items are never bulk-sent, nothing is removed locally by the bulk Restore to Last
    # Position): the two body checks kept from the old source contracts.
    actions = (root / 'indra/newview/llinventoryfunctions.cpp').read_text()
    contracts = {
        'bulk restore skips no-copy at queue and send': function(actions, 'void restore_items_to_world(').count('allowCopyBy') == 1
            and 'allowCopyBy' in function(actions, 'void restore_to_world_idle('),
        'bulk restore removes nothing locally': 'deleteObject' not in function(actions, 'void restore_items_to_world(')
            and 'deleteObject' not in function(actions, 'void restore_to_world_idle('),
    }
    for label, passed in contracts.items():
        if not passed:
            result.fail('source contract: ' + label)
    if not result.failures:
        result.summary = 'UUID selection + actual pointer/keyboard handlers + actual classic mixed/protected filtering, multi-cargo drag CPU fixtures pass; bulk restore never sends no-copy or deletes locally'
