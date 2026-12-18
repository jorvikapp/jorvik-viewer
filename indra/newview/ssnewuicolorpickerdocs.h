// #703 The color picker's document (proposal 35, boards 42 and 42b): data model "colorpick" (ssnewuicolorpickerview.h),
// controller ssnewuicolorpicker.cpp. A sub-window of its opener: the header names what is colored and where (<whead/>,
// the subject as its muted status); the hue and saturation square with the lightness bar beside it; Was and Now level with
// Pick from world and Copy at the row's end; the number tabs (board 42e: Hex first, RGB with 0-255 or 0-1 at the
// row's end, HSL) over one row of fields; Opacity where the opener's color has one; the saved colors (classic's palette)
// in the rows in use, + Save at the heading's right; the footer with Preview, Cancel and Choose (the accent, last). Every
// control's tip card is camera mode's (tt / tw / tlo / thi / tk / tl attributes, placed by the controller).
// Layout only: colors and type are the kit's.
#pragma once

namespace SSNewUIColorPickerDocs
{
inline constexpr const char* kColorPickerRml = R"rml(<rml><head><title>colorpick</title><style>
.wtic { display: block; decorator: llimage(Icon_Color_Palette solid); }
#cpbody { padding: 10dp 12dp 0 12dp; gap: 8dp; }
/* the square and the bar: the square takes what height is left (the window's height follows the saved rows) */
.cptop { display: flex; flex-direction: row; gap: 12dp; flex: 1 1 auto; min-height: 120dp; }
.cpsq { position: relative; flex: 1 1 0; min-width: 0; border-radius: 8dp; border: 1dp $border; cursor: crosshair; drag: drag; tab-index: auto;
        decorator: linear-gradient(90deg, #ff0000, #ffff00 16.67%, #00ff00 33.33%, #00ffff 50%, #0000ff 66.67%, #ff00ff 83.33%, #ff0000); }
.cpsq .fade { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 7dp; pointer-events: none;
              decorator: linear-gradient(180deg, #80808000, #808080ff); }
.cpsq:focus-visible { border-color: $accent; }
.cpsq .mk { position: absolute; width: 16dp; height: 16dp; margin: -8dp 0 0 -8dp; border-radius: 8dp; border: 2dp #ffffff; pointer-events: none; }
.cpbar { position: relative; flex: 0 0 18dp; width: 18dp; border-radius: 9dp; border: 1dp $border; cursor: pointer; drag: drag; tab-index: auto; }
.cpbar .mk { position: absolute; left: -4dp; right: -4dp; height: 6dp; margin-top: -3dp; border-radius: 3dp; border: 2dp #ffffff; pointer-events: none;
             background-color: #00000040; }
/* Was and Now, Pick from world and Copy */
.cpnow { display: flex; flex-direction: row; align-items: flex-end; gap: 10dp; flex: 0 0 auto; margin-top: 14dp; }
.cpwn { display: flex; flex-direction: column; gap: 3dp; flex: 0 0 auto; }
.cpwn .lbs { display: flex; flex-direction: row; font-size: $fontCaption; color: $muted; }
.cpwn .lbs span { flex: 0 0 31dp; width: 31dp; text-align: center; }
.cpwn .sws { display: flex; flex-direction: row; height: 28dp; border-radius: 6dp; border: 1dp $borderStrong; overflow: hidden; }
.cpwn .sw { flex: 0 0 30dp; width: 30dp; height: 100%; }
.cpwn .sw.wasb { cursor: pointer; }
.cpwn .sw.nowb { drag: clone; }
.ib { width: 28dp; height: 28dp; flex: 0 0 28dp; box-sizing: border-box; border-radius: $radiusControl; cursor: pointer; display: flex; align-items: center;
      justify-content: center; }
.ib:hover { background-color: $hover; }
.ib.on { background-color: $selected; }
.ib .ic { width: 16dp; height: 16dp; image-color: $muted; }
.ib:hover .ic, .ib.on .ic { image-color: $text; }
.ib .ic.copy { decorator: llimage(NewUI_Copy_Icon solid); }
.ib .ic.pfw { decorator: llimage(NewUI_PickFromWorld_Icon solid); }
.cpnow .spacer { flex: 1 1 0; }
/* the number tabs: Hex, RGB, HSL; 0-255 and 0-1 at the row's end on RGB */
.cptabs { display: flex; flex-direction: row; align-items: center; gap: 2dp; flex: 0 0 22dp; height: 22dp; margin-bottom: -4dp; }
.cptabs .tab { height: 22dp; line-height: 22dp; padding: 0 8dp; border-radius: 6dp; font-size: 12dp; color: $muted; cursor: pointer; }
.cptabs .tab:hover { color: $text; background-color: $hover; }
.cptabs .tab.on { color: $text; background-color: $selected; font-weight: $weightStrong; }
.cptabs .tab.sm { padding: 0 6dp; font-size: $fontCaption; background-color: transparent; }
.cptabs .tab.sm:hover { background-color: transparent; }
.cptabs .spacer { flex: 1 1 0; }
.cptabs .units { display: flex; flex-direction: row; align-items: center; gap: 2dp; }
/* the tab's fields: the hex across the row; R, G, B or H, S, L each a third, its letter inside before the number */
.cpval { display: flex; flex-direction: row; flex: 0 0 28dp; height: 28dp; }
.cpval .cphex { flex: 1 1 0; width: auto; height: 28dp; line-height: 24dp; padding: 0 10dp; }
.cpval .cphex input { font-size: 14dp; }
.cpval .cphex:focus { border-width: 2dp; }
.cpnums { display: flex; flex-direction: row; gap: 6dp; flex: 1 1 0; height: 28dp; }
/* a number field: its letter before and its unit (° or %) after the number, inside, as Edit's Transparency */
.cpnums .field, .cpop .field { display: flex; flex-direction: row; align-items: center; height: 28dp; line-height: 26dp; padding: 0 6dp 0 8dp; }
.cpnums .field { flex: 1 1 0; width: auto; }
.cpop .field { flex: 0 0 62dp; width: 62dp; }
.cpnums .field .lb { flex: 0 0 auto; color: $muted; }
.cpnums .field input, .cpop .field input { flex: 1 1 0; min-width: 0; text-align: right; }
.cpnums .field .u, .cpop .field .u { flex: 0 0 auto; margin-left: 3dp; color: $muted; }
.field.bad, .field.bad:hover { border-color: $bad; }
/* Opacity */
.cpop { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 28dp; height: 28dp; }
.cpop .lb { flex: 0 0 auto; color: $muted; }
.cpop .range { flex: 1 1 0; }

/* the saved colors */
.cpsavedh { display: flex; flex-direction: row; align-items: center; flex: 0 0 26dp; height: 26dp; }
.cpsavedh .t { flex: 1 1 0; font-weight: $weightStrong; }
.cpsavedh .nbtn { min-width: 0; height: 24dp; line-height: 22dp; padding: 0 10dp; }
.cpsavedh .nbtn.off { opacity: 0.45; cursor: default; }
.cpsaved { display: flex; flex-direction: row; flex-wrap: wrap; gap: 4dp; flex: 0 0 auto; padding-bottom: 10dp; }
.cps { position: relative; flex: 1 0 17dp; width: 17dp; max-width: 18dp; height: 18dp; box-sizing: border-box; border-radius: 4dp; border: 1dp #ffffff26; cursor: pointer; }
.cps:hover { border-color: $text; }
.cps.on { border: 2dp $accent; }
/* an empty slot: a dashed outline (drawn with gradients: borders are solid only) */
.cps.empty, .cps.empty:hover { border-width: 0; }
.cps .dk { display: none; position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
.cps.empty .dk { display: block; }
.cps .dk .dt, .cps .dk .db { position: absolute; left: 2dp; right: 2dp; height: 1dp;
    decorator: repeating-linear-gradient(90deg, $borderStrong 0dp, $borderStrong 3dp, transparent 3dp, transparent 5dp); }
.cps .dk .dl, .cps .dk .dr { position: absolute; top: 2dp; bottom: 2dp; width: 1dp;
    decorator: repeating-linear-gradient(180deg, $borderStrong 0dp, $borderStrong 3dp, transparent 3dp, transparent 5dp); }
.cps .dk .dt { top: 0; } .cps .dk .db { bottom: 0; } .cps .dk .dl { left: 0; } .cps .dk .dr { right: 0; }
.cps.empty:hover .dk .dt, .cps.empty:hover .dk .db {
    decorator: repeating-linear-gradient(90deg, $muted 0dp, $muted 3dp, transparent 3dp, transparent 5dp); }
.cps.empty:hover .dk .dl, .cps.empty:hover .dk .dr {
    decorator: repeating-linear-gradient(180deg, $muted 0dp, $muted 3dp, transparent 3dp, transparent 5dp); }
/* the footer */
.wfoot .sw { display: flex; flex-direction: row; align-items: center; gap: 8dp; cursor: pointer; white-space: nowrap; }
/* the tip card (camera mode's), placed by the controller */
#cptip { position: absolute; z-index: 10; width: 280dp; visibility: hidden; pointer-events: none; }
#cptip.shown { visibility: visible; }
#cptip .tipcard { background-color: $solidRaised; }
</style></head><body><div data-model="colorpick" class="wframe">
<whead/>
<div id="cpbody" class="wbody" data-event-mousedown="cpev('body')">
  <div class="cptop">
    <div id="cpsq" class="cpsq" tt="Color" tw="Hue across, saturation up and down." tk="Drag" tl="to pick; arrow keys nudge"
         data-event-mousedown="cpev('sq')" data-event-drag="cpev('sq')" data-event-keydown="cpev('sqKey')">
      <div class="fade"></div>
      <div class="mk" data-style-left="sqX" data-style-top="sqY" data-style-background-color="now"></div>
    </div>
    <div id="cpbar" class="cpbar" tt="Lightness" tw="How light the color is." tlo="black" thi="white" data-style-decorator="bar"
         data-event-mousedown="cpev('bar')" data-event-drag="cpev('bar')" data-event-keydown="cpev('barKey')">
      <div class="mk" data-style-top="barY"></div>
    </div>
  </div>
  <div class="cpnow">
    <div class="cpwn" tt="Was and now" tw="The color when the picker opened, and the color now." tk="Click Was" tl="to go back to it">
      <div class="lbs"><span>Was</span><span>Now</span></div>
      <div class="sws"><div class="sw wasb" data-style-background-color="was" data-event-click="cpev('was')"></div><div id="cpnowsw" class="sw nowb" data-style-background-color="now"></div></div>
    </div>
    <div class="spacer"></div>
    <div class="ib" data-class-on="picking" tt="Pick from world" tw="Takes the color of a face, or of one pixel." tk="Click" tl="a face · Shift+click a pixel · Esc stops" data-event-click="cpev('pick')"><div class="ic pfw"></div></div>
    <div class="ib" tt="Copy" tw="Copies the color as hex, an LSL vector or a vector4." data-event-click="cpev('copy')"><div class="ic copy"></div></div>
  </div>
  <div class="cptabs">
    <div class="tab" data-class-on="tab == 'hex'" tt="Hex" tw="The color as six hex digits." data-event-click="cpev('tab', 'hex')">Hex</div>
    <div class="tab" data-class-on="tab == 'rgb'" tt="RGB" tw="Red, green and blue." data-event-click="cpev('tab', 'rgb')">RGB</div>
    <div class="tab" data-class-on="tab == 'hsl'" tt="HSL" tw="Hue, saturation and lightness." data-event-click="cpev('tab', 'hsl')">HSL</div>
    <div class="spacer"></div>
    <div class="units" data-if="tab == 'rgb'" tt="Number range" tw="Red, green and blue from 0 to 255, or from 0 to 1 (LSL's floats).">
      <div class="tab sm" data-class-on="!unit" data-event-click="cpev('unit', 0)">0&#8211;255</div>
      <div class="tab sm" data-class-on="unit" data-event-click="cpev('unit', 1)">0&#8211;1</div>
    </div>
  </div>
  <div class="cpval">
    <div class="field cphex" data-if="tab == 'hex'" data-class-bad="bad == 'hex'" tt="Hex" tw="The color as six hex digits." tk="Paste" tl="#rrggbb or rrggbb"><input id="cp-hex" class="bare" type="text" maxlength="9" data-value="hex"/></div>
    <div class="cpnums" data-if="tab == 'rgb'" tt="Red, green, blue" tw="Each channel as a number." tlo="0" thi="255 · or 1.0">
      <div class="field" data-class-bad="bad == 'r'"><span class="lb">R</span><input id="cp-r" class="bare" type="text" maxlength="6" data-value="r"/></div>
      <div class="field" data-class-bad="bad == 'g'"><span class="lb">G</span><input id="cp-g" class="bare" type="text" maxlength="6" data-value="g"/></div>
      <div class="field" data-class-bad="bad == 'b'"><span class="lb">B</span><input id="cp-b" class="bare" type="text" maxlength="6" data-value="b"/></div>
    </div>
    <div class="cpnums" data-if="tab == 'hsl'" tt="Hue, saturation, lightness" tw="The same color in HSL." tlo="0" thi="360° · 100 %">
      <div class="field" data-class-bad="bad == 'h'"><span class="lb">H</span><input id="cp-h" class="bare" type="text" maxlength="5" data-value="h"/><span class="u">&#176;</span></div>
      <div class="field" data-class-bad="bad == 's'"><span class="lb">S</span><input id="cp-s" class="bare" type="text" maxlength="5" data-value="s"/><span class="u">%</span></div>
      <div class="field" data-class-bad="bad == 'l'"><span class="lb">L</span><input id="cp-l" class="bare" type="text" maxlength="5" data-value="l"/><span class="u">%</span></div>
    </div>
  </div>
  <div class="cpop" data-if="opacityOn" tt="Opacity" tw="How see-through the color is." tlo="0 %" thi="100 %">
    <span class="lb">Opacity</span>
    <input type="range" class="range" min="0" max="100" step="1" data-attr-value="opacity * 100" data-event-change="cpev('opacity', ev.value)"/>
    <div class="field" data-class-bad="bad == 'o'"><input id="cp-o" class="bare" type="text" maxlength="5" data-value="opacityText"/><span class="u">%</span></div>
  </div>
  <div class="cpsavedh">
    <span class="t" tt="Saved colors" tw="Up to 64, shared with classic's picker." tk="Click" tl="a swatch to use it · + Save keeps Now">Saved colors</span>
    <div class="nbtn" data-class-off="!canSave" data-attr-title="saveTip" data-event-click="cpev('save')">+ Save</div>
  </div>
  <div class="cpsaved">
    <div class="cps" data-for="c : slots" data-class-empty="c.empty" data-class-on="c.on" data-style-background-color="c.empty ? 'transparent' : c.color"
         data-attr-tt="c.tip" data-attr-tw="c.what" data-attr-tl="c.line"
         data-event-click="cpev('slot', it_index)" data-event-mousedown="cpev('slotMenu', it_index)" data-event-dragdrop="cpev('drop', it_index)"><div class="dk"><div class="dt"></div><div class="db"></div><div class="dl"></div><div class="dr"></div></div></div>
  </div>
</div>
<div class="wfoot">
  <div class="sw" tt="Preview" tw="Shows the color on its target while you pick." tk="Click" tl="on or off" data-event-click="cpev('preview')"><div class="toggle" data-class-on="preview"><div class="knob"></div></div><span>{{previewLabel}}</span></div>
  <div class="spacer"></div>
  <div class="nbtn" data-event-click="cpev('cancel')">Cancel</div>
  <div class="nbtn accent" data-event-click="cpev('choose')">Choose</div>
</div>
<div id="cptip"><div class="tipcard"><div class="tt">{{tip}}</div><div class="tw" data-if="tipWhat != ''">{{tipWhat}}</div>
  <div class="ts" data-if="tipLow != ''"><div class="lo"><span class="chev left"></span>{{tipLow}}</div><div class="hi">{{tipHigh}}<span class="chev right"></span></div></div>
  <div class="tc" data-if="tipLine != ''"><span class="hk" data-if="tipKey != ''">{{tipKey}}</span>{{tipLine}}</div></div></div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIColorPickerDocs
