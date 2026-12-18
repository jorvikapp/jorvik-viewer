// #703 The script and notecard editor's data model (board 28b): what the editor's part of a window's document
// binds (its rows from ssnewuicodepaint.h, the caret's blink, the scroll, the completion list) and the part itself
// (SSNewUICodeView::kEditorRml, put into a window's document where <ced/> stands). RmlUi only, no viewer code: the
// editor (ssnewuicodeeditor.cpp) fills it from the viewer, the lab (rmluilab_newui.cpp) from a sample.
//
// The editor is a focusable element (tabindex) the new interface treats as a text field (ssnewui.cpp: a field is an
// input, a textarea, or an element with data-field): keys come to its window's onFieldKey, typed letters as its
// textinput event; every press, drag (RmlUi's drag events: a release anywhere ends it), double-click and wheel on it is
// an event of the window's one event function, named ce*.
#pragma once

#include "ssnewuicodepaint.h"
#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <string>
#include <vector>

namespace sscodeview
{
// one row of the completion list: the name, its arguments, its kind and type ("local · integer"), the hot one
struct CompRow
{
    std::string name, args, kind;
    bool        on = false;
    bool operator==(const CompRow& o) const { return name == o.name && args == o.args && kind == o.kind && on == o.on; }
};

struct EditorView
{
    std::vector<sscodepaint::Row> rows;
    bool                          focus = false, blink = false; // focused; the caret's blink is in its off half
    bool                          ctrl = false;                 // Ctrl held: the names a click follows are underlined
    bool                          gutter = true;                // line numbers (a script), none (a notecard)
    bool                          wrap   = false;               // a notecard's lines wrap
    bool                          reading = false;              // the reading view's size
    float                         shiftDp = 0.f;                // the text's left margin: minus how far a long line is scrolled
    bool                          thumbOn = false;              // the scroll bar's thumb (the text is taller)
    float                         thumbTop = 0.f, thumbH = 0.f; // its place and size, % of the track
    // the completion list, at the caret
    bool                 compOn = false;
    std::vector<CompRow> comp;
    std::string          compDoc;
    float                compX = 0.f, compY = 0.f; // dp from the editor's top left
    bool                 compAbove = false;        // shown above the caret's line (no room under it)
    // the argument hint's card (a call's signature, the argument being typed marked), over the caret's line
    bool        sigOn = false;
    std::string sigBefore, sigArg, sigAfter, sigDoc;
    float       sigX = 0.f, sigY = 0.f; // dp from the editor's top left
    // a rename's word under its field: the hint ("Enter renames all 3 · Esc cancels") or why it is refused
    bool        popOn = false, popBad = false;
    std::string popText;
    float       popX = 0.f, popY = 0.f;
    // the uses of the name at the caret: the pill at the top right (the name, "2 of 3", previous / next)
    bool        useOn = false;
    std::string useName, useCount;
};

// The editor's part of a window's document: the rows (a line's number or its problem's dot, its runs; a problem's
// message on a row of its own), the scroll bar's thumb, the completion list, a hidden run of ten zeros whose width is a
// letter's (the clicks' columns, the caret kept in view). `ev` is the window's event function ("pvev").
inline std::string editorRml(const char* ev)
{
    std::string s = R"rml(<div id="ced" class="ced" tabindex="auto" data-field="code" data-class-focus="ceFocus" data-class-blink="ceBlink" data-class-wrap="ceWrap" data-class-read="ceRead" data-class-ctrl="ceCtrl"
  data-event-mousedown="EV('ceDown')" data-event-drag="EV('ceMove')" data-event-mouseup="EV('ceUp')" data-event-dragend="EV('ceUp')" data-event-dblclick="EV('ceDbl')"
  autoscroll data-event-mousescroll="EV('ceWheel')" data-event-mousemove="EV('ceHover')" data-event-textinput="EV('ceText')" data-event-focus="EV('ceFocus')" data-event-blur="EV('ceBlur')">
  <div id="cerows" class="cerows">
    <div class="cer" data-for="r : ceRows" data-class-cur="r.cur" data-class-msg="r.msg" data-class-land="r.land">
      <div class="ceno" data-if="ceGutter &amp;&amp; !r.msg"><div class="cedot" data-if="r.err" data-class-ring="r.chk"></div><span data-if="!r.err">{{r.no}}</span><div class="cefm" data-if="r.fold > 0" data-class-shut="r.fold == 2" data-event-mousedown="EV('ceFold', r.line)"></div></div>
      <div class="cetx" data-if="!r.msg"><div class="ceshift" data-style-margin-left="ceShift + 'dp'"><span data-for="s : r.segs" data-attr-class="s.c">{{s.t}}<span class="c-ic" data-if="s.s != ''" data-attr-style="s.s"></span></span><span class="cefc" data-if="r.foldChip != ''" data-event-mousedown="EV('ceFold', r.line)">{{r.foldChip}}</span></div></div>
      <div class="cemsg" data-if="r.msg" data-class-chk="r.chk"><div class="cemsgic"></div><span>{{r.text}}</span><span class="cesrc">{{r.src}}</span></div>
    </div>
  </div>
  <div class="cetrack" data-if="ceThumbOn"><div class="cethumb" data-style-top="ceThumbTop + '%'" data-style-height="ceThumbH + '%'"></div></div>
  <div class="cecomp" data-if="ceCompOn" data-class-above="ceCompAbove" data-style-left="ceCompX + 'dp'" data-style-top="ceCompY + 'dp'">
    <div class="cecr" data-for="c, i : ceComp" data-class-on="c.on" data-event-mousedown="EV('ceComp', i)"><span class="c-fn">{{c.name}}</span><span class="cea">{{c.args}}</span><span class="cek">{{c.kind}}</span></div>
    <div class="cedoc" data-if="ceCompDoc != ''">{{ceCompDoc}}</div>
  </div>
  <div class="ceuses" data-if="ceUseOn"><span class="ceun">{{ceUseName}}</span><span>{{ceUseCount}}</span>
    <div class="ceub" data-event-mousedown="EV('ceUsePrev')"><div class="i up"></div></div><div class="ceub" data-event-mousedown="EV('ceUseNext')"><div class="i down"></div></div></div>
  <div class="cepop" data-if="cePopOn" data-class-bad="cePopBad" data-style-left="cePopX + 'dp'" data-style-top="cePopY + 'dp'">{{cePopText}}</div>
  <div class="cesig" data-if="ceSigOn" data-style-left="ceSigX + 'dp'" data-style-top="ceSigY + 'dp'">{{ceSigBefore}}<span class="cesa">{{ceSigArg}}</span>{{ceSigAfter}}<div class="cesd" data-if="ceSigDoc != ''">{{ceSigDoc}}</div></div>
  <span id="cemeasure" class="cemeasure">0000000000</span>
</div>)rml";
    const std::string from = "EV(", to = std::string(ev) + "(";
    for (size_t at = s.find(from); at != std::string::npos; at = s.find(from, at + to.size()))
        s.replace(at, from.size(), to);
    return s;
}

// The editor's styles (the colours are the board's; the light theme's darker twins under .light).
inline const char* kEditorStyle = R"css(
.ced { display: block; position: relative; flex: 1 1 0; min-height: 60dp; overflow: hidden; padding: 6dp 0; border: 1dp $border; border-radius: 8dp;
       background-color: #0c1018; font-family: DejaVu Sans Mono; font-size: 12dp; line-height: 20dp; color: #d6dae0; cursor: text; nav-up: none; nav-down: none; drag: drag; }
.ced.focus { border-color: $accent; }
/* A press on a line, a number or a chip focuses the editor, never the element under the pointer (RmlUi focuses
   the nearest element whose focus is not none): the editor is the field the keys go to. */
.ced * { focus: none; }
.ced.wrap { font-family: Inter; font-size: $fontBody; line-height: 20dp; background-color: $field; color: $text; padding: 6dp 10dp; }
.ced.wrap.read { font-size: 15dp; line-height: 22dp; background-color: transparent; border-color: transparent; padding: 6dp 4dp; }
.ced.read .cer { min-height: 22dp; }
.cerows { display: block; }
.cer { display: flex; flex-direction: row; align-items: flex-start; min-height: 20dp; }
.cer.cur { background-color: #ffffff08; }
.ced.wrap .cer.cur { background-color: transparent; }
.cer.land { background-color: #a579d633; }
.ced.ctrl .c-def { color: #a9c8ff; text-decoration: underline; cursor: pointer; }
.ceno { display: flex; flex: 0 0 46dp; justify-content: flex-end; align-items: center; height: 20dp; padding-right: 12dp; color: #5d6675; }
/* a fold's mark (board 29): in the number's 12 dp right margin, always there faintly; a chevron down (open) or right (shut) */
.ceno { position: relative; }
.cefm { display: block; position: absolute; right: 0; top: 4dp; width: 12dp; height: 12dp; decorator: llimage(NewUI_ChevronDown_Icon solid);
        image-color: #4b5361; cursor: pointer; }
.cefm.shut { decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $text; }
.cefm:hover { image-color: $text; }
.cefc { margin-left: 8dp; padding: 0 6dp; border-radius: 5dp; background-color: #ffffff14; color: $muted; font-family: Inter; font-size: 11dp;
        line-height: 16dp; cursor: pointer; }
.cefc:hover { color: $text; }
.cedot { display: block; width: 8dp; height: 8dp; border-radius: 4dp; background-color: $bad; }
/* the check's problem (while typing): a ring, a thin faint line, an outlined message; the save's keep the dot, the
   full underline and the filled message (RmlUi draws no dotted or wavy text decoration) */
.cedot.ring { background-color: transparent; border: 1.5dp $bad; }
.cemsg.chk { background-color: transparent; border: 1dp #ff8a8059; }
.cesrc { margin-left: auto; padding-left: 16dp; font-size: 11dp; color: $muted; }
.c-sqd { border-bottom: 1dp #ff8a80b3; }
.cetx { display: block; flex: 1 1 0; overflow: hidden; white-space: pre; }
.ceshift { display: block; white-space: pre; }
.ced.wrap .ceshift { margin-left: 0; }
.c-item { display: inline-block; position: relative; height: 18dp; line-height: 18dp; padding: 0 7dp 0 23dp; margin: 0 1dp; border-radius: 9dp;
          background-color: $raised; color: $accent; vertical-align: -3dp; cursor: pointer; }
.c-ic { display: block; position: absolute; left: 5dp; top: 2dp; width: 14dp; height: 14dp; image-color: $accent; }
.c-item:hover { background-color: $selected; }
.c-item.c-sel { background-color: $textSelection; }
.cemsg { display: flex; flex-direction: row; align-items: center; gap: 6dp; margin: 1dp 8dp 3dp 46dp; padding: 2dp 8dp; border-radius: 6dp;
         background-color: #ff8a801a; color: $bad; font-family: Inter; font-size: 12dp; line-height: 18dp; flex: 1 1 0; }
.cemsgic { display: block; width: 12dp; height: 12dp; flex: 0 0 auto; decorator: llimage(NewUI_Info_Icon solid); image-color: $bad; }
.c-caret { display: inline-block; width: 1dp; height: 16dp; margin-right: -1dp; background-color: $text; vertical-align: -3dp; visibility: hidden; }
.ced.focus .c-caret { visibility: visible; }
.ced.focus.blink .c-caret { visibility: hidden; }
.c-sel { background-color: $textSelection; }
.c-fh { background-color: #ffc85733; border-radius: 2dp; }
.c-fh.c-on { background-color: #ffc85799; color: #10151e; }
.c-sq { color: $bad; text-decoration: underline; }
.c-kw { color: #c9a0f0; } .c-ev { color: #7fd1b9; } .c-fn { color: #7fb4ff; } .c-str { color: #e6c07b; } .c-num { color: #f2a3c3; }
.c-ty { color: #c9a0f0; } .c-co { color: #f2a3c3; } .c-pp { color: #e6c07b; } .c-cm { color: #6f7886; }
/* the scroll bar: 12 dp to press (its thumb drags, a press on the track jumps there), the thumb 6 dp wide at the right */
.cetrack { display: block; position: absolute; right: 0; top: 4dp; bottom: 4dp; width: 12dp; cursor: default; }
.cethumb { display: block; position: absolute; right: 2dp; width: 6dp; border-radius: 3dp; background-color: #ffffff26; min-height: 16dp; }
.cecomp { display: block; position: absolute; width: 400dp; padding: 4dp; border: 1dp $borderStrong; border-radius: 10dp; background-color: $solidRaised;
          font-family: DejaVu Sans Mono; font-size: 12dp; line-height: 22dp; white-space: nowrap; }
.cecr { display: flex; flex-direction: row; padding: 0 8dp; border-radius: 6dp; overflow: hidden; cursor: pointer; }
.cecr.on { background-color: $selected; }
.cea { color: $muted; }
.cek { margin-left: auto; padding-left: 12dp; font-family: Inter; font-size: 11dp; color: $muted; }
.cedoc { display: block; margin-top: 3dp; padding: 4dp 8dp 2dp; border-top: 1dp $border; font-family: Inter; font-size: 12dp; line-height: 17dp; color: $muted; white-space: normal; }
.cesig { display: block; position: absolute; padding: 4dp 10dp; border: 1dp $borderStrong; border-radius: 10dp; background-color: $solidRaised;
         font-family: DejaVu Sans Mono; font-size: 12dp; line-height: 20dp; white-space: nowrap; }
.cesa { font-weight: bold; text-decoration: underline; }
.cesd { display: block; font-family: Inter; line-height: 17dp; color: $muted; }
.c-ren { border: 1dp $accent; border-radius: 4dp; background-color: #0c1018; }
.c-ren.bad { border-color: $bad; }
.cepop { display: block; position: absolute; padding: 4dp 10dp; border: 1dp $borderStrong; border-radius: 10dp; background-color: $solidRaised;
         font-family: Inter; font-size: 12dp; line-height: 18dp; color: $muted; white-space: nowrap; }
.cepop.bad { color: $bad; border-color: #ff8a8066; }
.c-use { background-color: #ffffff1a; border-radius: 2dp; }
.c-use.c-on { background-color: #ffffff2e; }
.ceuses { display: flex; flex-direction: row; position: absolute; right: 16dp; top: 6dp; align-items: center; gap: 6dp; height: 24dp; padding: 0 2dp 0 9dp;
          border: 1dp $borderStrong; border-radius: 6dp; background-color: $raised; font-family: Inter; font-size: 12dp; line-height: 22dp; color: $muted; cursor: default; }
.ceun { font-family: DejaVu Sans Mono; color: $text; }
.ceub { display: block; width: 20dp; height: 20dp; border-radius: 5dp; cursor: pointer; }
.ceub:hover { background-color: $hover; }
.ceub .i { display: block; width: 12dp; height: 12dp; margin: 4dp; image-color: $muted; }
.ceub .i.up { decorator: llimage(NewUI_ChevronUp_Icon solid); }
.ceub .i.down { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.cemeasure { display: block; position: absolute; left: 0; top: 0; visibility: hidden; white-space: pre; }
)css";

inline bool bindEditor(Rml::DataModelConstructor& m, EditorView& v)
{
    if (auto s = m.RegisterStruct<sscodepaint::Seg>())
    {
        s.RegisterMember("t", &sscodepaint::Seg::t);
        s.RegisterMember("c", &sscodepaint::Seg::c);
        s.RegisterMember("s", &sscodepaint::Seg::s);
    }
    m.RegisterArray<std::vector<sscodepaint::Seg>>();
    if (auto r = m.RegisterStruct<sscodepaint::Row>())
    {
        r.RegisterMember("no", &sscodepaint::Row::no);
        r.RegisterMember("err", &sscodepaint::Row::err);
        r.RegisterMember("cur", &sscodepaint::Row::cur);
        r.RegisterMember("msg", &sscodepaint::Row::msg);
        r.RegisterMember("chk", &sscodepaint::Row::chk);
        r.RegisterMember("land", &sscodepaint::Row::land);
        r.RegisterMember("fold", &sscodepaint::Row::fold);
        r.RegisterMember("foldChip", &sscodepaint::Row::foldChip);
        r.RegisterMember("text", &sscodepaint::Row::text);
        r.RegisterMember("src", &sscodepaint::Row::src);
        r.RegisterMember("segs", &sscodepaint::Row::segs);
    }
    m.RegisterArray<std::vector<sscodepaint::Row>>();
    if (auto c = m.RegisterStruct<CompRow>())
    {
        c.RegisterMember("name", &CompRow::name);
        c.RegisterMember("args", &CompRow::args);
        c.RegisterMember("kind", &CompRow::kind);
        c.RegisterMember("on", &CompRow::on);
    }
    m.RegisterArray<std::vector<CompRow>>();
    bool ok = bool(m.Bind("ceRows", &v.rows));
    ok &= bool(m.Bind("ceFocus", &v.focus));
    ok &= bool(m.Bind("ceBlink", &v.blink));
    ok &= bool(m.Bind("ceCtrl", &v.ctrl));
    ok &= bool(m.Bind("ceGutter", &v.gutter));
    ok &= bool(m.Bind("ceWrap", &v.wrap));
    ok &= bool(m.Bind("ceRead", &v.reading));
    ok &= bool(m.Bind("ceShift", &v.shiftDp));
    ok &= bool(m.Bind("ceThumbOn", &v.thumbOn));
    ok &= bool(m.Bind("ceThumbTop", &v.thumbTop));
    ok &= bool(m.Bind("ceThumbH", &v.thumbH));
    ok &= bool(m.Bind("ceCompOn", &v.compOn));
    ok &= bool(m.Bind("ceComp", &v.comp));
    ok &= bool(m.Bind("ceCompDoc", &v.compDoc));
    ok &= bool(m.Bind("ceCompX", &v.compX));
    ok &= bool(m.Bind("ceCompY", &v.compY));
    ok &= bool(m.Bind("ceCompAbove", &v.compAbove));
    ok &= bool(m.Bind("cePopOn", &v.popOn));
    ok &= bool(m.Bind("cePopBad", &v.popBad));
    ok &= bool(m.Bind("cePopText", &v.popText));
    ok &= bool(m.Bind("cePopX", &v.popX));
    ok &= bool(m.Bind("cePopY", &v.popY));
    ok &= bool(m.Bind("ceUseOn", &v.useOn));
    ok &= bool(m.Bind("ceUseName", &v.useName));
    ok &= bool(m.Bind("ceUseCount", &v.useCount));
    ok &= bool(m.Bind("ceSigOn", &v.sigOn));
    ok &= bool(m.Bind("ceSigBefore", &v.sigBefore));
    ok &= bool(m.Bind("ceSigArg", &v.sigArg));
    ok &= bool(m.Bind("ceSigAfter", &v.sigAfter));
    ok &= bool(m.Bind("ceSigDoc", &v.sigDoc));
    ok &= bool(m.Bind("ceSigX", &v.sigX));
    ok &= bool(m.Bind("ceSigY", &v.sigY));
    return ok;
}
} // namespace sscodeview
