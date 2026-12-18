"""Placement previews (#703, decision 29, boards 33g / 33i): indra/newview/slplacepreview.* and the renderer's preview pass.

Compiles scripts/check/test_place_rules.cpp (slplacerules.h) and runs it, then reads the wiring:
GHOST_GPU  -- the ghost is drawn GPU-driven: rows only rebuilt on a change, indirect draws, the overlay only.
GHOST_END  -- a preview ends on Esc, on leaving the world, on a placement, when the tool or the drag ends.
RING_REASON -- the ring's reason is classic's: the drag tool's verdict and tooltip, the parcel's build string, RLVa's.
RING_GPU   -- the ring is captured mesh-store geometry drawn by the same pass (no immediate-mode ring).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "placement-previews"
STAGE = "source"
DESCRIPTION = "Placement previews: ghost and ring drawn GPU-driven in the overlay, end on Esc/leave/placement, classic's reasons"
GUARDS = ("A placement ghost or ring built per frame on the CPU or written into history/GI/denoiser inputs, a preview "
          "that stays after Esc or a placement, or a reason that is not classic's.")

HEADER = "indra/newview/slplacerules.h"
TEST = "scripts/check/test_place_rules.cpp"
PREVIEW = "indra/newview/slplacepreview.cpp"
PASS = "indra/newview/vkgfx/llcleanplacepreviewvk.cpp"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _body(src, start, end_marker="\n}\n"):
    i = src.find(start)
    if i < 0:
        return ""
    j = src.find(end_marker, i)
    return src[i:j if j > 0 else len(src)]


def ghost_gpu(ctx):
    bad = []
    pre = _read(ctx, PREVIEW)
    fill = _body(pre, "void SLPlacePreview::fillFrame")
    if not fill:
        return ["GHOST_GPU: SLPlacePreview::fillFrame is missing"]
    # per frame: folds only -- no walk of the selection or faces, no geometry capture
    for pat in (r"\bfor\s*\(\s*LLObjectSelection::iterator", r"getNumTEs", r"captureRawSlot", r"refVolume", r"\bupsert\("):
        if re.search(pat, fill):
            bad.append("GHOST_GPU: fillFrame runs '%s' per frame (rows are built on a change only)" % pat)
    ens = _body(pre, "bool SLPlacePreview::ensureSet")
    if "buildCopy()" not in ens or "changed" not in ens:
        bad.append("GHOST_GPU: a copy's rows must be rebuilt only when the selection changes (ensureSet)")
    vk = _read(ctx, PASS)
    if "vkCmdDrawIndexedIndirect" not in vk or "vkCmdDispatch" not in vk:
        bad.append("GHOST_GPU: the preview pass must complete its draws on the GPU (dispatch + indirect draw)")
    if re.search(r"\bvkCmdDrawIndexed\s*\(", vk):
        bad.append("GHOST_GPU: the preview pass issues direct draws")
    if "rowsGen" not in vk:
        bad.append("GHOST_GPU: the preview pass must upload rows only when their generation changes")
    # never into history / GI / denoiser inputs: drawn from the overlay (selection) scope only
    rr = _read(ctx, "indra/newview/vkgfx/llcleanrenderervk.cpp")
    calls = [m.start() for m in re.finditer(r"recordPlacePreview\(cmd", rr)]
    if not calls:
        bad.append("GHOST_GPU: recordPlacePreview is never called")
    for at in calls:
        ctxt = rr[max(0, at - 4000):at]
        if "overlayScope" not in ctxt and "selection" not in ctxt:
            bad.append("GHOST_GPU: recordPlacePreview is called outside the selection overlay")
    if re.search(r"depthWriteEnable\s*=\s*VK_TRUE", vk):
        bad.append("GHOST_GPU: the preview pass writes depth")
    return bad


def ghost_end(ctx):
    bad = []
    placer = _read(ctx, "indra/newview/lltoolplacer.cpp")
    if "KEY_ESCAPE" not in _body(placer, "bool LLToolPlacer::handleKey") or "dismiss()" not in _body(placer, "bool LLToolPlacer::handleKey"):
        bad.append("GHOST_END: Esc in the Create tool must dismiss the preview")
    if "SLPlacePreview::instance().end()" not in _body(placer, "void LLToolPlacer::handleDeselect"):
        bad.append("GHOST_END: leaving the Create tool must end the preview")
    if "dismiss()" not in _body(placer, "bool LLToolPlacer::placeObject"):
        bad.append("GHOST_END: a placement must end the preview")
    dad = _read(ctx, "indra/newview/lltooldraganddrop.cpp")
    if "SLPlacePreview::instance().end()" not in _body(dad, "void LLToolDragAndDrop::onMouseCaptureLost"):
        bad.append("GHOST_END: the drag's end (drop, Esc, cancel) must end the preview")
    pre = _read(ctx, PREVIEW)
    if "hoverLive(" not in _body(pre, "bool SLPlacePreview::shown"):
        bad.append("GHOST_END: a preview must go when the pointer leaves the world (no hover for a few frames)")
    return bad


def ring_reason(ctx):
    bad = []
    pre = _read(ctx, PREVIEW)
    for s in ("LocationCtrlBuildTooltip", "RlvStringKeys::Blocked::Generic", "allowAgentBuild", "MaxSelectDistance"):
        if s not in pre:
            bad.append("RING_REASON: slplacepreview.cpp must use classic's '%s'" % s)
    dad = _read(ctx, "indra/newview/lltooldraganddrop.cpp")
    hook = dad[dad.find("SLPlacePreview::instance().dragHover"):][:200]
    if not hook or "mLastAccept" not in hook or "mToolTipMsg" not in hook:
        bad.append("RING_REASON: the drag hands the preview classic's verdict and tooltip (mLastAccept, mToolTipMsg)")
    dh = _body(pre, "void SLPlacePreview::dragHover")
    if "mDragKey" not in dh:
        bad.append("RING_REASON: a drag's checks run once per hover change (mDragKey)")
    ch = _body(pre, "void SLPlacePreview::createHover")
    if "mKey" not in ch or ch.find("return;") > ch.find("pickImmediate"):
        bad.append("RING_REASON: Create's pick and checks run once per hover change (mKey before pickImmediate)")
    if "key.parcel" not in ch:
        bad.append("RING_REASON: Create's hover key includes the hover parcel (its answer arriving re-runs the checks)")
    fill = _body(pre, "void SLPlacePreview::fillFrame")
    if "mIdleSince = now" not in fill or fill.find("mIdleSince = now") > fill.find("ensureSet("):
        bad.append("GHOST_GPU: a shown preview refreshes mIdleSince before ensureSet (one that cannot build must stay quiet, not free and retry every frame)")
    return bad


def ring_gpu(ctx):
    bad = []
    pre = _read(ctx, PREVIEW)
    if '"ring"' not in pre or "captureRawSlot" not in pre or "PART_RING" not in pre:
        bad.append("RING_GPU: the ring must be captured mesh-store geometry on the preview's ring part")
    for rel in (PREVIEW, PASS):
        if re.search(r"\bgGL\.|LLRender2D|gl_circle|gl_ring", _read(ctx, rel)):
            bad.append("RING_GPU: %s draws in immediate mode" % rel)
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: place rules tests not run")
    else:
        for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
            with tempfile.TemporaryDirectory() as tmp:
                exe = os.path.join(tmp, "test_place_rules")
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
    bad = ghost_gpu(ctx) + ghost_end(ctx) + ring_reason(ctx) + ring_gpu(ctx)
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = ("GHOST_GPU / GHOST_END / RING_REASON / RING_GPU hold" + (", rules tests pass" if tested else ""))
