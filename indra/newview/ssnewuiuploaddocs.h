// #703 The Upload window's document (decision 27, boards 30 to 30e): data model "upload" (ssnewuiuploadview.h),
// controller ssnewuiupload.cpp. Under the header (title, how many files, the more button: Add files..., Add a folder...,
// Clear the list, then where it lives and Open classic uploader last), Add files... and Into (where the batch goes, a
// menu and a drop target for an inventory folder, board 30d) on one row; empty, board 30d's drop area; then the list of files
// (rows 30 dp: the kind's icon, the name, what it becomes (a menu where it can be more than one thing), its size, length
// or items, its fee at the right), a muted note under the list for a file that cannot upload, and the pane beside it
// (296 dp): the selected file's name and only its own kind's settings, or what several selected rows can be set to. The
// footer counts items with the total and the balance, Clear, and Upload with the amount on it. Once sent (board 30e) a
// row is its progress (waiting, its share, done with a link to where it went, failed with why and Retry), a sent row's
// pane says how it went, and the footer has the progress and Stop, then the end line with Retry for the failures. Sizes
// in dp, colours the kit's.
#pragma once

namespace SSNewUIUploadDocs
{
inline constexpr const char* kUploadRml = R"rml(<rml><head><title>upload</title><style>
.wtic { display: block; decorator: llimage(NewUI_Upload_Icon solid); }
#ubody { display: flex; flex-direction: column; gap: 8dp; padding: 6dp 10dp 10dp 10dp; }
.utool { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 26dp; height: 26dp; }
.utool .nbtn { height: 24dp; line-height: 22dp; padding: 0 10dp; }
.utool .nbtn.off, .udd.off { opacity: 0.45; cursor: default; }
.utool .cap { margin-left: 8dp; font-size: $fontCaption; color: $muted; }
#uinto { flex: 0 0 168dp; width: 168dp; }
.umain { display: flex; flex-direction: row; gap: 12dp; flex: 1 1 0; min-height: 0; }
/* the list */
#ulist { display: flex; flex-direction: column; gap: 1dp; flex: 1 1 0; min-width: 0; overflow-y: auto; padding-right: 2dp; }
#ulist scrollbarvertical { width: 4dp; background-color: transparent; }
#ulist scrollbarvertical slidertrack { width: 4dp; }
#ulist scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.urow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 30dp; height: 30dp; padding: 0 6dp;
        border-radius: $radiusControl; cursor: pointer; }
.urow:hover { background-color: $hover; }
/* a row and the heading over it (the rows that did not upload, grouped below the others) */
.urw { display: flex; flex-direction: column; gap: 1dp; flex: 0 0 auto; max-height: 31dp; opacity: 1;
       transition: opacity 0.3s quadratic-out, max-height 0.3s 0.3s cubic-in-out; }
.urw.hd { max-height: 80dp; }
.urw.kids { max-height: 400dp; }
/* board 30g: a material's row in fixed columns (name, kind, textures, fee), its fee under its model's (the row's
   reload and remove buttons keep their room: 2 x (10 + 20) dp) */
