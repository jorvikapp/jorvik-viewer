"""Regression guard for visBitterli visibility reuse (SH_STAGE_VIS seed decode & moving-caster isolation)."""
import random
import re

NAME = "vis-bitterli-mover"
STAGE = "source"
DESCRIPTION = "visBitterliVis active at K >= 2; moving casters do not trail or bias Pass 0 vs Adaptive Pass 1; static soft penumbras stay unbiased"
GUARDS = ("Dead-code floatBitsToUint(g_draw_push.rtr.w) disabling visBitterliVis in SH_STAGE_VIS (causing v^2 soft-penumbra "
          "darkening and Pass 0 vs Pass 1 checkerboard), persistent dark shadow trails behind walking avatars, and 16x16 "
          "blocky lit/dark tiles from reusing reservoirs across moving-caster boundaries.")

DL = "indra/vkclean/shaders/clean_deferred_light.comp"


def _simulate(mode, lights_p, vis_fn, mover_fn, n_texels=32, n_frames=40, trials=120, K=4, mcap=20.0, spatial_taps=5, spatial_rad=12):
    """Replay Pass 0 visBitterli SELECT + VIS + SHADE across a 1D strip of denoiser texels.

    mode == 'fixed':  fixed visBitterliVis, SHADE clears rs_res on casterMoved, SELECT gates on pdnMetaCarry > 0.
    mode == 'broken': old floatBitsToUint (re-randomized disc seed), SHADE tMcap=3 on casterMoved, no carry gate.
    """
    wsum_f = sum(lights_p)
    n_lights = len(lights_p)
    acc = [[0.0] * n_texels for _ in range(n_frames)]

    for tr in range(trials):
        rng = random.Random(2026 + tr)
        res_prev = [(-1, 0.0, 0, 0.0) for _ in range(n_texels)]
        carry_prev = [0 for _ in range(n_texels)]

        def pick_ris():
            r = rng.random() * wsum_f
            s = 0.0
            for i, p in enumerate(lights_p):
                s += p
                if r <= s:
                    return i
            return n_lights - 1

        for t in range(n_frames):
            res_cur = [(-1, 0.0, 0, 0.0) for _ in range(n_texels)]
            carry_cur = [0 for _ in range(n_texels)]
            for x in range(n_texels):
                picks = [pick_ris() for _ in range(K)]
                t_y, t_m, t_u, t_w = res_prev[x]
                t_vis_y, t_vis_m, t_vis_u, t_vis_w, t_vis_py = -1, 0.0, 0, 0.0, 0.0
                wsum_c, m_sum = 0.0, 0.0
                rs_y, rs_u, py = -1, 0, 0.0
                kept_t = kept_s = kept_z = 0
                t_mover = (mode == "fixed" and carry_prev[x] > 0)

                if not t_mover and t_y >= 0 and t_m > 0.0:
                    lp = lights_p[t_y]
                    lm = min(t_m, mcap)
                    if t_w > 0.0:
                        wt = lp * t_w * lm
                        t_vis_y, t_vis_u, t_vis_py, t_vis_m, t_vis_w = t_y, t_u, lp, lm, t_w
                        wsum_c += wt
                        m_sum += lm
                        kept_t += 1
                        rs_y, rs_u, py = t_y, t_u, lp
                    else:
                        t_vis_y, t_vis_u, t_vis_py, t_vis_m, t_vis_w = t_y, t_u, lp, lm, 0.0
                        m_sum += lm
                        kept_z += 1

                if not t_mover:
                    for _ in range(spatial_taps):
                        off = int(round((rng.random() * 2.0 - 1.0) * spatial_rad))
                        if off == 0:
                            continue
                        q = x + off
                        if q < 0 or q >= n_texels:
                            continue
                        if mode == "fixed" and carry_prev[q] > 0:
                            continue
                        sy, sm, su, sw = res_prev[q]
                        if sy < 0 or sm <= 0.0:
                            continue
                        lp = lights_p[sy]
                        lm = min(sm, mcap)
                        if sw > 0.0:
                            ws = lp * sw * lm
                            wsum_c += ws
                            m_sum += lm
                            kept_s += 1
                            if rng.random() * wsum_c < ws:
                                rs_y, rs_u, py = sy, su, lp
                        else:
                            m_sum += lm
                            kept_z += 1

                rs_w = (wsum_c / (py * m_sum)) if (rs_y >= 0 and py > 0.0 and wsum_c > 0.0 and m_sum > 0.0) else 0.0
                rs_m = min(m_sum, mcap)
                reused = (kept_t + kept_s + kept_z) > 0
                c = min(max(rs_m, 1.0), 6.0) if reused else 0.0

                caster_moved = False
                est = 0.0
                fresh_y, fresh_u, fresh_py, fresh_wsum = -1, 0, 0.0, 0.0

                if reused:
                    share0 = c / (c + K - 1.0)
                    if rs_y >= 0 and rs_w > 0.0:
                        u0 = rs_u if mode == "fixed" else rng.randrange(256)
                        v0 = vis_fn(x, t, rs_y, u0)
                        if mover_fn(x, t, rs_y, u0):
                            caster_moved = True
                        est += share0 * rs_w * lights_p[rs_y] * v0
                    share_f = 1.0 / (c + K - 1.0)
                    for j in range(1, K):
                        li = picks[j]
                        uj = rng.randrange(256)
                        vj = vis_fn(x, t, li, uj)
                        if mover_fn(x, t, li, uj):
                            caster_moved = True
                        est += share_f * wsum_f * vj
                        if vj > 0.0:
                            fresh_wsum += wsum_f
                            if rng.random() * fresh_wsum < wsum_f:
                                fresh_y, fresh_u, fresh_py = li, uj, lights_p[li]
                    n_fresh = float(K - 1)
                else:
                    share_f = 1.0 / float(K)
                    for j in range(K):
                        li = picks[j]
                        uj = rng.randrange(256)
                        vj = vis_fn(x, t, li, uj)
                        if mover_fn(x, t, li, uj):
                            caster_moved = True
                        est += share_f * wsum_f * vj
                        if vj > 0.0:
                            fresh_wsum += wsum_f
                            if rng.random() * fresh_wsum < wsum_f:
                                fresh_y, fresh_u, fresh_py = li, uj, lights_p[li]
                    n_fresh = float(K)

                acc[t][x] += est

                if mode == "fixed" and caster_moved:
                    res_cur[x] = (-1, 0.0, 0, 0.0)
                else:
                    t_mcap = min(t_vis_m, 3.0 if (mode == "broken" and caster_moved) else max(mcap - n_fresh, 1.0))
                    t_wsum = (t_vis_py * t_vis_w * t_mcap) if (t_vis_y >= 0 and t_vis_w > 0.0 and t_vis_py > 0.0 and t_mcap > 0.0) else 0.0
                    st_wsum = t_wsum + fresh_wsum
                    st_msum = t_mcap + n_fresh
                    st_y, st_u, st_py = t_vis_y, t_vis_u, t_vis_py
                    if fresh_wsum > 0.0 and (t_wsum <= 0.0 or rng.random() * st_wsum < fresh_wsum):
                        st_y, st_u, st_py = fresh_y, fresh_u, fresh_py
                    st_w = (st_wsum / (st_py * st_msum)) if (st_y >= 0 and st_py > 0.0 and st_wsum > 0.0 and st_msum > 0.0) else 0.0
                    st_m = min(st_msum, mcap)
                    if st_w == 0.0:
                        if st_y < 0:
                            st_y = picks[1 if reused else 0]
                        st_u = 0
                    res_cur[x] = (st_y, st_m, st_u, st_w)

                carry_cur[x] = 6 if caster_moved else max(carry_prev[x] - 1, 0)

            res_prev = res_cur
            carry_prev = carry_cur

    return [[acc[t][x] / trials for x in range(n_texels)] for t in range(n_frames)]


