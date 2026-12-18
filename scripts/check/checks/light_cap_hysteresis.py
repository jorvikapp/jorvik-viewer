"""Regression guard for the LIGHT CAP BLINK (2026-11-13 / 15): the 256-light cut of the local lights.

The owner's scenes had more lights than the 256-light list: llappviewer.cpp keeps the top RenderLocalLightCount
frustum-visible lights by camera importance, and re-ranked every frame with no hysteresis the lights at the cut swapped
in and out as the camera moved (blinking). Then: a light kept last frame scores kKeptLightBonus x; a light the cut
pushes out fades out (RenderVKLightCutFade) instead of switching off in one frame; and the sticky cut
(RenderVKLightCutSticky 1) keys membership by the light, holds an absent member's slot and lets an outsider displace a
member only by beating it kStickyMargin x for kStickyFrames frames in a row.

The check compiles the production cut into scripts/check/test_light_cap.cpp -- its records (Cand, LightCache), the
sticky state and constants, the hysteresis bonus, the per-light loop head, the light's power (the refresh's statement) and scoring, the ordering, the cut and its
fade, the listed marks, each cut from llappviewer.cpp at its own statement -- and replays: mode 0 under +-5 % noise
swaps nothing; with the fade, no drawn light's colour scale moves more than one frame's step (and without it one
does); the sticky cut on a still camera with the light set churning keeps its membership, a 2x newcomer enters after
exactly kStickyFrames frames displacing one member, and mode 0 under the same churn does swap.
Plus the lint for the last capped cluster readers (lights lit but unshadowed / missing in GI, fog and volumetrics past
CLUSTER_CAP): no main-view cluster-list walk (clusterLen / clusterShadowedLen) in the shaders without a WalkAll
fallback in reach, except the listed diagnostics / capture lists.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "light-cap-hysteresis"
STAGE = "source"
DESCRIPTION = "the production 256-light cut: no churn under noise (bonus / sticky), bounded fades, a newcomer after kStickyFrames"
GUARDS = ("Lights blinking on and off in a crowded scene: the light list's cut re-ranked every frame, a light switching "
          "in one frame at the cut, or the sticky cut churning on a still camera; lights past CLUSTER_CAP dropped by a "
          "capped cluster walk (lit unshadowed / missing in GI, fog, volumetrics).")

APP = "indra/newview/llappviewer.cpp"
SH = "indra/vkclean/shaders/"
# (file, a code snippet near the capped walk) -- readers that may walk the capped list alone
ALLOWED_CAPPED = (
    ("clean_surface_light.glsl", "const uint ns  = clusterShadowedLen(raw);"),      # debug view 26 (display)
    ("clean_surface_light.glsl", "const uint n   = clusterLen(raw);"),              # debug view 26 (display)
    ("clean_deferred_light.comp", "if (lid < clusterLen(raw) && cluster_index"),     # the lit guard's stale-entry scan
    ("clean_rt_hit_lights.glsl", "const uint c = CLUSTER_COUNT + list;"),           # a probe capture's own list
)


def _capped_walks(ctx):
    """Main-view cluster-list walks with no WalkAll fallback in reach (comments stripped)."""
    bad = []
    shdir = ctx.path(SH)
    for fn in sorted(os.listdir(shdir)):
        if not fn.endswith((".glsl", ".comp", ".frag", ".vert", ".rgen", ".rchit", ".rahit", ".rmiss")) \
                or fn == "clean_lights_common.glsl":   # (the definitions)
            continue
        with open(os.path.join(shdir, fn), encoding="utf-8", errors="replace") as fh:
            code = re.sub(r"//[^\n]*", "", fh.read())
        for mm in re.finditer(r"\bcluster(?:Shadowed)?Len\(", code):
            win = code[max(0, mm.start() - 900):mm.start() + 400]
            if "WalkAll(" in win or "mvClusterOverflow" in win or "ovf ?" in win:
                continue
            if any(fn == af and snip in win for af, snip in ALLOWED_CAPPED):
                continue
            bad.append("%s ~line %d (comments stripped): a cluster list walk with no WalkAll fallback -- the lights past "
                       "CLUSTER_CAP are dropped there (add the lossless walk, or list it in ALLOWED_CAPPED with the "
                       "reason)" % (fn, code.count("\n", 0, mm.start()) + 1))
    return bad


def _matching(text, j):
    """Index past the brace matching the "{" at j."""
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return k + 1
    return -1


def _stmt_end(text, i):
    """Index past the ';' that ends the statement starting at i (outside (), {} and [])."""
    depth = 0
    for k in range(i, len(text)):
        c = text[k]
        if c in "({[":
            depth += 1
        elif c in ")}]":
            depth -= 1
        elif c == ";" and depth == 0:
            return k + 1
    return -1


def _cuts(app):
    """{macro: production text} for every region the fixture includes; a missing anchor is returned by name."""
    base = app.find("// ---- Local lights (point + projector) ----")
    if base < 0:
        return None, "the local lights' gather"
    out = {}

    def find(anchor, start=base):
        i = app.find(anchor, start)
        return i

    def braced(macro, anchor):
        i = find(anchor)
        if i < 0:
            return anchor
        j = _matching(app, app.find("{", i))
        out[macro] = app[i:_stmt_end(app, j)] + "\n"
        return None

    def span(macro, a, b, inclusive=True):
        i = find(a)
        j = find(b, i) if i >= 0 else -1
        if i < 0 or j < 0:
            return a if i < 0 else b
        out[macro] = app[i:_stmt_end(app, j) if inclusive else j] + "\n"
        return None

    def stmt(macro, a, through=None):
        i = find(a)
        if i < 0:
            return a
        j = find(through, i) if through else i
        if j < 0:
            return through
        out[macro] = app[i:_stmt_end(app, j)] + "\n"
        return None

    for missing in (braced("R_CAND", "struct Cand {"),
                    braced("R_CACHE", "struct LightCache {"),
                    span("R_STICKY", "static LLCachedControl<U32> s_cut_sticky(", "if (!sticky && !s_sticky.empty()) { s_sticky.clear(); ++s_sticky_gen; }"),
                    span("R_DIAG", "struct LightCutDiag", "static LightCutDiag s_lcd;"),
                    span("R_BONUS", "static const F32 kKeptLightBonus", "cands.reserve(", inclusive=False),
                    span("R_LOOP_HEAD", "const bool was_kept = lc.kept;", "lc.returned = false;"),
                    stmt("R_POWER", "lc.power = lc.light ? sqrtf(lc.c2) * lc.s * lc.s : 0.f;"),
                    stmt("R_SCORE", "const F32 d2 = llmax((lc.pos - lorigin)", "cands.push_back("),
                    stmt("R_ORDER", "const auto more_important = ")):
        if missing:
            return None, missing
    # the cut and its fade: from the candidates' count through the fading lights' trim
    i = find("const size_t n_cands = cands.size();")
    j = find("if (fading > reserve)", i) if i >= 0 else -1
    if i < 0 or j < 0:
        return None, "const size_t n_cands = cands.size(); ... if (fading > reserve)"
    out["R_CUT"] = app[i:_matching(app, app.find("{", j))] + "\n"
    i = find("cands.resize(n_keep + fading);")
    if i < 0:
        return None, "cands.resize(n_keep + fading);"
    out["R_LIST"] = app[i:_stmt_end(app, _stmt_end(app, i))] + "\n"
    return out, None


def run(ctx, result):
    for b in _capped_walks(ctx):
        result.fail(b)
    with open(ctx.path(APP), encoding="utf-8", errors="replace") as f:
        app = f.read()
    cuts, missing = _cuts(app)
    if cuts is None:
        result.fail("%s: the light cut's %r not found (moved? update this check's cut)" % (APP, missing))
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("g++") or shutil.which("clang++")
    if not cxx:
        result.warn("no C++ compiler: the light cut not run")
        result.summary = "skipped (tools)"
        return
    with tempfile.TemporaryDirectory() as tmp:
        defs = []
        for macro, text in sorted(cuts.items()):
            path = os.path.join(tmp, macro + ".inc")
            with open(path, "w") as o:
                o.write(text)
            defs.append('-D%s="%s"' % (macro, path))
        exe = os.path.join(tmp, "t")
        c = subprocess.run([cxx, "-std=c++17", "-O2", "-w", *defs, ctx.path("scripts/check/test_light_cap.cpp"), "-o", exe],
                           capture_output=True, text=True)
        if c.returncode:
            result.fail("the fixture does not compile against the production cut (a new dependency needs a "
                        "stand-in?):\n" + c.stderr[:4000])
            return
        r = subprocess.run([exe], capture_output=True, text=True)
    if r.returncode:
        result.fail(r.stdout + r.stderr)
        return
    if result.passed:
        result.summary = "production cut: " + r.stdout.strip() + "; no capped cluster walk"
