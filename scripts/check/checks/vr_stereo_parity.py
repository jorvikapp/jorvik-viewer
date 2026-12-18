"""Regression guard for VR stereo parity (#1608): every compute pass runs per view in layered stereo, or is declared
single-view on purpose.

Layered stereo (#1075) renders one image per eye in ONE recording: screen targets are N-layer images, raster passes go
multiview, and a compute pass is LAYERED -- dispatched z = N, its view = gl_WorkGroupID.z (clean_view.glsl
CLEAN_VIEW_Z), every per-view image a 2D_ARRAY with a layer per eye. #1608 made the families that had run with one
layer for both eyes (one eye showing the other's image / history, the reflections doubled, RCAS sharpening eye 0 only)
layered one by one.

The check reads every production compute variant as it is built (regen_world_spv.py flags, glslc -E) and requires:
  LAYERED   a kernel that takes its view from the dispatch writes only arrayed images (a 2D image written per view is
            both eyes writing one image);
  DECLARED  a kernel that is not layered and writes a 2D image is on SINGLE_VIEW below -- view-independent work (sky /
            cloud / weather / terrain tables, the exposure), or a family off in stereo (motion blur, adaptive VRS,
            snapshots). A family taken back to one layer (the pre-#1608 RCAS) or a new screen pass written single-view
            fails here until it is layered or listed with its reason.
Not covered (host side): the stereo pipeline's kViewCount specialisation, the dispatch's z = N, the N-layer image the
host binds, and the raster passes (multiview).
"""
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

NAME = "vr-stereo-parity"
STAGE = "source"
DESCRIPTION = "every compute pass is layered per view (arrayed outputs) or declared single-view on purpose (stereo parity, #1608)"
GUARDS = ("#1608: a compute family running in layered stereo with one image for both eyes (a 2D image written by a layered "
          "kernel, or a screen pass left single-view) -- one eye showing the other's image / history. Host-side "
          "layering (kViewCount, dispatch z, the image's layers) is not covered.")

# view-independent or off in stereo: compute kernels that write 2D images once for every view
SINGLE_VIEW = {
    # view-independent tables / simulations (one for every eye)
    "kWorldSkyLutSpv": "the sky LUT", "kWorldPhysSkyTransSpv": "the physical sky's transmittance LUT",
    "kWorldPhysSkyMsSpv": "the physical sky's multiple-scattering LUT", "kWorldPhysSkyViewSpv": "the sky-view LUT (eye-independent at VR's IPD)",
    "kWorldVolIntegrateSpv": "the camera medium's air table", "kWorldVolCloudWeatherSpv": "the cloud weather map",
    "kWorldVolCloudWeatherMipSpv": "the cloud weather map's mips", "kWorldVolCloudShadowSpv": "the cloud shadow map",
    "kWorldVolCloudPanoSpv": "the cloud panorama", "kWorldTerrainBakeSpv": "the terrain bake",
    "kWorldWeatherSnowCoverSpv": "the snow cover map", "kWorldWeatherSnowInstSpv": "the per-instance snow",
    "kWorldWeatherSnowAvatarSpv": "the per-instance snow (avatars)", "kWorldWeatherSnowStampSpv": "the snow cover map",
    "kWorldWeatherSnowBermSpv": "the snow cover map", "kWorldWeatherSnowRingSpv": "the snow ring",
    "kWorldWeatherShelterPrepSpv": "the shelter map", "kWorldWeatherShelterClearSpv": "the shelter map",
    "kWorldWeatherShelterPublishSpv": "the shelter map", "kWorldWeatherSnowMeshSpv": "the snow mesh reference",
    "kWorldWeatherSnowMeshTilesSpv": "the snow mesh reference", "kWorldWeatherRunoffSpv": "the run-off flow map",
    "kWorldExposureSpv": "the auto exposure (one value for both eyes)",
    # off in stereo (LLCleanRendererVK::initViewCount's list)
    "kWorldMblurTileSpv": "motion blur (off in stereo)", "kWorldMblurNeighborSpv": "motion blur (off in stereo)",
    "kWorldMblurReconSpv": "motion blur (off in stereo)", "kWorldVrsRateSpv": "adaptive VRS (static foveation in stereo)",
    "kWorldSnapAccumSpv": "snapshots (off in stereo)", "kWorldSnapHoldoutSpv": "snapshots (off in stereo)",
    "kWorldSelectionFgSpv": "the selection outline (off in stereo)",
    "kWorldReplayNv12Spv": "the replay capture's colour conversion (the window's image)",
    "kWorldFgDilateSpv": "frame generation's DLSS-G input dilation (frame generation is off in VR: llvkframegenpolicy Block::Vr)",
}
LAYERED = re.compile(r"kViewCount\s*>\s*1\s*\?\s*gl_WorkGroupID\.z")
DECL = re.compile(r"\buniform\s+(?:(?:readonly|writeonly|coherent|restrict|volatile)\s+)*([iu]?image2D(?:Array)?)\s+(\w+)\s*;")
STORE = re.compile(r"\bimageStore\s*\(\s*(\w+)")


def run(ctx, result):
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    if not glslc:
        result.warn("no glslc: the compute passes' layering not read")
        result.summary = "skipped (tools)"
        return
    sys.path.insert(0, ctx.path("indra/vkclean"))
    try:
        import regen_world_spv as regen
    finally:
        sys.path.pop(0)
    entries = [e for e in regen.SHADERS if e[1] == "comp"]

    def one(e):
        path, stage, flags = regen.variant(e)
        r = subprocess.run([glslc, "-E", "-fshader-stage=" + stage, "--target-env=vulkan1.3",
                            *[f for f in flags if f.startswith(("-D", "-I"))], path], capture_output=True, text=True)
        if r.returncode:
            return e[2], None, r.stderr[:1500]
        decl = {m.group(2): m.group(1) for m in DECL.finditer(r.stdout)}
        flat = sorted({s for s in STORE.findall(r.stdout) if s in decl and not decl[s].endswith("Array")})
        return e[2], (bool(LAYERED.search(r.stdout)), flat), None

    with ThreadPoolExecutor(max_workers=max(1, os.cpu_count() or 1)) as ex:
        res = list(ex.map(one, entries))
    bad = []
    layered_n = 0
    for name, got, err in res:
        if got is None:
            bad.append("glslc -E failed for %s:\n%s" % (name, err))
            continue
        layered, flat = got
        layered_n += layered
        if layered and flat:
            bad.append("LAYERED: %s takes its view from the dispatch but writes the 2D image(s) %s: both eyes write one "
                       "image (declare them image2DArray, written at the view's layer)" % (name, ", ".join(flat)))
        elif not layered and flat and name not in SINGLE_VIEW:
            bad.append("DECLARED: %s writes the 2D image(s) %s once for every view: layer it (CLEAN_VIEW_Z, arrayed "
                       "images, z = N) or list it in SINGLE_VIEW with why one image serves both eyes"
                       % (name, ", ".join(flat)))
    built = {e[2] for e in entries}
    stale = sorted(n for n in SINGLE_VIEW if n not in built)
    if stale:
        bad.append("SINGLE_VIEW names kernels the manifest no longer builds: %s (drop them)" % ", ".join(stale))
    if not layered_n:
        bad.append("no compute kernel takes its view from the dispatch (CLEAN_VIEW_Z): the layering test is blind")
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "%d layered compute kernels write arrayed images only; %d declared single-view" % (
            layered_n, len(SINGLE_VIEW))
