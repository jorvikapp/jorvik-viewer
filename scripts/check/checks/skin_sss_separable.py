"""Regression guard for the skin subsurface scattering (RenderVKSkinSSS, clean_deferred_light.comp pass 17).

History (owner reports, RenderVKSkinSSSScale 4):
  1. The first pass-17 kernel gathered the d'Eon / Luebke six-Gaussian skin profile with stratified
     importance taps and a fixed per-pixel rotation: a static red grain across sharp shadow edges. Replaced by
     SEPARABLE screen-space scattering (Jimenez et al. 2009 / 2015, our own implementation): deterministic.
  2. That separable version (a319a122e4) spread far less than the scale asked and broke at corners:
     * it capped the 8 mm reach at 48 px by shrinking the WHOLE kernel (every lobe narrower at close range);
     * one 1D kernel a(x) for the sum of six Gaussians makes a(x) a(y) plus-shaped (cross terms between a
       narrow and a wide lobe): a diagonal shadow edge got up to ~30 % less red tail, a lit corner 0.2 - 0.6 x
       the radial profile's;
     * its follow-surface weights (distance from the centre's tangent plane) also cut the spread on curved skin.
     Now: per-lane separable (red split into lanes 1-4 / 5 / 6, green 1-2 / 3-6), the true reach at any
     distance (an adaptive apron, coarser entries only past SSS_ENT_MAX, no whole-kernel shrink), bins read as
     exact integrals from fixed-point prefix sums (no staircase at any width), and depth BARRIERS (eye-distance
     jumps) instead of the tangent-plane weights.

This check recomputes the profile tables from the shader's own arrays: every lobe with weight in a channel sits in exactly
one lane of that channel, red's lobes 5 and 6 each alone, the lane weights are their lobes' sums, SSS_W sums to 1 per
channel, and the lane CDF tables (SSS_CDF1 / SSS_CDF2) are rebuilt with erf from SSS_VAR / SSS_W / SSS_LANE_LOBES.
"""
import math
import re

NAME = "skin-sss-separable"
STAGE = "source"
DESCRIPTION = ("RenderVKSkinSSS pass 17's lane tables match the profile: lane weights conserve energy, each lobe in "
               "exactly one lane, the CDF tables rebuilt with erf")
GUARDS = ("A single 1D kernel for the whole six-Gaussian profile (thin red at diagonal edges and corners) or lane "
          "tables drifting from the measured d'Eon / Luebke profile.")

SHADER = "indra/vkclean/shaders/clean_deferred_light.comp"


def _read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def _strip_comments(src):
    return re.sub(r"//[^\n]*", "", src)


def _floats(text):
    return [float(v) for v in re.findall(r"-?\d+\.\d+(?:e-?\d+)?", text)]


def _array(code, name):
    m = re.search(r"const\s+\w+\s+" + name + r"\[\d+\]\s*=\s*\w+\[\d+\]\((.*?)\);", code, re.S)
    return m.group(1) if m else None


def _vec3(code, name):
    m = re.search(r"const\s+vec3\s+" + name + r"\s*=\s*vec3\(([^)]*)\);", code)
    return _floats(m.group(1)) if m else None


# Lane order (SSS_LANE_LOBES): SSS_CDF1 / SSS_LANE_W1 = (A.r, A.g, A.b), SSS_CDF2 / SSS_LANE_W2 = (B.r, C.r, B.g).
LANE_CHANNEL = (0, 1, 2, 0, 0, 1)


