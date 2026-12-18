"""Regression guard: in the transparent avatar layer (#1209 / #1328) the world adds nothing.

An avatar-only recording (LLCleanRendererVK::mSnapMatte) keeps the layer's avatars in the main
view and carries their coverage in the HDR scene's alpha; the world only holds them out
(recordSnapHoldout). The main-view LISTS are emptied of the world on the GPU: the legacy cull's
kCullAvatarsOnly (clean_cull.comp) and the cluster selection's CLV_AVATARS_ONLY. Every main-view
draw that does NOT come from those lists must test the one gate, snapAvatarLayerNow() -- a draw
that forgets it can paint world colour and alpha over the transparent background (the sea wave
grid was not gated before this check).

Check (a silent, snapshot-only visual regression with no behaviour test): every listed world draw site tests the gate.
"""
import re

NAME = "snapshot-avatar-layer-gate"
STAGE = "source"
DESCRIPTION = "transparent avatar layer: every world draw outside the culled lists tests snapAvatarLayerNow()"
GUARDS = ("World surfaces (water, precipitation, snow, god rays, translucent layers) drawn into the "
          "transparent avatar layer over its cut-out background.")

CPP = "indra/newview/vkgfx/llcleanrenderervk.cpp"

# (what, a regex that must match one line of llcleanrenderervk.cpp: the site and its gate)
SITES = (
    ("the sea wave grid (pass 2b water)", r"if \(seaVerts && mWaterWavePipe && !snapAvatarLayerNow\(\)\)"),
    ("the precipitation (pass 2b)", r"mWeather->precipNow\(\) && !snapAvatarLayerNow\(\)\)"),
    ("the snow surface mesh (G-buffer)", r"if \(mWeatherMeshNow && mWeather && !snapAvatarLayerNow\(\)\)"),
    ("the snow surface mesh (pre-pass)", r"meshPreReady\(snowVar\) && !snapAvatarLayerNow\(\)\)"),
    ("the god rays", r"!mOrthoView && !snapAvatarLayerNow\(\)\)"),
)


def run(ctx, result):
    with open(ctx.path(CPP), encoding="utf-8", errors="replace") as f:
        cpp = f.read()

    # The sites outside the lists.
    for what, pattern in SITES:
        if not re.search(pattern, cpp):
            result.fail("%s: %s does not test snapAvatarLayerNow()" % (CPP, what))
    result.summary = "every listed world draw site tests snapAvatarLayerNow()"
