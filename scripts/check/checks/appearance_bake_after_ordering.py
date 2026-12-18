"""The outfit bake is asked for after the clothing order tags land, and Rebake is sent while editing."""
import re
from pathlib import Path
from checks._admission_fixture import body
NAME = 'appearance-bake-after-ordering'
STAGE = 'source'
DESCRIPTION = 'order tags get a second appearance pass that asks for the bake; Rebake bypasses the editing hold'
GUARDS = ('A layer just put on baked without its order tag and the tagged outfit version never asked for (the layer '
          'is missing until something else changes the outfit); Rebake in the appearance editor doing nothing.')


def code(text):
    """The source without comments, so a comment never satisfies a pattern."""
    return re.sub(r'//[^\n]*|/\*.*?\*/', '', text, flags=re.S)


def run(ctx, result):
    root = Path(ctx.root)
    src = (root / 'indra/newview/llappearancemgr.cpp').read_text()
    need = [
        ('updateAppearanceFromCOF', body(src, 'void LLAppearanceMgr::updateAppearanceFromCOF('), [
            r'new LLUpdateAppearanceOnDestroy\(false, false\)',
            r'bake_after_ordering = updateClothingOrderingInfo\(LLUUID::null, cb\)',
            r'if \(!bake_after_ordering\) second_pass->cancel\(\)',
            r'if \(bake_after_ordering\)\s*deferServerAppearanceUpdate\([^)]*\);\s*else\s*requestServerAppearanceUpdate\(\)',
        ]),
        ('updateClothingOrderingInfo', body(src, 'bool LLAppearanceMgr::updateClothingOrderingInfo('), [
            r'return status\.accepted\(\) && !desc_map\.empty\(\)',
        ]),
        ('requestServerAppearanceUpdate', body(src, 'void LLAppearanceMgr::requestServerAppearanceUpdate()'), [
            r'mAppearanceAdmissionTimer\.setTimerExpirySec\(0\.f\)',
        ]),
        ('admitAppearanceUpdate', body(src, 'void LLAppearanceMgr::admitAppearanceUpdate()'), [
            r'isEditingAppearance\(\) && !mRebakeRequested\) return',
            r'serverAppearanceUpdateCoro, this, _1, mRebakeRequested\)',
        ]),
        ('serverAppearanceUpdateCoro', body(src, 'void LLAppearanceMgr::serverAppearanceUpdateCoro('), [
            r'isEditingAppearance\(\) && !rebake\)',
        ]),
        ('bakeState', body(src, 'LLAppearanceMgr::BakeState LLAppearanceMgr::bakeState()'), [
            r'mBakeAnswerSetAside \? BakeState::UpToDate : BakeState::AfterEditing',
        ]),
        ('handle_rebake_textures', body((root / 'indra/newview/llviewermenu.cpp').read_text(), 'void handle_rebake_textures()'), [
            r'requestRebake\(\)',
        ]),
        ('processAvatarAppearance', body((root / 'indra/newview/llvoavatar.cpp').read_text(), 'void LLVOAvatar::processAvatarAppearance('), [
            r'setAsideBakeAnswer\(\)',
        ]),
    ]
    for where, text, patterns in need:
        text = code(text)
        for pattern in patterns:
            if not re.search(pattern, text):
                result.fail(f'{where}: missing {pattern}')
    result.summary = 'second pass after order tags, deferred bake with fallback, Rebake while editing, set-aside answer state'
