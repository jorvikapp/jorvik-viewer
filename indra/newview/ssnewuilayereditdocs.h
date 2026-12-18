// #703 The layer editor's document (decision 37, board 45b): one BOM layer (a skin, tattoo or universal) beside
// Appearance. Name with the layer's ⋯; On your body: the channels the worn body shows, as tiles (a click opens the kit's
// texture picker, a texture dragged from the inventory drops on one; a changed one has the accent edge and a dot);
// Other channels folded, with how many; Tint, one swatch and its value; the status line between borders (changes only
// you see, else the bake's state) with Rebake; the footer: Revert, Save as…, Save (filled, on only after a change).
// Data model "layeredit" (ssnewuilayeredit.cpp; the rules in ssnewuilayereditrules.h).
#pragma once

namespace SSNewUILayerEditDocs
{
inline constexpr const char* kLayerEditRml = R"rml(<rml><head><title>layeredit</title><style>
#lbody { padding: 10dp 12dp 8dp 12dp; gap: 10dp; overflow-y: auto; }
.lrow { display: flex; align-items: center; gap: 8dp; }
.lrow .lab { flex: 0 0 auto; color: $muted; font-size: $fontCaption; }
.lrow .field { flex: 1 1 0; }
.lrow .mbtn { flex: 0 0 24dp; width: 24dp; height: 22dp; display: flex; align-items: center; justify-content: center; border-radius: $radius; cursor: pointer; }
.lrow .mbtn:hover { background-color: $hover; }
.lrow .mbtn .ic-more { width: 16dp; height: 16dp; margin: 0; decorator: llimage(NewUI_More_Icon solid); image-color: $muted; }
.lrow .mbtn .ic-more div { display: none; }
.lsec .hd { display: flex; align-items: flex-end; gap: 8dp; padding-bottom: 6dp; }
.lsec .hd .t { flex: 0 0 auto; }
.lsec .hd .c { flex: 1 1 0; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.lsec .hd.fold { cursor: pointer; align-items: center; }
.lsec .hd .chev { margin: 0 2dp 3dp 0; }
.ltiles { display: flex; flex-wrap: wrap; gap: 8dp; }
.ltile { flex: 0 0 64dp; width: 64dp; display: flex; flex-direction: column; align-items: center; gap: 3dp; cursor: pointer; }
.ltile .th { position: relative; width: 64dp; height: 64dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 6dp; }
.ltile:hover .th { border-color: $text; }
.ltile.changed .th, .ltile.asking .th { border: 2dp $accent; }
.ltile .th .pic { width: 100%; height: 100%; border-radius: 5dp; }
.ltile .th .dot { position: absolute; right: 3dp; top: 3dp; width: 7dp; height: 7dp; border-radius: 4dp; background-color: $accent; }
.ltile .nm { font-size: $fontCaption; color: $muted; white-space: nowrap; }
.ltile .none { padding-top: 22dp; text-align: center; font-size: $fontCaption; color: $muted; }
.lempty { font-size: $fontCaption; color: $muted; }
.ltint .sw { flex: 0 0 40dp; width: 40dp; height: 20dp; border: 1dp $borderStrong; border-radius: 4dp; cursor: pointer; }
.ltint .val { flex: 1 1 0; font-size: $fontCaption; color: $muted; }
#lstat { flex: 0 0 auto; display: flex; align-items: center; gap: 8dp; height: 32dp; margin: 0 12dp; border-top: 1dp $border; border-bottom: 1dp $border; }
#lstat .st { flex: 1 1 0; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#lstat .st.bad { color: $bad; }
#lstat .btn { flex: 0 0 auto; height: 20dp; line-height: 18dp; padding: 0 8dp; border: 1dp $border; font-size: $fontCaption; }
.lgone { padding: 16dp 12dp; color: $muted; }
</style></head><body><div data-model="layeredit" class="wframe">
<whead/>
<div id="lbody" class="wbody" data-if="worn">
  <div class="lrow">
    <span class="lab">Name</span>
    <div class="field"><input id="lname" class="bare" type="text" maxlength="63" data-value="name"/></div>
    <div id="lmore" class="mbtn" title="More for this layer" data-event-click="lev('more')"><div class="ic-more"><div class="a"></div><div class="b"></div><div class="c"></div></div></div>
  </div>
  <div class="lsec">
    <div class="hd"><span class="t">On your body</span><span class="c">The channels your body shows</span></div>
    <div class="ltiles" data-if="body.size > 0">
      <div class="ltile" data-for="t : body" data-attr-te="t.te" data-class-changed="t.changed" data-class-asking="t.asking"
           data-attr-tipw="t.tip" data-event-click="lev('tile', t.te)">
        <div class="th"><div class="pic" data-if="t.pic != 'none'" data-style-decorator="t.pic"></div><div class="none" data-if="t.pic == 'none'">{{t.empty}}</div><div class="dot" data-if="t.changed"></div></div>
        <span class="nm">{{t.name}}</span>
      </div>
    </div>
    <div class="lempty" data-if="body.size == 0">{{emptyText}}</div>
  </div>
  <div class="lsec" data-if="other.size > 0">
    <div class="hd fold" data-event-click="lev('other')"><span class="chev" data-class-down="otherOpen" data-class-right="!otherOpen"></span><span class="t">Other channels</span><span class="c">{{otherText}}</span></div>
    <div class="ltiles" data-if="otherOpen">
      <div class="ltile" data-for="t : other" data-attr-te="t.te" data-class-changed="t.changed" data-class-asking="t.asking"
           data-attr-tipw="t.tip" data-event-click="lev('tile', t.te)">
        <div class="th"><div class="pic" data-if="t.pic != 'none'" data-style-decorator="t.pic"></div><div class="none" data-if="t.pic == 'none'">{{t.empty}}</div><div class="dot" data-if="t.changed"></div></div>
        <span class="nm">{{t.name}}</span>
      </div>
    </div>
  </div>
  <div class="lrow ltint" data-if="hasTint">
    <span class="lab">Tint</span>
    <div class="sw" data-style-background-color="tint" title="Choose the layer's tint" data-event-click="lev('tint')"></div>
    <span class="val">{{tintHex}}</span>
  </div>
</div>
<div class="lgone" data-if="!worn">{{goneText}}</div>
<div id="lstat"><span class="st" data-class-bad="bakeFailed">{{status}}</span><div id="lrebake" class="btn" data-attr-tipw="bakeTip" data-event-click="lev('rebake')">{{bakeBtn}}</div></div>
<div class="wfoot">
  <div class="spacer"></div>
  <div id="lrevert" class="nbtn" data-class-off="!revertOn" title="Take the layer back to how it was saved" data-event-click="lev('revert')">Revert</div>
  <div id="lsaveas" class="nbtn" data-class-off="!saveAsOn" title="Save a copy under a new name" data-event-click="lev('saveAs')">Save as…</div>
  <div id="lsave" class="nbtn" data-class-accent="saveOn" data-class-off="!saveOn" data-attr-title="saveTip" data-event-click="lev('save')">Save</div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUILayerEditDocs
