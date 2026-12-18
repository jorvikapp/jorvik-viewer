// #703 The script window's data model (board 28b, data model "script") and its document. RmlUi only, no viewer
// code: the controller (ssnewuiscript.cpp) fills it from the classic script paths, the lab (rmluilab_newui.cpp) from
// a sample, through the same bind(). Every word shown comes from strings.xml (NewUIScript*; the defaults here are the
// English, for the lab).
//
// The window: the header (the script icon, its name, where it is and whether it changed, as the framework's status
// word), the find bar (or Go to line) over the code when it is open, the editor (ssnewuicodeview.h), the footer: the problems' count
// (a click goes to the next), "Not saved", the compile target and the line, Running and Reset for a script in an
// object, Save.
#pragma once

#include "ssnewuicodeview.h"
#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <string_view>
#include <vector>

namespace ssscriptv
{
// A row of the outline's list (Go to a name): a heading, a name with its type (or, found by typing, its state and line).
struct OutlineRowView
{
    std::string name, type;
    bool        cap = false, ev = false, hot = false;
    bool        operator==(const OutlineRowView& o) const
    {
        return name == o.name && type == o.type && cap == o.cap && ev == o.ev && hot == o.hot;
    }
};

struct Words
{
    std::string find = "Find", replaceWith = "Replace with", replace = "Replace", all = "All", reset = "Reset",
                save = "Save", notSaved = "Not saved", loading = "Loading the script…", noMatches = "No matches",
                lineNumber = "Line number", go = "Go", external = "Open in the external editor", outlineFind = "Go to a name";
};

struct View
{
    Words                  w;
    sscodeview::EditorView ed;
    bool                   loading = false;
    std::string            note;               // instead of the code: it cannot be shown (no permission, not found)
    std::string            status;             // the footer's word: saving, saved, a problem with no line (an upload's)
    bool                   statusBad = false;
    // the find bar
    bool        findOn = false;
    std::string findText, replaceText, findCount; // "3 of 7", "No matches"
    bool        replaceOn = true;                  // the text can change
    // Go to line (the same place as the find bar, one of them at a time)
    bool        gotoOn = false;
    std::string gotoText;
    // the footer
    std::string problems;                         // "1 problem", "" for none
    std::string problemsWhy;                      // beside it: how many of each kind ("1 while typing, 1 from the last save")
    std::string notChecked;                       // where the count would be: the check does not run (the preprocessor on)
    bool        notSaved = false;
    std::string where;                            // "Mono · line 14"
    bool        whereOn = false;                  // its compile target can change (a click opens the targets)
    bool        inObject = false, running = false, runningOn = false, resetOn = false;
    std::string runLabel = "Running";             // "Running", or why it cannot ("Public objects cannot run scripts")
    bool        saveOn = false;
    bool        extOn = false;   // the external editor can open (the footer's button; the more menu's row too)
    // the outline (board 29): where the caret is, in the header ("default > timer"; "Outline" outside every body), and
    // the list it opens (Go to a name)
    bool                        crumbOn = false, outlineOn = false;
    std::string                 crumb, crumbEnd, crumbTip; // crumbEnd: the deeper part ("" none)
    std::string                 outlineText, outlineCount, outlineKeys;
    std::vector<OutlineRowView> outlineRows;
};

inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    bool ok = sscodeview::bindEditor(m, v.ed);
    ok &= bool(m.Bind("wFind", &v.w.find));
    ok &= bool(m.Bind("wReplaceWith", &v.w.replaceWith));
    ok &= bool(m.Bind("wReplace", &v.w.replace));
    ok &= bool(m.Bind("wAll", &v.w.all));
    ok &= bool(m.Bind("wReset", &v.w.reset));
    ok &= bool(m.Bind("wSave", &v.w.save));
    ok &= bool(m.Bind("wNotSaved", &v.w.notSaved));
    ok &= bool(m.Bind("wLoading", &v.w.loading));
    ok &= bool(m.Bind("wLineNumber", &v.w.lineNumber));
    ok &= bool(m.Bind("wGo", &v.w.go));
    ok &= bool(m.Bind("gotoOn", &v.gotoOn));
    ok &= bool(m.Bind("gotoText", &v.gotoText));
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("note", &v.note));
    ok &= bool(m.Bind("findOn", &v.findOn));
    ok &= bool(m.Bind("findText", &v.findText));
    ok &= bool(m.Bind("replaceText", &v.replaceText));
    ok &= bool(m.Bind("findCount", &v.findCount));
    ok &= bool(m.Bind("replaceOn", &v.replaceOn));
    ok &= bool(m.Bind("problems", &v.problems));
    ok &= bool(m.Bind("problemsWhy", &v.problemsWhy));
    ok &= bool(m.Bind("notChecked", &v.notChecked));
    ok &= bool(m.Bind("notSaved", &v.notSaved));
    ok &= bool(m.Bind("where", &v.where));
    ok &= bool(m.Bind("whereOn", &v.whereOn));
    ok &= bool(m.Bind("status", &v.status));
    ok &= bool(m.Bind("statusBad", &v.statusBad));
    ok &= bool(m.Bind("runLabel", &v.runLabel));
    ok &= bool(m.Bind("inObject", &v.inObject));
    ok &= bool(m.Bind("running", &v.running));
    ok &= bool(m.Bind("runningOn", &v.runningOn));
    ok &= bool(m.Bind("resetOn", &v.resetOn));
    ok &= bool(m.Bind("saveOn", &v.saveOn));
    ok &= bool(m.Bind("extOn", &v.extOn));
    ok &= bool(m.Bind("wExternal", &v.w.external));
    ok &= bool(m.Bind("wOutlineFind", &v.w.outlineFind));
    if (auto r = m.RegisterStruct<OutlineRowView>())
    {
        r.RegisterMember("name", &OutlineRowView::name);
        r.RegisterMember("type", &OutlineRowView::type);
        r.RegisterMember("cap", &OutlineRowView::cap);
        r.RegisterMember("ev", &OutlineRowView::ev);
        r.RegisterMember("hot", &OutlineRowView::hot);
    }
    m.RegisterArray<std::vector<OutlineRowView>>();
    ok &= bool(m.Bind("crumbOn", &v.crumbOn));
    ok &= bool(m.Bind("crumb", &v.crumb));
    ok &= bool(m.Bind("crumbEnd", &v.crumbEnd));
    ok &= bool(m.Bind("crumbTip", &v.crumbTip));
    ok &= bool(m.Bind("outlineOn", &v.outlineOn));
    ok &= bool(m.Bind("outlineText", &v.outlineText));
    ok &= bool(m.Bind("outlineCount", &v.outlineCount));
    ok &= bool(m.Bind("outlineKeys", &v.outlineKeys));
    ok &= bool(m.Bind("outlineRows", &v.outlineRows));
    ok &= ssparts::bindEvent(m, "pvev", dispatch);
    return ok;
}

