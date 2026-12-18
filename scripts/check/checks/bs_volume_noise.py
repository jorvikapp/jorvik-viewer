"""Split transparency's volume noise: no screen-column structure (#1678).

The owner saw faint window glass (a non-front layer, lit by the volume) crawl in VERTICAL BARS that alternated
direction column by column: the per-cell light pick's sequence (bsSeq) took its offset from the LOW 16 bits of
x*p1 ^ y*p2 ^ z*p3 -- low bits of an odd-multiplier product are barely mixed, so down a column the offsets formed a
ramp whose sign followed the column's parity; every cell then advanced by the same golden-ratio step and the choice
crawled down one column and up the next.

The check runs the volume FS's OWN bsSeq (and every function it calls): glslc -E of the ray-query volume, the functions cut
out and compiled into scripts/check/test_bs_volume_noise.cpp, the offsets of a 160 x 90 cell grid measured for drift
down each column (white offsets ~0.03 RMS). The old low-bit hash is measured the same way as a control: it must show
its drift (~0.25), or the measurement is blind.
"""
from checks import _glsl_fixture as gf

NAME = "bs-volume-noise"
STAGE = "source"
DESCRIPTION = "split volume: the volume FS's own per-cell sequence offsets have no per-column drift (no crawling column bars)"
GUARDS = "Faint glass crawling in vertical bars that alternate direction per column (#1678, owner report)."

VARIANTS = ("kWorldBsVolumeRtSpv",)   # (the light pick runs in the ray-query volume only)
HEAD = "float bsSeq("   # (cut with every function it calls: the hash, whatever its name)
W, H = 160, 90
M = 0xFFFFFFFF


def _off_old(x, y, z):
    """The control: the pre-#1678 offset (low 16 bits of an xor of odd-multiplier products)."""
    h = ((x * 73856093) & M) ^ ((y * 19349663) & M) ^ ((z * 83492791) & M)
    return (h & 0xFFFF) / 65536.0


def column_drift(off):
    """Per column: the mean wrapped step of the offset down the column (the crawl's speed and sign under a common
    phase advance). Returns the RMS over columns. off(x, y)."""
    ms = []
    for x in range(W):
        s = 0.0
        for y in range(H - 1):
            d = off(x, y + 1) - off(x, y)
            d -= round(d)
            s += d
        ms.append(s / (H - 1))
    return (sum(m * m for m in ms) / len(ms)) ** 0.5


def run(ctx, result):
    cxx, glslc, glm = gf.tools(ctx)
    if not cxx or not glslc or not glm:
        result.warn("no C++ compiler / glslc / glm package headers: the volume's sequence not measured")
        result.summary = "skipped (tools)"
        return
    rg = gf.regen(ctx)
    w_old = column_drift(lambda x, y: _off_old(x, y, 7))
    if w_old < 0.15:
        result.fail("the old hash no longer shows its column drift here (%.3f): the measurement is blind" % w_old)
        return
    rows = []
    for name in VARIANTS:
        text, err = gf.preprocess(glslc, rg, name)
        if text is None:
            result.fail(err)
            continue
        fn = gf.cut_with_callees(text, [HEAD])
        if fn is None:
            result.fail("%s: no %s to measure (the volume's per-cell sequence moved: update this check)" % (name, HEAD))
            continue
        rc, out = gf.build_run(cxx, glm, ctx.path("scripts/check/test_bs_volume_noise.cpp"), {"FN_FILE": gf.to_cpp(fn)})
        if rc is None or rc:
            result.fail("%s: the fixture does not %s:\n%s" % (name, "compile" if rc is None else "run", out[:3000]))
            continue
        vals = [float(v) for v in out.split()]
        if len(vals) != W * H:
            result.fail("%s: the fixture printed %d offsets (want %d)" % (name, len(vals), W * H))
            continue
        w_new = column_drift(lambda x, y: vals[y * W + x])
        rows.append("%s %.3f" % (name[6:-3], w_new))
        if w_new > 0.06:
            result.fail("%s: bsSeq's offsets drift down columns (RMS per-column mean step %.3f; white noise ~0.03, the "
                        "old hash %.3f): crawling column bars" % (name, w_new, w_old))
    if result.passed:
        result.summary = "per-column drift RMS: %s vs the old hash %.3f" % (", ".join(rows), w_old)
