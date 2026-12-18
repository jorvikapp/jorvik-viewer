"""Source guards for the bulk mesh uploader (2026-11-07): what stays pinned after the trim.

  QUIET          LLModelPreview::loadModel has no openFloater() (loading a model never shows or focuses the model
                 uploader).
  PHYS-COMBO     physicsComboIndex matches the uploader's physics_lod_combo: High..Lowest at 1..4 and Bounding Box
                 the item before From file (XUI order against the C++ mapping).
  PHYS-DROPDOWN  floater_mesh_bulk_upload.xml has physics_fallback_combo, bounding box first, with exactly the names
                 LLMeshBulk knows.
  RUN-MARKS-KEPT Starting a run (startAutoUpload, onConfirmUploadAll) never clears its models' mInRun marks between
                 marking them and advance(): beginProgress() used to call endProgress(), so "Upload all remaining"
                 found nothing and did nothing.
  UPLOAD-NOW     (L$ safety) uploadNow() has exactly its three call sites (upload-all fee answer, auto fee answer,
                 folder callback); a new call site may send a model twice.
"""
import re
import xml.etree.ElementTree as ET

NAME = "mesh-bulk-upload"
STAGE = "source"
DESCRIPTION = "bulk mesh upload: quiet loading, physics combo / dropdown agree with the code, runs keep their marks, uploadNow call sites"
GUARDS = ("the bulk mesh uploader opening the model uploader and stealing focus for every model, the physics "
          "fallback dropdown / combo drifting from the code, and auto-confirm uploads sent twice or stopping the run "
          "(2026-11-07).")

BATCH = "indra/newview/llfloatermeshbulkupload.cpp"
MP = "indra/newview/llmodelpreview.cpp"
BULK = "indra/newview/llmeshbulkupload.cpp"
BATCH_XUI = "indra/newview/skins/default/xui/en/floater_mesh_bulk_upload.xml"
FMP_XUI = "indra/newview/skins/default/xui/en/floater_model_preview.xml"


def _strip_comments(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r"//[^\n]*", "", text)


