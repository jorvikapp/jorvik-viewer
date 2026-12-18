"""One way to write a window (#703, window framework stage 2b, design 5.3).

A converted window keeps what its document binds in a view struct in its own RmlUi-only header and its document sends one
event.
"""
import re
from checks import _newui

NAME = "newui-views"
STAGE = "source"
DESCRIPTION = ("Converted windows: every event a document sends has a handler in its controller (and the reverse); no "
               "view header includes a viewer header")
GUARDS = ("A mistyped or stale event name that fails silently at run time; one event name handled twice (the last wins); a "
          "view header reaching into the viewer.")

DOCS = _newui.DOCS

# name, view header, namespace, event, document constant, model, controller, the controller's class[, the documents'
# header when not ssnewuiwindowdocs.h]
WINDOWS = [
    ("People", "indra/newview/ssnewuipeopleview.h", "sspeople", "plev", "kPeopleRml", "people",
     "indra/newview/ssnewuipeople.cpp", "PeopleWindow"),
    ("Inventory", "indra/newview/ssnewuiinventoryview.h", "ssinv", "inev", "kInventoryRml", "inv",
     "indra/newview/ssnewuiinventory.cpp", "InventoryWindow"),
    ("Appearance", "indra/newview/ssnewuioutfitsview.h", "ssoutfits", "ofev", "kOutfitsRml", "outfits",
     "indra/newview/ssnewuioutfits.cpp", "OutfitsWindow"),
    ("Edit outfit", "indra/newview/ssnewuioutfitsview.h", "ssoutfits", "oeev", "kOutfitEditorRml", "outfitedit",
     "indra/newview/ssnewuioutfits.cpp", "OutfitEditorWindow"),
    ("Conversations", "indra/newview/ssnewuichatview.h", "sschat", "chev", "kChatRml", "chat",
     "indra/newview/ssnewuichat.cpp", "ChatWindow"),
    ("Profile", "indra/newview/ssnewuiprofileview.h", "ssprofile", "pev", "kProfileRml", "profile",
     "indra/newview/ssnewuiprofile.cpp", "ProfileWindow", "indra/newview/ssnewuiprofiledocs.h"),
    ("Animation", "indra/newview/ssnewuipreviewview.h", "sspreview", "pvev", "kAnimRml", "anim",
     "indra/newview/ssnewuipreviews.cpp", "AnimWindow", "indra/newview/ssnewuipreviewdocs.h"),
    ("Sound", "indra/newview/ssnewuipreviewview.h", "sspreview", "pvev", "kSoundRml", "sound",
     "indra/newview/ssnewuipreviews.cpp", "SoundWindow", "indra/newview/ssnewuipreviewdocs.h"),
    ("Gesture", "indra/newview/ssnewuipreviewview.h", "sspreview", "pvev", "kGestureRml", "gesture",
     "indra/newview/ssnewuipreviews.cpp", "GestureWindow", "indra/newview/ssnewuipreviewdocs.h"),
    ("Image", "indra/newview/ssnewuiimagepreviewview.h", "ssimage", "ipev", "kImagePreviewRml", "imgprev",
     "indra/newview/ssnewuiimagepreview.cpp", "ImageWindow", "indra/newview/ssnewuiimagepreviewdocs.h"),
    ("Group", "indra/newview/ssnewuigroupview.h", "ssgroupv", "grev", "kGroupRml", "group",
     "indra/newview/ssnewuigroup.cpp", "GroupWindow", "indra/newview/ssnewuigroupdocs.h"),
    ("Script", "indra/newview/ssnewuiscriptview.h", "ssscriptv", "pvev", "kScriptRml", "script",
     "indra/newview/ssnewuiscript.cpp", "ScriptWindow", "indra/newview/ssnewuiscriptview.h"),
    ("Notecard", "indra/newview/ssnewuinotecardview.h", "ssnotecardv", "pvev", "kNotecardRml", "notecard",
     "indra/newview/ssnewuinotecard.cpp", "NotecardWindow", "indra/newview/ssnewuinotecardview.h"),
    ("About this place", "indra/newview/ssnewuilandview.h", "sslandv", "lev", "kLandRml", "land",
     "indra/newview/ssnewuiland.cpp", "LandWindow", "indra/newview/ssnewuilanddocs.h"),
    ("Upload", "indra/newview/ssnewuiuploadview.h", "ssuploadv", "upev", "kUploadRml", "upload",
     "indra/newview/ssnewuiupload.cpp", "UploadWindow", "indra/newview/ssnewuiuploaddocs.h"),
    ("Model", "indra/newview/ssnewuimodelview.h", "ssmodelv", "mev", "kModelRml", "model",
     "indra/newview/ssnewuimodel.cpp", "ModelWindow", "indra/newview/ssnewuimodeldocs.h"),
    ("Chat history", "indra/newview/ssnewuihistoryview.h", "sshistv", "hev", "kHistoryRml", "hist",
     "indra/newview/ssnewuihistory.cpp", "HistoryWindow", "indra/newview/ssnewuihistorydocs.h"),
    ("Edit", "indra/newview/ssnewuieditview.h", "ssedit", "edev", "kEditRml", "edit",
     "indra/newview/ssnewuiedit.cpp", "EditWindow", "indra/newview/ssnewuieditdocs.h"),
    ("Land", "indra/newview/ssnewuilandtoolsview.h", "sslandtools", "ltev", "kLandToolsRml", "landtools",
     "indra/newview/ssnewuilandtools.cpp", "LandToolsWindow", "indra/newview/ssnewuilandtoolsdocs.h"),
    ("Texture picker", "indra/newview/ssnewuitexpickerview.h", "sstexpickv", "tpev", "kTexPickerRml", "texpick",
     "indra/newview/ssnewuitexpicker.cpp", "TexPickWindow", "indra/newview/ssnewuitexpickerdocs.h"),
    ("Color picker", "indra/newview/ssnewuicolorpickerview.h", "sscolorv", "cpev", "kColorPickerRml", "colorpick",
     "indra/newview/ssnewuicolorpicker.cpp", "ColorPickWindow", "indra/newview/ssnewuicolorpickerdocs.h"),
    ("Properties", "indra/newview/ssnewuiitempropsview.h", "ssipropsv", "itev", "kItemPropsRml", "iprops",
     "indra/newview/ssnewuiitemprops.cpp", "ItemPropsWindow", "indra/newview/ssnewuiitempropsdocs.h"),
    ("Photo Studio", "indra/newview/ssnewuiphotostudioview.h", "ssphotov", "psev", "kPhotoStudioPanelRml+kPhotoStudioWindowTop", "photostudio",
     "indra/newview/ssnewuiphotostudiopanel.cpp", "PhotoStudioPanel", "indra/newview/ssnewuiphotostudiodocs.h"),
]


# ss headers that reach into the viewer (not allowed in a view header)
VIEWER_SIDE = ("ssnewuiwindow.h", "ssnewuiperson.h", "ssnewuiavatar.h", "ssnewuimenus.h", "ssnewui.h")


def window_rules(ctx, w):
    name, header, ns, ev, const, model, ctrl, cls = w[:8]
    docs = w[8] if len(w) > 8 else DOCS
    bad = []
    view = _newui.code(_newui.read(ctx, header))
    if not view:
        return ["%s VIEW: %s is missing" % (name, header)]
    for inc in re.findall(r"#include\s+[\"<]([^\">]+)[\">]", view):
        if not (inc.startswith("RmlUi/") or "." not in inc or re.fullmatch(r"ssnewui\w+\.h", inc)):
            bad.append("%s VIEW: %s includes %s (RmlUi, std and std-only rules headers only)" % (name, header, inc))
        elif inc in VIEWER_SIDE:
            bad.append("%s VIEW: %s includes the viewer side (%s)" % (name, header, inc))
    # (a document assembled from several constants names them joined by "+": Photo Studio's window header
    #  carries the Sky frozen / Focus locked pills, its panel the rest)
    src = _newui.read(ctx, docs)
    parts = [_newui.rml(src, c) for c in const.split("+")]
    if not all(parts):
        bad.append("%s DOC: %s not found" % (name, const))
        return bad
    rml = "\n".join(parts)
    code = _newui.code(_newui.read(ctx, ctrl))
    sent, handled = _newui.sent_events(rml, ev), _newui.handled_events(_newui.class_body(code, cls))
    for n in sorted(sent - handled):
        bad.append("%s EVENTS: the document sends %s('%s'), which %s does not handle" % (name, ev, n, cls))
    for n in sorted(handled - sent):
        bad.append("%s EVENTS: %s handles '%s', which the document never sends" % (name, cls, n))
    # one name, one handler: a second on()/onLeft() of a name replaces the first (Edit's Create shapes once lost
    # their clicks to the Shape fields' "shape")
    names = re.findall(r'mEvents\.on(?:Left)?\(\s*"([^"]+)"', _newui.class_body(code, cls))
    for n in sorted({x for x in names if names.count(x) > 1}):
        bad.append("%s EVENTS: %s registers '%s' %d times; the last replaces the others" % (name, cls, n, names.count(n)))
    return bad


def run(ctx, result):
    bad = []
    for w in WINDOWS:
        bad += window_rules(ctx, w)
    # RmlUi refuses to bind its reserved names (a data-for's "it" / "it_index", an array's "size"): the binding fails and
    # with it the window's model, so the window never opens (Ctrl+5's Land window, 2026-12-13)
    import glob, os, re
    root = getattr(ctx, "root", None) or os.getcwd()
    for f in sorted(glob.glob(os.path.join(root, "indra", "newview", "ss*.h")) + glob.glob(os.path.join(root, "indra", "newview", "ss*.cpp"))):
        with open(f, encoding="utf-8", errors="replace") as fh:
            for n, line in enumerate(fh, 1):
                if re.search(r'\bBind\(\s*"(it|it_index|size)"', line):
                    bad.append("RESERVED: %s:%d binds an RmlUi reserved name; the model fails and the window never opens" % (os.path.basename(f), n))
    for x in bad:
        result.fail(x)
    if not bad:
        result.summary = "%s: every sent event has a handler, no viewer include in a view header" % ", ".join(w[0] for w in WINDOWS)
