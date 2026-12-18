"""Distance simplification is a per-avatar camera-distance test, never a count of avatars ranked by pixel area (#1617).

The report: a small nearby avatar lost its detail (and its cast shadow) on a camera zoom, because "Simplify avatars
beyond" had become a count cap -- the avatars within the radius were counted, and the cap then went to the largest
on screen, so four large distant avatars outranked the nearby wearer.

The check compiles the production LLVOAvatar::vkUpdateReducedTier and shouldImpostor (cut from llvoavatar.cpp) into
scripts/check/test_avatar_distance_tier.cpp and runs the tier on cases: within 64 m full detail at any pixel-area rank,
past it reduced, the preference's off / friends-only / pre-login gates, and the user's own count cap still by rank.
Plus one negative guard: the auto-tune's count caps (LLVKAutoTune::applyLLSideCaps) must not read the distance
preference or count the avatars again (the removed distance -> count path).
"""
import os
import shutil
import subprocess
import tempfile

NAME = "avatar-distance-tier"
STAGE = "source"
DESCRIPTION = "the production per-avatar distance tier: nearby avatars full at any pixel-area rank, far ones reduced"
GUARDS = "#1617: a nearby visible avatar loses detail and its cast shadow on camera zoom (rank-based distance tier)"

AVATAR = "indra/newview/llvoavatar.cpp"
TUNE = "indra/newview/llvkautotune.cpp"
FNS = ("void LLVOAvatar::vkUpdateReducedTier(", "bool LLVOAvatar::shouldImpostor(")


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
                return text[i:k + 1] + "\n"
    return None


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    bad = []
    caps = _cut(read(TUNE), "void LLVKAutoTune::applyLLSideCaps(") or ""
    if "getAvatars" in caps or "AutoTuneImpostorByDistEnabled" in caps:
        bad.append("LLVKAutoTune::applyLLSideCaps reads the distance preference / counts avatars again: the distance "
                   "preference became a global count cap (#1617)")
    avatar = read(AVATAR)
    parts = [_cut(avatar, f) for f in FNS]
    if any(p is None for p in parts):
        bad.append("%s not found in %s (moved? update this check's cut)"
                   % (" / ".join(f for f, p in zip(FNS, parts) if p is None), AVATAR))
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if bad or not cxx:
        for b in bad:
            result.fail(b)
        if not bad:
            result.warn("no C++ compiler: the tier not run")
            result.summary = "skipped (tools)"
        return
    with tempfile.TemporaryDirectory() as tmp:
        fn, exe = os.path.join(tmp, "fn.inc"), os.path.join(tmp, "t")
        with open(fn, "w") as o:
            o.write("".join(reversed(parts)))   # (shouldImpostor first)
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-w", '-DFN_FILE="%s"' % fn,
                            ctx.path("scripts/check/test_avatar_distance_tier.cpp"), "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("the fixture does not compile against the production tier (a new dependency needs a "
                        "stand-in?):\n" + c.stderr[:3000])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
    if r.returncode:
        result.fail(r.stdout + r.stderr)
        return
    result.summary = "production tier: 12 near cases full at any rank, 4 far reduced, 3 gates, the count cap by rank"
