// #703 Photo Studio's document in the new interface (decision 31, boards 37 to 37c): data model "photostudio"
// (ssnewuiphotostudioview.h). Two parts: the contents (controller ssnewuiphotostudiopanel.cpp), the same wherever they are
// hosted, and the window's chrome around them (ssnewuiphotostudio.cpp; camera mode's band is to host the same contents,
// decision 9.3). One docked column as Edit's (384 dp): the header with the
// pills of what is on and easy to forget (Sky frozen, Focus locked; rule 6.4), the look row (the look picker, how many values
// changed since it was saved, Compare), the Find row (stage 4), the tabs (Look, Lens, Scene, Sky, Camera, Effects), the
// tab's groups (a section each: its switch at the right of the header, Reset while it has changes, the pin; open, its rows
// with a changed value marked in the gutter left of its row, the reset arrow on pointing, More settings for its Advanced rows), the footer (Undo,
// Redo | Revert, Save as..., Save) and the tip card of the control under the pointer. Sizes in dp, colors the kit's.
#pragma once

#include <string>

namespace SSNewUIPhotoStudioDocs
{
// ---- the contents (ssnewuiphotostudiopanel.h): its style and its elements, the same in every host ----
inline constexpr const char* kPhotoStudioPanelStyle = R"rcss(
#psbody { padding: 0 12dp; gap: 0; } /* board 37: 12 dp each side, the rows edge to edge */
/* the look row: the picker, its changes, Compare */
.lrow { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 32dp; height: 32dp; }
.lrow .dd.box { flex: 0 1 176dp; width: 176dp; min-width: 0; height: 24dp; } /* board 37: the look picker 176 wide, its caption after it */
.lrow .spacer { flex: 1 1 0; }
.lrow .chg { flex: 0 0 auto; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.lrow .nbtn { flex: 0 0 auto; min-width: 0; padding: 0 10dp; }
.lrow .nbtn.on { background-color: $selected; border-color: $accent; }
.lrow .wsearch { flex: 1 1 0; min-width: 0; height: 24dp; line-height: 24dp; padding: 0 3dp 0 8dp; gap: 8dp; } /* right: the chip (or the clear x) 4 dp from the edge, as above and below it */
.lrow .wsearch .sico { width: 13dp; height: 13dp; flex: 0 0 13dp; } /* board 37: 24 high, the words on its middle */
.lrow .wsearch input.bare { height: 22dp; line-height: 22dp; }
.fkey { flex: 0 0 auto; box-sizing: border-box; height: 16dp; line-height: 14dp; padding: 0 5dp; border: 1dp $borderStrong; border-radius: 2dp; color: $muted; font-size: $fontCaption; white-space: nowrap; } /* the key as a chip inset 4 dp all round in the 24 dp field, its corners the field's 6 dp less the inset (board 37) */
.fx { display: flex; flex-direction: column; flex: 0 0 auto; }
.fxl { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 26dp; height: 26dp; }
.fxl .fxt { font-weight: normal; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; min-width: 0; }
.fxl .fxs { color: $muted; font-size: $fontCaption; }
.fxl.fxh { border-top: 1dp $border; margin-top: 8dp; }
.fxl .note { flex: 1 1 0; color: $muted; font-size: $fontCaption; white-space: normal; line-height: 16dp; }
.fxl .fxpn { flex: 0 0 auto; white-space: nowrap; }
.fxl .spacer { flex: 1 1 0; }
/* board 37b: Preset at the left, its one box at the right (150): the name (typed for a new one), the chevron its menu */
.fxdd { display: flex; flex-direction: row; align-items: center; flex: 0 1 150dp; width: 150dp; min-width: 0; height: 24dp; box-sizing: border-box; padding: 0 0 0 8dp;
        border: 1dp $border; border-radius: 6dp; background-color: $field; }
.fxdd:hover { border-color: $borderStrong; }
.fxdd input.bare { flex: 1 1 0; min-width: 0; height: 22dp; line-height: 22dp; }
.fxdd .cvb { display: flex; flex-direction: row; align-items: center; justify-content: center; flex: 0 0 24dp; width: 24dp; height: 22dp; cursor: pointer; }
.fxdd .cv { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.fxe { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; padding: 0 6dp; border-radius: 6dp; cursor: pointer; }
.fxe:hover { background-color: $hover; }
.fxe .t { cursor: pointer; }
.fx.sel .fxe { background-color: $selected; }
.fxe .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.fxe .ms { flex: 0 0 auto; color: $muted; font-size: $fontCaption; min-width: 46dp; text-align: right; }
.fxe .bad { flex: 0 0 auto; color: $bad; font-size: $fontCaption; }
.fxe .t.muted { color: $muted; }
.fxe .toggle { transform: scale(0.85); }
/* the grip: two columns of three dots (board 37b) */
.fxe .grip { display: flex; flex-direction: column; justify-content: space-between; width: 8dp; height: 12dp; flex: 0 0 8dp; padding: 1dp 1dp; cursor: pointer; }
.fxe .grip div { display: flex; flex-direction: row; justify-content: space-between; height: 3dp; }
.fxe .grip span { width: 3dp; height: 3dp; border-radius: 1.5dp; background-color: $muted; }
.fxe .grip.off { opacity: 0.25; cursor: default; }
.fxe.drag { background-color: $selected; }
.fxtot { display: flex; flex-direction: row; justify-content: space-between; flex: 0 0 auto; padding: 2dp 0; color: $muted; font-size: $fontCaption; } /* "4 running", its cost */
#psr .fx { border-bottom: 1dp $border; padding-top: 3dp; }
.fxc { margin-top: 6dp; }
.fxs9 .cw { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 1 1 auto; min-width: 0; }
.fxs9 .cw .dd.box { flex: 0 0 110dp; width: 110dp; }
.fxs9 .cw .spacer { flex: 1 1 0; }
.fxs9 .cw .trkw { flex: 1 1 0; }
.fxs9 .cw .field.nf { flex: 1 1 0; }
.ln .pl, .fx .pl { flex: 0 0 auto; margin-top: -3dp; padding: 0 0 5dp 0; color: $muted; font-size: $fontCaption; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.dd { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; height: 24dp; box-sizing: border-box; padding: 0 8dp;
      border-radius: 6dp; color: $text; cursor: pointer; white-space: nowrap; }
.dd.box { border: 1dp $border; background-color: $field; }
.dd:hover { border-color: $borderStrong; }
.dd .t { flex: 1 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.dd .cv { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.dd.off { cursor: default; color: $muted; }
.dd.off .cv { display: none; }
/* the tabs: across the window, the line under them edge to edge */
#psbody .tabs { margin: 0 -12dp; padding: 0 12dp 0 8dp; height: 32dp; gap: 2dp; flex: 0 0 32dp; }
#psbody .tab { height: 28dp; line-height: 26dp; margin-top: 4dp; padding: 0 8dp; tab-index: none; white-space: nowrap; max-width: none; }
#psbody .tab.on { font-weight: $weightStrong; }
#psbody .tab:focus { background-color: transparent; }
/* the page */
#psp, #psr, #pshost { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-height: 0; padding: 0 0 8dp 0; overflow-y: auto; }
#psr .ln { border-bottom: 1dp $border; padding-top: 3dp; } /* board 37b: each result its own band */
#psp scrollbarvertical, #psr scrollbarvertical { width: 4dp; background-color: transparent; }
#psp scrollbarvertical slidertrack, #psr scrollbarvertical slidertrack { width: 4dp; }
#psp scrollbarvertical sliderbar, #psr scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
/* camera mode's Camera presets tab */
.gh.nofold { cursor: default; }
#pshost .btns { padding-left: 0; }
.cset { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; padding: 0 6dp; border-radius: 6dp; cursor: pointer; }
.cset:hover { background-color: $hover; }
.cset .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.cset .cdel { display: block; flex: 0 0 auto; min-width: 18dp; height: 18dp; line-height: 18dp; border-radius: 9dp; color: $bad; font-size: $fontCaption; text-align: center; cursor: pointer; }
.cset .cdel .x { width: 12dp; height: 12dp; margin: 3dp; decorator: llimage(NewUI_Close_Icon solid); image-color: $muted; }
.cset .cdel:hover .x { image-color: $text; }
.lr.csave { margin-top: 4dp; }
.lr.csave .cname { flex: 1 1 0; min-width: 0; height: 24dp; padding: 0 8dp; line-height: 22dp; }
.lr.cvid { margin-top: 10dp; }
.empty { display: block; flex: 0 0 auto; padding: 8dp 2dp; color: $muted; line-height: 18dp; }
.gbody .empty { padding-left: 20dp; } /* a group's own note: under its title, as its rows */
.empty.fcount { padding: 6dp 0 2dp 0; font-size: $fontCaption; line-height: 14dp; } /* board 37b: "7 settings" */
.lnk { color: $accent; cursor: pointer; white-space: nowrap; }
.lnk:hover { text-decoration: underline; }
.grp { display: flex; flex-direction: column; flex: 0 0 auto; }
/* a group: its head folds it; Reset while it has changes, the pin, its switch at the right */
.gh { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 28dp; height: 28dp; margin-top: 4dp; border-bottom: 1dp $border; cursor: pointer; }
.gh .chev { flex: 0 0 auto; margin: 0 4dp 0 4dp; transform: rotate(135deg); }
.gh .chev.nochev { visibility: hidden; }
.gh .chev.down { transform: rotate(225deg); margin-top: -4dp; }
.gh .t { font-weight: $weightStrong; color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; min-width: 0; flex: 0 1 auto; }
.gh .spacer { flex: 1 1 0; }
.gh .nbtn { height: 20dp; line-height: 18dp; min-width: 0; padding: 0 8dp; font-size: $fontCaption; border: 1dp $border; background-color: $chip; color: $text; }
.gh .nbtn:hover { background-color: $hover; border-color: $borderStrong; }
.gh .pin { position: relative; width: 20dp; height: 20dp; flex: 0 0 20dp; border-radius: $radiusControl; display: none; } /* none, not hidden: an unpinned group's Reset sits by its switch */
.gh:hover .pin, .gh .pin.on { display: block; }
.grp.off .gh .pin { display: none; }
.gh .pin:hover { background-color: $hover; }
.gh .pin .pic { position: absolute; left: 4dp; top: 4dp; width: 12dp; height: 12dp; decorator: llimage(NewUI_Pin_Icon solid); image-color: $muted; } /* (placed, not flex-centred: the flex box set it off centre) */
.gh .pin.on .pic { image-color: $accent; }
.gh .toggle { flex: 0 0 30dp; }
.gh .toggle.dis { opacity: 0.45; cursor: default; }
.grp.off .gh .t { color: $muted; font-weight: normal; } /* board 37: a group switched off reads quiet */
.gbody { display: flex; flex-direction: column; flex: 0 0 auto; gap: 2dp; padding: 4dp 0 6dp 0; }
/* a row: the dot, the caption, the control, its value */
.ln { display: flex; flex-direction: column; flex: 0 0 auto; }
.lr { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 26dp; height: 26dp; } /* board 37: 26 high, 10 between */
.ln.lit { background-color: $selected; border-radius: 6dp; margin: 0 -5dp; padding: 0 5dp 0 25dp; }
.ln.dis .lab, .ln.dis .note { color: $muted; }
/* a changed value: Settings' mark (rule 6.1), in a gutter left of the row so nothing moves: the dot, and with the
   pointer on the row the reset arrow in its place (the owner, 2026-12-13: the dot before the words pushed them right) */
.ln { padding-left: 20dp; } /* the gutter: rows start under their group's title */
.lr { position: relative; }
.lr .chg { position: absolute; left: -13dp; top: 10dp; width: 6dp; height: 6dp; border-radius: 3dp; background-color: $text; }
.lr .rst { position: absolute; left: -20dp; top: 0; width: 20dp; height: 26dp; line-height: 26dp; text-align: center; color: $text; border-radius: $radiusControl; cursor: pointer; display: none; }
.lr .rst:hover { background-color: $hover; }
.ln:hover .lr .rst { display: block; }
.ln:hover .lr .chg { display: none; }
/* the caption, 104 wide (board 37) */
.lr .lab { display: flex; flex-direction: row; align-items: center; gap: 5dp; flex: 0 0 104dp; width: 104dp; min-width: 0; } /* board 37d's column: "Highlight width" whole */
.lr .lab.wide { flex: 1 1 0; width: auto; }
.lr .lab.sw { margin-left: -4dp; } /* board 37b: 6 dp after the switch */
.fxs9 .cw .lab.wide { flex: 1 1 0; width: auto; margin-left: -2dp; }
.lr .lab .lt { flex: 0 1 auto; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* a slider (board 37): its track, the fill from the default to the value, the 16 dp knob with a dark ring */
.lr .trkw { position: relative; flex: 1 1 0; min-width: 0; height: 16dp; margin: 0 -10dp; } /* the knob's middle reaches the track's ends */
.lr .trkw .tk { position: absolute; left: 10dp; right: 10dp; top: 6dp; height: 4dp; border-radius: 2dp; background-color: $border; }
.lr .trkw .tfi { position: absolute; left: 10dp; right: 10dp; top: 6dp; height: 4dp; }
.lr .trkw .tfi .fl { position: absolute; top: 0; height: 4dp; border-radius: 2dp; background-color: $accent; }
.lr .trkw input.range { position: absolute; left: 0; top: 0; width: 100%; height: 16dp; z-index: 1; }
.lr .trkw input.range slidertrack { background-color: transparent; }
.lr .trkw input.range sliderprogress { background-color: transparent; }
.lr .trkw input.range sliderbar { width: 16dp; height: 16dp; margin-top: -2dp; border-radius: 8dp; background-color: $text; border: 2dp $surface; }
.lr .field.vf { flex: 0 0 70dp; width: 70dp; height: 22dp; padding: 0 6dp; line-height: 20dp; }
.lr .field.vf input { text-align: right; }
.lr .spacer { flex: 1 1 0; }
.lr .dd.box { flex: 0 1 110dp; width: 110dp; min-width: 0; height: 22dp; padding: 0 6dp; } /* board 37b: 110 by 22, at the right */ /* at the right, as board 37's Tone mapping (wide enough for Khronos Neutral) */
.lr .nums { display: flex; flex-direction: row; gap: 6dp; flex: 1 1 0; min-width: 0; }
.lr .field.nf { flex: 1 1 0; min-width: 0; height: 26dp; padding: 0 6dp; line-height: 24dp; }
.lr .field.nf input { text-align: right; }
.lr .swatch { width: 46dp; height: 18dp; flex: 0 0 46dp; border: 1dp $border; border-radius: 5dp; cursor: pointer; }
.lr .swatch.off { cursor: default; opacity: 0.45; }
.lr .btns { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; flex: 1 1 0; min-width: 0; padding-left: 114dp; } /* under the controls' column (board 37's Pick a neutral spot) */
.lr .btns .nbtn { display: flex; flex-direction: row; align-items: center; gap: 6dp; min-width: 0; padding: 0 10dp; }
.lr .btns .pic.pick { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_PickFromWorld_Icon solid); image-color: $text; }
.lr .note { flex: 1 1 0; color: $muted; font-size: $fontCaption; line-height: 16dp; padding: 4dp 0; white-space: normal; }
.lr.tall { flex: 0 0 auto; height: auto; align-items: flex-start; }
.lr .wheels { display: flex; flex-direction: row; gap: 12dp; flex: 1 1 0; min-width: 0; padding: 6dp 0 4dp 0; }
.lr .wh { display: flex; flex-direction: column; align-items: center; flex: 1 1 0; min-width: 0; gap: 0; }
.lr .wh psplot { display: block; width: 100%; height: 96dp; cursor: pointer; margin-bottom: 4dp; }
.lr .wh .wn { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 5dp; color: $text; white-space: nowrap; line-height: 16dp; }
.lr .wh .wdot { width: 5dp; height: 5dp; flex: 0 0 5dp; border-radius: 3dp; background-color: $text; } /* (the changed mark's color, as the row's) */
.lr .wh .ww { text-align: center; color: $muted; font-size: $fontCaption; line-height: 14dp; white-space: nowrap; }
.lr .wh input.range.quiet { width: 100%; height: 14dp; margin-top: 2dp; } /* board 37: the level bar the wheel's width, a 14 dp knob */
.lr .wh input.range.quiet slidertrack { background-color: $border; }
.lr .wh input.range.quiet sliderprogress { background-color: transparent; }
.lr .wh input.range.quiet sliderbar { width: 14dp; height: 14dp; margin-top: 1dp; border-radius: 7dp; background-color: $text; }
.lr .graph { flex: 1 1 0; min-width: 0; padding: 2dp 0; }
.lr .graph psplot { display: block; width: 100%; cursor: pointer; background-color: $field; border: 1dp $border; border-radius: 6dp; } /* framed, so a graph with no tint yet still reads as one */
.le { display: flex; flex-direction: row; justify-content: space-between; flex: 0 0 14dp; height: 14dp; margin: -7dp 80dp 1dp 114dp; color: $muted; font-size: $fontCaption; }
.need { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 auto; padding: 6dp 2dp 6dp 20dp; } /* under the title, as the rows (the gutter) */
.need .nt { flex: 1 1 0; color: $muted; }
.lrow .dd.muted .t { color: $muted; }
.more { display: block; flex: 0 0 auto; margin: 2dp 0 2dp 20dp; font-size: $fontCaption; text-decoration: underline; }
/* the tip card of the control under the pointer (as Edit's) */
#pstip { position: absolute; z-index: 10; width: 280dp; visibility: hidden; pointer-events: none; }
#pstip.shown { visibility: visible; }
#pstip .tipcard { background-color: $solidRaised; }
#pstip .tc { display: flex; flex-direction: row; align-items: flex-start; }
#pstip .tc .hk { flex: 0 0 auto; }
#pstip .tc .hk + span { flex: 1 1 0; min-width: 0; padding-top: 1dp; } /* a long line wraps beside its chip */
#pstip .tc.more { margin-top: 3dp; } /* the action rows: a key chip each, as camera mode's card */
.wfoot { flex: 0 0 40dp; height: 40dp; padding: 0 12dp; gap: 6dp; } /* board 37: a 40 dp footer, small buttons */
.wfoot .nbtn { min-width: 0; padding: 0 10dp; font-size: $fontCaption; }
.wfoot .nbtn.off { cursor: default; }
)rcss";

// The elements, inside the host's data-model="photostudio" element: the look row, the Find row, the tabs (the shared ones,
// then the host's own), the tab's groups or, on a host tab, the host's slot #pshost (the host fills it), the footer, the tip.
inline constexpr const char* kPhotoStudioPanelRml = R"rml(<div id="psbody" class="wbody" data-event-mousedown="psev('body')">
  <div class="lrow">
    <div id="pslook" class="dd box wmenukeep" data-class-muted="lookNone" tt="Look" tw="The saved look these settings belong to." tk="Click~choose a look, save a new one or delete one" data-event-mousedown="psev('look')"><span class="t">{{look}}</span><div class="cv"></div></div>
    <span class="chg" data-if="changedText != ''">{{changedText}}</span>
    <div class="spacer"></div>
    <div class="nbtn" data-class-on="compare" tt="Compare" tw="A still of the picture as it is now, beside the live picture." tk="Drag~the seam between them" data-event-click="psev('compare')">Compare</div>
  </div>
  <div class="lrow">
    <div class="field wsearch"><div class="sico"></div><input id="psfind" tt="Find a setting" tw="Finds settings on every tab by name." tk="Ctrl F~go to Find" class="bare" type="text" maxlength="64" placeholder="Find a setting" data-value="findText"/><div class="fclr" data-if="findText != ''" tt="Clear" tw="Empties Find and shows the tabs again." data-event-click="psev('findclr')"><div class="x"></div></div><span class="fkey" data-if="findText == ''">Ctrl F</span></div>
    <div class="nbtn" data-class-on="scopesOn" tt="Scopes" tw="Histogram, waveform, parade and vectorscope of the picture, in a card you can move." data-event-click="psev('scopes')">Scopes</div>
  </div>
  <div class="tabs" data-if="!finding"><div class="tab" data-for="t : tabs" data-class-on="t.on" data-attr-tt="t.label" data-attr-tw="t.tip" data-event-click="psev('tab', it_index)">{{t.label}}</div></div>
  <div id="pshost" data-if="hostTab != '' &amp;&amp; !finding">
    <div class="grp" data-if="hostTab == 'camera_presets'">
      <div class="gh nofold"><div class="chev nochev"></div><span class="t">Camera view</span></div>
      <div class="gbody">
        <div class="ln"><div class="lr"><span class="lab wide"><span class="lt">View</span></span><div class="dd box wmenukeep" tt="View" tw="The camera's views: the ones it comes with and the ones you saved." tk="Click~choose a view" data-event-mousedown="psev('camview')"><span class="t">{{camView}}</span><div class="cv"></div></div></div></div>
        <div class="ln"><div class="lr"><div class="btns"><div class="nbtn" tt="Rear" tw="Puts the camera behind your avatar." data-event-click="psev('camside', 0)"><span>Rear</span></div><div class="nbtn" tt="Front" tw="Puts the camera in front of your avatar, facing it." data-event-click="psev('camside', 1)"><span>Front</span></div><div class="nbtn" tt="Side" tw="Puts the camera beside your avatar." data-event-click="psev('camside', 2)"><span>Side</span></div></div></div></div>
      </div>
      <div class="gh nofold"><div class="chev nochev"></div><span class="t">Saved camera setups</span></div>
      <div class="gbody">
        <span class="empty" data-if="camSetups.size == 0">No saved setups yet</span>
        <div class="cset" data-for="c : camSetups" data-attr-tt="c.label" tw="A saved camera: its view, lens and settings." tk="Click~go to it" data-event-click="psev('camload', it_index)"><span class="t">{{c.label}}</span><span class="cdel" data-class-armed="c.armed" tt="Delete" data-attr-tw="c.armed ? 'Click again to delete this setup.' : 'Deletes this setup.'" data-event-click="psev('camdel', it_index)"><span data-if="c.armed">Delete?</span><div class="x" data-if="!c.armed"></div></span></div>
        <div class="lr csave"><div class="field cname"><input id="pscamname" class="bare" type="text" maxlength="40" data-value="camSetupName" data-event-focus="psev('focus')"/></div><div class="nbtn" tt="Save" tw="Saves the camera as it is now, under this name." data-event-click="psev('camsave')">Save</div></div>
      </div>
      <div class="lr cvid"><div class="btns"><div class="nbtn" tt="Video Studio" tw="The moving camera: tracks, rides and recording. Leaves camera mode." data-event-click="psev('video')"><span>Video Studio&#8230;</span></div></div></div>
    </div>
  </div>
  <div id="psp" data-if="hostTab == '' &amp;&amp; !finding">
    <div class="empty" data-if="pageNote != ''"><span>{{pageNote}} </span><span class="lnk" data-event-click="psev('classic')">Open classic Photo Studio</span></div>
    <div class="grp" data-for="g : groups" data-class-off="g.hasSwitch &amp;&amp; !g.on" data-class-light="g.title == 'Lighting'">
      <div class="gh" data-attr-tt="g.title" data-attr-tw="g.tip" data-event-click="psev('fold', g.id)">
        <div class="chev" data-class-down="g.open &amp;&amp; g.on" data-class-nochev="!g.on"></div><span class="t">{{g.title}}</span><div class="spacer"></div>
        <div class="nbtn" data-if="g.changed" tt="Reset" tw="Puts this group's settings back to their defaults." data-event-click="psev('reset', g.id)">Reset</div>
        <div class="pin" data-class-on="g.pinned" data-attr-tt="g.pinned ? 'Unpin' : 'Pin'" data-attr-tw="g.pinned ? 'This group folds again when another opens.' : 'Keeps this group open when another opens.'" data-event-click="psev('pin', g.id)"><div class="pic"></div></div>
        <div class="toggle" data-if="g.hasSwitch" data-class-on="g.on" data-class-dis="!g.switchEnabled" data-attr-tt="g.title" data-attr-tw="g.switchTip" data-event-click="psev('switch', g.id)"><div class="knob"></div></div>
      </div>
      <div class="gbody" data-if="g.open &amp;&amp; g.on">
        <span class="empty" data-if="g.empty != ''">{{g.empty}}</span>
        <div class="need" data-if="g.need != ''"><span class="nt">{{g.need}}</span><div class="nbtn" tt="Turn on" tw="Turns on what this group needs." data-event-click="psev('turnon', g.id)">Turn on</div></div>
        <div class="ln" data-for="l : g.lines" data-class-dis="!l.enabled" data-class-lit="l.lit" data-attr-tt="l.label" data-attr-tw="l.enabled ? l.tip : l.why" data-attr-tk="l.enabled ? l.keys : ''" data-attr-tlo="l.low" data-attr-thi="l.high">
  <div class="lr" data-class-tall="l.kind &gt;= 7"><span class="chg" data-if="l.changed"></span><span class="rst" data-if="l.changed" tt="Reset" data-attr-tw="l.dflt" tk="Click~put it back" data-event-click="psev('dflt', l.id)">&#8634;</span>
    <div data-if="l.kind == 1" class="toggle" data-class-on="l.on" data-class-dis="!l.enabled" data-event-click="psev('toggle', l.id)"><div class="knob"></div></div>
    <span class="lab" data-class-wide="l.kind == 1 || l.kind == 2 || l.kind == 4" data-class-sw="l.kind == 1" data-if="l.kind != 5 &amp;&amp; l.kind != 6 &amp;&amp; l.kind != 7 &amp;&amp; l.kind != 8"><span class="lt">{{l.label}}</span></span>
    <div data-if="l.kind == 0" class="trkw"><div class="tk"></div><div class="tfi"><div class="fl" data-style-left="l.fl + '%'" data-style-width="l.fw + '%'"></div></div><input type="range" class="range" min="0" max="1" step="0.001" data-attr-value="l.pos" data-attrif-disabled="!l.enabled" data-event-mousedown="psev('grab', l.id)" data-event-mouseup="psev('let', l.id)" data-event-change="psev('pos', l.id, ev.value)"/></div>
    <div data-if="l.kind == 0" class="field vf"><input class="bare" type="text" maxlength="16" data-attr-id="l.kind == 0 ? l.fid : ''" data-value="l.value" data-attrif-disabled="!l.enabled" data-event-focus="psev('focus')" data-event-blur="psev('field', l.id)"/></div>
    
    <div data-if="l.kind == 2" class="dd box wmenukeep" data-class-off="!l.enabled" data-event-mousedown="psev('choose', l.id)"><span class="t">{{l.value}}</span><div class="cv"></div></div>
    <div data-if="l.kind == 2" class="nbtn wmenukeep" data-for="p : l.parts" data-class-off="!l.enabled" data-event-mousedown="psev('presets', l.id)">{{p.label}}</div>
    <div data-if="l.kind == 7" class="wheels"><div class="wh" data-for="w : l.wheels" data-attr-tt="w.label" data-attr-tw="w.tip" data-attr-tk="w.keys">
      <psplot data-attr-id="w.fid" data-event-mousedown="psev('plot', l.id, it_index)" data-event-dblclick="psev('plotdbl', l.id, it_index)"></psplot>
      <div class="wn"><span class="wdot" data-if="w.changed"></span><span class="wnt">{{w.label}}</span></div>
      <span class="ww">{{w.words}}</span>
      <input data-if="w.hasLevel" type="range" class="range quiet" min="0" max="1" step="0.001" data-attr-value="w.pos" data-attrif-disabled="!l.enabled" data-event-mousedown="psev('wgrab', l.id, it_index)" data-event-mouseup="psev('wlet', l.id, it_index)" data-event-change="psev('wpos', l.id, it_index, ev.value)"/>
    </div></div>
    <div data-if="l.kind == 8" class="graph"><psplot data-attr-id="l.kind == 8 ? l.fid : ''" data-style-height="l.height + 'dp'" data-event-mousedown="psev('plot', l.id, 0)" data-event-dblclick="psev('plotdbl', l.id, 0)"></psplot></div>
    <div data-if="l.kind == 3" class="nums"><div class="field nf" data-for="p : l.parts"><input class="bare" type="text" maxlength="12" data-attr-id="p.fid" data-value="p.text" data-attrif-disabled="!l.enabled" data-event-focus="psev('focus')" data-event-blur="psev('part', l.id, it_index)"/></div></div>
    <div data-if="l.kind == 4" class="swatch" data-class-off="!l.enabled" data-style-background-color="l.color" data-event-click="psev('color', l.id)"></div>
    <div data-if="l.kind == 5" class="btns"><div class="nbtn" data-for="p : l.parts" data-class-off="!l.enabled" data-event-click="psev('button', l.id, it_index)"><div class="pic pick" data-if="p.fid == 'pick'"></div><span>{{p.label}}</span></div></div>
    <span data-if="l.kind == 6" class="note">{{l.label}}</span>
  </div>
  <div class="pl" data-if="l.place != ''">{{l.place}}</div>
  <div class="le" data-if="l.kind == 0 &amp;&amp; l.low != ''"><span>{{l.low}}</span><span>{{l.high}}</span></div>
</div>
        <span class="lnk more" data-if="g.hasMore" data-event-click="psev('more', g.id)">{{g.more ? 'Fewer settings' : 'More settings'}}</span>
        <div class="gbody" data-if="g.hasMore &amp;&amp; g.more"><div class="ln" data-for="l : g.extra" data-class-dis="!l.enabled" data-class-lit="l.lit" data-attr-tt="l.label" data-attr-tw="l.enabled ? l.tip : l.why" data-attr-tk="l.enabled ? l.keys : ''" data-attr-tlo="l.low" data-attr-thi="l.high">
  <div class="lr" data-class-tall="l.kind &gt;= 7"><span class="chg" data-if="l.changed"></span><span class="rst" data-if="l.changed" tt="Reset" data-attr-tw="l.dflt" tk="Click~put it back" data-event-click="psev('dflt', l.id)">&#8634;</span>
    <div data-if="l.kind == 1" class="toggle" data-class-on="l.on" data-class-dis="!l.enabled" data-event-click="psev('toggle', l.id)"><div class="knob"></div></div>
    <span class="lab" data-class-wide="l.kind == 1 || l.kind == 2 || l.kind == 4" data-class-sw="l.kind == 1" data-if="l.kind != 5 &amp;&amp; l.kind != 6 &amp;&amp; l.kind != 7 &amp;&amp; l.kind != 8"><span class="lt">{{l.label}}</span></span>
    <div data-if="l.kind == 0" class="trkw"><div class="tk"></div><div class="tfi"><div class="fl" data-style-left="l.fl + '%'" data-style-width="l.fw + '%'"></div></div><input type="range" class="range" min="0" max="1" step="0.001" data-attr-value="l.pos" data-attrif-disabled="!l.enabled" data-event-mousedown="psev('grab', l.id)" data-event-mouseup="psev('let', l.id)" data-event-change="psev('pos', l.id, ev.value)"/></div>
    <div data-if="l.kind == 0" class="field vf"><input class="bare" type="text" maxlength="16" data-attr-id="l.kind == 0 ? l.fid : ''" data-value="l.value" data-attrif-disabled="!l.enabled" data-event-focus="psev('focus')" data-event-blur="psev('field', l.id)"/></div>
    
    <div data-if="l.kind == 2" class="dd box wmenukeep" data-class-off="!l.enabled" data-event-mousedown="psev('choose', l.id)"><span class="t">{{l.value}}</span><div class="cv"></div></div>
    <div data-if="l.kind == 2" class="nbtn wmenukeep" data-for="p : l.parts" data-class-off="!l.enabled" data-event-mousedown="psev('presets', l.id)">{{p.label}}</div>
    <div data-if="l.kind == 7" class="wheels"><div class="wh" data-for="w : l.wheels" data-attr-tt="w.label" data-attr-tw="w.tip" data-attr-tk="w.keys">
      <psplot data-attr-id="w.fid" data-event-mousedown="psev('plot', l.id, it_index)" data-event-dblclick="psev('plotdbl', l.id, it_index)"></psplot>
      <div class="wn"><span class="wdot" data-if="w.changed"></span><span class="wnt">{{w.label}}</span></div>
      <span class="ww">{{w.words}}</span>
      <input data-if="w.hasLevel" type="range" class="range quiet" min="0" max="1" step="0.001" data-attr-value="w.pos" data-attrif-disabled="!l.enabled" data-event-mousedown="psev('wgrab', l.id, it_index)" data-event-mouseup="psev('wlet', l.id, it_index)" data-event-change="psev('wpos', l.id, it_index, ev.value)"/>
    </div></div>
    <div data-if="l.kind == 8" class="graph"><psplot data-attr-id="l.kind == 8 ? l.fid : ''" data-style-height="l.height + 'dp'" data-event-mousedown="psev('plot', l.id, 0)" data-event-dblclick="psev('plotdbl', l.id, 0)"></psplot></div>
    <div data-if="l.kind == 3" class="nums"><div class="field nf" data-for="p : l.parts"><input class="bare" type="text" maxlength="12" data-attr-id="p.fid" data-value="p.text" data-attrif-disabled="!l.enabled" data-event-focus="psev('focus')" data-event-blur="psev('part', l.id, it_index)"/></div></div>
    <div data-if="l.kind == 4" class="swatch" data-class-off="!l.enabled" data-style-background-color="l.color" data-event-click="psev('color', l.id)"></div>
    <div data-if="l.kind == 5" class="btns"><div class="nbtn" data-for="p : l.parts" data-class-off="!l.enabled" data-event-click="psev('button', l.id, it_index)"><div class="pic pick" data-if="p.fid == 'pick'"></div><span>{{p.label}}</span></div></div>
    <span data-if="l.kind == 6" class="note">{{l.label}}</span>
  </div>
  <div class="pl" data-if="l.place != ''">{{l.place}}</div>
  <div class="le" data-if="l.kind == 0 &amp;&amp; l.low != ''"><span>{{l.low}}</span><span>{{l.high}}</span></div>
</div></div>
      </div>
    </div>
  <div id="psfx" data-if="effectsTab">
    <div class="fx" data-for="r : effects" data-class-sel="r.selected" data-class-dis="!r.enabled" data-attr-id="r.fid">
  <div class="pl fxp" data-if="r.place != ''">{{r.place}}</div>
  <div class="fxl" data-if="r.role == 0"><div class="toggle" data-class-on="r.on" data-event-click="psev('efpress', r.id, 0)"><div class="knob"></div></div><span class="fxt">{{r.label}}</span><div class="spacer"></div><div class="nbtn" data-for="b : r.parts" data-event-click="psev('efbtn', r.id, it_index)">{{b.label}}</div></div>
  <div class="fxl" data-if="r.role == 1"><span class="fxpn">Preset</span><div class="spacer"></div><div class="fxdd"><input class="bare" type="text" maxlength="64" data-attr-id="r.fid" data-value="r.label" data-event-focus="psev('focus')" data-event-blur="psev('eftext', r.id, 1)"/><div class="cvb wmenukeep" tt="Presets" tw="The saved effect presets, and saving, importing and exporting them." data-event-mousedown="psev('efchoose', r.id, 1)"><div class="cv"></div></div></div></div>
  <div class="fxl" data-if="r.role == 2"><div class="nbtn" data-for="b : r.parts" data-event-click="psev('efbtn', r.id, it_index)">{{b.label}}</div><div class="spacer"></div><span class="fxs">Auto-save</span><div class="toggle" data-class-on="r.on" data-event-click="psev('efpress', r.id, 3)"><div class="knob"></div></div></div>
  <div class="fxl" data-if="r.role == 3"><span class="note" data-if="r.colour == ''">{{r.label}}</span><span class="note" data-if="r.colour != ''" data-style-color="r.colour">{{r.label}}</span></div>
  <div class="fxe" data-if="r.role == 4" data-class-drag="r.dragging"><div class="grip" tt="Order" tw="The effects run from the top down." tk="Drag~change the order" data-event-mousedown="psev('efgrip', r.id)"><div><span></span><span></span></div><div><span></span><span></span></div><div><span></span><span></span></div></div><div class="toggle" data-class-on="r.on" data-event-click="psev('efpress', r.id, 0)"><div class="knob"></div></div><span class="t" data-event-click="psev('efsel', r.id)">{{r.label}}</span><span class="ms">{{r.ms}}</span></div>
  <div class="fxe" data-if="r.role == 5"><div class="grip off"><div><span></span><span></span></div><div><span></span><span></span></div><div><span></span><span></span></div></div><div class="toggle dis"><div class="knob"></div></div><span class="t muted" data-event-click="psev('efsel', r.id)">{{r.label}}</span><span class="bad">Did not compile</span><span class="lnk" data-event-click="psev('efsel', r.id)">Details</span></div>
  <div class="gh fxsel" data-if="r.role == 6"><div class="chev nochev"></div><span class="t">{{r.label}}</span><div class="spacer"></div><div class="nbtn" data-class-off="!r.enabled" data-for="b : r.parts" tt="Reset" tw="Puts this effect's settings back to their defaults." data-event-click="psev('efbtn', r.id, it_index)">Reset</div></div>
  <div class="gh fxc" data-if="r.role == 10" data-event-click="psev('fxlist')"><div class="chev" data-class-down="r.open"></div><span class="t">{{r.label}}</span></div>
  <div class="fxtot" data-if="r.role == 11"><span>{{r.label}}</span><span>{{r.ms}}</span></div>
  <div class="fxl" data-if="r.role == 7"><span class="note" data-if="r.colour == ''">{{r.label}}</span><span class="note" data-if="r.colour != ''" data-style-color="r.colour">{{r.label}}</span></div>
  <div class="gh fxc" data-if="r.role == 8" data-event-click="psev('efpress', r.id, -1)"><div class="chev" data-class-down="r.open"></div><span class="t">{{r.label}}</span></div>
  <div class="lr fxs9" data-if="r.role == 9">
    <div class="cw" data-for="x : r.w">
      <span class="lab" data-if="x.kind == 0"><span class="lt">{{x.label}}</span></span>
      <span class="lab" data-if="x.kind == 1"><span class="lt">{{x.label}}</span></span>
      <div data-if="x.kind == 1" class="trkw"><div class="tk"></div><div class="tfi"><div class="fl" data-style-left="'0%'" data-style-width="(x.pos * 100) + '%'"></div></div><input type="range" class="range" min="0" max="1" step="0.001" data-attr-value="x.pos" data-event-mousedown="psev('efgrab', r.id, it_index)" data-event-mouseup="psev('eflet')" data-event-change="psev('efpos', r.id, it_index, ev.value)"/></div>
      <div data-if="x.kind == 1" class="field vf"><input class="bare" type="text" maxlength="16" data-attr-id="x.fid" data-value="x.value" data-event-focus="psev('focus')" data-event-blur="psev('eftext', r.id, it_index)"/></div>
      <span class="lab" data-if="x.kind == 2 &amp;&amp; x.label != ''"><span class="lt">{{x.label}}</span></span>
      <div data-if="x.kind == 2" class="field nf"><input class="bare" type="text" maxlength="12" data-attr-id="x.fid" data-value="x.value" data-event-focus="psev('focus')" data-event-blur="psev('eftext', r.id, it_index)"/></div>
      <div data-if="x.kind == 3" class="toggle" data-class-on="x.on" data-event-click="psev('efpress', r.id, it_index)"><div class="knob"></div></div>
      <span class="lab wide" data-if="x.kind == 3"><span class="lt">{{x.label}}</span></span>
      <div class="spacer" data-if="x.kind == 4"></div>
      <div data-if="x.kind == 4" class="dd box wmenukeep" data-event-mousedown="psev('efchoose', r.id, it_index)"><span class="t">{{x.value}}</span><div class="cv"></div></div>
      <span data-if="x.kind == 5" class="lnk" data-event-click="psev('efpress', r.id, it_index)">Reset</span>
      <div data-if="x.kind == 6" class="swatch" data-style-background-color="x.colour" data-event-click="psev('efcolor', r.id, it_index)"></div>
    </div>
  </div>
</div>
  </div>
  </div>
<div id="psr" data-if="finding">
  <div class="empty" data-class-fcount="findNote != 'No setting matches'" data-if="findNote != ''">{{findNote}}</div>
  <div class="ln" data-for="l : found" data-class-dis="!l.enabled" data-class-lit="l.lit" data-attr-tt="l.label" data-attr-tw="l.enabled ? l.tip : l.why" data-attr-tk="l.enabled ? l.keys : ''" data-attr-tlo="l.low" data-attr-thi="l.high">
  <div class="lr" data-class-tall="l.kind &gt;= 7"><span class="chg" data-if="l.changed"></span><span class="rst" data-if="l.changed" tt="Reset" data-attr-tw="l.dflt" tk="Click~put it back" data-event-click="psev('dflt', l.id)">&#8634;</span>
    <div data-if="l.kind == 1" class="toggle" data-class-on="l.on" data-class-dis="!l.enabled" data-event-click="psev('toggle', l.id)"><div class="knob"></div></div>
    <span class="lab" data-class-wide="l.kind == 1 || l.kind == 2 || l.kind == 4" data-class-sw="l.kind == 1" data-if="l.kind != 5 &amp;&amp; l.kind != 6 &amp;&amp; l.kind != 7 &amp;&amp; l.kind != 8"><span class="lt">{{l.label}}</span></span>
    <div data-if="l.kind == 0" class="trkw"><div class="tk"></div><div class="tfi"><div class="fl" data-style-left="l.fl + '%'" data-style-width="l.fw + '%'"></div></div><input type="range" class="range" min="0" max="1" step="0.001" data-attr-value="l.pos" data-attrif-disabled="!l.enabled" data-event-mousedown="psev('grab', l.id)" data-event-mouseup="psev('let', l.id)" data-event-change="psev('pos', l.id, ev.value)"/></div>
    <div data-if="l.kind == 0" class="field vf"><input class="bare" type="text" maxlength="16" data-attr-id="l.kind == 0 ? l.fid : ''" data-value="l.value" data-attrif-disabled="!l.enabled" data-event-focus="psev('focus')" data-event-blur="psev('field', l.id)"/></div>
    
    <div data-if="l.kind == 2" class="dd box wmenukeep" data-class-off="!l.enabled" data-event-mousedown="psev('choose', l.id)"><span class="t">{{l.value}}</span><div class="cv"></div></div>
    <div data-if="l.kind == 2" class="nbtn wmenukeep" data-for="p : l.parts" data-class-off="!l.enabled" data-event-mousedown="psev('presets', l.id)">{{p.label}}</div>
    <div data-if="l.kind == 7" class="wheels"><div class="wh" data-for="w : l.wheels" data-attr-tt="w.label" data-attr-tw="w.tip" data-attr-tk="w.keys">
      <psplot data-attr-id="w.fid" data-event-mousedown="psev('plot', l.id, it_index)" data-event-dblclick="psev('plotdbl', l.id, it_index)"></psplot>
      <div class="wn"><span class="wdot" data-if="w.changed"></span><span class="wnt">{{w.label}}</span></div>
      <span class="ww">{{w.words}}</span>
      <input data-if="w.hasLevel" type="range" class="range quiet" min="0" max="1" step="0.001" data-attr-value="w.pos" data-attrif-disabled="!l.enabled" data-event-mousedown="psev('wgrab', l.id, it_index)" data-event-mouseup="psev('wlet', l.id, it_index)" data-event-change="psev('wpos', l.id, it_index, ev.value)"/>
    </div></div>
    <div data-if="l.kind == 8" class="graph"><psplot data-attr-id="l.kind == 8 ? l.fid : ''" data-style-height="l.height + 'dp'" data-event-mousedown="psev('plot', l.id, 0)" data-event-dblclick="psev('plotdbl', l.id, 0)"></psplot></div>
    <div data-if="l.kind == 3" class="nums"><div class="field nf" data-for="p : l.parts"><input class="bare" type="text" maxlength="12" data-attr-id="p.fid" data-value="p.text" data-attrif-disabled="!l.enabled" data-event-focus="psev('focus')" data-event-blur="psev('part', l.id, it_index)"/></div></div>
    <div data-if="l.kind == 4" class="swatch" data-class-off="!l.enabled" data-style-background-color="l.color" data-event-click="psev('color', l.id)"></div>
    <div data-if="l.kind == 5" class="btns"><div class="nbtn" data-for="p : l.parts" data-class-off="!l.enabled" data-event-click="psev('button', l.id, it_index)"><div class="pic pick" data-if="p.fid == 'pick'"></div><span>{{p.label}}</span></div></div>
    <span data-if="l.kind == 6" class="note">{{l.label}}</span>
  </div>
  <div class="pl" data-if="l.place != ''">{{l.place}}</div>
  <div class="le" data-if="l.kind == 0 &amp;&amp; l.low != ''"><span>{{l.low}}</span><span>{{l.high}}</span></div>
</div>
  <div class="fx" data-for="r : foundFx" data-class-sel="r.selected" data-class-dis="!r.enabled" data-attr-id="r.fid">
  <div class="fxl" data-if="r.role == 0"><div class="toggle" data-class-on="r.on" data-event-click="psev('efpress', r.id, 0)"><div class="knob"></div></div><span class="fxt">{{r.label}}</span><div class="spacer"></div><div class="nbtn" data-for="b : r.parts" data-event-click="psev('efbtn', r.id, it_index)">{{b.label}}</div></div>
  <div class="fxl" data-if="r.role == 1"><span class="fxpn">Preset</span><div class="spacer"></div><div class="fxdd"><input class="bare" type="text" maxlength="64" data-attr-id="r.fid" data-value="r.label" data-event-focus="psev('focus')" data-event-blur="psev('eftext', r.id, 1)"/><div class="cvb wmenukeep" tt="Presets" tw="The saved effect presets, and saving, importing and exporting them." data-event-mousedown="psev('efchoose', r.id, 1)"><div class="cv"></div></div></div></div>
  <div class="fxl" data-if="r.role == 2"><div class="nbtn" data-for="b : r.parts" data-event-click="psev('efbtn', r.id, it_index)">{{b.label}}</div><div class="spacer"></div><span class="fxs">Auto-save</span><div class="toggle" data-class-on="r.on" data-event-click="psev('efpress', r.id, 3)"><div class="knob"></div></div></div>
  <div class="fxl" data-if="r.role == 3"><span class="note" data-if="r.colour == ''">{{r.label}}</span><span class="note" data-if="r.colour != ''" data-style-color="r.colour">{{r.label}}</span></div>
  <div class="fxe" data-if="r.role == 4" data-class-drag="r.dragging"><div class="grip" tt="Order" tw="The effects run from the top down." tk="Drag~change the order" data-event-mousedown="psev('efgrip', r.id)"><div><span></span><span></span></div><div><span></span><span></span></div><div><span></span><span></span></div></div><div class="toggle" data-class-on="r.on" data-event-click="psev('efpress', r.id, 0)"><div class="knob"></div></div><span class="t" data-event-click="psev('efsel', r.id)">{{r.label}}</span><span class="ms">{{r.ms}}</span></div>
  <div class="fxe" data-if="r.role == 5"><div class="grip off"><div><span></span><span></span></div><div><span></span><span></span></div><div><span></span><span></span></div></div><div class="toggle dis"><div class="knob"></div></div><span class="t muted" data-event-click="psev('efsel', r.id)">{{r.label}}</span><span class="bad">Did not compile</span><span class="lnk" data-event-click="psev('efsel', r.id)">Details</span></div>
  <div class="gh fxsel" data-if="r.role == 6"><div class="chev nochev"></div><span class="t">{{r.label}}</span><div class="spacer"></div><div class="nbtn" data-class-off="!r.enabled" data-for="b : r.parts" tt="Reset" tw="Puts this effect's settings back to their defaults." data-event-click="psev('efbtn', r.id, it_index)">Reset</div></div>
  <div class="gh fxc" data-if="r.role == 10" data-event-click="psev('fxlist')"><div class="chev" data-class-down="r.open"></div><span class="t">{{r.label}}</span></div>
  <div class="fxtot" data-if="r.role == 11"><span>{{r.label}}</span><span>{{r.ms}}</span></div>
  <div class="fxl" data-if="r.role == 7"><span class="note" data-if="r.colour == ''">{{r.label}}</span><span class="note" data-if="r.colour != ''" data-style-color="r.colour">{{r.label}}</span></div>
  <div class="gh fxc" data-if="r.role == 8" data-event-click="psev('efpress', r.id, -1)"><div class="chev" data-class-down="r.open"></div><span class="t">{{r.label}}</span></div>
  <div class="lr fxs9" data-if="r.role == 9">
    <div class="cw" data-for="x : r.w">
      <span class="lab" data-if="x.kind == 0"><span class="lt">{{x.label}}</span></span>
      <span class="lab" data-if="x.kind == 1"><span class="lt">{{x.label}}</span></span>
      <div data-if="x.kind == 1" class="trkw"><div class="tk"></div><div class="tfi"><div class="fl" data-style-left="'0%'" data-style-width="(x.pos * 100) + '%'"></div></div><input type="range" class="range" min="0" max="1" step="0.001" data-attr-value="x.pos" data-event-mousedown="psev('efgrab', r.id, it_index)" data-event-mouseup="psev('eflet')" data-event-change="psev('efpos', r.id, it_index, ev.value)"/></div>
      <div data-if="x.kind == 1" class="field vf"><input class="bare" type="text" maxlength="16" data-attr-id="x.fid" data-value="x.value" data-event-focus="psev('focus')" data-event-blur="psev('eftext', r.id, it_index)"/></div>
      <span class="lab" data-if="x.kind == 2 &amp;&amp; x.label != ''"><span class="lt">{{x.label}}</span></span>
      <div data-if="x.kind == 2" class="field nf"><input class="bare" type="text" maxlength="12" data-attr-id="x.fid" data-value="x.value" data-event-focus="psev('focus')" data-event-blur="psev('eftext', r.id, it_index)"/></div>
      <div data-if="x.kind == 3" class="toggle" data-class-on="x.on" data-event-click="psev('efpress', r.id, it_index)"><div class="knob"></div></div>
      <span class="lab wide" data-if="x.kind == 3"><span class="lt">{{x.label}}</span></span>
      <div class="spacer" data-if="x.kind == 4"></div>
      <div data-if="x.kind == 4" class="dd box wmenukeep" data-event-mousedown="psev('efchoose', r.id, it_index)"><span class="t">{{x.value}}</span><div class="cv"></div></div>
      <span data-if="x.kind == 5" class="lnk" data-event-click="psev('efpress', r.id, it_index)">Reset</span>
      <div data-if="x.kind == 6" class="swatch" data-style-background-color="x.colour" data-event-click="psev('efcolor', r.id, it_index)"></div>
    </div>
  </div>
  <div class="pl fxp" data-if="r.place != ''">{{r.place}}</div>
</div>
</div>
</div>
<div class="wfoot">
  <div class="nbtn" data-class-off="!canUndo" tt="Undo" tw="Takes back the last change." tk="Ctrl Z~undo" data-event-click="psev('undo')">Undo</div>
  <div class="nbtn" data-class-off="!canRedo" tt="Redo" tw="Makes the change you took back again." tk="Ctrl Y~redo" data-event-click="psev('redo')">Redo</div>
  <div class="spacer"></div>
  <div class="nbtn" data-if="canRevert" tt="Revert" tw="Back to the look as it was saved." data-event-click="psev('revert')">Revert</div>
  <div class="nbtn" tt="Save as" tw="Saves these settings as a new look." data-event-click="psev('saveas')">Save as&#8230;</div>
  <div class="nbtn accent" data-class-off="!canSave" tt="Save" tw="Saves these settings in the look." data-event-click="psev('save')">Save</div>
</div>
<div id="pstip"><div class="tipcard"><div class="tt">{{tip}}</div><div class="tw">{{tipWhat}}</div>
  <div class="ts" data-if="tipLow != ''"><div class="lo"><span class="chev left"></span>{{tipLow}}</div><div class="hi">{{tipHigh}}<span class="chev right"></span></div></div>
  <div class="tc" data-for="k : tipKeys" data-class-more="k.more"><span class="hk">{{k.key}}</span><span>{{k.line}}</span></div></div></div>
)rml";

// ---- the window's chrome (ssnewuiphotostudio.cpp): the header with the pills, the grip; the contents between ----
inline constexpr const char* kPhotoStudioWindowStyle = R"rcss(
.wtic { display: block; decorator: llimage(NewUI_PhotoStudio_Icon solid); }
.whead .pill { flex: 0 0 auto; height: 22dp; line-height: 20dp; padding: 0 8dp; border: 1dp $borderStrong; border-radius: 11dp; background-color: $selected;
               color: $text; font-size: $fontCaption; font-weight: $weightStrong; white-space: nowrap; cursor: pointer; } /* board 37; a click undoes it */
.whead .pill:hover { border-color: $accent; }
.whead .wslot { gap: 6dp; margin-left: 2dp; }
)rcss";
inline constexpr const char* kPhotoStudioWindowTop = R"rml(<div data-model="photostudio" class="wframe">
<whead><span class="pill" data-if="skyFrozen" tt="Sky frozen" tw="The sky holds at one time of day." tk="Click~let the day cycle run again" data-event-click="psev('thaw')">Sky frozen</span><span class="pill" data-if="focusLocked" tt="Focus locked" tw="Depth of field holds its focus where it is." tk="Click~let it follow again" data-event-click="psev('unlockfocus')">Focus locked</span></whead>
)rml";

// The window's document: its chrome around the contents.
inline const std::string& photoStudioWindowRml()
{
    static const std::string doc = std::string("<rml><head><title>photostudio</title><style>") + kPhotoStudioWindowStyle +
                                   kPhotoStudioPanelStyle + "</style></head><body>" + kPhotoStudioWindowTop +
                                   kPhotoStudioPanelRml + "\n<wgrip/>\n</div></body></rml>";
    return doc;
}
} // namespace SSNewUIPhotoStudioDocs
