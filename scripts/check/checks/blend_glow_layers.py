"""Regression guard for the stacked glowing alpha-blend layers (Moochie's fairy-light curtains).

~12.9k glowing tint-alpha strand faces stacked 20-40 M blended fragments a frame: pass 2 cost 430-600 ms on a GTX 1080
Ti. The transparent-texel discard used to skip EVERY glowing face (#26: a 100 % transparent prim with glow is a halo),
so the empty card area of a glowing strand texture ran the full lit FS. Now (RenderVKBlendGlowTexelDiscard) a texel
whose colour alpha and glow coverage are both < 1/255 is discarded; #26's halo keeps running.

The check runs the blend FSs' OWN discard: for every blend variant, glslc -E with its flags, and from each function
the transparent-texel discard (a blend draw's alpha under 1/255), sliced with every const local it is computed
from (the surface's colour, texel and material are the fixture's inputs),
compiled into scripts/check/test_blend_glow_layers.cpp and run on the truth table (strand card texel discarded, lit
dot / #26 halo / emissive mask shaded, PBR by its final alpha, nothing glowing discarded with the A/B off). Plus the
negative guards: the removed object self-depth experiment and the WBOIT glow subset must not return.
"""
import re

from checks import _glsl_fixture as gf

NAME = "blend-glow-layers"
STAGE = "source"
DESCRIPTION = ("stacked glowing blend layers: the blend FSs' own discard drops invisible glowing texels, never #26 "
               "halos; the removed self-depth / WBOIT glow paths stay gone")
GUARDS = ("every texel of a glowing alpha texture running the full lit FS again (Moochie: 2 FPS), a #26 halo "
          "(transparent prim, opaque glowing texture) discarded, or the object self-depth / WBOIT glow subset back")

NEWVIEW = "indra/newview/"
SHADERS = "indra/vkclean/shaders/"
RENDERER = NEWVIEW + "vkgfx/llcleanrenderervk.cpp"
SETTINGS = NEWVIEW + "app_settings/settings.xml"
VARIANTS = ("kWorldFragBsBlendSpv", "kWorldFragBsBlendMbSpv", "kWorldFragBsFrontSpv", "kWorldFragBsPickSpv",
            "kWorldFragMbMomentsSpv")
# THE TRANSPARENT-TEXEL DISCARD: a discard of a blend draw (v_flags bit 1) on an alpha under 1/255 -- with or without
# its glow exemption (a discard that lost the exemption is still tested, and fails the halo cases)
BLEND_DRAW = re.compile(r"\bv_flags\s*&\s*2u\b")
UNDER_1_255 = re.compile(r"<\s*\(?\s*1\.0\s*/\s*255\.0\s*\)?")
_ID = re.compile(r"\b([A-Za-z_]\w*)\b")
# (const locals only: a mutable one -- base, texel -- may change after its declaration, so it is an input of the fixture)
_DECL = re.compile(r"^const\s+[A-Za-z_]\w*\s+([A-Za-z_]\w*)\s*=", re.S)


def _statements(body):
    """The function body's statements (split at ';' outside parentheses), each without the block braces / control
    heads before it."""
    out, depth, start = [], 0, body.find("{") + 1
    for k in range(start, len(body)):
        c = body[k]
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == ";" and depth == 0:
            out.append(body[start:k].strip())
            start = k + 1
    return out


def _tail(stmt):
    """The statement after its last block brace (a declaration or an `if (...) discard` without what opened it)."""
    depth = 0
    cut = 0
    for k, c in enumerate(stmt):
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c in "{}" and depth == 0:
            cut = k + 1
    return stmt[cut:].strip()


def _glow_discards(body):
    """[C++ function body] for each `if (cond) discard` of the function that is a transparent-texel discard."""
    stmts = [_tail(s) for s in _statements(body)]
    found = []
    for i, s in enumerate(stmts):
        m = re.fullmatch(r"if\s*\((.*)\)\s*discard", s, re.S)
        if not m:
            continue
        need, slice_, seen = set(_ID.findall(m.group(1))), [], set()
        for d in reversed(stmts[:i]):
            dm = _DECL.match(d)
            if dm and dm.group(1) in need and dm.group(1) not in seen:
                seen.add(dm.group(1))
                slice_.append(d)
                need |= set(_ID.findall(d[dm.end():]))
        text = "\n".join(reversed(slice_)) + "\n" + m.group(1)
        if BLEND_DRAW.search(text) and UNDER_1_255.search(text):
            found.append("".join("    %s;\n" % d for d in reversed(slice_)) + "    return (%s);\n" % m.group(1))
    return found


def _negatives(ctx, result):
    def read(rel):
        try:
            with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
                return f.read()
        except OSError:
            return ""

    # Beta 4 removed the unaccepted per-prim self-depth experiment (not the avatar depth or glow-subset ordering rules)
    for path in (RENDERER, NEWVIEW + "vkgfx/llcleanrenderervk.h", SHADERS + "clean_draw.frag",
                 SHADERS + "clean_draw.vert", SHADERS + "clean_draw_rigged.vert",
                 SHADERS + "clean_prepass_blend.frag", SHADERS + "clean_draw_view.glsl",
                 SHADERS + "clean_blend_depth_rule.glsl", SETTINGS):
        if re.search(r"RenderVKObjectAlphaDepth|mObjDepth|v_primkey|OBJD_(?:DEPTH|KEY)_PUSH|objectDepth", read(path)):
            result.fail("%s: removed object self-depth experiment returned" % path)
    # (#1678) WBOIT -- and with it the glow subset routed through it and its additive glow -- is gone
    for path in (RENDERER, SETTINGS, SHADERS + "clean_draw.frag", SHADERS + "clean_draw.vert"):
        if re.search(r"RenderVKAlphaOITGlow|OITSUB_|mOitSub|oit_sub", read(path)):
            result.fail("%s: the WBOIT glow subset / additive glow is back (#1678: WBOIT is gone)" % path)


def run(ctx, result):
    _negatives(ctx, result)
    cxx, glslc, glm = gf.tools(ctx)
    if not cxx or not glslc or not glm:
        result.warn("no C++ compiler / glslc / glm package headers: the glow texel discard not run")
        result.summary = "negative guards only"
        return
    rg = gf.regen(ctx)
    runs = 0
    for name in VARIANTS:
        text, err = gf.preprocess(glslc, rg, name)
        if text is None:
            result.fail(err)
            continue
        kills = []
        for fn, bodies in gf.definitions(text).items():
            for body in bodies:
                kills += [(fn, k) for k in _glow_discards(body)]
        if not kills:
            result.fail("%s: no transparent-texel discard (a blend draw's alpha under 1/255): every empty texel runs "
                        "the lit FS (or the discard moved out of this check's reach)" % name)
            continue
        for fn, kill in kills:
            src = "static bool glowKill()\n{\n%s}\n" % gf.to_cpp(kill)
            rc, out = gf.build_run(cxx, glm, ctx.path("scripts/check/test_blend_glow_layers.cpp"), {"KILL_FILE": src},
                                   defines=("KILL_FN=glowKill",))
            if rc is None:
                result.fail("%s %s: the fixture does not compile against this discard (a new input needs a "
                            "stand-in?):\n%s\n%s" % (name, fn, src, out[:2000]))
            elif rc:
                result.fail("%s %s:\n%s" % (name, fn, out.strip()))
            runs += 1
    if result.passed:
        result.summary = "glow texel truth table on %d discards over %d blend variants; removed paths absent" % (
            runs, len(VARIANTS))
