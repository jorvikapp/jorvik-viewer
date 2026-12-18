"""Report a problem (formerly Logs & Reports) in the native Settings: the screenshot preview appears, and notes do not overlap rows.

Owner report 2026-11-28, Settings > Logs & Reports (now the "Report a problem" page):
  1. "I don't see the screenshot it's supposed to take for a report." The capture ran (rawSnapshot in
     the log), but the page asked the atlas for its picture once, in a full pass, before the picture
     was on the GPU; a waiting picture uploads only while it is asked for (ssrmluiwaiting.h) and
     nothing asked again, so no preview ever appeared (Retake and the interface box likewise).
  2. "Overlapping text in a lot of places." Every text note (a label, a status line) was laid out with
     "flex: 1 1 100%" inside the card's flex column: the box collapsed to its padding and its text was
     drawn over the next row.

Compiles scripts/check/test_newui_prefs_report.cpp with the host C++ compiler and runs it (the preview
tracker: pending, shown once, given up once after 10 s, a new shot restarting; the preview card's tabs,
frame and escaping; an empty output text hidden instead of its "Status text" label).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-prefs-report"
STAGE = "source"
DESCRIPTION = "Settings > Report a problem: screenshot preview polling and note spacing (compiled tests)"
GUARDS = ("A report screenshot preview that never appears (asked for once, before it was on the GPU), and "
          "Settings notes drawn over the row below them.")

HEADER = "indra/newview/ssnewuiprefsreport.h"
TEST = "scripts/check/test_newui_prefs_report.cpp"


def run(ctx, result):
    for rel in (HEADER, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the preview tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_prefs_report")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    if tested:
        result.summary = "preview tests pass"