def _check_lanes(code, problems):
    var_s, w_s, lobes_s = _array(code, "SSS_VAR"), _array(code, "SSS_W"), _array(code, "SSS_LANE_LOBES")
    c1_s, c2_s = _array(code, "SSS_CDF1"), _array(code, "SSS_CDF2")
    lw1, lw2 = _vec3(code, "SSS_LANE_W1"), _vec3(code, "SSS_LANE_W2")
    n_m = re.search(r"#define SSS_CDF_N (\d+)", code)
    radius = re.search(r"#define SSS_RADIUS_MM ([\d.]+)", code)
    if None in (var_s, w_s, lobes_s, c1_s, c2_s, lw1, lw2) or not n_m or not radius:
        problems.append("pass 17 lost its profile / lane tables (SSS_VAR, SSS_W, SSS_LANE_LOBES, SSS_LANE_W1 / W2, "
                        "SSS_CDF1 / SSS_CDF2, SSS_CDF_N, SSS_RADIUS_MM)")
        return
    var, wflat = _floats(var_s), _floats(w_s)
    lobes = [int(v, 16) for v in re.findall(r"0x([0-9A-Fa-f]+)u", lobes_s)]
    n, r = int(n_m.group(1)), float(radius.group(1))
    c1, c2 = _floats(c1_s), _floats(c2_s)
    if len(var) != 6 or len(wflat) != 18 or len(lobes) != 6 or len(lw1) != 3 or len(lw2) != 3 \
            or len(c1) != 3 * (n + 1) or len(c2) != 3 * (n + 1):
        problems.append("pass 17 profile / lane tables have the wrong sizes (6 Gaussians, 6 lanes, %d + 1 CDF nodes)" % n)
        return
    w = [wflat[3 * k:3 * k + 3] for k in range(6)]
    for ch in range(3):
        if abs(sum(w[k][ch] for k in range(6)) - 1.0) > 2e-3:
            problems.append("SSS_W channel %d no longer sums to 1 (the profile must conserve energy)" % ch)
    # Every lobe with weight in a channel sits in exactly one of that channel's lanes.
    for ch in range(3):
        for k in range(6):
            if w[k][ch] <= 0.0:
                continue
            owners = [l for l in range(6) if LANE_CHANNEL[l] == ch and lobes[l] >> k & 1]
            if len(owners) != 1:
                problems.append("SSS_LANE_LOBES: Gaussian %d (channel %d) is in %d lanes, must be in exactly one"
                                % (k + 1, ch, len(owners)))
    # The corner / diagonal fix: red's two widest lobes each convolved on their own.
    red = [lobes[l] for l in range(6) if LANE_CHANNEL[l] == 0]
    if 0x10 not in red or 0x20 not in red:
        problems.append("SSS_LANE_LOBES: red lobes 5 and 6 are no longer lanes of their own -- a single 1D kernel "
                        "over narrow + wide lobes is plus-shaped (thin red at diagonal edges and corners)")
    lane_w = [sum(w[k][LANE_CHANNEL[l]] for k in range(6) if lobes[l] >> k & 1) for l in range(6)]
    for l, got in enumerate(lw1 + lw2):
        if abs(got - lane_w[l]) > 1e-3:
            problems.append("SSS_LANE_W%d[%d] = %g, its lobes' SSS_W sum is %.4f" % (1 + l // 3, l % 3, got, lane_w[l]))
    # SSS_CDF1 / 2 [j] = each lane's normalised one-sided CDF at SSS_RADIUS_MM (j / n)^3; the last node 1/2.
    for t, (table, lanes) in enumerate(((c1, (0, 1, 2)), (c2, (3, 4, 5)))):
        for j in range(n + 1):
            x = r * (j / n) ** 3
            for i, l in enumerate(lanes):
                ch = LANE_CHANNEL[l]
                want = 0.5 if j == n else sum(w[k][ch] * 0.5 * math.erf(x / math.sqrt(2.0 * var[k]))
                                              for k in range(6) if lobes[l] >> k & 1) / lane_w[l]
                got = table[3 * j + i]
                if abs(got - want) > 2e-6:
                    problems.append("SSS_CDF%d[%d] lane %d = %g, the lane's CDF at %.4f mm is %.6f"
                                    % (t + 1, j, i, got, x, want))
                    return


def run(ctx, result):
    problems = []
    shader = _read(ctx, SHADER)
    start = shader.find("// ---- SKIN SUBSURFACE SCATTERING (17;")
    end = shader.find("#elif CLEAN_DEFER_PASS == 7", start)
    if start < 0 or end < 0:
        result.fail("%s: the pass-17 SKIN SUBSURFACE SCATTERING block is gone" % SHADER)
        result.summary = "pass 17 block missing"
        return
    code = _strip_comments(shader[start:end])

    # 8. The lanes and their tables are the measured profile's.
    _check_lanes(code, problems)

    for p in problems:
        result.fail(p)
    result.summary = "skin SSS profile tables: lane weights and CDF tables match the Gaussian profile"
