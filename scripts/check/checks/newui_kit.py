"""The new interface's documents draw from the kit, and its tool grid runs real commands (#703).

Documents (indra/newview/ssnewuidocs.h, the windows' ssnewuiwindowdocs.h, and camera mode's kCameraRml): no colour, font-family or
font-size literals (the kit's tokens and classes carry them, so a theme or a classic skin is one
table); every $token resolves in both themes; every <ic name="..."/> template is one the kit has;
markup balanced, one data model around everything, every {{variable}} and event callback bound
by its controller (as camera-rml checks camera mode).
A style bound to a string member never applies an empty value ('decorator: ;' in the log): the member
is declared with a non-empty default ('none'), and the markup never tests it against ''. Every drawn image
(llimage(...)) resolves to a texture of textures.xml with a shipped vector, and no data event callback uses a
name RmlUi reserves (ev, it, it_index).

Tool grid (ssnewuitools.cpp): every command in app_settings/commands.xml has its icon in
textures.xml and its functions registered in the source; the default toolbars name only commands
that exist (the grid shows the person's toolbars).
"""
import html
import os
import re
from . import camera_rml

NAME = "newui-kit"
STAGE = "source"
DESCRIPTION = "new interface documents use the kit (tokens, classes, icon templates); the tool grid's commands are valid"
GUARDS = "Hardcoded colours and fonts in new-interface documents (a theme or skin cannot reach them); dead tool grid buttons."

DOCS = "indra/newview/ssnewuidocs.h"
WINDOW_DOCS = "indra/newview/ssnewuiwindowdocs.h"
# The window framework binds "title" and "active" on every window's model (ssnewuiwindow.h), and the parts' variables (ssnewuipartsbind.h).
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
MORE_DOCS = ("indra/newview/ssnewuistatusdocs.h", "indra/newview/ssnewuiprofiledocs.h", "indra/newview/ssnewuistreamdocs.h",
             "indra/newview/ssnewuiconfirmdocs.h",
             "indra/newview/ssnewuiworldmenudocs.h",
             "indra/newview/ssnewuipersondocs.h",
             "indra/newview/ssnewuipreviewdocs.h",
             "indra/newview/ssnewuilogindocs.h",
             "indra/newview/ssnewuiimagepreviewdocs.h",
             "indra/newview/ssnewuilayereditdocs.h")  # documents kept in headers of their own
KIT = "indra/newview/ssnewuikitstyle.cpp"
CAMERA = "indra/newview/sscameraview.cpp"
# Data model -> the controller that binds it (a converted window: its view header, stage 2b).
CONTROLLERS = {"bar": "indra/newview/ssnewui.cpp", "palette": "indra/newview/ssnewui.cpp",
               "tools": "indra/newview/ssnewuitools.cpp", "chat": "indra/newview/ssnewuichatview.h",
               "people": "indra/newview/ssnewuipeopleview.h", "prefs": "indra/newview/ssnewuiprefs.cpp", "inv": "indra/newview/ssnewuiinventoryview.h",
               "metricMonitor": "indra/newview/ssnewuimetricsexplorer.cpp", "status": "indra/newview/ssnewuistatus.cpp", "smenu": "indra/newview/ssnewuimenus.cpp",
               "notices": "indra/newview/ssnewuinotices.cpp", "dock": "indra/newview/ssnewuiwindow.cpp",
               "profile": "indra/newview/ssnewuiprofileview.h", "stream": "indra/newview/ssnewuistream.cpp",
               "confirm": "indra/newview/ssnewuiconfirm.cpp",
               "worldmenu": "indra/newview/ssnewuiworldmenu.cpp",
               "spop": "indra/newview/ssnewuistatuspopover.cpp",
               "outfits": "indra/newview/ssnewuioutfitsview.h", "outfitedit": "indra/newview/ssnewuioutfitsview.h",
               "person": "indra/newview/ssnewuiperson.cpp",
               # the item previews (board r6): their models bind in ssnewuipreviewview.h
               "anim": "indra/newview/ssnewuipreviewview.h", "sound": "indra/newview/ssnewuipreviewview.h",
               "gesture": "indra/newview/ssnewuipreviewview.h",
               "login": "indra/newview/ssnewuilogincard.cpp",
               "imgprev": "indra/newview/ssnewuiimagepreviewview.h",
               "layeredit": "indra/newview/ssnewuilayeredit.cpp"}
WINDOW_MODELS = {"chat", "people", "inv", "prefs", "metricMonitor", "profile", "outfits", "outfitedit", "anim", "sound", "gesture", "imgprev", "layeredit"}
# The place field (task 22) binds into the bar's model from its own controller.
PLACE_CONTROLLER = "indra/newview/ssnewuiplace.cpp"
COMMANDS = "indra/newview/app_settings/commands.xml"
TOOLBARS = "indra/newview/app_settings/toolbars.xml"
TEXTURES = "indra/newview/skins/default/textures/textures.xml"
SOURCE_DIRS = ("indra/newview", "indra/llui")

COLOUR = re.compile(r"#[0-9a-fA-F]{3,8}\b|\b(?:rgba?|hsla?)\s*\(")


def read(ctx, path):
    with open(ctx.path(path), encoding="utf-8") as f:
        return f.read()


def strip_comments(css):
    return re.sub(r"/\*.*?\*/", "", css, flags=re.S)


def literal_problems(name, rml):
    """Colour / font literals in a document's style, inline styles and data-style bindings."""
    problems = []
    style = "".join(re.findall(r"<style>(.*?)</style>", rml, flags=re.S))
    for sel, body in re.findall(r"([^{}]+)\{([^}]*)\}", strip_comments(style)):
        sel = " ".join(sel.split())
        if COLOUR.search(body):
            problems.append("%s: colour literal in '%s' (use a kit token)" % (name, sel))
        if re.search(r"font-family\s*:", body):
            problems.append("%s: font-family in '%s' (the kit sets the faces)" % (name, sel))
        for value in re.findall(r"font-size\s*:\s*([^;]+)", body):
            if not value.strip().startswith("$"):
                problems.append("%s: font-size %s in '%s' (use $fontCaption / $fontBody / $fontTitle / $fontDisplay)"
                                % (name, value.strip(), sel))
    body = rml[rml.find("<body"):] if "<body" in rml else ""
    for attr in re.findall(r'\s(?:style|data-style-[\w-]+)="([^"]*)"', body):
        if COLOUR.search(attr) or "font-family" in attr or re.search(r"font-size\s*:\s*\d", attr):
            problems.append("%s: colour or font literal in markup: %r" % (name, attr[:60]))
    return problems


def click_focus_problems(name, rml, kit_sheet=""):
    """A clickable element (data-event-click) never carries a class whose rule sets 'focus: none'.

    RmlUi sends the click to the element a press focused (Context::ProcessMouseButtonUp clicks the
    nearest ancestor whose focus is not none): on such an element its own click never runs (in-game:
    a request's Yes / No / Block in the chat log did nothing)."""
    problems = []
    style = strip_comments("".join(re.findall(r"<style>(.*?)</style>", rml, flags=re.S)) + kit_sheet)
    unfocused, body_unfocused = set(), False
    for sel, body in re.findall(r"([^{}]+)\{([^}]*)\}", style):
        if re.search(r"(?:^|[;\s])focus\s*:\s*none", body):
            # (a document whose body takes no focus clicks nothing at all: RmlUi finds no element to click)
            body_unfocused |= any(one.split() == ["body"] for one in sel.split(","))
            for one in sel.split(","):
                last = one.split()[-1] if one.split() else ""
                unfocused |= set(re.findall(r"\.([\w-]+)", last.split(":")[0]))
    body = rml[rml.find("<body"):] if "<body" in rml else ""
    if body_unfocused and "data-event-click=" in body:
        problems.append("%s: its body sets 'focus: none', so none of its data-event-click runs (RmlUi clicks only within a "
                        "document that takes focus; keep it under the others with a z-index instead)" % name)
    for tag in re.findall(r"<[a-z][^>]*\sdata-event-click=\"[^\"]*\"[^>]*>", body):
        classes = set(re.search(r'\sclass="([^"]*)"', tag).group(1).split()) if re.search(r'\sclass="', tag) else set()
        for cls in sorted(classes & unfocused):
            problems.append("%s: .%s sets 'focus: none' on a clickable element (RmlUi clicks the nearest focusable "
                            "ancestor, so its data-event-click never runs; keep it out of the tab order with tab-index: none)"
                            % (name, cls))
    return problems


def theme_tokens(kit):
    """Token names of the light and the dark table (the common push_backs belong to both)."""
    m = re.search(r"SSNewUIKit::Tokens SSNewUIKit::tokens\(.*?\n\}", kit, flags=re.S)
    body = m.group(0) if m else ""
    light = re.search(r"if \(theme == Theme::Light\)(.*?)else", body, flags=re.S)
    dark = re.search(r"\belse\b(.*?);\s*\n\s*t\.push_back", body, flags=re.S)
    common = set(re.findall(r'push_back\(\{\s*"(\w+)"', body))
    names = lambda block: set(re.findall(r'\{\s*"(\w+)",', block.group(1))) if block else set()
    return names(light) | common, names(dark) | common


def token_problems(where, text, tokens):
    """Every $name resolves: the longest token that prefixes it, then nothing or a 2-digit alpha."""
    problems = []
    ordered = sorted(tokens, key=len, reverse=True)
    for ref in set(re.findall(r"\$([A-Za-z]\w*)", text)):
        hit = next((t for t in ordered if ref.startswith(t)), None)
        rest = ref[len(hit):] if hit else None
        if hit is None or (rest and not re.fullmatch(r"[0-9a-fA-F]{2}", rest)):
            problems.append("%s: $%s is no kit token" % (where, ref))
    return problems


def bound_string_default(src, expr, body=""):
    """The default a style-bound std::string member is declared with in its controller: the literal
    ("" for none or an empty one), or None when its declaration is not found there.

    'r.deco' is a member of the struct registered under "deco" (RegisterMember("deco", &Row::deco)),
    the struct of the array 'r' iterates when the markup and the controller say which (data-for="r : rows",
    Bind("rows", &s->rows), std::vector<Row> rows); 'pic' the member bound under "pic" (Bind("pic", &s->pic))."""
    if "." in expr:
        alias, member = expr.split(".")[0], expr.split(".")[-1]
        owners = re.findall(r'RegisterMember\(\s*"%s"\s*,\s*&(\w+)::(\w+)\s*\)' % re.escape(member), src)
        array = re.search(r'data-for="\s*%s\s*:\s*(\w+)\s*"' % re.escape(alias), body)
        bound = array and re.search(r'\.Bind\(\s*"%s"\s*,\s*&\w+(?:->|\.)(\w+)\s*\)' % re.escape(array.group(1)), src)
        # (the nearest declaration before the Bind: controllers concatenated here may reuse a member name)
        vectors = list(re.finditer(r"std::vector<\s*(\w+)\s*>\s+(?:\w+\s*,\s*)*%s\b" % re.escape(bound.group(1)),
                                   src[:bound.start()])) if bound else []
        vector = vectors[-1] if vectors else None
        if vector and any(struct == vector.group(1) for struct, _ in owners):
            owners = [o for o in owners if o[0] == vector.group(1)]
        scopes = []
        for struct, field in owners:
            m = re.search(r"\bstruct\s+%s\b[^;{]*\{" % re.escape(struct), src)
            if not m:
                continue
            depth, i = 1, m.end()
            while i < len(src) and depth:
                depth += {"{": 1, "}": -1}.get(src[i], 0)
                i += 1
            scopes.append((field, src[m.end():i]))
    else:
        bound = re.search(r'\.Bind\(\s*"%s"\s*,\s*&\w+(?:->|\.)(\w+)\s*\)' % re.escape(expr), src)
        scopes = [(bound.group(1), src)] if bound else []
    found = None
    for field, text in scopes:
        for decl in re.findall(r"\bstd::string\b([^;(){}]*);", text):
            for part in decl.split(","):
                m = re.match(r'\s*(\w+)\s*(?:=\s*"([^"]*)"|\{\s*"([^"]*)"\s*\})?\s*$', part)
                if m and m.group(1) == field:
                    value = m.group(2) or m.group(3) or ""
                    if not value:
                        return ""
                    found = value
    return found


def markup_problems(ctx, name, rml, model):
    """camera-rml's markup checks for a document whose model `model` its controller binds."""
    problems = []
    body = rml[rml.find("<body"):] if "<body" in rml else rml
    flex = camera_rml.flex_selectors(rml)
    kit_sheet = re.search(r'kKit = R"rcss\((.*?)\)rcss"', read(ctx, KIT), flags=re.S)
    if kit_sheet:
        flex |= camera_rml.flex_selectors(kit_sheet.group(1))
    w = camera_rml.Walker(flex)
    w.feed(body)
    w.close()
    problems += ["%s: %s" % (name, p) for p in w.problems]
    if w.model_depth is None:
        problems.append("%s: no data-model element" % name)
    if w.stack:
        problems.append("%s: unclosed at the end: %s" % (name, " > ".join(w.stack)))
    path = CONTROLLERS.get(model)
    if not path:
        return problems + ["%s: data model %r has no controller listed in the newui-kit check" % (name, model)]
    src = read(ctx, path)
    # (task 22: the place field binds its own variables and events into the bar's model)
    if model == "bar":
        src += read(ctx, PLACE_CONTROLLER)
    if model in WINDOW_MODELS:
        src += read(ctx, FRAMEWORK)
        src += read(ctx, "indra/newview/ssnewuipartsbind.h") # decision 26: the parts' variables (wmenu*, wdlg*) in every window's model
        for part in ("<whead/>", "<wgrip/>"):
            if part not in body and not (part == "<whead/>" and "<whead>" in body and "</whead>" in body): # (or the header with tools, stage 3)
                problems.append("%s: a window document without its frame part %s" % (name, part))
    if model == "stream":
        src += read(ctx, "indra/newview/ssnewuichatrow.h") # the shared chat line's rows (their defaults)
    if model == "prefs":
        src += read(ctx, "indra/newview/ssnewuimetricsexplorer.cpp") # composed explorer binds its own model fields
    bound = set(re.findall(r'\.Bind(?:Func)?\(\s*"(\w+)"', src))
    # (stage 2b: a converted window's one event is bound through ssparts::bindEvent(m, "name", ...))
    callbacks = set(re.findall(r'(?:BindEventCallback|bindEvent)\(\s*(?:\w+\s*,\s*)?"(\w+)"', src))
    aliases = set(re.findall(r'data-for="(\w+)\s*:', body)) | {"it_index", "ev"}
    exprs = re.findall(r"\{\{(.*?)\}\}", body) + re.findall(r'data-(?:if|class-[\w-]+|attr-[\w-]+|style-[\w-]+|rml|value|for)="([^"]*)"', body)
    for e in exprs:
        e = html.unescape(e)
        e = re.sub(r"'[^']*'", "", e)
        if " : " in e:
            e = e.split(":", 1)[1]
        for ident in re.findall(r"(?<![\w.])([A-Za-z_]\w*)", e):
            if ident not in ("size",) and ident not in aliases and ident not in bound:
                problems.append("%s: unbound variable %r" % (name, ident))
    # A style bound straight to a string member ('data-style-width="width"', '...="r.deco"') is
    # applied as soon as the document loads, before the controller fills it: an empty default is
    # 'width: ;' / 'decorator: ;' in the viewer's log. Such members start with a value.
    for prop, expr in re.findall(r'data-style-([\w-]+)="\s*([A-Za-z_]\w*(?:\.\w+)?)\s*"', body):
        member = expr.split(".")[-1]
        if member in aliases:
            continue
        default = bound_string_default(src, expr, body)
        if default == "":
            problems.append("%s: style bound to %r, declared in %s without a non-empty default ('%s: ;' before it is set)"
                            % (name, expr, path, prop))
        elif default is None and not re.search(r'\b%s\s*=\s*"[^"]+"' % re.escape(member), src):
            problems.append("%s: style bound to %r, which has no non-empty default in %s ('%s: ;' before it is set)"
                            % (name, expr, path, prop))
        # An empty value is a state the markup tests ("x != ''"): a data-if hides the element, but its
        # style view still applies the value, so every such element is 'decorator: ;' in the log. The
        # empty state binds 'none' (or the markup binds "x == '' ? 'none' : x").
        if re.search(r"(?<![\w.])%s\s*[!=]=\s*''" % re.escape(expr), html.unescape(body)):
            problems.append("%s: style bound to %r, which the markup tests against '' (an empty value is '%s: ;')"
                            % (name, expr, prop))
    for cb in sorted(set(re.findall(r'data-event-[\w-]+="\s*(\w+)\s*(?:\(|")', body))):
        if cb not in callbacks:
            problems.append("%s: event callback %r is not bound in %s" % (name, cb, path))
    return problems


