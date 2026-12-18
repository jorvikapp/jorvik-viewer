"""Regression guard for the viewer importer's key bindings (#1609, #1622, #1659, #1697).

  * compiles scripts/check/test_viewer_import_keys.cpp against indra/newview/slviewerimportkeys.cpp
    (host compiler, system expat) and runs it on the shipped key_bindings.xml: every key mode
    has a name, a written file has each mode block once and keeps <commands> and anything else
    it does not interpret, a file damaged by an import before the fix (no <flycam>, two
    <first_person>) is read and repaired, malformed or hostile files are refused without crashing;
  * lints the viewer source for what the fixture cannot see: the importer's mode enum matches LLViewerInput's,
    the importer's mode tables stay in slviewerimportkeys (MODE_TAGS / MODE_LABELS / keepCommandsSection stay gone),
    and enum-indexed name tables in the importer are unsized (a sized table compiles with a hole that reads as null);
  * compiles scripts/check/test_viewer_import_core.cpp against indra/newview/slviewerimportcore.cpp (host compiler,
    scripts/check/stubs/fsyspath.h in place of the boost-based one) and runs it over synthetic folder trees: every
    platform's source folders resolve, global data follows the source's layout, accounts and their labels, the
    logged-in account match, chat transcript merge (#1689);
  * lints the import plan: its global files come from SourceViewer::global_dir (no "user_settings" paths of its own);
    no import source reads Aurora's settings.json, MFA or keyring data, and only the core reads login_accounts.json.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "viewer-import-keys"
STAGE = "source"
DESCRIPTION = ("viewer import: key_bindings.xml read / write core, mode table, damaged-file repair (#1609); "
               "source discovery, layouts and chat merge (#1689)")
GUARDS = ("A key binding import crashing on a mode without a name, dropping <flycam>, <commands> or "
          "controller bindings, writing a mode block twice, or failing on another viewer's malformed file; "
          "another viewer's folders not found (or the wrong folder read) on one of the three platforms.")

PLAN = "indra/newview/slviewerimportplan.cpp"
CORE = "indra/newview/slviewerimportkeys.cpp"
CORE_H = "indra/newview/slviewerimportkeys.h"
TEST = "scripts/check/test_viewer_import_keys.cpp"
IMPORT_CORE = "indra/newview/slviewerimportcore.cpp"
CORE_TEST = "scripts/check/test_viewer_import_core.cpp"
STUBS = "scripts/check/stubs/fsyspath.h"
SHIPPED = "indra/newview/app_settings/key_bindings.xml"
INPUT_H = "indra/newview/llviewerinput.h"
IMPORT_SOURCES = ("indra/newview/slviewerimportplan.cpp", "indra/newview/slviewerimportcore.cpp",
                  "indra/newview/slviewerimportkeys.cpp", "indra/newview/slfloaterviewerimport.cpp")


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def enum_names(text, enum_re):
    m = re.search(enum_re, text, re.S)
    if not m:
        return None
    body = re.sub(r"//[^\n]*", "", m.group(1))
    return [n.split("=")[0].strip() for n in body.split(",") if n.strip()]


def run_fixture(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: key binding fixtures not run")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_viewer_import_keys")
        c = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-I" + ctx.path("indra/newview"),
                            ctx.path(TEST), ctx.path(CORE), "-o", exe, "-lexpat"],
                           capture_output=True, text=True)
        if c.returncode:
            out = c.stdout + c.stderr
            if "expat.h" in out or "cannot find -l" in out:
                result.warn("expat development files not found: key binding fixtures not run")
                return False
            result.fail("compile failed:\n" + out)
            return False
        r = subprocess.run([exe, ctx.path(SHIPPED)], capture_output=True, text=True)
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return False
    return True


def run_core_fixture(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: importer core fixtures not run")
        return False
    with tempfile.TemporaryDirectory() as tmp:
        stubs = os.path.join(tmp, "stubs")
        os.makedirs(stubs)
        shutil.copy(ctx.path(STUBS), os.path.join(stubs, "fsyspath.h"))
        exe = os.path.join(tmp, "test_viewer_import_core")
        c = subprocess.run([cxx, "-std=c++20", "-O1", "-Wall", "-I" + stubs, "-I" + ctx.path("indra/newview"),
                            ctx.path(CORE_TEST), ctx.path(IMPORT_CORE), "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("importer core fixture: compile failed:\n" + c.stdout + c.stderr)
            return False
        env = dict(os.environ, VIEWER_IMPORT_TMP=os.path.join(tmp, "trees"))
        r = subprocess.run([exe], capture_output=True, text=True, env=env)
        if r.returncode:
            result.fail("importer core fixture:\n" + r.stdout + r.stderr)
            return False
    return True


def check_plan_paths(ctx, result):
    """The plan reads another viewer's global files through SourceViewer::global_dir: the layout decides where
    they are (LL user_settings/, Alchemy's XDG config folder, Aurora's config folder)."""
    plan = read(ctx, PLAN)
    for n, line in enumerate(plan.splitlines(), 1):
        code = line.split("//", 1)[0]
        if '"user_settings"' in code:
            result.fail("%s:%d: builds a user_settings path itself; use mViewer.global_dir" % (PLAN, n))


def check_private_files(ctx, result):
    """#1689: Aurora's settings.json (it holds mfa_hash and the rest of its preferences) is never read, and of
    login_accounts.json only the core's readAuroraAccountNames reads username + agent (credentials are in the OS
    keyring, never touched)."""
    for rel in IMPORT_SOURCES:
        if not os.path.exists(ctx.path(rel)):
            continue
        for n, line in enumerate(read(ctx, rel).splitlines(), 1):
            code = line.split("//", 1)[0]
            if '"settings.json"' in code or "mfa" in code.lower() or "keyring" in code.lower():
                result.fail("%s:%d: reads Aurora's settings.json / MFA / keyring data" % (rel, n))
            if '"login_accounts.json"' in code and rel != IMPORT_CORE:
                result.fail("%s:%d: login_accounts.json is read by slviewerimportcore only (labels)" % (rel, n))


def check_viewer(ctx, result):
    ours = enum_names(read(ctx, CORE_H), r"enum\s+EKeyMode\s*\{(.*?)\}")
    theirs = enum_names(read(ctx, INPUT_H), r"enum\s+e_keyboard_mode\s*\{(.*?)\}")
    if not ours or not theirs:
        result.fail("could not read EKeyMode (%s) or EKeyboardMode (%s)" % (CORE_H, INPUT_H))
    elif [n.replace("KEY_MODE_", "MODE_") for n in ours] != theirs:
        result.fail("%s EKeyMode %s does not match LLViewerInput's EKeyboardMode %s" % (CORE_H, ours, theirs))

    plan = read(ctx, PLAN)
    for banned in ("MODE_TAGS", "MODE_LABELS", "keepCommandsSection"):
        if banned in plan:
            result.fail("%s: %s is back; mode names and kept sections belong to slviewerimportkeys" % (PLAN, banned))

    # Name tables indexed by an enum: unsized, so a missing entry fails to compile.
    sized = re.compile(r"^\s*(?:static\s+)?(?:const\s+)?[\w:]+(?:\s*\*)?\s*(?:const\s+)?\w+\s*\[\s*[A-Z_]*COUNT\s*\]\s*=\s*\{", re.M)
    for rel in IMPORT_SOURCES:
        if not os.path.exists(ctx.path(rel)):
            continue
        for m in sized.finditer(read(ctx, rel)):
            line = read(ctx, rel).count("\n", 0, m.start()) + 1
            result.fail("%s:%d: enum-indexed table with an explicit size (use [] and a static_assert)" % (rel, line))


def run(ctx, result):
    for rel in (CORE, CORE_H, TEST, PLAN, SHIPPED, IMPORT_CORE, CORE_TEST, STUBS):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing (viewer import key bindings)" % rel)
            result.summary = "viewer import key core missing"
            return
    ran = run_fixture(ctx, result)
    ran_core = run_core_fixture(ctx, result)
    check_viewer(ctx, result)
    check_plan_paths(ctx, result)
    check_private_files(ctx, result)
    result.summary = ("key fixtures" if ran else "key fixtures NOT run") + ", " + \
                     ("core fixtures" if ran_core else "core fixtures NOT run") + " + lints"