// The script window (data model "script").
inline const char* kScriptRml = R"rml(<rml><head><title>script</title><style>
.wtic { display: block; decorator: llimage(NewUI_Scripts_Icon solid); }
STYLE
#scbody { display: flex; flex-direction: column; gap: 8dp; padding: 0 10dp 10dp; }
.scfind { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 auto; }
.scfind .field { flex: 0 0 200dp; }
.scfind .field.scline { flex: 0 0 120dp; }
.scfind .count { font-size: $fontCaption; color: $muted; white-space: nowrap; }
.nbtn.ext { display: flex; align-items: center; justify-content: center; min-width: 0; width: $controlH; padding: 0; }
.nbtn.ext .xic { display: block; width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_External_Icon solid); image-color: $text; }
.scib { display: block; width: 22dp; height: 22dp; flex: 0 0 22dp; border-radius: 6dp; cursor: pointer; }
.scib:hover { background-color: $hover; }
.scib .i { display: block; width: 12dp; height: 12dp; margin: 5dp; image-color: $muted; }
.scib .i.up { decorator: llimage(NewUI_ChevronUp_Icon solid); }
.scib .i.down { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.scib .i.x { decorator: llimage(NewUI_Close_Icon solid); }
.cewrap { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; }
.scnote { display: block; padding: 16dp; color: $muted; }
.scprob { display: flex; flex-direction: row; align-items: center; gap: 5dp; height: 22dp; padding: 0 8dp; border-radius: 6dp;
          background-color: #ff8a801a; color: $bad; font-size: 12dp; font-weight: $weightStrong; cursor: pointer; }
.scprobic { display: block; width: 12dp; height: 12dp; decorator: llimage(NewUI_Info_Icon solid); image-color: $bad; }
.wfoot .cap { font-size: $fontCaption; color: $muted; white-space: nowrap; }
.wfoot .scst { overflow: hidden; text-overflow: ellipsis; }
.wfoot .scst.bad { color: $bad; }
.scwhere.on { cursor: pointer; }
.scwhere.on:hover { color: $text; }
.sccrumb { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 1 auto; min-width: 0; height: 20dp; padding: 0 6dp 0 8dp;
           border: 1dp $border; border-radius: 6dp; background-color: $chip; font-family: DejaVu Sans Mono; font-size: 12dp;
           line-height: 20dp; color: $muted; white-space: nowrap; cursor: pointer; }
.sccrumb:hover { color: $text; }
.sccrumb.on { background-color: $selected; border-color: $borderStrong; }
.sccrumb .here { color: $text; }
.sccrumb .chev { display: block; width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.sccrumb .dn { display: block; width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.scoutline { display: flex; flex-direction: column; position: absolute; left: 60dp; top: 36dp; width: 260dp; max-height: 360dp; z-index: 24;
             box-sizing: border-box; padding: 4dp; border-radius: 12dp; border: 1dp $borderStrong; background-color: $solidRaised; }
.scoutline .field { flex: 0 0 auto; margin-bottom: 2dp; }
.scoutline .kbd, .scoutline .count { font-size: $fontCaption; color: $muted; white-space: nowrap; }
.scolist { display: block; flex: 1 1 auto; min-height: 0; overflow-y: auto; }
.ocap { display: block; padding: 6dp 8dp 2dp; font-size: 11dp; line-height: 14dp; color: $muted; }
.orow { display: flex; flex-direction: row; align-items: center; gap: 8dp; height: 22dp; padding: 0 8dp; border-radius: 6dp;
        font-family: DejaVu Sans Mono; font-size: 12dp; line-height: 22dp; color: $text; white-space: nowrap; cursor: pointer; }
.orow:hover { background-color: $hover; }
.orow.hot { background-color: $selected; }
.orow.ev { padding-left: 22dp; }
.orow .t { margin-left: auto; font-family: Inter; font-size: 11dp; color: $muted; }
.scrun { display: flex; flex-direction: row; align-items: center; gap: 6dp; font-size: 12dp; cursor: pointer; }
</style></head><body><div data-model="script" class="wframe">
<whead><div class="sccrumb" data-if="crumbOn" data-class-on="outlineOn" data-attr-title="crumbTip" data-event-click="pvev('outline')"><span data-class-here="crumbEnd == ''">{{crumb}}</span><div class="chev" data-if="crumbEnd != ''"></div><span class="here" data-if="crumbEnd != ''">{{crumbEnd}}</span><div class="dn"></div></div></whead>
<div class="scoutline" data-if="outlineOn">
  <div class="field wsearch"><div class="sico"></div><input id="scoutline" class="bare" type="text" data-value="outlineText" data-event-change="pvev('outlineType')" data-attr-placeholder="wOutlineFind"/><span class="kbd" data-if="outlineText == ''">{{outlineKeys}}</span><span class="count" data-if="outlineText != ''">{{outlineCount}}</span></div>
  <div class="scolist">
    <div data-for="r, i : outlineRows">
      <div class="ocap" data-if="r.cap">{{r.name}}</div>
      <div class="orow" data-if="!r.cap" data-class-ev="r.ev" data-class-hot="r.hot" data-event-click="pvev('outlinePick', i)"><span>{{r.name}}</span><span class="t">{{r.type}}</span></div>
    </div>
  </div>
</div>
<div id="scbody" class="wbody">
  <div class="scfind" data-if="findOn">
    <div class="field wsearch"><div class="sico"></div><input id="scfind" class="bare" type="text" data-value="findText" data-event-change="pvev('findType')" data-attr-placeholder="wFind"/><span class="count">{{findCount}}</span></div>
    <div class="scib" data-event-click="pvev('findPrev')"><div class="i up"></div></div>
    <div class="scib" data-event-click="pvev('findNext')"><div class="i down"></div></div>
    <div class="field" data-if="replaceOn"><input id="screplace" class="bare" type="text" data-value="replaceText" data-attr-placeholder="wReplaceWith"/></div>
    <div class="nbtn sm" data-if="replaceOn" data-event-click="pvev('replace')">{{wReplace}}</div>
    <div class="nbtn sm" data-if="replaceOn" data-event-click="pvev('replaceAll')">{{wAll}}</div>
    <div class="scib" data-event-click="pvev('findClose')"><div class="i x"></div></div>
  </div>
  <div class="scfind" data-if="gotoOn">
    <div class="field scline"><input id="scgoto" class="bare" type="text" data-value="gotoText" data-attr-placeholder="wLineNumber"/></div>
    <div class="nbtn sm" data-event-click="pvev('gotoGo')">{{wGo}}</div>
    <div class="scib" data-event-click="pvev('gotoClose')"><div class="i x"></div></div>
  </div>
  <span class="scnote" data-if="loading">{{wLoading}}</span>
  <span class="scnote" data-if="!loading &amp;&amp; note != ''">{{note}}</span>
  EDITOR
</div>
<div class="wfoot">
  <div class="scprob" data-if="problems != ''" data-event-click="pvev('problems')"><div class="scprobic"></div><span>{{problems}}</span></div>
  <span class="cap" data-if="problems != '' &amp;&amp; problemsWhy != ''">{{problemsWhy}}</span>
  <span class="cap" data-if="problems == '' &amp;&amp; notChecked != ''">{{notChecked}}</span>
  <span class="cap" data-if="notSaved">{{wNotSaved}}</span>
  <span class="cap scst" data-if="status != ''" data-class-bad="statusBad">{{status}}</span>
  <div class="spacer"></div>
  <span class="cap scwhere" data-class-on="whereOn" data-event-click="pvev('target')">{{where}}</span>
  <div class="scrun" data-if="inObject" data-class-off="!runningOn" data-event-click="pvev('running')"><div class="toggle" data-class-on="running"><div class="knob"></div></div><span>{{runLabel}}</span></div>
  <div class="nbtn" data-if="inObject" data-class-off="!resetOn" data-event-click="pvev('reset')">{{wReset}}</div>
  <div class="nbtn ext" data-attr-title="wExternal" data-class-off="!extOn" data-event-click="pvev('external')"><div class="xic"></div></div>
  <div class="nbtn" data-class-accent="saveOn" data-class-off="!saveOn" data-event-click="pvev('save')">{{wSave}}</div>
</div>
<wgrip/>
</div></body></rml>)rml";

inline std::string scriptRml()
{
    std::string s = kScriptRml;
    auto put = [&](const char* at, const std::string& what)
    {
        if (const size_t i = s.find(at); i != std::string::npos)
            s.replace(i, std::char_traits<char>::length(at), what);
    };
    put("STYLE", sscodeview::kEditorStyle);
    put("EDITOR", R"rml(<div class="cewrap" data-if="!loading &amp;&amp; note == ''">)rml" + sscodeview::editorRml("pvev") + "</div>");
    return s;
}
} // namespace ssscriptv
