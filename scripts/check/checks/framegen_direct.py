"""Frame generation has one route, DLSS Frame Generation through the DLSS add-on (#1517). What this check keeps:

  NO-STREAMLINE  nothing of the older route stays in frame generation's files -- its own (OWNED_*), the renderer
           files it is wired into (RENDERER_FILES) and the viewer files it touches (VIEWER_FILES); code anywhere
           else may use these words, and a self-test on a made-up tree (SCOPE) proves both on every run. There is
           no contrib/slshim, and none of those files (this one excepted) names streamline (not "streamlined",
           not the colour SlipstreamLine), slshim, slipstream_sl, slip_fg_set_, setProcs, noteTextInput,
           PauseTyping, UiBlend, TagUi or RenderVKFrameGenDirect (any case). LEFTOVERS: the code of the own and
           renderer files uses none of that route's generic names (sessionActive, decideFrame, tagFrame, ...);
           llvkframegen.h declares no direct(), startup(), Paths, requestedMultiplier() or Fns;
           llvkframegenpolicy.h has no typing rule nor llfg::reflexCapsFrames; vk_swapchain.h no Procs.
  PREFS    the RenderVKFrameGen combo's items are 0, 2, 3, 4, and no frame generation text of the floater names
           another viewer (known here by hash only).
  HDR-UI   indra/newview/tests/hdr_ui_layer_contract.py passes (run with the host compiler): frame generation
           shares the display encode's shader with the normal HDR path, whose interface layer contract must
           keep holding.
"""
import os
import re

NAME = "framegen-direct"
STAGE = "source"
DESCRIPTION = "frame generation: the older route stays gone, Preferences choices, the HDR interface layer contract"
GUARDS = ("Anything of the older frame generation route left in the tree, a Preferences choice beyond "
          "Off / 2x / 3x / 4x or naming another viewer, or the display encode's HDR interface layer contract "
          "breaking under the shared shader.")

DEV = "indra/newview/vkgfx/vk_device.cpp"
CTX = "indra/newview/vkgfx/llvulkancontext.cpp"
SWAP_H = "indra/newview/vkgfx/vk_swapchain.h"
SWAP = "indra/newview/vkgfx/vk_swapchain.cpp"
NR_H = "indra/newview/vkgfx/llvkneuralrecon.h"
NR = "indra/newview/vkgfx/llvkneuralrecon.cpp"
FG_H = "indra/newview/vkgfx/llvkframegen.h"
FG = "indra/newview/vkgfx/llvkframegen.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"
PT_H = "indra/newview/vkgfx/llvkframegenpresent.h"
PT = "indra/newview/vkgfx/llvkframegenpresent.cpp"


def _code(text, blank_strings=False):
    """C++ source without comments (newlines kept); string / char literal contents optionally
    blanked. One pass, so a '/*' inside a string or a quote inside a comment can't mislead it."""
    out = []
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            body = text[i + 1:j]
            out.append(c + ("" if blank_strings else body) + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def _mask(text, blank_strings=False):
    """_code with every removed character replaced by a space (newlines kept): the same length as
    text, so a position in it is the same position in the original."""
    out = list(text)
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] in "/*":
            j = (text.find("\n", i) if text[i + 1] == "/" else text.find("*/", i + 2))
            j = n if j < 0 else (j if text[i + 1] == "/" else j + 2)
            for k in range(i, j):
                if out[k] != "\n":
                    out[k] = " "
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            if blank_strings:
                for k in range(i + 1, min(j, n)):
                    out[k] = " "
            i = j + 1
        else:
            i += 1
    return "".join(out)


def _function(text, signature):
    """The body of the function whose definition starts with signature (brace matched)."""
    at = text.find(signature)
    if at < 0:
        return None
    start = text.index("{", at)
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    return None


def _raw(ctx, rel):
    try:
        return open(ctx.path(rel), encoding="utf-8", errors="replace").read()
    except OSError:
        return None


# (Task 11b) Frame generation's platforms: Windows and Linux. Its device requests, its objects and Reflex sit
# inside this gate; anything else (macOS) reports Block::Platform.
PLATFORM_IF = r"^[ \t]*#[ \t]*if[ \t]+LL_WINDOWS[ \t]*\|\|[ \t]*LL_LINUX[ \t]*$"
PLATFORM_GATE = "`#if LL_WINDOWS || LL_LINUX`"


def _windows_spans(text, opener=PLATFORM_IF):
    """(start, end) of every frame generation platform branch (`#if LL_WINDOWS || LL_LINUX`, or the
    opener given): up to its #else / #elif / #endif."""
    spans = []
    for m in re.finditer(opener, text, flags=re.M):
        depth = 0
        for d in re.finditer(r"^[ \t]*#[ \t]*(if|ifdef|ifndef|else|elif|endif)\b", text[m.end():], flags=re.M):
            kw = d.group(1)
            if kw.startswith("if"):
                depth += 1
            elif kw == "endif" and depth:
                depth -= 1
            elif depth == 0:
                spans.append((m.end(), m.end() + d.start()))
                break
    return spans


def _bodies(text, name):
    """(start, end) of every brace-matched body of a definition of `name(` (qualified names allowed)."""
    out = []
    # (the parameter list may hold one level of parentheses -- never a call's own `())` before a block)
    for m in re.finditer(r"(?<![\w.>])" + re.escape(name) + r"\s*\([^;{()]*(?:\([^;{()]*\)[^;{()]*)*\)\s*(?:const\s*)?\{",
                         text):
        start = m.end() - 1
        depth = 0
        for i in range(start, len(text)):
            if text[i] == "{":
                depth += 1
            elif text[i] == "}":
                depth -= 1
                if depth == 0:
                    out.append((start, i + 1))
                    break
    return out


APP = "indra/newview/llappviewer.cpp"


PREFS_XUI = "indra/newview/skins/default/xui/en/floater_preferences_graphics_advanced.xml"


def _block_after(text, pos):
    """(start, end) of the brace-matched block whose '{' is the first one at or after pos."""
    start = text.find("{", pos)
    if start < 0:
        return None
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return (start, i + 1)
    return None


HDR_UI_CONTRACT = "indra/newview/tests/hdr_ui_layer_contract.py"


def _rule_hdr_ui(ctx, bad):
    # Frame generation shares the display encode's shader with the normal HDR path: the HDR interface
    # layer's own contract must keep holding.
    import subprocess
    import sys
    script = ctx.path(HDR_UI_CONTRACT)
    if not os.path.exists(script):
        bad.append("HDR-UI: %s is missing" % HDR_UI_CONTRACT)
        return
    cxx = os.environ.get("CXX") or "c++"
    try:
        r = subprocess.run([sys.executable, "-I", script, "--compiler", cxx], cwd=ctx.path("."),
                           capture_output=True, text=True, timeout=300)
    except (OSError, subprocess.TimeoutExpired) as e:
        bad.append("HDR-UI: %s could not run: %s" % (HDR_UI_CONTRACT, e))
        return
    if r.returncode != 0:
        tail = " | ".join((r.stdout + r.stderr).strip().splitlines()[-4:])
        bad.append("HDR-UI: %s failed: %s" % (HDR_UI_CONTRACT, tail[:600]))


SELF = "scripts/check/checks/framegen_direct.py"
NO_SL_WORDS = re.compile(r"(?<!slip)streamline(?!d(?![a-z]))|slshim|slipstream_sl\b|slip_fg_set_|setProcs|noteTextInput"
                         r"|PauseTyping|UiBlend|TagUi|RenderVKFrameGenDirect", re.I)
# Code (comments stripped) under indra/newview: what only that route used.
LEFTOVER_NAMES = ("sessionActive", "decideFrame", "tagFrame", "skipFrame", "afterPresent", "typingHold",
                  "untaggedPresent", "Block::Typing", "QueueSlot", "FgRequest", "FgQueues", "FgProvider",
                  "setFrameGenProvider", "frameGenQueues", "libraryOverride", "nativeFeature",
                  "vkqDeviceWaitIdleVia", "vkSetDeviceWaitIdleProxy", "mProxied", "waitDeviceIdle", "SurfaceProcs",
                  "SwapchainProcs", "mSurfaceDestroy", "pauseForSwapchainChange", "resumeAfterSwapchainChange",
                  "productionBinaries", "mProcs")
POLICY_H = "indra/newview/vkgfx/llvkframegenpolicy.h"


