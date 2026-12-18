"""GPU-loss recovery (#1545-#1547): a lost device is rebuilt in-session, never by a logout or restart, and only a
real GPU hang -- judged by the watchdog -- or a refused rebuild ends the session.

  FIXTURE  (scripts/check/gpu_recovery_fixture.cpp.in, compiled and run) the real code of
           - vk_hang_watchdog.h and vk_device.cpp's vkSlicedWait: an infinite GPU wait runs in 5 s slices; a wait
             that ends is never a hang; a device lost meanwhile gives up without a raise; kVkHangSlices slices
             without progress raise the device lost once, with VK_TIMEOUT;
           - llappviewer.cpp's main-loop device-lost block, LLAppViewer::recoverGraphicsDevice with its repeat-loss
             constants, and the gates at the head of LLVulkanContext::recoverFromDeviceLoss: a driver-reported or
             simulated loss is rebuilt in-session with no logout, quit, restart prompt or relaunch; a hang verdict
             (no driver report), VR, the setting off, a failed rebuild or a third loss inside the window take the
             exit (onGraphicsDeviceLost); soak losses do not count against the window.
  VERDICT  the production whole-epoch reclaim verdict (recoveryMemoryReleased) evaluated on six memory cases.
  GUARDS   (negative) the process-wide lost latch (sDeviceLost / sLostRaised / sLostConfirmed / sLostSimulated) does
           not return; rebuildDeviceEpoch never turns ray tracing off (recovery keeps every feature, #1550); every
           process-wide table keyed by a Vulkan handle is on the known list (KNOWN_STATIC: the tables vkEpochBegin's
           resets empty) or marked // epoch-table-ok -- the scan trusts that list, it does not re-check the resets.
The rebuild itself (teardown, reaper, new device) is exercised by the RenderVKDebugRecoverySoak soak.
"""
import os
import re
from pathlib import Path

from checks._admission_fixture import body, execute, header

NAME = "gpu-recovery"
STAGE = "source"
DESCRIPTION = ("GPU-loss recovery: the real main-loop / recovery gate rebuilds in-session (no logout or restart) on a "
               "driver-reported loss; the real hang watchdog")
GUARDS = ("a device loss that ends the session (logout, restart) instead of rebuilding, a rebuild started on a hang "
          "verdict or under VR, a slow GPU wait taken for a hang or a hang never raised, a retired epoch's lost "
          "latch or handle table inherited by the new device (#1545-#1547).")

VK = os.path.join("indra", "newview", "vkgfx")
APP = "indra/newview/llappviewer.cpp"
# Process-wide (static / function-local static) containers keyed by a Vulkan handle type.
STATIC_TABLE = re.compile(r"^\s*(?:static\s+)?std::(?:unordered_map|map|unordered_set|set)<\s*Vk[A-Z]\w*\s*,")
KNOWN_STATIC = ("sLayouts", "modRegistry", "dynRegistry", "holds", "setLayouts", "pipeLayouts")


def read(path):
    with open(path, encoding="utf-8", errors="replace") as fh:
        return fh.read()


def fixture(root):
    root = Path(root)
    dev = (root / VK / "vk_device.cpp").read_text()
    ctx = (root / VK / "llvulkancontext.cpp").read_text()
    app = (root / APP).read_text()
    recover = body(ctx, "bool LLVulkanContext::recoverFromDeviceLoss(")
    head = recover[:recover.index("    pollRecoveryGraveyard();")] + "    return rebuildForFixture(why);\n}"
    constants = re.search(r"namespace\s*\{\s*constexpr F64 kGpuLossWindowSec.*?\n\}", app, re.S)
    if not constants:
        raise ValueError("kGpuLossWindowSec / kGpuLossRecoveriesPerWindow not found in " + APP)
    values = {
        "WATCHDOG_H": header(root / VK / "vk_hang_watchdog.h").replace("#pragma once", ""),
        "SLICED_WAIT": "template <typename WaitFn>\n" + body(dev, "static VkResult vkSlicedWait("),
        "RECOVER_HEAD": head,
        "CONSTANTS": constants.group(0),
        "MAIN_LOOP": body(app, "if (vkDeviceIsLost() && !LLApp::isExiting())"),
        "RECOVER_APP": body(app, "bool LLAppViewer::recoverGraphicsDevice()"),
    }
    unit = (root / "scripts/check/gpu_recovery_fixture.cpp.in").read_text()
    for token, value in values.items():
        unit = unit.replace("@" + token + "@", value)
    return unit


