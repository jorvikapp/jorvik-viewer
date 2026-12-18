"""#1771 / #1785: an outfit change's COF writes wait their turn, and the COF snapshot never re-links what is
being taken off.

Covered elsewhere, not repeated here (both run the real bodies):
  appearance-mutation-source       the mutation wait queue past the service slots, promotion, cleanup's terminal
                                   callbacks (#1771) and isCOFLinkRemovalPending's bookkeeping (#1785);
  inventory-attachment-admission   an expired submitted attachment request releases its record, so the next
                                   request for the item is sent (#1785).
This check runs the rest (scripts/check/outfit_burst_admission_fixture.cpp.in):
  COF-SNAPSHOT  the real collection part of LLAppearanceMgr::updateCOF (getCOF() to the size check): a COF link
                whose immediate removal is queued is left out of every snapshot -- body parts, clothing,
                attachments, gestures -- on append and (body parts) on replace (#1785, RlvForceWear's remove +
                append in one frame re-attached the outfit being taken off);
  ARRIVED-LINK  the real LLAttachmentsMgr::linkRecentlyArrivedAttachments: a link the service refuses for now is
                not marked pending, stays in the arrived set and is offered again; a final refusal is reported
                (#1771: refused links were lost, leaving attachments without COF links).
And one constant: MAX_MUTATION_WAITING holds a large avatar's whole burst.
"""
import re
from pathlib import Path

from checks._admission_fixture import body, execute, header

NAME = "outfit-burst-admission"
STAGE = "source"
DESCRIPTION = ("the real COF snapshot leaves queued link removals out, and a refused attachment link is offered "
               "again; the mutation wait queue holds a large outfit")
GUARDS = ("#1771 (1.6.0 Beta 5): part of an outfit change's COF link burst refused and lost; #1785: an RLV "
          "force-wear's append slam re-linked the attachments it had just removed.")

# A large avatar: body parts, head, BOM layers, alphas, HUDs and attachments, each a link and an
# unlink, plus gestures. The wait queue must hold several of these at once.
MIN_WAITING = 1024


def fixture(root):
    root = Path(root)
    src = (root / "indra/newview/llappearancemgr.cpp").read_text()
    att = (root / "indra/newview/llattachmentsmgr.cpp").read_text()
    update = body(src, "void LLAppearanceMgr::updateCOF(LLInventoryModel::item_array_t& body_items_new")
    start = update.index("    const LLUUID cof = getCOF();")
    end = update.rindex("\n", 0, update.index("body_items.size() + wear_items.size()", start)) + 1
    batch = re.search(r"^const F32 COF_LINK_BATCH_TIME = [^;]+;", att, re.M)
    if not batch:
        raise ValueError("COF_LINK_BATCH_TIME not found in llattachmentsmgr.cpp")
    unit = (root / "scripts/check/outfit_burst_admission_fixture.cpp.in").read_text()
    for token, value in (("ADMISSION", header(root / "indra/llcommon/lladmission.h")),
                         ("COF_SNAPSHOT", update[start:end]),
                         ("BATCH_TIME", batch.group(0)),
                         ("LINK", body(att, "void LLAttachmentsMgr::linkRecentlyArrivedAttachments()"))):
        unit = unit.replace("@" + token + "@", value)
    return unit


def run(ctx, result):
    root = Path(ctx.root)
    match = re.search(r"static constexpr size_t MAX_MUTATION_WAITING = (\d+);",
                      (root / "indra/newview/llappearancemgr.h").read_text())
    waiting = int(match.group(1)) if match else None
    if waiting is None or waiting < MIN_WAITING:
        result.fail("MAX_MUTATION_WAITING is %s; a normal outfit change needs >= %d queued sources"
                    % (waiting, MIN_WAITING))
    try:
        unit = fixture(root)
    except (OSError, ValueError) as error:
        result.fail("cannot cut updateCOF / linkRecentlyArrivedAttachments out (renamed?): %s" % error)
        return
    # updateCOF's slice declares locals used only by the code after it (cof_objects).
    execute(ctx, result, unit, "outfit-burst", include=("-Wno-unused-variable", "-Wno-unused-but-set-variable"))
    if result.passed:
        result.summary = ("wait queue %s sources; real updateCOF snapshot drops queued removals (4 types, append and "
                          "replace); real arrived-link pass re-offers refused links" % waiting)
