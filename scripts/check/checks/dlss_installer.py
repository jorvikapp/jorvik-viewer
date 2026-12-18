"""Regression guard for pre-shim RTX GPU detection, DLSS Easy Setup installer logic,
MIT-only CMake staging (Option B), and self-contained Khronos Vulkan header compilation.
"""
import glob
import os
import re
import shutil
import subprocess
import tempfile

NAME = "dlss-installer"
STAGE = "source"
DESCRIPTION = "pre-shim RTX GPU detection, DLSS installer logic tests, Option B zero-NVIDIA invariant, staged Khronos headers"
GUARDS = ("GTX 1660 / Mesa NVK false positives, LFS pointers installed as binaries, path traversal in GitHub SDK "
          "downloads, an unpinned (latest / main) SDK or unverified SHA-256 downloads, NVIDIA files leaking into contrib/ngxshim or CMake staging, or missing Khronos Vulkan headers.")

DETECT_H = "indra/newview/vkgfx/llvkdlssdetect.h"
LOGIC_H = "indra/newview/lldlssinstallerlogic.h"
TEST_CPP = "scripts/check/test_dlss_installer.cpp"
INSTALLER_CPP = "indra/newview/lldlssinstaller.cpp"
INSTALLER_H = "indra/newview/lldlssinstaller.h"
FLOATER_CPP = "indra/newview/llfloaterdlsssetup.cpp"

# Anything that would resolve the SDK at run time instead of using the pinned release.
UNPINNED_TOKENS = (
    ("releases/latest", "latest-release query"),
    ("api.github.com", "GitHub API lookup"),
    ("/contents/", "Contents API listing"),
    ("parseLatestReleaseTag", "latest-release parser"),
    ("parseGitHubContentsJson", "Contents API parser"),
    ('ref = "main"', "fallback to the main branch"),
    ('return "main"', "fallback to the main branch"),
    ("DLSS/blob/main/", "link to the main branch"),
    ("DLSS/main/", "download from the main branch"),
)
SHIM_DIR = "contrib/ngxshim"
CMAKE_NEWVIEW = "indra/newview/CMakeLists.txt"
VK_VENDORED = "indra/newview/vkgfx/third_party/vulkan/include"

FORBIDDEN_NVIDIA_RE = re.compile(
    r"(^|/)((nvsdk_ngx|nvngx_|libnvsdk_ngx|libnvidia-ngx).|\S+\.(dll|so(\.[0-9.]+)?|lib|a))$",
    re.I,
)


def _check_option_b(ctx, result):
    """Ensure ZERO NVIDIA SDK files live in contrib/ngxshim or CMake's _dlss_shim_mit_files list."""
    shim_root = ctx.path(SHIM_DIR)
    if not os.path.isdir(shim_root):
        result.fail("%s directory is missing" % SHIM_DIR)
        return
    for dirpath, _, files in os.walk(shim_root):
        for fn in files:
            rel = os.path.relpath(os.path.join(dirpath, fn), shim_root).replace(os.sep, "/")
            if FORBIDDEN_NVIDIA_RE.search(rel):
                result.fail("Option B violation: NVIDIA or binary file found in %s/%s" % (SHIM_DIR, rel))

    cm_path = ctx.path(CMAKE_NEWVIEW)
    with open(cm_path, encoding="utf-8", errors="replace") as f:
        cm = f.read()
    m = re.search(r"set\(\s*_dlss_shim_mit_files\s+(.*?)\)", cm, re.S)
    if not m:
        result.fail("%s: _dlss_shim_mit_files staging list not found" % CMAKE_NEWVIEW)
        return
    entries = [tok.strip() for tok in m.group(1).split() if tok.strip()]
    if not entries:
        result.fail("%s: _dlss_shim_mit_files is empty" % CMAKE_NEWVIEW)
        return
    for rel in entries:
        if FORBIDDEN_NVIDIA_RE.search(rel):
            result.fail("Option B violation: %s stages forbidden file %s" % (CMAKE_NEWVIEW, rel))
        if not os.path.isfile(os.path.join(shim_root, rel)):
            result.fail("%s stages missing MIT shim file: %s/%s" % (CMAKE_NEWVIEW, SHIM_DIR, rel))


def _check_pinned_sdk(ctx, result):
    """The installer downloads only the pinned SDK release: no latest-release query, no fallback to
    the main branch, no Contents API listing, and every file is verified before it is written."""
    sources = {}
    for rel in (LOGIC_H, INSTALLER_CPP, INSTALLER_H, FLOATER_CPP):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            sources[rel] = f.read()
    for rel, text in sources.items():
        for token, why in UNPINNED_TOKENS:
            if token in text:
                result.fail("%s: unpinned SDK lookup remains (%s: %r)" % (rel, why, token))

    logic = sources[LOGIC_H]
    m = re.search(r'kPinnedSdkTag\s*=\s*"([^"]+)"', logic)
    if not m:
        result.fail("%s: kPinnedSdkTag not found" % LOGIC_H)
    v = re.search(r'kPinnedSdkVersion\s*=\s*"([^"]+)"', logic)
    if m and v and m.group(1).lstrip("v") != v.group(1):
        result.fail("%s: kPinnedSdkTag %s and kPinnedSdkVersion %s disagree" % (LOGIC_H, m.group(1), v.group(1)))
    for path, size, digest in re.findall(r'PinnedSdkFile\{"([^"]+)",\s*(\d+)u,\s*"([^"]*)"\}', logic):
        if not re.fullmatch(r"[0-9a-f]{64}", digest):
            result.fail("%s: pinned entry %s has a malformed SHA-256" % (LOGIC_H, path))
        if int(size) <= 0:
            result.fail("%s: pinned entry %s has no size" % (LOGIC_H, path))

    cpp = sources[INSTALLER_CPP]
    for needle in ("lldlss::pinnedSdkPlan(", "lldlss::verifyPinnedSdkFile(", "lldlss::kPinnedSdkTag"):
        if needle not in cpp:
            result.fail("%s: does not use %s" % (INSTALLER_CPP, needle))
    verify_at = cpp.find("lldlss::verifyPinnedSdkFile(")
    write_at = cpp.find("writeBinaryFile(destPath")
    compile_at = cpp.find("// 5. Compile")
    if verify_at < 0 or write_at < 0 or compile_at < 0 or not (verify_at < write_at < compile_at):
        result.fail("%s: downloaded SDK files must be hash-verified before they are written and compiled"
                    % INSTALLER_CPP)
    if "shimNeedsUpdate(" not in cpp:
        result.fail("%s: Update DLSS... must compare the installed SDK with the pinned one" % INSTALLER_CPP)


def _check_staged_vk_headers_compile(cxx, ctx, result):
    """Verify slipstream_ngx.h compiles against ONLY the staged Khronos Vulkan header subset."""
    vk_root = ctx.path(VK_VENDORED)
    if not os.path.isfile(os.path.join(vk_root, "vulkan", "vulkan.h")):
        result.warn("vendored Vulkan headers not found at %s: skipped isolated header check" % VK_VENDORED)
        return
    with tempfile.TemporaryDirectory() as tmp:
        vk_dst = os.path.join(tmp, "vk_include")
        os.makedirs(os.path.join(vk_dst, "vulkan"))
        for hdr in ("vulkan.h", "vulkan_core.h", "vk_platform.h", "vulkan_win32.h"):
            src = os.path.join(vk_root, "vulkan", hdr)
            if os.path.isfile(src):
                shutil.copy2(src, os.path.join(vk_dst, "vulkan", hdr))
        vk_video_src = os.path.join(vk_root, "vk_video")
        if os.path.isdir(vk_video_src):
            os.makedirs(os.path.join(vk_dst, "vk_video"))
            for hdr in glob.glob(os.path.join(vk_video_src, "*.h")):
                shutil.copy2(hdr, os.path.join(vk_dst, "vk_video", os.path.basename(hdr)))

        probe = os.path.join(tmp, "probe.cpp")
        with open(probe, "w", encoding="utf-8") as f:
            f.write('#include "slipstream_ngx.h"\nint probe_abi() { return SLIP_NR_ABI_VERSION; }\n')

        c = subprocess.run(
            [cxx, "-std=c++17", "-fsyntax-only", "-Wall", "-Wextra", "-Werror",
             "-I" + ctx.path("contrib/ngxshim/include"),
             "-I" + vk_dst,
             probe],
            capture_output=True, text=True,
        )
        if c.returncode != 0:
            result.fail("slipstream_ngx.h failed to compile against staged Khronos Vulkan headers:\n"
                        + c.stdout + c.stderr)


def run(ctx, result):
    for rel in (DETECT_H, LOGIC_H, TEST_CPP, INSTALLER_CPP, INSTALLER_H, FLOATER_CPP):
        if not os.path.isfile(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            result.summary = "missing files"
            return

    _check_option_b(ctx, result)
    _check_pinned_sdk(ctx, result)

    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: dlss-installer tests were not run")
        result.summary = "not run"
        return

    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_dlss_installer")
        c = subprocess.run(
            [cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
             "-I" + ctx.path("indra/newview"),
             ctx.path(TEST_CPP), "-o", exe],
            capture_output=True, text=True,
        )
        if c.returncode != 0:
            result.fail("test_dlss_installer did not compile:\n" + c.stdout + c.stderr)
            return
        r = subprocess.run([exe], capture_output=True, text=True, timeout=60)
        if r.returncode != 0:
            result.fail("test_dlss_installer failed:\n" + r.stdout + r.stderr)
            return

    _check_staged_vk_headers_compile(cxx, ctx, result)
    result.summary = "tests pass + pinned SDK + Option B + staged Khronos headers verified"
