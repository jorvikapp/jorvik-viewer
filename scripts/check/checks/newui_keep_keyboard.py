"""Settings' search field keeps the keyboard while its results come in (new interface, native Settings window).

The native Settings window drives hidden classic Preferences floaters (ssnewuiprefsadapter.cpp). Their onOpen is
written for a floater the user just opened and focuses one of its lines (LLFloaterReportBug::onOpen: its summary;
LLFloaterPreference::onOpen: its filter). The first results page of a search constructs the meta floaters whose
rows it lists (Report a problem among them), so the hidden summary line took the keyboard from the input view; the
input view's onFocusLost blurred the search field, and every letter after the first went nowhere until the field
was clicked again. Classic work done out of sight now runs inside SSNewUIKeepKeyboard (ssnewui.h): the field stays
focused (caret, selection, IME state) and the keyboard comes back to the input view when the work ends.

Source rules (a silent runtime regression, no behaviour test without the viewer):
  FENCE    the input view's onFocusLost asks SSNewUIKeepKeyboard::deferBlur() before it lets the field go; the
           destructor gives the keyboard back to the input view.
  SYNC     the Settings window's sync() holds one before syncPage (every results page, refresh and list preparation).
  OPENS    every SSNewUIPrefsSession function of the adapter that calls a hidden floater's onOpen (directly or through
           beginProxy) holds one before the first call: they also run from event callbacks, outside sync.
"""
import re
from checks import _newui

NAME = 'newui-keep-keyboard'
STAGE = 'source'
DESCRIPTION = "Settings' search keeps its focus: hidden classic floaters never take the keyboard (fenced openers, sync, input view)"
GUARDS = ('Settings search losing focus after the first letter (2026-12: the first results page constructed the hidden '
          'Report a problem floater, whose onOpen focused its summary line and blurred the native field).')

INPUT = 'indra/newview/ssnewui.cpp'
PREFS = 'indra/newview/ssnewuiprefs.cpp'
ADAPTER = 'indra/newview/ssnewuiprefsadapter.cpp'


def run(ctx, result):
    view = _newui.code(_newui.read(ctx, INPUT))
    prefs = _newui.code(_newui.read(ctx, PREFS))
    adapter = _newui.code(_newui.read(ctx, ADAPTER))

    # FENCE
    lost = _newui.block(view, view.find('void onFocusLost() override')) if 'void onFocusLost() override' in view else ''
    defer, leave = lost.find('SSNewUIKeepKeyboard::deferBlur()'), lost.find('leaveField(')
    if not lost or defer < 0 or (leave >= 0 and leave < defer):
        result.fail("ssnewui.cpp: the input view's onFocusLost must ask SSNewUIKeepKeyboard::deferBlur() before it "
                    'lets the field go (leaveField)')
    dtor = view.find('SSNewUIKeepKeyboard::~SSNewUIKeepKeyboard()')
    if dtor < 0 or 'setKeyboardFocus(s->input)' not in _newui.block(view, dtor):
        result.fail('ssnewui.cpp: ~SSNewUIKeepKeyboard must give the keyboard back to the input view')

    # SYNC
    window = _newui.class_body(prefs, 'PreferencesWindow')
    at = window.find('bool sync(F64 now) override')
    sync = _newui.block(window, at) if at >= 0 else ''
    keep, page = sync.find('SSNewUIKeepKeyboard'), sync.find('syncPage(')
    if keep < 0 or page < 0 or keep > page:
        result.fail('ssnewuiprefs.cpp: PreferencesWindow::sync must hold an SSNewUIKeepKeyboard before syncPage')

    # OPENS
    opens = 0
    covered = []   # [begin, end) of the fenced functions' bodies
    for m in re.finditer(r'\bSSNewUIPrefsSession::(\w+)\s*\([^;{]*\)\s*(?:const\s*)?\{', adapter):
        body = _newui.block(adapter, m.start())
        calls = [i for i in (body.find('onOpen('), body.find('beginProxy(')) if i >= 0]
        if not calls:
            continue
        opens += 1
        brace = adapter.find('{', m.start())
        covered.append((brace, brace + len(body)))
        guard = body.find('SSNewUIKeepKeyboard')
        if guard < 0 or guard > min(calls):
            result.fail('ssnewuiprefsadapter.cpp: SSNewUIPrefsSession::%s opens a hidden floater (onOpen) without an '
                        'SSNewUIKeepKeyboard before it' % m.group(1))
    # every onOpen is inside one of those functions, or the beginProxy helper they call
    for m in re.finditer(r'\bonOpen\(', adapter):
        line = adapter[adapter.rfind('\n', 0, m.start()) + 1:adapter.find('\n', m.start())]
        if 'beginProxy' in line:
            continue
        if not any(begin < m.start() < end for begin, end in covered):
            result.fail('ssnewuiprefsadapter.cpp: an onOpen call outside an SSNewUIPrefsSession function: '
                        + line.strip())
    if opens < 3:
        result.fail('ssnewuiprefsadapter.cpp: expected begin, activate and presetLoader to open hidden floaters '
                    '(found %d); update this check if the adapter changed' % opens)

    result.summary = 'search field kept focused: %d hidden-floater openers fenced, sync fenced' % opens