def command_problems(ctx):
    problems = []
    commands = read(ctx, COMMANDS)
    textures = set(re.findall(r'<texture\s+name="([^"]+)"', read(ctx, TEXTURES)))
    registered = set()
    for d in SOURCE_DIRS:
        for root, _, files in os.walk(ctx.path(d)):
            for f in files:
                if f.endswith((".cpp", ".h")):
                    with open(os.path.join(root, f), encoding="utf-8", errors="replace") as fh:
                        registered |= set(re.findall(r'"([A-Z][\w]*\.[\w.]+)"', fh.read()))
    names = set()
    for block in re.findall(r"<command\b(.*?)/>", commands, flags=re.S):
        attrs = dict(re.findall(r'(\w+)="([^"]*)"', block))
        name = attrs.get("name", "?")
        names.add(name)
        if attrs.get("icon") not in textures:
            problems.append("command %s: icon %r is not in textures.xml" % (name, attrs.get("icon")))
        for key in ("execute_function", "execute_stop_function", "is_enabled_function", "is_running_function"):
            fn = attrs.get(key)
            if fn and fn not in registered:
                problems.append("command %s: %s %r is registered nowhere in the source" % (name, key, fn))
    for name in re.findall(r'<command\s+name="([^"]+)"', read(ctx, TOOLBARS)):
        if name not in names:
            problems.append("toolbars.xml: command %r is not in commands.xml (its button would be dropped)" % name)
    return problems, len(names)


def run(ctx, result):
    problems = []
    try:
        kit = read(ctx, KIT)
        docs_src = read(ctx, DOCS) + "".join(read(ctx, d) for d in MORE_DOCS)
        camera_src = read(ctx, CAMERA)
    except OSError as e:
        result.fail("missing: %s" % e)
        return
    sheet = re.search(r'kKit = R"rcss\((.*?)\)rcss"', kit, flags=re.S)
    if not sheet:
        result.fail("no kKit stylesheet in %s" % KIT)
        return
    icons = set(re.findall(r'\{\s*"(\w+)",\s*\{', kit))
    light, dark = theme_tokens(kit)
    if not light or not dark:
        result.fail("could not read the theme token tables in %s" % KIT)
        return
    for extra in sorted(light ^ dark):
        problems.append("token %r is in one theme only" % extra)
    tokens = light & dark
    problems += token_problems("kit", strip_comments(sheet.group(1)), tokens)

    docs = re.findall(r'(k\w+Rml) = R"rml\((.*?)\)rml"', docs_src, flags=re.S)
    try:
        docs += re.findall(r'(k\w+Rml) = R"rml\((.*?)\)rml"', read(ctx, WINDOW_DOCS), flags=re.S)
    except OSError as e:
        problems.append("missing: %s" % e)
    if not docs:
        result.fail("no documents in %s" % DOCS)
        return
    # the chat line both chat streams put in their documents (the stream over the world, camera mode)
    try:
        line = read(ctx, "indra/newview/ssnewuichatfeeddocs.h")
        docs.append(("kChatLine", "\n".join(t for _tag, t in re.findall(r'R"(rcss|rml)\((.*?)\)\1"', line, flags=re.S))))
    except OSError as e:
        problems.append("missing: %s" % e)
    camera = camera_rml.rml_of(camera_src)
    if camera is None:
        problems.append("no kCameraRml in %s" % CAMERA)
    else:
        docs.append(("kCameraRml", camera))
    for name, rml in docs:
        rml = camera_rml.with_lines(ctx, rml)  # (the shared chat line put in, as the viewer does)
        problems += literal_problems(name, rml)
        problems += token_problems(name, rml, tokens)
        problems += click_focus_problems(name, rml, sheet.group(1))
        for icon in re.findall(r'<ic\s+name="(\w+)"', rml):
            if icon not in icons:
                problems.append("%s: <ic name=%r/> is no kit icon (%s)" % (name, icon, ", ".join(sorted(icons))))
        # A decorator built in the markup from a value ('llimage(' + r.icon + ')') is 'llimage()'
        # for an empty value, which the viewer's instancer refuses (a warning per row): the
        # controller binds the whole decorator, 'none' when there is no image.
        if re.search(r"data-style-decorator=\"[^\"]*'llimage\(", rml):
            problems.append("%s: llimage() assembled in markup (bind the decorator, 'none' when empty)" % name)
        if name not in ("kCameraRml", "kChatLine"):  # camera-rml checks camera mode's markup; the line is checked in both
            model = re.search(r'data-model="(\w+)"', rml)
            problems += markup_problems(ctx, name, rml, model.group(1) if model else "?")

    # RmlUi reserves some names in data expressions: a data event callback bound under one fails to
    # bind, and the window that binds it never opens (in-game: Profile "nothing happened", 'ev').
    import glob as _glob, os as _os
    for path in sorted(_glob.glob(_os.path.join(ctx.path("indra/newview"), "ssnewui*.*")) + _glob.glob(_os.path.join(ctx.path("indra/newview"), "sscamera*.*"))):
        with open(path, encoding="utf-8", errors="replace") as f:
            src = f.read()
        for name in re.findall(r'(?:BindEventCallback|bindEvent)\(\s*(?:\w+\s*,\s*)?"([^"]+)"', src):
            if name in ("ev", "it", "it_index"):
                problems.append("%s: data event callback '%s' uses a name RmlUi reserves" % (_os.path.basename(path), name))
    # Every decorative image, not only toolbar commands, must resolve to a shipped asset.
    import xml.etree.ElementTree as ET
    texture_table = {item.get("name"): item for item in ET.fromstring(read(ctx, TEXTURES)) if item.tag == "texture"}
    for name in set(re.findall(r"llimage\(([A-Za-z0-9_.-]+)", docs_src + read(ctx, WINDOW_DOCS))):
        entry = texture_table.get(name)
        if entry is None:
            problems.append("native icon %r is not in textures.xml" % name)
        elif entry.get("vector_file") and not os.path.isfile(ctx.path("indra/newview/skins/default/textures/" + entry.get("vector_file"))):
            problems.append("native icon %r has no shipped vector" % name)
    cmd_problems, count = command_problems(ctx)
    problems += cmd_problems
    for p in sorted(set(problems)):
        result.fail(p)
    if not problems:
        result.summary = "%d documents on the kit's tokens and classes, %d commands valid" % (len(docs), count)
