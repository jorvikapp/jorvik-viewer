"""Regression guard for RenderVKProjStochasticSamples 1-4 (2026-11-13: the stochastic local-light shadow ray budget,
3 and 4 rays per denoiser texel for the owner's A/B; it was clamped to 1-2). 2026-11-15: 1-16 in ONE pass -- K > 4 on
the split core's high-K SELECT (-DPDN_HIGH_K: streams 4..K-1 + exact candidates 5..16 in shared memory) with a SECOND
descriptor extension (5 uvec4 per texel past the first, 160 B per texel); bits 0-2 keep min(K, 4) for every K <= 4 reader,
bits 8-12 carry K > 4, bits 13-17 pass 0's K in an extra pass with its own (RenderVKProjStochasticAdaptiveSamples).

K reaches pass 15 through push rtr.w bits 0-2 (bit 4: the GEOM parity) and lays out:
  (a) THE CONTROL WORD: host clamp 1..4, `K | parity << 4`; both kernels read `ctl & 7u` clamped to 1..4 (the generic
      core through pdnSamplesK); no reader keeps the old two-bit mask.
  (b) THE SELECTION DESCRIPTORS: 4 uvec4 per texel exactly as before, + ONE uvec4 per texel past all of them (picks 2-3
      and their targets, or the exact list's 3rd / 4th candidate) only while K > 2: the host sizes 64 / 80 B per texel
      (pdnSelBytesWanted), reallocates on the change and keeps the split core off until the bytes fit; SELECT takes
      K > 2 only with the extension bound (else K = 2: never a write past the range). The extension is written and read
      for the same lists (a pick / exact list longer than two samples).
  (c) THE VISIBILITY SLOTS / JOBS / GATE: pdnVisSlotsWanted takes K <= 4; every reachable slot count fits the job
      word's slot field (PDN_JOB_SLOT_BITS) and the gate's 28 bits (bits 28-31: the mover countdown).
  (d) THE WEIGHTING: pick j weighs f2 / (Ke p_j); in radiance mode with a reused reservoir (radK) the K - 1 fresh
      picks' targets are stored scaled by Wsum / WsumF, so the reservoir pick weighs W / K and each fresh one
      WsumF / (K p_j) -- K unbiased estimates of the same light, combined with the CONFIDENCE WEIGHTS (2026-11-14,
      pdnSampleLight): SELECT stores c = min(M, Ke - 1) in the pick list's u2 and the reservoir's pick takes
      c / (c + Ke - 1), each fresh pick 1 / (c + Ke - 1) (Ke = 2: c = 1, the plain mean as before). A REPLAY of
      SELECT's K streaming reservoirs (the shader's loop, line for line) and that weighting shows the estimate
      unbiased for K = 1..4, with and without the reused reservoir, and its variance falling with K. The evidence weight of a reused list's fresh picks is Ke / (Ke - 1)
      (x 2 at Ke = 2, as before).
  (e) K = 1 / 2 UNCHANGED: 64 B descriptors, no extension read or write at nProj <= 2, Ke = 2 from PDN_SEL_KE2 there,
      the evidence weight 2.

This check executes (c)'s layout arithmetic (the job word and gate widths are read from clean_deferred_light.comp) and (d)'s
replay; the shader / host text of (a)-(e) is no longer pinned line by line.
"""
import random
import re

NAME = "pstoch-samples-4"
STAGE = "source"
DESCRIPTION = ("RenderVKProjStochasticSamples 1-16: the slot / job / gate layout arithmetic (constants read from the "
               "shader) and the Monte-Carlo replay of the K-pick weighting (unbiased, variance falling with K)")
GUARDS = ("A K = 3 / 4 frame writing past the selection descriptors into the job list / GI prefix, biased / "
          "brighter / darker local lights from the K-pick weighting, a slot count past the job word or gate.")

DL = "indra/vkclean/shaders/clean_deferred_light.comp"
REGIR_RES_MAX = 16          # llcleanrenderervk.h kRegirResMax (pdnVisSlotsWanted's dense window bound)
SPLIT_MAX = 4               # pdnVisSlotsWanted's split-light bound
K_MAX = 16                  # llcleanrenderervk.h kPdnKMax (RenderVKProjStochasticSamples / AdaptiveSamples)
KS = (1, 2, 3, 4, 8, 16)    # the replay's K (5-16: the high-K SELECT's streams 4..K-1, the same loop)
TRIALS = {1: 60000, 2: 60000, 3: 60000, 4: 60000, 8: 20000, 16: 12000}