.ukid { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 24dp; height: 24dp; padding: 0 66dp 0 34dp; font-size: $fontCaption; color: $muted; }
.ukid .nm { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $text; }
.ukid .k { flex: 0 0 56dp; width: 56dp; white-space: nowrap; overflow: hidden; }
.ukid .tx { flex: 0 0 140dp; width: 140dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.ukid .tx.sh, .umat .cap.sh { text-decoration: underline; }
.ukid .fee { flex: 0 0 56dp; width: 56dp; text-align: right; color: $text; }
.ukid .cbx { flex: 0 0 16dp; margin-left: -24dp; }
.ukid .cbx.fixed { cursor: default; opacity: 0.5; }
.ukid .cbx.fixed:hover { border-color: $borderStrong; }
.ukid .cbx.fixed.on:hover { border-color: $accent; }
.ukid.off .nm, .ukid.off .k { color: $muted; text-decoration: line-through; }
/* uploaded a while ago (ssupload::kFadeSec): it fades and closes up, the rows under it moving up */
.urw.fade { max-height: 0dp; opacity: 0; overflow: hidden; pointer-events: none; }
.ugh { display: block; margin: 8dp 6dp 2dp 6dp; font-size: $fontCaption; line-height: 16dp; color: $muted; }
/* the row's remove button, shown while the pointer is on the row (owner, 2026-12-07) */
.urow .urm { display: flex; align-items: center; justify-content: center; flex: 0 0 20dp; width: 20dp; height: 20dp;
             border-radius: $radiusControl; visibility: hidden; cursor: pointer; }
.urow:hover .urm { visibility: visible; }
.urow .urm:hover { background-color: $hover; }
.urow .urm .ic-x { width: 10dp; height: 10dp; margin: 0; }
.urow .urm .ic-x .a, .urow .urm .ic-x .b { top: 4.25dp; width: 12dp; background-color: $muted; }
.urow .urm:hover .ic-x .a, .urow .urm:hover .ic-x .b { background-color: $text; }
.urow.sel { background-color: $selected; }
.urow .uic { width: 18dp; height: 18dp; flex: 0 0 18dp; image-color: $muted; }
.urow.sel .uic { image-color: $text; }
.urow .unm { flex: 1 1 0; min-width: 120dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $text; }
.urow.sel .unm { font-weight: $weightStrong; }
.urow .uk { flex: 0 0 110dp; width: 110dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $muted;
            font-size: $fontCaption; }
.udd { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 110dp; width: 110dp; height: 22dp;
       box-sizing: border-box; padding: 0 6dp 0 8dp; border: 1dp $border; border-radius: 6dp; background-color: $field;
       font-size: $fontCaption; color: $text; cursor: pointer; }
.udd:hover { border-color: $borderStrong; }
.udd .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.udd .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.urow .ufact { flex: 0 1 130dp; width: 130dp; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $muted;
               font-size: $fontCaption; }
.urow .ufact.bad { color: $bad; }
.urow.dim .unm, .urow .ufact.dim { color: $muted; }
.urow .ufee { flex: 0 0 56dp; width: 56dp; text-align: right; white-space: nowrap; font-size: $fontCaption; color: $text; }
/* a sent row: its state, a bar for a row of several items, the link to where it went, Retry */
.urow .ust { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 196dp; width: 196dp; min-width: 0;
             font-size: $fontCaption; color: $muted; }
.urow .ust .t { flex: 0 1 auto; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.urow .ust.ok .t { color: $good; }
.urow .ust.bad .t { color: $bad; }
.urow .ust .nbtn { height: 22dp; line-height: 20dp; padding: 0 9dp; flex: 0 0 auto; }
.upb { display: block; flex: 0 0 60dp; width: 60dp; height: 4dp; border-radius: 2dp; background-color: $borderStrong; }
.upb .f { display: block; height: 4dp; border-radius: 2dp; background-color: $accent; }
.ulnote { display: block; flex: 0 0 auto; margin: 6dp 6dp 0 6dp; line-height: 16dp; font-size: $fontCaption; color: $bad; }
/* the pane: the selected file's settings */
#upane { display: flex; flex-direction: column; gap: 4dp; flex: 0 0 296dp; width: 296dp; min-height: 0; overflow-y: auto;
         padding: 2dp 10dp 0 12dp; border-left: 1dp $border; }
.uprev { display: flex; flex-direction: row; justify-content: center; flex: 0 0 auto; padding: 6dp 0; }
.uprevpic { flex: 0 0 auto; }
/* board 30f: a row's reload button (beside its remove button, on the pointer's row; turning while its file is read) */
.urow .urr { display: flex; align-items: center; justify-content: center; flex: 0 0 20dp; width: 20dp; height: 20dp;
             border-radius: $radiusControl; visibility: hidden; cursor: pointer; }
.urow:hover .urr, .urow .urr.spin, .urow .urr.wait { visibility: visible; }
.urow .urr:hover { background-color: $hover; }
.urow .urr .ic { width: 12dp; height: 12dp; decorator: llimage(NewUI_Reset_Icon solid); image-color: $muted; }
.urow .urr:hover .ic { image-color: $text; }
.urow .urr.spin .ic { image-color: $accent; animation: 1s linear-in-out infinite urrSpin; }
.urow .urr.wait .ic { opacity: 0.45; }
@keyframes urrSpin { from { transform: rotate(0deg); } to { transform: rotate(360deg); } }
/* board 30f: the model's picture, full width; the two numbers that matter; values cut short, whole on hover */
#umprev { position: relative; display: flex; align-items: center; justify-content: center; flex: 0 0 168dp; height: 168dp;
          border-radius: $radiusControl; border: 1dp $border; background-color: $field; overflow: hidden; cursor: move; }
