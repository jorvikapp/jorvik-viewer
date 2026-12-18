// #703 About this place's document (boards 27, 27b, 27c, 27d): data model "land" (ssnewuilandview.h), controller
// ssnewuiland.cpp. The top is Profile's anatomy: the place's snapshot a 128 x 84 dp rounded rectangle (never round), the
// name at the display size, the region, the land's type and its area, the owner (and group) as links, the chips, then the
// actions (22 dp, 4 apart, Buy land filled, the more button at the right). Six tabs under it, the line edge to edge, and
// the tab's page: rows 28 dp (a switch or a choice at the right, a lock's reason in a muted note after the words), facts
// in two columns (the label 110 dp, muted), section heads 26 dp, a visitor's tick-and-cross sentences 26 dp. The top
// shows on About, and on the other tabs only to someone who changes nothing there (27b). Sizes in dp, colours the kit's.
#pragma once

namespace SSNewUILandDocs
{
inline constexpr const char* kLandRml = R"rml(<rml><head><title>land</title><style>
#lbody { padding: 8dp 10dp 10dp 10dp; gap: 6dp; }
/* the top */
.abh { display: flex; flex-direction: row; align-items: center; gap: 14dp; flex: 0 0 auto; margin-top: 2dp; }
.snap { position: relative; width: 128dp; height: 84dp; flex: 0 0 128dp; border-radius: 12dp; background-color: $selected; }
.snap .img { position: absolute; left: 0; top: 0; width: 128dp; height: 84dp; border-radius: 12dp; }
.snap .ph { position: absolute; left: 52dp; top: 30dp; width: 24dp; height: 24dp; decorator: llimage(NewUI_Place_Icon solid); image-color: $muted; }
.abn { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-width: 0; }
.pnm { display: block; height: 26dp; line-height: 26dp; font-size: $fontDisplay; font-weight: $weightStrong; color: $text;
       white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pcap { display: block; line-height: 16dp; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.who { color: $accent; font-weight: $weightStrong; cursor: pointer; }
.who:hover { text-decoration: underline; }
.gchips { display: flex; flex-direction: row; flex-wrap: wrap; gap: 4dp; flex: 0 0 auto; margin-top: 3dp; }
.gchip { display: block; height: 20dp; line-height: 18dp; box-sizing: border-box; padding: 0 8dp; border: 1dp $border; border-radius: 6dp;
         background-color: $chip; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.gchip.me { color: $text; border-color: $borderStrong; background-color: $selected; }
.gca { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 22dp; height: 22dp; }
.gca .nbtn { padding: 0 10dp; }
.gca .nbtn.off { opacity: 0.45; cursor: default; }
.gca .spacer { flex: 1 1 0; }
/* the tabs: across the window, the line under them edge to edge */
#lbody .tabs { margin: 0 -10dp; padding: 0 10dp 0 4dp; height: 32dp; gap: 2dp; flex: 0 0 32dp; }
#lbody .tab { height: 28dp; line-height: 26dp; margin-top: 4dp; padding: 0 10dp; tab-index: none; white-space: nowrap; max-width: none; }
#lbody .tab.on { font-weight: $weightStrong; }
#lbody .tab:focus { background-color: transparent; }
/* the tab's page */
#lp { display: flex; flex-direction: column; gap: 4dp; flex: 1 1 0; min-height: 0; padding: 2dp 4dp 0 4dp; overflow-y: auto; }
#lp scrollbarvertical { width: 4dp; background-color: transparent; }
#lp scrollbarvertical slidertrack { width: 4dp; }
#lp scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.empty { display: block; flex: 0 0 auto; padding: 8dp 0; }
.bio { display: block; line-height: 20dp; white-space: pre-line; word-break: break-word; color: $text; flex: 0 0 auto; margin: 2dp 0 4dp 0; }
.facts { display: flex; flex-direction: column; gap: 2dp; flex: 0 0 auto; }
.fact { display: flex; flex-direction: row; gap: 10dp; line-height: 20dp; }
.fact .k { flex: 0 0 110dp; width: 110dp; color: $muted; }
.fact .v { flex: 1 1 0; min-width: 0; word-break: break-word; }
.sh { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 26dp; height: 26dp; margin-top: 6dp;
      font-weight: $weightStrong; color: $text; }
.sh .cnt { font-weight: normal; color: $muted; }
.sh .spacer { flex: 1 1 0; }
.sh .nbtn, .pcr .nbtn, .frow .nbtn { height: 22dp; line-height: 20dp; min-width: 0; padding: 0 8dp; font-weight: normal; }
.cov { display: block; flex: 0 0 auto; margin-top: 2dp; color: $muted; line-height: 20dp; white-space: pre-line; word-break: break-word; }
.cov.text { color: $text; }
/* an editor's fields */
.frow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 auto; }
.frow.top { align-items: flex-start; }
.frow .fl { flex: 0 0 64dp; width: 64dp; color: $muted; }
.frow.top .fl { padding-top: 5dp; }
.frow .field { flex: 1 1 0; height: 26dp; padding: 0 8dp; line-height: 24dp; }
.frow .field.ta { height: 44dp; padding: 3dp 8dp; line-height: 18dp; }
.frow .field.ro { background-color: transparent; }
.frow .field.ro input, .frow .field.ro textarea { color: $muted; }
.gsel { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* a row: its words (a muted note after them), its control at the right */
.pcr { display: flex; flex-direction: row; align-items: center; justify-content: space-between; gap: 10dp; flex: 0 0 28dp; height: 28dp; }
.pcr .t { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.pcr.click { cursor: pointer; }
.pcr.dis { color: $muted; cursor: default; }
.pcr.dis .toggle { opacity: 0.45; cursor: default; }
.anote { font-size: $fontCaption; color: $muted; margin-left: 6dp; font-weight: normal; }
.lk { display: inline-block; width: 11dp; height: 11dp; margin-right: 3dp; decorator: llimage(NewUI_Lock_Icon solid); image-color: $muted; }
.seg3 { display: flex; flex-direction: row; gap: 2dp; flex: 0 0 auto; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.sg { height: 20dp; line-height: 20dp; padding: 0 9dp; border-radius: 5dp; color: $muted; font-size: $fontCaption; white-space: nowrap; cursor: pointer; }
.sg:hover { background-color: $hover; color: $text; }
.sg.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
.seg3.off .sg { cursor: default; }
.seg3.off .sg:hover { background-color: transparent; color: $muted; }
.seg3.off .sg.on:hover { background-color: $selected; color: $text; }
.seg3.off { opacity: 0.6; }
.dd { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; height: 24dp; min-width: 150dp; box-sizing: border-box;
      padding: 0 6dp 0 9dp; border: 1dp $border; border-radius: 6dp; background-color: $field; font-size: $fontCaption; color: $text; cursor: pointer; }
.dd:hover { border-color: $borderStrong; }
.dd .t { flex: 1 1 0; white-space: nowrap; }
.dd .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.dd.off { opacity: 0.6; cursor: default; }
.thumb { width: 44dp; height: 30dp; flex: 0 0 44dp; border-radius: 6dp; background-color: $selected; cursor: pointer; }
.thumb.off { cursor: default; }
/* what a visitor may do: a tick or a cross and a sentence */
.canr { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 26dp; height: 26dp; color: $text; }
.canr .yes { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $ok; }
.canr .no { width: 12dp; height: 12dp; flex: 0 0 12dp; margin: 0 1dp; decorator: llimage(NewUI_Close_Icon solid); image-color: $muted; }
.capl { display: block; flex: 0 0 auto; margin-top: 4dp; line-height: 16dp; font-size: $fontCaption; color: $muted; }
.lockl { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; min-height: 22dp; color: $muted; font-size: $fontCaption; }
.lockl .lk { width: 12dp; height: 12dp; flex: 0 0 12dp; margin: 0; }
/* Access: the passes' row, a field with its unit; the lists (an initials disc, the name, the time at the right) */
.pcr .pf { display: flex; flex-direction: row; align-items: center; gap: 3dp; flex: 0 0 auto; height: 24dp; padding: 0 7dp; box-sizing: border-box;
           border: 1dp $border; border-radius: 6dp; background-color: $field; font-size: $fontCaption; color: $muted; }
.pcr .pf input { width: 34dp; height: 22dp; line-height: 22dp; font-size: $fontCaption; color: $text; text-align: right; }
.pcr .pf.off { opacity: 0.6; }
.seg2 { display: flex; flex-direction: row; gap: 2dp; flex: 0 0 auto; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.seg2.off { opacity: 0.6; }
.seg2.off .sg { cursor: default; }
.lrow { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 34dp; height: 34dp; padding: 0 6dp; border-radius: $radiusControl; cursor: pointer; }
.lrow:hover { background-color: $hover; }
.lrow.sel { background-color: $selected; }
.lrow .av { width: 24dp; height: 24dp; flex: 0 0 24dp; border-radius: 12dp; background-color: $chip; color: $text; font-size: 10dp;
            font-weight: $weightStrong; text-align: center; line-height: 24dp; }
.lrow .nm { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.lrow.sel .nm { font-weight: $weightStrong; }
.lrow .wh { flex: 0 0 auto; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.lrow .wh.bad { color: $bad; }
.err { display: block; flex: 0 0 auto; line-height: 16dp; font-size: $fontCaption; color: $bad; }
/* Objects: the land impact bar, the counts with Show and Return..., the owners */
.bar { position: relative; flex: 0 0 6dp; height: 6dp; border-radius: 3dp; background-color: $switchOff; margin: 4dp 0 2dp 0; }
.bar .fill { position: absolute; left: 0; top: 0; height: 6dp; border-radius: 3dp; background-color: $accent; }
.orow { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 28dp; height: 28dp; }
.orow .k { flex: 0 0 150dp; width: 150dp; color: $muted; }
.orow .n { flex: 0 0 50dp; width: 50dp; text-align: right; margin-right: 14dp; }
.orow .nbtn { height: 22dp; line-height: 20dp; min-width: 0; padding: 0 8dp; }
.orow .nbtn.off { opacity: 0.45; cursor: default; }
.pcr .cf { flex: 0 0 auto; display: flex; flex-direction: row; align-items: center; gap: 6dp; font-size: $fontCaption; color: $muted; }
.pcr .cf .field { width: 54dp; height: 24dp; padding: 0 6dp; line-height: 22dp; }
.pcr .cf input { text-align: right; }
.rfb { display: flex; align-items: center; justify-content: center; width: 22dp; height: 22dp; flex: 0 0 22dp; border-radius: $radiusControl; cursor: pointer; }
.rfb .ic { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Reset_Icon solid); image-color: $muted; }
.rfb:hover { background-color: $hover; }
.rfb:hover .ic { image-color: $text; }
.rfb.off { opacity: 0.45; cursor: default; }
/* Sound & media: the kind's MIME type beside it, the texture's thumbnail */
.mimet { flex: 0 0 auto; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.frow .spacer { flex: 1 1 0; }
.frow .field.url input { color: $text; } /* (read only, but the address reads as the board draws it) */
.frow .dd { height: 26dp; font-size: $fontBody; min-width: 150dp; }
.frow .thumb { position: relative; }
.frow .thumb .img { position: absolute; left: 0; top: 0; width: 44dp; height: 30dp; border-radius: 6dp; }
/* Environment: the swatch, the name and its summary; the sliders (a label and its unit, the value at the right) */
.envh { display: flex; flex-direction: row; align-items: center; gap: 12dp; flex: 0 0 auto; }
.envh .sky { width: 56dp; height: 40dp; flex: 0 0 56dp; border-radius: 8dp; decorator: linear-gradient(180deg, #f2a6a0, #b27fb4 55%, #6a5c9a); }
.envh .sky.region { decorator: linear-gradient(180deg, #8fb6e0, #5f86b8); }
.envh .envn { display: block; line-height: 20dp; font-weight: $weightStrong; color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.envb { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 24dp; height: 24dp; }
.envb .spacer { flex: 1 1 0; }
.envb .nbtn { height: 24dp; line-height: 22dp; min-width: 0; padding: 0 10dp; }
.slr { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 28dp; height: 28dp; }
.slr.dis { color: $muted; }
.slr .slk { flex: 0 0 120dp; width: 120dp; white-space: nowrap; }
.slr input.range { flex: 1 1 0; width: auto; margin: 0 8dp; }
.slr input.range sliderprogress { background-color: $borderStrong; }
.slr .slv { flex: 0 0 44dp; width: 44dp; text-align: right; }
.pcr .tv { flex: 0 0 auto; white-space: nowrap; }
</style></head><body><div data-model="land" class="wframe">
<whead/>
<div id="lbody" class="wbody" data-event-mousedown="lev('body')">
  <div class="abh" data-if="headOn">
    <div class="snap"><div class="ph" data-if="!snapOn"></div><div class="img" data-if="snapOn" data-style-decorator="snap"></div></div>
    <div class="abn">
      <div class="pnm seltext">{{name}}</div>
      <div class="pcap seltext">{{sub}}</div>
      <div class="pcap"><span>{{ownPre}}</span><span id="lowner" class="who" data-if="ownWho != ''" data-event-click="lev('owner')">{{ownWho}}</span><span data-if="ownGroup != ''"> &#183; Group </span><span id="lgroup" class="who" data-if="ownGroup != ''" data-event-click="lev('group')">{{ownGroup}}</span><span>{{ownPost}}</span></div>
      <div class="gchips"><div class="gchip" data-for="c : chips" data-class-me="c.me">{{c.label}}</div></div>
    </div>
  </div>
  <div class="gca" data-if="headOn"><div class="nbtn" data-for="a : face" data-class-accent="a.accent" data-class-off="!a.on" data-attr-title="a.tip" data-event-click="lev('act', it_index)">{{a.label}}</div><div class="spacer"></div><div id="lmore" class="nib wmenukeep" title="More" data-event-mousedown="lev('more')"><div class="nmoreic"></div></div></div>
  <div class="tabs"><div class="tab" data-for="t : tabs" data-class-on="it_index == tab" data-event-click="lev('tab', it_index)">{{t.label}}</div></div>
  <div id="lp">
    <div class="pcap empty" data-if="loading">Loading...</div>
    <div class="pcap empty" data-if="!loading &amp;&amp; none">No land is selected. Choose a parcel, or stand on one, and open About this place again.</div>
    <!-- About: a visitor's -->
    <div class="bio seltext" data-if="tab == 0 &amp;&amp; !none &amp;&amp; !editor &amp;&amp; desc != ''" data-rml="desc"></div>
    <div class="pcap empty" data-if="tab == 0 &amp;&amp; !none &amp;&amp; !editor &amp;&amp; desc == ''">{{descEmpty}}</div>
    <!-- About: an editor's fields (sent when you leave them) -->
    <div class="frow" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor"><span class="fl">Name</span><div class="field" data-class-ro="!identityOn"><input id="lname" class="bare" type="text" maxlength="63" data-value="fName" data-attrif-disabled="!identityOn" data-event-blur="lev('fName')"/></div></div>
    <div class="frow top" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor"><span class="fl">About</span><div class="field ta" data-class-ro="!identityOn"><textarea id="ldesc" class="bare" maxlength="255" data-value="fDesc" data-attrif-disabled="!identityOn" data-event-blur="lev('fDesc')"></textarea></div></div>
    <div class="frow" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor"><span class="fl">Group</span><span class="gsel">{{groupName}}</span><div id="lgrp" class="nbtn wmenukeep" data-if="groupOn" data-event-mousedown="lev('pickGroup')">Change&#8230;</div></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor" data-for="s : aboutSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <div class="facts" data-if="tab == 0 &amp;&amp; !none"><div class="fact" data-for="f : facts"><span class="k">{{f.label}}</span><span class="v seltext" data-class-who="f.link" data-event-click="lev('fact', it_index)">{{f.value}}</span></div></div>
    <!-- About: the search listing (an editor's) -->
    <div class="sh" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor"><span>In search</span></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor" data-for="s : searchSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <div class="pcr" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor" data-class-dis="!categoryOn"><span class="t">Category</span><div id="lcat" class="dd wmenukeep" data-class-off="!categoryOn" data-event-mousedown="lev('pickCategory')"><span class="t">{{category}}</span><div class="cv"></div></div></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor" data-for="s : ratingSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <div class="pcr" data-if="tab == 0 &amp;&amp; !none &amp;&amp; editor" data-class-dis="!snapEdit"><span class="t">Snapshot<span class="anote" data-if="snapEdit">click to change</span></span><div class="thumb" data-class-off="!snapEdit" data-event-click="lev('snapshot')"><div class="img" data-if="snapOn" data-style-decorator="snap" style="width: 44dp; height: 30dp; border-radius: 6dp;"></div></div></div>
    <!-- About: the estate's rules (the covenant); an editor reads them on asking -->
    <div class="sh" data-if="tab == 0 &amp;&amp; !none"><span>The estate&#8217;s rules</span><div class="spacer"></div><div class="nbtn" data-if="editor" data-event-click="lev('rules')">{{rulesOpen ? 'Hide them' : 'Read them'}}</div></div>
    <div class="facts" data-if="tab == 0 &amp;&amp; !none &amp;&amp; (!editor || rulesOpen)"><div class="fact" data-for="f : estate"><span class="k">{{f.label}}</span><span class="v seltext">{{f.value}}</span></div></div>
    <div class="cov seltext" data-if="tab == 0 &amp;&amp; !none &amp;&amp; (!editor || rulesOpen)" data-class-text="covText">{{covenant}}</div>
    <!-- Permissions: the owner's choices -->
    <div class="sh" data-if="tab == 1 &amp;&amp; !none &amp;&amp; canPerm"><span>Others may</span></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 1 &amp;&amp; !none &amp;&amp; canPerm" data-for="s : segs" data-class-dis="!s.enabled"><span class="t">{{s.label}}</span><div class="seg3" data-class-off="!s.enabled"><div class="sg" data-class-on="s.value == 0" data-event-click="lev('seg', s.which, 0)">Nobody</div><div class="sg" data-class-on="s.value == 1" data-event-click="lev('seg', s.which, 1)">Group</div><div class="sg" data-class-on="s.value == 2" data-event-click="lev('seg', s.which, 2)">Everyone</div></div></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 1 &amp;&amp; !none &amp;&amp; canPerm" data-for="s : permSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <!-- Permissions: what a visitor may do here -->
    <div class="sh" data-if="tab == 1 &amp;&amp; !none &amp;&amp; !canPerm"><span>Here you may</span></div>
    <div class="canr" data-if="tab == 1 &amp;&amp; !none &amp;&amp; !canPerm" data-for="c : cans"><div data-class-yes="c.yes" data-class-no="!c.yes"></div><span>{{c.text}}</span></div>
    <span class="capl" data-if="tab == 1 &amp;&amp; !none &amp;&amp; !canPerm">{{teleport}}</span>
    <!-- Access (board 27c): who may come in, passes, where teleports land, the lists, experiences -->
    <div class="lockl" data-if="tab == 2 &amp;&amp; !none &amp;&amp; lockLine != ''"><div class="lk"></div><span>{{lockLine}}</span></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 2 &amp;&amp; !none" data-for="s : accSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <span class="capl" data-if="tab == 2 &amp;&amp; !none &amp;&amp; accCaption != ''">{{accCaption}}</span>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 2 &amp;&amp; !none" data-for="s : accMore" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <div class="pcr" data-attr-tip="passSw.label" data-attr-tipw="passSw.tip" data-if="tab == 2 &amp;&amp; !none &amp;&amp; passOn" data-class-dis="!passSw.enabled"><span class="t">{{passSw.label}}</span><div class="seg2" data-if="passSw.on" data-class-off="!passGroupOn"><div class="sg" data-class-on="passTo == 0" data-event-click="lev('passTo', 0)">To anyone</div><div class="sg" data-class-on="passTo == 1" data-event-click="lev('passTo', 1)">To the group</div></div><div class="pf" data-if="passSw.on" data-class-off="!passEdit"><span>L$</span><input id="lprice" class="bare" type="text" maxlength="4" data-value="fPrice" data-attrif-disabled="!passEdit" data-event-blur="lev('fPrice')"/></div><div class="pf" data-if="passSw.on" data-class-off="!passEdit"><input id="lhours" class="bare" type="text" maxlength="5" data-value="fHours" data-attrif-disabled="!passEdit" data-event-blur="lev('fHours')"/><span>{{passUnit}}</span></div><div class="toggle" data-class-on="passSw.on" data-class-click="passSw.enabled" data-event-click="lev('tog', passSw.kind)"><div class="knob"></div></div></div>
    <div class="pcr" data-attr-tip="landing.label" data-attr-tipw="landing.tip" data-if="tab == 2 &amp;&amp; !none" data-class-dis="!landing.enabled"><span class="t">{{landing.label}}</span><div class="seg3" data-class-off="!landing.enabled"><div class="sg" data-class-on="landing.value == 0" data-event-click="lev('seg', 3, 0)">Blocked</div><div class="sg" data-class-on="landing.value == 1" data-event-click="lev('seg', 3, 1)">At the landing point</div><div class="sg" data-class-on="landing.value == 2" data-event-click="lev('seg', 3, 2)">Anywhere</div></div></div>
    <div class="pcr" tip="Landing point" tipw="The spot teleports arrive at when Teleports land is At the landing point." data-if="tab == 2 &amp;&amp; !none" data-class-dis="!landEdit"><span class="t">Landing point<span class="anote">{{landPoint}}</span></span><div class="nbtn" data-if="landEdit" data-event-click="lev('setLanding')">Set where I stand</div><div class="nbtn" data-if="landEdit" data-event-click="lev('clearLanding')">Clear</div></div>
    <span class="err" data-if="tab == 2 &amp;&amp; !none &amp;&amp; accessErr != ''">{{accessErr}}</span>
    <div class="sh" data-if="tab == 2 &amp;&amp; !none"><span>Always allowed</span><span class="cnt">{{allowedHead}}</span><span class="anote" data-if="allowedNote != ''"><span class="lk"></span>{{allowedNote}}</span><div class="spacer"></div><div id="laddallow" class="nbtn" data-if="allowAdd" data-event-click="lev('addAllowed')">Add&#8230;</div></div>
    <div class="lrow" data-if="tab == 2 &amp;&amp; !none" data-for="r : allowed" data-class-sel="r.selected" data-event-mousedown="lev('allowedRow', it_index)"><div class="av">{{r.initials}}</div><span class="nm">{{r.name}}</span><span class="wh">{{r.when}}</span></div>
    <div class="sh" data-if="tab == 2 &amp;&amp; !none"><span>Banned</span><span class="cnt">{{bannedHead}}</span><div class="spacer"></div><div id="laddban" class="nbtn" data-if="banAdd" data-event-click="lev('addBanned')">Ban&#8230;</div></div>
    <div class="lrow" data-if="tab == 2 &amp;&amp; !none" data-for="r : banned" data-class-sel="r.selected" data-event-mousedown="lev('bannedRow', it_index)"><div class="av">{{r.initials}}</div><span class="nm">{{r.name}}</span><span class="wh">{{r.when}}</span></div>
    <div class="sh" data-if="tab == 2 &amp;&amp; !none"><span>Experiences</span><span class="cnt">{{expHead}}</span><div class="spacer"></div><div id="laddexp" class="nbtn wmenukeep" data-if="expAdd" data-event-mousedown="lev('addExp')">Add&#8230;</div></div>
    <div class="lrow" data-if="tab == 2 &amp;&amp; !none" data-for="r : exps" data-class-sel="r.selected" data-event-mousedown="lev('expRow', it_index)"><div class="av">{{r.initials}}</div><span class="nm">{{r.name}}</span><span class="wh" data-class-bad="r.bad">{{r.when}}</span></div>
    <span class="capl" data-if="tab == 2 &amp;&amp; !none &amp;&amp; exps.size == 0">No experiences are allowed or blocked here.</span>
    <!-- Objects (board 27c): the land impact, the counts with Show and Return..., auto return, the owners -->
    <div class="lockl" data-if="tab == 3 &amp;&amp; !none &amp;&amp; lockLine != ''"><div class="lk"></div><span>{{lockLine}}</span></div>
    <div class="sh" data-if="tab == 3 &amp;&amp; !none"><span>Land impact</span></div>
    <div class="bar" data-if="tab == 3 &amp;&amp; !none"><div class="fill" data-style-width="impactW"></div></div>
    <div class="facts" data-if="tab == 3 &amp;&amp; !none"><div class="fact" data-for="f : impact"><span class="k">{{f.label}}</span><span class="v">{{f.value}}</span></div></div>
    <div class="orow" data-if="tab == 3 &amp;&amp; !none" data-for="o : objRows"><span class="k">{{o.label}}</span><span class="n">{{o.count}}</span><div class="nbtn" data-if="ownersOn" data-class-off="!o.can" data-event-click="lev('show', it_index)">Show</div><div class="nbtn" data-if="ownersOn" data-class-off="!o.can" data-event-click="lev('ret', it_index)">Return&#8230;</div></div>
    <div class="orow" data-if="tab == 3 &amp;&amp; !none"><span class="k">Sat on or selected</span><span class="n">{{satCount}}</span></div>
    <div class="pcr" data-if="tab == 3 &amp;&amp; !none &amp;&amp; cleanOn"><span class="t">Send others&#8217; objects home after</span><div class="cf"><div class="field"><input id="lclean" class="bare" type="text" maxlength="6" data-value="fClean" data-event-blur="lev('fClean')"/></div><span>minutes (0: never)</span></div></div>
    <span class="err" data-if="tab == 3 &amp;&amp; !none &amp;&amp; objectsErr != ''">{{objectsErr}}</span>
    <div class="sh" data-if="tab == 3 &amp;&amp; !none"><span data-if="ownersOn">By owner</span><span class="cnt" data-if="ownersOn">{{ownersHead}}</span><div class="spacer"></div><div class="rfb" data-if="ownersOn" data-class-off="ownersBusy" title="Ask again" data-event-click="lev('ownersAgain')"><div class="ic"></div></div><div class="nbtn" data-class-off="!listOn" data-event-click="lev('listObjects')">List objects</div></div>
    <div class="lrow" data-if="tab == 3 &amp;&amp; !none &amp;&amp; ownersOn" data-for="r : owners" data-class-sel="r.selected" data-event-mousedown="lev('ownerRow', it_index)"><div class="av">{{r.initials}}</div><span class="nm">{{r.name}}</span><span class="wh">{{r.when}}</span></div>
    <span class="capl" data-if="tab == 3 &amp;&amp; !none &amp;&amp; ownersNote != ''">{{ownersNote}}</span>
    <!-- Sound & media (board 27d): the music, sounds, voice; the parcel's media (its address changed through Change...) -->
    <div class="lockl" data-if="tab == 4 &amp;&amp; !none &amp;&amp; lockLine != ''"><div class="lk"></div><span>{{lockLine}}</span></div>
    <div class="sh" data-if="tab == 4 &amp;&amp; !none"><span>Sound</span></div>
    <div class="frow" data-if="tab == 4 &amp;&amp; !none"><span class="fl">Music</span><div class="field" data-class-ro="!mediaEdit"><input id="lmusic" class="bare" type="text" maxlength="255" data-value="fMusic" data-attrif-disabled="!mediaEdit" data-event-blur="lev('fMusic')"/></div></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 4 &amp;&amp; !none" data-for="s : soundSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <div class="pcr" data-if="tab == 4 &amp;&amp; !none" data-class-dis="!avSeg.enabled"><span class="t">{{avSeg.label}}</span><div class="seg3" data-class-off="!avSeg.enabled"><div class="sg" data-class-on="avSeg.value == 0" data-event-click="lev('seg', 4, 0)">Nobody</div><div class="sg" data-class-on="avSeg.value == 1" data-event-click="lev('seg', 4, 1)">Group</div><div class="sg" data-class-on="avSeg.value == 2" data-event-click="lev('seg', 4, 2)">Everyone</div></div></div>
    <div class="sh" data-if="tab == 4 &amp;&amp; !none"><span>Voice</span></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 4 &amp;&amp; !none" data-for="s : voiceSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <div class="sh" data-if="tab == 4 &amp;&amp; !none"><span>Media</span></div>
    <div class="frow" data-if="tab == 4 &amp;&amp; !none"><span class="fl">Kind</span><div id="lkind" class="dd wmenukeep" data-class-off="!mediaEdit" data-event-mousedown="lev('pickKind')"><span class="t">{{mediaKind}}</span><div class="cv"></div></div><span class="mimet">{{mime}}</span></div>
    <div class="frow" data-if="tab == 4 &amp;&amp; !none"><span class="fl">Address</span><div class="field url"><input id="lmurl" class="bare" type="text" data-value="mediaUrl" disabled="disabled"/></div><div class="nbtn" data-if="mediaEdit" data-event-click="lev('mediaUrl')">Change&#8230;</div></div>
    <div class="frow" data-if="tab == 4 &amp;&amp; !none"><span class="fl">About</span><div class="field" data-class-ro="!mediaEdit"><input id="lmdesc" class="bare" type="text" maxlength="255" data-value="fMediaDesc" data-attrif-disabled="!mediaEdit" data-event-blur="lev('fMediaDesc')"/></div></div>
    <div class="frow" data-if="tab == 4 &amp;&amp; !none"><span class="fl">Shows on</span><div class="thumb" data-class-off="!mediaEdit" data-event-click="lev('mediaTexture')"><div class="img" data-if="thumbOn" data-style-decorator="thumb"></div></div><span class="anote">every face with this texture</span></div>
    <div class="pcr" data-attr-tip="s.label" data-attr-tipw="s.tip" data-if="tab == 4 &amp;&amp; !none" data-for="s : mediaSw" data-class-click="s.enabled" data-class-dis="!s.enabled" data-event-click="lev('tog', s.kind)"><span class="t">{{s.label}}<span class="anote" data-if="s.note != ''"><span class="lk" data-if="!s.enabled"></span>{{s.note}}</span></span><div class="toggle" data-class-on="s.on"><div class="knob"></div></div></div>
    <!-- Environment (board 27d): the parcel's own or the region's; why it cannot change here -->
    <div class="lockl" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envWhy != ''"><div class="lk"></div><span>{{envWhy}}</span></div>
    <div class="lockl" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envWhy == '' &amp;&amp; lockLine != ''"><div class="lk"></div><span>{{lockLine}}</span></div>
    <span class="capl" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envNote != ''">{{envNote}}</span>
    <div class="sh" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady"><span>This parcel&#8217;s environment</span></div>
    <div class="envh" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady"><div class="sky" data-class-region="!envOwn"></div><div class="abn"><span class="envn">{{envTitle}}</span><span class="pcap">{{envSummary}}</span></div></div>
    <div class="envb" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady &amp;&amp; envEdit"><div class="nbtn" data-event-click="lev('envPick')">Use one from inventory&#8230;</div><div class="nbtn" data-event-click="lev('envEdit')">Customize&#8230;</div><div class="spacer"></div><div class="nbtn" data-event-click="lev('envReset')">Use the region&#8217;s</div></div>
    <div class="slr" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady" data-class-dis="!envEdit"><span class="slk">Day length<span class="anote">hours</span></span><input type="range" class="range" min="4" max="168" step="0.5" data-attr-value="dayHours" data-attrif-disabled="!envEdit" data-event-change="lev('dayLen', ev.value)"/><span class="slv">{{dayText}}</span></div>
    <div class="slr" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady" data-class-dis="!envEdit"><span class="slk">Day offset<span class="anote">hours</span></span><input type="range" class="range" min="-11.5" max="12" step="0.5" data-attr-value="offsetHours" data-attrif-disabled="!envEdit" data-event-change="lev('dayOffset', ev.value)"/><span class="slv">{{offsetText}}</span></div>
    <div class="pcr" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady &amp;&amp; timeNow != ''"><span class="t">Time of day here</span><span class="tv">{{timeNow}}</span></div>
    <div class="sh" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady"><span>Tracks</span></div>
    <div class="facts" data-if="tab == 5 &amp;&amp; !none &amp;&amp; envReady"><div class="fact" data-for="f : tracks"><span class="k">{{f.label}}</span><span class="v">{{f.value}}</span></div></div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUILandDocs
