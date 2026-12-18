"""Regression guard for alpha textures drawn as opaque cards when their GPU-ready chain stands in for the decode.

2026-12-15 (and the 995be276b1 "opaque cards" build of 2026-12-13): since f2d2f206ad a texture whose GPU-ready
(tier 2) chain covers its demand is never decoded by LL (setVKChainHold). The decode was the only thing that gave
the texture a component count, and face alpha routing reads it (LLPipeline::getPoolTypeFromTE: 2 / 4 = alpha
pool; 0 = opaque). A plain alpha texture's faces -- a worn decal, alpha-masked foliage -- were routed opaque while
the GPU image (from the chain) carried the alpha: solid cards showing the texture's hidden RGB, until something
decoded it. Rules now (indra/llrender/llvkchainchannels.h, fixture scripts/check/test_vk_chain_channels.cpp):

  * a chain lends its channel count to an undecoded texture whenever it is served or holds the decode off
    (LLViewerFetchedTexture::vkAdoptChainChannels / setVKChainHold(.., comps)); a decode's count always wins;
  * no channel count, no hold (vkChainHoldActive): the decode runs;
  * a chain that lacks an alpha the decode has shown is refused (lookup, first image, upgrade, resident image);
  * a face that changes bucket because its texture's alpha arrived late logs a VKAlphaRoute INFO line.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "vk-chain-channels"
STAGE = "source"
DESCRIPTION = ("A GPU-ready chain that replaces LL's decode gives the texture its channel count; chains never "
               "drop a decoded alpha; late alpha re-routes are logged")
GUARDS = ("Worn decals and alpha foliage drawn as opaque cards (hidden RGB showing) when their texture came from "
          "the GPU-ready cache and was never decoded.")


def _read(ctx, rel, result):
    path = ctx.path(rel)
    if not os.path.isfile(path):
        result.fail(rel + " is missing")
        return None
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def run(ctx, result):
    hdr = ctx.path("indra/llrender/llvkchainchannels.h")
    if not os.path.isfile(hdr):
        result.fail("indra/llrender/llvkchainchannels.h is missing: chain-held textures have no channel count again")
        return
    renderer = _read(ctx, "indra/newview/vkgfx/llcleanrenderervk.cpp", result)
    vtex = _read(ctx, "indra/newview/llviewertexture.cpp", result)
    vovol = _read(ctx, "indra/newview/llvovolume.cpp", result)
    if renderer is None or vtex is None or vovol is None:
        return
    # Every hold names the chain's channels (a hold without a count is how the bug happened).
    holds = re.findall(r"setVKChainHold\(([^;]*)\);", renderer)
    if not holds:
        result.fail("llcleanrenderervk.cpp: no setVKChainHold call found (the guard no longer matches the code)")
    for args in holds:
        if args.count(",") < 2:
            result.fail("llcleanrenderervk.cpp: setVKChainHold(" + args + ") passes no channel count")
    if "tex->vkAdoptChainChannels(h.comps)" not in renderer:
        result.fail("llcleanrenderervk.cpp: the first image served from a chain no longer lends its channel count")
    if renderer.count("chainKeepsAlpha(") < 4:
        result.fail("llcleanrenderervk.cpp: a chain path lost its channel check (lookup / first image / upgrade / "
                    "resident image)")
    m = re.search(r"bool LLViewerFetchedTexture::vkChainHoldActive\(\) const\s*\{(.*?)\n\}", vtex, re.S)
    if not m or "holdAllowed(" not in m.group(1):
        result.fail("llviewertexture.cpp: vkChainHoldActive skips the decode without a channel count")
    if "cleanNoteLateAlphaRoute(" not in vovol or "VKAlphaRoute" not in vovol:
        result.fail("llvovolume.cpp: the late alpha re-route log is gone")
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the chain channel fixture not run")
        result.summary = "source rules only (no compiler)"
        return
    src = ctx.path("scripts/check/test_vk_chain_channels.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_vk_chain_channels")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.dirname(hdr),
                            src, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("test_vk_chain_channels.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_vk_chain_channels failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    result.summary = ("chains lend their channels, never drop a decoded alpha; no hold without a count; "
                      "late re-routes logged (fixture + source rules)")