def _check_source(src):
    bad = []
    if re.search(r"pdnSamplesK\s*\(\s*floatBitsToUint\s*\(\s*g_draw_push\.rtr\.w\s*\)", src):
        bad.append("SH_STAGE_VIS uses floatBitsToUint(g_draw_push.rtr.w) for pdnSamplesK (makes visBitterliVis always false)")
    if not re.search(r"visBitterliVis\s*=[\s\S]*?pdnSamplesK\s*\(\s*uint\s*\(\s*g_draw_push\.rtr\.w\s*\+\s*0\.5\s*\)\s*,\s*D\s*\)\s*>=\s*2u", src):
        bad.append("SH_STAGE_VIS visBitterliVis missing pdnSamplesK(uint(g_draw_push.rtr.w + 0.5), D) >= 2u")
    if "if (visPack && pdnMetaCarry(g.w) > 0u) { moverCarry = true; return 0.0; }" not in src:
        bad.append("rsTap missing visBitterli pdnMetaCarry(g.w) > 0u moving-caster isolation")
    if "const uint taps = tMover ? 0u : min(rg.rs_cfg2.y, 5u);" not in src:
        bad.append("SELECT missing spatial-reuse skip on tMover texels")
    if "if (sel.exact || sel.dense || casterMoved || (mvOn && fMove >= 0.05) || !(shWsumF > 0.0))" not in src:
        bad.append("SHADE visBitterli does not clear rs_res when casterMoved is true")
    return bad


