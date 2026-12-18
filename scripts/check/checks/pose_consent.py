"""Consent v3 CPU fixtures and production integration guards (#1694)."""
import os
import shutil
import subprocess
import tempfile

NAME = "pose-consent"
STAGE = "source"
DESCRIPTION = "fresh CSPRNG consent nonce, legacy ambiguity, expiry (fixture); confirm-channel dialogs and text boxes filtered (source guard)"
GUARDS = "Consent tag collision/downgrade, unexpired dialog grants, text-box grants"


def run(ctx, result):
    def read(path):
        with open(ctx.path(path), encoding="utf-8") as stream:
            return stream.read()

    source = read("indra/newview/slposesync.cpp")
    dialogs = read("indra/newview/llviewermessage.cpp")
    checks = [
        ('SLPoseConsent::requestTag(sender.asString(), nonce)' in source, "derive tag from verified sender"),
        ('SLPoseConsent::newNonce(RAND_bytes)' in source, "nonce must use OpenSSL CSPRNG"),
        ('if (nonce.empty())' in source and 'reason = "unavailable"' in source, "RNG failure must fail closed"),
        ('SLPoseConsent::uniqueMatch(' in source, "resolve ambiguity before granting"),
        ('entry.second.getElapsedTimeF32() <= PENDING_EXPIRY' in source, "expired request must not grant"),
        ('SLPoseConsent::grantExpired(' in source, "all remote grants must expire"),
        ('mGrantRenewals[pair_t(poser, target)].reset();' in source, "Accept and G1 must start renewal timer"),
    ]
    # process_script_dialog handles both llDialog and llTextBox (the callback handles TEXTBOX_MAGIC_TOKEN).
    dialog = dialogs[dialogs.index('void process_script_dialog('):]
    gate = dialog.index('if (chat_channel == SLBridge::CONFIRM_CHANNEL)')
    after_gate = dialog[gate:dialog.index('LLSD args;', gate)]
    checks.append(('return;' in after_gate and gate < dialog.index('LLNotificationPtr notification;'),
                   "confirm-channel dialogs AND text boxes must be dropped before notification"))
    checks.append(('response[TEXTBOX_MAGIC_TOKEN]' in dialogs, "dialog handler must still cover text boxes"))
    for passed, message in checks:
        if not passed:
            result.fail(message)
    cxx = os.environ.get("CXX") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for strict consent fixtures")
        return
    with tempfile.TemporaryDirectory(dir=ctx.root) as tmp:
        exe = os.path.join(tmp, "pose_consent")
        compiled = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic",
                                   "-I" + ctx.path("indra/newview"), ctx.path("scripts/check/test_pose_consent.cpp"),
                                   "-o", exe, "-lcrypto"], capture_output=True, text=True)
        if compiled.returncode:
            result.fail(compiled.stdout + compiled.stderr)
            return
        ran = subprocess.run([exe], capture_output=True, text=True)
        if ran.returncode:
            result.fail(ran.stdout + ran.stderr)
    result.summary = "strict CPU nonce/legacy/expiry fixtures + viewer consent source guards"