def check_verdict(ctx, result):
    predicate = body(read(ctx.path(VK, "llvulkancontext.cpp")), "bool recoveryMemoryReleased")
    match = re.search(r"return (.*?);", predicate, re.S)
    if not match:
        result.fail("llvulkancontext.cpp: recoveryMemoryReleased has no single verdict expression to evaluate")
        return
    expression = re.sub(r"(\d+)(?:ull|u)\b", r"\1", match.group(1)).replace("&&", "and").replace("/", "//")
    code = compile(expression, "production reclaim verdict", "eval")
    for expected_mb, remaining_mb, good in ((9901, 9644, False), (9901, 257, True), (9901, 0, True), (0, 0, False),
                                            (9901, 12000, False), (9901, 5000, False)):
        verdict = eval(code, {"__builtins__": {}}, dict(expected=expected_mb << 20, remaining=remaining_mb << 20))
        if verdict != good:
            result.fail("recoveryMemoryReleased: wrong whole-epoch verdict for %s -> %s MiB" % (expected_mb, remaining_mb))


def check_guards(ctx, result):
    dev = read(ctx.path(VK, "vk_device.cpp"))
    for old in ("sDeviceLost{", "sLostRaised{", "sLostConfirmed{", "sLostSimulated{"):
        if old in dev:
            result.fail("vk_device.cpp: the process-wide lost latch (%s) is back; the state is per epoch" % old[:-1])
    rebuild = body(read(ctx.path(VK, "llvulkancontext.cpp")), "bool LLVulkanContext::rebuildDeviceEpoch")
    if "setRayTracingRequested(false)" in rebuild:
        result.fail("llvulkancontext.cpp: rebuildDeviceEpoch turns ray tracing off; a recovery keeps every feature (#1550)")
    scanned = 0
    for base, dirs, files in os.walk(ctx.path(VK)):
        dirs[:] = [d for d in dirs if d not in ("third_party", "tests", "tools")]
        for f in files:
            if not f.endswith((".cpp", ".h")):
                continue
            scanned += 1
            path = os.path.join(base, f)
            for n, raw in enumerate(read(path).splitlines(), 1):
                if "epoch-table-ok" in raw or raw.strip().startswith("//") or not STATIC_TABLE.search(raw):
                    continue
                # Members of epoch-owned objects (an `m`-prefixed member, a local) die with their epoch.
                name = re.search(r">\s*&?\s*([A-Za-z_]\w*)\s*(?:\(|;|=|\{)", raw)
                ident = name.group(1) if name else ""
                is_static = raw.lstrip().startswith("static") or (ident and ident[0] == "s" and ident[1:2].isupper()) \
                    or "static std::" in raw
                if is_static and not any(k in raw for k in KNOWN_STATIC):
                    result.fail("%s:%d a process-wide table keyed by a Vulkan handle (%s) is not emptied by "
                                "vkEpochBegin (add it, or mark it  // epoch-table-ok  with the reason)"
                                % (ctx.relative(path), n, ident or raw.strip()[:60]))
    return scanned


def run(ctx, result):
    try:
        unit = fixture(ctx.root)
        check_verdict(ctx, result)
        scanned = check_guards(ctx, result)
    except (OSError, ValueError) as error:
        result.fail("cannot cut the recovery code out (renamed?): %s" % error)
        return
    execute(ctx, result, unit, "gpu-recovery")
    if result.passed:
        result.summary = ("real watchdog + sliced wait; real main-loop/recoverGraphicsDevice/recovery gate: in-session "
                          "rebuild, no logout/restart, exit only on hang/VR/off/failed/third loss; reclaim verdict; "
                          "%d vkgfx files scanned for handle tables" % scanned)
