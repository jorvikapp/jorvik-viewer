"""The new interface's floating windows (#703): their geometry, saved state and wiring.

Compiles scripts/check/test_newui_window_layout.cpp with the host C++ compiler and runs it: windows
clamped on screen (the UI scale and the window size change under them), snapping to the screen and to
other windows, the saved-state string round trip (UINewWindowState), z order, the pull-up tool grid's
the bottom pin bar's fold (150 ms rest, 300 ms grace, keep, grip, hold) and its auto-hide off state
(always out, no tab, no grip).
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-windows"
STAGE = "source"
DESCRIPTION = ("new interface windows: clamp / snap / saved state / pin bar fold (compiled tests), the session rebind "
               "fixture, window kinds and documents consistent")
GUARDS = ("Windows lost off screen or overlapping after a UI scale change; saved places lost; a window kind without "
          "its document.")

HEADER = "indra/newview/ssnewuiwindowlayout.h"
TEST = "scripts/check/test_newui_window_layout.cpp"
KINDS = "indra/newview/ssnewuiwindowkinds.h"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
SETTINGS = "indra/newview/app_settings/settings.xml"
NEWVIEW = "indra/newview"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _setting(xml, name):
    m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % re.escape(name), xml, flags=re.S)
    if not m:
        return None
    body = m.group(1)
    persist = re.search(r"<key>Persist</key>\s*<integer>(\d)</integer>", body)
    value = re.search(r"<key>Value</key>\s*<(\w+)\s*/?>([^<]*)", body)
    return {"persist": persist.group(1) if persist else None, "value": value.group(2).strip() if value else None}


def source_rules(ctx):
    bad = []
    kinds = _code(_read(ctx, KINDS))
    docs = _read(ctx, DOCS)
    registers = re.findall(r"void (ssNewUIRegister\w+)\(SSNewUIWindows& windows\);\s*\S*\s*(\w+\.cpp)?", _read(ctx, KINDS))
    if not registers:
        bad.append("KINDS: no window kinds declared in %s" % KINDS)
    for fn, _ in registers:
        if fn + "(windows)" not in kinds:
            bad.append("KINDS: %s is declared but ssNewUIRegisterWindows does not call it" % fn)
        defined = None
        for root, _, files in os.walk(ctx.path(NEWVIEW)):
            for f in files:
                if f.endswith(".cpp"):
                    text = _read(ctx, os.path.relpath(os.path.join(root, f), ctx.path(".")))
                    if re.search(r"void %s\(SSNewUIWindows& windows\)\s*\{" % fn, text):
                        defined = text
        if defined is None:
            bad.append("KINDS: %s is defined nowhere" % fn)
            continue
        # (a kind may keep its document in its own docs or view header, e.g. Profile's ssnewuiprofiledocs.h,
        # the script window's ssnewuiscriptview.h)
        own = "".join(_read(ctx, NEWVIEW + "/" + h) for h in re.findall(r'#include "(ssnewui\w*(?:docs|view)\.h)"', defined))
        for doc in re.findall(r"SSNewUIWindowDocs::(k\w+Rml)", defined):
            if not re.search(r"%s = R\"rml\(" % doc, docs):
                bad.append("KINDS: %s uses %s, which is not in %s" % (fn, doc, DOCS))
        for model in re.findall(r'const char\* model\(\) const override \{ return "(\w+)"; \}', defined):
            if not re.search(r'data-model="%s"' % model, docs + own + defined): # (a kind may also hold its document in its own file)
                bad.append("KINDS: model %r has no document with data-model=\"%s\"" % (model, model))

    xml = _read(ctx, SETTINGS)
    for gone in ("UINewDocksDev", "UINewToolGridCollapsed"):
        if _setting(xml, gone):
            bad.append("SETTINGS: %s was retired; remove it" % gone)

    docs = _read(ctx, "indra/newview/ssnewuidocs.h")
    tools_doc = docs[docs.find("kToolsRml"):]
    if "data-style-width" in tools_doc[:tools_doc.find(')rml"')]:
        bad.append("WIDTH: the pin bar fits its pins; a bound width warns 'width: ;' while empty")

    for f in ("llnewuipanels.cpp", "llnewuipanels.h"):
        if os.path.exists(ctx.path(os.path.join(NEWVIEW, f))):
            bad.append("DOCKS: %s was retired with the docks; remove it" % f)
    # Leaving a field ends as a click elsewhere does (in-game: Esc in the chat line left its box outlined):
    # RmlUi's Blur gives the focus to the field's parent and :focus marks the whole chain, so a .field box
    # round the input kept its ring. Fields are left through ssnewui::leaveField (ssnewuifieldfocus.h).
    for rel in ("ssnewui.cpp", "ssnewuiwindow.cpp", "ssnewuiplace.cpp", "ssnewuiinventory.cpp", "ssnewuiprofile.cpp",
                "ssnewuiconfirm.cpp", "ssnewuistatuspopover.cpp"):
        if "->Blur()" in _code(_read(ctx, NEWVIEW + "/" + rel)):
            bad.append("FOCUS: %s/%s blurs a field (->Blur()); leave it with ssnewui::leaveField so its box loses :focus" % (NEWVIEW, rel))
    # Own window (step 1): the main input view reaches the window framework and feeds RmlUi only through the input
    # adapter (ssnewuiwindowinput.h), so a window out in its own OS window feeds its own context the same way.
    ui = _code(_read(ctx, NEWVIEW + "/ssnewui.cpp"))
    start = ui.find("class InputView final")
    end = ui.find("\n};", start)
    view = ui[start:end] if start >= 0 and end > start else ""
    if not view:
        bad.append("INPUT: ssnewui.cpp's InputView not found")
    else:
        if '#include "ssnewuiwindowinput.h"' not in ui:
            bad.append("INPUT: ssnewui.cpp does not include ssnewuiwindowinput.h")
        if view.count("SSNewUIWindows::instance()") != 1 or "SSNewUIWindowInput(SSNewUIWindows::instance()" not in view:
            bad.append("INPUT: InputView calls the window framework directly; go through win() (SSNewUIWindowInput)")
        if re.search(r"\bwindows\(\)", view):
            bad.append("INPUT: InputView has a windows() helper again; go through win() (SSNewUIWindowInput)")
        if re.search(r"->\s*Process\w+\(", view):
            bad.append("INPUT: InputView feeds RmlUi directly (->Process...); go through win() (SSNewUIWindowInput)")
    # Own window (step 3): a carrier feeds its window's context through the same adapter, and the pop-out slots are
    # claimed in one place by both hosts (the native-only windows and the framework's), so neither draws into the other's.
    out = _code(_read(ctx, NEWVIEW + "/ssnewuiwindowout.cpp"))
    if out:
        if re.search(r"->\s*Process\w+\(", out) or "SSNewUIWindowInput(" not in out:
            bad.append("INPUT: ssnewuiwindowout.cpp feeds RmlUi directly; go through SSNewUIWindowInput")
        if "ssRmlUiAuxTake()" not in out or "ssRmlUiAuxClaim(" not in _code(_read(ctx, NEWVIEW + "/ssnativewindows.cpp")):
            bad.append("SLOTS: both pop-out hosts claim their slots through ssrmluiauxslots.h")
        # a floater is made hidden (LLFloater::initFloater) and LLFloaterPopout pops out only a shown one
        pop = out[out.find("bool popNow("):]
        pop = pop[:pop.find("LLFloaterPopout::popOut(")]
        if "c->setVisible(true)" not in pop:
            bad.append("OUT: popNow asks for an OS window with its carrier still hidden; LLFloaterPopout refuses it (setVisible(true) first)")
    # Own window (step 4): what a window out in its own opens stays in that OS window. Its where menu is drawn by its own
    # document; the person card moves into its context only at idle (never inside the RmlUi event that opens it, #1780)
    # and goes home before that context goes (moveBack, destroyClosing), or it would be destroyed with it.
    win = _code(_read(ctx, NEWVIEW + "/ssnewuiwindow.cpp"))
    where = win[win.find("void toggleWhere("):]
    where = where[:where.find("\n}\n")]
    if "w->mAux" not in where or "w->showMenu(" not in where:
        bad.append("OUT: toggleWhere draws an out window's where menu on the shared layer; use w->showMenu in its own document")
    for fn in ("void destroyClosing(", "void SSNewUIWindows::moveBack("):
        body = win[win.find(fn):]
        body = body[:body.find("\n}\n")]
        if "SSNewUIPerson::instance().leave(" not in body:
            bad.append("OUT: %s lets a window's own context go without sending the person card home first" % fn.strip("( "))
        # (step 5) and a question it asked, and the windows shown in its OS window (they come back with it)
        if "SSNewUIConfirm::instance().leave(" not in body:
            bad.append("OUT: %s lets a window's own context go without sending its question home first" % fn.strip("( "))
        if "guestsHome(" not in body or body.find("guestsHome(") > body.find("release(" if "release(" in body else "->Close()"):
            bad.append("OUT: %s lets a window's own context go before the windows shown in it come back" % fn.strip("( "))
    person = _code(_read(ctx, NEWVIEW + "/ssnewuiperson.cpp"))
    for fn in ("bool SSNewUIPerson::openCard(", "bool SSNewUIPerson::openMenuIn("):
        body = person[person.find(fn):]
        body = body[:body.find("\n}\n")]
        if "follow(" in body and "doOnIdleOneTime(" not in body:
            bad.append("OUT: %s moves the person card inside an RmlUi event; defer it to idle" % fn)
    # Own window (step 5): every window can go out but one that follows its opener; a question moves into an out
    # window's context only from its sync (never inside the RmlUi event that answers it, #1780); a field in an out
    # window's context gets the keyboard through its carrier, not the main input view.
    outkind = win[win.find("bool SSNewUIWindows::outKind("):]
    outkind = outkind[:outkind.find("\n}\n")]
    if "followsOpener(" not in outkind or '"people"' in outkind:
        bad.append("OUT: outKind must allow every window but one that follows its opener (followsOpener)")
    confirm = _code(_read(ctx, NEWVIEW + "/ssnewuiconfirm.cpp"))
    for fn in ("bool SSNewUIConfirm::show(", "void answer(", "void present("):
        body = confirm[confirm.find(fn):]
        body = body[:body.find("\n}\n")]
        if confirm.find(fn) >= 0 and re.search(r"\bfollow\(", body):
            bad.append("OUT: %s moves the question between contexts; only its sync may (outside RmlUi events)" % fn.strip("( "))
    # Review fixes: a closed out window's context stays until its teardown (destroyClosing -> release), even while an
    # overlay mode holds the windows' sync (C1); classic floaters opened from it go to the viewer (I1); its keys act on
    # its own context (I2); out windows go on during an overlay mode (I3).
    upd = out[out.find("bool update(bool quitting)"):]
    upd = upd[:upd.find("\n}\n")]
    if "!o.w && !o.released" not in upd or upd.find("!o.w && !o.released") > upd.find("freeSlot("):
        bad.append("OUT: update() frees the context of a closed out window before its teardown; keep it until ssnewuiout::release")
    if "rehome(" not in upd:
        bad.append("OUT: update() leaves classic floaters opened from an out window in its OS window, where nothing draws them")
    keys = win[win.find("bool SSNewUIWindows::handleKey("):]
    keys = keys[:keys.find("\n}\n")]
    if re.search(r"s->context\s*->|dropdownKey\(\s*s->context", keys):
        bad.append("OUT: SSNewUIWindows::handleKey acts on the shared context; use the window's own (w->doc->GetContext())")
    host = _code(_read(ctx, NEWVIEW + "/ssrmluihost.cpp"))
    if "SSNewUIWindows::instance().syncOut()" not in host:
        bad.append("OUT: ssrmluihost.cpp does not keep out windows going during an overlay mode (SSNewUIWindows::syncOut)")
    take = ui[ui.find("bool SSNewUI::takeKeyboard("):]
    take = take[:take.find("\n}\n")]
    if "ssnewuiout::takeKeyboard(" not in take:
        bad.append("OUT: SSNewUI::takeKeyboard gives a field of an out window's context to the main input view; use ssnewuiout::takeKeyboard")
    return bad


def session_fixture(ctx, cxx, directory):
    chat_source = _read(ctx, "indra/newview/ssnewuichat.cpp")
    signature = "void sessionIDUpdated(const LLUUID& old_session_id, const LLUUID& new_session_id) override"
    start = chat_source.find(signature)
    if start < 0:
        return "missing native session rebind observer"
    opening = chat_source.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(chat_source):
        depth += (chat_source[end] == "{") - (chat_source[end] == "}")
        end += 1
    if depth:
        return "unterminated native session rebind observer"
    rekey = chat_source[start:end]
    fixture = r"""
#include <vector>
#include <functional>
#include <cstdio>
#include <cstdint>
#include <string>
using LLUUID=int;
struct SessionObserver { virtual void sessionIDUpdated(const LLUUID&,const LLUUID&)=0; };
struct SessionBinding:SessionObserver
{
    struct Conv { LLUUID session; };
    std::vector<Conv> mConvs;
    std::vector<std::pair<LLUUID,std::string>> mQueued;
    uint64_t mRevision=4;
    bool mForce=false,mMessagesPending=false;
    struct Drafts { LLUUID from{}, to{}; void rename(const LLUUID& a,const LLUUID& b){from=a;to=b;} } mDrafts; // (a draft follows its conversation)
    // SESSION_REKEY
};
#define CHECK(x) do { if(!(x)) { std::printf("FAIL line %d: %s\n",__LINE__,#x); return 1; } } while(0)
int main()
{
    SessionBinding binding;
    binding.mConvs={{10},{20}}; binding.mQueued={{10,"Synthetic queued line"},{20,"Other queued line"}};
    binding.sessionIDUpdated(10,40);
    CHECK(binding.mConvs[0].session==40 && binding.mConvs[1].session==20);
    CHECK(binding.mQueued[0].first==40 && binding.mQueued[0].second=="Synthetic queued line" && binding.mQueued[1].first==20);
    CHECK(binding.mForce && binding.mMessagesPending && binding.mRevision==~uint64_t(0));
    CHECK(binding.mDrafts.from==10 && binding.mDrafts.to==40);
    binding.mForce=binding.mMessagesPending=false;
    binding.sessionIDUpdated(99,50);
    CHECK(!binding.mForce && !binding.mMessagesPending && binding.mQueued.size()==2);
    return 0;
}
""".replace("// SESSION_REKEY", rekey)
    src, exe = os.path.join(directory, "session.cpp"), os.path.join(directory, "session")
    with open(src, "w", encoding="utf-8") as stream:
        stream.write(fixture)
    built = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", src, "-o", exe], capture_output=True, text=True)
    if built.returncode:
        return built.stdout + built.stderr
    ran = subprocess.run([exe], capture_output=True, text=True)
    return ran.stdout + ran.stderr if ran.returncode else ""


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: window layout tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_window_layout")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    if cxx:
        with tempfile.TemporaryDirectory() as tmp:
            failure = session_fixture(ctx, cxx, tmp)
        if failure:
            result.fail("actual session rebind regression:\n" + failure)
            return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("geometry + actual session rebind tests pass; " if tested else "") + "kinds and documents consistent"
