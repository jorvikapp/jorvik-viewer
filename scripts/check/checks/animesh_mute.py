"""A worn animesh is hidden with its wearer: blocked, orphaned or jellydolled (#1816).

The report: after blocking someone, their body and attachments vanished but the animesh they wore (a tail) stayed
drawn where they sat. An animesh is drawn by its own control avatar, whose id the viewer generates
(LLViewerObjectList::createObjectViewer), so asking it isInMuteList is never true; the Vulkan avatar render policy
(llcleanrenderervk.cpp avatarHiddenByPolicy) and the avatar LOD owner (LLCleanIngest::vkAvatarLODTick) asked the
control avatar only about itself. Both now ask LLControlAvatar::hiddenByMute, which applies the pure decision in
indra/newview/llanimeshmute.h (LL's rule: attached animated objects match the state of their wearer).

The check compiles scripts/check/test_animesh_mute.cpp against the header (worn / self / rezzed cases and the
once-per-change log edge) and asserts the wiring: both callers use hiddenByMute, hiddenByMute reads the wearer, and
its log line carries no names or ids.
"""
import os
import shutil
import subprocess
import tempfile

NAME = "animesh-mute"
STAGE = "source"
DESCRIPTION = "a worn animesh is hidden with its blocked / orphaned / jellydolled wearer (render policy + LOD owner)"
GUARDS = "#1816: animesh worn by a blocked resident stays visible after the block"

HEADER = "indra/newview/llanimeshmute.h"
RENDERER = "indra/newview/vkgfx/llcleanrenderervk.cpp"
INGEST = "indra/newview/llcleaningest.cpp"
CONTROL = "indra/newview/llcontrolavatar.cpp"


def _read(ctx, rel, result):
    path = ctx.path(rel)
    if not os.path.isfile(path):
        result.fail(rel + " is missing")
        return None
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def _cut(text, head):
    i = text.find(head)
    if i < 0:
        return None
    j = text.find("{", i)
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[i:k + 1]
    return None


def run(ctx, result):
    renderer = _read(ctx, RENDERER, result)
    ingest = _read(ctx, INGEST, result)
    control = _read(ctx, CONTROL, result)
    if None in (renderer, ingest, control) or not os.path.isfile(ctx.path(HEADER)):
        if not os.path.isfile(ctx.path(HEADER)):
            result.fail(HEADER + " is missing")
        return
    policy = _cut(renderer, "static bool avatarHiddenByPolicy(") or ""
    if "hiddenByMute()" not in policy:
        result.fail(RENDERER + ": avatarHiddenByPolicy no longer asks LLControlAvatar::hiddenByMute -- a blocked "
                    "resident's worn animesh would stay drawn (its control avatar's own id is never blocked)")
    tick = _cut(ingest, "void LLCleanIngest::vkAvatarLODTick()") or ""
    if "hiddenByMute()" not in tick:
        result.fail(INGEST + ": vkAvatarLODTick no longer asks hiddenByMute for animesh -- a hidden worn animesh "
                    "keeps fetching LODs, and unblock may not re-drive it")
    fn = _cut(control, "bool LLControlAvatar::hiddenByMute()")
    if fn is None:
        result.fail(CONTROL + ": LLControlAvatar::hiddenByMute is gone")
    else:
        for needle, why in (("getAttachedAvatar()", "reads the wearer"),
                            ("isInMuteList()", "asks the wearer's block state"),
                            ("isVisuallyMuted()", "asks the wearer's / own render-mute state"),
                            ("LLAnimeshMute::hideReason(", "uses the tested decision"),
                            ("mMuteEdge.update(", "logs once per change")):
            if needle not in fn:
                result.fail(CONTROL + ": hiddenByMute no longer " + why + " (" + needle + ")")
        for leak in ("getID()", "getFullname()", "getFullname(", "mID", "LLAvatarName"):
            if leak in fn:
                result.fail(CONTROL + ": hiddenByMute's log must not carry names or ids (" + leak + ")")
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the animesh mute fixture not run")
        result.summary = "source rules only (no compiler)"
        return
    src = ctx.path("scripts/check/test_animesh_mute.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_animesh_mute")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I" + os.path.dirname(ctx.path(HEADER)), src, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("test_animesh_mute.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_animesh_mute failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    result.summary = ("worn animesh hidden with a blocked / orphaned / jellydolled wearer, never for self, rezzed "
                      "unchanged; one log line per change (fixture + wiring)")
