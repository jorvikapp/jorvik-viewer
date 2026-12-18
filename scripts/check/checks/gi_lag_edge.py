"""Guard THE LATE GI AT THE SCREEN'S EDGES (#1561, GI_LAG_EDGE): under RenderVKGILatencyFrame the combine reads last
frame's GI (clean_deferred_light.comp deferGiFetchLag). A pixel a turn, a zoom out or a dolly back brought in at the
screen's edge lay OFF last frame's screen: no tap, no ring texel. It went straight to the radiance cache's world cell at
P or, with none, to the probes' ambient with UNOCCLUDED probe specular -- the owner's smear at every leading edge of a
turn. Now a static receiver walks its own plane back into last frame's screen (the reveal march, edge mode).

The check runs BASE's OWN deferGiFetchLag (scripts/check/test_gi_lag.cpp "edge", via checks/_gi_lag_fixture.py) on a
scene of planes seen by last frame's camera and this frame's: a yaw turn onto a floor and onto a wall, a zoom out, a
dolly back and a slow turn each take, at the outermost and innermost new pixel, a texel of the same plane inside last
frame's screen near its edge through the march; a plane hidden at last frame's edge by an occluder takes none; the
on-screen march keeps its 1.5-texel minimum.
"""
from checks import _gi_lag_fixture

NAME = "gi-lag-edge"
STAGE = "source"
DESCRIPTION = "late (one-frame-latency) GI: BASE's own fetch walks a surface entering at the screen's edge back into last frame's screen"
GUARDS = ("#1561: smeared bands / ghosts at the screen's edges on every turn or zoom under RenderVKGILatencyFrame 1 "
          "(off-screen reprojections went straight to the cache's world cells or the unoccluded probes).")


def run(ctx, result):
    ran = _gi_lag_fixture.run_cases(ctx, result, "edge")
    if ran and result.passed:
        result.summary = "8 edge scenes + 2 reveal + hard-miss fallback + on-screen minimum on %s" % ", ".join(ran)
