"""The new interface's Menu (#703, board 3): generated from the classic menu bar, on the maintainer's Menu.

Compiles and runs, with the host C++ compiler (plain and -ffast-math):
  - scripts/check/test_newui_menu_nav.cpp against indra/newview/ssnewuimenunav.h: the left column from
    the menu bar (Settings, a line, the shown top-level menus in the bar's order, a line, Windows,
    Status bar, Auto-hide bars, then Reset and the classic switch at the bottom), a menu's items as
    rows (classic labels as they are, no separators, the command index's ids), rows per column (a
    second column when long, more past the window's room), and the keys (Up / Down over lines and
    greyed rows, Left / Right between columns, Enter, Esc), typeahead;
  - scripts/check/test_newui_menu.cpp: the top bar's pins as UINewTopPins holds them (bounded, deduplicated);
  - the Menu's actual handleKey / handleText (ssnewuimenus.cpp) pasted into
    scripts/check/newui_menu_navigation_fixture.txt over a stub of its state: every key routes to
    ssmenu::key and the right action (F10 rebindable, Alt+F10 not the Menu's, pin vs run, Page keys,
    Tab, typeahead in both columns, Esc back / close).
"""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

NAME = "newui-menu"
STAGE = "source"
DESCRIPTION = ("Menu (board 3): structure from the classic menu bar, columns, keys (compiled tests); the actual key "
               "methods run against a stub")
GUARDS = ("A Menu that is not the classic menu bar (a made-up section, a lost menu, separators breaking the "
          "columns), a key the Menu loses or leaks, a row that runs or pins another command than Ctrl+K's.")

MENUS = "indra/newview/ssnewuimenus.cpp"


def _method(source, signature):
    begin = source.index(signature)
    brace = source.index("{", begin)
    depth, end = 1, brace + 1
    while depth:
        if source[end] == "{":
            depth += 1
        elif source[end] == "}":
            depth -= 1
        end += 1
    return source[begin:end]


def _build_run(cxx, root, src, exe, extra=()):
    built = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", *extra, "-I" + str(root / "indra/newview"),
                            str(src), "-o", exe], capture_output=True, text=True)
    if built.returncode:
        return "build %s: %s" % (Path(src).name, (built.stdout + built.stderr)[-3000:])
    ran = subprocess.run([exe], capture_output=True, text=True)
    if ran.returncode:
        return "%s: %s" % (Path(src).name, (ran.stdout + ran.stderr)[-3000:])
    return None


def tests(ctx, result):
    root = Path(ctx.path("."))
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++")
    if not cxx:
        result.fail("a host C++ compiler is required for the Menu tests")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        for name, extra in (("nav", ()), ("nav-fast", ("-ffast-math",))):
            err = _build_run(cxx, root, root / "scripts/check/test_newui_menu_nav.cpp", str(Path(tmp) / name), extra)
            if err:
                result.fail(err)
                return False
        err = _build_run(cxx, root, root / "scripts/check/test_newui_menu.cpp", str(Path(tmp) / "pins"))
        if err:
            result.fail(err)
            return False
        source = (root / MENUS).read_text(encoding="utf-8")
        try:
            methods = _method(source, "bool SSNewUIMenus::handleKey(") + "\n" + _method(source, "bool SSNewUIMenus::handleText(")
        except ValueError:
            result.fail("%s: handleKey / handleText not found" % MENUS)
            return False
        fixture = (root / "scripts/check/newui_menu_navigation_fixture.txt").read_text().replace("// ACTUAL_METHODS", methods)
        src = Path(tmp) / "navigation.cpp"
        src.write_text(fixture)
        err = _build_run(cxx, root, src, str(Path(tmp) / "navigation"))
        if err:
            result.fail("the actual key methods: " + err)
            return False
    return True


def run(ctx, result):
    if not tests(ctx, result):
        return
    result.summary = "structure / columns / keys tests pass (plain and fast-math)"
