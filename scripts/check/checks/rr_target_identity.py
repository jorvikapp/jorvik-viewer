"""Guards for the DLSS RR sets' target identity (2026-11-21 DEVICE_LOST, RTX 5090, DLSS RR DLAA at 3840x2088).

LLCleanDlssRRVK keeps its descriptor sets across frames and rewrites them only when ready() sees a different Want
(Targets::operator==). A view handle is not an identity: once a view is destroyed the driver may give a new view the
same handle value. The projector denoiser re-created its MOT 1920x1044 -> 3840x2088, the new view came back with the
freed view's handle, ready() said yes, and the RR guide pass read the freed MOT (READ_INVALID). The two denoiser MOTs
the guide pass binds therefore carry their owner's MOT serial in Targets.

The check compiles the production Targets and operator== (cut from llcleandlssrrvk.h / .cpp) into
scripts/check/test_rr_target_identity.cpp: every word of the struct changed alone must make two targets compare
unequal, and a MOT with the same handle and a new serial must too. Plus the two links the fixture cannot see (kept as
source wiring): rrWant fills both serials from the denoisers' motSerial(), and the denoiser's createImage stamps a
(re-)created MOT with a new serial (mMotSerial).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "rr-target-identity"
STAGE = "source"
DESCRIPTION = "the DLSS RR sets are rewritten when any target changes, a re-created denoiser MOT included (compiled Targets::operator==)"
GUARDS = ("A guide set left naming a freed denoiser MOT because the re-created view got the freed handle back "
          "(GPU READ_INVALID / DEVICE_LOST): a Targets field operator== skips, or the MOT serials not filled / not bumped.")

RR_H = "indra/newview/vkgfx/llcleandlssrrvk.h"
RR = "indra/newview/vkgfx/llcleandlssrrvk.cpp"
REN = "indra/newview/vkgfx/llcleanrenderervk.cpp"
DN = "indra/newview/vkgfx/llcleandenoisevk.cpp"


def _block(text, start):
    """From start through the brace that closes the first "{" after it (plus a trailing ";")."""
    j = text.find("{", start)
    if j < 0:
        return None
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                end = k + 1
                if text[end:end + 1] == ";":
                    end += 1
                return text[start:end] + "\n"
    return None


def _cut(text, head):
    i = text.find(head)
    return _block(text, i) if i >= 0 else None


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    bad = []
    # (wiring) the serials' sources
    want = _cut(read(REN), "LLCleanDlssRRVK::Want LLCleanRendererVK::rrWant(") or ""
    for field in ("giMotSerial", "pdnMotSerial"):
        if not re.search(r"\b%s\s*=[^;]*motSerial\(\)" % field, want):
            bad.append("rrWant does not fill Targets::%s from the denoiser's motSerial()" % field)
    create = _cut(read(DN), "bool LLCleanDenoiserVK::createImage(") or ""
    if not re.search(r"\bmMotSerial\s*=", create):
        bad.append("LLCleanDenoiserVK::createImage does not stamp a (re-)created MOT with a new serial (mMotSerial)")

    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        for b in bad:
            result.fail(b)
        if not bad:
            result.warn("no C++ compiler: Targets::operator== not run (the serials' wiring checked)")
            result.summary = "wiring only"
        return
    targets = None
    hdr = read(RR_H)
    m = re.search(r"^[ \t]*struct Targets\b", hdr, re.M)
    if m:
        targets = _block(hdr, m.start())
    eq = _cut(read(RR), "bool LLCleanDlssRRVK::Targets::operator==(")
    if targets is None or eq is None:
        bad.append("LLCleanDlssRRVK::Targets / its operator== not found (moved? update this check's cut)")
        for b in bad:
            result.fail(b)
        return
    with tempfile.TemporaryDirectory() as tmp:
        tf, ef, exe = os.path.join(tmp, "targets.inc"), os.path.join(tmp, "eq.inc"), os.path.join(tmp, "t")
        with open(tf, "w") as o:
            o.write(targets)
        with open(ef, "w") as o:
            o.write(eq)
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-w", '-DTARGETS_FILE="%s"' % tf, '-DEQ_FILE="%s"' % ef,
                            ctx.path("scripts/check/test_rr_target_identity.cpp"), "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            bad.append("the fixture does not compile against the production Targets (a new field type needs a "
                       "stand-in?):\n" + c.stderr[:3000])
            out = ""
        else:
            r = subprocess.run([exe], capture_output=True, text=True)
            out = r.stdout
            if r.returncode:
                bad.append(r.stdout + r.stderr)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "Targets::operator==: %s, MOT serials compared; serials filled and bumped" % out.strip()
