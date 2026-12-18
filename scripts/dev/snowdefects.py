#!/usr/bin/env python3
"""Find every kind of ugly snow in a Slipstream snow dump (#783), not just one spot.

Reads the same file as snowdump.py (RenderVKWeatherSnowDump; set RenderVKWeatherSnowDumpWindow to 256
first for a 16 m square) and counts each defect class over the whole inner-grid window, so a fix can be
checked against all of them at once (and a fix that makes another class worse shows up).

Everything about the MESH is judged on what is DRAWN: a texel's drawn thickness T = its vertex top
minus its base (the record's s0 - h), drawn snow where T is over --flush. (The depth alone says little:
the mesh draws a knee of it, flush at drops, its slope bounded -- clean_weather_snowmesh.comp THE DRAWN
THICKNESS.)

  STEP          two same-level joined 4-neighbours whose drawn thickness differs by more than --step: a
                one-texel ramp along the grid -- the stair-stepped edges, plates and shards
  STEEP         a sheet triangle steeper than the repose + --margin and taller than --min-height (spikes,
                flaps over an edge); sub-class by its lowest corner: sunk / bare / sheet
  FLOAT_GAP     drawn snow over a column that is open well below its base (a bridged gap) with no real
                drawn same-level texel within two texels: snow floating over a slot (a crease the base
                filter fills beside real snow is not one)
  ISLAND        a connected drawn patch of at most --island texels standing at least --visible high: a
                loose shard / plate
  BARE_HOLE     an open, real surface inside snow that holds next to none (under half the threshold) while
                its same-level neighbours average twice the threshold: a bare stripe / blotch in a snowfield
  CAP_BLEED     the support cap holds a real surface under the threshold although no drop of 10 cm lies
                within --bleed metres: the cap's cone carried up a steep face onto the top above it (the
                bare band round a cushion's or a rock's top; clean_weather_snow.comp THE CAP'S FLOOR)
  OPEN_BARE     an open, flat, covered real surface with a healthy cap and (next to) no depth: stripped by
                something that is no surface rule -- the wind's drift, a reset (the count and its share of
                all such surfaces; clean_weather_snow.comp THE DRIFT FLOOR)
  SUNK          (info) a texel whose drawn vertex lies under its own base: a rim, hidden by its step unless
                a STEEP triangle reaches it; "exposed": the real surface there lies under the base too
  WASTED        (info) cells emitted with no drawn corner: triangles lying on the surface

    python3 scripts/dev/snowdefects.py <dump.bin> [--step 0.02] [--island 6] [--margin 10]
        [--min-height 0.05] [--bleed 0.3] [--top 8] [--png out.png]
"""
import argparse
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import snowdump as S  # noqa: E402

N4 = [(1, 0), (-1, 0), (0, 1), (0, -1)]
ORDER = ('STEP', 'STEEP', 'FLOAT_GAP', 'ISLAND', 'BARE_HOLE', 'CAP_BLEED', 'OPEN_BARE', 'SUNK', 'WASTED')
INFO = ('SUNK', 'WASTED')
REAL = 0.03      # a column whose raw top is this close to its filtered base is a real surface (m)
GAP = 0.1        # ... this far under it: a bridged gap (clean_weather_snow.comp kSupStep)
DROP = 0.1       # a neighbour base this much lower is a drop (kSupStep)
NO_CAP = 1e29


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dump')
    ap.add_argument('--step', type=float, default=0.02, help='a drawn step over this (m) between same-level neighbours counts')
    ap.add_argument('--flush', type=float, default=0.002, help='a top this close over its base is not drawn snow (m; the mesh\'s kFlush)')
    ap.add_argument('--island', type=int, default=6, help='patches of at most this many texels are islands')
    ap.add_argument('--margin', type=float, default=10.0, help='degrees over the repose that count as steep')
    ap.add_argument('--min-height', type=float, default=0.05, help='steep triangles lower than this (m) are ignored')
    ap.add_argument('--bleed', type=float, default=0.3, help='a capped texel further than this (m) from any drop is a bleed')
    ap.add_argument('--top', type=int, default=8, help='examples per class')
    ap.add_argument('--visible', type=float, default=0.015, help='an island / a float drawn lower than this (m) is not counted')
    ap.add_argument('--png', default=None, help='write a class map (needs PIL)')
    a = ap.parse_args()
    D = S.Dump(a.dump)
    L = 0
    thr = D.thr
    w = D.layers[L]['w']
    o = D.layers[L]['origin']
    W = D.W
    T = {}
    for j in range(W):
        for i in range(W):
            r = D.texel(L, o[0] + i, o[1] + j)
            if r and r['written'] and r['base']:
                T[(o[0] + i, o[1] + j)] = r

    def thick(r):
        return r[S.F_S0] - r[S.F_H]

    def drawn(r):
        return r is not None and thick(r) > a.flush

    def real(r):
        return abs(r[S.F_RAWTOP] - r[S.F_H]) < REAL

    def rim(r):
        return thick(r) < -0.005

    def top(r):
        return r[S.F_H] + r[S.F_D]

    def where(t):
        r = T[t]
        return '(%d, %d) at %.2f, %.2f, z %.2f' % (t[0], t[1], r[S.F_X], r[S.F_Y], r[S.F_H])

    found = {k: [] for k in ORDER}
    cls = {}

    # ---- the distance to the nearest drop (a 10 cm lower base or none beside it): two-pass chamfer ----
    INF = 1e9
    dist = {}
    for t, r in T.items():
        edge = False
        for dx, dy in S.N8:
            q = (t[0] + dx, t[1] + dy)
            n = T.get(q)
            inside = o[0] <= q[0] < o[0] + W and o[1] <= q[1] < o[1] + W
            if (n is None and inside) or (n is not None and n[S.F_H] < r[S.F_H] - DROP):
                edge = True
        dist[t] = 0.0 if edge else INF
    half = [(-1, 0, 1.0), (0, -1, 1.0), (-1, -1, 1.41421356), (1, -1, 1.41421356)]
    for sweep in (1, -1):
        rng = range(W) if sweep == 1 else range(W - 1, -1, -1)
        for j in rng:
            for i in rng:
                t = (o[0] + i, o[1] + j)
                if t not in dist:
                    continue
                v = dist[t]
                for dx, dy, c in half:
                    n = dist.get((t[0] + sweep * dx, t[1] + sweep * dy))
                    if n is not None and n + c * w < v:
                        v = n + c * w
                dist[t] = v

    # ---- per texel: FLOAT_GAP / SUNK / BARE_HOLE / CAP_BLEED / OPEN_BARE / STEP ----
    n_open = 0
    for t, r in T.items():
        h = r[S.F_H]
        if drawn(r) and thick(r) > a.visible and r[S.F_RAWTOP] < h - GAP:
            side = False
            for dy in range(-2, 3):
                for dx in range(-2, 3):
                    n = T.get((t[0] + dx, t[1] + dy))
                    if n and drawn(n) and abs(n[S.F_H] - h) <= S.SEAM and n[S.F_RAWTOP] >= n[S.F_H] - GAP:
                        side = True
            if not side:
                found['FLOAT_GAP'].append((t, thick(r)))
                cls[t] = 'FLOAT_GAP'
        if thick(r) < -0.015:
            found['SUNK'].append((t, -thick(r), r[S.F_RAWTOP] < h - 0.02))
        if abs(r[S.F_RAWTOP] - h) < 0.05 and r[S.F_DIMG] <= 0.5 * thr:
            n_same, dsum = 0, 0.0
            for dx, dy in S.N8:
                n = T.get((t[0] + dx, t[1] + dy))
                if n and abs(n[S.F_H] - h) <= S.SEAM:
                    n_same += 1
                    dsum += n[S.F_DIMG]
            if n_same >= 6 and dsum / n_same >= 2.0 * thr:
                found['BARE_HOLE'].append((t, dsum / n_same))
                cls.setdefault(t, 'BARE_HOLE')
        sup = r[S.F_SUP]
        if real(r) and sup < NO_CAP and sup <= thr and dist[t] > a.bleed:
            found['CAP_BLEED'].append((t, dist[t], sup))
            cls.setdefault(t, 'CAP_BLEED')
        # open (a real surface), flat (under 0.3 over +-2 texels), covered, a healthy cap
        if real(r) and r[S.F_COVR] > 0.5 and sup > thr:
            flat = True
            for dx, dy in ((2, 0), (0, 2)):
                p, q = T.get((t[0] + dx, t[1] + dy)), T.get((t[0] - dx, t[1] - dy))
                if p is None or q is None or abs(p[S.F_H] - q[S.F_H]) > 0.3 * 4.0 * w:
                    flat = False
            if flat:
                n_open += 1
                if r[S.F_DIMG] <= 0.2 * thr:
                    found['OPEN_BARE'].append((t, r[S.F_DIMG]))
                    cls.setdefault(t, 'OPEN_BARE')
        if not rim(r):
            for dx, dy in ((1, 0), (0, 1)):
                n = T.get((t[0] + dx, t[1] + dy))
                if n is None or rim(n) or abs(n[S.F_H] - h) > 0.02:
                    continue
                st = abs(max(thick(r), 0.0) - max(thick(n), 0.0))
                if st > a.step and S.joined(h, top(r), n[S.F_H], top(n), w):
                    hi = t if thick(r) > thick(n) else (t[0] + dx, t[1] + dy)
                    found['STEP'].append((hi, st))
                    cls.setdefault(hi, 'STEP')

    # ---- ISLAND: joined 8-connected drawn components ----
    seen = set()
    n_drawn = 0
    for t, r in T.items():
        if not drawn(r):
            continue
        n_drawn += 1
        if t in seen:
            continue
        comp, stack = [], [t]
        seen.add(t)
        while stack:
            c = stack.pop()
            comp.append(c)
            rc = T[c]
            for k, (dx, dy) in enumerate(S.N8):
                q = (c[0] + dx, c[1] + dy)
                n = T.get(q)
                if q in seen or not drawn(n):
                    continue
                if S.joined(rc[S.F_H], top(rc), n[S.F_H], top(n), w * (1.0 if k < 4 else 1.41421356)):
                    seen.add(q)
                    stack.append(q)
        if len(comp) <= a.island and max(thick(T[c]) for c in comp) >= a.visible:
            found['ISLAND'].append((comp[0], len(comp)))
            for c in comp:
                cls.setdefault(c, 'ISLAND')

    # ---- WASTED: an emitted stride-1 cell with no drawn corner ----
    for t, r in T.items():
        if not r['cwritten'] or r['st'] != 1 or not r['mask']:   # (st: the cell's stride; mask: its sheet triangles)
            continue
        cs = [T.get((t[0] + dx, t[1] + dy)) for dx, dy in ((0, 0), (1, 0), (0, 1), (1, 1))]
        if all(c is not None and not drawn(c) and not rim(c) for c in cs):
            found['WASTED'].append((t, bin(r['mask']).count('1')))

    # ---- STEEP sheet triangles (the mesh drawn after the build) ----
    lim = math.degrees(math.atan(D.tanR)) + a.margin
    V = D.verts['post']
    for (ordn, ia, ib, ic) in D.tris['post']:
        idx = (ia, ib, ic)
        ds = [D.vdecode(x) for x in idx]
        if ds[0][0] != L or any(d[1] != 0 for d in ds) or any(x not in V for x in idx):
            continue
        P = [V[x] for x in idx]
        hgt = max(p[2] for p in P) - min(p[2] for p in P)
        if hgt < a.min_height:
            continue
        sl = S.tri_slope(P[0], P[1], P[2])
        if sl is None or sl < lim:
            continue
        lo = min(range(3), key=lambda k: P[k][2])
        tl = (ds[lo][2], ds[lo][3])
        rl = T.get(tl)
        sub = 'sheet'
        if rl is not None:
            if thick(rl) < -0.015:
                sub = 'sunk'
            elif not drawn(rl):
                sub = 'bare'
        found['STEEP'].append((tl, hgt, sl, sub))
        cls.setdefault(tl, 'STEEP')

    print('== snow defects: %s' % os.path.basename(a.dump))
    print('   inner window %d^2 texels (%.1f m), texel %.3f m, threshold %.3f m; %d texels with a base, %d drawn as snow'
          % (W, W * w, w, thr, len(T), n_drawn))
    for k in ORDER:
        v = found[k]
        extra = ''
        if k == 'STEP' and v:
            extra = '  (%d over %.0f cm)' % (sum(1 for e in v if e[1] > 1.5 * a.step), 150.0 * a.step)
        if k == 'STEEP' and v:
            subs = {}
            for e in v:
                subs[e[3]] = subs.get(e[3], 0) + 1
            extra = '  ' + ', '.join('%s %d' % kv for kv in sorted(subs.items()))
        if k == 'ISLAND' and v:
            extra = '  (%d texels)' % sum(e[1] for e in v)
        if k == 'OPEN_BARE':
            extra = '  (%.0f %% of %d open flat covered texels)' % (100.0 * len(v) / max(n_open, 1), n_open)
        if k == 'SUNK' and v:
            extra = '  (exposed %d)' % sum(1 for e in v if e[2])
        if k == 'WASTED' and v:
            extra = '  (%d triangles)' % sum(e[1] for e in v)
        print('%-10s %5d%s%s' % (k, len(v), extra, '  (info)' if k in INFO else ''))
    key = {'STEP': lambda e: -e[1], 'STEEP': lambda e: -e[1], 'FLOAT_GAP': lambda e: -e[1], 'ISLAND': lambda e: e[1],
           'BARE_HOLE': lambda e: -e[1], 'CAP_BLEED': lambda e: -e[1], 'OPEN_BARE': lambda e: e[1],
           'SUNK': lambda e: -e[1]}
    for k in ORDER:
        v = found[k]
        if not v or k not in key or a.top <= 0:
            continue
        print('\n-- %s (first %d)' % (k, min(a.top, len(v))))
        for e in sorted(v, key=key[k])[:a.top]:
            if k == 'STEEP':
                print('  %s  h %.2f m  %.0f deg  lowest corner %s' % (where(e[0]), e[1], e[2], e[3]))
            elif k == 'ISLAND':
                print('  %s  %d texel(s)' % (where(e[0]), e[1]))
            elif k == 'BARE_HOLE':
                print('  %s  neighbours average %.3f m' % (where(e[0]), e[1]))
            elif k == 'CAP_BLEED':
                print('  %s  cap %.3f m, %.2f m from the nearest drop' % (where(e[0]), e[2], min(e[1], 99.0)))
            elif k == 'SUNK':
                print('  %s  %.3f m%s' % (where(e[0]), e[1], '  exposed' if e[2] else ''))
            else:
                print('  %s  %.3f m' % (where(e[0]), e[1]))

    if a.png:
        try:
            from PIL import Image
        except ImportError:
            print('(no PIL: no map)')
            return
        col = {'FLOAT_GAP': (255, 0, 255), 'ISLAND': (255, 160, 0), 'BARE_HOLE': (255, 0, 0), 'STEEP': (255, 255, 0),
               'STEP': (0, 220, 0), 'CAP_BLEED': (160, 60, 0), 'OPEN_BARE': (0, 90, 255)}
        im = Image.new('RGB', (W, W), (0, 0, 0))
        px = im.load()
        for t, r in T.items():
            i, j = t[0] - o[0], W - 1 - (t[1] - o[1])
            c = cls.get(t)
            px[i, j] = col[c] if c else ((0, 200, 255) if thick(r) < -0.015 else (200, 200, 200) if drawn(r) else (70, 70, 70))
        im.resize((W * 4, W * 4), Image.NEAREST).save(a.png)
        print('\nmap: %s (grey drawn snow, dark none; green step, yellow steep, magenta float, orange island, red bare '
              'hole, brown cap bleed, blue open bare, cyan sunk)' % a.png)


if __name__ == '__main__':
    main()
