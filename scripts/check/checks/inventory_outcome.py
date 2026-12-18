"""Inventory write outcome decisions (slinventoryoutcome.h) compiled into a standalone test."""
import os
from pathlib import Path
import subprocess
import tempfile

NAME = "inventory-outcome"
STAGE = "source"
DESCRIPTION = "Failed AIS answers, wear-step recovery and receipt waits: resend only proven non-submissions"
GUARDS = "Wear/outfit 'uncertain outcome' prompts in normal use; blind resend or loss of an inventory write"


def execute(root):
    root = Path(root)
    header_dir = root / "indra/newview"
    if not (header_dir / "slinventoryoutcome.h").exists():
        raise ValueError("indra/newview/slinventoryoutcome.h missing")
    test = root / "scripts/check/inventory_outcome_test.cpp"
    with tempfile.TemporaryDirectory(prefix="inventory-outcome-") as temporary:
        binary = str(Path(temporary) / "inventory_outcome_test")
        compiled = subprocess.run(
            [os.environ.get("CXX", "c++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
             "-I" + str(header_dir), str(test), "-o", binary],
            capture_output=True, text=True, timeout=60)
        if compiled.returncode:
            raise ValueError(compiled.stdout + compiled.stderr)
        executed = subprocess.run([binary], capture_output=True, text=True, timeout=15)
        if executed.returncode:
            raise ValueError(executed.stdout + executed.stderr)
        return executed.stdout.strip()


def run(ctx, result):
    try:
        result.summary = execute(ctx.root)
    except (OSError, ValueError, subprocess.TimeoutExpired) as error:
        result.fail(str(error))
