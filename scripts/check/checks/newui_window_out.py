"""Own window: drag, one header, taskbar (#703, decision 36, boards 44 to 44c).

Compiles scripts/check/test_newui_window_out.cpp with the host C++ compiler and runs it: the out window's hit-test
regions from its header's layout, square corners when maximized or snapped, the taskbar title, the drag-out outline and
the drops, the X11 header double click, the taskbar icon's tile and the outline window's painting
(ssnewuiwindowoutrules.h). Source guards for what a host test cannot reach: the header's buttons and their order, the
per-platform layer, the Windows hit test, the taskbar grouping ruling and the IM flash routing.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-window-out"
STAGE = "source"
DESCRIPTION = "Own window: hit-test regions, square corners, taskbar title, drag out / back rules, icon tile; platform layer wiring"
GUARDS = ("An out window whose header cannot move it or whose buttons became a title bar, close not last, a taskbar "
          "entry without its window's name, or the platform parts spread outside their layer.")

RULES = "indra/newview/ssnewuiwindowoutrules.h"
TEST = "scripts/check/test_newui_window_out.cpp"
NEWVIEW = "indra/newview"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def source_rules(ctx):
    bad = []
    kit = _read(ctx, NEWVIEW + "/ssnewuikitstyle.cpp")
    head = re.search(r'\{ "<whead/>", (".*?)" \},', kit, flags=re.S)
    head = head.group(1) if head else ""
    order = [i for i in re.findall(r'id=\\"(w\w+)\\"', head) if i in ("wwhere", "wmin", "wmax", "wclose")]
    if order != ["wwhere", "wmin", "wmax", "wclose"]:
        bad.append("HEADER: the kit header's buttons are %s; want More, Minimize, Maximize, Close (close last, rule 8.5)" % order)
    if not re.search(r"\.wbtn\.wos\s*\{\s*display:\s*none", kit) or not re.search(r"body\.window\.popped\s+\.wbtn\.wos\s*\{\s*display:\s*flex", kit):
        bad.append("HEADER: Minimize and Maximize must show only while out (.wbtn.wos hidden, shown in body.window.popped)")
    # the per-platform layer: the out window's platform parts (title bar, hit test, icon, flash) live in ssnewuiwindowos*
    out = _code(_read(ctx, NEWVIEW + "/ssnewuiwindowout.cpp"))
    for call in ("SDL_SetWindowHitTest", "SDL_FlashWindow", "SDL_SetWindowIcon", "SetWindowLongPtr", "SDL_SetWindowOpacity"):
        if call in out:
            bad.append("LAYER: ssnewuiwindowout.cpp calls %s; platform parts go through ssnewuiwindowos.h" % call)
    win = _code(_read(ctx, NEWVIEW + "/ssnewuiwindowoswin.cpp"))
    if "HTMAXBUTTON" not in win or "WM_NCHITTEST" not in win:
        bad.append("SNAP: the Windows layer must answer WM_NCHITTEST with HTMAXBUTTON over Maximize (Snap layouts)")
    for msg in ("WM_NCLBUTTONDOWN", "WM_NCLBUTTONUP", "WM_NCMOUSEMOVE", "WM_EXITSIZEMOVE", "WM_MOVING"):
        if msg not in win:
            bad.append("SNAP: the Windows layer does not handle %s" % msg)
    # review fixes: adopt() finds a free slot (subOf matches real handles only), the move is reported in SDL's global space
    # (the consumers compare it with SDL_GetWindowPosition), and the outline window draws in physical pixels, again only
    # when its drawing changes
    if "subOf(nullptr)" in win:
        bad.append("SNAP: win::adopt looks for a free slot with subOf(nullptr), which never matches; use freeSlot()")
    if re.search(r"GetCursorPos\(&c\);\s*(f->moved = true;\s*)?f->(moving|moveEnd)\(", win):
        bad.append("DRAG: the Windows layer reports moves in physical pixels (GetCursorPos); use SDL's global coordinates")
    if "ssout::toPhysical(" not in win or "gShown" not in win:
        bad.append("DRAG: the Windows outline must convert SDL coordinates to physical pixels and redraw only on change")
    if "LL_WINDOWS" not in _read(ctx, NEWVIEW + "/ssnewuiwindowoswin.cpp")[:4000]:
        bad.append("LAYER: ssnewuiwindowoswin.cpp must build only on Windows (#if LL_WINDOWS)")
    # the owner's ruling (decision 36): Windows' default taskbar grouping, no per-window app IDs
    for rel in ("ssnewuiwindowos.cpp", "ssnewuiwindowoswin.cpp", "ssnewuiwindowout.cpp"):
        if re.search(r"AppUserModel|PKEY_AppUserModel_ID|SHGetPropertyStoreForWindow", _code(_read(ctx, NEWVIEW + "/" + rel))):
            bad.append("TASKBAR: %s sets a per-window app ID; the ruling keeps Windows' default grouping" % rel)
    osl = _read(ctx, NEWVIEW + "/ssnewuiwindowos.cpp")
    if "macOS" not in osl:
        bad.append("LAYER: ssnewuiwindowos.cpp must say what a macOS port fills in (decision 36)")
    # taskbar (board 44c): "Chat - Slipstream", the window's icon, and the IM flash on an out Chat window's entry
    if "osTitle(" not in out or "p.title             = osTitleOf(" not in out:
        bad.append("TITLE: the carrier's OS title must be ssout::osTitle (\"Chat - Slipstream\")")
    if "ssos::setIcon(" not in out or "composeIcon(" not in out:
        bad.append("ICON: an out window's taskbar icon is its glyph on the viewer's tile (ssout::composeIcon, ssos::setIcon)")
    im = _code(_read(ctx, NEWVIEW + "/llimview.cpp"))
    if not re.search(r"if \(!ssnewuiout::flashChat\(flash_setting\.c_str\(\)\)\)\s*\{\s*LLViewerWindow::flashTaskbarIfUnfocused\(flash_setting", im):
        bad.append("FLASH: llimview.cpp must flash an out Chat window's entry instead of the viewer's (ssnewuiout::flashChat)")
    # drag out and back (board 44): let go past the edge goes out there; an OS move is followed to its end (Windows:
    # WM_EXITSIZEMOVE; X11: the button's state at the pop-out update) and the drop taken outside the move loop and events;
    # Wayland neither places windows nor reports global positions
    win_fw = _code(_read(ctx, NEWVIEW + "/ssnewuiwindow.cpp"))
    up = win_fw[win_fw.find("void SSNewUIWindows::mouseUp("):]
    up = up[:up.find("\n}\n")]
    if "ssnewuiout::goOutAt(" not in up or up.find("outArmed") > up.find("s->dragWin       = nullptr;"):
        bad.append("DRAG: mouseUp must take a drag let go past the viewer's edge out (ssnewuiout::goOutAt) before it ends the drag")
    if "dragOutPreview(" not in win_fw[win_fw.find("void SSNewUIWindows::mouseMove("):]:
        bad.append("DRAG: mouseMove does not show the drag-out outline past the viewer's edge")
    prev = win_fw[win_fw.find("void dragOutPreview("):]
    prev = prev[:prev.find("\n}\n")]
    if "setMouseClipping(false)" not in prev:
        bad.append("DRAG: a window drag must free the pointer the press locked inside the viewer (setMouseClipping(false)), or it never passes the edge")
    upd = out[out.find("bool update(bool quitting)"):]
    upd = upd[:upd.find("\n}\n")]
    if "ssos::poll(" not in upd or "dropOut(" not in upd:
        bad.append("DRAG: the pop-out update must end followed moves (ssos::poll) and take drops (SSNewUIWindows::dropOut)")
    osc = _code(osl)
    if not re.search(r"bool ssos::followsMoves\(\)\s*\{\s*return !onWayland\(\);", osc) or \
            not re.search(r"bool ssos::placesWindows\(\)\s*\{\s*return !onWayland\(\);", osc):
        bad.append("DRAG: Wayland neither places windows nor follows moves (ssos::placesWindows / followsMoves)")
    return bad


def run(ctx, result):
    if not os.path.exists(ctx.path(RULES)):
        result.fail("%s is missing" % RULES)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: own window rules not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_window_out")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path(NEWVIEW),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("own window rules tested; " if tested else "") + "header, platform layer and taskbar wiring consistent"
