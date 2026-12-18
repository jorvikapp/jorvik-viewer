// #703 The model window's document (decision 27, boards 31 to 31e): data model "model" (ssnewuimodelview.h), controller
// ssnewuimodel.cpp. Under the header (the file's name, "model, 2 links" or "model, rigged", the more button with Open
// classic model uploader last): at the left the view toggles over the preview (the engine's own texture, its aspect
// kept; a drag orbits, the wheel zooms) and under it a distance track per link; at the right the land impact and the fee,
// always shown, with Download, Physics and Server and the part that sets it marked, then the sections in the order they
// are usually done (Detail, Rigging for a rigged model, Physics, Size and textures), each folded to a one-line summary
// but the one being worked on, a problem on its section. The footer says why Upload cannot be pressed, Try again for a
// fee that could not be asked, and Upload with the fee on it. Sizes in dp, colours the kit's.
#pragma once

namespace SSNewUIModelDocs
{
inline constexpr const char* kModelRml = R"rml(<rml><head><title>model</title><style>
.wtic { display: block; decorator: llimage(Inv_Mesh solid); }
#mbody { display: flex; flex-direction: row; gap: 14dp; padding: 6dp 10dp 10dp 10dp; }
/* the preview and its tracks */
#mleft { display: flex; flex-direction: column; gap: 8dp; flex: 1 1 0; min-width: 0; }
#mtoggles { display: flex; flex-direction: row; gap: 2dp; flex: 0 0 auto; align-self: flex-start; padding: 2dp;
            border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.mtg { height: 20dp; line-height: 20dp; padding: 0 9dp; border-radius: 5dp; color: $muted; font-size: $fontCaption;
       white-space: nowrap; cursor: pointer; }
.mtg:hover { background-color: $hover; color: $text; }
.mtg.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
#mpreview { position: relative; display: flex; align-items: center; justify-content: center; flex: 1 1 0; min-height: 160dp;
            border-radius: 8dp; background-color: $field; color: $border; cursor: move; overflow: hidden; }
#mpic { position: absolute; left: 0; top: 0; right: 0; bottom: 0; }
.mpnote { display: block; padding: 0 24dp; text-align: center; font-size: $fontCaption; color: $muted; }
#mat { position: absolute; left: 8dp; bottom: 8dp; height: 20dp; line-height: 20dp; padding: 0 8dp; border-radius: 5dp;
       background-color: $chip; font-size: $fontCaption; color: $text; white-space: nowrap; pointer-events: none; }
/* the distance: a track per link, the handle over them, the ticks under them */
#mdist { position: relative; display: flex; flex-direction: column; gap: 3dp; flex: 0 0 auto; cursor: pointer; }
#mtracks { display: flex; flex-direction: column; gap: 3dp; flex: 0 0 auto; max-height: 96dp; overflow-y: auto; }
.mtrack { display: flex; flex-direction: row; align-items: center; flex: 0 0 18dp; height: 18dp; }
.mtn { flex: 0 0 64dp; width: 64dp; padding-right: 6dp; box-sizing: border-box; font-size: $fontCaption; color: $muted;
       white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mtrack.picked .mtn { color: $text; font-weight: $weightStrong; }
.mbar { display: flex; flex-direction: row; flex: 1 1 0; min-width: 0; height: 16dp; border-radius: 4dp; overflow: hidden;
        border: 1dp $field; }
.mtrack.picked .mbar { border-color: $accent; }
.mbar span { display: block; flex: 0 0 auto; height: 14dp; line-height: 14dp; padding-left: 4dp; box-sizing: border-box;
             font-size: 10dp; color: $muted; white-space: nowrap; overflow: hidden; }
.mbar .b3 { background-color: $selected; }
.mbar .b2 { background-color: $hover; }
.mbar .b1 { background-color: $chip; }
.mbar .b0 { flex: 1 1 0; background-color: $field; }
.mbar .cur { color: $text; font-weight: $weightStrong; }
#mhwrap { position: absolute; left: 64dp; right: 0; top: 0; bottom: 14dp; pointer-events: none; }
#mhandle { position: absolute; top: -2dp; bottom: -2dp; width: 3dp; margin-left: -1dp; border-radius: 1dp;
           background-color: $accent; }
#mticks { position: relative; flex: 0 0 12dp; height: 12dp; margin-left: 64dp; font-size: 10dp; color: $muted; }
.mtick { position: absolute; top: 0; white-space: nowrap; }
.mtick.end { right: 0; }
/* the land impact, the fee and the sections */
#mside { display: flex; flex-direction: column; gap: 6dp; flex: 0 0 380dp; width: 380dp; min-height: 0; overflow-y: auto;
         padding-right: 4dp; }
#mli { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; padding: 8dp 10dp; border-radius: 8dp;
       background-color: $chip; }
.mlih { display: flex; flex-direction: row; align-items: baseline; gap: 8dp; flex: 0 0 auto; }
.mlih .big { font-size: 22dp; font-weight: $weightStrong; color: $text; }
.mlih .lab, .mpart .lab { color: $muted; white-space: nowrap; }
.mlih .note { flex: 1 1 0; min-width: 0; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden;
              text-overflow: ellipsis; }
.mlih .fee { font-weight: $weightStrong; color: $text; white-space: nowrap; }
.mpart { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 20dp; height: 20dp; font-size: $fontCaption; }
.mpart .lab { flex: 0 0 80dp; width: 80dp; }
.mpart .val { flex: 0 0 40dp; width: 40dp; text-align: right; color: $text; }
.mpart .sets { color: $accent; font-weight: $weightStrong; }
#msecs { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; }
.msec { display: flex; flex-direction: column; gap: 4dp; flex: 0 0 auto; padding: 0 2dp 6dp 2dp; border-bottom: 1dp $border; }
.mshead { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; cursor: pointer; }
.mshead .t { flex: 0 0 auto; font-weight: $weightStrong; color: $text; white-space: nowrap; }
.mshead .sum { flex: 1 1 0; min-width: 0; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden;
               text-overflow: ellipsis; }
.mshead .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.msbody { display: flex; flex-direction: column; gap: 4dp; flex: 0 0 auto; }
/* Detail: a row per level */
.mlv { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; }
.mlrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 26dp; height: 26dp; }
.mlrow .n { flex: 0 0 56dp; width: 56dp; font-weight: $weightStrong; color: $text; white-space: nowrap; }
.mdd { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 150dp; width: 150dp; height: 22dp;
       box-sizing: border-box; padding: 0 6dp 0 8dp; border: 1dp $border; border-radius: 6dp; background-color: $field;
       font-size: $fontCaption; color: $text; cursor: pointer; }
.mdd:hover { border-color: $borderStrong; }
.mlrow .mdd { flex: 0 0 120dp; width: 120dp; } /* (with its file button: the 150 dp of High's source) */
.mpick { flex: 0 0 22dp; width: 22dp; height: 22dp; line-height: 20dp; box-sizing: border-box; text-align: center;
         border: 1dp $border; border-radius: 6dp; background-color: $field; color: $muted; cursor: pointer; }
