"""Edit's shared rules (#703, decision 29): indra/newview/slbuildrules.h.

Compiles scripts/check/test_build_rules.cpp with the host C++ compiler (plain and -ffast-math) and runs it: stepping
through links and faces as classic does (and the Link and Faces rows' own stepping), the shape fields each object type
shows, the grid modes of a selection, each tool's options and selection line, and value text.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "build-rules"
STAGE = "source"
DESCRIPTION = "Edit's shared rules: part and face stepping, shape fields, grid modes, tool options, value text"
GUARDS = ("Classic Edit and the new Edit window disagreeing on which part or face comes next, which shape fields an "
          "object shows, or how a value reads.")

HEADER = "indra/newview/slbuildrules.h"
TEST = "scripts/check/test_build_rules.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def price_rule(ctx):
    """PRICE: the rules' default price is the protocol's DEFAULT_PRICE (cross-file constant)."""
    bad = []
    m = re.search(r"kDefaultPrice\s*=\s*(\d+)", _read(ctx, HEADER))
    d = re.search(r"DEFAULT_PRICE\s*=\s*(\d+)", _read(ctx, "indra/llinventory/llsaleinfo.h"))
    if not m or not d or m.group(1) != d.group(1):
        bad.append("PRICE: slbuild::kDefaultPrice is not llsaleinfo.h's DEFAULT_PRICE")
    return bad


def land_rules(ctx):
    """LANDSTROKE / CTRL5 / NOCLASSICROW: the land tools' wiring (#703, decision 30)."""
    bad = []
    brush = _read(ctx, "indra/newview/lltoolbrush.cpp")
    down = brush[brush.find("bool LLToolBrushLand::handleMouseDown"):brush.find("bool LLToolBrushLand::handleHover")]
    send = brush[brush.find("void LLToolBrushLand::brush"):brush.find("bool LLToolBrushLand::handleMouseDown")]
    if "SLLandEdit::terraformAt" not in down or "setMouseCapture" not in down or \
            down.find("SLLandEdit::terraformAt") > down.find("setMouseCapture"):
        bad.append("LANDSTROKE: the brush's mouse down must ask SLLandEdit::terraformAt before it starts a stroke")
    if "SLLandEdit::terraformAt" not in send or send.find("SLLandEdit::terraformAt") > send.find("modifyLandAtPointGlobal"):
        bad.append("LANDSTROKE: each brush send must ask SLLandEdit::terraformAt before modifyLandAtPointGlobal")
    le = _read(ctx, "indra/newview/sllandedit.cpp")
    ta = le[le.find("SLLandEdit::terraformAt"):le.find("bool SLLandEdit::landToolCurrent")]
    if "spot" not in ta or "getHoverParcelWestSouth" not in ta or "getArea" not in ta \
            or "getRegionFromPosGlobal" not in ta or "getAABBMin" in ta:
        bad.append("LANDSTROKE: terraformAt judges the hover parcel only when it covers the spot: its global box, in the "
                   "spot's region, filled by the parcel (else the server decides)")
    menu = _read(ctx, "indra/newview/llviewermenu.cpp")
    sel = menu[menu.find("class LLToolsSelectTool"):]
    sel = sel[:sel.find("/// WINDLIGHT")]
    if "SLBuildMode::showNative()" not in sel or sel.find("SLBuildMode::showNative()") > sel.find("gFloaterTools->openFloater()"):
        bad.append("CTRL5: Tools.SelectTool must try SLBuildMode::showNative before it opens classic's floater")
    for rel in ("indra/newview/ssnewuiwindowwhere.h", "indra/newview/ssnewuiwindowroute.h", "indra/newview/ssnewuilandtools.cpp",
                "indra/newview/ssnewuiwindowkinds.h", "indra/newview/ssnewuiwindow.cpp"):
        if re.search(r"classic Land tools|OpenClassicLandTools", _read(ctx, rel)):
            bad.append("NOCLASSICROW: %s still points to 'Open classic Land tools' (Land is a sub-window)" % rel)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: build rules tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_build_rules")
                c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                                   ["-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe],
                                   capture_output=True, text=True)
                if c.returncode:
                    result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr))
                    return
                r = subprocess.run([exe], capture_output=True, text=True)
                if r.returncode:
                    result.fail("%s: %s%s" % (tag, r.stdout, r.stderr))
                    return
                tested = True
    bad = price_rule(ctx) + land_rules(ctx)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = ("stepping / shape fields / grid modes / options / values tests pass" if tested else "default price agrees")