# The files the word bans look at (final fix C4) -- frame generation's own, and the files it is wired into.
# Code anywhere else (an upstream merge, another feature) may use the same words: "sessionActive" or
# "mProcs" in an unrelated file is not frame generation's leftover.
#   OWNED     written for frame generation: every ban applies.
#   RENDERER  this viewer's own renderer files the feature is wired into: every ban applies.
#   VIEWER    viewer files shared with upstream code: the older route's own words (NO-STREAMLINE) and
#             LLVKFrameGen's .direct(); not the generic names (LEFTOVERS), which are theirs to use.
OWNED_DIRS = ("contrib/ngxshim",)
OWNED_GLOBS = ("indra/newview/vkgfx/llvkframegen*", "indra/newview/vkgfx/llvkneuralrecon.*",
               "indra/newview/vkgfx/llvkaddonlock.h", "indra/newview/vkgfx/vk_frame_pacer.*",
               "indra/newview/vkgfx/vk_present_handoff.*", "indra/vkclean/shaders/clean_display_labels.glsl",
               "scripts/check/checks/framegen_*.py", "scripts/check/test_framegen_*", "scripts/check/test_frame_pacer.cpp",
               "scripts/check/test_present_handoff.cpp", "doc/frame-generation.md")
RENDERER_FILES = ("indra/newview/vkgfx/vk_device.h", "indra/newview/vkgfx/vk_device.cpp",
                  "indra/newview/vkgfx/vk_swapchain.h", "indra/newview/vkgfx/vk_swapchain.cpp",
                  "indra/newview/vkgfx/llvulkancontext.h", "indra/newview/vkgfx/llvulkancontext.cpp",
                  "indra/newview/vkgfx/vk_display_encode.h", "indra/newview/vkgfx/vk_display_encode.cpp",
                  "indra/newview/vkgfx/vk_display_frame.h", "indra/newview/vkgfx/vk_display_frame.cpp",
                  "indra/newview/vkgfx/llcleandlssrrvk.h", "indra/newview/vkgfx/llcleandlssrrvk.cpp",
                  "indra/newview/vkgfx/vk_hang_watchdog.h", "indra/newview/vkgfx/vk_display_mode_transaction.h",
                  "indra/vkclean/shaders/clean_display_output.frag")
VIEWER_FILES = ("indra/newview/llappviewer.cpp", "indra/newview/llappviewer.h", "indra/newview/llappviewerwin32.cpp",
                "indra/newview/llappviewerlinux.cpp", "indra/newview/llfloaterpreferencesgraphicsadvanced.cpp",
                "indra/newview/llfloaterpreferencesgraphicsadvanced.h", "indra/newview/llstatusbar.cpp",
                "indra/newview/slfloaterquickprefs.cpp", "indra/newview/app_settings/settings.xml",
                "indra/newview/skins/default/xui/en/floater_preferences_graphics_advanced.xml",
                "indra/newview/skins/default/xui/en/panel_status_bar.xml")


def _feature_files(ctx):
    """(own, viewer): the existing files of OWNED + RENDERER, and of VIEWER, relative to the checkout."""
    import glob
    own = set()
    for d in OWNED_DIRS:
        for root, _dirs, files in os.walk(ctx.path(d)):
            for f in files:
                own.add(os.path.relpath(os.path.join(root, f), ctx.path(".")).replace(os.sep, "/"))
    for g in OWNED_GLOBS:
        for p in glob.glob(ctx.path(g)):
            if os.path.isfile(p):
                own.add(os.path.relpath(p, ctx.path(".")).replace(os.sep, "/"))
    own.update(rel for rel in RENDERER_FILES if os.path.isfile(ctx.path(rel)))
    viewer = set(rel for rel in VIEWER_FILES if os.path.isfile(ctx.path(rel)))
    return sorted(own), sorted(viewer)


def _rule_words(ctx, bad):
    """NO-STREAMLINE and LEFTOVERS' word bans, on frame generation's files only (no git needed)."""
    if os.path.isdir(ctx.path("contrib/slshim")):
        bad.append("NO-STREAMLINE: contrib/slshim is back (README or code of the older route)")
    own, viewer = _feature_files(ctx)
    for rel in own + viewer:
        if rel == SELF:
            continue
        text = _raw(ctx, rel) or ""
        lines = [(i, l.strip()) for i, l in enumerate(text.splitlines(), 1) if NO_SL_WORDS.search(l)]
        if lines:
            shown = "; ".join("%d: %s" % (i, l[:90]) for i, l in lines[:2])
            bad.append("NO-STREAMLINE: %s (%d line(s)) %s" % (rel, len(lines), shown))
    # LEFTOVERS: the names only the older route used are gone from the code.
    names = re.compile(r"(?<![\w])(%s)\b" % "|".join(re.escape(n) for n in LEFTOVER_NAMES))
    for rel in own + viewer:
        if not rel.endswith((".cpp", ".h")) or not rel.startswith("indra/"):
            continue
        t = _code(_raw(ctx, rel) or "", blank_strings=True)
        found = sorted(set(m.group(1) for m in names.finditer(t))) if rel in own else []
        if "LLVKFrameGen" in t and re.search(r"\.\s*direct\s*\(\s*\)", t):
            found.append("direct()")
        if found:
            bad.append("LEFTOVERS: %s still uses %s" % (rel, ", ".join(found)))


def _rule_no_streamline(ctx, bad):
    """NO-STREAMLINE: frame generation has one route, the DLSS add-on's; nothing of the older one stays."""
    _rule_words(ctx, bad)
    fgh = _code(_raw(ctx, FG_H) or "", blank_strings=True)
    for pat, what in ((r"\bbool\s+direct\s*\(", "direct()"), (r"\bstartup\s*\(", "startup()"), (r"\bPaths\b", "Paths"),
                      (r"\brequestedMultiplier\s*\(", "requestedMultiplier()"), (r"\bstruct\s+Fns\b", "Fns")):
        if re.search(pat, fgh):
            bad.append("LEFTOVERS: %s still declares %s" % (FG_H, what))
    pol = _code(_raw(ctx, POLICY_H) or "", blank_strings=True)
    for pat, what in ((r"\btyping\b", "Context::typing"), (r"\bTyping\b", "Block::Typing"),
                      (r"\breflexCapsFrames\b", "llfg::reflexCapsFrames"), (r"\bkTypingHoldSec\b", "kTypingHoldSec")):
        if re.search(pat, pol):
            bad.append("LEFTOVERS: %s still has %s" % (POLICY_H, what))
    swh = _code(_raw(ctx, SWAP_H) or "", blank_strings=True)
    if re.search(r"\bstruct\s+Procs\b", swh):
        bad.append("LEFTOVERS: %s still declares VkSwapchain::Procs" % SWAP_H)


class _Tree:
    """A checkout-like tree for the scope self-test (only path() is used by the rule)."""

    def __init__(self, root):
        self.root = root

    def path(self, *parts):
        return os.path.join(self.root, *parts)


def _scope_selftest(bad):
    """The word bans look only at frame generation's files (final fix C4): unrelated code may use the
    same words, a feature file may not. Run on a small made-up tree on every run."""
    import tempfile
    files = {
        # unrelated code (an upstream merge, another feature): every banned word, never a finding
        "indra/newview/llunrelated.cpp": "bool sessionActive = false;\nvoid skipFrame();\nint mProcs; // streamline tagui\n"
                                         "void f() { afterPresent(); setProcs(); }\n",
        "indra/llcommon/llother.h": "struct QueueSlot { int UiBlend; };\n",
        "scripts/check/checks/other_check.py": "WORDS = 'streamline slshim'\n",
        # frame generation's own files and the renderer files it is wired into: clean
        "indra/newview/vkgfx/llvkframegen.cpp": "void LLVKFrameGen::initDirect() {}\n",
        "indra/newview/vkgfx/vk_swapchain.cpp": "void VkSwapchain::setFrameGen() {}\n",
        "indra/newview/llappviewer.cpp": "bool sessionActive = true;   // (viewer code: its own names are its own)\n",
        "contrib/ngxshim/src/slipstream_ngx.cpp": "int slip_nr_fg_caps();\n",
    }
    mutants = (
        ("indra/newview/vkgfx/llvkframegen.cpp", "#include \"sl_streamline.h\"\n", "NO-STREAMLINE"),
        ("indra/newview/vkgfx/llvkframegenpresent.cpp", "void f() { fg.tagFrame(); }\n", "LEFTOVERS"),
        ("indra/newview/vkgfx/vk_swapchain.cpp", "struct X { SwapchainProcs mProcs; };\n", "LEFTOVERS"),
        ("indra/newview/vkgfx/vk_device.cpp", "void VkDeviceContext::setFrameGenProvider() {}\n", "LEFTOVERS"),
        ("indra/newview/llappviewer.cpp", "void f() { LLVKFrameGen::instance().noteTextInput(); }\n", "NO-STREAMLINE"),
        ("indra/newview/app_settings/settings.xml", "<key>RenderVKFrameGenDirect</key>\n", "NO-STREAMLINE"),
        ("contrib/ngxshim/src/slipstream_ngx.cpp", "int slip_fg_set_procs();\n", "NO-STREAMLINE"),
        ("scripts/check/test_framegen_policy.cpp", "// the Streamline route\n", "NO-STREAMLINE"),
        ("contrib/slshim/README.md", "the older route\n", "NO-STREAMLINE"),
    )

    def write(root, rel, text):
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as f:
            f.write(text)

    def findings(extra=None):
        with tempfile.TemporaryDirectory() as root:
            for rel, text in files.items():
                write(root, rel, text)
            if extra:
                write(root, extra[0], extra[1])
            out = []
            _rule_words(_Tree(root), out)
            return out

    clean = findings()
    if clean:
        bad.append("SCOPE self-test: the word bans flag code outside frame generation's files, or a clean tree: %s"
                   % "; ".join(clean)[:400])
    for rel, text, rule in mutants:
        got = findings((rel, text))
        if not any(g.startswith(rule) and rel.split("/")[-1].split(".")[0] in g for g in got):
            bad.append("SCOPE self-test: %s re-added to %s is not caught as %s (got: %s)"
                       % (text.strip()[:50], rel, rule, "; ".join(got)[:200] or "nothing"))


