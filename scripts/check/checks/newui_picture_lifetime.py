"""Viewer pictures shown by the new UI are re-checked every frame (#1825).

SSRmlUiVK::externalTexture samples a viewer-owned VkImageView in place. LLRenderVK frees a replaced,
evicted or resized UI image kDeferFrames (3) frames after destroyTexture, so the owner of the UI handle
(SSRmlUiAtlas::syncViewerImages) must bind and compare every resident picture every frame and release
the handle inside that window. Throttled to 4 Hz, a picture whose image went between two sweeps stayed
live in the UI with a freed view; the next descriptor snapshot wrote it into vkUpdateDescriptorSets and
the driver crashed (#1825). The bind is also what keeps a shown picture out of the UI cache's LRU.

Source check: in syncViewerImages, the loop over the resident images is at the top level of the
function body (not inside a time / frame gate) and binds each image.
"""
import re

NAME = "newui-picture-lifetime"
STAGE = "source"
DESCRIPTION = "the new UI's viewer pictures are bound and validated every frame (externalTexture lifetime)"
GUARDS = "A throttled picture sweep that lets the UI keep a freed viewer image view (driver crash in vkUpdateDescriptorSets)."

SOURCE = "indra/newview/ssrmluiatlas.cpp"
FUNCTION = "bool SSRmlUiAtlas::syncViewerImages()"
LOOP = "for (auto it = pool.images.begin(); it != pool.images.end();)"


def body(text, start):
    """The function body from its opening brace to the matching close (comments and strings blanked)."""
    clean = re.sub(r"//[^\n]*|/\*.*?\*/", lambda m: " " * len(m.group(0)), text, flags=re.S)
    # character literals first ('"' would otherwise open a string), then strings
    clean = re.sub(r"'(?:\\.|[^'\\])'|\"(?:\\.|[^\"\\])*\"", lambda m: m.group(0)[0] + " " * (len(m.group(0)) - 2) + m.group(0)[-1],
                   clean)
    open_at = clean.index("{", start)
    depth = 0
    for i in range(open_at, len(clean)):
        if clean[i] == "{":
            depth += 1
        elif clean[i] == "}":
            depth -= 1
            if depth == 0:
                return open_at, clean[open_at:i + 1]
    return open_at, None


def run(ctx, result):
    try:
        with open(ctx.path(SOURCE), encoding="utf-8") as f:
            text = f.read()
    except OSError as e:
        result.fail("%s: %s" % (SOURCE, e))
        return
    start = text.find(FUNCTION)
    if start < 0:
        result.fail("%s: %s not found" % (SOURCE, FUNCTION))
        return
    _, fn = body(text, start)
    if fn is None:
        result.fail("%s: unbalanced braces in syncViewerImages" % SOURCE)
        return
    loop = fn.find(LOOP)
    if loop < 0:
        result.fail("%s: the resident-picture loop (%s) is gone from syncViewerImages" % (SOURCE, LOOP))
        return
    depth = fn[:loop].count("{") - fn[:loop].count("}")
    if depth != 1:
        result.fail("%s: the resident-picture loop in syncViewerImages is nested (depth %d): it must run every frame, "
                    "not behind a time / frame gate (#1825)" % (SOURCE, depth))
        return
    _, inner = body(fn, loop)
    if inner is None or "bindViewerImage(" not in inner:
        result.fail("%s: the resident-picture loop no longer binds each picture (bindViewerImage)" % SOURCE)
        return
    result.summary = "resident pictures bound and validated every frame"
