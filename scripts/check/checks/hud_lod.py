"""Source guard: HUD attachments capture and draw their FINEST level (#1676).

The VK cull draws a HUD instance at its highest RESIDENT level, so the ingest must make the
finest level resident. LL's live volume of a HUD prim keeps its creation detail (LOD 0: a
cylinder's 6-sided profile) under VK, and the LOD convergence block used to skip HUDs, so
round HUD gauges drew as hexagons.
  CONVERGE    llvovolume.cpp's LOD CONVERGENCE block runs for HUD attachments: its gate does not
              exclude isHUDAttachment() (negative guard).
"""
import re

NAME = "hud-lod"
STAGE = "source"
DESCRIPTION = "the LOD convergence gate does not exclude HUD attachments (their finest LOD is captured)"
GUARDS = "#1676: round HUD prims (sailing compasses) drawn as hexagons (LOD 0) under Vulkan."

VOL = "indra/newview/llvovolume.cpp"


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def run(ctx, result):
    vol = _strip_comments(open(ctx.path(VOL), encoding="utf-8").read())

    # CONVERGE: the block that ends in noteConverge(); its gate is the `if (...) {` right
    # after the conv_waiting declaration.
    wait = vol.find("bool conv_waiting = false;")
    note = vol.find("noteConverge(", wait if wait >= 0 else 0)
    gate = re.match(r"\s*if\s*\(([^\n{]*)\)\s*\{", vol[wait + len("bool conv_waiting = false;"):]) if wait >= 0 else None
    if wait < 0 or note < 0 or gate is None:
        result.fail("CONVERGE: llvovolume.cpp's LOD CONVERGENCE block (conv_waiting ... noteConverge) not found")
        return
    if "isHUDAttachment" in gate.group(1):
        result.fail("CONVERGE: the LOD CONVERGENCE gate excludes HUD attachments again -- their finest "
                    "level is then never captured (live level = creation LOD 0)")
        return
    result.summary = "the LOD convergence gate keeps HUD attachments"