def run(ctx, result):
    with open(ctx.path(DL), encoding="utf-8", errors="replace") as f:
        src = f.read()

    problems = _check_source(src)

    # (a) Static soft penumbra: fixed visBitterliVis must be unbiased vs truth; broken control must show v^2 bias.
    lights_soft = [1.0] + [1.0] * 5
    soft_fixed = _simulate(
        "fixed", lights_soft,
        vis_fn=lambda x, t, li, u: 1.0 if (li == 0 and u < 128) else 0.0,
        mover_fn=lambda x, t, li, u: False,
        n_texels=16, n_frames=25, trials=100,
    )
    soft_broken = _simulate(
        "broken", lights_soft,
        vis_fn=lambda x, t, li, u: 1.0 if (li == 0 and u < 128) else 0.0,
        mover_fn=lambda x, t, li, u: False,
        n_texels=16, n_frames=25, trials=100,
    )
    mean_soft_fixed = sum(sum(f) for f in soft_fixed[12:]) / (13 * 16)
    mean_soft_broken = sum(sum(f) for f in soft_broken[12:]) / (13 * 16)
    if abs(mean_soft_fixed - 0.5) > 0.03:
        problems.append("static soft penumbra (v=0.5) biased: %.4f (expected 0.5000)" % mean_soft_fixed)
    if mean_soft_broken > 0.38:
        problems.append("control failed: broken visBitterliVis should darken v=0.5 below 0.38, got %.4f" % mean_soft_broken)

    # (b) Moving caster blocking all visible light: no exit trail and no outside dark halo.
    m_fixed = _simulate(
        "fixed", lights_soft,
        vis_fn=lambda x, t, li, u: 0.0 if (li != 0 or (12 <= t < 24 and 10 <= x < 22)) else 1.0,
        mover_fn=lambda x, t, li, u: (li == 0 and 12 <= t < 24 and 10 <= x < 22),
        n_texels=32, n_frames=32, trials=150,
    )
    m_broken = _simulate(
        "broken", lights_soft,
        vis_fn=lambda x, t, li, u: 0.0 if (li != 0 or (12 <= t < 24 and 10 <= x < 22)) else 1.0,
        mover_fn=lambda x, t, li, u: (li == 0 and 12 <= t < 24 and 10 <= x < 22),
        n_texels=32, n_frames=32, trials=150,
    )
    exit0_fixed = sum(m_fixed[24][12:20]) / 8.0
    exit0_broken = sum(m_broken[24][12:20]) / 8.0
    halo_fixed = sum(sum(m_fixed[t][4:10]) / 6.0 for t in range(16, 24)) / 8.0
    if abs(exit0_fixed - 1.0) > 0.06:
        problems.append("moving-caster exit frame biased: %.4f (expected 1.0000)" % exit0_fixed)
    if exit0_broken > 0.80:
        problems.append("control failed: broken moving-caster exit should trail < 0.80, got %.4f" % exit0_broken)
    if abs(halo_fixed - 1.0) > 0.04:
        problems.append("moving-caster outside halo biased: %.4f (expected 1.0000)" % halo_fixed)

    # (c) Moving caster blocking Light A while Light B stays visible: unbiased inside shadow and on exit.
    lights_two = [1.0, 1.0] + [1.0] * 4
    m2_fixed = _simulate(
        "fixed", lights_two,
        vis_fn=lambda x, t, li, u: 1.0 if (li == 1 or (li == 0 and not (12 <= t < 24 and 10 <= x < 22))) else 0.0,
        mover_fn=lambda x, t, li, u: (li == 0 and 12 <= t < 24 and 10 <= x < 22),
        n_texels=32, n_frames=32, trials=150,
    )
    in_fixed = sum(sum(m2_fixed[t][10:14]) / 4.0 for t in range(14, 24)) / 10.0
    exit2_fixed = sum(m2_fixed[24][12:20]) / 8.0
    if abs(in_fixed - 1.0) > 0.06:
        problems.append("partial moving-caster inside edge biased: %.4f (expected 1.0000)" % in_fixed)
    if abs(exit2_fixed - 2.0) > 0.12:
        problems.append("partial moving-caster exit biased: %.4f (expected 2.0000)" % exit2_fixed)

    if problems:
        result.fail("\n".join(problems))
        return

    result.summary = (
        "soft v=0.5: %.3f (ctrl %.3f) | mover exit: %.3f (ctrl %.3f), halo: %.3f | partial in: %.3f, exit: %.3f"
        % (mean_soft_fixed, mean_soft_broken, exit0_fixed, exit0_broken, halo_fixed, in_fixed, exit2_fixed)
    )
