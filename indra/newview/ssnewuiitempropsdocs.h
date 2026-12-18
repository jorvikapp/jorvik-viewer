// #703 The item Properties window's document (boards 39 and 39b, proposal 33; data model "iprops", ssnewuiitempropsview.h;
// the controller ssnewuiitemprops.cpp). The kit's window: <whead/> with the item's type icon (several: the stack) and its
// name, or "N items", and Properties after it; several items, the note naming the ones a change skips; one item, the
// thumbnail with Change… beside its name and description; then every row on one label column and one value column:
// Kind, Creator, Owner, Acquired, a script's Experience, Key (several: Description first, Keys with Copy all), the
// DebugPermissions masks when that setting is on; Permissions (Group and Anyone as
// switches, then Modify / Copy / Transfer over You, disabled, and Next owner, one sentence under them) and Selling (For
// sale, Sell as a segmented control, Price). Each group's head folds it, its chevron on the label column. Sizes in dp,
// colors the kit's.
#pragma once

namespace SSNewUIItemPropsDocs
{
inline constexpr const char* kItemPropsRml = R"rml(<rml><head><title>itemprops</title><style>
#ipbody { padding: 6dp 12dp 10dp 12dp; gap: 0; overflow-y: auto; }
#ipbody scrollbarvertical { width: 4dp; background-color: transparent; }
#ipbody scrollbarvertical slidertrack { width: 4dp; }
#ipbody scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
/* several items: who a change skips, before any change (rule 12.4) */
.inote { display: flex; flex-direction: row; align-items: flex-start; gap: 6dp; flex: 0 0 auto; margin-bottom: 4dp; padding: 5dp 8dp;
         border: 1dp $border; border-radius: $radiusControl; background-color: $chip; font-size: $fontCaption; line-height: 16dp; color: $text; }
.inote .lk { width: 12dp; height: 12dp; flex: 0 0 12dp; margin-top: 2dp; decorator: llimage(NewUI_Lock_Icon solid); image-color: $warn; }
.inote span { flex: 1 1 0; min-width: 0; }
.ierr { display: block; flex: 0 0 auto; color: $warn; font-size: $fontCaption; padding: 2dp 0 4dp 0; }
/* one item: the thumbnail with Change… under it, the name and the description beside it */
.itop { display: flex; flex-direction: row; gap: 12dp; flex: 0 0 auto; margin-bottom: 6dp; }
.pth { display: flex; flex-direction: column; align-items: center; gap: 4dp; flex: 0 0 64dp; width: 64dp; }
.thumb { position: relative; width: 64dp; height: 64dp; flex: 0 0 64dp; border-radius: 8dp; background-color: $selected; }
.thumb .img { position: absolute; left: 0; top: 0; width: 64dp; height: 64dp; border-radius: 8dp; }
.thumb .ph { position: absolute; left: 20dp; top: 20dp; width: 24dp; height: 24dp; decorator: llimage(NewUI_Texture_Icon solid); image-color: $muted; }
.lnk { color: $accent; font-size: $fontCaption; cursor: pointer; white-space: nowrap; }
.lnk:hover { text-decoration: underline; }
.lnk.off { color: $muted; cursor: default; text-decoration: none; }
.ifl { display: flex; flex-direction: column; gap: 6dp; flex: 1 1 0; min-width: 0; }
.ifl .field, .prf .field { height: 26dp; line-height: 24dp; }
.field.ro { background-color: transparent; }
.field.ro input { color: $muted; }
/* a row: the label column, the value column */
.prf { display: flex; flex-direction: row; align-items: center; gap: 0; flex: 0 0 26dp; height: 26dp; }
.prf .lab { flex: 0 0 92dp; width: 92dp; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.prf .val { flex: 1 1 0; min-width: 0; color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.prf .val.link { font-weight: $weightStrong; cursor: pointer; }
.prf .val.link:hover { text-decoration: underline; }
.prf .val.key { color: $muted; }
.prf .field { flex: 1 1 0; min-width: 0; }
.prf.tall { flex: 0 0 30dp; height: 30dp; }
/* DebugPermissions: classic's B / O / G / E / N masks, wrapping when the window is narrow */
.prf.masks { flex: 0 0 auto; height: auto; align-items: flex-start; padding: 5dp 0; }
.prf.masks .val { display: flex; flex-direction: row; flex-wrap: wrap; white-space: normal; color: $muted; }
.prf.masks .m { margin-right: 12dp; white-space: nowrap; }
/* Copy / Copy all: quiet until pointed at */
.cpy { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 auto; height: 22dp; padding: 0 8dp; border-radius: $radiusControl;
       color: $muted; font-size: $fontCaption; cursor: pointer; white-space: nowrap; }
.cpy:hover { background-color: $hover; color: $text; }
.cpy .ic { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Copy_Icon solid); image-color: $muted; }
.cpy:hover .ic { image-color: $text; }
/* a group's head: its chevron on the label column, centered on the heading's cap height; nothing at its right */
.gh { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 28dp; height: 28dp; margin-top: 6dp; margin-bottom: 2dp;
      border-bottom: 1dp $border; cursor: pointer; }
.gh .chev { flex: 0 0 auto; margin: 1dp 4dp 0 2dp; transform: rotate(135deg); }
.gh .chev.down { transform: rotate(225deg); margin-top: -3dp; }
.gh .t { font-weight: $weightStrong; color: $text; }
/* a switch and the muted words after it */
.sw { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 1 1 0; min-width: 0; }
.sw .toggle { cursor: pointer; }
.sw .toggle.dis { opacity: 0.45; cursor: default; }
.toggle.mixed { background-color: $borderStrong; }
.toggle.mixed .knob { left: 9dp; }
.mw { color: $muted; font-size: $fontCaption; white-space: nowrap; }
/* the grid: Modify, Copy, Transfer from the value column, each box under its word */
.pg { display: flex; flex-direction: row; align-items: center; flex: 0 0 26dp; height: 26dp; }
.pg .lab { flex: 0 0 92dp; width: 92dp; color: $muted; white-space: nowrap; }
.pg .c { flex: 0 0 80dp; width: 80dp; display: flex; flex-direction: row; align-items: center; }
.pg.rowh { flex: 0 0 20dp; height: 20dp; font-size: $fontCaption; }
.pg.rowh .c { display: block; color: $muted; } /* (plain text: RmlUi draws no bare text inside a flex box) */
.cbx { position: relative; width: 16dp; height: 16dp; box-sizing: border-box; border: 1.5dp $borderStrong; border-radius: 5dp; cursor: pointer; }
.cbx:hover { border-color: $accent; }
.cbx.on { background-color: $accent; border-color: $accent; decorator: llimage(NewUI_Check_Icon solid); image-color: $onAccent; }
.cbx .dash { display: none; position: absolute; left: 3dp; top: 5.5dp; width: 7dp; height: 2dp; border-radius: 1dp; background-color: $text; }
.cbx.mixed .dash { display: block; }
.cbx.dis { opacity: 0.45; cursor: default; }
.cbx.dis:hover { border-color: $borderStrong; }
.cbx.dis.on:hover { border-color: $accent; }
.cap { display: block; flex: 0 0 auto; margin-left: 92dp; padding: 4dp 0 2dp 0; color: $muted; font-size: $fontCaption; line-height: 16dp; }
.cap.warn { color: $warn; }
/* Sell: Original, Copy, Contents */
.sseg { display: flex; flex-direction: row; gap: 2dp; flex: 0 0 auto; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $field; }
.sseg .s { padding: 0 12dp; height: 20dp; line-height: 20dp; border-radius: 5dp; color: $text; cursor: pointer; white-space: nowrap; }
.sseg .s:hover { background-color: $hover; }
.sseg .s.on { background-color: $selected; font-weight: $weightStrong; }
.sseg .s.off { color: $muted; cursor: default; }
.sseg .s.off:hover { background-color: transparent; }
.sseg.dis { opacity: 0.45; }
.sseg.dis .s { cursor: default; }
.sseg.dis .s:hover { background-color: transparent; }
.prf .mw.after { margin-left: 8dp; }
/* Price: L$ before the number, inside the field */
.prf .field.price { display: flex; flex-direction: row; align-items: center; flex: 0 0 96dp; width: 96dp; padding: 0 8dp; }
.prf .field.price .u { flex: 0 0 auto; margin-right: 2dp; color: $muted; }
.prf .field.price input { flex: 1 1 0; min-width: 0; }
</style></head><body><div data-model="iprops" class="wframe">
<whead/>
<div id="ipbody" class="wbody">
  <div class="inote" data-if="note != ''"><div class="lk"></div><span>{{note}}</span></div>
  <span class="ierr" data-if="error != ''">{{error}}</span>
  <!-- one item: the thumbnail, the name and the description -->
  <div class="itop" data-if="!multi">
    <div class="pth">
      <div class="thumb"><div class="ph" data-if="!picOn"></div><div class="img" data-if="picOn" data-style-decorator="pic"></div></div>
      <span class="lnk" data-class-off="!thumbEdit" tip="Change" tipw="Choose the item's thumbnail picture" data-event-click="itev('thumb')">Change&#8230;</span>
    </div>
    <div class="ifl">
      <div class="field" data-class-ro="!nameEdit"><input id="ip-name" class="bare" type="text" maxlength="63" data-value="name" data-attrif-disabled="!nameEdit" data-event-focus="itev('focus')" data-event-blur="itev('name')"/></div>
      <div class="field" data-class-ro="!descEdit"><input id="ip-desc" class="bare" type="text" maxlength="127" data-attr-placeholder="descHint" data-value="desc" data-attrif-disabled="!descEdit" data-event-focus="itev('focus')" data-event-blur="itev('desc')"/></div>
    </div>
  </div>
  <!-- several items: the description they share, or mixed -->
  <div class="prf tall" data-if="multi"><span class="lab">Description</span>
    <div class="field" data-class-ro="!descEdit"><input id="ip-mdesc" class="bare" type="text" maxlength="127" data-attr-placeholder="descHint" data-value="desc" data-attrif-disabled="!descEdit" data-event-focus="itev('focus')" data-event-blur="itev('desc')"/></div></div>
  <div class="prf"><span class="lab">Kind</span><span class="val">{{kind}}</span></div>
  <div class="prf"><span class="lab">Creator</span><span class="val" data-class-link="creatorLink" data-event-click="itev('who', 0)">{{creator}}</span></div>
  <div class="prf"><span class="lab">Owner</span><span class="val" data-class-link="ownerLink" data-event-click="itev('who', 1)">{{owner}}</span></div>
  <div class="prf"><span class="lab">Acquired</span><span class="val">{{acquired}}</span></div>
  <div class="prf" data-if="expShown"><span class="lab">Experience</span><span class="val" data-class-link="expLink" data-event-click="itev('who', 2)">{{experience}}</span></div>
  <div class="prf"><span class="lab">{{keyLabel}}</span><span class="val" data-class-key="!multi">{{key}}</span>
    <div class="cpy" data-attr-title="copyTip" data-event-click="itev('copy')"><div class="ic"></div><span>{{copyLabel}}</span></div></div>
  <div class="prf masks" data-if="masks.size &gt; 0"><span class="lab">Masks</span><div class="val"><span class="m" data-for="m : masks">{{m}}</span></div></div>
  <!-- Permissions -->
  <div class="gh" data-if="permsShown" data-event-click="itev('fold', 0)"><div class="chev" data-class-down="permOpen"></div><span class="t">Permissions</span></div>
  <div class="prf" data-if="permsShown &amp;&amp; permOpen &amp;&amp; shareShown"><span class="lab">Group</span>
    <div class="sw" data-attr-title="share.tip"><div class="toggle" data-class-on="share.on &amp;&amp; !share.mixed" data-class-mixed="share.mixed" data-class-dis="!share.enabled" data-event-click="itev('share')"><div class="knob"></div></div>
      <span class="mw" data-if="shareMixedWord">mixed</span></div></div>
  <div class="prf" data-if="permsShown &amp;&amp; permOpen &amp;&amp; shareShown"><span class="lab">Anyone</span>
    <div class="sw" data-attr-title="anyone.tip"><div class="toggle" data-class-on="anyone.on &amp;&amp; !anyone.mixed" data-class-mixed="anyone.mixed" data-class-dis="!anyone.enabled" data-event-click="itev('anyone')"><div class="knob"></div></div>
      <span class="mw" data-if="anyoneWords">Anyone can copy this</span><span class="mw" data-if="anyoneMixedWord">mixed</span></div></div>
  <div class="pg rowh" data-if="permsShown &amp;&amp; permOpen"><span class="lab"></span><span class="c">Modify</span><span class="c">Copy</span><span class="c">Transfer</span></div>
  <div class="pg" data-if="permsShown &amp;&amp; permOpen"><span class="lab">You</span>
    <div class="c" data-for="c : you"><div class="cbx dis" data-class-on="c.on &amp;&amp; !c.mixed" data-class-mixed="c.mixed" data-attr-title="c.tip"><div class="dash"></div></div></div></div>
  <div class="pg" data-if="permsShown &amp;&amp; permOpen"><span class="lab">Next owner</span>
    <div class="c" data-for="c : next"><div class="cbx" data-class-on="c.on &amp;&amp; !c.mixed" data-class-mixed="c.mixed" data-class-dis="!c.enabled" data-attr-title="c.tip" data-event-click="itev('next', it_index)"><div class="dash"></div></div></div></div>
  <span class="cap" data-if="permsShown &amp;&amp; permOpen &amp;&amp; nextText != ''">{{nextText}}</span>
  <!-- Selling -->
  <div class="gh" data-if="permsShown &amp;&amp; shareShown" data-event-click="itev('fold', 1)"><div class="chev" data-class-down="saleOpen"></div><span class="t">Selling</span></div>
  <div class="prf" data-if="permsShown &amp;&amp; shareShown &amp;&amp; saleOpen"><span class="lab">For sale</span>
    <div class="sw" data-attr-title="forSale.tip"><div class="toggle" data-class-on="forSale.on &amp;&amp; !forSale.mixed" data-class-mixed="forSale.mixed" data-class-dis="!forSale.enabled" data-event-click="itev('forSale')"><div class="knob"></div></div>
      <span class="mw" data-if="forSaleMixedWord">mixed</span></div></div>
  <div class="prf tall" data-if="permsShown &amp;&amp; shareShown &amp;&amp; saleOpen"><span class="lab">Sell</span>
    <div class="sseg" data-class-dis="!saleEdit"><span class="s" data-for="g : sell" data-class-on="g.on" data-class-off="!g.enabled" data-attr-title="g.tip" data-event-click="itev('sell', g.kind)">{{g.label}}</span></div>
    <span class="mw after" data-if="sellMixed">mixed</span></div>
  <div class="prf tall" data-if="permsShown &amp;&amp; shareShown &amp;&amp; saleOpen"><span class="lab">Price</span>
    <div class="field price" data-class-ro="!saleEdit" data-attr-title="priceTip"><span class="u">L$</span><input id="ip-price" class="bare" type="text" maxlength="12" data-attr-placeholder="priceHint" data-value="price" data-attrif-disabled="!saleEdit" data-event-focus="itev('focus')" data-event-blur="itev('price')"/></div></div>
  <span class="cap warn" data-if="permsShown &amp;&amp; shareShown &amp;&amp; saleOpen &amp;&amp; saleWarn != ''">{{saleWarn}}</span>
  <span class="cap" data-if="permsShown &amp;&amp; shareShown &amp;&amp; saleOpen &amp;&amp; rezNote">Takes effect when it is rezzed in world.</span>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIItemPropsDocs
