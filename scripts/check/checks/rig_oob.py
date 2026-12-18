"""Shader / source guards for the rigged pre-skin's allocation-full paths (2026-11-07).

Each guard keeps a full or lagging buffer from reading or writing outside its bounds:
  RC-ROW-GUARD      clean_cull.comp: every per-instance rig_cache state write is inside the
                    row's bounds test (the rows lag the instance table after a refused grow).
  JOINT-ROW-GUARD   clean_draw_rigged.vert: a pelvis-local range is placed only by a joint-table
                    row that exists (deferred joint-table grow); otherwise the draw is clipped.
Removing a guard (or rewriting the guarded code without it) fails this check.
"""
import re

NAME = "rig-oob"
STAGE = "source"
DESCRIPTION = "rigged pre-skin bounds guards (rig_cache rows, joint rows)"
GUARDS = ("Rigged parts placed by memory past a lagging joint table / state buffer (device lost on Pascal, "
          "invalid GPU writes in the rigged pre-skin).")

CULL = "indra/vkclean/shaders/clean_cull.comp"
VERT = "indra/vkclean/shaders/clean_draw_rigged.vert"


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def run(ctx, result):
    cull = _strip_comments(open(ctx.path(CULL), encoding="utf-8").read())
    vert = _strip_comments(open(ctx.path(VERT), encoding="utf-8").read())
    bad = []

    # RC-ROW-GUARD: the state / source words cullOne writes for every rigged main-cull draw.
    if not re.search(r"const bool rc_row = cb \+ RC_WORDS <= uint\(rig_cache\.length\(\)\);\s*"
                     r"if \(rc_row\)\s*\{\s*rig_cache\[cb \+ 6u\] = 0u;\s*rig_cache\[cb \+ RC_SRC\] = src_base;",
                     cull):
        bad.append("RC-ROW-GUARD: clean_cull.comp's per-draw rig_cache state / RC_SRC writes are not inside "
                   "the row bounds test")
    # ... and the phase-2 drop's key invalidation.
    if not re.search(r"if \(rmode != 1u && cb \+ RC_WORDS <= uint\(rig_cache\.length\(\)\)\)\s*"
                     r"\{\s*rig_cache\[cb \+ 2u\] = 0xFFFFFFFFu;", cull):
        bad.append("RC-ROW-GUARD: clean_cull.comp's phase-2 drop invalidates the cache key without the row "
                   "bounds test")

    # JOINT-ROW-GUARD: every avatar_joints[slot] / prev_avatar_joints[slot] read in the rigged VS
    # follows a length test of slot against that table.
    for table in ("avatar_joints", "prev_avatar_joints"):
        for m in re.finditer(r"(?<![A-Za-z_])%s\[slot\]" % table, vert):
            before = vert[:m.start()]
            guard = re.search(r"slot (>=|<) uint\(%s\.length\(\)\)" % table, before)
            if not guard:
                line = vert.count("\n", 0, m.start()) + 1
                bad.append("JOINT-ROW-GUARD: clean_draw_rigged.vert reads %s[slot] (comment-stripped line ~%d) "
                           "without a %s.length() test" % (table, line, table))
    if not re.search(r"if \(slot >= uint\(avatar_joints\.length\(\)\)\)\s*\{\s*gl_Position = vec4\(0\.0, 0\.0, -2\.0, 1\.0\);"
                     r"\s*return;", vert):
        bad.append("JOINT-ROW-GUARD: a pelvis-local draw without its joint row is not clipped")

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = "2 guards present"
