"""Regression guard for Photo Studio (#1669): native in the new interface, the classic floater in the classic one.

Photo Studio is the new interface's own window (decision 31, ssnewuiphotostudio.cpp) while it runs (UIRenderer 2); the
classic interface keeps the classic floater (slfloaterphotostudio.cpp and its panels), frozen: no new features. This check keeps that split:
 - the classic floaters are registered under the old names, and the native windows of those names stand aside for
   them outside the new interface and inside its classic row's bypass (NativeWindow::wanted, ssRmlUiMode() == 2);
 - in the new interface, the names open its own window while the routing table routes it (ssnewuiwindowroute.h,
   tested by newui-route), and nothing else (the earlier native window was removed 2026-12-14).
"""
import re

NAME = "photo-studio-window"
STAGE = "source"
DESCRIPTION = "Photo Studio: native in the new interface, the classic floater in the classic one"
GUARDS = "One interface opening the other's Photo Studio."

NV = "indra/newview/"
CLASSIC_FILES = [NV + f for f in (
    "slfloaterphotostudio.cpp", "slpanelphotostudiosection.cpp", "slpanelphotostudioeffects.cpp", "slphotostudioscopes.cpp",
    "skins/default/xui/en/floater_photo_studio.xml", "skins/default/xui/en/floater_scopes.xml")]


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
        return f.read()


def exists(ctx, rel):
    try:
        open(ctx.path(rel)).close()
        return True
    except OSError:
        return False


def run(ctx, result):
    bad = []
    for rel in CLASSIC_FILES:
        if not exists(ctx, rel):
            bad.append("CLASSIC: %s is gone (the classic interface keeps the classic floater)" % rel)
    reg = read(ctx, NV + "llviewerfloaterreg.cpp")
    for name in ("photo_studio", "photo_studio_pane", "photo_studio_history", "scopes"):
        if not re.search(r'LLFloaterReg::add\("%s"' % name, reg):
            bad.append("CLASSIC: llviewerfloaterreg.cpp does not register the classic %s floater" % name)
        if not re.search(r'native\("%s",[^;]*, true\);' % name, reg):
            bad.append("ROUTE: the native %s window does not stand aside outside the new interface" % name)
    if "window.wanted = []() { return ssRmlUiMode() == 2 && !ssNewUIRouteState().bypass; };" not in reg:
        bad.append("ROUTE: the native Photo Studio windows are not limited to the new interface (ssRmlUiMode() == 2) outside "
                   "the classic row's bypass")
    if reg.count("if (ours()) ssNewUI") < 4 or "SLPhotoStudio::show" in reg:
        bad.append("ROUTE: the native Photo Studio names do not open the new interface's own window when it routes "
                   "(ssNewUIPhotoStudioRoutes, decision 31), or still fall back to the removed native one")
    # the marks over the world (stage 4): Compare's seam and the Scopes card are windows of the framework, opened by the
    # panel's toggles, never drawn into the photo
    scopes = read(ctx, NV + "ssnewuiphotoscopes.cpp")
    panel = read(ctx, NV + "ssnewuiphotostudiopanel.cpp")
    for kind in ("photo_scopes", "photo_seam"):
        if not re.search(r'constexpr char k%sKind\[\]\s*=\s*"%s";' % ("Scopes" if kind == "photo_scopes" else "Seam", kind), scopes):
            bad.append("MARKS: the %s window kind is not defined in ssnewuiphotoscopes.cpp" % kind)
    if "ssNewUIPhotoSeam(true)" not in panel or "ssNewUIPhotoSeam(false)" not in panel:
        bad.append("MARKS: Compare does not open and close the seam's window")
    if "ssNewUIPhotoScopes(" not in panel:
        bad.append("MARKS: the panel's Scopes toggle does not open the card")
    if "RenderReferenceWipePosition" not in scopes or "Still, " not in scopes:
        bad.append("MARKS: the seam window does not set the wipe position or label the still")
    if "#ffffff" not in scopes or "rgba(0,0,0" not in scopes:
        bad.append("MARKS: the seam is not fixed white with a dark edge (rule 10.5)")
    # the Effects tab (stage 5): the page's rows in the window's words
    docs = read(ctx, NV + "ssnewuiphotostudiodocs.h")
    for word in ("Did not compile", "Details", "Run effects"):
        if word not in docs and word not in panel:
            bad.append("EFFECTS: the Effects tab does not say '%s'" % word)
    if "SLPhotoStudioEffectsPage" not in panel:
        bad.append("EFFECTS: the Effects tab is not a view over the Effects page")
    # board 37d: the Sky tab's Lighting group, on the personal-lighting core camera mode's rail uses
    for need, why in (
        ('#include "sscameralightctl.h"', "Lighting is not on camera mode's personal-lighting core"),
        ("Id::Ambient, Id::BlueHorizon, Id::BlueDensity, Id::SunColour, Id::CloudColour, Id::Brightness, Id::SunAzimuth, Id::SunElevation",
         "Lighting's first rows are not the five swatches, Brightness, Sun azimuth and Sun elevation"),
        ('"Cloud cover"', "Lighting has no Cloud cover row"),
        ("Id::ProbeAmbiance, Id::SunScale, Id::GlowFocus, Id::GlowSize, Id::StarBrightness", "Lighting's More settings are missing"),
        ('g.name == "sec_haze"', "Haze horizon and Haze density are not in the Haze group"),
        ('"Photo Studio, Lighting"', "the swatches' color picker has no subject"),
        ("SSCameraLight::reset()", "Reset does not drop the personal lighting"),
        ("mLit = id", "the swatch's row is not lit while its picker is open"),
    ):
        if need not in panel:
            bad.append("LIGHTING: " + why)
    for b in bad:
        result.fail(b)
    result.summary = "classic floater in the classic interface, native in the new"
