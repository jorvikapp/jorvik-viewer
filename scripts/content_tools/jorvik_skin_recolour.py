# Recolour Linden Lab's CC BY-SA default-skin widget images to Alchemy's tones.
# Shape/detail come from the LL original; only the tone curve (luminance-quantile
# colour map) and alpha distribution are measured from the matching Alchemy image.
import os, sys, numpy as np
from PIL import Image
A, D, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
DIRS = ('widgets','containers','windows','bottomtray','navbar','build','toolbar_icons')
BINS = 24
done = []
for sub in DIRS:
    for root, _, fs in os.walk(os.path.join(A, sub)):
        for f in fs:
            if not f.endswith('.png'): continue
            rel = os.path.relpath(os.path.join(root, f), A)
            src = os.path.join(D, rel)
            if not os.path.exists(src): continue
            ll = np.asarray(Image.open(src).convert('RGBA')).astype(np.float32)
            al = np.asarray(Image.open(os.path.join(root, f)).convert('RGBA')).astype(np.float32)
            lum = lambda p: p[...,0]*0.299 + p[...,1]*0.587 + p[...,2]*0.114
            lm, am = ll[...,3] > 8, al[...,3] > 8
            if lm.sum() < 4 or am.sum() < 4: continue
            # tone curve: LL luminance quantile -> mean Alchemy colour at that quantile
            al_px = al[am][:, :3]; al_px = al_px[np.argsort(lum(al_px), kind='stable')]
            chunks = np.array_split(al_px, min(BINS, len(al_px)))
            lut = np.array([c.mean(0) for c in chunks])  # dark -> light
            ll_l = lum(ll)
            order = ll_l[lm]
            ranks = np.searchsorted(np.sort(order), order, side='right') / len(order)
            pos = np.clip(ranks * len(lut) - 0.5, 0, len(lut) - 1)
            lo = np.floor(pos).astype(int); hi = np.minimum(lo + 1, len(lut) - 1); t = (pos - lo)[:, None]
            rgb = lut[lo] * (1 - t) + lut[hi] * t
            out = ll.copy()
            out[lm, :3] = rgb
            # alpha: map LL alpha quantiles to Alchemy alpha quantiles
            la, aa = np.sort(ll[...,3].ravel()), np.sort(al[...,3].ravel())
            q = np.searchsorted(la, ll[...,3], side='right') / la.size
            out[...,3] = np.interp(q, np.linspace(0, 1, aa.size), aa)
            out[~lm, :3] = rgb.mean(0) if len(rgb) else 0
            dst = os.path.join(OUT, rel); os.makedirs(os.path.dirname(dst), exist_ok=True)
            Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), 'RGBA').save(dst, optimize=True)
            done.append(rel)
print(len(done), 'recoloured')
