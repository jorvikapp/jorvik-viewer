// #703 The Land window's document (decision 30, boards 34 and 34b): data model "landtools" (ssnewuilandtoolsview.h),
// controller ssnewuilandtools.cpp. One docked column as Edit's (rule 12.3): the header (<whead/>, the parcel under you
// beside the title), the two tools as one segmented control, the line of what the pointer does, then the tool's page:
// Terraform (whether the parcel lets you change its terrain, the brushes as one grid as Create's shapes are, size and
// strength as sliders with their value fields and named ends, the Set height field only for Set height) or Select land
// (the selection's area, parcel and owner, the actions that apply, Show owners with its legend), the footer, and over
// the world the label of the brush or of the area being dragged. Sizes in dp, colors the kit's.
#pragma once

namespace SSNewUILandToolsDocs
{
inline constexpr const char* kLandToolsRml = R"rml(<rml><head><title>landtools</title><style>
#lbody { padding: 8dp 10dp 0 10dp; gap: 6dp; }
.trow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; cursor: default; }
.tseg { display: flex; flex-direction: row; gap: 2dp; flex: 1 1 0; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.tsg { flex: 1 1 0; height: 22dp; line-height: 22dp; text-align: center; border-radius: 5dp; color: $muted; white-space: nowrap; cursor: pointer; }
.tsg:hover { background-color: $hover; color: $text; }
.tsg.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
.orow { display: flex; flex-direction: row; align-items: center; justify-content: flex-end; flex: 0 0 24dp; height: 24dp; margin-top: 4dp; font-size: $fontCaption; }
.orow .hint { color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#lpage { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-height: 0; padding: 2dp 2dp 8dp 2dp; overflow-y: auto; }
#lpage scrollbarvertical { width: 4dp; background-color: transparent; }
#lpage scrollbarvertical slidertrack { width: 4dp; }
#lpage scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.okrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 26dp; height: 26dp; color: $ok; }
.okrow .ic { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $ok; }
.refuse { display: block; flex: 0 0 auto; padding: 6dp 0; color: $warn; line-height: 18dp; }
.empty { display: block; flex: 0 0 auto; padding: 10dp 2dp; color: $muted; line-height: 18dp; }
/* a group: its head folds it */
.gh { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 30dp; height: 30dp; margin-top: 4dp; border-bottom: 1dp $border; cursor: pointer; }
.gh .chev { flex: 0 0 auto; margin: 0 4dp 0 4dp; transform: rotate(135deg); }
.gh .chev.down { transform: rotate(225deg); margin-top: -4dp; }
.gh .t { font-weight: $weightStrong; color: $text; }
.gh .spacer { flex: 1 1 0; }
.gh .toggle { flex: 0 0 30dp; }
/* the brushes: four to a row, as Create's shapes */
.shg { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; margin: 4dp 0 10dp; }
.shp { display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4dp; width: 23.5%; height: 52dp; box-sizing: border-box;
       border: 1dp $border; border-radius: $radiusControl; color: $text; cursor: pointer; }
.shp .pic { width: 20dp; height: 20dp; image-color: $text; }
.shp:hover { background-color: $hover; }
.shp.on { border-color: $accent; background-color: $selected; font-weight: $weightStrong; }
/* size and strength: a label, the slider, its value; the ends named under the slider */
.srl { display: flex; flex-direction: row; align-items: center; gap: 12dp; flex: 0 0 32dp; height: 32dp; margin-top: 4dp; }
.srl .lab { flex: 0 0 64dp; width: 64dp; white-space: nowrap; }
.srl input.range { flex: 1 1 0; width: auto; }
.srl .field { flex: 0 0 76dp; width: 76dp; height: 26dp; padding: 0 8dp; line-height: 24dp; }
.srl .field input { text-align: right; }
.sre { display: flex; flex-direction: row; justify-content: space-between; flex: 0 0 18dp; height: 18dp; margin: 0 88dp 0 76dp; color: $muted; font-size: $fontCaption; }
.note { display: block; flex: 0 0 auto; color: $muted; font-size: $fontCaption; line-height: 16dp; padding: 8dp 0 4dp 0; }
/* Select land: a label column, the value beside it */
.grw { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 32dp; height: 32dp; }
.grw .lab { flex: 0 0 104dp; width: 104dp; color: $muted; white-space: nowrap; }
.who { color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; min-width: 0; }
.who.link { color: $accent; font-weight: $weightStrong; cursor: pointer; }
.who.link:hover { text-decoration: underline; }
.crow { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 30dp; height: 30dp; margin-top: 6dp; }
.crow .spacer { flex: 1 1 0; }
.crow .nbtn { min-width: 0; padding: 0 10dp; }
.legend { display: flex; flex-direction: row; flex-wrap: wrap; flex: 0 0 auto; padding: 6dp 0; }
.lg { display: flex; flex-direction: row; align-items: center; gap: 8dp; width: 50%; height: 24dp; box-sizing: border-box; }
.lg .sq { width: 14dp; height: 14dp; flex: 0 0 14dp; box-sizing: border-box; border-radius: 4dp; }
/* over the world: the brush's or the area's label */
#lworld { position: absolute; display: flex; flex-direction: row; align-items: center; gap: 10dp; height: 28dp; box-sizing: border-box; padding: 0 12dp;
          border: 1dp $borderStrong; border-radius: 14dp; background-color: $solidRaised; white-space: nowrap; pointer-events: none; z-index: 10; }
#lworld .lm { font-weight: $weightStrong; color: $text; }
#lworld .ls { color: $muted; }
body.window.popped #lworld { display: none; }
</style></head><body><div data-model="landtools" class="wframe">
<whead/>
<div id="lbody" class="wbody" data-event-mousedown="ltev('body')">
  <div class="trow"><div class="tseg"><div class="tsg" data-for="m : modes" data-class-on="m.on" data-event-click="ltev('mode', it_index)">{{m.label}}</div></div></div>
  <div class="orow"><span class="hint">{{hint}}</span></div>
  <div id="lpage">
    <!-- Terraform (board 34): whether the parcel lets you; the brushes; size and strength -->
    <div class="okrow" data-if="terraform &amp;&amp; allowed"><div class="ic"></div><span>{{allowLine}}</span></div>
    <div class="refuse" data-if="terraform &amp;&amp; !allowed">{{allowLine}}</div>
    <span class="note" data-if="terraform &amp;&amp; !allowed">{{reasonLine}}</span>
    <div class="gh" data-if="terraform &amp;&amp; allowed" data-event-click="ltev('fold', 0)"><div class="chev" data-class-down="brushOpen"></div><span class="t">Brush</span></div>
    <div class="shg" data-if="terraform &amp;&amp; allowed &amp;&amp; brushOpen"><div class="shp" data-for="b : brushes" data-class-on="b.on" data-event-click="ltev('brush', it_index)"><div class="pic" data-style-decorator="b.icon"></div><span>{{b.label}}</span></div></div>
    <div class="gh" data-if="terraform &amp;&amp; allowed" data-event-click="ltev('fold', 1)"><div class="chev" data-class-down="sizeOpen"></div><span class="t">Size and strength</span></div>
    <div data-if="terraform &amp;&amp; allowed &amp;&amp; sizeOpen">
      <div class="srl"><span class="lab">Size</span><input type="range" class="range" min="1" max="11" step="1" data-attr-value="brushSize" data-event-change="ltev('size', ev.value)"/>
        <div class="field"><input id="lt-size" class="bare" type="text" maxlength="8" data-event-focus="ltev('focus')" data-event-blur="ltev('field')" data-value="sizeText"/></div></div>
      <div class="sre"><span>1 m</span><span>11 m</span></div>
      <div class="srl"><span class="lab">Strength</span><input type="range" class="range" min="0" max="1" step="0.005" data-attr-value="strengthPos" data-event-change="ltev('strength', ev.value)"/>
        <div class="field"><input id="lt-strength" class="bare" type="text" maxlength="8" data-event-focus="ltev('focus')" data-event-blur="ltev('field')" data-value="strengthText"/></div></div>
      <div class="sre"><span>Gentle</span><span>Strong</span></div>
      <div class="srl" data-if="heightOn"><span class="lab">Height</span><div class="field"><input id="lt-height" class="bare" type="text" maxlength="10" data-event-focus="ltev('focus')" data-event-blur="ltev('field')" data-value="heightText"/></div><span class="lab">m</span></div>
      <span class="note">{{brushNote}}</span>
    </div>
    <!-- Select land (board 34b): the selection, what applies to it, Show owners -->
    <div class="gh" data-if="!terraform &amp;&amp; selected" data-event-click="ltev('fold', 2)"><div class="chev" data-class-down="selOpen"></div><span class="t">Selection</span></div>
    <div data-if="!terraform &amp;&amp; selected &amp;&amp; selOpen">
      <div class="grw"><span class="lab">Area</span><span class="who">{{areaLine}}</span></div>
      <div class="grw"><span class="lab">Parcel</span><span class="who link" title="About this parcel" data-event-click="ltev('parcel')">{{parcel}}</span></div>
      <div class="grw"><span class="lab">Owner</span><span class="who" data-class-link="ownerLink" data-event-click="ltev('owner')">{{owner}}</span></div>
      <div class="crow">
        <div class="nbtn" data-event-click="ltev('about')">About land&#8230;</div>
        <div class="nbtn" data-if="canSubdivide" title="Make the selected area a parcel of its own" data-event-click="ltev('subdivide')">Subdivide</div>
        <div class="nbtn" data-if="canJoin" title="Join the selected parcels into one" data-event-click="ltev('join')">Join</div>
        <div class="nbtn" data-if="canBuy" data-event-click="ltev('buy')">Buy land</div>
        <div class="spacer"></div>
        <div class="nbtn" data-if="canAbandon" data-event-click="ltev('abandon')">Abandon land&#8230;</div>
      </div>
      <span class="note">{{selNote}}</span>
    </div>
    <div class="gh" data-if="!terraform" data-event-click="ltev('fold', 3)"><div class="chev" data-class-down="ownersOpen"></div><span class="t">Show owners</span><div class="spacer"></div>
      <div class="toggle" data-class-on="showOwners" data-event-click="ltev('owners')"><div class="knob"></div></div></div>
    <div class="legend" data-if="!terraform &amp;&amp; ownersOpen">
      <span class="lg"><span class="sq" style="background-color: #5bd17a;"></span>Yours</span>
      <span class="lg"><span class="sq" style="background-color: #5bc7ef;"></span>Your group</span>
      <span class="lg"><span class="sq" style="background-color: #ef5b5b;"></span>Others</span>
      <span class="lg"><span class="sq" style="background-color: #ffd166;"></span>For sale</span>
    </div>
  </div>
</div>
<div id="lworld" data-if="labelOn" data-style-left="labelX" data-style-top="labelY"><span class="lm">{{labelMain}}</span><span class="ls">{{labelSub}}</span></div>
<div class="wfoot"><span class="info">{{footer}}</span><div class="spacer"></div></div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUILandToolsDocs
