"""Regression guard: pipeline-cache driver calls go through the driver gate.

Intel Windows (igvk64, Arc A750 driver 101.8991, #1490 / #1491) crashed at login with an access violation
on a 'VK pipeline batch' thread that held NO compile crumb, while another thread was 0.0 s into a (gated)
create. Every create was already serialized (#1334); the unserialized driver call was the progress save's
vkGetPipelineCacheData on the ~80 MB shared cache, run by a compile worker beside that create. The fix:
  * vkGetPipelineCacheData / vkMergePipelineCaches / vkCreatePipelineCache / vkDestroyPipelineCache are never
    called raw under indra/newview: the wrappers in vk_pipeline.cpp (vkPipelineCache*Gated) hold
    VkPipelineDriverGate (low priority) plus a driver-op crumb around the one driver call.
This check scans for the raw calls.
Old code (raw calls) fails it. A raw call that genuinely must stay
(a dev tool, a wrapper body) opts out with the comment  // cache-gate-ok  (tools/ is not scanned).
"""
import os
import re

NAME = "pipeline-cache-gate"
STAGE = "source"
DESCRIPTION = "no raw pipeline-cache driver call under indra/newview (they go through the gated wrappers)"
GUARDS = ("Intel Windows igvk64 access violation at login from a pipeline-cache read (vkGetPipelineCacheData) beside "
          "a gated create (#1490 / #1491, #1334)")

RAW = re.compile(r"\bvk(?:GetPipelineCacheData|MergePipelineCaches|CreatePipelineCache|DestroyPipelineCache)\s*\(")
EXTS = (".cpp", ".h", ".hpp", ".inl")


def strip(line):
    line = re.sub(r'"(?:\\.|[^"\\])*"', '""', line)
    return line.split("//", 1)[0]


def read(path):
    with open(path, encoding="utf-8", errors="replace") as fh:
        return fh.read()


def run(ctx, result):
    scanned = 0
    for base, dirs, files in os.walk(ctx.path("indra", "newview")):
        dirs[:] = [d for d in dirs if d not in ("tools", "third_party") and not d.startswith("build-")]
        for f in files:
            if not f.endswith(EXTS):
                continue
            scanned += 1
            path = os.path.join(base, f)
            in_block = False
            for n, raw in enumerate(read(path).splitlines(), 1):
                text = raw.strip()
                if in_block:
                    in_block = "*/" not in text
                    continue
                if text.startswith("/*"):
                    in_block = "*/" not in text
                    continue
                if text.startswith("*") or "cache-gate-ok" in raw:
                    continue
                if RAW.search(strip(raw)):
                    result.fail("%s:%d calls a pipeline-cache driver function directly; use vkPipelineCache*Gated "
                                "(vk_pipeline.h): %s" % (ctx.relative(path), n, text[:100]))

    result.summary = "%d files scanned" % scanned
