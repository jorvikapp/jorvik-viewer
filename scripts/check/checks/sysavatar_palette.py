"""Regression guard for #1131: system (non-mesh) avatar bodies never rendered on Vulkan.

LLCleanSysAvatar keeps ONE global skin palette for every avatar's system body, recorded from each
part's joint render data (LL's LLAvatarJointMesh::setupJoint order). setupJoint puts an ANCESTOR entry
in front of a skin joint whose parent isn't the previous entry, and for the upper body, lower body and
skirt the first one is mRoot (mPelvis' parent) -- which is no row of the avatar's joint table
(av->getJoint: mSkeleton starts at mPelvis). buildSkin failed the WHOLE skin on any entry it could not
resolve, so once a body part had been captured no avatar's system body (not even eyes or hair) drew.

The rule: an unused palette entry never fails the skin. Only an entry a drawn part's vertex weights
(or a drawn rigid part) reference has to resolve -- else no skin, never a wrong pose -- and it resolves
from that part's own mesh; any other unresolvable entry gets row 0 with an identity (it skins nothing).
The skin is rebuilt when the drawn (part, LOD) set changes (a detached BOM body un-hides parts).

Checked: the shipped meshes' weights (no vertex of a mesh whose first entry is mRoot references entry 0), the data
fact the rule relies on.
"""
import struct

NAME = "sysavatar-palette"
STAGE = "source"
DESCRIPTION = "system avatar body: no shipped vertex weight references the mRoot palette entry (#1131)"
GUARDS = ("Every system avatar body (and its eyes / hair) not drawn at all because a shipped mesh's vertex now "
          "references the mRoot palette entry, which has no skeleton row.")

MESHES = ("avatar_upper_body", "avatar_lower_body", "avatar_skirt")


def _weights(path):
    """Vertex weights of a Linden Binary Mesh (LLPolyMeshSharedData::loadMesh layout)."""
    with open(path, "rb") as f:
        d = f.read()
    if not d.startswith(b"Linden Binary Mesh 1.0"):
        return None
    has_weights, has_detail = d[24], d[25]
    o = 24 + 2 + 12 + 12 + 1 + 12
    nv = struct.unpack_from("<H", d, o)[0]
    o += 2 + nv * 12 * 3 + nv * 8 + (nv * 8 if has_detail else 0)
    if not has_weights:
        return []
    return struct.unpack_from("<%df" % nv, d, o)


def run(ctx, result):
    bad = []

    # The data fact the stand-in relies on: no shipped body / skirt vertex references entry 0 (mRoot).
    for m in MESHES:
        try:
            w = _weights(ctx.path("indra/newview/character/%s.llm" % m))
        except (OSError, struct.error) as e:
            bad.append("%s.llm: unreadable (%s)" % (m, e))
            continue
        if not w:
            bad.append("%s.llm: no weights parsed (format changed?)" % m)
        elif min(w) < 1.0:
            bad.append("%s.llm: a vertex weight < 1.0 references jrd entry 0 (mRoot): the body now needs an "
                       "mRoot row (its skin will fail, see the 'no system body skin' log line)" % m)

    if bad:
        result.fail("\n".join(bad))
        return
    result.summary = "no shipped body / skirt vertex references jrd entry 0 (mRoot)"
