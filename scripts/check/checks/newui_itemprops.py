"""The item Properties window's rules (#703, boards 39 and 39b): indra/newview/ssnewuiitempropsrules.h.

Compiles scripts/check/test_newui_itemprops.cpp with the host C++ compiler (plain and -ffast-math) and runs it: what each
control shows and whether it can change as classic's item panel decides it (LLSidepanelItemInfo::refreshFromItem), merged
over several items, which items a change reaches and the note naming the skipped ones, the sale For sale puts on, and the
kind, date, key, name, price lines.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-itemprops"
STAGE = "source"
DESCRIPTION = "Properties window (boards 39 / 39b): classic's enables, several items merged and skipped, sale, words (compiled tests)"
GUARDS = ("A Properties box that changes what classic's panel would not let change, a change to several items reaching one "
          "you cannot modify without the note saying so, or a mixed value shown as one.")

HEADER = "indra/newview/ssnewuiitempropsrules.h"
TEST = "scripts/check/test_newui_itemprops.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def limits(ctx):
    """LIMITS: the name and description limits are lldbstrings.h's."""
    bad = []
    rules, db = _read(ctx, HEADER), _read(ctx, "indra/llmessage/lldbstrings.h")
    for ours, theirs in (("kNameMax", "DB_INV_ITEM_NAME_STR_LEN"), ("kDescMax", "DB_INV_ITEM_DESC_STR_LEN")):
        a = re.search(r"%s\s*=\s*(\d+)" % ours, rules)
        b = re.search(r"%s\s*=\s*(\d+)" % theirs, db)
        if not a or not b or a.group(1) != b.group(1):
            bad.append("LIMITS: ssitemprops::%s is not lldbstrings.h's %s" % (ours, theirs))
    return bad


# Decision 26: a window's header is its icon and its title, then where it lives and close; nothing else (no label
# beside the title). An item's window shows the item's type icon.
HEADER_SOURCE = "indra/newview/ssnewuiitemprops.cpp"


def header_problems(ctx):
    with open(ctx.path(HEADER_SOURCE), encoding="utf-8") as f:
        text = f.read()
    problems = []
    if "setHeadStatus(" in text:
        problems.append("%s sets a label beside the header's title (decision 26: icon and title only)" % HEADER_SOURCE)
    return problems

def run(ctx, result):
    for p in header_problems(ctx):
        result.fail(p)
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: Properties rules tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_itemprops")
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
    bad = limits(ctx)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = "enables / merge / skip note / sale / words tests pass" if tested else "limits agree"
