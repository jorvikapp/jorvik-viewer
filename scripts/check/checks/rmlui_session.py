"""Regression guard: nothing the viewer registers with RmlUi outlives an RmlUi session.

A GPU-loss recovery (#1547) shuts the UI layer down (ssrmluihost.cpp Demo::shutdown -> close ->
Rml::Shutdown) and starts it again on the new device (Rml::Initialise). A DecoratorInstancer built
once per process (a function-local static) kept PropertyDefinitions holding raw pointers to the
first session's property parsers, which Rml::Shutdown deletes: the new interface's first document
("decorator: llimage(...)" in the bar) crashed in PropertyDefinition::ParseValue two seconds after a
successful recovery (mega-1106 d0c2c519d9, 2026-11-22). Rules:

  SESSION  instancers are registered only through ssrmlui::registerSessionDecorator (ssrmluisession.h):
           built after the Rml::Initialise it registers into, owned by an RmlUi plugin that frees them in
           that session's Rml::Shutdown. No Rml::Factory::Register*Instancer call elsewhere, and no static
           (function-local or namespace) instancer object or pointer, in indra/newview or indra/rmluilab.
A line that genuinely needs an exception can carry the comment  // rmlui-session-ok  with the reason.
The behaviour (three sessions, decorators parsed in each) is newui_session_checks
(ninja -C build-linux-x86_64 newui_session_checks && build-linux-x86_64/newview/newui_session_checks).
"""
import os
import re

NAME = "rmlui-session"
STAGE = "source"
DESCRIPTION = "RmlUi decorator instancers live for one RmlUi session (Initialise..Shutdown), never the process"
GUARDS = ("a process-lifetime RmlUi instancer parsing the next session's styles through freed property parsers "
          "(the crash after a GPU-loss recovery)")

SESSION_H = "indra/newview/ssrmluisession.h"
SCAN = ("indra/newview", "indra/rmluilab")
SKIP_DIRS = ("third_party", "app_settings", "skins", "character", "fonts", "icons")
DIRECT = re.compile(r"\bRml::Factory::Register\w*Instancer\s*\(")
STATIC_INSTANCER = re.compile(r"\bstatic\s+(?:const\s+)?(?:[\w:]+::)?\w*Instancer\b\s*[\*&]?\s*\w")
OPT_OUT = "rmlui-session-ok"


def run(ctx, result):
    scanned = 0
    session_h = os.path.normpath(ctx.path(SESSION_H))
    for top in SCAN:
        for base, dirs, files in os.walk(ctx.path(top)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for f in files:
                if not f.endswith((".cpp", ".h", ".inl")):
                    continue
                path = os.path.join(base, f)
                if os.path.normpath(path) == session_h:
                    continue
                scanned += 1
                with open(path, encoding="utf-8", errors="replace") as fh:
                    lines = fh.read().splitlines()
                for n, line in enumerate(lines, 1):
                    code = line.split("//", 1)[0]
                    if OPT_OUT in line:
                        continue
                    if DIRECT.search(code):
                        result.fail("%s:%d registers an RmlUi instancer directly; use ssrmlui::registerSessionDecorator "
                                    "(ssrmluisession.h): it must not outlive Rml::Shutdown" % (ctx.relative(path), n))
                    if STATIC_INSTANCER.search(code):
                        result.fail("%s:%d a static RmlUi instancer lives for the process; Rml::Shutdown frees the "
                                    "parsers it holds (register it per session: ssrmluisession.h)" % (ctx.relative(path), n))

    result.summary = "%d files scanned; no process-lifetime instancers" % scanned
