// #703 The Group window's document (boards 25 and 25b, decision 7): data model "group" (ssnewuigroupview.h), controller
// ssnewuigroup.cpp. Profile's anatomy (board 9b): the insignia an 88 dp rounded square (never a person's round picture),
// the name at the display size, the founder (a name: a click opens their card) and the member count, the chips, the
// actions (22 dp, 4 apart, Chat filled, the more button at the right), the tabs, and the tab's page; About opens with
// "You in this group" (28 dp rows, applied as they change), so the lists keep their room and the tabs never move. Members is one list of 36 dp rows (the name over the role or title, when
// they were last on at the right), virtualised; Notices are cards, newest first, one open at a time, New notice a
// compose card in place. Land (board 25d) lists the parcels over the totals and You give, then Group L$ a report a week
// at a time; Experiences (board 25e) are rows with a letter icon and a rating chip. Sizes in dp, colours the kit's tokens.
#pragma once

namespace SSNewUIGroupDocs
{
inline constexpr const char* kGroupRml = R"rml(<rml><head><title>group</title><style>
#grbody { padding: 8dp 10dp 10dp 10dp; gap: 8dp; }
/* the top */
.grh { display: flex; flex-direction: row; align-items: center; gap: 14dp; flex: 0 0 auto; }
.gins { position: relative; width: 88dp; height: 88dp; flex: 0 0 88dp; border-radius: 18dp; background-color: $selected;
        text-align: center; line-height: 88dp; font-size: $fontDisplay; font-weight: $weightStrong; color: $text; }
.gins .img { position: absolute; left: 0; top: 0; width: 88dp; height: 88dp; border-radius: 18dp; }
.grn { display: flex; flex-direction: column; gap: 3dp; flex: 1 1 0; min-width: 0; }
.gcn { display: block; height: 26dp; line-height: 26dp; font-size: $fontDisplay; font-weight: $weightStrong; color: $text;
       white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pcap { display: block; line-height: 16dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.who { color: $accent; font-weight: $weightStrong; cursor: pointer; }
.who:hover { text-decoration: underline; }
.gchips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 4dp; flex: 0 0 auto; margin-top: 2dp; }
.gchip { display: block; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 8dp; border: 1dp $border; border-radius: 6dp;
         background-color: $chip; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.gchip.me { color: $text; border-color: $borderStrong; background-color: $selected; }
/* the actions */
.gca { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 22dp; height: 22dp; margin-top: 2dp; }
.gca .nbtn { padding: 0 10dp; }
.gca .nbtn.off { opacity: 0.45; cursor: default; }
.gca .spacer { flex: 1 1 0; }
/* someone not in the group: one strip that says so, with Join */
.gjoin { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 auto; min-height: 44dp; box-sizing: border-box;
         padding: 6dp 6dp 6dp 12dp; border-radius: 12dp; background-color: $selected; border: 1dp $borderStrong; }
.gjoin .t { flex: 1 1 0; min-width: 0; }
/* You in this group */
.gsec { display: block; flex: 0 0 22dp; height: 22dp; line-height: 26dp; font-size: $fontCaption; color: $muted; }
.gset { display: flex; flex-direction: column; flex: 0 0 auto; }
.grow { display: flex; flex-direction: row; align-items: center; justify-content: space-between; gap: 10dp; flex: 0 0 28dp; height: 28dp; }
.grow.click { cursor: pointer; }
.grow .toggle { flex: 0 0 30dp; }
.grow .rt { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; }
.cpb { display: flex; flex-direction: row; align-items: center; gap: 3dp; flex: 0 0 auto; height: 20dp; box-sizing: border-box; padding: 0 6dp;
       border: 1dp $borderStrong; border-radius: $radiusControl; background-color: $chip; color: $text; font-size: $fontCaption;
       line-height: 18dp; cursor: pointer; max-width: 220dp; }
.cpb span { white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.cpb:hover, .cpb.on { background-color: $selected; }
.cchev { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.swatch { width: 18dp; height: 18dp; flex: 0 0 18dp; box-sizing: border-box; border-radius: 4dp; border: 1dp $borderStrong; cursor: pointer; }
.swatch.unset { background-color: $chip; }
.lnk { color: $muted; font-size: $fontCaption; cursor: pointer; }
.lnk:hover { color: $text; }
/* the tabs: across the window, the line under them edge to edge */
#grbody .tabs { margin: 0 -10dp; padding: 0 10dp 0 4dp; height: 32dp; gap: 2dp; flex: 0 0 32dp; }
#grbody .tab { height: 28dp; line-height: 26dp; margin-top: 4dp; padding: 0 10dp; tab-index: none; white-space: nowrap; }
#grbody .tab.on { font-weight: $weightStrong; }
#grbody .tab:focus { background-color: transparent; }
#grbody .tab .cnt { font-size: $fontCaption; color: $muted; font-weight: normal; margin-left: 4dp; }
/* the tab's page */
#grp { display: flex; flex-direction: column; gap: 6dp; flex: 1 1 0; min-height: 0; padding: 2dp 4dp 0 4dp; overflow-y: auto; }
#grp.list { overflow-y: hidden; }
#grp scrollbarvertical { width: 4dp; background-color: transparent; }
#grp scrollbarvertical slidertrack { width: 4dp; }
#grp scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.bio { display: block; line-height: 20dp; white-space: pre-wrap; word-break: break-word; color: $text; flex: 0 0 auto; }
.facts { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; margin-top: 4dp; }
.fact { display: flex; flex-direction: row; gap: 12dp; line-height: 20dp; }
.fact .k { flex: 0 0 70dp; color: $muted; }
.empty { display: block; padding: 8dp 0; }
/* a tab's tools: the search, then the filled button */
.gtools { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; }
.gtools .wsearch { flex: 1 1 0; }
.fchips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; flex: 0 0 auto; }
.fchip { display: block; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 8dp; border: 1dp $border; border-radius: 10dp;
         background-color: $chip; color: $muted; white-space: nowrap; cursor: pointer; }
.fchip:hover { background-color: $hover; }
.fchip.on { background-color: $selected; border-color: $borderStrong; color: $text; font-weight: $weightStrong; }
/* Members: 36 dp rows, virtualised */
#mlist { position: relative; flex: 1 1 0; min-height: 0; overflow: hidden; }
.mrow { position: absolute; left: 0; right: 6dp; height: 36dp; display: flex; flex-direction: row; align-items: center; gap: 10dp;
        padding: 0 6dp; border-radius: $radius; cursor: pointer; box-sizing: border-box; }
.mrow:hover { background-color: $hover; }
.mrow.selected { background-color: $selected; }
.mrow .av { position: relative; flex: 0 0 26dp; width: 26dp; height: 26dp; border-radius: 13dp; background-color: $chip; text-align: center;
            line-height: 26dp; font-size: $fontCaption; font-weight: $weightStrong; color: $text; }
.mrow .av .img { position: absolute; left: 0; top: 0; width: 26dp; height: 26dp; border-radius: 13dp; }
.mrow .pdot { position: absolute; right: -2dp; bottom: -2dp; width: 9dp; height: 9dp; border-radius: 5dp; background-color: $ok; border: 1.5dp $solidRaised; }
.mrow .mn { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.mrow .mn .t { line-height: 17dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; color: $text; }
.mrow .mn .s { line-height: 14dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mrow .w { flex: 0 0 auto; font-size: $fontCaption; color: $muted; }
.vbar { position: absolute; right: 0; top: 0; bottom: 0; width: 4dp; }
.vthumb { position: absolute; left: 0; width: 4dp; border-radius: 2dp; background-color: $borderStrong; }
/* Notices: cards, newest first, one open */
.ncard { display: flex; flex-direction: column; gap: 3dp; flex: 0 0 auto; padding: 8dp 12dp; border: 1dp $border; border-radius: 10dp;
         background-color: $raised; cursor: pointer; }
.ncard:hover { border-color: $borderStrong; }
.ncard.open { cursor: default; border-color: $borderStrong; }
.ncard .h { font-weight: $weightStrong; line-height: 18dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.ncard .b { display: block; line-height: 20dp; white-space: pre-wrap; word-break: break-word; margin-top: 3dp; }
.achip { display: flex; flex-direction: row; align-items: center; gap: 5dp; align-self: flex-start; height: 22dp; box-sizing: border-box; padding: 0 8dp;
         margin-top: 4dp; border: 1dp $border; border-radius: 6dp; background-color: $chip; font-size: $fontCaption; cursor: pointer; }
.achip:hover { background-color: $hover; }
.achip.off { opacity: 0.45; cursor: default; }
.achip .clip { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_File_Icon solid); image-color: $muted; }
.compose { display: flex; flex-direction: column; gap: 6dp; flex: 0 0 auto; padding: 10dp 12dp; border: 1dp $borderStrong; border-radius: 10dp; background-color: $raised; }
.compose .field.area { flex: 0 0 auto; height: 22dp; padding: 0 8dp; line-height: 22dp; }
.compose .field.area.body { height: 96dp; padding: 6dp 8dp; line-height: 20dp; }
.compose .drop { display: flex; flex-direction: row; align-items: center; gap: 6dp; height: 26dp; padding: 0 8dp; border: 1dp $border; border-radius: 6dp;
                 color: $muted; font-size: $fontCaption; }
.compose .drop.has { color: $text; }
.compose .acts { display: flex; flex-direction: row; justify-content: flex-end; gap: 8dp; }
input.bare:placeholder-shown, textarea.bare:placeholder-shown { color: $muted; }
/* Roles (board 25c): the roles down the left, the chosen one's page (or the ban list) on the right */
.rlay { display: flex; flex-direction: row; gap: 10dp; flex: 1 1 0; min-height: 0; }
.rlist { display: flex; flex-direction: column; flex: 0 0 168dp; width: 168dp; padding-right: 10dp; border-right: 1dp $border; overflow-y: auto; }
.rrole { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 28dp; height: 28dp; padding: 0 8dp; border-radius: $radius;
        cursor: pointer; box-sizing: border-box; }
.rrole:hover { background-color: $hover; }
.rrole.selected { background-color: $selected; font-weight: $weightStrong; }
.rrole .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.rrole .c { flex: 0 0 auto; font-size: $fontCaption; color: $muted; font-weight: normal; }
.rrole.add { color: $accent; }
.rrole .plus { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Add_Icon solid); image-color: $accent; }
.rsep { flex: 0 0 1dp; height: 1dp; background-color: $border; margin: 6dp 0; }
.chg { width: 6dp; height: 6dp; flex: 0 0 6dp; border-radius: 3dp; background-color: $accent; }
.red { display: flex; flex-direction: column; gap: 6dp; flex: 1 1 0; min-width: 0; min-height: 0; }
.frow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 auto; }
.frow.top { align-items: flex-start; }
.frow .fl { flex: 0 0 44dp; width: 44dp; color: $muted; font-size: $fontCaption; }
.frow.top .fl { padding-top: 4dp; }
.frow .field { flex: 1 1 0; height: 26dp; padding: 0 8dp; line-height: 24dp; }
.frow .field.ta { height: 44dp; padding: 3dp 8dp; line-height: 18dp; }
.frow .field.ro { background-color: transparent; }
.frow .field.ro input, .frow .field.ro textarea { color: $muted; }
.rhead { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 24dp; height: 24dp; font-size: $fontCaption; font-weight: $weightStrong; }
.rhead .cnt { font-weight: normal; color: $muted; }
.rhead .spacer { flex: 1 1 0; }
.rhead .nbtn { height: 22dp; line-height: 20dp; }
.rhead .wsearch { flex: 0 0 180dp; width: 180dp; height: 24dp; }
.rvis { display: flex; flex-direction: row; align-items: center; justify-content: space-between; flex: 0 0 26dp; height: 26dp; }
.rvis { cursor: pointer; }
.rvis.off { color: $muted; }
.rvis.off .toggle, .abr.off .toggle { opacity: 0.45; }
.mchips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; flex: 0 0 auto; }
.mchip { display: flex; flex-direction: row; align-items: center; gap: 2dp; height: 22dp; box-sizing: border-box; padding: 0 3dp 0 8dp; border: 1dp $border;
         border-radius: 11dp; background-color: $chip; white-space: nowrap; }
.mchip.nox { padding-right: 8dp; }
.mchip .cx { width: 16dp; height: 16dp; flex: 0 0 16dp; border-radius: 8dp; cursor: pointer; }
.mchip .cx .x { width: 10dp; height: 10dp; margin: 3dp; decorator: llimage(NewUI_Close_Icon solid); image-color: $muted; }
.mchip .cx:hover { background-color: $hover; }
.mchip .cx:hover .x { image-color: $text; }
.mmore { height: 22dp; line-height: 22dp; padding: 0 6dp; color: $muted; font-size: $fontCaption; cursor: pointer; }
.mmore:hover { color: $text; }
.abl { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; overflow-y: auto; }
.abl scrollbarvertical { width: 4dp; }
.abl scrollbarvertical sliderbar { width: 4dp; background-color: $borderStrong; border-radius: 2dp; }
.abg { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 26dp; height: 26dp; padding: 0 6dp 0 4dp; font-weight: $weightStrong; cursor: pointer; }
.abg .cnt { flex: 1 1 0; text-align: right; font-weight: normal; color: $muted; font-size: $fontCaption; }
.abg .abcv { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.abg.open .abcv { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.abr { display: flex; flex-direction: row; align-items: center; justify-content: space-between; gap: 10dp; flex: 0 0 26dp; height: 26dp;
       padding: 0 6dp 0 22dp; cursor: pointer; }
.abr .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.abr.off { color: $muted; cursor: default; }
.lockl { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 22dp; color: $muted; font-size: $fontCaption; }
.lockl .lk { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Lock_Icon solid); image-color: $muted; }
.rfoot { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; padding-top: 8dp; border-top: 1dp $border; }
.rfoot .pcap { flex: 1 1 0; }
.banl { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; overflow-y: auto; }
.brow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 34dp; height: 34dp; padding: 0 6dp; border-radius: $radius; cursor: pointer; }
.brow:hover { background-color: $hover; }
.brow.selected { background-color: $selected; }
.brow .av { flex: 0 0 26dp; width: 26dp; height: 26dp; border-radius: 13dp; background-color: $chip; text-align: center; line-height: 26dp;
            font-size: $fontCaption; font-weight: $weightStrong; }
.brow .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.brow .w { flex: 0 0 auto; font-size: $fontCaption; color: $muted; }
.bcap { display: block; flex: 0 0 auto; line-height: 16dp; font-size: $fontCaption; color: $muted; }
/* Land (board 25d): the parcels, the totals, You give, then Group L$ */
.plrow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 40dp; height: 40dp; padding: 0 8dp; border-radius: $radius; cursor: pointer; }
.plrow:hover { background-color: $hover; }
.plrow.selected { background-color: $selected; }
.plpin { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Place_Icon solid); image-color: $muted; }
.pln { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.pln .t { line-height: 17dp; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pln .s { line-height: 15dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.plarea { flex: 0 0 auto; white-space: nowrap; }
.plrow.selected .plarea { font-weight: $weightStrong; }
.lfacts { display: flex; flex-direction: column; flex: 0 0 auto; margin-top: 2dp; }
.lf { display: flex; flex-direction: row; gap: 12dp; flex: 0 0 22dp; height: 22dp; line-height: 22dp; }
.lf .lk, .lgive .lk { flex: 0 0 130dp; width: 130dp; color: $muted; }
.lf.over .v { color: $warn; }
.warnl { display: flex; flex-direction: row; align-items: center; flex: 0 0 auto; min-height: 20dp; color: $warn; font-size: $fontCaption; }
.lgive { display: flex; flex-direction: row; align-items: center; gap: 12dp; flex: 0 0 30dp; height: 30dp; }
.lgive .field { flex: 0 0 84dp; width: 84dp; height: 26dp; padding: 0 8dp; line-height: 24dp; }
.lgive .field input { text-align: right; }
.lgive .u { margin-left: -6dp; }
.gerr { display: block; flex: 0 0 auto; line-height: 16dp; font-size: $fontCaption; color: $bad; margin-left: 142dp; }
.wk { display: flex; flex-direction: row; align-items: center; gap: 4dp; font-weight: normal; color: $muted; }
.wb { width: 18dp; height: 18dp; flex: 0 0 18dp; border-radius: 4dp; cursor: pointer; }
.wb .cv { width: 12dp; height: 12dp; margin: 3dp; decorator: llimage(NewUI_ChevronLeft_Icon solid); image-color: $text; }
.wb.later .cv { decorator: llimage(NewUI_ChevronRight_Icon solid); }
.wb:hover { background-color: $hover; }
.wb.off { cursor: default; }
.wb.off .cv { image-color: $border; }
.wb.off:hover { background-color: transparent; }
.money { display: flex; flex-direction: column; flex: 0 0 auto; width: 300dp; }
.money.wide { width: auto; }
.mline { display: flex; flex-direction: row; gap: 12dp; flex: 0 0 24dp; height: 24dp; line-height: 24dp; }
.mline.gap { margin-bottom: 6dp; }
.mline.total { border-top: 1dp $border; font-weight: $weightStrong; }
.mline .d { flex: 0 0 48dp; width: 48dp; color: $muted; white-space: nowrap; }
.mline .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.mline .a { flex: 0 0 auto; text-align: right; white-space: nowrap; }
/* Experiences (board 25e) */
.xrow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 40dp; height: 40dp; padding: 0 8dp; border-radius: $radius; cursor: pointer; }
.xrow:hover { background-color: $hover; }
.xrow.selected { background-color: $selected; }
.xic { flex: 0 0 28dp; width: 28dp; height: 28dp; border-radius: 7dp; background-color: $chip; text-align: center; line-height: 28dp; font-weight: $weightStrong; }
.xrate { flex: 0 0 auto; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 7dp; border: 1dp $border; border-radius: 6dp;
         color: $muted; font-size: $fontCaption; white-space: nowrap; }
.xrow.selected .xrate { color: $text; border-color: $borderStrong; }
</style></head><body><div data-model="group" class="wframe">
<whead/>
<div id="grbody" class="wbody" data-event-mousedown="grev('body')">
  <div class="grh">
    <div class="gins"><span data-if="!picOn">{{initials}}</span><div class="img" data-if="picOn" data-style-decorator="pic"></div></div>
    <div class="grn">
      <div class="gcn">{{name}}</div>
      <div class="pcap" data-if="founder != '' || count != ''"><span data-if="founder != ''">Founded by <span id="gfounder" class="who" data-event-click="grev('founder')">{{founder}}</span></span><span data-if="founder != '' &amp;&amp; count != ''"> &#183; </span>{{count}}</div>
      <div class="gchips"><div class="gchip" data-for="c : chips" data-class-me="joinShown == false &amp;&amp; it_index == 0">{{c}}</div></div>
    </div>
  </div>
  <div class="gjoin" data-if="joinShown"><span class="t">{{joinText}}</span><div class="nbtn accent" data-if="joinOn" data-event-click="grev('join')">{{joinLabel}}</div><div id="gmore2" class="nib wmenukeep" title="More" data-event-mousedown="grev('more')"><div class="nmoreic"></div></div></div>
  <div class="gca" data-if="!joinShown"><div class="nbtn" data-for="a : face" data-class-accent="a.accent" data-class-off="!a.on" data-event-click="grev('act', it_index)">{{a.label}}</div><div class="spacer"></div><div id="gmore" class="nib wmenukeep" title="More" data-event-mousedown="grev('more')"><div class="nmoreic"></div></div></div>
  <div class="tabs"><div class="tab" data-for="t : tabs" data-class-on="it_index == tab" data-event-click="grev('tab', it_index)">{{t.label}}<span class="cnt" data-if="t.count != ''">{{t.count}}</span></div></div>
  <div id="grp" data-class-list="tab == 1 || tab == 2">
    <div class="pcap empty" data-if="loading">Loading...</div>
    <!-- About -->
    <div class="gset" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; settings.size > 0">
      <div class="gsec">You in this group</div>
      <div class="grow" data-for="s : settings" data-class-click="s.kind != 0 &amp;&amp; s.kind != 5" data-event-click="grev('set', it_index)">
        <span>{{s.label}}</span>
        <div class="rt">
          <div class="cpb wmenukeep" data-if="s.kind == 0" data-event-mousedown="grev('title', it_index)"><span>{{s.value}}</span><div class="cchev"></div></div>
          <div class="cpb wmenukeep" data-if="s.kind == 3 &amp;&amp; s.on" data-event-mousedown="grev('snooze', it_index)"><span>{{s.value}}</span><div class="cchev"></div></div>
          <span class="lnk" data-if="s.kind == 5 &amp;&amp; s.swatch != 'none'" data-event-click="grev('colourClear')">Clear</span>
          <div class="swatch" data-if="s.kind == 5" data-class-unset="s.swatch == 'none'" data-style-background-color="s.swatch == 'none' ? 'transparent' : s.swatch" title="For members wearing this group's tag" data-event-click="grev('colour')"></div>
          <div class="toggle" data-if="s.kind != 0 &amp;&amp; s.kind != 5" data-class-on="s.on"><div class="knob"></div></div>
        </div>
      </div>
    </div>
    <div class="gsec" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; settings.size > 0">Charter</div>
    <div class="bio seltext" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; charter != ''" data-rml="charter" data-event-click="grev('charter')"></div>
    <div class="pcap empty" data-if="tab == 0 &amp;&amp; !loading &amp;&amp; charter == ''">{{charterEmpty}}</div>
    <div class="facts" data-if="tab == 0 &amp;&amp; !loading"><div class="fact" data-for="f : facts"><span class="k">{{f.label}}</span><span>{{f.value}}</span></div></div>
    <!-- Members -->
    <div class="gtools" data-if="tab == 1"><div class="field wsearch"><div class="sico"></div><input id="msearch" class="bare" type="text" data-value="mSearch" placeholder="Find a member"/><div class="fclr" title="Clear search" data-if="mSearch != ''"><div class="x"></div></div></div><div class="nbtn accent" data-if="canInvite" data-event-click="grev('invite')">Invite</div></div>
    <div class="fchips" data-if="tab == 1"><div class="fchip" data-for="f : mFilters" data-class-on="f.on" data-event-click="grev('mFilter', it_index)">{{f.label}}</div></div>
    <div id="mlist" autoscroll data-if="tab == 1" data-event-mousescroll="grev('mScroll', ev.wheel_delta_y)">
      <div class="mrow" data-for="r : members" data-if="r.used" data-class-selected="r.selected" data-style-top="r.top + 'dp'"
           data-event-mousedown="grev('mPress', it_index, r.id)" data-event-dblclick="grev('mOpen', it_index, r.id)">
        <div class="av"><span data-if="!r.picOn">{{r.initials}}</span><div class="img" data-if="r.picOn" data-style-decorator="r.pic"></div><div class="pdot" data-if="r.online"></div></div>
        <div class="mn"><span class="t">{{r.name}}</span><span class="s">{{r.sub}}</span></div>
        <span class="w">{{r.when}}</span>
      </div>
      <div class="vbar" data-if="mThumbH > 0"><div class="vthumb" data-style-top="mThumbTop + '%'" data-style-height="mThumbH + '%'"></div></div>
      <div class="pcap empty" data-if="mCount == 0">{{mEmpty}}</div>
    </div>
    <!-- Roles: the roles down the left (a press chooses, a right press its menu), then New role, then Banned -->
    <div class="rlay" data-if="tab == 2 &amp;&amp; !loading">
      <div class="rlist">
        <div class="rrole" data-for="r : roles" data-class-selected="r.selected" data-event-mousedown="grev('role', it_index)"><span class="t">{{r.name}}</span><div class="chg" data-if="r.changed"></div><span class="c">{{r.count}}</span></div>
        <div class="rrole add" data-if="newRoleOn" data-event-click="grev('newRole')"><div class="plus"></div><span class="t">New role</span></div>
        <div class="rsep"></div>
        <div class="rrole" data-class-selected="rView == 2" data-event-click="grev('banned')"><span class="t">Banned</span><span class="c">{{bCount}}</span></div>
      </div>
      <div class="pcap empty" data-if="tab == 2 &amp;&amp; rView == 0">{{rLoading ? 'Loading roles...' : 'Choose a role.'}}</div>
      <!-- a role: its words, who has it, what it can do; edits wait for Save -->
      <div class="red" data-if="tab == 2 &amp;&amp; rView == 1">
        <div class="frow"><span class="fl">Name</span><div class="field" data-class-ro="!rNameOn"><input id="rname" class="bare" type="text" maxlength="20" data-value="rName" data-attrif-disabled="!rNameOn"/></div></div>
        <div class="frow"><span class="fl">Title</span><div class="field" data-class-ro="!rTitleOn"><input id="rtitle" class="bare" type="text" maxlength="20" data-value="rTitle" data-attrif-disabled="!rTitleOn"/></div></div>
        <div class="frow top"><span class="fl">About</span><div class="field ta" data-class-ro="!rAboutOn"><textarea id="rabout" class="bare" maxlength="295" data-value="rAbout" data-attrif-disabled="!rAboutOn"></textarea></div></div>
        <div class="rvis" data-class-off="!rVisibleOn" tip="Shown in the members list" tipw="Whether people outside this role can see who has it in the members list." data-event-click="grev('rVisible')"><span>Shown in the members list</span><div class="toggle" data-class-on="rVisible"><div class="knob"></div></div></div>
        <div class="rhead" data-if="rMemCount != ''"><span>Members</span><span class="cnt">{{rMemCount}}</span><div class="spacer"></div><div id="radd" class="nbtn wmenukeep" data-if="rAddOn" data-event-mousedown="grev('rAdd')">Add</div></div>
        <div class="mchips" data-if="rMemCount != ''"><div class="mchip" data-for="c : rMembers" data-class-nox="!c.x"><span>{{c.name}}</span><div class="cx" data-if="c.x" title="Take out of this role" data-event-click="grev('chipX', it_index)"><div class="x"></div></div></div><span class="mmore" data-if="rMore != ''" data-event-click="grev('rMore')">{{rMore}}</span></div>
        <div class="rhead"><span>Abilities</span><span class="cnt">{{rAbCount}}</span><div class="spacer"></div><div class="field wsearch" data-if="rLock == ''"><div class="sico"></div><input id="rabsearch" class="bare" type="text" data-value="rAbSearch" placeholder="Find an ability"/></div></div>
        <div class="lockl" data-if="rLock != ''"><div class="lk"></div><span>{{rLock}}</span></div>
        <div class="abl">
          <div data-for="a : abilities">
            <div class="abg" data-if="a.group" data-class-open="a.open" data-event-click="grev('ab', it_index)"><div class="abcv"></div><span>{{a.label}}</span><span class="cnt">{{a.count}}</span></div>
            <div class="abr" data-if="!a.group" data-class-off="!a.enabled" data-attr-tip="a.label" data-attr-tipw="a.tip" data-event-click="grev('ab', it_index)"><span class="t">{{a.label}}</span><div class="toggle" data-class-on="a.on"><div class="knob"></div></div></div>
          </div>
        </div>
        <div class="rfoot" data-if="rChanged"><span class="pcap">{{rFoot}}</span><div class="nbtn" data-event-click="grev('rDiscard')">Discard</div><div class="nbtn accent" data-event-click="grev('rSave')">Save</div></div>
      </div>
      <!-- Banned: newest first; a right press: Profile, Unban -->
      <div class="red" data-if="tab == 2 &amp;&amp; rView == 2">
        <div class="gtools"><div class="field wsearch"><div class="sico"></div><input id="bsearch" class="bare" type="text" data-value="bSearch" placeholder="Find a banned resident"/></div><div class="nbtn accent" data-class-off="!canBanOn" data-event-click="grev('banPeople')">Ban people</div></div>
        <div class="banl">
          <div class="brow" data-for="b : bans" data-class-selected="b.selected" data-event-mousedown="grev('ban', it_index)" data-event-dblclick="grev('banOpen', it_index)"><div class="av">{{b.initials}}</div><span class="t">{{b.name}}</span><span class="w">{{b.when}}</span></div>
          <div class="pcap empty" data-if="bans.size == 0">{{bSearch == '' ? 'No one is banned.' : 'No one matches.'}}</div>
        </div>
        <span class="bcap">{{bCap}} Right-click: Profile, Unban</span>
      </div>
    </div>
    <!-- Notices -->
    <div class="gtools" data-if="tab == 3"><div class="field wsearch"><div class="sico"></div><input id="nsearch" class="bare" type="text" data-value="nSearch" placeholder="Search notices"/><div class="fclr" title="Clear search" data-if="nSearch != ''"><div class="x"></div></div></div><div class="nbtn accent" data-if="canSend &amp;&amp; !composing" data-event-click="grev('newNotice')">New notice</div></div>
    <div class="compose" data-if="tab == 3 &amp;&amp; composing">
      <div class="field area"><input id="csubject" class="bare" type="text" data-value="cSubject" data-event-change="grev('cEdit')" placeholder="Subject"/></div>
      <div class="field area body"><textarea id="cbody" class="bare" data-value="cBody" placeholder="Message"></textarea></div>
      <div class="drop" data-class-has="cAttach != ''"><div class="achip" data-if="cAttach != ''"><div class="clip"></div><span>{{cAttach}}</span></div><span data-if="cAttach == ''">{{cHint}}</span><span class="lnk" data-if="cAttach != ''" data-event-click="grev('cAttachClear')">Remove</span></div>
      <div class="acts"><div class="nbtn" data-event-click="grev('cCancel')">Cancel</div><div class="nbtn accent" data-class-off="!sendOn" data-event-click="grev('cSend')">Send</div></div>
    </div>
    <div class="ncard" data-if="tab == 3" data-for="n : notices" data-class-open="n.open" data-event-click="grev('notice', it_index)">
      <span class="h">{{n.subject}}</span>
      <span class="pcap">{{n.from}} &#183; {{n.when}}</span>
      <span class="pcap" data-if="n.open &amp;&amp; n.loading">Loading...</span>
      <div class="b" data-if="n.open &amp;&amp; !n.loading">{{n.body}}</div>
      <div class="achip" data-if="n.attachment != ''" data-class-off="!n.attachOn" data-event-click="grev('attach', it_index)"><div class="clip"></div><span>{{n.attachment}}</span></div>
    </div>
    <div class="pcap empty" data-if="tab == 3 &amp;&amp; nLoading">Loading...</div>
    <div class="pcap empty" data-if="tab == 3 &amp;&amp; !nLoading &amp;&amp; notices.size == 0">{{nEmpty}}</div>
    <div class="rhead" data-if="tab == 4"><span>Land</span><span class="cnt">{{lCount}}</span></div>
    <div class="pcap empty" data-if="tab == 4 &amp;&amp; lLoading">Loading...</div>
    <div class="pcap empty" data-if="tab == 4 &amp;&amp; !lLoading &amp;&amp; parcels.size == 0">The group owns no land.</div>
    <div class="plrow" data-for="p : parcels" data-if="tab == 4" data-class-selected="p.selected" data-event-mousedown="grev('parcel', it_index)" data-event-dblclick="grev('parcelMap', it_index)">
      <div class="plpin"></div><div class="pln"><span class="t">{{p.name}}</span><span class="s">{{p.sub}}</span></div><span class="plarea">{{p.area}}</span>
    </div>
    <div class="bcap" data-if="tab == 4 &amp;&amp; parcels.size > 0">Double-click a parcel to see it on the map. Right-click: Show on map, Copy link.</div>
    <div class="lfacts" data-if="tab == 4 &amp;&amp; lTotals">
      <div class="lf"><span class="lk">Land in use</span><span class="v">{{lInUse}}</span></div>
      <div class="lf"><span class="lk">Given by members</span><span class="v">{{lGiven}}</span></div>
      <div class="lf" data-class-over="lOver"><span class="lk">Still free</span><span class="v">{{lFree}}</span></div>
    </div>
    <div class="warnl" data-if="tab == 4 &amp;&amp; lOver"><ic name="warn"/><span>The group uses more land than its members give. Give more below, or ask an owner.</span></div>
    <div class="lgive" data-if="tab == 4 &amp;&amp; cGiveOn"><span class="lk">You give</span><div class="field"><input id="cgive" class="bare" type="text" maxlength="12" data-value="cGive" data-event-blur="grev('cGive')" data-event-keydown="grev('cKey')"/></div><span class="u">m&#178;</span><span class="pcap">{{giveHint}}</span></div>
    <div class="gerr" data-if="tab == 4 &amp;&amp; cError != ''">{{cError}}</div>
    <div class="rhead" data-if="tab == 4" style="margin-top: 8dp;"><span>Group L$</span><div class="spacer"></div>
      <div class="wk"><div class="wb" title="Earlier" data-class-off="!wEarlier" data-event-click="grev('wEarlier')"><div class="cv"></div></div><span>{{week}}</span><div class="wb later" title="Later" data-class-off="!wLater" data-event-click="grev('wLater')"><div class="cv"></div></div></div>
    </div>
    <div class="fchips" data-if="tab == 4"><div class="fchip" data-class-on="report == 0" data-event-click="grev('report', 0)">Planning</div><div class="fchip" data-class-on="report == 1" data-event-click="grev('report', 1)">Details</div><div class="fchip" data-class-on="report == 2" data-event-click="grev('report', 2)">Sales</div></div>
    <div class="pcap empty" data-if="tab == 4 &amp;&amp; moneyLoading">Loading...</div>
    <div class="money" data-if="tab == 4 &amp;&amp; !moneyLoading" data-class-wide="report == 2">
      <div class="mline" data-for="l : moneyLines" data-class-gap="l.gap" data-class-total="l.total"><span class="d" data-if="l.day != ''">{{l.day}}</span><span class="t">{{l.label}}</span><span class="a">{{l.amount}}</span></div>
    </div>
    <div class="bcap" data-if="tab == 4 &amp;&amp; !moneyLoading &amp;&amp; mNote != ''">{{mNote}}</div>
    <div class="pcap empty" data-if="tab == 5 &amp;&amp; xLoading">Loading...</div>
    <div class="xrow" data-for="x : exps" data-if="tab == 5" data-class-selected="x.selected" data-event-mousedown="grev('exp', it_index)" data-event-click="grev('expOpen', it_index)">
      <div class="xic">{{x.initial}}</div><div class="pln"><span class="t">{{x.name}}</span><span class="s" data-if="x.about != ''">{{x.about}}</span></div><span class="xrate" data-if="x.rating != ''">{{x.rating}}</span>
    </div>
    <div class="bcap" data-if="tab == 5 &amp;&amp; !xLoading &amp;&amp; exps.size > 0">The experiences this group owns. Click one for its profile. Right-click: Profile, Copy link.</div>
    <div class="pcap empty" data-if="tab == 5 &amp;&amp; !xLoading &amp;&amp; exps.size == 0">This group has no experiences.</div>
    <div class="bcap" data-if="tab == 5 &amp;&amp; !xLoading &amp;&amp; exps.size == 0">A group gets one when an owner makes an experience and gives it to the group.</div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIGroupDocs
