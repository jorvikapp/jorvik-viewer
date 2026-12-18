"""The new interface's kit values follow the boards (#703, decision 11).

Compiles scripts/check/test_newui_kit_values.cpp with ssnewuikitstyle.cpp (std only) and runs it:
the numbers in ssnewuikitvalues.h (concentric corners, heights, radii, weights), the token table
of both themes (semibold 600, radii 6 / 14 / 16 and the nested ones, bar 28 / controls 22 / rows
28 / dense 22 / tabs 28, solid borders, solid surfaces, Slipstream's colours (decision 18), the bad
colour) and the generated stylesheet (no blur, no box shadow, no bold, accent text only for links, the bad-colour
class for menu rows).

Style rules over the kit's sheet and every document's styles:
  SELECTED no rule draws accent text on the $selected tint (under 4.5:1 with the purple accent; on =
           tint and semibold in the text colour, rule 5.5).
  BEST     a "best" band (the frame rate from 60, a setting's cheapest cost) is $best, the previous blue,
           never the purple $accent (the maintainer's round-3 call).
  LITERAL  no new-interface stylesheet (the kit's, a document's <style> or an inline style, camera mode's, Video Studio's) writes a raw
           colour (#hex, rgb(), hsl(), a colour name): colours are tokens ($text, $surface, ... in ssnewuikitstyle.cpp's
           token table, one set per theme), or the light theme (board 13, rule 10.4) shows the dark theme's colour. The few
           legitimate literals are in LITERAL_ALLOWED with the reason.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-kit-values"
STAGE = "source"
DESCRIPTION = ("kit values follow the boards: weights, radii (concentric), heights, solid borders and surfaces, "
               "Slipstream's colours, the bad colour (compiled tests); no raw colour literals, no accent text on the "
               "selected tint")
GUARDS = ("Kit drift from the boards (bold text, 10 dp panels, 32 dp bar, see-through rims, blur, accent names); a "
          "raw colour the light theme cannot restyle.")

VALUES = "indra/newview/ssnewuikitvalues.h"
KIT = "indra/newview/ssnewuikitstyle.cpp"
TEST = "scripts/check/test_newui_kit_values.cpp"
DOCUMENTS = ("indra/newview/ssnewuidocs.h", "indra/newview/ssnewuistatusdocs.h", "indra/newview/ssnewuiwindowdocs.h",
             "indra/newview/sscameraview.cpp", "indra/newview/slvideostudiodoc.h", "indra/newview/ssnewuiprofiledocs.h")


# Every file that carries new-interface CSS (the kit's sheet and the documents, in C++ strings): no raw colours in them.
LITERAL_FILES = ("indra/newview/ssnewuikitstyle.cpp",) + DOCUMENTS + (
    "indra/newview/ssnewuipersondocs.h", "indra/newview/ssnewuistreamdocs.h", "indra/newview/ssnewuichatfeeddocs.h",
    "indra/newview/ssnewuiminimapdocs.h",
    "indra/newview/ssnewuiinventory.cpp", "indra/newview/ssnewuipeople.cpp",
    "indra/newview/ssnewuiwindow.cpp", "indra/newview/ssnewui.cpp", "indra/newview/ssnewuinotices.cpp", "indra/newview/ssnewuitools.cpp",
    "indra/newview/ssnewuistatus.cpp", "indra/newview/ssnewuiperson.cpp", "indra/newview/ssnewuiplace.cpp", "indra/newview/ssnewuimenus.cpp",
    "indra/newview/sscamerarail.cpp", "indra/newview/sscamerapanelctl.cpp", "indra/newview/sscameralightctl.cpp", "indra/newview/slvideostudioview.cpp")
# (file, the literal) -> why it is not a theme token
LITERAL_ALLOWED = {
    ("indra/newview/sscameraview.cpp", "#ffffff00"): "the tilt ring's gradient: a line drawn on the world in white in both themes, set from C++ at run time (like the viewfinder's $finder* tokens)",
    ("indra/newview/sscameraview.cpp", "#ffffffa6"): "the tilt ring's gradient (see above)",
}
_COLOUR_PROPS = r"(?:color|background-color|border(?:-[a-z]+)*|outline(?:-color)?|image-color|decorator|font-effect|box-shadow|drop-shadow)"
_COLOUR_NAMES = r"(?:white|black|red|green|blue|orange|yellow|pink|purple|gr[ae]y|silver|gold|cyan|magenta|navy|teal|maroon)"


def literals_in(text):
    """The raw colours a source writes in its CSS: (token, line number). Comments are skipped; "&#8593;" and issue numbers are not colours."""
    found = []
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    for number, line in enumerate(text.split("\n"), 1):
        code = line
        if not re.search(r"://", code):
            code = re.sub(r"//.*$", "", code)
        for m in re.finditer(r"(?<![&\w])(#[0-9a-fA-F]{8}|#[0-9a-fA-F]{6})\b", code):
            found.append((m.group(1).lower(), number))
        for m in re.finditer(r"[:,(]\s*(#[0-9a-fA-F]{3,4})\b(?![0-9a-fA-F])", code):
            if not m.group(1)[1:].isdigit():  # "(#703)" is a ticket number, not a colour
                found.append((m.group(1).lower(), number))
        for m in re.finditer(r"\b(?:rgba?|hsla?)\s*\(", code):
            found.append((m.group(0), number))
        for m in re.finditer(r"\b%s\s*:[^;}\"]*?\b(%s)\b" % (_COLOUR_PROPS, _COLOUR_NAMES), code):
            found.append((m.group(1), number))
    return found


def literal_rules(ctx):
    bad = []
    for rel in LITERAL_FILES:
        text = _read(ctx, rel)
        if rel.endswith("ssnewuikitstyle.cpp"):
            # the token table is where the colours live: only the stylesheet's raw strings are checked
            blocks = re.findall(r'R"rcss\((.*?)\)rcss"', text, flags=re.S)
            text = "\n".join(blocks)
        for token, number in literals_in(text):
            if (rel, token) in LITERAL_ALLOWED:
                continue
            bad.append("LITERAL: %s:%d writes the raw colour %s: use a token ($text, $muted, $accent, $friend, $bad, ...) so the light theme has its own"
                       % (rel, number, token))
    return bad


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _styles(text):
    """The CSS of every RML document in a source: its <style> blocks."""
    return "".join(re.findall(r"<style>(.*?)</style>", text, flags=re.S))


def colour_rules(ctx):
    """SELECTED and BEST over the kit's sheet and every document's styles."""
    bad = []
    for rel in ("indra/newview/ssnewuikitstyle.cpp",) + LITERAL_FILES[1:] + ("indra/newview/ssnewuisettingsview.h", "indra/newview/ssnewuistatusdocs.h"):
        text = _read(ctx, rel)
        css = "\n".join(re.findall(r'R"rcss\((.*?)\)rcss"', text, flags=re.S)) if rel.endswith("ssnewuikitstyle.cpp") else _styles(text)
        css = re.sub(r"/\*.*?\*/", "", css, flags=re.S)
        for sel, body in re.findall(r"([^{}]+)\{([^}]*)\}", css):
            sel = " ".join(sel.split())
            if re.search(r"background-color:\s*\$selected\b", body) and re.search(r"(?<![-\w])color:\s*\$accent", body):
                bad.append("SELECTED: %s '%s' draws accent text on the $selected tint (use $text, semibold)" % (rel, sel))
            if re.search(r"(^|[ ,.])(best|cost-blue)\b", sel) and not re.search(r"color:\s*\$best;", body):
                bad.append("BEST: %s '%s' must be $best (the frame rate's blue), not the accent" % (rel, sel))
    return bad


def run(ctx, result):
    for rel in (VALUES, KIT, TEST):
        if not os.path.exists(ctx.path(rel)):
            result.fail("%s is missing" % rel)
            return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: the kit value tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_kit_values")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), ctx.path(KIT), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = literal_rules(ctx) + colour_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("value tests pass; " if tested else "") + "no raw colour in a new-interface stylesheet, no accent text on the selected tint, the best band stays blue"
