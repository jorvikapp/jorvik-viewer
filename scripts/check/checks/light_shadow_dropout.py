"""Regression guard for the LIGHT / SHADOW DROPOUT (2026-11-13).

The owner, StallionsDale at night, an overhead camera: a gazebo lit magenta / cyan with crisp shadows lost them on
a small camera move -- the dome washed out by a light its roof should block -- and a straight line crossed the
lower screen, shadowed on one side and not the other. Two limits took a light's SHADOW away while the lossless
froxel walk kept lighting it (the wash-out: lit unshadowed):
  * THE LIGHT GRID'S EDGE: pass 15 (stochastic local-light shadows / ReSTIR DI) took the extended light set (every
    point light, record-less projectors) from the light grid's cells only, and the lit kernels gave that set its
    shadow only inside the grid (deferRsStoch: regirCell(P) != REGIR_NO_CELL). The grid is a camera-centred
    clipmap -- +-128 m across, +-64 m up / down at the defaults, its faces snapped to the 8 m outer cells -- so a
    camera ~70 m up had the ground at the bottom face: an 8 m snap switched whole scenes between shadowed and
    unshadowed, with a line where the terrain crossed the face. A hard, popping distance limit on shadows.
  * THE CLUSTER LIST BUDGET: clean_lights.comp lists at most CLUSTER_CAP lights per cluster (shadowed projectors
    first, then the camera-importance order). RenderVKRTProjShadowMax goes to 256, so the shadowed projectors
    alone could overflow it (the lit guard's "shadowed-projector overflow", 10-15 clusters a frame in the
    owner's log); every consumer that walked the list alone gave the lights past the cap no shadow, in tile x
    depth-slice blocks.
The fix: deferRsStoch holds on every ReSTIR frame; pass 15's out-of-grid walk takes the whole set (rsInSet) from
the pixel cluster's FULL list; every shadow consumer of a cluster list walks the whole light table where the list
overflowed (clean_lights_common.glsl clusterWalkAll / clusterShadowedWalkAll); CLUSTER_CAP 64 -> 127 (the packing's
limit, the measured demand was 112); a rate-limited #VKLitGuard line names the lights each limit reached.
What this check keeps: the cap's twins (shader / host / vqbench) agree, fit the 7-bit packing and are the measured
demand (127). (The consumers' walk rule and the host log wiring are no longer pinned here.)
"""
import re

NAME = "light-shadow-dropout"
STAGE = "source"
DESCRIPTION = "the cluster light list cap (CLUSTER_CAP) agrees across shader, host and vqbench and fits its 7-bit packing"
GUARDS = ("A light losing its shadow on a small camera move while still lighting the scene (a washed-out, "
          "unshadowed area bounded by a straight line): the cluster list cap drifting between its twins or past the packing.")

SH = "indra/vkclean/shaders/"


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()

    fail = []
    common = read(SH + "clean_lights_common.glsl")
    host_h = read("indra/newview/vkgfx/llcleanrenderervk.h")
    vqb = read("indra/vqbench/vqb_main.cpp")

    # the cap and its twins
    m = re.search(r"#define CLUSTER_CAP (\d+)u", common)
    mh = re.search(r"CLUSTER_GZ = 24, CLUSTER_CAP = (\d+);", host_h)
    mv = re.search(r"CLUSTER_COUNT = GX \* GY \* GZ, CLUSTER_CAP = (\d+);", vqb)
    cap = int(m.group(1)) if m else None
    if not (m and mh and mv):
        fail.append("CLUSTER_CAP not found in clean_lights_common.glsl / llcleanrenderervk.h / vqb_main.cpp")
    else:
        if not (cap == int(mh.group(1)) == int(mv.group(1))):
            fail.append("CLUSTER_CAP twins disagree: shader %s, host %s, vqbench %s" % (cap, mh.group(1), mv.group(1)))
        if cap > 127:
            fail.append("CLUSTER_CAP %d > 127: clusterShadowedLen packs the shadowed run in 7 bits" % cap)
        if cap < 127:
            fail.append("CLUSTER_CAP %d: the measured demand (112 lights in one cluster, 2026-11-13) wants 127" % cap)

    for f in fail:
        result.fail(f)
    if not fail:
        result.summary = "CLUSTER_CAP %d agrees across shader, host and vqbench" % cap
