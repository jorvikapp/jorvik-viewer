// #703 The notecard window's data model (board 28b, data model "notecard") and its document. RmlUi only, no viewer
// code: the controller (ssnewuinotecard.cpp) fills it from the classic notecard paths, the lab (rmluilab_newui.cpp)
// from a sample, through the same bind(). Every word shown comes from strings.xml (NewUINotecard*, NewUIScript* for
// the find bar's; the defaults here are the English, for the lab).
//
// The window: the header (the notecard icon, its name, where it is, whether it changed), the description (a field while
// editing one that may change, else a line), the find bar over the text when it is open, the text (ssnewuicodeview.h, wrapped; the reading view at a reading size, no box), the footer.
// Reading: who made it (a click opens their profile), then Edit (it may change) or Keep a copy (in an object, it may
// not change). Editing: the size against the notecard limit, the status word, Save.
#pragma once

#include "ssnewuicodeview.h"
#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <string_view>

namespace ssnotecardv
{
struct Words
{
    std::string find = "Find", replaceWith = "Replace with", replace = "Replace", all = "All", save = "Save",
                edit = "Edit", keepCopy = "Keep a copy", loading = "Loading the notecard…",
                descHint = "Add a description", external = "Open in the external editor";
};

struct View
{
    Words                  w;
    sscodeview::EditorView ed;
    bool                   loading = false;
    std::string            note;      // instead of the text: it cannot be shown (no permission, not found, gone)
    bool                   reading = false;
    // the description (LLPreview's desc): edited in place while editing when it may change, else a line of text
    std::string desc;
    bool        descEdit = false;
    // the find bar
    bool        findOn = false;
    std::string findText, replaceText, findCount;
    bool        replaceOn = true;
    // the footer
    std::string by;                   // "By" (reading), the creator's name after it
    std::string creator;
    bool        creatorOn = false;    // a click opens the profile
    bool        editOn = false;       // reading: Edit (it may change)
    bool        keepOn = false;       // reading: Keep a copy (in an object, it may not change)
    std::string size;                 // editing: "92 bytes of 64 KB"
    bool        sizeBad = false;      // at the limit
    std::string status;               // saving, saved, a problem
    bool        statusBad = false;
    bool        saveOn = false;
    bool        extOn = false;        // editing: the external editor can open (the footer's button)
};

inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    bool ok = sscodeview::bindEditor(m, v.ed);
    ok &= bool(m.Bind("wFind", &v.w.find));
    ok &= bool(m.Bind("wReplaceWith", &v.w.replaceWith));
    ok &= bool(m.Bind("wReplace", &v.w.replace));
    ok &= bool(m.Bind("wAll", &v.w.all));
    ok &= bool(m.Bind("wSave", &v.w.save));
    ok &= bool(m.Bind("wEdit", &v.w.edit));
    ok &= bool(m.Bind("wKeepCopy", &v.w.keepCopy));
    ok &= bool(m.Bind("wLoading", &v.w.loading));
    ok &= bool(m.Bind("wDescHint", &v.w.descHint));
    ok &= bool(m.Bind("desc", &v.desc));
    ok &= bool(m.Bind("descEdit", &v.descEdit));
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("note", &v.note));
    ok &= bool(m.Bind("reading", &v.reading));
    ok &= bool(m.Bind("findOn", &v.findOn));
    ok &= bool(m.Bind("findText", &v.findText));
    ok &= bool(m.Bind("replaceText", &v.replaceText));
    ok &= bool(m.Bind("findCount", &v.findCount));
    ok &= bool(m.Bind("replaceOn", &v.replaceOn));
    ok &= bool(m.Bind("by", &v.by));
    ok &= bool(m.Bind("creator", &v.creator));
    ok &= bool(m.Bind("creatorOn", &v.creatorOn));
    ok &= bool(m.Bind("editOn", &v.editOn));
    ok &= bool(m.Bind("keepOn", &v.keepOn));
    ok &= bool(m.Bind("ncSize", &v.size));
    ok &= bool(m.Bind("ncSizeBad", &v.sizeBad));
    ok &= bool(m.Bind("status", &v.status));
    ok &= bool(m.Bind("statusBad", &v.statusBad));
    ok &= bool(m.Bind("saveOn", &v.saveOn));
    ok &= bool(m.Bind("extOn", &v.extOn));
    ok &= bool(m.Bind("wExternal", &v.w.external));
    ok &= ssparts::bindEvent(m, "pvev", dispatch);
    return ok;
}

// The notecard window (data model "notecard").
inline const char* kNotecardRml = R"rml(<rml><head><title>notecard</title><style>
.wtic { display: block; decorator: llimage(Inv_Notecard solid); }
STYLE
#ncbody { display: flex; flex-direction: column; gap: 8dp; padding: 0 10dp 10dp; }
.scfind { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 auto; }
.scfind .field { flex: 0 0 200dp; }
.scfind .count { font-size: $fontCaption; color: $muted; white-space: nowrap; }
.scib { display: block; width: 22dp; height: 22dp; flex: 0 0 22dp; border-radius: 6dp; cursor: pointer; }
.scib:hover { background-color: $hover; }
.scib .i { display: block; width: 12dp; height: 12dp; margin: 5dp; image-color: $muted; }
.scib .i.up { decorator: llimage(NewUI_ChevronUp_Icon solid); }
.scib .i.down { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.scib .i.x { decorator: llimage(NewUI_Close_Icon solid); }
.ncdesc { flex: 0 0 auto; margin-top: 4dp; }
.ncdtext { display: block; flex: 0 0 auto; padding: 0 4dp; font-size: $fontCaption; color: $muted; }
.cewrap { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; }
.scnote { display: block; padding: 16dp; color: $muted; }
.nbtn.ext { display: flex; align-items: center; justify-content: center; min-width: 0; width: $controlH; padding: 0; }
.nbtn.ext .xic { display: block; width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_External_Icon solid); image-color: $text; }
.wfoot .cap { font-size: $fontCaption; color: $muted; white-space: nowrap; }
.wfoot .cap.bad { color: $bad; }
.wfoot .scst { overflow: hidden; text-overflow: ellipsis; }
.c-link { color: $accent; text-decoration: underline; }
.ced.read .c-link { cursor: pointer; }
.nclink { color: $accent; }
.nclink.on { cursor: pointer; }
.nclink.on:hover { text-decoration: underline; }
</style></head><body><div data-model="notecard" class="wframe">
<whead/>
<div id="ncbody" class="wbody">
  <div class="field ncdesc" data-if="!reading &amp;&amp; descEdit &amp;&amp; !loading &amp;&amp; note == ''"><input id="ncdesc" class="bare" type="text" maxlength="127" data-value="desc" data-event-blur="pvev('descDone')" data-attr-placeholder="wDescHint"/></div>
  <span class="ncdtext" data-if="(reading || !descEdit) &amp;&amp; desc != '' &amp;&amp; !loading &amp;&amp; note == ''">{{desc}}</span>
  <div class="scfind" data-if="findOn">
    <div class="field wsearch"><div class="sico"></div><input id="scfind" class="bare" type="text" data-value="findText" data-event-change="pvev('findType')" data-attr-placeholder="wFind"/><span class="count">{{findCount}}</span></div>
    <div class="scib" data-event-click="pvev('findPrev')"><div class="i up"></div></div>
    <div class="scib" data-event-click="pvev('findNext')"><div class="i down"></div></div>
    <div class="field" data-if="replaceOn"><input id="screplace" class="bare" type="text" data-value="replaceText" data-attr-placeholder="wReplaceWith"/></div>
    <div class="nbtn sm" data-if="replaceOn" data-event-click="pvev('replace')">{{wReplace}}</div>
    <div class="nbtn sm" data-if="replaceOn" data-event-click="pvev('replaceAll')">{{wAll}}</div>
    <div class="scib" data-event-click="pvev('findClose')"><div class="i x"></div></div>
  </div>
  <span class="scnote" data-if="loading">{{wLoading}}</span>
  <span class="scnote" data-if="!loading &amp;&amp; note != ''">{{note}}</span>
  EDITOR
</div>
<div class="wfoot" data-if="reading">
  <span class="cap" data-if="creator != ''">{{by}} <span class="nclink" data-class-on="creatorOn" data-event-click="pvev('creator')">{{creator}}</span></span>
  <div class="spacer"></div>
  <div class="nbtn" data-if="keepOn" data-event-click="pvev('keep')">{{wKeepCopy}}</div>
  <div class="nbtn" data-if="editOn" data-event-click="pvev('edit')">{{wEdit}}</div>
</div>
<div class="wfoot" data-if="!reading">
  <span class="cap" data-class-bad="ncSizeBad">{{ncSize}}</span>
  <span class="cap scst" data-if="status != ''" data-class-bad="statusBad">{{status}}</span>
  <div class="spacer"></div>
  <div class="nbtn ext" data-attr-title="wExternal" data-class-off="!extOn" data-event-click="pvev('external')"><div class="xic"></div></div>
  <div class="nbtn" data-class-accent="saveOn" data-class-off="!saveOn" data-event-click="pvev('save')">{{wSave}}</div>
</div>
<wgrip/>
</div></body></rml>)rml";

inline std::string notecardRml()
{
    std::string s = kNotecardRml;
    auto put = [&](const char* at, const std::string& what)
    {
        if (const size_t i = s.find(at); i != std::string::npos)
            s.replace(i, std::char_traits<char>::length(at), what);
    };
    put("STYLE", sscodeview::kEditorStyle);
    put("EDITOR", R"rml(<div class="cewrap" data-if="!loading &amp;&amp; note == ''">)rml" + sscodeview::editorRml("pvev") + "</div>");
    return s;
}
} // namespace ssnotecardv
