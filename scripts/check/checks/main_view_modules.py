"""THE VIEW KINDS AS COMPILE-TIME CONSTANTS (#1713): the deferred lighting modules dispatched only for the main view
compile probeCapture() / mirrorPass() as constants (clean_draw_common.glsl), which removes the probe-capture sky path
and the mirror branches from them (the uber kernel -31 %, the reflect passes -60 %).

regen_world_spv.py tags them: MAIN_VIEW_ONLY (-DCLEAN_MAIN_VIEW_ONLY: both false) for the kernels only
recordDeferredLighting binds (the split, the light grid, the VR GI BASE twin), NO_PROBE_CAPTURE
(-DCLEAN_NO_PROBE_CAPTURE: the capture test false, the mirror test live) for the uber kernel family, which the planar
mirror binds too (recordMirror -> recordUberOnSet, its view's sun_color.w = 2). Probe faces draw their own capture
modules (ProbeDefer, the capture FS: CLEAN_CAPTURE).

Pinned here (the regen manifest only): the tagged lists cover those modules and name only built ones, each tagged
variant carries its define, the two lists are disjoint, and no capture module is tagged.
"""
import sys

NAME = "main-view-modules"
STAGE = "source"
DESCRIPTION = "main-view-only lighting modules are tagged in the regen manifest; no capture module is tagged"
GUARDS = ("#1713: a lighting module compiled with the view tests as constants bound by a probe face (sun_color.w = 1) "
          "or the planar mirror (sun_color.w = 2) would light that view as the main camera -- the capture sky, the "
          "mirror's clusters / forward axis / clip wrong -- and a main-view module losing its tag regrows ~100k words.")


# The modules recordDeferredLighting alone binds (DSP_* / DFP_* / mLightGridPipe / mSkinSssPipe / mGiVrBasePipe).
MUST_MAIN = ("kWorldDeferShadowSpv", "kWorldDeferReflectHalfSpv", "kWorldDeferReflectSharpSpv", "kWorldLightGridSpv",
             "kWorldDeferBaseSpv", "kWorldDeferLocalSpv", "kWorldDeferTileClassifySpv", "kWorldDeferShadowClassifySpv",
             "kWorldDeferSkinSssSpv", "kWorldDeferSkinSssVSpv", "kWorldDeferBaseGiVrSpv")
# deferAuxBasePipe() / deferAuxLocalPipe()'s modules: the main view (XLU / debug / startup) and the planar mirror.
MUST_AUX = ("kWorldDeferAuxBaseSpv", "kWorldDeferAuxLocalSpv", "kWorldDeferBasicSpv")


def run(ctx, result):
    bad = []
    vk = ctx.path("indra/vkclean")
    sys.path.insert(0, vk)
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    main = getattr(regen, "MAIN_VIEW_ONLY", frozenset())
    uber = getattr(regen, "NO_PROBE_CAPTURE", frozenset())
    entries = {e[2]: e for e in regen.SHADERS + getattr(regen, "DEV_SHADERS", [])}
    for n in MUST_MAIN:
        if n not in main:
            bad.append(n + " is not in regen_world_spv.py MAIN_VIEW_ONLY (only the main view's lighting binds it)")
    for n in MUST_AUX:
        if n not in uber:
            bad.append(n + " is not in regen_world_spv.py NO_PROBE_CAPTURE (the auxiliary deferred lighting family)")
        if n in main:
            bad.append(n + " is MAIN_VIEW_ONLY, but the planar mirror binds it (deferAux*Pipe(): mirrorPass() must stay live)")
    for n in sorted(main & uber):
        bad.append(n + " is in both MAIN_VIEW_ONLY and NO_PROBE_CAPTURE")
    for n in sorted(main | uber):
        e = entries.get(n)
        if e is None:
            bad.append(n + ": tagged in regen_world_spv.py but not built (a stale name)")
            continue
        flags = regen.variant(e)[2]
        want = "-DCLEAN_MAIN_VIEW_ONLY" if n in main else "-DCLEAN_NO_PROBE_CAPTURE"
        if want not in flags:
            bad.append(n + ": its variant does not carry " + want)
        if "-DCLEAN_CAPTURE" in flags or e[0] in ("clean_probe_defer.comp",):
            bad.append(n + ": a probe-capture module tagged main-view")
    # A dev twin (clock / register probe) measures the module it shadows: the same define.
    for n in sorted(main | uber):
        twin = n[:-len("Spv")] + "ClockSpv"
        if not n.endswith("ClockSpv") and twin in entries and twin not in (main if n in main else uber):
            bad.append(twin + ": the clock twin of " + n + " lacks its view define")
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d main-view-only modules, %d main view + mirror (uber) modules; manifest consistent" % (
            len(main), len(uber))