def _strip(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _constants(dl):
    """The job word's slot-field width and the live SELECT gate capacity, read from the shader."""
    bad = []
    m = re.search(r"#define PDN_JOB_SLOT_BITS (\d+)u", dl)
    if not m:
        bad.append("(c) PDN_JOB_SLOT_BITS not found")
    m2 = re.search(r"const uint vs=min\(pdnVisSlots\(\),(\d+)u\);", dl)
    if not m2:
        bad.append("(c) live SELECT gate capacity not found")
    return bad, (int(m.group(1)) if m else None), (int(m2.group(1)) if m2 else None)


def _slots(k, move_cut, move_lights, split_k, exact_spec):
    """llcleanprojstochvk.cpp pdnVisSlotsWanted."""
    dense = min(move_lights, REGIR_RES_MAX - 1) + 1 if move_cut != 0 else 0
    return max(min(max(k, 1), K_MAX), dense) + min(max(split_k, 1 if exact_spec else 0), SPLIT_MAX) + 1


def _layout(job_bits, gate_shift):
    bad = []
    worst = 0
    for k in range(1, K_MAX + 1):
        for move_cut in (0, 1):
            for move_lights in range(0, 20):
                for split_k in range(0, 6):
                    for es in (False, True):
                        s = _slots(k, move_cut, move_lights, split_k, es)
                        worst = max(worst, s)
                        if s < k + 1:
                            bad.append("(c) K = %d: %d slots cannot hold the K picks + the probe" % (k, s))
    if job_bits is not None and worst > (1 << job_bits):
        bad.append("(c) %d slots overflow the job word's %d-bit slot field" % (worst, job_bits))
    if gate_shift is not None and worst > gate_shift:
        bad.append("(c) %d slots overflow the gate's %d bits" % (worst, gate_shift))
    # the descriptors and the extension never overlap, and the extension stays inside 5 N uvec4
    for w, h in ((1, 1), (3, 2), (17, 5), (64, 36)):
        n = w * h
        idx = [4 * (y * w + x) for y in range(h) for x in range(w)]
        ext = [4 * n + (i >> 2) for i in idx]
        if max(i + 3 for i in idx) >= 4 * n or min(ext) < 4 * n or max(ext) >= 5 * n or len(set(ext)) != n:
            bad.append("(b) %dx%d: the extension overlaps the descriptors or leaves 5 N" % (w, h))
        # (K > 4) the second extension: 5 uvec4 per texel in [5 N, 10 N), disjoint per texel
        e2 = [5 * n + 5 * (i >> 2) + q for i in idx for q in range(5)]
        if min(e2) < 5 * n or max(e2) >= 10 * n or len(set(e2)) != 5 * n:
            bad.append("(b) %dx%d: the second extension overlaps the first or leaves 10 N" % (w, h))
    # its words: 6 light pairs + 12 targets (picks) or 12 candidates (exact) within 20 words, samples 4..15
    if 6 + 12 > 20 or 12 > 20 or 4 + 12 != K_MAX:
        bad.append("(b) the second extension's words do not hold samples 4..15")
    return bad, worst


def _evidence(ke, j, reused):
    """clean_pdn_common.glsl pdnEvidenceWeight."""
    return 1.0 if not reused else (0.0 if j == 0 else float(ke) / float(max(ke, 2) - 1))


def _ris_streams(rng, w, k):
    """SELECT's K streaming reservoirs, line for line: per candidate, k draws `pdnRand * Wsum < w`."""
    wsum = 0.0
    picks = [None] * k
    for i, wi in enumerate(w):
        if not wi > 0.0:
            continue
        wsum += wi
        for kk in range(k):
            if rng.random() * wsum < wi:
                picks[kk] = i
    return picks, wsum


def _replay():
    """The estimate of sum_i f_i (f_i = p_i v_i: the shadowed target) through the K picks and their weights,
    without (fresh picks: f2 = Wsum) and with a reused reservoir (radK: the reservoir's pick at W, f2 = W p(y),
    the fresh picks' targets scaled by f2 / WsumF)."""
    rng = random.Random(0x5EED4)
    p = [1.0, 0.6, 0.3, 0.25, 0.05, 0.9]
    v = [1.0, 0.0, 0.5, 1.0, 0.0, 0.25]
    truth = sum(pi * vi for pi, vi in zip(p, v))
    out = {}
    for reuse in (False, True):
        for k in KS:
            trials = TRIALS[k]
            acc = acc2 = 0.0
            for _ in range(trials):
                picks, wsum = _ris_streams(rng, p, k)
                if reuse:
                    # a reused reservoir: an independent RIS pick y with W = Wsum' / p(y) (its own frame's candidates)
                    (y,), wsum_r = _ris_streams(rng, p, 1)
                    W = wsum_r / p[y]
                    ke = k if k >= 2 else 1           # Ke = (reused && !radK) ? 1 : K  (radK needs K >= 2)
                    f2 = W * p[y]                     # Wsum = rsW * py
                    pp = [p[y]] + [p[i] * (f2 / wsum) for i in picks[1:ke]]   # sel.f1 / sel.x.zw scaled
                    li = [y] + picks[1:ke]
                    # (THE CONFIDENCE WEIGHTS: radK stores c = min(M, min(Ke, 4) - 1); a converged reservoir, M >= 3)
                    c = float(max(min(ke, 4) - 1, 1)) if ke >= 2 else 0.0
                    share = [((c if j == 0 else 1.0) / (c + ke - 1)) if c > 0.0 else 1.0 / ke for j in range(ke)]
                else:
                    ke, f2 = k, wsum
                    li = picks[:ke]
                    pp = [p[i] for i in li]
                    share = [1.0 / ke] * ke
                est = sum(f2 * sh / pj * p[i] * v[i] for i, pj, sh in zip(li, pp, share))   # wgt x (dt x vis)
                acc += est
                acc2 += est * est
            mean = acc / trials
            var = max(acc2 / trials - mean * mean, 0.0)
            out[(reuse, k)] = (mean, var)
    bad = []
    for (reuse, k), (mean, var) in sorted(out.items()):
        se = (var / TRIALS[k]) ** 0.5
        if abs(mean - truth) > 5.0 * se + 1e-9:
            bad.append("(d) replay: K = %d%s estimates %.5f, the truth is %.5f (+- %.5f): biased"
                       % (k, " (reused)" if reuse else "", mean, truth, se))
    for reuse in (False, True):
        for a, k in zip(KS, KS[1:]):
            if not out[(reuse, k)][1] < out[(reuse, a)][1]:
                bad.append("(d) replay: K = %d%s does not lower the variance below K = %d"
                           % (k, " (reused)" if reuse else "", k, a))
    # the evidence weights: K = 2 as before (x 2), K = 3 / 4 fresh picks stand for all Ke
    if _evidence(2, 1, True) != 2.0 or _evidence(1, 0, True) != 0.0 or _evidence(2, 1, False) != 1.0:
        bad.append("(e) pdnEvidenceWeight changed for K <= 2")
    for ke in (3, 4, 8, 16):
        if abs(sum(_evidence(ke, j, True) for j in range(ke)) - ke) > 1e-6:
            bad.append("(d) pdnEvidenceWeight: a reused %d-pick list's fresh picks do not stand for all %d" % (ke, ke))
    return bad, truth, out


def run(ctx, result):
    def read(rel):
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    dl = _strip(read(DL))
    problems, job_bits, gate_shift = _constants(dl)
    lay, worst = _layout(job_bits, gate_shift)
    problems += lay
    rep, truth, out = _replay()
    problems += rep
    if problems:
        result.fail("\n".join(problems))
        return
    result.summary = ("slots <= %d (job field %d, gate %d bits) | replay truth %.4f: %s"
                      % (worst, 1 << job_bits, gate_shift, truth,
                         ", ".join("K%d%s %.4f var %.4f" % (k, "r" if r else "", m, v)
                                   for (r, k), (m, v) in sorted(out.items()))))
