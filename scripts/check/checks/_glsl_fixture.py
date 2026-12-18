"""Shared pieces for the checks that run the SHADERS' OWN functions on the CPU.

A check preprocesses a production variant exactly as regen_world_spv.py builds it (glslc -E with the variant's own
-D flags: every #if resolved, every macro expanded, comments gone), cuts the functions it tests out of the output,
turns the GLSL into C++ over glm (the 3p package's, the build's own) and compiles them into a fixture that replays
cases. Nothing here knows any shader's contents: a cut that finds nothing returns None and the check fails on it.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

from checks._packages import package_include


def regen(ctx):
    """indra/vkclean/regen_world_spv.py, the manifest of production (and developer) variants."""
    sys.path.insert(0, ctx.path("indra/vkclean"))
    try:
        import regen_world_spv
    finally:
        sys.path.pop(0)
    return regen_world_spv


def tools(ctx):
    """(c++ compiler, glslc, glm include dir) -- any of them None when missing."""
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    glslc = os.environ.get("GLSLC") or shutil.which("glslc")
    glm = package_include(ctx, "glm/glm.hpp")
    return cxx, glslc, (str(glm) if glm else None)


def preprocess(glslc, rg, name):
    """glslc -E of the named production / developer variant: (text, None) or (None, error)."""
    entries = {e[2]: e for e in list(rg.SHADERS) + list(getattr(rg, "DEV_SHADERS", []))}
    if name not in entries:
        return None, "regen_world_spv.py builds no " + name
    path, stage, flags = rg.variant(entries[name])
    r = subprocess.run([glslc, "-E", "-fshader-stage=" + stage, "--target-env=vulkan1.3",
                        *[f for f in flags if f.startswith(("-D", "-I"))], path], capture_output=True, text=True)
    if r.returncode:
        return None, "glslc -E failed for %s:\n%s" % (name, r.stderr[:2000])
    return r.stdout, None


def _body_at(text, start, after_head):
    """The definition starting at `start` (its head ending at after_head) through its matching closing brace; None for
    a prototype."""
    j = text.find("{", after_head)
    semi = text.find(";", after_head)
    if j < 0 or (0 <= semi < j):
        return None
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[start:k + 1] + "\n"
    return None


def cut(text, head):
    """The function whose definition starts a line with `head` (e.g. "uvec3 bsCellHash("), through its matching
    closing brace; None when the text has no such definition."""
    for m in re.finditer(r"^[ \t]*" + re.escape(head), text, re.M):
        body = _body_at(text, m.start(), m.end())
        if body is not None:
            return body
    return None


_DEF = re.compile(r"^[ \t]*(?:const\s+)?(?:[A-Za-z_]\w*)\s+([A-Za-z_]\w*)\s*\(", re.M)
_KEYWORDS = {"if", "for", "while", "switch", "return", "else", "do"}


def definitions(text):
    """{function name: [definition text, ...]} for every function defined in the preprocessed text."""
    out = {}
    for m in _DEF.finditer(text):
        if m.group(1) in _KEYWORDS:
            continue
        body = _body_at(text, m.start(), m.end())
        if body is not None:
            out.setdefault(m.group(1), []).append(body)
    return out


def callees(text, code, skip=()):
    """Every function of the text that `code` calls (transitively), callees first; names in `skip` are left out."""
    defs = definitions(text)
    order = []
    seen = set()

    def visit(name):
        if name in seen or name in skip or name not in defs:
            return
        seen.add(name)
        for body in defs[name]:
            for callee in re.findall(r"\b([A-Za-z_]\w*)\s*\(", body[body.find("{"):]):
                if callee != name:
                    visit(callee)
        order.extend(defs[name])

    for callee in re.findall(r"\b([A-Za-z_]\w*)\s*\(", code):
        visit(callee)
    return "".join(order)


def block_from(text, anchor):
    """From the statement `anchor` to the end of the block that encloses it (exclusive of its closing brace); None when
    the anchor is not in the text."""
    i = text.find(anchor)
    if i < 0:
        return None
    depth = 0
    for k in range(i, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth < 0:
                return text[i:k] + "\n"
    return None


def cut_with_callees(text, heads, skip=()):
    """The functions starting with each of `heads` and every function of the text they call (transitively), callees
    first; names in `skip` are left for the fixture to provide. None when a head is not defined."""
    defs = definitions(text)
    order = []
    seen = set()

    def visit(name, stack=()):
        if name in seen or name in skip or name not in defs:
            return
        seen.add(name)
        for body in defs[name]:
            inner = body[body.find("{"):]
            for callee in re.findall(r"\b([A-Za-z_]\w*)\s*\(", inner):
                if callee != name:
                    visit(callee)
        order.extend(defs[name])

    for head in heads:
        m = re.match(r"\s*(?:const\s+)?\w+\s+(\w+)\s*\(", head)
        if not m or m.group(1) not in defs:
            return None
        visit(m.group(1))
    return "".join(order)


_LIT = re.compile(r"(?<![\w.])(\d+\.\d*(?:[eE][-+]?\d+)?|\.\d+(?:[eE][-+]?\d+)?|\d+[eE][-+]?\d+)(?![\w.])")
_SWZ = ("xyzw", "rgba")


def to_cpp(src):
    """Preprocessed GLSL -> C++ over glm (GLM_FORCE_SWIZZLE: swizzles are member functions). Handles loop hints,
    out / inout parameters, array constructors, float literals and swizzles (.r / .g / .b / .a as fields)."""
    src = re.sub(r"\[\[(?:dont_)?unroll\]\]", "", src)
    src = re.sub(r"\b(?:out|inout)\s+(\w+)\s+(\w+)", r"\1& \2", src)
    src = re.sub(r"\bin\s+(\w+\s+\w+\s*[,)])", r"\1", src)
    # T name[N] = T[N](a, b, ...)  ->  T name[N] = {a, b, ...}
    src = _close_array_ctors(re.sub(r"\b\w+\[\d+\]\s*\(", "@ARRAY{", src))

    def swz(m):
        s = m.group(1)
        if len(s) == 1:
            return "." + "xyzw"["rgba".index(s)] if s in "rgba" else "." + s
        t = s.translate(str.maketrans("rgba", "xyzw"))
        return "." + t + "()"

    src = re.sub(r"\.([xyzw]{2,4}|[rgba]{2,4}|[rgba])\b(?!\s*\()", swz, src)
    return _LIT.sub(lambda m: m.group(1) + "f", src)


def _close_array_ctors(src):
    """The array constructors opened by to_cpp ("@ARRAY{") end at their matching ")": make it "}"."""
    out = []
    i = 0
    key = "@ARRAY{"
    while True:
        j = src.find(key, i)
        if j < 0:
            out.append(src[i:])
            return "".join(out)
        k = j + len(key) - 1
        out.append(src[i:j] + "{")
        depth = 1
        p = k + 1
        while p < len(src) and depth:
            if src[p] == "(":
                depth += 1
            elif src[p] == ")":
                depth -= 1
                if depth == 0:
                    break
            p += 1
        out.append(_close_array_ctors(src[k + 1:p]) + "}")
        i = p + 1


PRELUDE = """#define GLM_FORCE_SWIZZLE
#define GLM_FORCE_CTOR_INIT
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
using namespace glm;
typedef uint32_t uint;
"""


def build_run(cxx, glm, fixture, files, args=(), defines=(), include_dirs=()):
    """Compile `fixture` with each {MACRO: text} of `files` written to an include file named by -DMACRO="path" (the
    converted shader functions, cut blocks), run it with args: (returncode, output). A compile failure returns
    (None, the compiler's output)."""
    with tempfile.TemporaryDirectory() as tmp:
        macros = []
        for n, (macro, text) in enumerate(sorted(files.items())):
            f = os.path.join(tmp, "f%d.inc" % n)
            with open(f, "w") as o:
                o.write(text)
            macros.append('-D%s="%s"' % (macro, f))
        pre = os.path.join(tmp, "prelude.h")
        with open(pre, "w") as o:
            o.write(PRELUDE)
        exe = os.path.join(tmp, "t")
        c = subprocess.run([cxx, "-std=c++17", "-O1", "-w", "-isystem", glm, *["-I" + d for d in include_dirs],
                            "-include", pre, *macros, *["-D" + d for d in defines], fixture, "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            return None, c.stdout + c.stderr
        r = subprocess.run([exe, *args], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr
