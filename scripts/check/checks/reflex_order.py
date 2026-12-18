"""Source guard for WHEN the frame waits under Reflex pacing (#1517 frame generation): RenderStart is marked
after the frame is recorded (a silent runtime regression, no behaviour test without the viewer).

  SUBMIT   llvulkancontext.cpp renderFrame: RenderStart is marked after every recording / wait scope of
           the frame and before every submit of it (asyncSubmitFrame(, vkQueueSubmit2(, submitEmptyFrame();
           between RenderStart and RenderEnd the only scope is vk_submit and nothing waits. The renderer
           records the whole frame and hands it to the GPU in that one submit; Reflex wakes the CPU so that
           RENDERSUBMIT_START meets the GPU going idle, so a RenderStart at the top of renderFrame left the
           GPU idle for the whole recording (CPU and GPU stopped overlapping with frame generation on).
"""
import re
from checks.framegen_direct import _bodies, _code

NAME = "reflex-order"
STAGE = "source"
DESCRIPTION = "Reflex pacing: RenderStart is marked after the frame's recording and right before its submit"
GUARDS = ("A Reflex RENDERSUBMIT_START marked before the frame is recorded (the GPU idles through the recording: no "
          "CPU / GPU overlap with frame generation), or a scope or wait between RenderStart and RenderEnd.")

CTX = "indra/newview/vkgfx/llvulkancontext.cpp"

SUBMITS = (r"\basyncSubmitFrame\s*\(", r"\bvkQueueSubmit2\s*\(", r"\bsubmitEmptyFrame\s*\(")
WAITS = (r"\bvkWaitForFences\s*\(", r"\bvkWaitSemaphores\s*\(", r"\bvkDeviceWaitIdle\s*\(", r"\bvkQueueWaitIdle\s*\(",
         r"\bwaitFrameSlot\s*\(", r"\bwaitSlot\s*\(", r"\.\s*wait\s*\(", r"\bsleep_(?:for|until)\s*\(")


def _line(text, pos):
    return text.count("\n", 0, pos) + 1


def _read(ctx, rel):
    try:
        return open(ctx.path(rel), encoding="utf-8", errors="replace").read()
    except OSError:
        return None


def rule_submit(cx, bad):
    """SUBMIT: RenderStart after the frame's recording, right before its submits; only vk_submit until RenderEnd."""
    code = _code(cx)
    frame = _bodies(code, "LLVulkanContext::renderFrame")
    if not frame:
        bad.append("SUBMIT: %s has no LLVulkanContext::renderFrame body" % CTX)
        return
    a, b = frame[0]
    body = code[a:b]
    rs = list(re.finditer(r"\.\s*marker\s*\(\s*LLVKFrameGen::RenderStart\s*\)", body))
    re_ = list(re.finditer(r"\.\s*marker\s*\(\s*LLVKFrameGen::RenderEnd\s*\)", body))
    if len(rs) != 1 or len(re_) != 1:
        bad.append("SUBMIT: renderFrame must mark RenderStart and RenderEnd once each (found %d / %d)"
                   % (len(rs), len(re_)))
        return
    s, e = rs[0].start(), re_[0].start()
    if s > e:
        bad.append("SUBMIT: RenderStart must come before RenderEnd in renderFrame")
        return
    scopes = list(re.finditer(r"VK_HITCH_SCOPE\s*\(\s*\"(\w+)\"\s*\)", body))
    for m in scopes:
        name = m.group(1)
        if s < m.start() < e and name != "vk_submit":
            bad.append("SUBMIT: scope %s (line %d) sits between RenderStart and RenderEnd (only vk_submit may: the "
                       "frame is recorded before RenderStart)" % (name, _line(code, a + m.start())))
    if not any(m.group(1) == "vk_submit" and s < m.start() < e for m in scopes):
        bad.append("SUBMIT: the frame's vk_submit must sit between RenderStart and RenderEnd")
    last_rec = max((m.start() for m in scopes if m.group(1) not in ("vk_submit", "vk_present") and m.start() < e),
                   default=-1)
    if last_rec > s:
        bad.append("SUBMIT: RenderStart (line %d) must come after the frame's last recording / wait scope"
                   % _line(code, a + s))
    for pat in SUBMITS:
        for m in re.finditer(pat, body):
            if m.start() < s:
                bad.append("SUBMIT: a frame submit (line %d) comes before RenderStart (RenderStart goes right before "
                           "the frame's submits)" % _line(code, a + m.start()))
    if not any(re.search(p, body[s:e]) for p in SUBMITS):
        bad.append("SUBMIT: no frame submit between RenderStart and RenderEnd")
    for pat in WAITS:
        for m in re.finditer(pat, body[s:e]):
            bad.append("SUBMIT: a wait (line %d) between RenderStart and RenderEnd" % _line(code, a + s + m.start()))


def run(ctx, result):
    cx = _read(ctx, CTX)
    if cx is None:
        result.fail("missing %s" % CTX)
        return
    bad = []
    rule_submit(cx, bad)
    for b in bad:
        result.fail(b)
    result.summary = "%d problem(s)" % len(bad) if bad else "Reflex RenderStart sits after the frame's recording, right before its submit"
