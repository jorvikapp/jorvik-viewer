"""The model window (decision 27, boards 31 to 31e).

  RULES   ssmodel (ssnewuimodelrules.h, host-tested by scripts/check/test_newui_model_window.cpp): each link's
          distance track (full detail to radius / 0.24, medium to / 0.06, low to / 0.03, then lowest), the track's
          scale, and the fee quote's timing (once when read, then about a second after the last change, one at a
          time, Upload only on a quote of exactly the current settings); the settings carried to the other models
          (each keeps its name, its own level files and its physics file); physics by what it does onto the classic
          combo and decomposition parameters; the loader's problems (the unknown bones folded into one), which of
          them stop the upload and where they show; the footer's gate; and every NewUIModel string the rules name
          is in strings.xml.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-model-window"
STAGE = "source"
DESCRIPTION = ("the model window: distance tracks, the fee quote's timing, problems that stop an upload (compiled tests); "
               "every NewUIModel string the rules name exists")
GUARDS = ("A link switching level at the wrong distance, a quote asked on every keystroke or several at once, or "
          "Upload enabled by a quote of older settings.")

DRIVER = "scripts/check/test_newui_model_window.cpp"
RULES_H = "indra/newview/ssnewuimodelrules.h"
STRINGS = "indra/newview/skins/default/xui/en/strings.xml"


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8") as f:
        return f.read()


def run_driver(ctx, result, bad):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: ssmodel not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_newui_model_window")
        comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                               ctx.path(DRIVER), "-o", exe], capture_output=True, text=True)
        if comp.returncode:
            bad.append("RULES: compile failed:\n%s%s" % (comp.stdout, comp.stderr))
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            bad.append("RULES: %s%s" % (r.stdout, r.stderr))


def strings_rules(ctx, bad):
    rules = read(ctx, RULES_H)
    strings = read(ctx, STRINGS)
    keys = sorted(set(re.findall(r'"(NewUIModel\w+)"', rules)))
    if not keys:
        bad.append("RULES: ssnewuimodelrules.h names no NewUIModel strings")
    for k in keys:
        if not re.search(r'<string\s+name="%s"' % re.escape(k), strings):
            bad.append("RULES: %s is named by ssnewuimodelrules.h but missing from strings.xml" % k)


def run(ctx, result):
    bad = []
    run_driver(ctx, result, bad)
    strings_rules(ctx, bad)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "ssmodel rules tests pass; every NewUIModel string the rules name is in strings.xml"