# Other viewers are named nowhere in the tree, this check included: it knows them by the first 16 hex
# digits of the SHA-256 of the lowercase name without spaces (the list framegen_session.py held).
OTHER_VIEWER_HASHES = frozenset((
    "6f5e90519c659be7", "924b68a85ca13710", "61933d3774170c68", "99ae31cfdd9f4f2a", "f821a90af1c57d27",
    "6155678307f8f50b", "249f412ae8f74f9b", "aeebad4a796fcc2e", "a15dc950febf703f", "91c81156245a63fe"))


def _names_other_viewer(text):
    """True when a word, or two adjacent words run together, of text is another viewer's name."""
    import hashlib
    words = re.findall(r"[a-z]+", text.lower())
    for w in words + [a + b for a, b in zip(words, words[1:])]:
        if hashlib.sha256(w.encode()).hexdigest()[:16] in OTHER_VIEWER_HASHES:
            return True
    return False


def _rule_prefs(ctx, bad):
    """PREFS: the Frame generation choice in the advanced graphics floater offers Off, 2x, 3x and 4x
    (items 0, 2, 3, 4), and no frame generation text (the combo, FrameGen* controls, framegen_* and
    vsync_framegen strings) names another viewer."""
    xui = _raw(ctx, PREFS_XUI)
    if xui is None:
        bad.append("PREFS: %s is missing" % PREFS_XUI)
        return
    combo = re.search(r'<combo_box\b[^>]*control_name="RenderVKFrameGen"[^>]*>(.*?)</combo_box>', xui, flags=re.S)
    if not combo:
        bad.append("PREFS: no combo_box with control_name=\"RenderVKFrameGen\" in the advanced graphics floater")
    else:
        values = re.findall(r'<combo_box\.item\b[^>]*\bvalue="(\d+)"', combo.group(1))
        if values != ["0", "2", "3", "4"]:
            bad.append("PREFS: the frame generation items must be 0, 2, 3, 4 (found %s)" % ", ".join(values))
    texts = [(combo.group(0), "the FrameGen combo")] if combo else []
    for m in re.finditer(r'<(\w[\w.]*)\b[^>]*\bname="(FrameGen\w*|framegen_\w+|vsync_framegen)"[^>]*>([^<]*)', xui):
        texts.append((m.group(0), m.group(2)))
    for text, where in texts:
        if _names_other_viewer(text):
            bad.append("PREFS: %s names another viewer" % where)

FX = "indra/newview/slfxstack.cpp"


def run(ctx, result):
    bad = []
    _rule_no_streamline(ctx, bad)
    _scope_selftest(bad)
    _rule_prefs(ctx, bad)
    _rule_hdr_ui(ctx, bad)
    for b in bad:
        result.fail(b)
    result.summary = "%d problem(s)" % len(bad) if bad else "older route absent, Preferences choices, HDR interface contract"