#umprev .ufr { position: absolute; right: 6dp; top: 6dp; width: 22dp; height: 22dp; display: flex; align-items: center;
               justify-content: center; border-radius: $radiusControl; background-color: $raised; cursor: pointer; }
#umprev .ufr .ic { width: 13dp; height: 13dp; decorator: llimage(NewUI_Home_Icon solid); image-color: $muted; }
#umprev .ufr:hover .ic { image-color: $text; }
#umprev .uhint { position: absolute; left: 8dp; bottom: 6dp; font-size: $fontCaption; color: $muted; visibility: hidden; }
#umprev:hover .uhint { visibility: visible; }
.ustats { display: flex; flex-direction: row; gap: 6dp; flex: 0 0 auto; margin: 2dp 0; }
.ustat { display: flex; flex-direction: column; flex: 1 1 0; padding: 6dp 10dp; border-radius: $radiusControl; background-color: $chip; border: 1dp $border; }
.ustat .v { font-size: 18dp; line-height: 22dp; font-weight: $weightStrong; color: $text; }
.ustat .l { font-size: $fontCaption; color: $muted; }
.uval.cut { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.nbtn.uwide { display: flex; flex-direction: row; align-items: center; justify-content: center; gap: 6dp; flex: 0 0 auto; }
.nbtn.uwide .ic { width: 12dp; height: 12dp; decorator: llimage(NewUI_External_Icon solid); image-color: $text; }
.usec.click { cursor: pointer; }
.uph { display: block; flex: 0 0 auto; height: 24dp; line-height: 24dp; font-weight: $weightStrong; color: $text;
       white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.upn { display: flex; flex-direction: column; gap: 4dp; flex: 0 0 auto; }
.ufrow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 28dp; height: 28dp; }
.ufrow.click { cursor: pointer; }
.ufrow .ulab { flex: 0 0 96dp; width: 96dp; color: $muted; white-space: nowrap; }
.ufrow .uval { flex: 1 1 0; min-width: 0; color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.ufrow .field { flex: 1 1 0; height: 26dp; padding: 0 8dp; line-height: 24dp; margin: 0; }
.ufrow .toggle { margin-left: 0; }
.ucap { display: block; flex: 0 0 auto; margin: -2dp 0 4dp 106dp; line-height: 16dp; font-size: $fontCaption; color: $muted; }
.ucap.wide { margin-left: 0; }
.unote { display: block; flex: 0 0 auto; margin-top: 8dp; line-height: 16dp; font-size: $fontCaption; color: $muted; }
.unote.bad { color: $bad; }
.usec { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 26dp; height: 26dp; margin-top: 6dp;
        font-weight: $weightStrong; color: $text; }
.usec .cnt { font-weight: normal; color: $muted; font-size: $fontCaption; }
.umsg { display: block; flex: 0 0 auto; padding: 6dp 8dp; border-radius: 6dp; background-color: $chip; line-height: 18dp;
        color: $text; word-break: break-word; }
.umsg.bad { background-color: #ff8a801a; color: $bad; }
.useg { display: flex; flex-direction: row; gap: 2dp; flex: 0 1 auto; padding: 2dp; border: 1dp $border; border-radius: 7dp;
        background-color: $chip; }
.sg { height: 20dp; line-height: 20dp; padding: 0 9dp; border-radius: 5dp; color: $muted; font-size: $fontCaption; white-space: nowrap;
      cursor: pointer; }
.sg:hover { background-color: $hover; color: $text; }
.sg.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
.lnk { color: $accent; font-weight: $weightStrong; cursor: pointer; }
.lnk:hover { text-decoration: underline; }
.umat { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 26dp; height: 26dp; }
.umat .nm { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $text; }
.umat .cap { flex: 0 0 auto; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.umat .fee { flex: 0 0 50dp; width: 50dp; text-align: right; font-size: $fontCaption; color: $text; }
/* the empty window (board 30d): the drop area, a dashed outline at its 12 dp radius (the kit's .dash), lit in the accent
   while files from outside the viewer are dragged over the window */
#udrop { position: relative; display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 8dp;
         flex: 1 1 0; min-height: 0; padding: 0 40dp; border-radius: 12dp; text-align: center; }
#udrop.on { background-color: $selectedSoft; }
#udrop { cursor: pointer; } /* a click chooses files, as Add files (owner, 2026-12-07) */
#udrop.off { cursor: default; }
#udrop > .dash { display: block; }
#udrop > .dash .dt, #udrop > .dash .db { left: 12dp; right: 12dp; }
#udrop > .dash .dl, #udrop > .dash .dr { top: 12dp; bottom: 12dp; }
#udrop > .dash .c1, #udrop > .dash .c2, #udrop > .dash .c3, #udrop > .dash .c4 { width: 12dp; height: 12dp; }
#udrop > .dash .c1 { border-top-left-radius: 12dp; }
#udrop > .dash .c2 { border-top-right-radius: 12dp; }
#udrop > .dash .c3 { border-bottom-right-radius: 12dp; }
#udrop > .dash .c4 { border-bottom-left-radius: 12dp; }
#udrop.on > .dash .dt, #udrop.on > .dash .db {
    decorator: repeating-linear-gradient(90deg, $accent 0dp, $accent 4dp, transparent 4dp, transparent 7dp); }
#udrop.on > .dash .dl, #udrop.on > .dash .dr {
    decorator: repeating-linear-gradient(180deg, $accent 0dp, $accent 4dp, transparent 4dp, transparent 7dp); }
#udrop.on > .dash .c1, #udrop.on > .dash .c2, #udrop.on > .dash .c3, #udrop.on > .dash .c4 { border-color: $accent; }
#udrop .dic { display: block; width: 28dp; height: 28dp; decorator: llimage(NewUI_Upload_Icon solid); image-color: $muted; }
#udrop.on .dic { image-color: $accent; }
#udrop .b { display: block; font-weight: $weightStrong; color: $text; }
#udrop .cap { display: block; font-size: $fontCaption; line-height: 16dp; color: $muted; }
#ufoot .cap { font-size: $fontCaption; color: $muted; white-space: nowrap; }
#ufoot .nbtn.off { opacity: 0.45; cursor: default; }
</style></head><body><div data-model="upload" class="wframe">
<whead/>
<div id="ubody" class="wbody" data-event-mousedown="upev('body')">
  <div class="utool"><div id="uadd" class="nbtn" data-class-off="busy" data-event-click="upev('add')">{{wAddFiles}}</div><span class="cap">{{wInto}}</span><div id="uinto" class="udd wmenukeep" data-class-off="!intoOn" data-event-mousedown="upev('into')"><span class="t">{{intoName}}</span><div class="cv"></div></div><div class="spacer"></div><div id="uclear" class="nbtn" data-if="!busy &amp;&amp; rows.size &gt; 0" data-event-click="upev('clear')">{{wClear}}</div></div>
  <div id="udrop" data-if="rows.size == 0" data-class-on="dropOn" data-class-off="busy" data-event-click="upev('add')"><div class="dash"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div><div class="c1"></div><div class="c2"></div><div class="c3"></div><div class="c4"></div></div><div class="dic"></div><span class="b">{{wDropHere}}</span><span class="cap">{{wEmpty}}</span></div>
  <div class="umain" data-if="rows.size &gt; 0">
    <div id="ulist">
      <div class="urw" data-for="r, ri : rows" data-class-fade="r.fade" data-class-hd="r.head != ''" data-class-kids="r.kids.size &gt; 0"><div class="ugh" data-if="r.head != ''">{{r.head}}</div>
      <div class="urow" data-class-sel="r.sel" data-class-dim="r.dim" data-event-mousedown="upev('row', ri)">
        <div class="uic" data-style-decorator="r.icon"></div>
        <span class="unm">{{r.name}}</span>
        <span class="uk" data-if="!r.menu || r.up">{{r.kind}}</span>
        <div class="udd wmenukeep" data-if="r.menu &amp;&amp; !r.up" data-event-mousedown="upev('kind', ri)"><span class="t">{{r.kind}}</span><div class="cv"></div></div>
        <span class="ufact" data-if="!r.up" data-class-bad="r.bad" data-class-dim="r.dim" data-attr-title="r.fact">{{r.fact}}</span>
        <span class="ufee" data-if="!r.up">{{r.fee}}</span>
        <div class="ust" data-if="r.up" data-class-ok="r.stc == 'ok'" data-class-bad="r.stc == 'bad'">
          <div class="upb" data-if="r.prog"><div class="f" data-style-width="r.pct + '%'"></div></div>
          <span class="t" data-if="r.st != ''">{{r.st}}</span>
          <span class="lnk" data-if="r.link != ''" data-event-click="upev('where', ri)">{{r.link}}</span>
          <div class="nbtn" data-if="r.retry" data-event-click="upev('retry', ri)">{{wRetry}}</div>
        </div>
        <div class="urr" data-if="!busy &amp;&amp; r.reload" data-class-spin="r.spin" data-class-wait="r.wait" data-attr-title="wReload" data-event-mousedown="upev('reload', ri)"><div class="ic"></div></div>
        <div class="urm" data-if="!busy" data-attr-title="wRemove" data-event-mousedown="upev('rm', ri)"><ic name="x"/></div>
      </div>
      <div class="ukid" data-for="k, ki : r.kids" data-class-off="!k.on"><div class="cbx" data-class-on="k.on" data-class-fixed="k.fixed" data-attr-title="k.on ? wMatLeaveOut : wMatPutBack" data-event-click="upev('mat', ri, ki)"></div><span class="nm">{{k.name}}</span><span class="k">{{wMaterialKind}}</span><span class="tx" data-class-sh="k.shared != ''" data-attr-title="k.shared">{{k.textures}}</span><span class="fee">{{k.fee}}</span></div></div>
      <span class="ulnote" data-if="listNote != ''">{{listNote}}</span>
    </div>
    <div id="upane">
      <span class="unote" data-if="pane == '' &amp;&amp; rows.size &gt; 0">{{wPickOne}}</span>
      <div class="uph" data-if="paneTitle != ''">{{paneTitle}}</div>
      <div class="ufrow" data-if="nameOn"><span class="ulab">{{wName}}</span><div class="field"><input id="uname" class="bare" type="text" maxlength="63" data-value="fName" data-event-blur="upev('name')"/></div></div>
      <span class="umsg bad" data-if="pane == 'error'">{{paneNote}}</span>
      <!-- a picture: its detected transparency, its size (full size above 1024 at the higher fee), lossless at 128 x 128 or less -->
      <div id="up-picture" class="upn" data-if="pane == 'picture'">
        <div class="uprev" data-if="prevOn"><div class="uprevpic" data-style-decorator="prev" data-style-width="prevW + 'dp'" data-style-height="prevH + 'dp'"></div></div>
        <div class="ufrow"><span class="ulab">{{wTransparency}}</span><span class="uval">{{alpha}}</span></div>
        <span class="ucap" data-if="alphaNote != ''">{{alphaNote}}</span>
        <div class="ufrow"><span class="ulab">{{wSize}}</span><span class="uval" data-if="!sizeChoice">{{sizeLimit}}</span><div class="useg" data-if="sizeChoice"><div class="sg" data-class-on="!full" data-event-click="upev('full', 0)">{{sizeLimit}}</div><div class="sg" data-class-on="full" data-attr-title="wFullSize" data-event-click="upev('full', 1)">{{sizeFull}}</div></div></div>
        <span class="ucap" data-if="sizeChoice">{{fullNote}}</span>
        <div class="ufrow click" data-if="losslessOn" data-attr-tip="wLossless" tipw="Keeps every pixel exactly as in the file, with no compression blur. The upload is larger and slower to load." data-event-click="upev('lossless')"><span class="ulab">{{wLossless}}</span><div class="toggle" data-class-on="lossless"><div class="knob"></div></div></div>
        <span class="unote" data-if="!losslessOn">{{losslessNote}}</span>
      </div>
      <!-- a sound: its length, the parts it uploads as, the music notecard for several parts -->
      <div id="up-sound" class="upn" data-if="pane == 'sound'">
        <div class="ufrow"><div id="uplay" class="nbtn" data-class-on="sndPlaying" data-event-click="upev('playSound')"><span data-if="!sndPlaying">{{wPlay}}</span><span data-if="sndPlaying">{{wStopSound}}</span></div><span class="ucap" data-if="sndTime != ''">{{sndTime}}</span></div>
        <span class="umsg bad" data-if="sndNote != ''">{{sndNote}}</span>
        <div class="ufrow"><span class="ulab">{{wLength}}</span><span class="uval">{{length}}</span></div>
        <div class="ufrow"><span class="ulab">{{wParts}}</span><span class="uval">{{partsText}}</span></div>
        <span class="ucap" data-if="partsNote != ''">{{partsNote}}</span>
        <div class="ufrow click" data-if="musicOn" data-event-click="upev('music')"><span class="ulab">{{wMusic}}</span><div class="toggle" data-class-on="music"><div class="knob"></div></div></div>
        <span class="ucap" data-if="musicOn">{{musicNote}}</span>
      </div>
      <!-- an animation: a .bvh's length, and its uploader for priority, loop and hand pose (an .anim has none) -->
      <div id="up-animation" class="upn" data-if="pane == 'animation'">
        <div class="ufrow" data-if="length != ''"><span class="ulab">{{wLength}}</span><span class="uval">{{length}}</span></div>
        <div class="ufrow" data-if="animOpen"><span class="lnk" data-event-click="upev('openAnimation')">{{wOpenAnimation}}</span></div>
        <span class="ucap wide" data-if="animOpen">{{wAnimationNote}}</span>
      </div>
      <!-- a script: the script window's check, before anything is spent -->
      <div id="up-script" class="upn" data-if="pane == 'script'">
        <div class="usec"><span>{{wProblems}}</span><span class="cnt">{{problemCount}}</span></div>
        <span class="umsg" data-class-bad="problemBad">{{problem}}</span>
        <span class="ucap wide" data-if="problemBad">{{wStillUploads}}</span>
      </div>
      <!-- a notecard -->
      <div id="up-notecard" class="upn" data-if="pane == 'notecard'">
        <div class="ufrow"><span class="ulab">{{wLines}}</span><span class="uval">{{lines}}</span></div>
      </div>
      <!-- a material file: its materials, their textures and fees -->
      <div id="up-material" class="upn" data-if="pane == 'material'">
        <div class="usec"><span>{{wMaterials}}</span></div>
        <div class="umat" data-for="m : mats"><span class="nm">{{m.name}}</span><span class="cap" data-class-sh="m.shared != ''" data-attr-title="m.shared">{{m.textures}}</span><span class="fee">{{m.fee}}</span></div>
        <span class="unote">{{wMaterialsNote}}</span>
      </div>
      <!-- a model: the model uploader -->
      <div id="up-model" class="upn" data-if="pane == 'model'">
        <div id="umprev" data-event-mousescroll="upev('wheel', ev.wheel_delta_y)">
          <div class="uprevpic" data-if="prevOn" data-style-decorator="prev" data-style-width="prevW + 'dp'" data-style-height="prevH + 'dp'"></div>
          <span class="ucap" data-if="!prevOn &amp;&amp; prevNote != ''">{{prevNote}}</span>
          <div class="ufr" data-if="prevOn" data-attr-title="wFrameAgain" data-event-click="upev('frame')"><div class="ic"></div></div>
          <span class="uhint" data-if="prevOn">{{wPreviewHint}}</span>
        </div>
        <div class="ustats"><div class="ustat"><span class="v">{{modelLi}}</span><span class="l">{{wModelLandImpact}}</span></div><div class="ustat"><span class="v">{{modelFee}}</span><span class="l">{{wModelFee}}</span></div></div>
        <div class="ufrow"><span class="ulab">{{wModelDetail}}</span><span class="uval cut" data-attr-title="modelDetailFull">{{modelDetail}}</span></div>
        <div class="ufrow"><span class="ulab">{{wCollidesAs}}</span><span class="uval cut" data-attr-title="modelPhysicsFull">{{modelPhysics}}</span></div>
        <div class="ufrow"><span class="ulab">{{wModelSize}}</span><span class="uval">{{modelSize}}</span></div>
        <div class="ufrow"><span class="ulab">{{wModelSettings}}</span><span class="uval">{{modelSettings}}</span></div>
        <div class="nbtn uwide" data-class-off="busy" data-event-click="upev('openModel')"><div class="ic"></div><span>{{wOpenModel}}</span></div>
        <div class="usec click" data-if="mats.size &gt; 0" data-event-click="upev('matsFold')"><span class="chev" data-class-down="matsOpen" data-class-right="!matsOpen"></span><span>{{wModelMats}}</span><span class="cnt">{{mats.size}}</span></div>
        <div class="umat" data-if="matsOpen" data-for="m : mats"><span class="nm">{{m.name}}</span><span class="cap" data-class-sh="m.shared != ''" data-attr-title="m.shared">{{m.textures}}</span><span class="fee">{{m.fee}}</span></div>
        <span class="unote" data-if="matsOpen &amp;&amp; mats.size &gt; 0">{{wModelMatsNote}}</span>
        <span class="umsg bad" data-if="modelProblem != ''">{{modelProblem}}</span>
      </div>
      <!-- a sent row (board 30e): how it went, where it is, Show in Inventory, Copy its key; Retry when it failed -->
      <div id="up-sent" class="upn" data-if="pane == 'sent'">
        <span class="umsg" data-class-bad="sentState == 'bad'">{{sentHead}}</span>
        <div class="ufrow"><span class="ulab">{{wName}}</span><span class="uval">{{sentName}}</span></div>
        <div class="ufrow" data-if="sentIn != ''"><span class="ulab">{{wIn}}</span><span class="lnk" data-event-click="upev('show')">{{sentIn}}</span></div>
        <div class="ufrow" data-if="sentShow || sentKey || sentRetry || sentPutOn"><div class="nbtn" data-if="sentRetry" data-event-click="upev('retryOne')">{{wRetry}}</div><div class="nbtn" data-if="sentShow" data-event-click="upev('show')">{{wShowInInventory}}</div><div class="nbtn" data-if="sentKey" data-event-click="upev('copyKey')">{{wCopyKey}}</div><div class="nbtn" data-if="sentPutOn" data-event-click="upev('putOn')">{{wPutOnSelected}}</div></div>
      </div>
      <!-- a row added while the list uploads: set once it has ended -->
      <span class="unote" data-if="pane == 'wait'">{{wAfterUpload}}</span>
      <!-- several rows: what they can be set to together -->
      <div id="up-many" class="upn" data-if="pane == 'many'">
        <div class="uph">{{manyHead}}</div>
        <div class="ufrow" data-if="kinds.size &gt; 1"><span class="ulab">{{wUploadAs}}</span><div class="useg"><div class="sg" data-for="k : kinds" data-class-on="k.on" data-event-click="upev('asKind', it_index)">{{k.label}}</div></div></div>
        <div class="ufrow click" data-if="musicOn" data-event-click="upev('music')"><span class="ulab">{{wMusic}}</span><div class="toggle" data-class-on="music"><div class="knob"></div></div></div>
        <span class="ucap" data-if="musicOn">{{musicNote}}</span>
      </div>
    </div>
  </div>
</div>
<div id="ufoot" class="wfoot"><span class="cap">{{count}}</span><div class="spacer"></div><div id="ucancel" class="nbtn" data-if="!busy" data-event-click="upev('cancel')">{{wCancel}}</div><div class="nbtn accent" data-if="retryAll != ''" data-event-click="upev('retryAll')">{{retryAll}}</div><div id="ustop" class="nbtn" data-if="stopShown" data-class-off="!stopOn" data-event-click="upev('stop')">{{stop}}</div><div id="uupload" class="nbtn" data-class-accent="uploadOn &amp;&amp; retryAll == ''" data-class-off="!uploadOn" data-event-click="upev('upload')">{{upload}}</div></div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIUploadDocs
