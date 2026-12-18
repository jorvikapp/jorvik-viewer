// #703 The Chat history window's document (board 36; data model "hist", ssnewuihistoryview.h; the controller
// ssnewuihistory.cpp). Under the header (title, where it lives, close) two columns: the left one (250 dp) has one search
// field over every conversation, the All / People / Groups / Nearby control and the list, sectioned by when each last
// spoke (rows 40 dp: the picture, the name, the last line or the first match, the time or the match count); the right one
// has the open conversation's header (its name, the place among the matches with the arrows, the date chip, Profile and
// Message), its transcript with a line between days, and the footer (where the log lives, Open the log folder). Sizes in dp,
// colours the kit's.
#pragma once

namespace SSNewUIHistoryDocs
{
inline constexpr const char* kHistoryRml = R"rml(<rml><head><title>history</title><style>
#hbody { flex-direction: row; gap: 0dp; padding: 6dp 14dp 10dp 14dp; }
/* the left column: search, the segmented control, the list */
#hcol { display: flex; flex-direction: column; flex: 0 0 250dp; width: 250dp; min-height: 0; gap: 6dp; padding-right: 12dp; margin-right: 12dp;
        border-right: 1dp $border; }
#hcol .wsearch { flex: 0 0 22dp; }
#hcol .segmented { flex: 0 0 auto; }
.hsw { display: block; flex: 1 1 0; }
#hlist { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; overflow-y: auto; }
#hlist scrollbarvertical { width: 4dp; background-color: transparent; }
#hlist scrollbarvertical slidertrack { width: 4dp; }
#hlist scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.hrw { display: block; flex: 0 0 auto; }
.hsec { display: block; flex: 0 0 auto; padding: 6dp 4dp 2dp 4dp; font-size: $fontCaption; color: $muted; }
.hrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 40dp; height: 40dp; padding: 0 6dp; border-radius: $radiusControl;
        cursor: pointer; }
.hrow:hover { background-color: $hover; }
.hrow.sel { background-color: $selected; }
.hav { position: relative; flex: 0 0 28dp; width: 28dp; height: 28dp; border-radius: 14dp; text-align: center; line-height: 28dp;
       font-size: $fontBody; color: $onDisc; }
