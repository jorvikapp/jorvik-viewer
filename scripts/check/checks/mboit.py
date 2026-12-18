"""Moment-based OIT (RenderVKAlphaMBOIT): its variants keep their place after the hang-beacon twins.

Every world variant names its index in the manifest (regen_world_spv.py variant(): -DRT_DIAG_K, the RT candidate
diagnostic's kernel number), so a variant inserted higher up renumbers -- and changes the SPIR-V of -- every kernel
after it. The MBOIT block was appended after the beacon twins; the check reads the RT_DIAG_K each variant is actually
built with (regen.variant) and fails when an MBOIT variant is numbered before a beacon twin, or when the block or
the beacons are gone from the manifest.
"""
import re
import sys

NAME = "mboit"
STAGE = "source"
DESCRIPTION = "MBOIT's variants are built with RT_DIAG_K numbers after every hang-beacon twin (no renumbering)"
GUARDS = "An MBOIT variant inserted before the beacon variants, renumbering (changing) every RT kernel after it."

MBOIT = ("kWorldVertMbWorldSpv", "kWorldFragMbMomentsSpv", "kWorldMbFullscreenVertSpv", "kWorldMbCutoffFragSpv",
         "kWorldMbResolveFragSpv")


def _diag_k(regen, entry):
    for f in regen.variant(entry)[2]:
        m = re.fullmatch(r"-DRT_DIAG_K=(\d+)u", f)
        if m:
            return int(m.group(1))
    return None


def run(ctx, result):
    sys.path.insert(0, ctx.path("indra/vkclean"))
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    ks = {e[2]: _diag_k(regen, e) for e in regen.SHADERS}
    missing = [n for n in MBOIT if ks.get(n) is None]
    beacons = [n for n in ks if n.endswith("BcSpv") and ks[n] is not None]
    if missing:
        result.fail("regen_world_spv.py builds no RT_DIAG_K-numbered " + ", ".join(missing))
        return
    if not beacons:
        result.fail("regen_world_spv.py builds no hang-beacon twin (*BcSpv): nothing to order MBOIT against")
        return
    last_bc = max(beacons, key=lambda n: ks[n])
    early = [n for n in MBOIT if ks[n] < ks[last_bc]]
    if early:
        result.fail("%s numbered before the beacon twin %s (RT_DIAG_K %d): an insertion renumbers every kernel after it"
                    % (", ".join("%s (RT_DIAG_K %d)" % (n, ks[n]) for n in early), last_bc, ks[last_bc]))
        return
    result.summary = "MBOIT RT_DIAG_K %d..%d after the last beacon twin's %d" % (
        min(ks[n] for n in MBOIT), max(ks[n] for n in MBOIT), ks[last_bc])
