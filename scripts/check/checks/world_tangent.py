"""Regression guard for #994: normal-mapped meshes shaded with a step at every UV island seam.

A 12-sided mesh column and its base rings (one shared atlas, PBR, identity transform) showed a hard shading
step at every edge between sides with the normal map on, and smooth vertex normals with it off. The world
tangent was mat3(M) * tangent (the POSITION transform). LL transforms the tangent like the normal
(pbropaqueV / materialV / bumpV: normal_matrix * tangent) and stores mesh tangents in that convention
(LLVolumeFace::cacheOptimize: MikkTSpace in the authored frame, then scaled by mNormalizedScale like the
normals), so mat3(M) scaled every off-axis tangent by scale^2 per axis: on a tall column an atlas island
rotated a few degrees came out tens of degrees off, each island differently -- the normal map's frame turned
per island.
Math check: for LL-convention tangents (authored T scaled by the normalized scale, normalized) the helper's
    formula gives the authored direction back under non-uniform, rotated and mirrored object transforms,
    where the position transform does not.
"""
import math

NAME = "world-tangent"
STAGE = "source"
DESCRIPTION = "World tangent math: the normal-matrix formula returns the authored tangent under any transform (#994)"
GUARDS = ("#994: normal-mapped meshes with a hard shading step at every UV island / side edge (tangent "
          "through the position transform instead of the normal matrix).")


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def _dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _norm(v):
    l = math.sqrt(_dot(v, v))
    return (v[0] / l, v[1] / l, v[2] / l)


def _mul(cols, v):
    """A column-major 3x3 (list of 3 columns) times v, as GLSL mat3 * vec3."""
    return tuple(cols[0][i] * v[0] + cols[1][i] * v[1] + cols[2][i] * v[2] for i in range(3))


def _world_tangent(cols, t):
    """cleanWorldTangent's direction: sign(det) * cofactor(M3) * t."""
    det = _dot(cols[0], _cross(cols[1], cols[2]))
    cof = (_cross(cols[1], cols[2]), _cross(cols[2], cols[0]), _cross(cols[0], cols[1]))
    w = _mul(cof, t)
    s = -1.0 if det < 0.0 else 1.0
    return _norm((s * w[0], s * w[1], s * w[2]))


def _rot_z(a):
    c, s = math.cos(a), math.sin(a)
    return ((c, s, 0.0), (-s, c, 0.0), (0.0, 0.0, 1.0))


def _compose(a, b):
    """a * b for column-major 3x3s."""
    return tuple(_mul(a, b[i]) for i in range(3))


def _angle(a, b):
    return math.degrees(math.acos(max(-1.0, min(1.0, _dot(_norm(a), _norm(b))))))


def _math():
    errs = []
    # authored frame: a column side facing +y, island tangents rotated 0..80 deg in the side plane (x, z)
    for scale in ((0.6, 0.6, 4.0), (2.0, 2.0, 0.3), (1.0, 3.0, 0.5)):
        for obj_rot in (0.0, 0.7):
            for mirror in (1.0, -1.0):
                S = ((scale[0] * mirror, 0.0, 0.0), (0.0, scale[1], 0.0), (0.0, 0.0, scale[2]))
                M = _compose(_rot_z(obj_rot), S)
                for deg in (0, 5, 10, 30, 60, 80):
                    a = math.radians(deg)
                    authored = (math.cos(a), 0.0, math.sin(a))
                    # LL's stored tangent: authored * mNormalizedScale, normalized (cacheOptimize)
                    stored = _norm(tuple(authored[i] * scale[i] for i in range(3)))
                    # the authored tangent placed in the world: the authored geometry is the stored
                    # (normalized) geometry under M, i.e. authored geometry under M * diag(1/scale)
                    want = _mul(M, tuple(authored[i] / scale[i] for i in range(3)))
                    got = _world_tangent(M, stored)
                    if _angle(got, want) > 1e-4:
                        errs.append("scale %s rot %.1f mirror %g island %d deg: normal-matrix tangent %.4f deg off"
                                    % (scale, obj_rot, mirror, deg, _angle(got, want)))
    # and the position transform is what it guards against: 10 deg island on the tall column
    a = math.radians(10.0)
    scale = (0.6, 0.6, 4.0)
    S = ((scale[0], 0.0, 0.0), (0.0, scale[1], 0.0), (0.0, 0.0, scale[2]))
    stored = _norm((math.cos(a) * scale[0], 0.0, math.sin(a) * scale[2]))
    pos_t = _mul(S, stored)
    want = (math.cos(a), 0.0, math.sin(a))
    if _angle(pos_t, want) < 20.0:
        errs.append("fixture lost its point: the position transform is only %.1f deg off" % _angle(pos_t, want))
    return errs


def run(ctx, result):
    missing = []
    missing += _math()
    if missing:
        result.fail("\n".join(missing))
        return
    result.summary = "world tangent math: the authored tangent under non-uniform / mirrored transforms, LL conventions"
