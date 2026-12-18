// #703 The script window in the new interface (board 28b): the window that opens when a script is opened, yours from
// inventory (the classic preview_script, LLPreviewLSL) or one in an object's contents (preview_scriptedit,
// LLLiveLSLEditor), one window per script on the window framework (ssnewuiwindow.h), routed from both classic floaters
// (ssnewuiwindowroute.h). Its document and model are ssnewuiscriptview.h, the editor ssnewuicodeeditor.h.
//
// Behaviour is the classic editor's (llpreviewscript.cpp), through the same calls:
//  - loading: your script's asset (LLPreviewLSL::loadAsset: copy and modify, or copy in the library, or a god; else
//    "can not view"), an object's (LLLiveLSLEditor::loadAsset: through the object's region, its running state asked
//    with GetScriptRunning, its experience fetched; no copy or modify: "not allowed"); the load's failures are the
//    classic notices (ScriptMissing, ScriptNoPermissions, UnableToLoadScript). SLua is told from LSL as classic does
//    (no "default {" state: SLua) for your scripts; an object's says its target in the running reply.
//  - saving: only when changed (LLScriptEdCore::hasChanged: the text, a target or experience change), the
//    UpdateScriptAgent / UpdateScriptTask upload (LLScriptAssetUpload) with the target, running and experience; the
//    saved text is the saved point at once (the text is kept even when the compile fails, as classic); the compile's
//    errors ("(line, col) : ERROR : message") become the editor's problems (a mark in the margin, the message under
//    the line, the footer's count), the first one shown and the caret on it (LLScriptEdCore::selectFirstError); an
//    upload failure or an error with no line is the footer's word. LSL saves counted (LLStatViewer::LSL_SAVES).
//  - an object's script: Running (SetScriptRunning) and Reset (ScriptReset) as LLLiveLSLEditor sends them, not for an
//    attachment RLVa locks; "Public objects cannot run scripts" when no one owns the object; out of range, the title
//    says so and nothing is sent. Save checks the object is still there (SaveScriptFailObjectNotFound).
//  - the compile target (the footer's word, a click opens LSO2 / Mono / 2025 VM / SLua; the last two only where the
//    region runs SLua), as LLLiveLSLEditor::onCompileTargetChanged: changing it lets an object's script be saved.
//  - the unsaved-changes question in the window (decision 26: Save saves then closes, Don't Save closes, Cancel stays).
// No "Open classic script" row (a window Inventory opens: sswhere::subWindow).
#include "llviewerprecompiledheaders.h"

#include "ssnewui.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "slobjectcontents.h" // #703 the Edit window's Content tab hears the running replies too
#include "ssnewuifieldfocus.h"
#include "ssnewuicodeeditor.h"
#include "ssnewuilsl.h"
#include "ssnewuilslwords.h"
#include "ssnewuilslformat.h"
#include "ssnewuilslassist.h"
#include "ssnewuilslnav.h"
#include "ssnewuilsloutline.h"
#include "ssnewuiscriptview.h"
#include "ssnewuiscriptmarks.h"
#include "ssnewuicodefind.h"

#include "llagent.h"
#include "llappviewer.h"
#include "llassetstorage.h"
#include "llbutton.h"
#include "llcallbacklist.h"
#include "llcombobox.h"
#include "llcorehttputil.h"
#include "llexperiencecache.h"
#include "llexperienceconsumer.h"
#include "llfilesystem.h"
#include "llexternaleditor.h"
#include "llfilepicker.h"
#include "llfloaterreg.h"
#include "llhandle.h"
#include "llinventorymodel.h"
#include "llmediactrl.h"
#include "llnotificationsutil.h"
#include "llpreview.h"
#include "llpreviewscript.h"
#include "llselectmgr.h"
#include "lltrans.h"
#include "llviewerassetupload.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llviewerstats.h"
#include "llviewermenufile.h" // LLFilePickerReplyThread
#include "llviewerwindow.h"
#include "llwindow.h"
#include "message.h"
#include "rlvhandler.h"
#include "rlvlocks.h"
#include "slkeycommands.h"
#include "fslslpreproc.h"
#include "llmd5.h"
#include "lllogchat.h"
#include "llfile.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Event.h>

#include <memory>
#include <unordered_map>
#include <regex>

namespace
{
constexpr char kKind[]         = "script";
constexpr F64  kRefreshPeriod  = 0.25; // the item, the object, what may be sent: 4x a second
constexpr char kDefaultName[]  = "New Script"; // (llpreviewscript.cpp's DEFAULT_SCRIPT_NAME)
constexpr F64  kHelpRest       = 1.0;  // the caret rests on a word this long before the help shows it (LIVE_HELP_REFRESH_TIME)
constexpr S32  kHelpHistory    = 10;   // words kept at the top of the help's list (MAX_HISTORY_COUNT)
constexpr F64  kCheckRest      = 0.3;  // the text rests this long before it is checked (checks while typing)
constexpr size_t kOwnRows      = 8;    // the script's own names in the completion list, at most
constexpr F64  kLandTint       = 1.0;  // a jump's line is tinted this long

std::string word(const char* name) { return LLTrans::getString(name); }


// The compile's problems after edits: one on a changed line is dropped (it no longer describes that text), one
// below moves with the lines added or removed above it.
bool moveProblems(std::vector<sscodepaint::Problem>& problems, const std::vector<ssedit::Buffer::Change>& changes)
{
    bool moved = false;
    for (const ssedit::Buffer::Change& c : changes)
        for (auto it = problems.begin(); it != problems.end();)
        {
            if (it->line >= c.line && (c.removed == size_t(-1) || it->line < c.line + c.removed))
            {
                it = problems.erase(it);
                moved = true;
                continue;
            }
            if (it->line >= c.line + c.removed && c.added != c.removed)
            {
                it->line = it->line + c.added - c.removed;
                moved = true;
            }
            ++it;
        }
    return moved;
}

// The window's argument: "<item>" or "<item>:<object>" (a script in an object's contents).
std::string argFor(const LLUUID& item, const LLUUID& object)
{
    return object.isNull() ? item.asString() : item.asString() + ":" + object.asString();
}
void parseArg(const std::string& arg, LLUUID& item, LLUUID& object)
{
    const size_t colon = arg.find(':');
    item.set(arg.substr(0, colon), false);
    object.setNull();
    if (colon != std::string::npos)
        object.set(arg.substr(colon + 1), false);
}

// llpreviewscript.cpp's have_script_upload_cap / have_lua_enabled / is_lua_script.
bool haveUploadCap(const LLUUID& object)
{
    LLViewerObject* o = gObjectList.findObject(object);
    return o && o->getRegion() && !o->getRegion()->getCapability("UpdateScriptTask").empty();
}
bool haveLuaEnabled(const LLUUID& object)
{
    LLViewerObject* o      = object.notNull() ? gObjectList.findObject(object) : nullptr;
    LLViewerRegion* region = o ? o->getRegion() : gAgent.getRegion();
    if (region && region->simulatorFeaturesReceived())
    {
        LLSD features;
        region->getSimulatorFeatures(features);
        return features["LuaScriptsEnabled"].asBoolean();
    }
    return false;
}
bool isLuaScript(const std::string& code)
{
    static const std::regex lsl("\\s*default\\s*\\{");
    return !std::regex_search(code, lsl);
}

// The compile targets (the classic combo's values and words).
struct Target
{
    const char* value;
    const char* label; // the menu's (strings.xml)
    const char* brief; // the footer's
    bool        lua;   // only where the region runs SLua
};
constexpr Target kTargets[] = {
    { "lsl2", "NewUIScriptTargetLsl2", "NewUIScriptBriefLsl2", false },
    { "mono", "NewUIScriptTargetMono", "NewUIScriptBriefMono", false },
    { "lsl-luau", "NewUIScriptTargetLslLuau", "NewUIScriptBriefLslLuau", true },
    { "luau", "NewUIScriptTargetLuau", "NewUIScriptBriefLuau", true },
};
const Target* targetOf(const std::string& value)
{
    for (const Target& t : kTargets)
        if (value == t.value)
            return &t;
    return nullptr;
}

// A compile error, "(12, 4) : ERROR : Syntax error" (0-based, as LLScriptEdCore::onErrorList reads it); false
// for a message with no place.
bool parseError(const std::string& in, sscodepaint::Problem& out)
{
    std::string s = in;
    LLStringUtil::stripNonprintable(s);
    LLStringUtil::trim(s);
    int line = -1, col = -1;
    if (s.empty() || s[0] != '(' || sscanf(s.c_str(), "(%d, %d)", &line, &col) != 2 || line < 0 || col < 0)
        return false;
    out.line = size_t(line);
    out.col  = size_t(col);
    // the message: after "ERROR :" (or after the place)
    size_t at = s.find(") :");
    std::string text = at == std::string::npos ? s : s.substr(at + 3);
    LLStringUtil::trim(text);
    if (text.compare(0, 5, "ERROR") == 0)
    {
        text = text.substr(5);
        LLStringUtil::trim(text);
        if (!text.empty() && text[0] == ':')
            text = text.substr(1);
        LLStringUtil::trim(text);
    }
    out.text = text.empty() ? s : text;
    return true;
}

class ScriptWindow;
ScriptWindow* findScript(const LLUUID& item, const LLUUID& object);
} // namespace

namespace
{
class ScriptWindow : public SSNewUIWindow, public LLHandleProvider<ScriptWindow>
{
public:
    ScriptWindow(const LLUUID& item, const LLUUID& object)
        : mItem(item), mObject(object), mEd(ssedit::Mode::Code, ssedit::kScriptMaxBytes)
    {
        mSelf            = std::make_shared<ScriptWindow*>(this);
        mV.inObject      = object.notNull();
        mV.w.find        = word("NewUIScriptFind");
        mV.w.replaceWith = word("NewUIScriptReplaceWith");
        mV.w.replace     = word("NewUIScriptReplace");
        mV.w.all         = word("NewUIScriptReplaceAll");
        mV.w.reset       = word("NewUIScriptReset");
        mV.w.save        = word("NewUIScriptSave");
        mV.w.external    = word("NewUIScriptExternal");
        mV.w.notSaved    = word("NewUIScriptNotSaved");
        mV.w.loading     = word("NewUIScriptLoading");
        mV.w.noMatches   = word("NewUIScriptNoMatches");
        mV.w.lineNumber  = word("NewUIScriptLineNumber");
        mV.w.go          = word("NewUIScriptGo");
        mV.w.outlineFind = word("NewUIScriptOutlineFind");
        mV.runLabel      = word("NewUIScriptRunning");
        mV.ed.gutter     = true;
        mEd.onChange = [this]() { onEdited(); };
        mEd.onMove   = [this]() { refreshWhere(); };
        mEd.onContext = [this](float x, float y) { contextMenu(x, y); };
        mEd.ownNames  = [this](ssedit::Pos at, const std::string& prefix, std::vector<SSCodeEditor::CompItem>& out) { ownNames(at, prefix, out); };
        mEd.signatureAt = [this](ssedit::Pos caret, SSCodeEditor::SigCard& out) { return signatureAt(caret, out); };
        mEd.followableOn = [this](size_t line, std::vector<ssedit::Range>& out) { followableOn(line, out); };
        mEd.onFollow     = [this](ssedit::Pos p) { goToDefinition(p, false); };
        mFind.noMatches = mV.w.noMatches;
        mFind.onEdited  = [this]() { onEdited(); };
        // The LSL preprocessor, as the classic editor reads it: on or off for this window's life (a toggle meanwhile
        // says it takes effect on reopening, preproc_toggle_warning).
        if (gSavedSettings.getBOOL("SlipstreamLSLPreprocessor"))
        {
            const std::weak_ptr<ScriptWindow*> self = mSelf;
            auto with = [self](auto f)
            {
                return [self, f](const std::string& s)
                {
                    if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                        f(**alive, s);
                };
            };
            FSLSLPreprocessor::Host host;
            host.text    = [this]() { return source().text(); };
            host.name    = [this]() { return title; };
            host.message = with([](ScriptWindow& w, const std::string& m) { w.setStatus(m, false); });
            host.error   = with([](ScriptWindow& w, const std::string& m) { w.mLoose.push_back(m); w.setStatus(m, true); w.refreshProblems(); });
            host.done    = with([](ScriptWindow& w, const std::string& out) { w.preprocessed(out); });
            mPreproc     = std::make_unique<FSLSLPreprocessor>(std::move(host));
        }
        mPreprocToggle = gSavedSettings.getControl("SlipstreamLSLPreprocessor")->getSignal()->connect(
            [self = std::weak_ptr<ScriptWindow*>(mSelf)](LLControlVariable*, const LLSD&, const LLSD&)
            {
                if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                    (*alive)->setStatus(LLTrans::getString("preproc_toggle_warning"), false);
            });
    }
    ~ScriptWindow() override
    {
        mPreprocToggle.disconnect();
        mSelf.reset();
        closeExternal();
        closeHelp();
    }

    const LLUUID& itemId() const { return mItem; }
    const LLUUID& objectId() const { return mObject; }
    bool          mForceClose = false; // LLPreview::hide(item, true): closes without asking

    const char* rml() const override
    {
        static const std::string doc = ssscriptv::scriptRml();
        return doc.c_str();
    }
    const char* model() const override { return "script"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssscriptv::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        if (!mStarted)
        {
            mStarted = true;
            load();
        }
        if (now >= mNextRefresh)
        {
            mNextRefresh = now + kRefreshPeriod;
            refresh();
        }
        followHelp(now);
        watchText(now);
        mEd.sync(*this, now, mV.ed);
        return false;
    }

    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        const bool inCode = SSCodeEditor::isEditor(field);
        if (inCode && mEd.linking() && mEd.key(key, mask)) // (a rename's keys: the field's)
            return true;
        if (commandKey(key, mask) || (inCode && ideKey(key, mask)))
            return true;
        if (SSCodeEditor::isEditor(field))
        {
            if ((mEd.completing() || mEd.hinting()) && mEd.key(key, mask))
                return true;
            if (key == KEY_ESCAPE && mask == MASK_NONE && (mV.findOn || mV.gotoOn || mV.outlineOn))
            {
                closeFind();
                closeGoto();
                closeOutline();
                return true;
            }
            return mEd.key(key, mask);
        }
        if (field && field->GetId() == "scoutline" && mask == MASK_NONE)
        {
            switch (key)
            {
                case KEY_UP: stepOutline(-1); return true;
                case KEY_DOWN: stepOutline(1); return true;
                case KEY_RETURN:
                case KEY_PAD_RETURN: goToOutlineRow(mOutlineHot); return true;
                case KEY_ESCAPE:
                    closeOutline();
                    mEd.focus(*this);
                    return true;
                default: break;
            }
        }
        if (field && field->GetId() == "scgoto")
        {
            if ((key == KEY_RETURN || key == KEY_PAD_RETURN) && mask == MASK_NONE)
            {
                gotoLine();
                return true;
            }
            if (key == KEY_ESCAPE && mask == MASK_NONE)
            {
                closeGoto();
                return true;
            }
        }
        if (field && field->GetId() == "scfind")
        {
            if ((key == KEY_RETURN || key == KEY_PAD_RETURN) && !(mask & (MASK_CONTROL | MASK_ALT)))
            {
                mFind.step((mask & MASK_SHIFT) ? -1 : 1);
                return true;
            }
            if (key == KEY_ESCAPE && mask == MASK_NONE)
            {
                closeFind();
                return true;
            }
        }
        if (field && field->GetId() == "screplace" && (key == KEY_RETURN || key == KEY_PAD_RETURN) && mask == MASK_NONE)
        {
            mFind.replaceOne();
            return true;
        }
        return false;
    }
    bool onKey(KEY key, MASK mask) override { return commandKey(key, mask); }
    bool onCommandKey(KEY key, MASK mask) override // (before the menus: Ctrl+S)
    {
        if (mEd.linking()) // (a command ends a rename first)
            mEd.endLinked();
        return commandKey(key, mask) || (mEd.focused() && ideKey(key, mask));
    }

    // The unsaved-changes question (decision 26; LLScriptEdCore::canClose / handleSaveChangesDialog).
    bool closeRequested() override
    {
        if (asking())
            return false;
        if (mForceClose || !hasChanged())
            return true;
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        ask(ssnewui::unsavedQuestion(title, [self](S32 option)
        {
            const std::shared_ptr<ScriptWindow*> alive = self.lock();
            if (!alive)
            {
                if (option == 2)
                    LLAppViewer::instance()->abortQuit();
                return;
            }
            ScriptWindow* w = *alive;
            switch (option)
            {
                case 0: // Save, then close
                    w->save(true);
                    break;
                case 1: // Don't Save
                    w->mForceClose = true;
                    SSNewUIWindows::instance().close(w);
                    break;
                default: // Cancel (a quit asked it: not quitting after all)
                    LLAppViewer::instance()->abortQuit();
                    break;
            }
        }));
        return false;
    }
    void onClosed() override
    {
        mClosed = true;
        closeHelp(); // (classic's is a dependent floater: it goes with the editor)
    }

    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        auto add = [&](const char* label, bool on, std::function<void()> run, bool lineAbove = false)
        {
            WhereRow r;
            r.label     = word(label);
            r.off       = !on;
            r.lineAbove = lineAbove;
            r.run       = on ? std::move(run) : std::function<void()>([] {});
            rows.push_back(std::move(r));
        };
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        auto call = [self](void (ScriptWindow::*f)())
        {
            return [self, f]()
            {
                if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                    ((*alive)->*f)();
            };
        };
        const bool shown = !mV.loading && mV.note.empty() && mHasData, editable = shown && !mEd.readOnly();
        add("NewUIScriptSaveRow", saveAllowed(), call(&ScriptWindow::saveNow));
        add("NewUIScriptRevert", mEd.buffer().modified() && !mEd.readOnly(), call(&ScriptWindow::revert));
        add("NewUIScriptFindRow", shown, call(&ScriptWindow::openFind), true);
        add("NewUIScriptGotoRow", shown, call(&ScriptWindow::openGoto));
        add("NewUIScriptFormat", editable, call(&ScriptWindow::format));
        add("NewUIScriptLoadFile", editable, call(&ScriptWindow::loadFromFile), true);
        add("NewUIScriptSaveFile", editable, call(&ScriptWindow::saveToFile));
        add("NewUIScriptExternal", canOpenExternal(), call(&ScriptWindow::openExternal));
        if (mObject.notNull())
            experienceRows(rows);
        {
            WhereRow r;
            r.label     = word("NewUIScriptPreprocessor");
            r.check     = true;
            r.on        = gSavedSettings.getBOOL("SlipstreamLSLPreprocessor");
            r.lineAbove = true;
            r.run       = []() { gSavedSettings.setBOOL("SlipstreamLSLPreprocessor", !gSavedSettings.getBOOL("SlipstreamLSLPreprocessor")); };
            rows.push_back(std::move(r));
        }
        {
            // checks while typing: LSL only, and not with the preprocessor (its text is not plain LSL)
            const bool pre = preprocActive(), lsl = mEd.language() == sssyntax::Lang::LSL && mTarget != "luau";
            WhereRow r;
            r.label = word(pre ? "NewUIScriptCheckRowPreproc" : "NewUIScriptCheckRow");
            r.check = true;
            r.on    = !pre && lsl && gSavedSettings.getBOOL("SlipstreamLSLCheckWhileTyping");
            r.off   = pre || !lsl;
            r.run   = r.off ? std::function<void()>([] {})
                            : []() { gSavedSettings.setBOOL("SlipstreamLSLCheckWhileTyping", !gSavedSettings.getBOOL("SlipstreamLSLCheckWhileTyping")); };
            rows.push_back(std::move(r));
        }
        if (preprocActive())
        {
            WhereRow r;
            r.label = word("NewUIScriptShowPost");
            r.check = true;
            r.on    = mPostOn;
            r.off   = !mPostOn && (mPostText.empty() || !shown);
            r.run   = r.off ? std::function<void()>([] {}) : call(&ScriptWindow::togglePost);
            rows.push_back(std::move(r));
        }
        add("NewUIScriptKeywordHelp", true, call(&ScriptWindow::keywordHelp));
        add("NewUIScriptPrefs", true, []() { LLFloaterReg::toggleInstanceOrBringToFront("script_colors"); });
        return rows;
    }

    // ---- from outside ----
    void runningReply(bool running, bool mono, bool luau, bool luauLanguage)
    {
        mHaveRunning = true;
        setRunning(running);
        // Not Luau -> Mono. The sim reports mono = false for a script that never compiled (a fresh upload
        // dropped into an object, a failed save), not only for real LSL2 scripts; taking that as LSL2 made
        // every save compile as LSL2, fail, and stop the script. LSL2 stays a deliberate choice (target menu,
        // the preprocessor's mono directive).
        (void)mono;
        std::string target = luau ? (luauLanguage ? "luau" : "lsl-luau") : "mono";
        setTarget(target);
        mEd.setLanguage(luau && luauLanguage ? sssyntax::Lang::Luau : sssyntax::Lang::LSL, false);
        refresh();
    }

    // Pointing at the script's own name: its signature, kind, type and line (board 29); at a word of the language:
    // its signature and help (the classic keyword tooltip).
    std::string toolTip(Rml::Element* hover) override
    {
        for (Rml::Element* e = hover; e && e != doc; e = e->GetParentNode())
            if (SSCodeEditor::isEditor(e))
            {
                const sslsl::Model* m = model();
                ssedit::Pos         p;
                if (m && mModelText == mEd.buffer().textVersion() && !mEd.completing() && mEd.pointerPos(*this, p))
                {
                    const int s = m->symbolAt(p);
                    if (s >= 0 && m->symbols()[size_t(s)].kind != sslsl::SymKind::Builtin && m->symbols()[size_t(s)].kind != sslsl::SymKind::Handler)
                    {
                        const sslsl::Symbol& y = m->symbols()[size_t(s)];
                        std::string tip = about(y);
                        if (y.kind == sslsl::SymKind::Function)
                            tip = sslsl::signature(y) + "\n" + tip;
                        if (!(y.decl.a <= p && p <= y.decl.b))
                            tip += " " + word("NewUIScriptCtrlClick");
                        return tip;
                    }
                }
                return mEd.hoverHelp(*this);
            }
        return std::string();
    }

    static ScriptWindow* of(SSNewUIWindow* w) { return w && w->kind == kKind ? dynamic_cast<ScriptWindow*>(w) : nullptr; }

