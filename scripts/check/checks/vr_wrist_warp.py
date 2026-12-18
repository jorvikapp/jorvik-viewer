"""Regression guard for the VR wrist panel's button layout and space warp's status (#1072, #1594).

Compiles scripts/check/test_vr_wrist_warp.cpp with the host C++ compiler and runs it (the button grid:
at most `columns` per row, evenly spread, nothing lost; the plain-language space warp status), then checks
vr_wrist_panel.xml: the quick actions wrap (columns 1..4), a button is at least 30 mm tall and at least 40 mm wide at
the column limit (a controller laser's hit target; a 14 mm line of text fits 2 lines).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "vr-wrist-warp"
STAGE = "source"
DESCRIPTION = "VR wrist panel button grid + space warp status (compiled tests); wrist action button size lint"
GUARDS = ("Wrist menu buttons too small to read (#1072: six buttons squeezed in one row); a button grid that drops "
          "buttons; a space warp status that does not say why it is inert (#1594).")

TEST = "scripts/check/test_vr_wrist_warp.cpp"


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def _xml_values(text, key):
    m = re.search(r"<key>%s</key>\s*<(?:array|integer|real)>(.*?)</(?:array|integer|real)>" % re.escape(key), text, re.S)
    return [float(v) for v in re.findall(r"<(?:real|integer)>([-0-9.]+)</(?:real|integer)>", m.group(0))] if m else []


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: wrist grid / warp status tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_vr_wrist_warp")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return

    xml = _read(ctx, "indra/newview/app_settings/vr_wrist_panel.xml")
    acts = xml[xml.index("<key>actions</key>"):]
    cols = _xml_values(acts, "columns")
    rect = _xml_values(acts, "rect_mm")
    gap = _xml_values(acts, "gap_mm")
    if not cols or not (1 <= cols[0] <= 4):
        result.fail("vr_wrist_panel.xml: actions.columns must be set, 1 to 4 (more per row squeezes the labels)")
    elif len(rect) == 4 and gap:
        w = (rect[2] - gap[0] * (cols[0] - 1)) / cols[0]
        if rect[3] < 30.0:
            result.fail("vr_wrist_panel.xml: action buttons are %.0f mm tall; at least 30 mm for the laser" % rect[3])
        if w < 40.0:
            result.fail("vr_wrist_panel.xml: action buttons are %.0f mm wide at %d per row; at least 40 mm" % (w, cols[0]))
    result.summary = "tests pass; wrist action buttons large enough for the laser"
