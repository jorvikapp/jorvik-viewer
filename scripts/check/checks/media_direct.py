"""Regression guard for the direct stage of media on prims (TVs, web pages): a ring of stage buffers per live media.

A media frame used to travel through the shared texture preparation tickets like a decoded texture: the main thread
snapshots the pixels, a worker prepares them, a later frame records the copy, and the ticket holds its media slot
until its descriptor bank retires. That is four full-frame CPU passes and at most one frame every few render frames.
The direct stage leases each live media a small ring of persistently mapped stage buffers from the prep service
(the service stays the only owner of staging memory); the main thread copies the changed texels into a free entry
and the same frame records the copy into the bound image. An entry is written again only after that frame's fence.
No free entry skips the frame; no ring (budget, resize, first frame, unusual format) uses the tickets as before.

  * the fixture (scripts/check/test_media_direct.cpp, includes indra/newview/vkgfx/llvkmediadirect.h): an entry in
    flight or pinned is never picked, a two-entry ring serves every frame with two frames in flight, the budget
    admits four HD TVs and not a fifth, a resize / first frame / pending ticket goes to the tickets, the copied
    rectangle is clamped to the image (an untrusted one becomes the whole frame);
"""
import os
import shutil
import subprocess
import tempfile

NAME = "media-direct"
STAGE = "source"
DESCRIPTION = "media on prims direct stage: ring entry reuse, budget, route and copied region rules (llvkmediadirect.h fixture)"
GUARDS = ("Choppy media on prims (5-10 fps on screen while the page paints 30+): media frames queued behind "
          "preparation tickets; a stage buffer rewritten while a frame in flight still copies from it.")

HEADER = "indra/newview/vkgfx/llvkmediadirect.h"
FIXTURE = "scripts/check/test_media_direct.cpp"


def run(ctx, result):
    if not os.path.isfile(ctx.path(HEADER)):
        result.fail(HEADER + " is missing: media on prims have no direct stage (every frame waits for a ticket)")
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if cxx:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_media_direct")
            c = subprocess.run([cxx, "-std=c++17", "-O2", "-Wall", "-I" + os.path.dirname(ctx.path(HEADER)),
                                ctx.path(FIXTURE), "-o", exe], capture_output=True, text=True)
            if c.returncode != 0:
                result.fail("test_media_direct.cpp did not compile:\n" + c.stderr[-2000:])
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode != 0:
                result.fail("test_media_direct failed:\n" + r.stdout[-2000:])
                return
    if not cxx:
        result.warn("no C++ compiler found: the fixture not run")
        result.summary = "skipped (no compiler)"
        return
    result.summary = "ring / budget / route / region rules tested"
