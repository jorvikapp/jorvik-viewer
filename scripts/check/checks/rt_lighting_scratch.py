"""Guards for THE RT LIGHTING SCRATCH (per-pixel memory, 2026-11-12): one buffer for the GI split's records (set 3
binding 25) and the split shadow core's descriptors + light-sample jobs / visibilities (bindings 26 / 27).

At a 4K DLAA extent the two working sets were ~0.8 GB and ~1.0 GB of separate VRAM; they are never live at the same
time (pass 15 finishes before the GI's TRACE writes its first record), so they share one range: max() instead of sum.
The sharing is only correct while the arena's transactions hold; this check runs the real arena transaction
fixture (indra/newview/tests/rt_scratch_transaction_checks.py): real arena transactions and fixed-MAX admission.
"""
import subprocess
import sys

NAME = "rt-lighting-scratch"
STAGE = "source"
DESCRIPTION = "the GI records and the split shadow core share one buffer safely (real arena transactions fixture)"
GUARDS = ("A GI record or change tag written over the split shadow core's descriptors / job list while pass 15 still "
          "reads them (or the reverse).")


def run(ctx, result):
    tx = subprocess.run([sys.executable, ctx.path('indra/newview/tests/rt_scratch_transaction_checks.py'), ctx.path('.')], capture_output=True, text=True)
    if tx.returncode:
        result.fail("arena transaction regression: " + tx.stdout + tx.stderr)
        return
    result.summary = "real arena transactions and fixed-MAX admission"
