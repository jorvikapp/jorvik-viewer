"""The script window's LSL model (#703, checks while typing): indra/newview/ssnewuilsl*.h/.cpp (sslsl).

Generates the built-in names (lsl_builtins.inc) from indra/newview/app_settings/keywords_lsl_default.xml (each
function's return and argument types, each event's parameters, each constant's type), compiles
scripts/check/test_lsl_model.cpp with the host C++ compiler (plain and -ffast-math) and runs it from the repository
root: the tokenizer, the parser and its recovery (one mistake gives one mark), names and scopes, the structure rules,
the queries the editor uses, the corpus of scripts that compile (no mark) and of broken ones (exactly their mark)
under scripts/check/data/lsl, and the speed of a 64 KB script. And the script window's IDE parts built on the model
(board 29): the type rules (no false mark, an unknown type silent, a 20000-term chain), Format (LSL and SLua,
blocked lines, the corpus round trip clean and idempotent), completion and hover words, argument hints, go to
definition and its history, uses, rename's targets and refusals, the outline's path and list.
"""
import os
import shutil
import subprocess
import tempfile
import xml.etree.ElementTree as ET

NAME = "lsl-model"
STAGE = "source"
DESCRIPTION = "LSL script model: tokenizer, parser, names, structure and type rules, queries, corpus and speed; format, assist, navigation, rename, outline tested"
GUARDS = ("A false mark on a script the server compiles, a cascade of marks from one mistake, a crash on deep "
          "nesting, a check slow enough to be felt while typing.")

KEYWORDS = "indra/newview/app_settings/keywords_lsl_default.xml"
TEST = "scripts/check/test_lsl_model.cpp"


def llsd(node):
    """An LLSD element as Python values (map, array, string, the rest as text)."""
    if node.tag == "map":
        kids = list(node)
        return {kids[i].text: llsd(kids[i + 1]) for i in range(0, len(kids) - 1, 2)}
    if node.tag == "array":
        return [llsd(k) for k in node]
    return node.text or ""


def cstr(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def builtins_inc(path):
    root = llsd(ET.parse(path).getroot()[0])
    out = []

    def params(entry):
        names, types = [], []
        for arg in entry.get("arguments") or []:
            for name, info in arg.items():
                names.append(cstr(name))
                types.append(cstr(info.get("type", "")))
        return "{" + ", ".join(types) + "}, {" + ", ".join(names) + "}"

    for name, e in sorted((root.get("functions") or {}).items()):
        out.append("{F, %s, %s, %s}," % (cstr(name), cstr(e.get("return", "void")), params(e)))
    for name, e in sorted((root.get("events") or {}).items()):
        out.append("{E, %s, \"void\", %s}," % (cstr(name), params(e)))
    for name, e in sorted((root.get("constants") or {}).items()):
        out.append("{C, %s, %s, {}, {}}," % (cstr(name), cstr(e.get("type", ""))))
    return "\n".join(out) + "\n"


def run(ctx, result):
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: LSL model tests not run")
        return
    for tag, flags in (("plain", []), ("fast-math", ["-ffast-math"])):
        with tempfile.TemporaryDirectory() as tmp:
            with open(os.path.join(tmp, "lsl_builtins.inc"), "w") as f:
                f.write(builtins_inc(ctx.path(KEYWORDS)))
            exe = os.path.join(tmp, "test_lsl_model")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror"] + flags +
                               ["-I" + tmp, "-I" + ctx.path("indra/newview"), ctx.path(TEST), "-o", exe, "-pthread"],
                               capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed (%s):\n%s%s" % (tag, c.stdout, c.stderr[-6000:]))
                return
            r = subprocess.run([exe], capture_output=True, text=True, cwd=ctx.path("."))
            if r.returncode:
                result.fail("%s: %s%s" % (tag, r.stdout[-6000:], r.stderr[-2000:]))
                return
            last = r.stdout.strip().splitlines()
    result.summary = "LSL model tests pass" + (" (%s)" % last[-1] if last else "")
