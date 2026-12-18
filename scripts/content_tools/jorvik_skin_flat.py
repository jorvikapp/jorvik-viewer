# Flat rebuild: LL alpha mask (shape) + per-ring colours (outer edge, second ring, fill)
# measured from the matching Alchemy image.
import sys, os, glob, numpy as np
from PIL import Image
def erode(m):
    p = np.pad(m, 1)
    return m & p[:-2,1:-1] & p[2:,1:-1] & p[1:-1,:-2] & p[1:-1,2:]
def rings(a):
    m = a[...,3] > 8
    e1 = erode(m); e2 = erode(e1)
    return m, m & ~e1, e1 & ~e2, e2
A, D, OUT = sys.argv[1:4]
for pat in sys.argv[4:]:
    for ap in sorted(glob.glob(os.path.join(A, pat))):
        rel = os.path.relpath(ap, A); lp = os.path.join(D, rel)
        if not os.path.exists(lp): continue
        al = np.asarray(Image.open(ap).convert('RGBA')).astype(np.float32)
        ll = np.asarray(Image.open(lp).convert('RGBA')).astype(np.float32)
        am, a1, a2, ai = rings(al); lm, l1, l2, li = rings(ll)
        if not am.any() or not lm.any(): continue
        fill = np.median(al[ai if ai.any() else am], axis=0)
        c1 = np.median(al[a1], axis=0); c2 = np.median(al[a2], axis=0) if a2.any() else fill
        out = np.zeros_like(ll)
        out[li] = fill; out[l2] = c2; out[l1] = c1
        out[...,3] *= np.where(lm, ll[...,3] / 255.0, 0)
        dst = os.path.join(OUT, rel); os.makedirs(os.path.dirname(dst), exist_ok=True)
        Image.fromarray(np.clip(out + .5, 0, 255).astype(np.uint8), 'RGBA').save(dst)
        print(rel, 'edge', c1.astype(int), 'ring', c2.astype(int), 'fill', fill.astype(int))
