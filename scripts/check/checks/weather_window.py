"""Regression guard for the Weather window (#783), native only (#1669).

The Weather window is a native RmlUi window in every UIRenderer mode (slweatherview.cpp, its document
slweatherdoc.h, hosted by ssnativewindows.cpp through the RmlUi host); its classic floater is gone. This
check keeps it that way:
 - the document: balanced, one data model, every {{variable}}, data-* expression and event callback bound
   (camera_rml's rules), counting the names the view binds from its tables (tg_*, sl_* / tx_*);
 - the classic floater stays deleted (class, XUI file, registration, drawlist entry, Floater.* calls);
 - no menu item or command names the deleted floater.
"""
import os
import re
from checks import camera_rml

NAME = "weather-window"
STAGE = "source"
DESCRIPTION = "the Weather window: classic floater stays deleted, its document bound (camera_rml rules), no entry point names the old floater"
GUARDS = "A classic Weather floater coming back, a document variable or event nothing binds, a menu item or command naming the deleted floater."

VIEW = "indra/newview/slweatherview.cpp"
DOC = "indra/newview/slweatherdoc.h"
NATIVE = "indra/newview/ssnativewindows.cpp"
MENU = "indra/newview/skins/default/xui/en/menu_viewer.xml"
COMMANDS = "indra/newview/app_settings/commands.xml"
FLOATERREG = "indra/newview/llviewerfloaterreg.cpp"
DRAWLIST = "indra/newview/ssrmluiclassic_drawlist.inc"
CMAKE = "indra/newview/CMakeLists.txt"

GONE_FILES = ["indra/newview/slfloaterweather.cpp", "indra/newview/slfloaterweather.h",
              "indra/newview/skins/default/xui/en/floater_sl_weather.xml"]


def read(ctx, rel):
    with open(ctx.path(rel), encoding="utf-8") as f:
        return f.read()


def run(ctx, result):
    problems = []
    try:
        view, doc, native = (read(ctx, p) for p in (VIEW, DOC, NATIVE))
        menu, commands, floaterreg = (read(ctx, p) for p in (MENU, COMMANDS, FLOATERREG))
        drawlist, cmake = read(ctx, DRAWLIST), read(ctx, CMAKE)
    except OSError as e:
        result.fail("cannot read: %s" % e)
        return

    # ---- the document ----
    toggles = re.findall(r'\{"(tg_\w+)", "(\w+)"\}', view)
    sliders = re.findall(r'\{"(\w+)", "(\w+)", [-0-9.]+f, [-0-9.]+f, [-0-9.]+f, \d+\}', view)
    if len(toggles) < 11 or len(sliders) < 12:
        problems.append("%s: the switch / slider tables were not found (%d switches, %d sliders)" % (VIEW, len(toggles), len(sliders)))
    table_names = {t for t, _ in toggles} | {"sl_" + n for n, _ in sliders} | {"tx_" + n for n, _ in sliders}
    for p in camera_rml.document_problems(ctx, VIEW, "kWeatherRml", DOC):
        m = re.match(r"unbound variable '(\w+)'", p)
        if m and m.group(1) in table_names:
            continue
        problems.append(p)
    # ---- the classic floater stays deleted ----
    for rel in GONE_FILES:
        if os.path.exists(ctx.path(rel)):
            problems.append("%s exists again: the Weather window is native only (#1669)" % rel)
    if "SLFloaterWeather" in floaterreg or "floater_sl_weather" in floaterreg or "slfloaterweather" in floaterreg:
        problems.append("%s registers the classic Weather floater again" % FLOATERREG)
    if '"SLFloaterWeather"' in drawlist:
        problems.append("%s lists SLFloaterWeather (regenerate it: scripts/ui/gen_rmlui_drawlist.py)" % DRAWLIST)
    if "slfloaterweather" in cmake:
        problems.append("%s builds slfloaterweather again" % CMAKE)

    # ---- no entry point opens the deleted floater ----
    if re.search(r'parameter="sl_weather"', menu):
        problems.append("%s: an item still opens the floater sl_weather (there is none)" % MENU)
    if "sl_weather" in commands:
        problems.append("%s still names the floater sl_weather" % COMMANDS)
    if re.search(r"openFloater[^;{]*\boverride\b", native + view):
        problems.append("openFloater is not virtual: never mark it override")

    for p in problems:
        result.fail(p)
    if not problems:
        result.summary = "classic floater stays deleted; document bound (%d switches, %d sliders)" % (len(toggles), len(sliders))