.hav.grp { border-radius: $radiusControl; background-color: $chip; color: $muted; }
.hav .face, .hav .img { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 14dp; }
.hav .gic { position: absolute; left: 7dp; top: 7dp; width: 14dp; height: 14dp; decorator: llimage(NewUI_Chat_Icon solid); image-color: $muted; }
.htx { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.hnm { display: flex; flex-direction: row; align-items: center; min-width: 0; color: $text; }
.hnm .t { flex: 0 1 auto; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.hfic { width: 13dp; height: 13dp; flex: 0 0 13dp; margin-left: 4dp; decorator: llimage(NewUI_Friend_Icon solid); image-color: $friend; }
.hsub { display: block; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.hdt { flex: 0 0 auto; align-self: flex-start; margin-top: 5dp; font-size: $fontCaption; color: $muted; }
.hdt.cn { min-width: 18dp; height: 16dp; padding: 0 5dp; border-radius: 8dp; background-color: $chip; text-align: center; line-height: 16dp;
          box-sizing: border-box; margin-top: 4dp; }
.hit { background-color: $warnTint; color: $text; border-radius: 3dp; padding: 0 1dp; }
.hnote { display: block; flex: 0 0 auto; padding: 12dp 6dp; font-size: $fontCaption; color: $muted; }
/* the right pane: header, transcript, footer */
#hview { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; min-height: 0; gap: 8dp; }
#hhead { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; }
#hhead .who { display: flex; flex-direction: row; align-items: center; flex: 0 1 auto; min-width: 0; font-size: $fontTitle; font-weight: $weightStrong; color: $text; }
#hhead .who .t { flex: 0 1 auto; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#hhead .spacer { flex: 1 1 0; }
#hhead .nbtn { height: 24dp; line-height: 22dp; padding: 0 10dp; min-width: 0; }
.hcount { flex: 0 0 auto; white-space: nowrap; font-size: $fontCaption; color: $muted; }
.hstep { position: relative; flex: 0 0 24dp; width: 24dp; height: 24dp; border-radius: $radiusControl; cursor: pointer; }
.hstep:hover { background-color: $hover; }
.hstep .chev { position: absolute; left: 9dp; top: 10dp; margin: 0; }
.hstep .chev.down { top: 7dp; }
#hchip { display: flex; flex-direction: row; align-items: center; gap: 6dp; }
#hchip .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
#hlog { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; overflow-y: auto; padding-right: 6dp; }
#hlog scrollbarvertical { width: 4dp; background-color: transparent; }
#hlog scrollbarvertical slidertrack { width: 4dp; }
#hlog scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
#hmsgs { display: flex; flex-direction: column; flex: 0 0 auto; margin-top: auto; gap: 3dp; }
.hlw { display: block; }
.hl { display: flex; flex-direction: row; gap: 10dp; line-height: 19dp; }
.hl .t { flex: 0 0 58dp; width: 58dp; padding-top: 1dp; color: $muted; font-size: $fontCaption; text-align: right; }
.hl .m { flex: 1 1 0; min-width: 0; color: $text; }
.hl .who { font-weight: $weightStrong; color: $friend; }
.hl .who.me { color: $text; }
.hl.sys .m { color: $muted; }
.hl.cur { background-color: $selectedSoft; border-radius: $radiusControl; }
.hdd { display: flex; flex-direction: row; align-items: center; gap: 10dp; margin: 8dp 0 4dp 0; font-size: $fontCaption; color: $muted; }
.hdd .l { display: block; flex: 1 1 0; height: 1dp; background-color: $border; }
.hdd .d { flex: 0 0 auto; white-space: nowrap; }
/* the date chip's calendar: a month grid, Monday first; days with no messages dimmed */
#hcal { position: absolute; right: 150dp; top: 52dp; width: 232dp; padding: 8dp; z-index: 20; background-color: $raised; border: 1dp $border;
        border-radius: $radiusPopover; }
#hcal .ch { display: flex; flex-direction: row; align-items: center; gap: 4dp; height: 24dp; }
#hcal .ch .t { flex: 1 1 0; text-align: center; font-weight: $weightStrong; color: $text; }
#hcal .ib { cursor: pointer; }
#hcal .ib .chev { position: absolute; top: 8dp; margin: 0; }
#hcal .ib .chev.left { left: 9dp; }
#hcal .ib .chev.right { left: 7dp; }
#hcal .wk { display: flex; flex-direction: row; margin-top: 4dp; }
#hcal .wk .wd { display: block; flex: 1 1 0; }
#hcal .wk .w { display: block; flex: 1 1 0; text-align: center; font-size: $fontCaption; color: $muted; }
#hcal .grid { display: flex; flex-direction: row; flex-wrap: wrap; margin-top: 2dp; }
.hcw { display: block; flex: 0 0 auto; width: 14.2857%; }
.hcd { display: block; height: 26dp; line-height: 26dp; text-align: center; border-radius: $radiusControl; border: 1dp transparent; color: $text; cursor: pointer; }
.hcd:hover { background-color: $hover; }
.hcd.blank { cursor: default; }
.hcd.blank:hover { background-color: transparent; }
.hcd.off { color: $muted; cursor: default; }
.hcd.off:hover { background-color: transparent; }
.hcd.today { border-color: $borderStrong; }
.hcd.cur { background-color: $selected; }
#hcal .links { display: flex; flex-direction: row; justify-content: space-between; margin-top: 6dp; font-size: $fontCaption; }
#hcal .lnk { color: $accentText; text-decoration: underline; cursor: pointer; }
.hstate { display: block; padding: 24dp; text-align: center; color: $muted; }
#hfoot { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; padding-top: 6dp; border-top: 1dp $border;
         font-size: $fontCaption; color: $muted; }
#hfoot .cap { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
#hfoot .hlnk { flex: 0 0 auto; color: $accentText; text-decoration: underline; cursor: pointer; }
</style></head><body><div data-model="hist" class="wframe">
<whead/>
<div id="hbody" class="wbody" data-event-mousedown="hev('body')">
  <div id="hcol">
    <div class="field wsearch"><div class="sico"></div><input id="hsearch" class="bare" type="text" maxlength="128" data-value="query" data-attr-placeholder="wSearch"/><div class="fclr" data-if="hasQuery" data-attr-title="wClear" data-event-click="hev('clear')"><div class="x"></div></div></div>
    <div class="segmented"><span class="hsw" data-for="s : segs"><div class="seg" data-class-on="s.on" data-event-click="hev('seg', it_index)">{{s.label}}</div></span></div>
    <div id="hlist">
      <span class="hrw" data-for="r : rows"><div class="hsec" data-if="r.head">{{r.section}}</div><div class="hrow" data-if="!r.head" data-class-sel="r.sel" data-event-mousedown="hev('row', it_index)">
        <div class="hav" data-class-grp="r.group || r.nearby">
          <div class="face" data-if="!r.group &amp;&amp; !r.nearby &amp;&amp; !r.picture" data-style-decorator="r.disc"></div>
          <span class="one" data-if="!r.nearby &amp;&amp; !r.picture">{{r.initial}}</span>
          <div class="img" data-if="r.picture" data-style-decorator="r.avatar"></div>
          <div class="gic" data-if="r.nearby"></div>
        </div>
        <div class="htx"><div class="hnm"><span class="t">{{r.name}}</span><div class="hfic fi" data-if="r.friendMark"></div></div><span class="hsub" data-rml="r.sub"></span></div>
        <span class="hdt" data-class-cn="r.searching">{{r.time}}</span>
      </div></span>
      <span class="hnote" data-if="listNote != ''">{{listNote}}</span>
    </div>
  </div>
  <div id="hview">
    <div id="hhead" data-if="hasSel">
      <div class="who"><span class="t">{{hTitle}}</span><div class="hfic fi" data-if="friendMark" data-attr-title="wFriend"></div></div>
      <div class="spacer"></div>
      <span class="hcount" data-if="stepping">{{hitText}}</span>
      <div class="hstep" data-if="stepping" data-attr-title="wOlder" data-event-click="hev('step', 1)"><span class="chev"></span></div>
      <div class="hstep" data-if="stepping" data-attr-title="wNewer" data-event-click="hev('step', 0)"><span class="chev down"></span></div>
      <div id="hchip" class="nbtn wmenukeep" data-if="chip != ''" data-attr-title="wJump" data-event-mousedown="hev('chip')"><span>{{chip}}</span><div class="cv"></div></div>
      <div class="nbtn" data-if="headButtons &amp;&amp; !groupSel" data-event-click="hev('profile')">{{wProfile}}</div>
      <div class="nbtn" data-if="headButtons &amp;&amp; groupSel" data-event-click="hev('profile')">{{wGroupProfile}}</div>
      <div class="nbtn" data-if="headButtons" data-event-click="hev('message')">{{wMessage}}</div>
    </div>
    <div id="hcal" data-if="calOn" data-event-mousedown="hev('calpress')">
      <div class="ch"><div class="ib" data-attr-title="wPrevMonth" data-event-click="hev('month', -1)"><span class="chev left"></span></div><span class="t">{{calTitle}}</span><div class="ib" data-attr-title="wNextMonth" data-event-click="hev('month', 1)"><span class="chev right"></span></div></div>
      <div class="wk"><span class="wd" data-for="h : calHead"><span class="w">{{h}}</span></span></div>
      <div class="grid"><span class="hcw" data-for="d : cal"><div class="hcd" data-class-blank="d.blank" data-class-off="d.off" data-class-cur="d.cur" data-class-today="d.today" data-event-click="hev('day', it_index)">{{d.label}}</div></span></div>
      <div class="links"><span class="lnk" data-event-click="hev('newest')">{{wNewest}}</span><span class="lnk" data-event-click="hev('beginning')">{{wBeginning}}</span></div>
    </div>
    <div id="hlog" role="log" data-event-click="hev('link')">
      <div class="hstate" data-if="!hasSel">{{wPickOne}}</div>
      <div class="hstate" data-if="hasSel &amp;&amp; loading">{{wLoading}}</div>
      <div class="hstate" data-if="hasSel &amp;&amp; emptyLog">{{wEmptyLog}}</div>
      <div id="hmsgs">
        <span class="hlw" data-for="l : lines"><div class="hdd" data-if="l.day"><span class="l"></span><span class="d">{{l.dayText}}</span><span class="l"></span></div><div class="hl" data-if="!l.day" data-class-sys="l.sys" data-class-cur="l.cur"><span class="t">{{l.time}}</span><span class="m"><span class="who" data-if="l.who != ''" data-class-me="l.me">{{l.who}}</span> <span data-rml="l.rich"></span></span></div></span>
      </div>
    </div>
    <div id="hfoot"><span class="cap">{{since}}</span><span class="hlnk" data-event-click="hev('folder')">{{wOpenFolder}}</span></div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIHistoryDocs
