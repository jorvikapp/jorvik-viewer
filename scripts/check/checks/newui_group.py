"""The native Group window (#703, boards 25, 25b, 25c, 25d and 25e): indra/newview/ssnewuigrouprules.h.

Compiles scripts/check/test_newui_group.cpp with the host C++ compiler (plain and -ffast-math) and runs it: the
chips under the name, the actions and the more menu (member, owner, RLVa, not a member), the tabs, the join
strip's words, the members list (order, filters, search, when) and a member's menu (the classic members tab's
eject / ban / role rules), the notices list, the "You in this group" rows, and Roles (what may change in a role,
the abilities' groups and words, the ban list's companions, the draft and its member changes, the ban list, Assign
role's checks), Land (the parcels' words, the totals, You give refused with its reason, the money reports a week at a
time, a sale in words) and Experiences (the rating, none).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "newui-group"
STAGE = "source"
DESCRIPTION = "Group window: chips, actions, tabs, join, members, notices, roles, land, experiences tested; routing and data paths"
GUARDS = ("A group window that offers what the server refuses (members or notices to a non-member, eject of an owner), "
          "or one that drops the classic group floater's notices.")

HEADER = "indra/newview/ssnewuigrouprules.h"
TEST = "scripts/check/test_newui_group.cpp"


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: group tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_newui_group")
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
    if tested:
        result.summary = "chips / actions / tabs / join / members / notices / settings tests pass"
