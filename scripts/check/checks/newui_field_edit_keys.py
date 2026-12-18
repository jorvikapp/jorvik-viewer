"""A new-interface field's editing keys come before the menus' accelerators (#703).

The viewer's Edit menu has Select All, Copy, Cut, Paste, Undo and Redo on Ctrl+A/C/X/V/Z/Y, and the menus take
Ctrl keys before the focused view. While a new-interface field types (a script, a notecard, any text box), those
keys must reach the field: else Ctrl+A selected the world's objects instead of the script's text.

Source rules (a silent runtime regression, no behaviour test without the viewer):
  ROUTE  SSNewUI::handleFieldCommandKey hands Ctrl+A/C/X/V/Z/Y to the typing field (InputView::fieldEditKey)
         after the window's own command keys, and only while a field types.
  ORDER  llviewerwindow.cpp asks handleFieldCommandKey before the menus' accelerators.
"""

NAME = "newui-field-edit-keys"
STAGE = "source"
DESCRIPTION = "Ctrl+A/C/X/V/Z/Y reach a typing new-interface field before the Edit menu takes them"
GUARDS = "Ctrl+A in the script window selecting the world's objects (the Edit menu's Select All) instead of the text."

UI = "indra/newview/ssnewui.cpp"
WINDOW = "indra/newview/llviewerwindow.cpp"


def _read(ctx, rel):
    with open(ctx.root + "/" + rel, encoding="utf-8") as f:
        return f.read()


def _body(text, head):
    at = text.find(head)
    if at < 0:
        return ""
    open_at = text.find("{", at)
    depth = 0
    for i in range(open_at, len(text)):
        depth += text[i] == "{"
        depth -= text[i] == "}"
        if depth == 0:
            return text[open_at:i + 1]
    return ""


def run(ctx, result):
    ui = _read(ctx, UI)
    bad = []
    cmd = _body(ui, "bool SSNewUI::handleFieldCommandKey(KEY key, MASK mask)")
    if "fieldEditKey(" not in cmd:
        bad.append("ROUTE: handleFieldCommandKey does not hand the editing keys to the typing field (InputView::fieldEditKey)")
    elif cmd.find("onCommandKey(") < 0 or cmd.find("onCommandKey(") > cmd.find("fieldEditKey("):
        bad.append("ROUTE: the window's own command keys (Ctrl+S, Ctrl+F) come before the field's editing keys")
    edit = _body(ui, "bool fieldEditKey(KEY key, MASK mask)")
    if not edit:
        bad.append("ROUTE: InputView::fieldEditKey is missing")
    else:
        for letter in "ACXVZY":
            if "'%s'" % letter not in edit:
                bad.append("ROUTE: fieldEditKey does not take Ctrl+%s" % letter)
        if "windowField()" not in edit:
            bad.append("ROUTE: fieldEditKey must act only while a field types (windowField())")
        if "mask != MASK_CONTROL" not in edit:
            bad.append("ROUTE: fieldEditKey takes Ctrl alone (Alt chords are AltGr; Ctrl+Shift+A toggles People)")
        if "(MASK_CONTROL | MASK_SHIFT) && key == 'Z'" not in edit:
            bad.append("ROUTE: fieldEditKey keeps Ctrl+Shift+Z (redo), its one Shift chord")
    win = _read(ctx, WINDOW)
    a, b = win.find("handleFieldCommandKey(key, mask)"), win.find("handleAcceleratorKey(key, mask)")
    if a < 0 or b < 0 or a > b:
        bad.append("ORDER: llviewerwindow.cpp must ask handleFieldCommandKey before the menus' accelerators")
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = "Ctrl+A/C/X/V/Z/Y go to a typing field before the menus; the window's commands first"
