"""Every viewer pipeline is requested asynchronously; only governed worker bodies call the driver."""
from pathlib import Path
import re
import os
import shutil
import subprocess
import tempfile

NAME = "pipeline-async"
STAGE = "source"
DESCRIPTION = ("no render-thread pipeline creates (forbidden raw vkCreate*Pipelines scan with its mutation self-test); "
               "production async compile service fixture (UI-first admission, staged publication, cancellation, bounded "
               "queue)")
GUARDS = "RDNA2 renderer-init 253-second black frame and 24.6 GB RSS before compile-worker startup"

# These are implementation bodies, not synchronous exceptions. No first-frame/UI
# main-thread exception exists. Other Vulkan benchmarks are separate executables.
ALLOW = {
    "vkgfx/vk_pipeline.cpp": "batch scheduler and admitted worker implementation; compileQueue refuses the render thread",
    "vkgfx/llrendervk/vk_pipeline_ui.cpp": "two private UI Once builders, called only by requestCustomPipeline callbacks",
    "vkgfx/llfxruntimevk.cpp": "two private FX worker callbacks inside createCustomPipelineAdmitted, preserving the user's FX cache",
}
FORBIDDEN = re.compile(r"\b(?:vkCreateGraphicsPipelines|vkCreateComputePipelines|createComputePipeline|createGraphicsPipeline|vkPipelineBenchCreateOne)\s*\(")
RAW = re.compile(r"\bvkCreate(?:Graphics|Compute)Pipelines\s*\(")

def code(text):
    return re.sub(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'',
                  lambda m: "\n" * m[0].count("\n") + " ", text, flags=re.S)

def function_span(src, name):
    match = re.search(r"\b" + name + r"\s*\([^;{]*\)\s*\{", src)
    if not match: return (-1, -1)
    depth = 1
    end = match.end()
    while depth and end < len(src):
        depth += (src[end] == "{") - (src[end] == "}")
        end += 1
    return (match.start(), end)


def violations(root):
    problems = []
    for path in sorted(root.rglob("*")):
        rel = path.relative_to(root).as_posix()
        if path.suffix not in (".cpp", ".h", ".hpp", ".inl") or {"third_party", "tools"} & set(path.parts): continue
        if rel == "vkgfx/vk_pipeline.h": continue # declarations of worker-only compatibility APIs
        src = code(path.read_text())
        if rel not in ALLOW:
            for match in FORBIDDEN.finditer(src):
                problems.append(f"{rel}:{src.count(chr(10), 0, match.start())+1}: unapproved synchronous pipeline API")
        elif rel.endswith("vk_pipeline_ui.cpp"):
            spans = [function_span(src, name) for name in ("createUiPipelineOnce", "createUiWorldTextPipelineOnce")]
            for match in FORBIDDEN.finditer(src):
                if not RAW.match(src, match.start()) or not any(a <= match.start() < b for a, b in spans):
                    problems.append(rel + ": call outside the two private UI worker bodies")
            if len(RAW.findall(src)) != 2 or len(re.findall(r"\brequestCustomPipeline\s*\(", src)) != 2:
                problems.append(rel + ": UI allowlist covers exactly two custom worker callbacks")
            for name in ("createUiPipelineOnce", "createUiWorldTextPipelineOnce"):
                if len(re.findall(r"\b"+name+r"\s*\(", src)) != 2 or "static VkResult " + name not in src:
                    problems.append(rel + ": private UI builder escaped its request callback: " + name)
        elif rel.endswith("vk_pipeline.cpp"):
            spans = [function_span(src, name) for name in ("createGraphicsPipelineOnce", "createComputeQueuedOnce")]
            if len(RAW.findall(src)) != 2 or any(not any(a <= match.start() < b for a, b in spans) for match in RAW.finditer(src)):
                problems.append(rel + ": only the two governed Once implementations may call the driver")
        elif rel.endswith("llfxruntimevk.cpp"):
            for match in FORBIDDEN.finditer(src):
                if not RAW.match(src, match.start()): problems.append(rel + ": old synchronous convenience API")
            for match in RAW.finditer(src):
                prefix = src[max(0, match.start()-250):match.start()]
                if "createCustomPipelineAdmitted(" not in prefix or "[&](VkPipelineCache cache, VkPipeline* out)" not in prefix:
                    problems.append(rel + ": FX raw call outside admitted worker callback")
            if len(RAW.findall(src)) != 2:
                problems.append(rel + ": FX allowlist covers exactly two admitted callbacks")
    return problems

def run(ctx, result):
    root = Path(ctx.path("indra/newview"))
    for problem in violations(root): result.fail(problem)
    cxx = shutil.which("g++") or shutil.which("c++")
    if not cxx:
        result.fail("C++ compiler required for production async service CPU fixture")
        return
    with tempfile.TemporaryDirectory(prefix="pipeline-async-", dir=os.environ.get("TMPDIR")) as tmp:
        # Mutation checks: additions to the viewer cannot opt themselves out with
        # a comment/string/allowlist marker or by using the old convenience helper.
        probe = Path(tmp)/"viewer"
        probe.mkdir()
        unit = probe/"unexpected.cpp"
        for call in ("vkCreateGraphicsPipelines", "vkCreateComputePipelines", "createComputePipeline", "createGraphicsPipeline"):
            unit.write_text("void accidental() { " + call + "(); } // pipeline-async-ok\n")
            if len(violations(probe)) != 1: result.fail("source guard did not reject " + call)
        unit.write_text('// vkCreateComputePipelines();\nconst char* example="createComputePipeline()";\n')
        if violations(probe): result.fail("source guard confused comments/strings with calls")
        output = str(Path(tmp)/"fixture")
        command = [cxx, "-std=c++20", "-O1", "-pthread", "-ffunction-sections", "-fdata-sections",
                   "-Wl,--gc-sections", "-DLL_LINUX=1", "-DLL_WINDOWS=0",
                   "-I"+str(root/"vkgfx"), "-I"+str(root/"vkgfx/third_party/vulkan/include"),
                   ctx.path("scripts/check/test_pipeline_async.cpp"), "-o", output]
        compiled = subprocess.run(command, capture_output=True, text=True, timeout=90)
        if compiled.returncode:
            result.fail(compiled.stdout+compiled.stderr)
            return
        checked = subprocess.run([output], capture_output=True, text=True, timeout=20)
        if checked.returncode:
            result.fail(checked.stdout+checked.stderr)
            return
    result.summary = "CPU production fixture: UI-first admission, 22 GiB transient learning/import, staged publication, cancellation, repeated epochs, bounded queue; raw-call scan PASS"
