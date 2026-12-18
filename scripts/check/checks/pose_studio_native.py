"""Pose Studio and Pose Creator are native windows only (#1669).

  * the classic floaters, their XUI and their widgets stay deleted, and nothing names them;
  * no classic sl_pose_* floater is registered again;
  * every control id a controller writes exists in its document, and the documents use no class
    name the kit already styles (a kit rule changed their layout once: .prow, .plist, .st, .dot).
"""
import os
import re

NAME = "pose-studio-native"
STAGE = "source"
DESCRIPTION = "Pose Studio / Pose Creator: native windows only (classic floater stays deleted); every controller id exists in its document (#1669)"
GUARDS = ("A classic Pose Studio floater coming back beside the native one; a control the controller writes "
          "that the document lost; kit class names restyling the windows.")

NV = "indra/newview/"
GONE = ("slfloaterposestudio.cpp", "slfloaterposestudio.h", "slfloaterposecreator.cpp", "slfloaterposecreator.h",
        "slposedialctrl.cpp", "slposedialctrl.h", "slposefigurectrl.cpp", "slposefigurectrl.h",
        "skins/default/xui/en/floater_sl_pose_studio.xml", "skins/default/xui/en/floater_sl_pose_creator.xml")
GONE_NAMES = ("SLFloaterPoseStudio", "SLFloaterPoseCreator", "SLPoseDialCtrl", "SLPoseFigureCtrl",
              "floater_sl_pose_studio.xml", "floater_sl_pose_creator.xml", "sl_pose_figure", "sl_pose_dial")
KIT_CLASSES = ("prow", "plist", "st", "dot")


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def run(ctx, result):
    for rel in GONE:
        if os.path.exists(ctx.path(NV + rel)):
            result.fail("%s is back: Pose Studio is native only (#1669)" % (NV + rel))
    for sub in ("indra/newview", "indra/llui"):
        root = ctx.path(sub)
        for dirpath, _, files in os.walk(root):
            for name in files:
                if not name.endswith((".cpp", ".h", ".xml", ".inc", ".txt")):
                    continue
                path = os.path.join(dirpath, name)
                with open(path, encoding="utf-8", errors="replace") as f:
                    text = f.read()
                for gone in GONE_NAMES:
                    if gone in text and not name.startswith("slpose"):
                        result.fail("%s still names %s (deleted with the classic Pose Studio)" % (os.path.relpath(path, ctx.path(".")), gone))

    reg = read(ctx, NV + "llviewerfloaterreg.cpp")
    if re.search(r'LLFloaterReg::add\("sl_pose_(studio|creator)"', reg):
        result.fail("llviewerfloaterreg.cpp: a classic sl_pose_* floater is registered again")

    docs = read(ctx, NV + "slposestudiodocs.h")
    studio_doc = re.search(r'kStudioRml = (.*?)\)rml";\n', docs, re.S)
    creator_doc = re.search(r'kCreatorRml = (.*?)\)rml";\n', docs, re.S)
    if not studio_doc or not creator_doc:
        result.fail("slposestudiodocs.h: the documents are not found")
        return
    setter = re.compile(r'\b(?:setText|setToggle|setEnabled|setVisible|setNum|setNumEnabled|setChoices|selectValue|setRows|setField|'
                        r'field|defineNum|selectedValue|setClass)\("([a-z0-9_]+)"')
    ids = 0
    for rel, doc in (("slposestudiopanel.cpp", studio_doc.group(1)), ("slposecreatorpanel.cpp", creator_doc.group(1))):
        src = read(ctx, NV + rel)
        for ident in sorted(set(setter.findall(src))):
            ids += 1
            if ident != "win" and 'id="%s"' % ident not in doc:
                result.fail("%s writes #%s, which its document does not have" % (rel, ident))
        for table in re.findall(r'\{ "([a-z0-9_]+)", "SL\w+"', src):
            if 'id="%s"' % table not in doc:
                result.fail("%s binds #%s to a setting; its document does not have it" % (rel, table))
    for cls in KIT_CLASSES:
        if re.search(r'class="(?:[^"]* )?%s(?: [^"]*)?"' % cls, docs) or re.search(r"\.%s[\s{.:,]" % cls, docs):
            result.fail("slposestudiodocs.h: .%s is a kit class (ssnewuikitstyle.cpp): name ours apart" % cls)
    result.summary = "classic gone, %d controller ids in their documents" % ids
