"""Regression guard for avatar / world textures staying blurry for minutes while their GPU-ready cache chain waits.

2026-12-15 log (RTX 5090, no VRAM pressure): 36-58 thousand "chain left waiting for prep room" a minute, the texture
fetch pipeline idle. Visible pixel jobs waiting for the GPU encoder held 92-94 MiB of the prep service's shared stage
ledger, above the Background lane's 64 MiB ceiling, so no Background chain (first image or upgrade) was ever
admitted -- its copy-chain share included -- while the residency scan told LL the chain covers the texture, so no
decode came either. Two rules now:

  * the prep service admits world copy chains in their own COPY LANE -- own slots, stage and input ledgers
    (Impl::admitSlot, indra/newview/vkgfx/llvktextureprepservice.cpp; warm-login plan), so no pixel job of any
    priority closes it; indra/newview/tests/texture_prep_priority_checks.py runs the production admitSlot on the
    flood cases.
  * a chain that has waited kT2PrepWaitFallbackSec stops vouching for its texture and LL decodes it
    (indra/newview/llgputexprepwait.h, fixture scripts/check/test_t2_prep_wait.cpp).
"""
import os
import shutil
import subprocess
import sys
import tempfile

NAME = "t2-prep-wait"
STAGE = "source"
DESCRIPTION = ("GPU-ready cache chains are admitted past higher-priority pixel floods and fall back to a decode "
               "after waiting too long")
GUARDS = ("Avatar textures blurry for minutes after login in a busy place: cached chains starved of prep room "
          "while LL was told not to decode them.")


def run(ctx, result):
    hdr = ctx.path("indra/newview/llgputexprepwait.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/llgputexprepwait.h is missing: tier-2 chains can wait for prep room forever again")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the prep wait fixtures not run")
        result.summary = "no compiler"
        return
    src = ctx.path("scripts/check/test_t2_prep_wait.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_t2_prep_wait")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.dirname(hdr),
                            src, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("test_t2_prep_wait.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_t2_prep_wait failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    # The production admission (admitSlot) on the cross-priority flood; the generator wants its
    # output directory under the source root.
    gen = ctx.path("indra/newview/tests/texture_prep_priority_checks.py")
    out = tempfile.mkdtemp(prefix=".t2-prep-admission-", dir=ctx.root)
    try:
        r = subprocess.run([sys.executable, gen, "--source-root", ctx.root, "--out", out, "--run"],
                           capture_output=True, text=True)
        if r.returncode:
            result.fail("texture_prep_priority_checks.py failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    finally:
        shutil.rmtree(out, ignore_errors=True)
    result.summary = ("chains admitted past pixel floods of every priority in their own copy lane (production "
                      "admitSlot); waits fall back to a decode after the limit, bounded (fixture)")
