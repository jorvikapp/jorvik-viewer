"""Regression guard for other avatars' rigged mesh staying at low LOD for seconds after they appear.

2026-12-15 (loading plan phase 4): another avatar's worn rigged mesh reached its LOD only through the world
registration sweep -- one heavy visit set LLDrawable::RIGGED and requested the level, the next visit one lap
later (~2-11 s, ~17 s while the sweep idled) adopted it; until then the attachment drew its creation LOD 0.
Rules now (indra/newview/llvkavatarlod.h, fixture scripts/check/test_vk_avatar_lod.cpp):

  * one rigged LOD decision per avatar per frame (LLVOAvatar::vkUpdateRiggedWantedLOD) with a fallback radius
    while the animated extents are empty and a band + hold against pulsing extents; LLVOVolume::calcLOD's
    rigged branch returns it, so the owner, the sweep and the self priority pass agree;
  * LLCleanIngest::vkAvatarLODTick drives the avatar's mesh objects (RIGGED, level request, adopt, face-list
    resync, re-registration) under a frame budget, and a worn mesh whose level arrived (notifyMeshLoaded ->
    noteAvatarMeshLoaded) is adopted the next frame; the sweep and the changed queue share the same steps;
  * an arrival ends the idle sweep at once (WakeHold);
  * metrics: a per-avatar VKAvLOD timeline, a once-a-minute owner line with riggedAdoptLagFrames, and a
    once-a-minute sweep line.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "vk-avatar-lod"
STAGE = "source"
DESCRIPTION = ("Other avatars' rigged LOD is owned per avatar (one decision per frame, adopted the frame after the "
               "mesh arrives), not left to the world sweep's laps")
GUARDS = ("Arriving avatars drawn at their mesh's lowest LOD for seconds to tens of seconds, though the higher "
          "levels were on disk.")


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
    hdr = ctx.path("indra/newview/llvkavatarlod.h")
    if not os.path.isfile(hdr):
        result.fail("indra/newview/llvkavatarlod.h is missing: the per-avatar rigged LOD owner is gone")
        return
    vovol = _read(ctx, "indra/newview/llvovolume.cpp", result)
    ingest = _read(ctx, "indra/newview/llcleaningest.cpp", result)
    avatar = _read(ctx, "indra/newview/llvoavatar.cpp", result)
    settings = _read(ctx, "indra/newview/app_settings/settings.xml", result)
    if None in (vovol, ingest, avatar, settings):
        return
    calc = _cut(vovol, "bool LLVOVolume::calcLOD()") or ""
    if "rig_owner->vkRiggedWantedLOD()" not in calc:
        result.fail("llvovolume.cpp: calcLOD's rigged branch no longer returns the avatar's one decision "
                    "(the owner and the sweep would fight over mLOD)")
    if re.search(r"isState\(LLDrawable::RIGGED\)\)\s*\{[^}]*?if \(distance <= 0\.f \|\| radius <= 0\.f\)", calc, re.S):
        result.fail("llvovolume.cpp: calcLOD returns early again for a rigged volume whose avatar extents are empty "
                    "(the mesh keeps its creation LOD 0)")
    notify = _cut(vovol, "void LLVOVolume::notifyMeshLoaded()") or ""
    if "noteAvatarMeshLoaded(" not in notify:
        result.fail("llvovolume.cpp: notifyMeshLoaded no longer tells the owner a worn mesh arrived (adopt waits a lap)")
    if "noteCreationLOD(" not in (_cut(vovol, "bool LLVOVolume::setVolume(") or ""):
        result.fail("llvovolume.cpp: setVolume no longer creates a worn rigged mesh at its avatar's level")
    tick = _cut(ingest, "void LLCleanIngest::vkIngestTick()") or ""
    if "vkAvatarLODTick()" not in tick:
        result.fail("llcleaningest.cpp: vkIngestTick does not run the per-avatar LOD owner")
    sweep = _cut(ingest, "void LLCleanIngest::sweepIngestObject(") or ""
    if "vkMeshRequestAdopt(" not in sweep or "resyncFaceList(" not in sweep:
        result.fail("llcleaningest.cpp: the sweep's heavy visit no longer shares the mesh request / adopt / resync "
                    "steps with the owner")
    # The changed queue's per-object path (shared with the texture-fact batches) lives in
    # reingestChangedFaceObject: the drain must call it and it must adopt before registering.
    drain = _cut(ingest, "void LLCleanIngest::drainChangedQueue()") or ""
    perobj = _cut(ingest, "bool LLCleanIngest::reingestChangedFaceObject(") or ""
    adopts = "vkMeshRequestAdopt(" in drain or (
        "reingestChangedFaceObject(" in drain and "vkMeshRequestAdopt(" in perobj
        and perobj.find("vkMeshRequestAdopt(") < perobj.find("registerObjectNow("))
    if not adopts:
        result.fail("llcleaningest.cpp: the changed queue no longer adopts a worn mesh's arrived level")
    regsweep = _cut(ingest, "void LLCleanIngest::selfRegisterSweep()") or ""
    if "mSweepWake" not in regsweep or "sweep 60s:" not in regsweep:
        result.fail("llcleaningest.cpp: the sweep lost its arrival wake hold or its once-a-minute line")
    for needle, why in (("riggedAdoptLagFrames", "the riggedAdoptLagFrames metric"),
                        ("\"VKAvLOD\"", "the VKAvLOD lines"),
                        ("touchDecoded(", "keeping an awaited decoded level from expiring")):
        if needle not in ingest:
            result.fail("llcleaningest.cpp: " + why + " is gone")
    if "LLVKAvatarLOD::riggedDetail(" not in avatar or "mVKRigWant.update(" not in avatar:
        result.fail("llvoavatar.cpp: the avatar's decision no longer uses llvkavatarlod.h (fallback radius / band)")
    m = re.search(r"<key>RenderVKAvatarLODOwner</key>\s*<map>(.*?)</map>", settings, re.S)
    if not m:
        result.fail("settings.xml: RenderVKAvatarLODOwner is not declared")
    elif not re.search(r"<key>Persist</key>\s*<integer>0</integer>", m.group(1)):
        result.fail("settings.xml: RenderVKAvatarLODOwner must not persist (an A/B switch, not a preference)")
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler found: the avatar LOD fixture not run")
        result.summary = "source rules only (no compiler)"
        return
    src = ctx.path("scripts/check/test_vk_avatar_lod.cpp")
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "test_vk_avatar_lod")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Werror", "-I" + os.path.dirname(hdr),
                            src, "-o", exe], capture_output=True, text=True)
        if c.returncode:
            result.fail("test_vk_avatar_lod.cpp did not compile:\n" + (c.stdout + c.stderr)[-2000:])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
        if r.returncode:
            result.fail("test_vk_avatar_lod failed:\n" + (r.stdout + r.stderr)[-2000:])
            return
    result.summary = ("one rigged LOD per avatar per frame (fallback radius, band + hold), adopted the frame after "
                      "the mesh arrives; sweep wake + metrics (fixture + source rules)")
