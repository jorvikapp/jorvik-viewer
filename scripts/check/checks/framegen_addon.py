"""Regression guard for the DLSS add-on's frame generation block (contrib/ngxshim).

Compiles scripts/check/test_framegen_addon.cpp with the host C++ compiler and runs it, also under
ThreadSanitizer where the compiler has it: the per-thread failure text slip_nr_last_error returns (the main thread's
DLSS evaluate and the present thread's frame generation evaluate may fail at once), and fg_caps.h's rules: the
reason frame generation cannot run (NVIDIA's library missing, Windows' GPU scheduling off, the runtime gave no
answer), and that a caller's older, shorter struct gets only the fields that fit.

Negative guards: the add-on carries no leftovers of the throwaway experiment, keeps no shared g_lastError string,
and reads no NVIDIA application id (1.4.0: the driver paces without one, in fullscreen; NGX always gets the project
id); the CMake project version is the library's.
"""
import os
import platform
import re
import shutil
import subprocess
import tempfile

NAME = "framegen-addon"
STAGE = "source"
DESCRIPTION = "DLSS add-on slip_fg block: capabilities and failure text tests, no application id, version agreement"
GUARDS = ("An NVIDIA application id read or passed to NGX again, experiment code left in the add-on, a shared "
          "failure string racing between threads, or the CMake version drifting from the library's.")

ROOT = "contrib/ngxshim"
SOURCE = ROOT + "/src/slipstream_ngx.cpp"
TEST = "scripts/check/test_framegen_addon.cpp"
CMAKE = ROOT + "/CMakeLists.txt"
TSAN_UNSUPPORTED = "unexpected memory mapping"
FORBIDDEN = re.compile(r"spike|fg_spike|slip_dfg|slip_nr_dfg", re.I)


def run(ctx, result):
    # slip_nr_device_extensions is all-or-nothing in the viewer: frame generation's extensions must
    # come from slip_nr_fg_device_extensions, so a GPU lacking one never costs DLSS.
    if os.path.exists(ctx.path(SOURCE)):
        with open(ctx.path(SOURCE), encoding="utf-8", errors="replace") as f:
            text = f.read()
        m = re.search(r"slip_nr_device_extensions\s*\(.*?(?=\nSLIP_NR_API)", text, re.S)
        if not m:
            result.fail("slip_nr_device_extensions not found in %s" % SOURCE)
        elif re.search(r"FrameGeneration|present_metering", m.group(0), re.I):
            result.fail("slip_nr_device_extensions mentions frame generation or present metering "
                        "(they belong in slip_nr_fg_device_extensions)")
    _linux_files(ctx, result)
    for dirpath, _, files in os.walk(ctx.path(ROOT)):
        for fn in files:
            p = os.path.join(dirpath, fn)
            try:
                with open(p, encoding="utf-8") as f:
                    for i, line in enumerate(f, 1):
                        if FORBIDDEN.search(line):
                            result.fail("%s:%d still has experiment code: %s" % (os.path.relpath(p, ctx.root), i, line.strip()))
            except (UnicodeDecodeError, OSError):
                pass
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: the app id tests were not run")
        result.summary = "not run"
        return
    notes = []
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_framegen_appid")
        c = _compile(cxx, ctx, exe, [])
        if c.returncode:
            result.fail("add-on test did not compile:\n" + c.stdout + c.stderr)
            return
        r = _run([exe])
        if r.returncode:
            result.fail(r.stdout + r.stderr)
            return
        # ThreadSanitizer: two threads' failures at once (a shared failure string is a data race).
        tsan = exe + "_tsan"
        if _compile(cxx, ctx, tsan, ["-fsanitize=thread", "-g"]).returncode:
            notes.append("no TSan")
        else:
            setarch = shutil.which("setarch")
            r = _run([setarch, platform.machine(), "-R", tsan] if setarch else [tsan])
            if setarch and r.returncode and r.stderr.startswith("setarch:"):
                r = _run([tsan])
            if r.returncode and TSAN_UNSUPPORTED in r.stderr:
                result.warn("ThreadSanitizer cannot run on this kernel: the add-on test ran without it")
                notes.append("TSan could not run")
            elif r.returncode:
                result.fail("add-on test under ThreadSanitizer (exit %d):\n%s%s" % (r.returncode, r.stdout, r.stderr))
                return
            else:
                notes.append("TSan")
    result.summary = "tests pass (%s)" % ", ".join(notes)


def _compile(cxx, ctx, exe, extra):
    return subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pthread"] + extra +
                          ["-I" + ctx.root, ctx.path(TEST), "-o", exe], capture_output=True, text=True)


def _run(cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=120)
    except subprocess.TimeoutExpired as e:
        return subprocess.CompletedProcess(cmd, 1, e.stdout or "", "timed out after 120 s")


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return None


def _linux_files(ctx, result):
    """Negatives for the removed shared failure string and application id, and the version agreement."""
    src = _read(ctx, SOURCE) or ""
    code = re.sub(r"//[^\n]*|/\*.*?\*/", "", src, flags=re.S)
    if re.search(r"\bstd::string\s+g_lastError\b", code) or "g_lastError" in code:
        result.fail("%s keeps a shared g_lastError (the main thread and the present thread may fail at once): "
                    "use last_error.h" % SOURCE)
    # (1.4.0) no NVIDIA application id: the driver paces without one (in fullscreen), so none is read or passed on
    for word, why in (("nvidia_app_id", "reads an application id file"),
                      ("Application_Identifier_Type_Application_Id", "identifies itself to NGX by an application id"),
                      ("app_id.h", "includes the application id parser")):
        if word in code:
            result.fail("%s %s: the add-on uses the project id only (1.4.0)" % (SOURCE, why))
    if re.search(r"\bNVSDK_NGX_VULKAN_Init\s*\(", code):
        result.fail("%s calls NVSDK_NGX_VULKAN_Init (an application id): use NVSDK_NGX_VULKAN_Init_with_ProjectID" % SOURCE)
    if os.path.exists(ctx.path(ROOT + "/src/app_id.h")):
        result.fail("%s/src/app_id.h is back: the add-on reads no application id" % ROOT)
    # (Task 11b fix 1, M9) the CMake project's version is the library's own
    cm = _read(ctx, CMAKE) or ""
    lib = re.search(r'#define\s+SLIP_NR_LIBRARY_VERSION\s+"([0-9.]+)"', code)
    proj = re.search(r"project\(\s*slipstream_ngx\s+VERSION\s+([0-9.]+)", cm)
    if not lib or not proj or lib.group(1) != proj.group(1):
        result.fail("%s: project(slipstream_ngx VERSION ...) must be the library's version (SLIP_NR_LIBRARY_VERSION %s)"
                    % (CMAKE, lib.group(1) if lib else "?"))