private:
    // ---- the document's events (pvev('name')) ----
    void addEvents()
    {
        mEd.addEvents(mEvents, *this); // (the editor's own: ce*)
        mEvents.onLeft("save", [this](Rml::Event&, const ssparts::EvArgs&) { saveNow(); });
        mEvents.onLeft("external", [this](Rml::Event&, const ssparts::EvArgs&) { openExternal(); });
        mEvents.onLeft("running", [this](Rml::Event&, const ssparts::EvArgs&) { toggleRunning(); });
        mEvents.onLeft("reset", [this](Rml::Event&, const ssparts::EvArgs&) { reset(); });
        mEvents.onLeft("problems", [this](Rml::Event&, const ssparts::EvArgs&) { nextProblem(); });
        mEvents.onLeft("target", [this](Rml::Event& e, const ssparts::EvArgs&) { targetMenu(e); });
        mEvents.on("findType", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.changed(); });
        mEvents.onLeft("findPrev", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.step(-1); });
        mEvents.onLeft("findNext", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.step(1); });
        mEvents.onLeft("replace", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.replaceOne(); });
        mEvents.onLeft("replaceAll", [this](Rml::Event&, const ssparts::EvArgs&) { mFind.replaceAll(); });
        mEvents.onLeft("findClose", [this](Rml::Event&, const ssparts::EvArgs&) { closeFind(); });
        mEvents.onLeft("gotoGo", [this](Rml::Event&, const ssparts::EvArgs&) { gotoLine(); });
        mEvents.onLeft("gotoClose", [this](Rml::Event&, const ssparts::EvArgs&) { closeGoto(); });
        mEvents.onLeft("outline", [this](Rml::Event&, const ssparts::EvArgs&) { mV.outlineOn ? closeOutline() : openOutline(false); });
        mEvents.on("outlineType", [this](Rml::Event&, const ssparts::EvArgs&) { fillOutline(); });
        mEvents.onLeft("outlinePick", [this](Rml::Event&, const ssparts::EvArgs& a) { goToOutlineRow(size_t(std::max(0, a.num(0)))); });
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
    }

    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }

    // The script editor's keys from the classic menu (SLKeyCommands: the person's own keys): Save, Find.
    bool commandKey(KEY key, MASK mask)
    {
        SLKeyCommands& k = SLKeyCommands::instance();
        if (k.matchesMenuItem("script_editor", "Save", key, mask))
        {
            saveNow();
            return true;
        }
        if (k.matchesMenuItem("script_editor", "Search / Replace...", key, mask))
        {
            openFind();
            return true;
        }
        if (k.matchesMenuItem("script_editor", "Go to line...", key, mask))
        {
            openGoto();
            return true;
        }
        if (k.matchesMenuItem("script_editor", "Keyword Help...", key, mask))
        {
            keywordHelp();
            return true;
        }
        return false;
    }
    // The IDE features' own keys (key_commands.xml, context new_ui_script), before the menus: only while the code
    // editor itself has the keyboard (F2 in the find field is the field's, Alt+Left with no history the classic one's).
    bool ideKey(KEY key, MASK mask)
    {
        SLKeyCommands& k = SLKeyCommands::instance();
        if (k.matches("script_format", key, mask))
        {
            format();
            return true;
        }
        if (ideOn() && k.matches("script_definition", key, mask))
        {
            goToDefinition(mEd.buffer().cursor(), true);
            return true;
        }
        if (ideOn() && k.matches("script_outline", key, mask))
        {
            openOutline(true);
            return true;
        }
        if (ideOn() && k.matches("script_rename", key, mask))
        {
            rename();
            return true;
        }
        if (ideOn() && (k.matches("script_back", key, mask) || k.matches("script_forward", key, mask)))
        {
            ssedit::Pos       to;
            const ssedit::Pos at = mEd.buffer().cursor();
            if (!(k.matches("script_back", key, mask) ? mHistory.back(at, to) : mHistory.forward(at, to)))
                return false; // (no history: the key stays the classic one's, turning the avatar)
            mEd.goTo(mEd.buffer().clamp(to));
            return true;
        }
        return false;
    }

    // ---- go to definition (board 29): F12 at the caret, Ctrl+click on a name; back and forward ----
    // The script's own name: the caret to its declaration, the name selected, the line tinted a moment. A name of the
    // language: its help (F12 only; a click on one does nothing, it is not underlined).
    void goToDefinition(ssedit::Pos p, bool help)
    {
        const sslsl::Model* m = freshModel();
        if (!m)
            return;
        sslsl::Range decl;
        std::string  builtin;
        switch (sslsl::definitionAt(*m, p, decl, builtin))
        {
            case sslsl::Target::Declared:
                mHistory.jumped(mEd.buffer().cursor());
                mEd.select(decl);
                mEd.land(decl.a.line, mNow + kLandTint);
                mEd.focus(*this);
                break;
            case sslsl::Target::Builtin:
                if (help)
                    keywordHelpFor(builtin);
                break;
            default: break;
        }
    }
    // ---- the outline (board 29): where the caret is, in the header; the list it opens, Go to a name ----
    // The path from the last model (its places a moment old while typing); "Outline" outside every body.
    void refreshCrumb()
    {
        const sslsl::Model* m  = model();
        const bool          on = m != nullptr;
        set(mV.crumbOn, on, "crumbOn");
        if (!on)
        {
            closeOutline();
            return;
        }
        const std::vector<std::string> path = sslsl::pathAt(m->outline(), mEd.buffer().cursor());
        set(mV.crumb, path.empty() ? word("NewUIScriptOutline") : path.front(), "crumb");
        set(mV.crumbEnd, path.size() > 1 ? path.back() : std::string(), "crumbEnd");
        LLStringUtil::format_map_t args;
        args["[KEYS]"] = SLKeyCommands::instance().getBindingString("script_outline");
        set(mV.crumbTip, LLTrans::getString("NewUIScriptOutlineTip", args), "crumbTip");
    }
    // Opened from the header (the keyboard stays in the code) or by its key (the keyboard in its field).
    void openOutline(bool typing)
    {
        const sslsl::Model* m = freshModel();
        if (!m || mV.loading || !mV.note.empty())
            return;
        closeFind();
        closeGoto();
        set(mV.outlineOn, true, "outlineOn");
        set(mV.outlineText, std::string(), "outlineText");
        set(mV.outlineKeys, SLKeyCommands::instance().getBindingString("script_outline"), "outlineKeys");
        mOutlineCaret = mEd.buffer().cursor();
        fillOutline();
        if (!typing)
            return;
        doOnIdleOneTime([self = std::weak_ptr<ScriptWindow*>(mSelf)]()
        {
            if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                if (Rml::Element* f = (*alive)->doc ? (*alive)->doc->GetElementById("scoutline") : nullptr)
                    f->Focus();
        });
    }
    void closeOutline()
    {
        if (!mV.outlineOn)
            return;
        set(mV.outlineOn, false, "outlineOn");
        mOutline.clear();
    }
    // The rows for what is typed; the hot one the caret's own (nothing typed) or the first.
    void fillOutline()
    {
        const sslsl::Model* m = model();
        if (!mV.outlineOn || !m)
            return;
        const std::vector<sslsl::OutlineItem> items = m->outline();
        mOutline                                   = sslsl::outlineRows(items, mV.outlineText);
        const std::vector<std::string> path         = sslsl::pathAt(items, mEd.buffer().cursor());
        mOutlineHot                                 = mOutline.size();
        for (size_t i = 0; i < mOutline.size(); ++i)
        {
            const sslsl::OutlineRow& r = mOutline[i];
            if (isHeading(r))
                continue;
            if (mOutlineHot == mOutline.size())
                mOutlineHot = i; // (the first)
            if (mV.outlineText.empty() && !path.empty() && r.name == path.back() &&
                (r.kind == sslsl::OutlineRow::Kind::Event ? path.size() > 1 && r.in == path.front() : path.size() == 1))
            {
                mOutlineHot = i;
                break;
            }
        }
        LLStringUtil::format_map_t args;
        size_t                     names = 0;
        for (const sslsl::OutlineRow& r : mOutline)
            names += !isHeading(r);
        args["[COUNT]"] = std::to_string(names);
        set(mV.outlineCount, LLTrans::getString(names == 1 ? "NewUIScriptOutlineName" : "NewUIScriptOutlineNames", args), "outlineCount");
        showOutlineRows();
    }
    static bool isHeading(const sslsl::OutlineRow& r)
    {
        using K = sslsl::OutlineRow::Kind;
        return r.kind == K::Globals || r.kind == K::Functions || r.kind == K::States;
    }
    void showOutlineRows()
    {
        using K = sslsl::OutlineRow::Kind;
        std::vector<ssscriptv::OutlineRowView> rows;
        for (size_t i = 0; i < mOutline.size(); ++i)
        {
            const sslsl::OutlineRow& r = mOutline[i];
            ssscriptv::OutlineRowView v;
            v.cap = isHeading(r);
            v.ev  = r.kind == K::Event && mV.outlineText.empty();
            v.hot = i == mOutlineHot;
            if (r.kind == K::Globals)
                v.name = word("NewUIScriptOutlineGlobals");
            else if (r.kind == K::Functions)
                v.name = word("NewUIScriptOutlineFunctions");
            else if (r.kind == K::States)
                v.name = word("NewUIScriptOutlineStates");
            else
                v.name = r.name;
            if (!mV.outlineText.empty() && !v.cap)
            {
                LLStringUtil::format_map_t args;
                args["[STATE]"] = r.in;
                args["[LINE]"]  = std::to_string(r.line + 1);
                v.type = r.kind == K::Event ? LLTrans::getString("NewUIScriptOutlineIn", args) : r.type;
            }
            else
                v.type = r.type;
            rows.push_back(std::move(v));
        }
        set(mV.outlineRows, rows, "outlineRows");
    }
    void stepOutline(int by)
    {
        if (mOutline.empty())
            return;
        size_t i = mOutlineHot < mOutline.size() ? mOutlineHot : 0;
        for (size_t n = 0; n < mOutline.size(); ++n)
        {
            i = by < 0 ? (i == 0 ? mOutline.size() - 1 : i - 1) : (i + 1) % mOutline.size();
            if (!isHeading(mOutline[i]))
                break;
        }
        mOutlineHot = i;
        showOutlineRows();
    }
    // A row: the caret to its name, selected, its line tinted; the jump remembered (Alt+Left comes back).
    void goToOutlineRow(size_t i)
    {
        if (i >= mOutline.size() || isHeading(mOutline[i]))
            return;
        const sslsl::OutlineRow r = mOutline[i];
        closeOutline();
        mHistory.jumped(mEd.buffer().cursor());
        const ssedit::Pos at = mEd.buffer().clamp(r.at);
        mEd.select(ssedit::Range{ at, mEd.buffer().clamp(ssedit::Pos{ at.line, at.col + ssedit::fromUtf8(r.name).size() }) });
        mEd.land(at.line, mNow + kLandTint);
        mEd.focus(*this);
    }

    // ---- rename in place (board 29): F2 on the script's own name ----
    // Every place of the name changes as it is typed (one undo step); Enter renames, Esc takes it back. A new name that
    // would clash, or is not a name, is refused in words under the field (Enter does nothing). The language's names
    // are not renamed: said under the name. With the preprocessor on, the text is not the script: not renamed.
    void rename()
    {
        if (mEd.readOnly())
            return;
        if (preprocActive())
        {
            setStatus(word("NewUIScriptRenamePreproc"), true);
            return;
        }
        const sslsl::Model* m = freshModel();
        if (!m)
            return;
        const ssedit::Pos caret = mEd.buffer().cursor();
        sslsl::Refusal    why   = sslsl::Refusal::None;
        const int         s     = sslsl::renameTarget(*m, caret, why);
        if (s < 0)
        {
            if (why == sslsl::Refusal::Language)
            {
                const ssedit::Range at = wordAround(caret);
                LLStringUtil::format_map_t args;
                args["[NAME]"] = ssedit::toUtf8(mEd.buffer().textIn(at));
                mEd.showPop(at.a, LLTrans::getString("NewUIScriptRenameLanguage", args), true);
            }
            return;
        }
        std::vector<ssedit::Range> ranges  = sslsl::renameRanges(*m, s);
        size_t                     primary = 0;
        for (size_t i = 0; i < ranges.size(); ++i)
            if (ranges[i].a <= caret && caret <= ranges[i].b)
                primary = i;
        // (the model as it was when the rename began: the names are checked against it, not the half-renamed text)
        auto copy    = std::make_shared<sslsl::Model>(*m);
        mRenameWords = sswords::version();
        auto refusal = [copy, s, words = mRenameWords](const std::u32string& name) -> std::string
        {
            if (words != sswords::version())
                return " "; // (the words were made again: the copy points into the old ones; refused, then ended)
            const char* id = nullptr;
            switch (sslsl::renameCheck(*copy, sslsl::lslBuiltins(), s, name))
            {
                case sslsl::Refusal::Taken: id = "NewUIScriptRenameTaken"; break;
                case sslsl::Refusal::LanguageName: id = "NewUIScriptRenameLanguageName"; break;
                case sslsl::Refusal::Keyword: id = "NewUIScriptRenameKeyword"; break;
                case sslsl::Refusal::NotAName: id = "NewUIScriptRenameNotName"; break;
                case sslsl::Refusal::Empty: id = "NewUIScriptRenameEmpty"; break;
                default: return std::string();
            }
            LLStringUtil::format_map_t args;
            args["[NAME]"] = ssedit::toUtf8(name);
            return LLTrans::getString(id, args);
        };
        auto hint = [](size_t count)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(count);
            return LLTrans::getString("NewUIScriptRenameHint", args);
        };
        mEd.beginLinked(std::move(ranges), primary, refusal, hint);
    }
    // The word (letters, digits, '_') the caret is in or at the end of.
    ssedit::Range wordAround(ssedit::Pos p) const
    {
        const std::u32string& l    = mEd.buffer().lines()[p.line];
        auto                  part = [](char32_t c) { return c == U'_' || (c >= U'0' && c <= U'9') || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z'); };
        size_t                a = std::min(p.col, l.size()), b = a;
        while (a > 0 && part(l[a - 1]))
            --a;
        while (b < l.size() && part(l[b]))
            ++b;
        return ssedit::Range{ { p.line, a }, { p.line, b } };
    }
    // The uses of the name at the caret, boxed (board 29): only from a model of the text as it is (gone on the first
    // edit, back at the next build).
    void refreshUses()
    {
        std::vector<ssedit::Range> places;
        int                        on = -1;
        std::string                name;
        const sslsl::Model*        m = model();
        if (m && mModelText == mEd.buffer().textVersion() && sslsl::usesOf(*m, mEd.buffer().cursor(), places, on))
            name = m->symbols()[size_t(m->symbolAt(mEd.buffer().cursor()))].name;
        mEd.setUses(std::move(places), on, name);
    }
    // The names a Ctrl+click follows on a line: from the model of the text as it is (none while it is being typed).
    void followableOn(size_t line, std::vector<ssedit::Range>& out)
    {
        const sslsl::Model* m = model();
        if (!m || mModelText != mEd.buffer().textVersion())
            return;
        if (mFollowableBuild != mModelBuilt)
        {
            mFollowableBuild = mModelBuilt;
            mFollowable.clear();
        }
        auto it = mFollowable.find(line);
        if (it == mFollowable.end())
            it = mFollowable.emplace(line, sslsl::followable(*m, line)).first;
        out = it->second;
    }

    // ---- Format (board 29): the selection's lines (else all) indented by structure, one undo step ----
    void format()
    {
        if (mV.loading || !mV.note.empty() || !mHasData || mEd.readOnly())
            return;
        const ssedit::Buffer& b   = mEd.buffer();
        const ssedit::Range   sel = b.selection();
        size_t first = 0, last = b.lineCount() - 1;
        if (b.hasSelection())
        {
            first = sel.a.line;
            last  = sel.b.line > first && sel.b.col == 0 ? sel.b.line - 1 : sel.b.line; // (a selection ending at a line's start leaves it)
        }
        const sslsl::Formatted f = sslsl::format(b.lines(), mEd.language(), first, last);
        if (!f.ok)
        {
            LLStringUtil::format_map_t args;
            args["[LINE]"] = std::to_string(f.blockedLine + 1);
            setStatus(LLTrans::getString("NewUIScriptFormatBlocked", args), true);
            return;
        }
        if (f.edits.empty())
        {
            setStatus(word("NewUIScriptFormatNothing"), false);
            return;
        }
        if (!b.fits(f.edits)) // (all or nothing: never a line end clipped at the limit)
        {
            setStatus(word("NewUIScriptFormatFull"), true);
            return;
        }
        mEd.replaceEach(f.edits);
        setStatus(word("NewUIScriptFormatted"), false);
    }

    // ---- the item and the object ----
    const LLViewerInventoryItem* item() const
    {
        if (mObject.isNull())
            return gInventory.getItem(mItem);
        LLViewerObject* o = gObjectList.findObject(mObject);
        return o ? dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(mItem)) : nullptr;
    }

    // LLScriptEdCore::hasChanged
    bool hasChanged() const { return (source().modified() || mForceSave) && mHasData; }
    bool canSave() const { return mModifiable && mHasData && !mSaving; }
    // The preprocessor runs on this script (LLScriptEdCore::isLSLPreprocActive: LSL only).
    bool preprocActive() const { return mPreproc && mTarget != "luau" && mEd.language() != sssyntax::Lang::Luau; }
    // Save can be pressed: a change, or (with the preprocessor) the same text again, its #includes may have changed
    // (LLScriptEdCore::draw).
    bool saveAllowed() const { return canSave() && (hasChanged() || (preprocActive() && mHasData)); }

    // ---- loading (LLPreviewLSL::loadAsset, LLLiveLSLEditor::loadAsset) ----
    void load()
    {
        showPost(false);
        mPostText.clear();
        mPostProblems.clear();
        mHasData    = false;
        mModifiable = false;
        setLoading(true);
        if (mObject.isNull())
            loadMine();
        else
            loadInObject();
        refresh();
    }

    void loadMine()
    {
        const LLViewerInventoryItem* i = gInventory.getItem(mItem);
        if (!i)
        {
            showNote(word("NewUIScriptNotFound"));
            return;
        }
        const bool library = !gInventory.isObjectDescendentOf(mItem, gInventory.getRootFolderID());
        const bool copy    = gAgent.allowOperation(PERM_COPY, i->getPermissions(), GP_OBJECT_MANIPULATE);
        const bool modify  = gAgent.allowOperation(PERM_MODIFY, i->getPermissions(), GP_OBJECT_MANIPULATE);
        if (gAgent.isGodlike() || (copy && (modify || library)))
        {
            gAssetStorage->getInvItemAsset(LLHost(), gAgent.getID(), gAgent.getSessionID(), i->getPermissions().getOwner(), LLUUID::null,
                                           i->getUUID(), i->getAssetUUID(), i->getType(), &ScriptWindow::onLoaded,
                                           new std::weak_ptr<ScriptWindow*>(mSelf), true);
        }
        else
            showNote(word("NewUIScriptCannotView"));
    }

    void loadInObject()
    {
        LLViewerObject* o = gObjectList.findObject(mObject);
        LLViewerInventoryItem* i = o ? dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(mItem)) : nullptr;
        if (!o || !i)
        {
            // (classic: an empty script that cannot change)
            mLiveItem = nullptr;
            mEd.setText(std::string());
            mEd.setReadOnly(true);
            setLoading(false);
            requestExperiences();
            return;
        }
        LLViewerRegion* region = o->getRegion();
        const std::string url  = region ? region->getCapability("GetMetadata") : std::string();
        const auto admission   = LLExperienceCache::instance().fetchAssociatedExperience(
            i->getParentUUID(), i->getUUID(), url, boost::bind(&ScriptWindow::associatedExperienceFor, getHandle(), _1));
        llExperienceRefusedNotice(admission, "Script associated experience");

        const bool god  = gAgent.isGodlike();
        const bool copy = gAgent.allowOperation(PERM_COPY, i->getPermissions(), GP_OBJECT_MANIPULATE);
        mModifiable     = gAgent.allowOperation(PERM_MODIFY, i->getPermissions(), GP_OBJECT_MANIPULATE);
        mLiveItem       = new LLViewerInventoryItem(i);
        if (!god && (!copy || !mModifiable))
            showNote(word("NewUIScriptNotAllowed"));
        else
        {
            gAssetStorage->getInvItemAsset(region->getHost(), gAgent.getID(), gAgent.getSessionID(), i->getPermissions().getOwner(),
                                           o->getID(), i->getUUID(), i->getAssetUUID(), i->getType(), &ScriptWindow::onLoaded,
                                           new std::weak_ptr<ScriptWindow*>(mSelf), true);
            LLMessageSystem* msg = gMessageSystem;
            msg->newMessageFast(_PREHASH_GetScriptRunning);
            msg->nextBlockFast(_PREHASH_Script);
            msg->addUUIDFast(_PREHASH_ObjectID, mObject);
            msg->addUUIDFast(_PREHASH_ItemID, mItem);
            msg->sendReliable(region->getHost());
            mAskedRunning = true;
        }
        requestExperiences();
    }

    static void onLoaded(const LLUUID& asset, LLAssetType::EType type, void* data, S32 status, LLExtStat)
    {
        std::unique_ptr<std::weak_ptr<ScriptWindow*>> self(static_cast<std::weak_ptr<ScriptWindow*>*>(data));
        const std::shared_ptr<ScriptWindow*> alive = self ? self->lock() : nullptr;
        if (!alive)
            return;
        ScriptWindow* w = *alive;
        if (status != LL_ERR_NOERR)
        {
            if (status == LL_ERR_ASSET_REQUEST_NOT_IN_DATABASE || status == LL_ERR_FILE_EMPTY)
                LLNotificationsUtil::add("ScriptMissing");
            else if (status == LL_ERR_INSUFFICIENT_PERMISSIONS)
                LLNotificationsUtil::add("ScriptNoPermissions");
            else
                LLNotificationsUtil::add("UnableToLoadScript");
            LL_WARNS("RmlUi") << "Script window: problem loading the script: " << status << LL_ENDL;
            w->showNote(word("NewUIScriptLoadFailed"));
            return;
        }
        LLFileSystem file(asset, type);
        const S32 length = file.getSize();
        std::string text;
        if (length > 0)
        {
            std::vector<char> buffer(size_t(length) + 1, 0);
            file.read(reinterpret_cast<U8*>(buffer.data()), length);
            text.assign(buffer.data()); // (as classic: up to the first NUL)
        }
        w->loaded(text);
    }

    void loaded(const std::string& raw)
    {
        // the preprocessor's output keeps the source inside it: the source is what is edited (setScriptText)
        showPost(false);
        const std::string text = mPreproc ? mPreproc->decode(raw) : raw;
        mPostText = mPreproc ? raw : std::string(); // (LLScriptEdCore::setScriptText: the output as it came)
        mPostProblems.clear();
        mEd.setText(text);
        mHasData = true;
        setLoading(false);
        if (mObject.isNull())
        {
            const LLViewerInventoryItem* i = gInventory.getItem(mItem);
            mModifiable = i && gAgent.allowOperation(PERM_MODIFY, i->getPermissions(), GP_OBJECT_MANIPULATE);
            // (classic's stopgap: no "default {" state, SLua)
            const bool lua = isLuaScript(text);
            setTarget(lua ? "luau" : "mono");
            mEd.setLanguage(lua ? sssyntax::Lang::Luau : sssyntax::Lang::LSL, false);
        }
        else
            mModifiable = true; // (LLLiveLSLEditor::onLoadComplete: editing on)
        mEd.setReadOnly(!mModifiable);
        mCompileProblems.clear();
        mCheckProblems.clear();
        mModel.reset();
        mEd.setProblems({}, -1);
        refreshProblems();
        refresh();
        mEd.focus(*this);
    }

    void setLoading(bool on)
    {
        set(mV.loading, on, "loading");
        if (on)
            set(mV.note, std::string(), "note");
    }
    void showNote(const std::string& text)
    {
        showPost(false);
        mHasData = false;
        set(mV.loading, false, "loading");
        set(mV.note, text, "note");
        mEd.setReadOnly(true);
        refresh();
    }

    // ---- what shows (LLLiveLSLEditor::draw, LLPreview::refreshFromItem), 4x a second ----
    void refresh()
    {
        if (mPostOn && !preprocActive()) // (the target became SLua)
            showPost(false);
        const LLViewerInventoryItem* i = item();
        LLViewerObject*              o = mObject.notNull() ? gObjectList.findObject(mObject) : nullptr;
        std::string name = i && !i->getName().empty() ? i->getName() : (mLiveItem ? mLiveItem->getName() : std::string(kDefaultName));
        if (name != title)
            setTitle(name);
        std::string status;
        if (mObject.notNull() && !o)
        {
            status       = word("NewUIScriptOutOfRange"); // (classic's title: ObjectOutOfRange)
            mHaveRunning = false;
        }
        else if (mHasData && !mModifiable)
            status = word("NewUIScriptReadOnly");
        if (status != wstatus)
            setHeadStatus(status);

        // Running and Reset (an object's script)
        if (mObject.notNull())
        {
            const bool owned = o && o->permAnyOwner();
            set(mV.runningOn, o && mAskedRunning && mHaveRunning && owned && !mSaving, "runningOn");
            set(mV.runLabel, o && mHaveRunning && !owned ? word("NewUIScriptPublicCannotRun") : word("NewUIScriptRunning"), "runLabel");
            if (o && mHaveRunning && !owned)
                setRunning(false);
            set(mV.resetOn, o != nullptr && mHasData, "resetOn");
        }
        set(mV.notSaved, hasChanged(), "notSaved");
        set(mV.saveOn, hasChanged() && canSave(), "saveOn");
        set(mV.extOn, canOpenExternal(), "extOn");
        const bool targetOn = mHasData && mModifiable && !mSaving && (mObject.isNull() || (o && haveUploadCap(mObject)));
        set(mV.whereOn, targetOn, "whereOn");
        set(mV.replaceOn, mModifiable && mHasData && !mPostOn, "replaceOn");
        refreshWhere();
    }

    void refreshWhere()
    {
        std::string where;
        if (const Target* t = targetOf(mTarget); t && mHasData)
            where = word(t->brief);
        if (mHasData)
        {
            LLStringUtil::format_map_t args;
            args["[LINE]"] = std::to_string(mEd.buffer().cursor().line + 1);
            std::string line = LLTrans::getString("NewUIScriptLine", args);
            if (mPostOn)
                line += " \xC2\xB7 " + word("NewUIScriptPostWhere");
            where = where.empty() ? line : where + " \xC2\xB7 " + line;
        }
        set(mV.where, where, "where");
    }

    void setRunning(bool on) { set(mV.running, on, "running"); }
    void setTarget(const std::string& t) { mTarget = t; refreshWhere(); }

    void onEdited()
    {
        // (a person's edit: the problems stay until the next compile, as classic's list)
        refresh();
    }

    // ---- saving (LLScriptEdCore::doSave, LLPreviewLSL / LLLiveLSLEditor::saveIfNeeded) ----
    void saveNow() { save(false); }
    void save(bool closeAfter)
    {
        mCloseAfterSave = closeAfter;
        if (!saveAllowed())
        {
            if (closeAfter && !hasChanged())
                SSNewUIWindows::instance().close(this);
            return;
        }
        if (preprocActive())
        {
            // (LLScriptEdCore::doSave: the preprocessor first, the save when it is done)
            mEd.setProblems({}, -1);
            mPostProblems.clear();
            mLoose.clear();
            refreshProblems();
            mSaving = true;
            refresh();
            mPreproc->preprocess_script(closeAfter, true);
            return;
        }
        saveText(source().text());
    }
    // The preprocessor's output (FSLSLPreprocessor::Host::done): saved as the script (with its source inside).
    void preprocessed(const std::string& output)
    {
        mSaving    = false;
        mForceSave = true; // (the run forces a change, as classic)
        mPostText  = output;
        if (mPostOn)
            mEd.setText(output);
        saveText(output);
        if (!mSaving)
            refresh();
    }
    void saveText(const std::string& text)
    {
        add(LLStatViewer::LSL_SAVES, 1);
        applyMonoDirective();
        if (mObject.isNull())
            saveMine(text);
        else
            saveInObject(text);
    }
    // LLScriptEdCore::applyMonoDirective: with the preprocessor, "//mono" or "//lsl2" in the source picks the target.
    void applyMonoDirective()
    {
        if (!preprocActive() || (mTarget != "mono" && mTarget != "lsl2"))
            return;
        const std::string source = this->source().text();
        if (source.find("//mono\n") == std::string::npos && source.find("//lsl2\n") == std::string::npos)
            return;
        const bool mono = FSLSLPreprocessor::mono_directive(source, mTarget == "mono");
        const std::string want = mono ? "mono" : "lsl2";
        if (want != mTarget)
        {
            setStatus(LLTrans::getString(mono ? "fs_preprocessor_mono_directive_override" : "fs_preprocessor_lsl2_directive_override"), false);
            setTarget(want);
        }
    }

    void beginUpload()
    {
        gViewerWindow->getWindow()->incBusyCount();
        ++mPending;
        mSaving    = true;
        mForceSave = false;
        source().markSaved();
        mCompileProblems.clear();
        if (preprocActive())
            mEd.setProblems({}, -1);
        else
            showProblems();
        mPostProblems.clear();
        if (!preprocActive()) // (NaCl: the preprocessor's messages stay)
            mLoose.clear();
        setStatus(word("NewUIScriptCompiling"), false);
        refreshProblems();
        refresh();
    }

    void saveMine(const std::string& text)
    {
        if (!gAgent.getRegion())
            return;
        const LLViewerInventoryItem* i = gInventory.getItem(mItem);
        const std::string url = gAgent.getRegion()->getCapability("UpdateScriptAgent");
        if (!i || url.empty())
            return;
        const LLUUID      oldAsset = i->getAssetUUID();
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        LLResourceUploadInfo::ptr_t info(std::make_shared<LLScriptAssetUpload>(
            mItem, mTarget, text,
            [oldAsset, self](LLUUID, LLUUID, LLUUID, LLSD response)
            {
                LLFileSystem::removeFile(oldAsset, LLAssetType::AT_LSL_TEXT);
                if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                    (*alive)->uploaded(response, false);
            },
            [self](LLUUID, LLUUID, LLSD, std::string reason) -> bool
            {
                const std::shared_ptr<ScriptWindow*> alive = self.lock();
                if (!alive)
                    return false;
                (*alive)->uploadFailed(reason);
                return true;
            }));
        if (!LLViewerAssetUpload::CheckAdmission(LLViewerAssetUpload::EnqueueInventoryUpload(url, info)))
            return;
        beginUpload();
    }

    void saveInObject(const std::string& text)
    {
        LLViewerObject* o = gObjectList.findObject(mObject);
        if (!o || mLiveItem.isNull() || !mLiveItem->isFinished())
        {
            LLNotificationsUtil::add("SaveScriptFailObjectNotFound");
            return;
        }
        if (rlv_handler_t::isEnabled() && gRlvAttachmentLocks.isLockedAttachment(o->getRootEdit()))
        {
            RlvUtil::notifyBlockedGeneric();
            return;
        }
        // (the object's newer copy of the item: its name kept)
        if (LLInventoryItem* now = dynamic_cast<LLInventoryItem*>(o->getInventoryObject(mItem)))
            mLiveItem->copyItem(now);
        const std::string url = o->getRegion() ? o->getRegion()->getCapability("UpdateScriptTask") : std::string();
        if (url.empty())
            return;
        const bool        running  = mV.running;
        const LLUUID      oldAsset = mLiveItem->getAssetUUID();
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        LLResourceUploadInfo::ptr_t info(std::make_shared<LLScriptAssetUpload>(
            mObject, mItem, mTarget, running, mExperience, text,
            [oldAsset, self, running](LLUUID, LLUUID, LLUUID newAsset, LLSD response)
            {
                LLFileSystem::removeFile(oldAsset, LLAssetType::AT_LSL_TEXT);
                if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                {
                    if ((*alive)->mLiveItem.notNull())
                        (*alive)->mLiveItem->setAssetUUID(newAsset);
                    (*alive)->uploaded(response, running);
                }
            },
            nullptr));
        if (!LLViewerAssetUpload::CheckAdmission(LLViewerAssetUpload::EnqueueInventoryUpload(url, info)))
            return;
        beginUpload();
    }

    // LLPreviewLSL / LLLiveLSLEditor::callbackLSLCompileSucceeded / Failed
    void uploaded(const LLSD& response, bool running)
    {
        if (response["compiled"].asBoolean())
        {
            setStatus(word("NewUIScriptSaved"), false);
            LLSD done = LLSD::emptyArray();
            done.append(LLTrans::getString("CompileSuccessful"));
            done.append(LLTrans::getString("SaveComplete"));
            logToFile(done);
            if (mObject.notNull())
                setRunning(running);
        }
        else
            compileFailed(response["errors"]);
        finishUpload();
    }
    void uploadFailed(const std::string& reason)
    {
        LLSD errors = LLSD::emptyArray();
        errors.append(LLTrans::getString("UploadFailed") + reason);
        compileFailed(errors);
        finishUpload();
    }
    void compileFailed(const LLSD& errors)
    {
        logToFile(errors);
        std::vector<sscodepaint::Problem> problems;
        if (!preprocActive())
            mLoose.clear();
        for (LLSD::array_const_iterator e = errors.beginArray(); e != errors.endArray(); ++e)
        {
            sscodepaint::Problem p;
            if (parseError(e->asString(), p)) // (with the preprocessor: the preprocessed code's lines, not the source's)
                (preprocActive() ? mPostProblems : problems).push_back(std::move(p));
            else
            {
                std::string text = e->asString();
                LLStringUtil::stripNonprintable(text);
                mLoose.push_back(text);
            }
        }
        setStatus(!mLoose.empty() ? mLoose.front() : !mPostProblems.empty() ? mPostProblems.front().text : std::string(), true);
        const bool any = !problems.empty();
        int first = 0;
        if (preprocActive())
            mEd.setProblems(mPostOn ? mPostProblems : std::vector<sscodepaint::Problem>(), -1);
        else
        {
            mCompileProblems = std::move(problems);
            showProblems();
            // the first of the compile's (the check's may come before it)
            const auto& shown = mEd.problems();
            for (size_t i = 0; i < shown.size() && any; ++i)
                if (shown[i].line == mCompileProblems.front().line && shown[i].text == mCompileProblems.front().text)
                {
                    first = int(i);
                    break;
                }
        }
        mProblemAt = first;
        if (any) // (LLScriptEdCore::selectFirstError)
            showProblem(first);
        refreshProblems();
    }
    void finishUpload()
    {
        gViewerWindow->getWindow()->decBusyCount();
        mSaving = false;
        if (--mPending <= 0 && mCloseAfterSave)
        {
            mPending = 0;
            mForceClose = true;
            SSNewUIWindows::instance().close(this);
            return;
        }
        refresh();
    }

    void setStatus(const std::string& text, bool bad)
    {
        set(mV.status, text, "status");
        set(mV.statusBad, bad, "statusBad");
    }

    // ---- problems ----
    // The footer's count: the problems on lines and those with none (an upload's, the preprocessor's, a compile of
    // preprocessed text, whose lines are the output's).
    // Beside it, how many of each kind: the check's (while typing) and the last save's. With the preprocessor on and
    // no problem, why there is no check instead.
    void refreshProblems()
    {
        const size_t n = lineProblems().size() + mLoose.size();
        std::string text, why;
        if (n > 0)
        {
            LLStringUtil::format_map_t args;
            args["[COUNT]"] = std::to_string(n);
            text = LLTrans::getString(n == 1 ? "NewUIScriptProblem" : "NewUIScriptProblems", args);
            const ssmarks::Counts c = ssmarks::count(lineProblems(), mLoose.size());
            if (c.typing && c.save)
            {
                LLStringUtil::format_map_t both;
                both["[TYPING]"] = std::to_string(c.typing);
                both["[SAVE]"]   = std::to_string(c.save);
                why = LLTrans::getString("NewUIScriptProblemsBoth", both);
            }
            else
                why = word(c.typing ? "NewUIScriptProblemsTyping" : "NewUIScriptProblemsSave");
        }
        set(mV.problems, text, "problems");
        set(mV.problemsWhy, why, "problemsWhy");
        set(mV.notChecked, n == 0 && mHasData && preprocActive() ? word("NewUIScriptNotChecked") : std::string(), "notChecked");
    }
    void showProblem(int index)
    {
        const auto& problems = mEd.problems();
        if (index < 0 || size_t(index) >= problems.size())
            return;
        std::vector<sscodepaint::Problem> copy = problems;
        const sscodepaint::Problem p = copy[size_t(index)];
        mEd.setProblems(std::move(copy), index);
        mEd.goTo(ssedit::Pos{ p.line, p.col });
        mEd.focus(*this);
    }
    // The count's click: the next problem (one on a line: there, its message under it; one with none: its words in
    // the footer).
    void nextProblem()
    {
        const size_t lines = lineProblems().size(), n = lines + mLoose.size();
        if (n == 0)
            return;
        mProblemAt = (mProblemAt + 1) % int(n);
        if (size_t(mProblemAt) < lines)
        {
            showPost(preprocActive()); // (classic's error list goes to its Preprocessed tab)
            showProblem(mProblemAt);
        }
        else
            setStatus(mLoose[size_t(mProblemAt) - lines], true);
    }

    // ---- an object's script: Running, Reset (LLLiveLSLEditor::onRunningCheckboxClicked / onReset) ----
    bool rlvBlocked(LLViewerObject* o) const
    {
        if (rlv_handler_t::isEnabled() && gRlvAttachmentLocks.isLockedAttachment(o->getRootEdit()))
        {
            RlvUtil::notifyBlockedGeneric();
            return true;
        }
        return false;
    }
    void toggleRunning()
    {
        if (mObject.isNull() || !mV.runningOn)
            return;
        LLViewerObject* o = gObjectList.findObject(mObject);
        if (!o)
        {
            LLNotificationsUtil::add("CouldNotStartStopScript");
            return;
        }
        if (rlvBlocked(o))
            return;
        const bool want = !mV.running;
        setRunning(want);
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_SetScriptRunning);
        msg->nextBlockFast(_PREHASH_AgentData);
        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
        msg->nextBlockFast(_PREHASH_Script);
        msg->addUUIDFast(_PREHASH_ObjectID, mObject);
        msg->addUUIDFast(_PREHASH_ItemID, mItem);
        msg->addBOOLFast(_PREHASH_Running, want);
        msg->sendReliable(o->getRegion()->getHost());
    }
    void reset()
    {
        if (mObject.isNull() || !mV.resetOn)
            return;
        LLViewerObject* o = gObjectList.findObject(mObject);
        if (!o)
        {
            LLNotificationsUtil::add("CouldNotStartStopScript");
            return;
        }
        if (rlvBlocked(o))
            return;
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_ScriptReset);
        msg->nextBlockFast(_PREHASH_AgentData);
        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
        msg->nextBlockFast(_PREHASH_Script);
        msg->addUUIDFast(_PREHASH_ObjectID, mObject);
        msg->addUUIDFast(_PREHASH_ItemID, mItem);
        msg->sendReliable(o->getRegion()->getHost());
    }

    // ---- the compile target (the footer's word) ----
    void targetMenu(Rml::Event& e)
    {
        if (!mV.whereOn)
            return;
        const bool lua = haveLuaEnabled(mObject);
        std::vector<ssparts::MenuRow> rows;
        for (const Target& t : kTargets)
        {
            ssparts::MenuRow r;
            r.label = word(t.label);
            r.check = true;
            r.on    = mTarget == t.value;
            r.off   = t.lua && !lua;
            const std::string value = t.value;
            r.run   = r.off ? std::function<void()>([] {}) : std::function<void()>([this, value]() { chooseTarget(value); });
            rows.push_back(std::move(r));
        }
        // over the footer's word, at the pointer
        const float dp    = doc && doc->GetContext() ? std::max(0.25f, doc->GetContext()->GetDensityIndependentPixelRatio()) : 1.f;
        const float x     = doc ? (e.GetParameter<float>("mouse_x", 0.f) - doc->GetAbsoluteLeft()) / dp : 0.f;
        const float y     = doc ? (e.GetParameter<float>("mouse_y", 0.f) - doc->GetAbsoluteTop()) / dp : 0.f;
        const float rowsH = ssparts::menuHeight(rows);
        showMenu(std::move(rows), x - 100.f, y - rowsH - 8.f, {}, 200.f);
    }
    void chooseTarget(const std::string& value)
    {
        if (value == mTarget)
            return;
        setTarget(value);
        mEd.setLanguage(value == "luau" ? sssyntax::Lang::Luau : sssyntax::Lang::LSL, false);
        if (mObject.notNull()) // (LLLiveLSLEditor::onCompileTargetChanged: it may be saved now)
            mForceSave = mModifiable;
        refresh();
    }

    // ---- experiences (an object's script; LLLiveLSLEditor) ----
    void setAssociatedExperience(const LLSD& experience)
    {
        if (llExperienceReadFailed(experience))
        {
            llExperienceReadNotice();
            return;
        }
        mExperience = experience.has(LLExperienceCache::EXPERIENCE_ID) ? experience[LLExperienceCache::EXPERIENCE_ID].asUUID() : LLUUID::null;
    }
    static void associatedExperienceFor(LLHandle<ScriptWindow> handle, const LLSD& experience)
    {
        if (ScriptWindow* w = handle.get())
            w->setAssociatedExperience(experience);
    }
    void requestExperiences()
    {
        if (!mModifiable)
            return;
        LLViewerRegion* region = gAgent.getRegion();
        const std::string url  = region ? region->getCapability("GetCreatorExperiences") : std::string();
        if (url.empty())
            return;
        LLHandle<ScriptWindow> handle = getHandle();
        LLCoreHttpUtil::HttpCoroutineAdapter::callbackHttpGet(url, [handle](const LLSD& result)
        {
            if (ScriptWindow* w = handle.get())
                w->mExperienceIds = result["experience_ids"];
        });
    }

    // ---- find (the bar over the code: sscodefind) ----
    void openFind()
    {
        if (mV.loading || !mV.note.empty())
            return;
        mFind.open();
        doOnIdleOneTime([self = std::weak_ptr<ScriptWindow*>(mSelf)]()
        {
            if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                if (Rml::Element* f = (*alive)->doc ? (*alive)->doc->GetElementById("scfind") : nullptr)
                    f->Focus();
        });
    }
    void closeFind() { mFind.close(); }

    // ---- files (LLScriptEdCore::onBtnLoadFromFile / onBtnSaveToFile) ----
    void loadFromFile()
    {
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        LLFilePickerReplyThread::startPicker(
            [self](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                const std::shared_ptr<ScriptWindow*> alive = self.lock();
                if (!alive || files.empty())
                    return;
                llifstream in(files[0].c_str(), std::ios::binary);
                std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                if (!text.empty()) // (only replaced when there is something to replace it with)
                    (*alive)->replaceAllText(text);
            },
            LLFilePicker::FFLOAD_SCRIPT, false);
    }
    void saveToFile()
    {
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        LLFilePickerReplyThread::startPicker(
            [self](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
            {
                const std::shared_ptr<ScriptWindow*> alive = self.lock();
                if (!alive || files.empty())
                    return;
                llofstream out(files[0].c_str(), std::ios::binary);
                out << (*alive)->source().text();
                out.close();
                (*alive)->saveNow(); // (classic saves it in world too, through the preprocessor when on)
            },
            LLFilePicker::FFSAVE_SCRIPT, title);
    }
    // The whole text replaced as one undoable edit (a file loaded, the external editor's save).
    void replaceAllText(std::string text)
    {
        showPost(false);
        if (mEd.readOnly())
            return;
        LLStringUtil::replaceTabsWithSpaces(text, ssedit::kTab); // (LLScriptEdCore::loadScriptText)
        mEd.endLinked(); // (a rename open: ended first, so no place of it points into the new text)
        ssedit::Buffer& b = mEd.buffer();
        b.replace(ssedit::Range{ ssedit::Pos{}, b.endPos() }, ssedit::fromUtf8(text));
        mEd.goTo(ssedit::Pos{});
        onEdited();
    }

    // ---- the external editor (LLScriptEdCore::openInExternalEditor, LLScriptEdContainer) ----
    std::string tmpFileName(const std::string& name) const
    {
        // the object's and the item's ids hashed (LLScriptEdContainer::getTmpFileName, STORM-781)
        const std::string id = mObject.asString() + "_" + mItem.asString();
        char hash[33];
        LLMD5 md5(reinterpret_cast<const U8*>(id.c_str()));
        md5.hex_digest(hash);
        const std::string ext = mEd.language() == sssyntax::Lang::Luau ? ".luau" : ".lsl";
        return std::string(LLFile::tmpdir()) + "sl_script_" + (name.empty() ? std::string() : name + "_") + hash + ext;
    }
    bool writeFile(const std::string& path) const
    {
        LLFILE* fp = LLFile::fopen(path, "wb");
        if (!fp)
            return false;
        std::string text = source().text();
        if (text.empty())
            text = " "; // (SL-46889: an empty script stored as one space)
        fputs(text.c_str(), fp);
        fclose(fp);
        return true;
    }
    bool canOpenExternal() const { return !mV.loading && mV.note.empty() && mHasData && !mEd.readOnly() && !mLiveFile; }
    void openExternal()
    {
        if (!canOpenExternal())
            return;
        std::string name = title;
        for (const char c : std::string("<>:\"\\/|?*"))
            name.erase(std::remove(name.begin(), name.end(), c), name.end());
        std::string path = tmpFileName(name);
        if (!writeFile(path))
        {
            path = tmpFileName(std::string());
            writeFile(path);
        }
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        mLiveFile = std::make_unique<LLLiveLSLFile>(path, [self](const std::string& file) -> bool
        {
            const std::shared_ptr<ScriptWindow*> alive = self.lock();
            if (!alive)
                return false;
            llifstream in(file.c_str(), std::ios::binary);
            if (!in.is_open())
                return false;
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            (*alive)->replaceAllText(text);
            (*alive)->saveNow(); // (LLScriptEdContainer::onExternalChange)
            return true;
        });
        mLiveFile->addToEventTimer();
        LLExternalEditor ed;
        LLExternalEditor::EErrorCode status = ed.setCommand("LL_SCRIPT_EDITOR");
        if (status != LLExternalEditor::EC_SUCCESS)
        {
            const std::string msg = status == LLExternalEditor::EC_NOT_SPECIFIED ? LLTrans::getString("ExternalEditorNotSet")
                                                                                 : LLExternalEditor::getErrorMessage(status);
            LLNotificationsUtil::add("GenericAlert", LLSD().with("MESSAGE", msg));
            return;
        }
        status = ed.run(path);
        if (status != LLExternalEditor::EC_SUCCESS)
            LLNotificationsUtil::add("GenericAlert", LLSD().with("MESSAGE", LLExternalEditor::getErrorMessage(status)));
    }
    void closeExternal()
    {
        mLiveFile.reset(); // (the temporary file goes with it, ~LLLiveLSLFile)
        if (!mLogFile.empty())
            LLFile::remove(mLogFile);
        mLogFile.clear();
    }
    // LLScriptEdContainer::logErrorsToFile: with the external editor open, the compile's result next to its file
    void logToFile(const LLSD& lines)
    {
        if (!mLiveFile)
            return;
        mLogFile = mLiveFile->filename() + ".log";
        llofstream file(mLogFile.c_str());
        if (!file.is_open())
            return;
        file << "// " << LLLogChat::timestamp2LogString(0, true) << "\n\n";
        for (LLSD::array_const_iterator l = lines.beginArray(); l != lines.endArray(); ++l)
        {
            std::string m = l->asString();
            LLStringUtil::stripNonprintable(m);
            file << m << "\n";
        }
    }

    // ---- Go to line (LLFloaterGotoLine: a line number, the caret to its start) ----
    void openGoto()
    {
        if (mV.loading || !mV.note.empty())
            return;
        closeFind();
        set(mV.gotoOn, true, "gotoOn");
        set(mV.gotoText, std::string(), "gotoText");
        doOnIdleOneTime([self = std::weak_ptr<ScriptWindow*>(mSelf)]()
        {
            if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                if (Rml::Element* f = (*alive)->doc ? (*alive)->doc->GetElementById("scgoto") : nullptr)
                    f->Focus();
        });
    }
    void closeGoto()
    {
        if (!mV.gotoOn)
            return;
        set(mV.gotoOn, false, "gotoOn");
        mEd.focus(*this);
    }
    void gotoLine()
    {
        std::string t = mV.gotoText;
        LLStringUtil::trim(t);
        S32 line = 0;
        if (t.empty() || !LLStringUtil::convertToS32(t, line) || line < 1)
            return; // (only a line number goes)
        mHistory.jumped(mEd.buffer().cursor());
        mEd.goTo(ssedit::Pos{ size_t(line - 1), 0 });
        closeGoto();
    }

    // ---- experiences (an object's script; LLLiveLSLEditor's Use Experience and its list) ----
    std::string experienceName(const LLUUID& id) const
    {
        const LLSD& e = LLExperienceCache::instance().get(id);
        if (e.isUndefined())
            return LLTrans::getString("LoadingData");
        const std::string name = e[LLExperienceCache::NAME].asString();
        return name.empty() ? LLTrans::getString("ExperienceNameUntitled") : name;
    }
    void experienceRows(std::vector<WhereRow>& rows)
    {
        const bool canChange = mModifiable && mHasData && mExperienceIds.isArray() && mExperienceIds.size() > 0;
        WhereRow head;
        head.label     = word("NewUIScriptExperience");
        head.lineAbove = true;
        head.off       = true;
        head.run       = [] {};
        rows.push_back(std::move(head));
        const std::weak_ptr<ScriptWindow*> self = mSelf;
        auto choose = [self](const LLUUID& id)
        {
            return [self, id]()
            {
                if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                    (*alive)->chooseExperience(id);
            };
        };
        WhereRow none;
        none.label = word("NewUIScriptNoExperience");
        none.check = true;
        none.on    = mExperience.isNull();
        none.off   = !mModifiable;
        none.run   = choose(LLUUID::null);
        rows.push_back(std::move(none));
        bool listed = false;
        if (mExperienceIds.isArray())
            for (LLSD::array_const_iterator it = mExperienceIds.beginArray(); it != mExperienceIds.endArray(); ++it)
            {
                const LLUUID id = it->asUUID();
                WhereRow r;
                r.label = experienceName(id);
                r.check = true;
                r.on    = id == mExperience;
                r.off   = !canChange;
                r.run   = choose(id);
                listed |= r.on;
                rows.push_back(std::move(r));
            }
        if (mExperience.notNull() && !listed) // (one you cannot pick: shown, not offered)
        {
            WhereRow r;
            r.label = experienceName(mExperience);
            r.check = true;
            r.on    = true;
            r.off   = true;
            r.run   = [] {};
            rows.push_back(std::move(r));
        }
        if (mExperience.notNull())
        {
            WhereRow r;
            r.label = word("NewUIScriptExperienceProfile");
            const LLUUID id = mExperience;
            r.run   = [id]() { LLFloaterReg::showInstance("experience_profile", id, true); };
            rows.push_back(std::move(r));
        }
    }
    // LLLiveLSLEditor::experienceChanged / onToggleExperience: a change lets it be saved
    void chooseExperience(const LLUUID& id)
    {
        if (id == mExperience || !mModifiable)
            return;
        mExperience = id;
        mForceSave  = true;
        refresh();
    }

    // Keyword help (Shift+F1; LLScriptEdCore::onBtnDynamicHelp / setHelpPage): the language's word at the caret, or
    // the portal, on the LSL help pages (LSLHelpURL) in the viewer's browser.
    // ---- checks while typing (#703): the script's mistakes marked a moment after typing stops ----
    // On for LSL with the setting on, not with the preprocessor (its text is not plain LSL) nor while its output shows.
    bool checkOn() const
    {
        static LLCachedControl<bool> checkWhileTyping(gSavedSettings, "SlipstreamLSLCheckWhileTyping", true);
        return mHasData && !mPostOn && !preprocActive() && mEd.language() == sssyntax::Lang::LSL && mTarget != "luau" &&
               checkWhileTyping;
    }
    // Each frame: the marks follow the edits (the check's until it runs again); once the text has rested, it does.
    void watchText(F64 now)
    {
        mNow         = now;
        bool changed = false;
        const std::vector<ssedit::Buffer::Change> changes = mEd.buffer().takeChanges();
        mEd.foldsEdited(changes); // (the folds follow the edits until the next build)
        if (!changes.empty() && !mPostOn)
        {
            changed = moveProblems(mCompileProblems, changes);
            changed |= moveProblems(mCheckProblems, changes);
            // the line being typed: the last change's (the caret's, when the change made it: Enter)
            const ssedit::Buffer::Change& c = changes.back();
            const size_t caret = mEd.buffer().cursor().line;
            mEditLine = caret >= c.line && (c.removed == size_t(-1) || caret < c.line + std::max<size_t>(c.added, 1)) ? long(caret) : long(c.line);
        }
        const uint64_t text = mEd.buffer().textVersion();
        if (text != mSeenText)
        {
            mSeenText = text;
            mTextAt   = now;
        }
        if (!checkOn())
        {
            changed |= !mCheckProblems.empty();
            mCheckProblems.clear();
        }
        if (!ideOn())
        {
            mModel.reset();
            if (mFoldsOn) // (SLua, the preprocessed code shown: nothing folds)
                mEd.setFoldable({}, {});
            mFoldsOn = false;
        }
        // once the text rests: the model built again (one for the check and every IDE feature), its problems taken
        if (ideOn() && now - mTextAt >= kCheckRest)
            freshModel();
        if (checkOn() && mModel && mModelBuilt != mProblemsBuilt && now - mTextAt >= kCheckRest)
        {
            mProblemsBuilt = mModelBuilt;
            std::vector<sscodepaint::Problem> found;
            for (const sslsl::Problem& p : mModel->problems())
                found.push_back(sscodepaint::Problem{ p.at.a.line, p.at.a.col, sslsl::lslProblemWords(p), true });
            changed |= found.size() != mCheckProblems.size() ||
                       !std::equal(found.begin(), found.end(), mCheckProblems.begin(), [](const auto& a, const auto& b) {
                           return a.line == b.line && a.col == b.col && a.text == b.text;
                       });
            mCheckProblems = std::move(found);
        }
        // the uses of the name at the caret: again when the caret, the text or the model moved
        if (mEd.buffer().cursor() != mUsesCaret || text != mUsesText || mModelBuilt != mUsesBuild)
        {
            mUsesCaret = mEd.buffer().cursor();
            mUsesText  = text;
            mUsesBuild = mModelBuilt;
            refreshUses();
        }
        // the header's path: again when the caret or the model moved; the list closes when the caret moves in the code
        if (mEd.buffer().cursor() != mCrumbCaret || mModelBuilt != mCrumbBuild || mV.crumbOn != (model() != nullptr))
        {
            mCrumbCaret = mEd.buffer().cursor();
            mCrumbBuild = mModelBuilt;
            refreshCrumb();
        }
        if (mV.outlineOn && mEd.buffer().cursor() != mOutlineCaret)
            closeOutline();
        // a rename whose model points into words made again is taken back
        if (mEd.linking() && mRenameWords != sswords::version())
            mEd.cancelLinked();
        // the line being typed waits; its marks come once the caret leaves it or typing rests
        changed |= heldLine() != mHeld;
        if (changed)
            showProblems();
    }
    long heldLine() const { return ssmarks::heldLine(mEd.buffer().cursor().line, mEditLine, mNow - mTextAt); }

    // ---- the script model (board 29): one, built when the text rests, for the check and every IDE feature ----
    // LSL with its own text in the editor (not SLua, not the preprocessed code shown); the preprocessor on or not.
    bool ideOn() const { return mHasData && !mPostOn && mEd.language() == sssyntax::Lang::LSL && mTarget != "luau"; }
    // The last model built; nullptr when there is none or the words it was built with were made again (it points
    // into sslsl::lslBuiltins(), remade when sswords::version() moves): never read past that.
    const sslsl::Model* model()
    {
        if (mModel && (mModelWords != sswords::version() || !ideOn()))
            mModel.reset();
        return mModel.get();
    }
    // The model of the text as it is now, built at once when the text, the words or the check moved since (for a
    // command: F2, F12, Ctrl+click; never per keystroke).
    const sslsl::Model* freshModel()
    {
        if (!ideOn())
        {
            mModel.reset();
            return nullptr;
        }
        const uint64_t text = mEd.buffer().textVersion();
        if (!mModel || mModelText != text || mModelWords != sswords::version() || mModelChecked != checkOn())
        {
            sslsl::Options o;
            o.check       = checkOn();
            mModel        = std::make_unique<sslsl::Model>(sslsl::Model::build(mEd.buffer().lines(), sslsl::lslBuiltins(), o));
            mModelText    = text;
            mModelWords   = sswords::version();
            mModelChecked = o.check;
            ++mModelBuilt;
            mEd.repaint(); // (the names a click follows)
            // what can fold: the model's (a shut fold kept while its first line still starts one)
            mEd.setFoldable(mModel->folds(), [](size_t count)
            {
                LLStringUtil::format_map_t args;
                args["[COUNT]"] = std::to_string(count);
                return LLTrans::getString("NewUIScriptFoldLines", args);
            });
            mFoldsOn = true;
        }
        return mModel.get();
    }
    // A name's kind in the completion list: "local · integer", "function · vector", "state".
    static std::string kindText(sslsl::SymKind k, sslsl::Type t)
    {
        const char* kind = k == sslsl::SymKind::Local ? "NewUIScriptKindLocal" : k == sslsl::SymKind::Param ? "NewUIScriptKindParam"
                         : k == sslsl::SymKind::Global ? "NewUIScriptKindGlobal" : k == sslsl::SymKind::Function ? "NewUIScriptKindFunction"
                         : "NewUIScriptKindState";
        const std::string type = sslsl::typeWord(t);
        if (type.empty())
            return word(kind);
        LLStringUtil::format_map_t args;
        args["[KIND]"] = word(kind);
        args["[TYPE]"] = type;
        return LLTrans::getString("NewUIScriptKindTyped", args);
    }
    // What pointing at the script's own name says: "Global integer, declared on line 2."
    static std::string about(const sslsl::Symbol& y)
    {
        LLStringUtil::format_map_t args;
        args["[TYPE]"] = sslsl::typeWord(y.type);
        args["[LINE]"] = std::to_string(y.decl.a.line + 1);
        switch (y.kind)
        {
            case sslsl::SymKind::Global: return LLTrans::getString("NewUIScriptAboutGlobal", args);
            case sslsl::SymKind::Local: return LLTrans::getString("NewUIScriptAboutLocal", args);
            case sslsl::SymKind::Param: return LLTrans::getString("NewUIScriptAboutParam", args);
            case sslsl::SymKind::Function: return LLTrans::getString("NewUIScriptAboutFunction", args);
            case sslsl::SymKind::State: return LLTrans::getString("NewUIScriptAboutState", args);
            case sslsl::SymKind::Label: return LLTrans::getString("NewUIScriptAboutLabel", args);
            default: return std::string();
        }
    }
    // Argument hints (board 29): the call around the caret read from the text (no model built per keystroke); the
    // script's own function from the last model, else the language's.
    bool signatureAt(ssedit::Pos caret, SSCodeEditor::SigCard& out)
    {
        if (!ideOn())
            return false;
        sslsl::CallHere c;
        if (!sslsl::callBefore(mEd.buffer().lines(), caret, c))
            return false;
        out.nameAt = c.nameAt;
        if (const sslsl::Model* m = model())
            for (const sslsl::Symbol& y : m->symbols())
                if (y.kind == sslsl::SymKind::Function && y.name == c.name)
                {
                    const sslsl::SigParts s = sslsl::signatureParts(y.type, y.name, y.params, y.paramNames, c.arg);
                    out.before = s.before;
                    out.arg    = s.arg;
                    out.after  = s.after;
                    out.doc    = about(y);
                    return true;
                }
        const sslsl::Builtin* b = sslsl::lslBuiltins().find(ssedit::fromUtf8(c.name));
        if (!b || b->kind != sslsl::Builtin::Kind::Function)
            return false;
        const sslsl::SigParts s = sslsl::signatureParts(b->ret, c.name, b->params, b->paramNames, c.arg);
        out.before = s.before;
        out.arg    = s.arg;
        out.after  = s.after;
        const sswords::Entry* e = sswords::words(sssyntax::Lang::LSL).find(c.name);
        out.doc = e ? sswords::firstLine(e->tip) : std::string();
        return true;
    }
    // Completion's own rows: the script's names in reach that start with what is typed, nearest first (the last model;
    // not the name being declared where the caret is).
    void ownNames(ssedit::Pos at, const std::string& prefix, std::vector<SSCodeEditor::CompItem>& out)
    {
        const sslsl::Model* m = model();
        if (!m)
            return;
        for (const sslsl::NameRow& r : sslsl::ownCompletions(*m, at, prefix, kOwnRows))
        {
            const sslsl::Symbol& y = m->symbols()[size_t(r.symbol)];
            if (y.decl.a <= at && at <= y.decl.b)
                continue;
            SSCodeEditor::CompItem it;
            it.name = r.name;
            it.args = r.params;
            it.kind = kindText(r.kind, r.type);
            it.doc  = about(y);
            it.call = r.kind == sslsl::SymKind::Function;
            out.push_back(std::move(it));
        }
    }
    // The compile's marks and the check's together (the compile's wins on a line both mark; the check's on the line
    // being typed wait), the one shown kept.
    void showProblems()
    {
        mHeld = heldLine();
        if (preprocActive())
            return; // (the preprocessor's compile problems are the preprocessed code's)
        mEd.setProblemTags(word("NewUIScriptWhileTyping"), word("NewUIScriptLastSave"));
        std::vector<sscodepaint::Problem> all = ssmarks::merge(mCompileProblems, mCheckProblems, mHeld);
        int shown = -1;
        const auto& was = mEd.problems();
        const int   at  = mEd.problemShown();
        if (at >= 0 && size_t(at) < was.size())
            for (size_t i = 0; i < all.size(); ++i)
                if (all[i].line == was[size_t(at)].line && all[i].text == was[size_t(at)].text)
                    shown = int(i);
        mEd.setProblems(std::move(all), shown);
        refreshProblems();
    }

    // ---- the preprocessed code (classic's Preprocessed tab): read only, the compile's problems on its lines ----
    // The script's own text (the one edited and saved), whichever is shown.
    ssedit::Buffer&       source() { return mPostOn ? mAside : mEd.buffer(); }
    const ssedit::Buffer& source() const { return mPostOn ? mAside : mEd.buffer(); }
    // The problems on lines: with the preprocessor, the preprocessed code's.
    const std::vector<sscodepaint::Problem>& lineProblems() const { return preprocActive() ? mPostProblems : mEd.problems(); }
    void togglePost() { showPost(!mPostOn); }
    void showPost(bool on)
    {
        if (on == mPostOn || (on && (mPostText.empty() || !preprocActive())))
            return;
        if (mV.findOn)
            mFind.close();
        if (on)
        {
            mPostReadOnly = mEd.readOnly();
            mAside.setText(mPostText);
            mEd.swapBuffer(mAside); // (the source waits in mAside)
            mEd.setReadOnly(true);
            mEd.setProblems(mPostProblems, -1);
        }
        else
        {
            mEd.swapBuffer(mAside);
            mEd.setReadOnly(mPostReadOnly);
            mEd.setProblems({}, -1);
        }
        mPostOn = on;
        refresh();
        refreshWhere();
        mEd.focus(*this);
    }

    // ---- the live help window (LLScriptEdCore::onBtnDynamicHelp: the classic floater_lsl_guide) ----
    // Keyword help: the help window for the word at the caret (the portal when none), opened or brought up.
    void keywordHelp() { keywordHelpFor(mEd.wordAtCaret()); }
    // ... for a word (go to definition on a name of the language)
    void keywordHelpFor(const std::string& helpWord)
    {
        LLFloater* f = mHelp.get();
        if (!f)
        {
            f = new LLFloater(LLSD());
            f->buildFromFile("floater_lsl_guide.xml");
            const std::weak_ptr<ScriptWindow*> self = mSelf;
            auto with = [self](void (*fn)(ScriptWindow&, const LLSD&))
            {
                return [self, fn](LLUICtrl*, const LLSD& v)
                {
                    if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                        fn(**alive, v);
                };
            };
            LLUICtrl* lock = f->getChild<LLUICtrl>("lock_check");
            lock->setValue(gSavedSettings.getBOOL("ScriptHelpFollowsCursor"));
            lock->setCommitCallback([self](LLUICtrl* c, const LLSD&)
            {
                gSavedSettings.setBOOL("ScriptHelpFollowsCursor", c->getValue().asBoolean());
                if (const std::shared_ptr<ScriptWindow*> alive = self.lock())
                    (*alive)->mHelpWord.clear(); // (LLScriptEdCore::onCheckLock: shown again when it follows)
            });
            LLComboBox* combo = f->getChild<LLComboBox>("history_combo");
            for (const sswords::Entry& e : sswords::words(mEd.language()).entries)
                if (!e.god)
                    combo->add(e.name);
            combo->sortByName();
            combo->setCommitCallback(with([](ScriptWindow& w, const LLSD&)
            {
                if (LLFloater* h = w.mHelp.get())
                    w.setHelpPage(h->getChild<LLComboBox>("history_combo")->getValue().asString());
            }));
            f->getChild<LLButton>("back_btn")->setCommitCallback(with([](ScriptWindow& w, const LLSD&)
            {
                if (LLFloater* h = w.mHelp.get())
                    h->getChild<LLMediaCtrl>("lsl_guide_html")->navigateBack();
            }));
            f->getChild<LLButton>("fwd_btn")->setCommitCallback(with([](ScriptWindow& w, const LLSD&)
            {
                if (LLFloater* h = w.mHelp.get())
                    h->getChild<LLMediaCtrl>("lsl_guide_html")->navigateForward();
            }));
            f->getChild<LLMediaCtrl>("lsl_guide_html")->setAlwaysRefresh(true);
            mHelp        = f->getHandle();
            mHelpHistory = 0;
            f->center();
        }
        f->setVisible(true);
        f->setFrontmost(true);
        mHelpWord = helpWord;
        mHelpNext.clear();
        setHelpPage(mHelpWord);
    }
    // Each frame (LLScriptEdCore::updateDynamicHelp): Back / Forward as the page allows; following the cursor, the
    // word the caret rests on for a second is shown (the page stays while the caret is on none).
    void followHelp(F64 now)
    {
        LLFloater* f = mHelp.get();
        if (!f || !f->getVisible())
            return;
        LLMediaCtrl* browser = f->getChild<LLMediaCtrl>("lsl_guide_html");
        f->getChildView("back_btn")->setEnabled(browser->canNavigateBack());
        f->getChildView("fwd_btn")->setEnabled(browser->canNavigateForward());
        if (!gSavedSettings.getBOOL("ScriptHelpFollowsCursor"))
            return;
        const std::string w = mEd.wordAtCaret();
        if (w.empty() || w == mHelpWord)
        {
            mHelpNext.clear();
            return;
        }
        if (w != mHelpNext)
        {
            mHelpNext   = w;
            mHelpNextAt = now;
            return;
        }
        if (now - mHelpNextAt > kHelpRest)
        {
            mHelpWord = w;
            mHelpNext.clear();
            setHelpPage(w);
        }
    }
    // LLScriptEdCore::setHelpPage / addHelpItemToHistory: the page, and the word at the top of the list's history.
    void setHelpPage(const std::string& w)
    {
        LLFloater* f = mHelp.get();
        if (!f)
            return;
        LLUIString url = gSavedSettings.getString("LSLHelpURL");
        url.setArg("[LSL_STRING]", w.empty() ? std::string("LSL_Portal") : w);
        if (!w.empty())
        {
            LLComboBox* combo = f->getChild<LLComboBox>("history_combo");
            if (mHelpHistory == 0)
                combo->addSeparator(ADD_TOP);
            while (mHelpHistory > kHelpHistory - 1)
            {
                combo->remove(mHelpHistory - 1);
                --mHelpHistory;
            }
            combo->setSimple(w);
            const S32 at = combo->getCurrentIndex();
            if (at >= 0 && at < mHelpHistory) // (already in the history: up to the top)
            {
                combo->remove(at);
                --mHelpHistory;
            }
            combo->add(w, LLSD(w), ADD_TOP);
            combo->selectFirstItem();
            ++mHelpHistory;
        }
        f->getChild<LLMediaCtrl>("lsl_guide_html")->navigateTo(url.getString());
    }
    void closeHelp()
    {
        if (LLFloater* f = mHelp.get())
            f->closeFloater();
        mHelp.markDead();
    }

    // ---- the editor's own menu ----
    void contextMenu(float x, float y)
    {
        std::vector<ssparts::MenuRow> rows = mEd.contextRows();
        ssparts::MenuRow find;
        find.label = word("NewUIScriptFindRow");
        find.keys  = "Ctrl+F";
        find.sep   = true;
        find.run   = [this]() { openFind(); };
        rows.push_back(std::move(find));
        showMenu(std::move(rows), x, y);
    }

    void revert()
    {
        // (LLScriptEdCore::onBtnUndoChanges: back to the saved text)
        showPost(false);
        while (mEd.buffer().modified() && mEd.buffer().canUndo())
            mEd.undo();
        refresh();
    }

    LLUUID                             mItem, mObject;
    ssscriptv::View                    mV;
    SSCodeEditor                       mEd;
    ssparts::Events                    mEvents;
    std::shared_ptr<ScriptWindow*>     mSelf;
    bool                               mStarted = false, mClosed = false;
    bool                               mHasData = false, mModifiable = false, mForceSave = false;
    bool                               mAskedRunning = false, mHaveRunning = false, mSaving = false, mCloseAfterSave = false;
    int                                mPending = 0;
    std::string                        mTarget = "mono";
    LLPointer<LLViewerInventoryItem>   mLiveItem;
    LLUUID                             mExperience;
    LLSD                               mExperienceIds;
    std::unique_ptr<FSLSLPreprocessor> mPreproc;       // the LSL preprocessor, when it was on at the open
    boost::signals2::scoped_connection mPreprocToggle; // ... toggled meanwhile: a word that it waits for a reopen
    std::unique_ptr<LLLiveLSLFile>     mLiveFile;      // open in the external editor: its file, watched
    ssedit::Buffer                     mAside{ ssedit::Mode::Code, ssedit::kScriptMaxBytes }; // the text not shown
    std::string                        mPostText;      // the preprocessor's output (the loaded one, the last saved)
    std::vector<sscodepaint::Problem>  mPostProblems;  // the compile's problems on its lines
    std::vector<sscodepaint::Problem>  mCompileProblems; // the last compile's, moved by edits since (no preprocessor)
    std::vector<sscodepaint::Problem>  mCheckProblems;   // the check's (checks while typing)
    uint64_t                           mSeenText = 0;
    std::unique_ptr<sslsl::Model>      mModel;          // the script read (board 29): the check's and every feature's
    uint64_t                           mModelText = 0, mModelWords = 0; // the text and the words it was built from
    uint64_t                           mModelBuilt = 0, mProblemsBuilt = 0; // builds made; the one the marks came from
    bool                               mModelChecked = false; // built with the check (its problems)
    sslsl::History                     mHistory;        // where the caret was before each jump (not saved)
    std::unordered_map<size_t, std::vector<ssedit::Range>> mFollowable; // a line's names to follow, this build's
    uint64_t                           mFollowableBuild = 0;
    std::vector<sslsl::OutlineRow>     mOutline;        // the outline's list as shown (its rows, headings included)
    size_t                             mOutlineHot = 0; // the row Enter goes to
    ssedit::Pos                        mOutlineCaret;   // the caret when it opened (a move in the code closes it)
    ssedit::Pos                        mCrumbCaret;     // what the header's path was found for
    uint64_t                           mCrumbBuild = 0;
    uint64_t                           mRenameWords = 0; // the words a rename's model was built with
    bool                               mFoldsOn = false; // the editor has the model's folds
    ssedit::Pos                        mUsesCaret;      // what the uses were found for
    uint64_t                           mUsesText = 0, mUsesBuild = 0;
    long                               mEditLine = -1;  // the last edited line (its check marks wait while typed)
    long                               mHeld = -1;      // the line whose check marks wait now
    F64                                mNow = 0.0;      // this frame's time (watchText)
    F64                                mTextAt = 0.0;   // when the text last changed
    bool                               mPostOn = false, mPostReadOnly = false;
    LLHandle<LLFloater>                mHelp;          // the live help window (the classic floater_lsl_guide)
    std::string                        mHelpWord;      // the word it shows
    std::string                        mHelpNext;      // the word the caret came to (shown once it rests there)
    F64                                mHelpNextAt = 0.0;
    S32                                mHelpHistory = 0; // the words at the top of its list
    std::string                        mLogFile;       // ... and its compile log
    int                                mProblemAt = -1;
    std::vector<std::string>           mLoose;    // the last compile's messages with no line
    sscodefind::Find<ssscriptv::View>  mFind{ *this, mEd, mV };
    F64                                mNextRefresh = 0.0;
};

ScriptWindow* findScript(const LLUUID& item, const LLUUID& object)
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (ScriptWindow* s = ScriptWindow::of(w); s && s->itemId() == item && (object.isNull() || s->objectId() == object))
            return s;
    return nullptr;
}

// The request's script: preview_script's key is its item (yours); preview_scriptedit's the taskid and itemid.
void keyOf(const std::string& floater, const LLSD& key, LLUUID& item, LLUUID& object)
{
    object.setNull();
    if (key.has("itemid"))
    {
        item = key["itemid"].asUUID();
        if (floater == "preview_scriptedit" || key.has("taskid"))
            object = key["taskid"].asUUID();
    }
    else
        item = key.asUUID();
}

void showScriptNow(const std::string& floater, const LLSD& key, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    LLUUID item, object;
    keyOf(floater, key, item, object);
    if (!windows.active() || item.isNull() || !LLFloaterReg::canShowInstance(floater, key))
        return;
    ScriptWindow* open = findScript(item, object);
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        if (open->closeRequested())
            windows.close(open);
        return;
    }
    SSNewUI::instance().releaseClassicKeyboard(); // (opened from a Build window's Contents: the list let it go)
    if (open)
        windows.open(open->kind, open->arg, false);
    else
        windows.open(kKind, argFor(item, object), true);
}
} // namespace

bool ssNewUIShowScript(const std::string& floater, const LLSD& key, bool toggle)
{
    if (!ssroute::opensNative(kKind, SSNewUIWindows::instance().routeState()))
        return false;
    LLUUID item, object;
    keyOf(floater, key, item, object);
    if (item.isNull() || !LLFloaterReg::canShowInstance(floater, key))
        return true; // refused as the classic editor would be: nothing opens
    if (floater == "preview_scriptedit")
    {
        // LLTaskLSLBridge::openItem: an object you cannot change opens nothing
        LLViewerObject* o = gObjectList.findObject(object);
        if (!o || !(o->permModify() || gAgent.isGodlike()))
            return true;
    }
    // Opened at the next idle: asked for from inside RmlUi clicks (the native Inventory's rows), as the previews.
    doOnIdleOneTime([floater, key, toggle]() { showScriptNow(floater, key, toggle); });
    return true;
}

bool ssNewUIIsScript(const SSNewUIWindow* w) { return w && w->kind == kKind; }

void ssNewUIHideScript(const LLUUID& item, bool noSaving)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (item.isNull() || !windows.active())
        return;
    if (ScriptWindow* s = findScript(item, LLUUID::null))
    {
        s->mForceClose = noSaving;
        if (noSaving || s->closeRequested())
            windows.close(s);
    }
}

void ssNewUIOpenClassicScript(SSNewUIWindow* w)
{
    ScriptWindow* s = ScriptWindow::of(w);
    if (!s || !s->closeRequested()) // (unsaved changes ask first)
        return;
    const LLUUID item = s->itemId(), object = s->objectId();
    SSNewUIWindows::instance().close(s);
    SSNewUIClassicProfile classic; // (the routing table's bypass: the classic floater itself opens)
    if (object.isNull())
    {
        LLFloaterReg::showInstance("preview_script", LLSD(item), TAKE_FOCUS_YES);
        return;
    }
    LLSD key;
    key["taskid"] = object;
    key["itemid"] = item;
    if (LLLiveLSLEditor* e = LLFloaterReg::showTypedInstance<LLLiveLSLEditor>("preview_scriptedit", key, TAKE_FOCUS_YES))
    {
        LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->getFirstRootNode(nullptr, true);
        if (node && node->mValid)
            e->setObjectName(node->mName);
        e->setObjectID(object);
    }
}

void ssNewUIScriptRunningReply(const LLUUID& object, const LLUUID& item, bool running, bool mono, bool luau, bool luauLanguage)
{
    SLObjectContents::scriptRunningReply(object, item, running); // the Edit window's Content tab (its running / stopped)
    if (!SSNewUIWindows::instance().active())
        return;
    if (ScriptWindow* s = findScript(item, object); s && s->objectId() == object)
        s->runningReply(running, mono, luau, luauLanguage);
}

void ssNewUIRegisterScript(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Script";
    k.place   = { 96.f, 72.f, 640.f, 560.f };
    k.minW    = 420.f;
    k.minH    = 260.f;
    k.multi   = true;  // one per script
    k.restore = false; // not reopened at login (as the classic editors)
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        LLUUID item, object;
        parseArg(arg, item, object);
        return std::make_unique<ScriptWindow>(item, object);
    };
    windows.registerKind(k);
}