.mpick:hover { border-color: $borderStrong; color: $text; }
.mdd .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mlrow .src { flex: 0 0 150dp; width: 150dp; padding-left: 9dp; box-sizing: border-box; font-size: $fontCaption; color: $muted;
              white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mdd .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.mlrow .field { flex: 0 0 68dp; width: 68dp; height: 22dp; }
.mlrow .field input { text-align: right; }
.mlrow .tv { flex: 0 0 68dp; width: 68dp; padding-right: 8dp; box-sizing: border-box; text-align: right; color: $text; }
.mlrow .sh { flex: 0 0 40dp; width: 40dp; text-align: right; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.mnote { display: block; margin: 0 0 2dp 64dp; font-size: $fontCaption; color: $muted; word-break: break-word; }
.mnote { margin-left: 0; margin-top: 4dp; }
/* Physics: a row per control, Advanced folded under it */
.mfrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; }
.mfrow.click { cursor: pointer; }
.mfrow .lab { flex: 0 0 96dp; width: 96dp; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mfrow .cap { flex: 0 0 auto; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.mfrow .field { flex: 0 0 56dp; width: 56dp; height: 22dp; }
.mfrow .field.wide { flex: 0 0 180dp; width: 180dp; }
.mfrow .val { flex: 0 0 auto; color: $text; white-space: nowrap; }
.mfrow .cap.fill { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
#mname { display: flex; flex-direction: column; flex: 0 0 auto; }
.mfrow .toggle { margin-left: 0; }
.mfold { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 24dp; height: 24dp; cursor: pointer;
         color: $text; }
.mfold .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted;
             transform: rotate(-90deg); }
.mfold .cv.open { transform: none; }
#madv { display: flex; flex-direction: column; gap: 0; flex: 0 0 auto; padding-left: 16dp; }
.msl { position: relative; flex: 1 1 0; min-width: 60dp; height: 16dp; cursor: pointer; }
.msl .rail, .msl .fill { position: absolute; left: 0; top: 7dp; height: 2dp; border-radius: 1dp; }
.msl .rail { right: 0; background-color: $border; }
.msl .fill { background-color: $accent; }
.msl .kb { position: absolute; top: 2dp; width: 12dp; height: 12dp; margin-left: -6dp; border-radius: 6dp; background-color: $text; }
.mpw { display: block; }
.mprob { display: flex; flex-direction: column; align-items: flex-start; gap: 4dp; margin: 2dp 0 4dp 0; padding: 6dp 8dp;
         border-radius: 6dp; background-color: $chip; line-height: 18dp; color: $text; }
.mprob.bad { background-color: #ff8a801a; color: $bad; }
.mprob .t, .mprob .fx { display: block; word-break: break-word; }
.mprob .fx { color: $text; }
.mprob .nbtn { height: 22dp; line-height: 20dp; padding: 0 9dp; }
/* Materials: a row each, the face, its textures and its fee */
.mmats { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; }
.mmrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 22dp; height: 22dp; font-size: $fontCaption; color: $text; }
.mmrow.head { color: $muted; }
.mmrow .mn { flex: 0 0 84dp; width: 84dp; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mmrow .mf { flex: 0 0 72dp; width: 72dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mmrow .mt { flex: 1 1 0; min-width: 0; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mmrow .mp { flex: 0 0 44dp; width: 44dp; text-align: right; white-space: nowrap; }
#mfoot .cap { flex: 1 1 0; min-width: 0; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden;
              text-overflow: ellipsis; }
#mfoot .cap.bad { color: $bad; }
#mfoot .nbtn.off { opacity: 0.45; cursor: default; }
#mfoot .msame { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; cursor: pointer;
                white-space: nowrap; color: $text; }
#mfoot .msame .toggle { margin-left: 0; }
</style></head><body><div data-model="model" class="wframe">
<whead/>
<div id="mbody" class="wbody">
  <div id="mleft">
    <div id="mtoggles"><div class="mtg" data-for="t : toggles" data-class-on="t.on" data-event-click="mev('toggle', it_index)">{{t.label}}</div></div>
    <div id="mpreview" data-event-mousescroll="mev('wheel', ev.wheel_delta_y)" data-event-click="mev('pickAt')"><div id="mpic" data-if="picOn" data-style-decorator="pic"></div><span class="mpnote" data-if="!picOn">{{picNote}}</span><span id="mat" data-if="atLine != ''">{{atLine}}</span></div>
    <div id="mdist" data-if="tracks.size &gt; 0" data-event-mousedown="mev('dist')">
      <div id="mtracks"><div class="mtrack" data-for="t : tracks" data-class-picked="t.picked" data-event-mousedown="mev('track', it_index)"><span class="mtn" data-event-mousedown="mev('pick', it_index)">{{t.name}}</span><div class="mbar"><span class="b3" data-class-cur="t.cur == 3" data-style-width="t.w3">{{wHigh}}</span><span class="b2" data-class-cur="t.cur == 2" data-style-width="t.w2">{{wMedium}}</span><span class="b1" data-class-cur="t.cur == 1" data-style-width="t.w1">{{wLow}}</span><span class="b0" data-class-cur="t.cur == 0">{{wLowest}}</span></div></div></div>
      <div id="mhwrap"><div id="mhandle" data-style-left="handle"></div></div>
      <div id="mticks"><span class="mtick" data-for="t : ticks" data-class-end="t.end" data-style-left="t.left">{{t.label}}</span></div>
    </div>
  </div>
  <div id="mside">
    <div id="mli">
      <div class="mlih"><span class="big">{{li}}</span><span class="lab">{{wLandImpact}}</span><span class="note">{{liNote}}</span><span class="lab">{{wUploadFee}}</span><span class="fee">{{fee}}</span></div>
      <div class="mpart" data-for="p : parts"><span class="lab">{{p.label}}</span><span class="val">{{p.value}}</span><span class="sets" data-if="p.sets">{{wSetsIt}}</span></div>
      <div class="mpart" data-for="p : feeParts"><span class="lab">{{p.label}}</span><span class="val">{{p.value}}</span></div>
    </div>
    <div id="mname" data-if="nameOn">
      <div class="mfrow"><span class="lab">{{wName}}</span><div class="field wide"><input class="bare" type="text" maxlength="63" data-attr-value="name" data-event-blur="mev('name')" data-event-change="mev('name')"/></div><span class="cap fill">{{nameNote}}</span></div>
      <div class="mfrow" data-if="rootOn"><span class="lab">{{wRootLink}}</span><div class="mdd wmenukeep" data-event-mousedown="mev('root')"><span class="t">{{root}}</span><div class="cv"></div></div><span class="cap fill">{{rootNote}}</span></div>
      <div class="mfrow" data-if="intoOn"><span class="lab">{{wInto}}</span><span class="cap fill">{{intoV}}</span></div>
    </div>
    <div class="mpw" data-for="p : probs"><div class="mprob" data-if="p.sec == 'file'" data-class-bad="p.bad"><span class="t">{{p.text}}</span><span class="fx" data-if="p.fix != ''">{{p.fix}}</span><div class="nbtn" data-if="p.bad" data-event-click="mev('reload')">{{wLoadAgain}}</div></div></div>
    <div class="mpw" data-for="p : probs"><div class="mprob" data-if="p.sec == 'upload'" data-class-bad="p.bad"><span class="t">{{p.text}}</span><span class="fx" data-if="p.fix != ''">{{p.fix}}</span><div class="nbtn" data-if="p.bad" data-event-click="mev('reload')">{{wLoadAgain}}</div></div></div>
    <div class="mprob bad" data-if="matFail != ''"><span class="t">{{matFail}}</span><div class="nbtn" data-if="matRetryOn" data-event-click="mev('matRetry')">{{matRetry}}</div></div>
    <div id="msecs">
      <div id="ms-detail" class="msec">
        <div class="mshead" data-event-click="mev('sec', 'detail')"><span class="t">{{wDetail}}</span><span class="sum" data-if="!openDetail">{{detailSum}}</span><div class="spacer"></div><div class="cv"></div></div>
        <div class="msbody" data-if="openDetail">
          <div class="mlv" data-for="l : levels"><div class="mlrow"><span class="n">{{l.name}}</span><div class="mdd wmenukeep" data-if="l.menu" data-attr-title="l.found" data-event-mousedown="mev('source', it_index)"><span class="t">{{l.src}}</span><div class="cv"></div></div><div class="mpick" data-if="l.menu" data-attr-title="wChooseFile" data-event-click="mev('pickLevel', it_index)">…</div><span class="src" data-if="!l.menu">{{l.src}}</span><div class="field" data-if="l.gen"><input class="bare" type="text" maxlength="7" data-attr-value="l.tris" data-event-blur="mev('tris', it_index)" data-event-change="mev('tris', it_index)"/></div><span class="tv" data-if="!l.gen">{{l.tris}}</span><span class="sh">{{l.share}}</span></div></div>
          <span class="mnote" data-if="lowestNote != ''">{{lowestNote}}</span>
          <div class="mpw" data-for="p : probs"><div class="mprob" data-if="p.sec == 'detail'" data-class-bad="p.bad"><span class="t">{{p.text}}</span><span class="fx" data-if="p.fix != ''">{{p.fix}}</span><div class="nbtn" data-if="p.bad" data-event-click="mev('reload')">{{wLoadAgain}}</div></div></div>
        </div>
      </div>
      <div id="ms-rigging" class="msec" data-if="rigged">
        <div class="mshead" data-event-click="mev('sec', 'rigging')"><span class="t">{{wRigging}}</span><span class="sum" data-if="!openRigging">{{riggingSum}}</span><div class="spacer"></div><div class="cv"></div></div>
        <div class="msbody" data-if="openRigging">
          <div class="mfrow click" data-attr-tip="wSkinWeights" tipw="Uploads the mesh rigged to the avatar's bones, so it bends with the body when worn. Off, it uploads as a still object." data-event-click="mev('skin')"><span class="lab">{{wSkinWeights}}</span><div class="toggle" data-class-on="skin"><div class="knob"></div></div><span class="cap fill">{{skinNote}}</span></div>
          <div class="mfrow click" data-attr-tip="wJointPositions" tipw="Uploads the file's bone positions too, so wearing it reshapes the skeleton (for avatars that are not human-shaped). Off, the wearer's own skeleton is kept." data-event-click="mev('joints')"><span class="lab">{{wJointPositions}}</span><div class="toggle" data-class-on="joints"><div class="knob"></div></div><span class="cap fill">{{jointsNote}}</span></div>
          <div class="mfrow click" data-if="joints" data-attr-tip="wLockScale" tipw="With joint positions: the bones keep their size, only their positions change." data-event-click="mev('lock')"><span class="lab">{{wLockScale}}</span><div class="toggle" data-class-on="lockScale"><div class="knob"></div></div></div>
          <div class="mpw" data-for="p : probs"><div class="mprob" data-if="p.sec == 'rigging'" data-class-bad="p.bad"><span class="t">{{p.text}}</span><span class="fx" data-if="p.fix != ''">{{p.fix}}</span><div class="nbtn" data-if="p.bad" data-event-click="mev('reload')">{{wLoadAgain}}</div></div></div>
        </div>
      </div>
      <div id="ms-physics" class="msec">
        <div class="mshead" data-event-click="mev('sec', 'physics')"><span class="t">{{wPhysics}}</span><span class="sum" data-if="!openPhysics">{{physicsSum}}</span><div class="spacer"></div><div class="cv"></div></div>
        <div class="msbody" data-if="openPhysics">
          <div class="mfrow"><span class="lab">{{wCollidesAs}}</span><div class="mdd wmenukeep" data-event-mousedown="mev('collides')"><span class="t">{{collides}}</span><div class="cv"></div></div><div class="mpick" data-attr-title="wChooseFile" data-event-click="mev('pickPhysics')">…</div><div class="nbtn" data-if="analyseOn" data-event-click="mev('analyse')">{{analyse}}</div><span class="cap">{{hullsNote}}</span></div>
          <span class="mnote" data-if="physicsNote != ''">{{physicsNote}}</span>
          <div class="mfold" data-if="analyseOn" data-event-click="mev('adv')"><div class="cv" data-class-open="advOpen"></div><span>{{wAdvanced}}</span></div>
          <div id="madv" data-if="analyseOn &amp;&amp; advOpen">
            <div class="mfrow" data-attr-title="tShape"><span class="lab">{{wShapeFrom}}</span><div class="mdd wmenukeep" data-event-mousedown="mev('shape')"><span class="t">{{shapeFrom}}</span><div class="cv"></div></div></div>
            <div class="mfrow" data-attr-title="tFit"><span class="lab">{{wFit}}</span><span class="cap">{{wLooser}}</span><div id="msl-fit" class="msl" data-event-mousedown="mev('step', 'fit')"><div class="rail"></div><div class="fill" data-style-width="fitAt"></div><div class="kb" data-style-left="fitAt"></div></div><span class="cap">{{wCloser}}</span></div>
            <div class="mfrow" data-attr-title="tHulls"><span class="lab">{{wHullsAtMost}}</span><div class="field"><input class="bare" type="text" maxlength="3" data-attr-value="hullsMax" data-event-blur="mev('hulls')" data-event-change="mev('hulls')"/></div></div>
            <div class="mfrow click" data-attr-title="tHoles" data-event-click="mev('holes')"><span class="lab">{{wCloseHoles}}</span><div class="toggle" data-class-on="closeHoles"><div class="knob"></div></div></div>
            <div class="mfrow" data-attr-title="tSimplify"><span class="lab">{{wSimplify}}</span><span class="cap">{{wLess}}</span><div id="msl-simplify" class="msl" data-event-mousedown="mev('step', 'simplify')"><div class="rail"></div><div class="fill" data-style-width="simplifyAt"></div><div class="kb" data-style-left="simplifyAt"></div></div><span class="cap">{{wMore}}</span></div>
            <span class="mnote">{{wAnalyseAgain}}</span>
          </div>
          <div class="mpw" data-for="p : probs"><div class="mprob" data-if="p.sec == 'physics'" data-class-bad="p.bad"><span class="t">{{p.text}}</span><span class="fx" data-if="p.fix != ''">{{p.fix}}</span><div class="nbtn" data-if="p.bad" data-event-click="mev('reload')">{{wLoadAgain}}</div></div></div>
        </div>
      </div>
      <div id="ms-mats" class="msec" data-if="matsOn">
        <div class="mshead" data-event-click="mev('sec', 'mats')"><span class="t">{{wMaterials}}</span><span class="sum" data-if="!openMats">{{matsSum}}</span><div class="spacer"></div><div class="cv"></div></div>
        <div class="msbody" data-if="openMats">
          <div class="mfrow click" data-event-click="mev('mats')"><span class="lab">{{wMaterials}}</span><div class="toggle" data-class-on="matsSwitch"><div class="knob"></div></div><span class="cap fill">{{matsNote}}</span></div>
          <div class="mmats" data-if="matsSwitch">
            <div class="mmrow head"><span class="mn">{{wName}}</span><span class="mf">{{wMatFace}}</span><span class="mt">{{wMatTextures}}</span><span class="mp">{{wMatFee}}</span></div>
            <div class="mmrow" data-for="r : matRows"><span class="mn">{{r.name}}</span><span class="mf">{{r.face}}</span><span class="mt">{{r.tex}}</span><span class="mp">{{r.fee}}</span></div>
            <span class="mnote">{{matCaption}}</span>
            <div class="mfrow"><span class="lab">{{wPutThemOn}}</span><div class="mdd wmenukeep" data-event-mousedown="mev('putOn')"><span class="t">{{putOn}}</span><div class="cv"></div></div></div>
          </div>
        </div>
      </div>
      <div id="ms-size" class="msec">
        <div class="mshead" data-event-click="mev('sec', 'size')"><span class="t">{{wSize}}</span><span class="sum" data-if="!openSize">{{sizeSum}}</span><div class="spacer"></div><div class="cv"></div></div>
        <div class="msbody" data-if="openSize">
          <div class="mfrow"><span class="lab">{{wScale}}</span><div class="field"><input class="bare" type="text" maxlength="8" data-attr-value="scaleV" data-event-blur="mev('scale')" data-event-change="mev('scale')"/></div><span class="cap fill">{{sizeNote}}</span></div>
          <div class="mfrow click" data-if="texturesRow" data-attr-tip="wIncludeTextures" tipw="Uploads the pictures the file uses along with the model, each for its own upload fee." data-event-click="mev('textures')"><span class="lab">{{wIncludeTextures}}</span><div class="toggle" data-class-on="textures"><div class="knob"></div></div><span class="cap fill">{{texturesNote}}</span></div>
        </div>
      </div>
    </div>
  </div>
</div>
<div id="mfoot" class="wfoot"><div class="msame" data-if="othersOn" data-event-click="mev('others')"><div class="toggle" data-class-on="sameOn"><div class="knob"></div></div><span>{{others}}</span></div><div class="nbtn" data-if="reloadOn" data-attr-title="wReloadTip" data-event-click="mev('reload')">{{wReloadFiles}}</div><span class="cap" data-class-bad="footBad">{{footNote}}</span><div class="nbtn" data-if="retryOn" data-event-click="mev('retry')">{{wTryAgain}}</div><div class="nbtn" data-if="againOn" data-event-click="mev('again')">{{wUploadAgain}}</div><div class="nbtn" data-event-click="mev('cancel')">{{wCancel}}</div><div id="mupload" class="nbtn" data-class-accent="uploadOn" data-class-off="!uploadOn" data-event-click="mev('upload')">{{upload}}</div></div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIModelDocs
