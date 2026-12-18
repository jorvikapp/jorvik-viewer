"""Frame generation on Linux: one negative guard (#1536).

X11 was once excluded from frame generation only through "needs HDR"; its gates are the same on X11 and Wayland.
No code in llvkframegen.h/.cpp, llvkframegenpresent.h/.cpp, llvkframegenpolicy.h or LLVulkanContext::renderFrame
names x11 / wayland, the video driver or vkdisplay::Platform, so a window-system gate cannot come back.
The Linux behaviour itself runs as tests: framegen-policy (pacer clock and sleep, present mode, image count,
hidden window, rebuild deferral), framegen-present (held present never a hang, hidden window takes no image,
bounded drain / stop), framegen-handoff and framegen-pacer.
"""
import re

from .framegen_direct import CTX, FG, FG_H, PT, PT_H, POLICY_H, _code, _function, _raw

NAME = "framegen-linux"
STAGE = "source"
DESCRIPTION = "frame generation's gates never read the window system (X11 runs as Wayland does)"
GUARDS = "A frame generation gate on X11 / Wayland / the video driver coming back (#1536)."

WINDOW_SYSTEM = re.compile(r"(?i)\bx11\b|wayland|SDL_GetCurrentVideoDriver|vkdisplay::Platform")


def run(ctx, result):
    bad = []
    for rel in (FG_H, FG, PT_H, PT, POLICY_H):
        code = _code(_raw(ctx, rel) or "")
        for m in WINDOW_SYSTEM.finditer(code):
            bad.append("%s line %d names the window system (%s): frame generation's gates are the same on X11 "
                       "and Wayland" % (rel, code.count("\n", 0, m.start()) + 1, m.group(0)))
    rf = _function(_code(_raw(ctx, CTX) or ""), "bool LLVulkanContext::renderFrame(") or ""
    if not rf:
        bad.append("%s has no renderFrame (renamed?): the window-system guard covers nothing" % CTX)
    for m in WINDOW_SYSTEM.finditer(rf):
        bad.append("renderFrame names the window system (%s)" % m.group(0))
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "no window-system gate in frame generation or renderFrame"
