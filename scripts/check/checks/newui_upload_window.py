"""The Upload window (decision 27, boards 30 to 30e).

  RULES   ssupload (ssnewuiuploadrules.h, host-tested by scripts/check/test_newui_upload_window.cpp): a file's kind
          from its extension and contents (a .txt with a top-level default state is a script; a .glb by its meshes
          and materials), what each row's menu offers, kinds set on several rows at once, lossless at 128 x 128 or
          less, a long sound's parts as the split planner counts them, the footer (items, total, 256 at a time)
          and the Upload label.
"""
import os
import shutil
import subprocess
import tempfile


NAME = "newui-upload-window"
STAGE = "source"
DESCRIPTION = ("the Upload window: kinds read from the files, rows set together, the footer and its label (compiled "
               "tests)")
GUARDS = ("Files sorted into the wrong kind (a notecard uploaded as a script, a .glb's materials lost), a long sound "
          "counted as one item, or an Upload label whose amount differs from what is sent.")

DRIVER = "scripts/check/test_newui_upload_window.cpp"


def run_driver(ctx, result, bad):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: ssupload not run")
        return
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_newui_upload_window")
        comp = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                               ctx.path(DRIVER), "-o", exe], capture_output=True, text=True)
        if comp.returncode:
            bad.append("RULES: compile failed:\n%s%s" % (comp.stdout, comp.stderr))
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            bad.append("RULES: %s%s" % (r.stdout, r.stderr))


def run(ctx, result):
    bad = []
    run_driver(ctx, result, bad)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "ssupload rules tests pass"
