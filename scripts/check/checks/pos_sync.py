"""Regression guard for avatar position sync over the helper (#1417, #1526).

Two halves:
  * compiles scripts/check/test_pos_sync.cpp against indra/newview/slpossyncmath.h with the host
    C++ compiler and runs it: the body never carries identity (a key in it rejects the line),
    the receiver's 2 m rejection and ease back to sim placement, the per-avatar table's cap and
    expiry, sequence order, and the share option / RLV gate; and for #1526 (moving avatars
    rubber-banded): the sender sends nothing while moving, a still line only once settled and
    exactly one release (flagged S) on the move; the receiver draws still lines only, lets go
    on the first frame the sim moves the avatar or a release arrives, and hands the offset back
    with the sim's motion (never against it, never a pop);
  * two source guards for what the fixture cannot see: the [POS_CHANNEL] placeholder is filled in (a missing one
    stops the helper compiling, which kills the bridge for the session), and the viewer takes the sender from the
    helper's prefix, never from the line's body.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "pos-sync"
STAGE = "source"
DESCRIPTION = ("position sync: sim identity, 2 m bound, table cap/expiry, share gate (#1417); "
               "stationary-only sends, release on movement (#1526); [POS_CHANNEL] filled in, sender from the prefix")
GUARDS = ("Another avatar moved by a forged or modified sender; a shared position drawn more than "
          "2 m from the sim's; unbounded per-avatar state; position sent with sharing off or under "
          "RLV location restrictions; a helper that fails to compile; moving avatars rubber-banding "
          "because positions are sent or drawn while they move, or the correction is not released "
          "(or eased back against the motion) when they start moving (#1526).")

LSL = "indra/newview/app_settings/slbridge/slipstream_helper_ext.lsl"   # position sync lives in the extras script


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def check_lsl(ctx, result):
    text = read(ctx, LSL)
    bridge = read(ctx, "indra/newview/slbridge.cpp")
    if "[POS_CHANNEL]" in text and '"[POS_CHANNEL]"' not in bridge:
        result.fail("slbridge.cpp: loadScriptSource() does not fill in [POS_CHANNEL]; the helper would not compile")


def check_viewer(ctx, result):
    src = read(ctx, "indra/newview/slpossync.cpp")
    m = re.search(r"void SLPosSync::onLine\(const std::string& rest\)\s*\{(.*?)\n\}", src, re.S)
    if not m:
        result.fail("slpossync.cpp: no SLPosSync::onLine")
    elif "rest.substr(0, bar)" not in m.group(1) or "parseFields(rest.substr(bar + 1)" not in m.group(1):
        result.fail("slpossync.cpp: onLine must take the sender from the helper's prefix and parse "
                    "only the fields after it")


def run_fixture(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: position sync fixtures not run")
        return False
    src = ctx.path("scripts/check/test_pos_sync.cpp")
    inc = ctx.path("indra/newview")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_pos_sync")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-I" + inc, src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("compile failed:\n" + c.stdout + c.stderr)
            return False
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return False
    return True


def run(ctx, result):
    for rel in (LSL, "indra/newview/slpossync.cpp", "indra/newview/slpossyncmath.h",
                "scripts/check/test_pos_sync.cpp"):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing (position sync, #1417)" % rel)
            result.summary = "position sync missing"
            return
    ran = run_fixture(ctx, result)
    check_lsl(ctx, result)
    check_viewer(ctx, result)
    result.summary = ("fixtures + [POS_CHANNEL] / sender-prefix guards" if ran else "[POS_CHANNEL] / sender-prefix guards (no compiler)")