def _function(text, signature):
    """The body of the function whose definition starts with signature (brace matched)."""
    at = text.find(signature)
    if at < 0:
        return None
    start = text.index("{", at)
    depth = 0
    for i in range(start, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    return None


def _read(ctx, rel):
    return open(ctx.path(rel), encoding="utf-8").read()


def _check_quiet(mp, bad):
    lm = _function(mp, "void LLModelPreview::loadModel(")
    if lm is None:
        bad.append("QUIET: LLModelPreview::loadModel not found")
    elif "openFloater(" in lm:
        bad.append("QUIET: LLModelPreview::loadModel opens (and focuses) the uploader on every load")


def _check_physics(ctx, bulk, bad):
    names_m = re.search(r"PHYSICS_FALLBACK_NAMES\[PHYSICS_FALLBACK_COUNT\]\s*=\s*\{([^}]*)\}", bulk)
    names = re.findall(r'"([a-z_]+)"', names_m.group(1)) if names_m else []

    # PHYS-COMBO: the uploader's combo order
    items = []
    try:
        root = ET.parse(ctx.path(FMP_XUI)).getroot()
        for combo in root.iter("combo_box"):
            if combo.get("name") == "physics_lod_combo":
                items = [c.get("name") for c in combo if c.tag in ("combo_item", "combo_box.item")]
    except ET.ParseError as e:
        bad.append("PHYS-COMBO: floater_model_preview.xml does not parse: %s" % e)
    if not items:
        bad.append("PHYS-COMBO: physics_lod_combo not found in floater_model_preview.xml")
    else:
        expect = {1: "physics_high", 2: "physics_medium", 3: "physics_low", 4: "physics_lowest",
                  len(items) - 2: "physics_bounding_box", len(items) - 1: "load_from_file"}
        for index, name in expect.items():
            if index >= len(items) or items[index] != name:
                bad.append("PHYS-COMBO: physics_lod_combo item %d is %r, physicsComboIndex expects %r"
                           % (index, items[index] if index < len(items) else None, name))
    pci = _function(bulk, "S32 physicsComboIndex(") or ""
    for case, want in (("PHYSICS_BOUNDING_BOX", "combo_item_count - 2"), ("PHYSICS_LOWEST", "4"),
                       ("PHYSICS_LOW", "3"), ("PHYSICS_MEDIUM", "2")):
        m = re.search(r"case %s:\s*return ([^;]*);" % case, pci)
        if not m or want not in m.group(1):
            bad.append("PHYS-COMBO: physicsComboIndex maps %s to the wrong physics_lod_combo item" % case)

    # PHYS-DROPDOWN
    try:
        root = ET.parse(ctx.path(BATCH_XUI)).getroot()
    except ET.ParseError as e:
        bad.append("PHYS-DROPDOWN: floater_mesh_bulk_upload.xml does not parse: %s" % e)
        return
    combo = [c for c in root.iter("combo_box") if c.get("name") == "physics_fallback_combo"]
    if not combo:
        bad.append("PHYS-DROPDOWN: physics_fallback_combo is not in floater_mesh_bulk_upload.xml")
    else:
        values = [c.get("value") for c in combo[0] if c.tag in ("combo_item", "combo_box.item")]
        if not values or values[0] != "bounding_box":
            bad.append("PHYS-DROPDOWN: the physics fallback dropdown does not list bounding box first")
        if names and sorted(values) != sorted(names):
            bad.append("PHYS-DROPDOWN: dropdown values %s differ from LLMeshBulk's names %s" % (values, names))


def _check_auto(batch, bad):
    # RUN-MARKS-KEPT (2026-11-07 owner test: Auto-confirm "Upload all remaining" did nothing):
    # beginProgress() called endProgress(), which cleared the mInRun marks just set, so advance()
    # found no model and the run ended at once. Nothing a run's start calls between marking its
    # models and advance() may clear the marks.
    for starter in ("void LLFloaterMeshBulkUpload::startAutoUpload(", "void LLFloaterMeshBulkUpload::onConfirmUploadAll("):
        body = _function(batch, starter) or ""
        mark = body.rfind("mInRun = true")
        go = body.find("advance()", mark)
        if mark < 0 or go < 0:
            bad.append("RUN-MARKS-KEPT: %s) does not mark its models and then advance()" % starter)
            continue
        for callee in re.findall(r"\b([A-Za-z_]\w*)\(\)", body[mark:go]):
            if callee == "endProgress":
                bad.append("RUN-MARKS-KEPT: %s) ends the run (endProgress) after marking its models" % starter)
                continue
            callee_body = _function(batch, "LLFloaterMeshBulkUpload::%s(" % callee)
            if callee_body and ("endProgress(" in callee_body or "mInRun = false" in callee_body):
                bad.append("RUN-MARKS-KEPT: %s) calls %s(), which clears the run's marks before advance() "
                           "(the run finds nothing to upload)" % (starter, callee))
    bp = _function(batch, "void LLFloaterMeshBulkUpload::beginProgress(") or ""
    if "endProgress(" in bp or "mInRun = false" in bp:
        bad.append("RUN-MARKS-KEPT: beginProgress clears the run's marks")

    calls = len(re.findall(r"uploadNow\(\)", batch))
    if calls != 3:
        bad.append("AUTO-CONFIRM: uploadNow() is called %d times in the batch (expected 3: upload-all, auto, folder "
                   "callback); a new call site may send a model twice" % calls)


def run(ctx, result):
    batch = _strip_comments(_read(ctx, BATCH))
    mp = _strip_comments(_read(ctx, MP))
    bulk = _strip_comments(_read(ctx, BULK))
    bad = []

    _check_quiet(mp, bad)
    _check_physics(ctx, bulk, bad)
    _check_auto(batch, bad)

    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("loadModel never opens the uploader; physics combo / dropdown match the code; a run keeps its "
                          "marks; uploadNow() has its three call sites")
