"""#1693/#1694: validate the production parser and receive transaction before motion mutation."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

NAME = "pose-sync"
STAGE = "source"
DESCRIPTION = "pose receive validation, atomic multipart F/D, ordering/wrap and bounded warnings"
GUARDS = "Malformed or partial poses starting motions, overwriting valid state or marking a baseline (#1693)."


def function(source, signature):
    match = re.search(r"^" + re.escape(signature) + r"[^\n]*\n\{.*?^\}", source, re.M | re.S)
    if not match:
        raise ValueError("missing production function: " + signature)
    return match.group(0)


def run(ctx, result):
    source = Path(ctx.path("indra/newview/slposesync.cpp")).read_text()
    header = Path(ctx.path("indra/newview/slposesync.h")).read_text()
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for the production pose parser fixture")
        return
    math = Path(ctx.path("indra/newview/slposemath.cpp")).read_text()
    # Compile the actual handler and decoder bodies, with viewer gates/motion replaced by
    # a recording sink. This tests real mutation ordering without a viewer object/build.
    remote = re.search(r"    struct Remote\n    \{.*?\n    \};", header, re.S)
    if not remote:
        result.fail("missing production Remote state")
        return
    constants = "\n".join(re.findall(
        r"^constexpr (?:size_t|F32)\s+(?:MAX_REMOTES|MAX_RATE_ENTRIES|MALFORMED_LOG_COOLDOWN)\s*=.*?;", source, re.M))
    decoder = (re.search(r'^constexpr char B64\[\].*?;', math, re.M).group(0) + "\n" +
               function(math, "S32 b64Value(") + "\n" + function(math, "std::string encode64(") + "\n" +
               function(math, "bool decode64("))
    cache = Path.home() / ".cache/slipstream-build-tmp"
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="pose-sync-", dir=cache) as tmp:
        Path(tmp, "pose_sync_types.inc").write_text(
            remote.group(0).replace("struct Remote", "struct ProductionRemote") + "\n" + constants +
            "\nnamespace SLPoseQuant {\n" + decoder + "\n}\n")
        Path(tmp, "pose_sync_receive.inc").write_text(
            function(source, "void SLPoseSync::handlePoseLine(") + "\n" +
            function(source, "void SLPoseSync::rejectPose(") + "\n")
        exe = str(Path(tmp, "test_pose_sync"))
        command = [cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                   "-I" + ctx.path("indra/newview"), "-I" + tmp,
                   ctx.path("scripts/check/test_pose_sync.cpp"), "-o", exe]
        for cmd in (command, [exe]):
            proc = subprocess.run(cmd, capture_output=True, text=True)
            if proc.returncode:
                result.fail("fixture failed:\n" + proc.stdout + proc.stderr)
                return
    result.summary = "production parser + receive transaction: malformed/partial unchanged, F/D/X order, wrap, limits"
