// #703 The world map's document (decision 38, board 46c): data model "worldmap" (ssnewuiworldmap.cpp). A kit window: the
// left column (262 dp) with the search field, the Friends / Landmarks / Recent tabs and their rows (an avatar's initials or a
// place's icon, the name, where); the map beside it, one <ssmap> (ssnewuimapelement.h) in a box that rounds it, with the
// region names, your friends' initials and, over it, the chips (People, Events, Land for sale, ⋯), the zoom buttons and
// Center on you at the bottom right, and the card for what is picked at the bottom. Layout only: colors and type are the
// kit's (the sea and the tiles are the map's own pictures).
#pragma once

namespace SSNewUIWorldMapDocs
{
inline constexpr const char* kWorldMapRml = R"rml(<rml><head><title>worldmap</title><style>
.wtic { display: block; decorator: llimage(NewUI_Map_Icon solid); }
#wmb { flex: 1 1 0; min-height: 0; display: flex; flex-direction: row; gap: 10dp; padding: 8dp 10dp 10dp 10dp; }
#wml { flex: 0 0 262dp; width: 262dp; min-height: 0; display: flex; flex-direction: column; gap: 6dp; }
#wml .wsearch { flex: 0 0 auto; }
#wml .tabs .tab { flex: 0 1 auto; }
#wls { flex: 1 1 0; min-height: 0; overflow-y: auto; }
.wg { display: flex; flex-direction: row; align-items: center; height: 26dp; padding: 4dp 8dp 0 8dp; font-size: $fontCaption;
      font-weight: $weightStrong; color: $muted; }
.wg .c { flex: 1 1 auto; }
.wr { display: flex; flex-direction: row; align-items: center; gap: 10dp; height: 44dp; padding: 0 8dp; margin-bottom: 2dp;
      border-radius: $radiusMenuRow; cursor: pointer; }
.wr:hover { background-color: $hover; }
.wr.on { background-color: $selected; }
.ln { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; }
.ln .n { font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.ln .s { font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.av { flex: 0 0 30dp; width: 30dp; height: 30dp; box-sizing: border-box; border-radius: 15dp; border: 1.5dp $friend; background-color: $chip;
      color: $friend; font-size: $fontCaption; font-weight: $weightStrong; text-align: center; line-height: 27dp; }
.av.big { flex: 0 0 40dp; width: 40dp; height: 40dp; border-radius: 20dp; line-height: 37dp; }
.av { position: relative; }
.av .avp { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 15dp; }
.av.big .avp { border-radius: 20dp; }
.th { flex: 0 0 30dp; width: 30dp; height: 30dp; box-sizing: border-box; border-radius: 6dp; border: 1dp $border; background-color: $chip;
      display: flex; align-items: center; justify-content: center; }
.th.big { flex: 0 0 40dp; width: 40dp; height: 40dp; border-radius: 8dp; }
.th .ic { width: 16dp; height: 16dp; image-color: $muted; }
.ic.lm { decorator: llimage(NewUI_Landmarks_Icon solid); }
.ic.rc { decorator: llimage(NewUI_Recent_Icon solid); }
.ic.pin { decorator: llimage(NewUI_Pin_Icon solid); }
.th .pic { width: 100%; height: 100%; border-radius: 5dp; }
.th.big .pic { border-radius: 7dp; }
.wempty { padding: 8dp; font-size: $fontCaption; color: $muted; }
/* the map: the sea, the tiles and the dots are its <ssmap>; the names and friends are the kit's, over it */
#wmm { position: relative; flex: 1 1 0; min-width: 0; border-radius: 12dp; border: 1dp $border; overflow: hidden; }
#wmap { display: block; position: absolute; left: 0; top: 0; width: 100%; height: 100%; drag: drag; cursor: pointer; }
.rn { position: absolute; font-size: $fontCaption; font-weight: $weightStrong; color: $text; font-effect: $textOutline; white-space: nowrap;
      pointer-events: none; }
.wf { position: absolute; width: 24dp; height: 24dp; margin: -12dp 0 0 -12dp; box-sizing: border-box; border-radius: 12dp; border: 2dp $friend;
      background-color: $chip; color: $friend; font-size: $fontCaption; font-weight: $weightStrong; line-height: 20dp; text-align: center; cursor: pointer; }
.wf.on { width: 30dp; height: 30dp; margin: -15dp 0 0 -15dp; border-radius: 15dp; border-color: $text; line-height: 26dp; font-size: $fontCaption; }
/* their profile picture inside the ring (the initials until it is here) */
.wf .wfp { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 10dp; }
.wf.on .wfp { border-radius: 13dp; }
/* the search's pins (board 46d): a lettered drop, the selected one filled */
.wp { position: absolute; width: 22dp; height: 22dp; margin: -22dp 0 0 -11dp; box-sizing: border-box; border-radius: 11dp 11dp 11dp 2dp;
      transform: rotate(-45deg); background-color: $raised; border: 2dp $accent; cursor: pointer; }
.wp span { display: block; transform: rotate(45deg); font-size: $fontCaption; font-weight: $weightStrong; line-height: 18dp; text-align: center; color: $text; }
.wp.on { width: 28dp; height: 28dp; margin: -28dp 0 0 -14dp; border-radius: 14dp 14dp 14dp 2dp; background-color: $accent; }
.wp.on span { color: $onAccent; line-height: 24dp; }
/* the chips */
#lch { position: absolute; left: 10dp; top: 10dp; display: flex; flex-direction: row; gap: 6dp; }
.lc { display: flex; flex-direction: row; align-items: center; gap: 5dp; height: 26dp; box-sizing: border-box; padding: 0 11dp; border-radius: 13dp;
      border: 1dp $border; background-color: $raised; color: $text; font-size: $fontCaption; cursor: pointer; white-space: nowrap; }
.lc:hover { background-color: $hover; }
.lc.on { background-color: $selected; border-color: $accent; font-weight: $weightStrong; }
.lc .ok { display: none; width: 12dp; height: 12dp; decorator: llimage(NewUI_Check_Icon solid); image-color: $text; }
.lc.on .ok { display: block; }
.lc.mo { width: 26dp; padding: 0; justify-content: center; }
.lc .mi, #dc .mi { width: 14dp; height: 14dp; decorator: llimage(NewUI_More_Icon solid); image-color: $text; }
/* zoom, and back to you */
#zm { position: absolute; right: 10dp; bottom: 52dp; display: flex; flex-direction: column; align-items: center; padding: 3dp; border-radius: 14dp;
      border: 1dp $border; background-color: $raised; }
.zb { width: 22dp; height: 22dp; border-radius: 11dp; display: flex; align-items: center; justify-content: center; cursor: pointer; }
.zb:hover { background-color: $hover; }
.zb .plus { width: 12dp; height: 12dp; decorator: llimage(NewUI_Add_Icon solid); image-color: $text; }
.zb .minus { width: 12dp; height: 12dp; decorator: llimage(NewUI_Minus_Icon solid); image-color: $text; }
.zs { width: 14dp; height: 1dp; margin: 2dp 0; background-color: $border; }
#zc { position: absolute; right: 10dp; bottom: 10dp; width: 30dp; height: 30dp; box-sizing: border-box; border-radius: 15dp; border: 1dp $border;
      background-color: $raised; display: flex; align-items: center; justify-content: center; cursor: pointer; }
#zc:hover { background-color: $hover; }
#zc .rc { width: 14dp; height: 14dp; decorator: llimage(NewUI_Recenter_Icon solid); image-color: $text; }
/* the card for what is picked */
#dc { position: absolute; left: 10dp; right: 52dp; bottom: 10dp; display: flex; flex-direction: row; align-items: center; gap: 10dp; padding: 10dp;
      border-radius: 14dp; border: 1dp $border; background-color: $raised; }
#dc .dcb { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; }
#dc .ib { width: 28dp; height: 28dp; border-radius: $radiusControl; display: flex; align-items: center; justify-content: center; cursor: pointer; }
#dc .ib:hover { background-color: $hover; }
#dc .way { display: flex; flex-direction: row; align-items: center; gap: 6dp; }
#dc .way .rt { width: 14dp; height: 14dp; decorator: llimage(NewUI_Route_Icon solid); image-color: $text; }
</style></head><body><div data-model="worldmap" class="wframe">
<whead/>
<div id="wmb">
  <div id="wml">
    <div id="wmFindBox" class="field wsearch"><div class="sico"></div><input id="wmFind" class="bare" type="text" maxlength="128" data-value="query" placeholder="Search regions and places"/><div class="fclr" title="Clear search" data-if="query != ''" data-event-click="wmev('clear')"><div class="x"></div></div></div>
    <div class="tabs" data-if="!searching">
      <div class="tab" data-class-on="tab == 0" data-event-click="wmev('tab', 0)">Friends</div>
      <div class="tab" data-class-on="tab == 1" data-event-click="wmev('tab', 1)">Landmarks</div>
      <div class="tab" data-class-on="tab == 2" data-event-click="wmev('tab', 2)">Recent</div>
    </div>
    <div id="wls">
      <div class="wg" data-if="head != ''"><span class="c">{{head}}</span><span>{{count}}</span></div>
      <div data-for="r : rows">
        <div class="wg" data-if="r.kind == 3"><span class="c">{{r.name}}</span><span>{{r.sub}}</span></div>
        <div class="wr" data-if="r.kind != 3" data-class-on="r.on" data-event-click="wmev('row', it_index)" data-event-mousedown="wmev('rowdown', it_index)">
          <div class="av" data-if="r.kind == 0"><div class="avp" data-if="r.pic != 'none'" data-style-decorator="r.pic"></div><span data-if="r.pic == 'none'">{{r.ini}}</span></div>
          <div class="th" data-if="r.kind != 0"><div class="pic" data-if="r.pic != 'none'" data-style-decorator="r.pic"></div><div class="ic" data-if="r.pic == 'none'" data-class-lm="r.kind == 1" data-class-rc="r.kind == 2" data-class-pin="r.kind == 4"></div></div>
          <div class="ln"><span class="n">{{r.name}}</span><span class="s" data-if="r.sub != ''">{{r.sub}}</span></div>
        </div>
      </div>
      <div class="wempty" data-if="rows.size == 0">{{emptyText}}</div>
    </div>
  </div>
  <div id="wmm">
    <ssmap id="wmap" data-event-mousedown="wmev('down')" data-event-dragstart="wmev('dragstart')" data-event-drag="wmev('drag')"
           data-event-dragend="wmev('dragend')" data-event-click="wmev('click')" data-event-mousescroll="wmev('wheel')"></ssmap>
    <div class="rn" data-for="l : names" data-style-left="l.x" data-style-top="l.y">{{l.text}}</div>
    <div class="wf" data-for="f : marks" data-class-on="f.on" data-style-left="f.x" data-style-top="f.y" data-attr-title="f.name"
         data-event-click="wmev('mark', it_index)" data-event-mousedown="wmev('markdown', it_index)" data-event-mousescroll="wmev('wheel')"><div class="wfp" data-if="f.pic != 'none'" data-style-decorator="f.pic"></div><span data-if="f.pic == 'none'">{{f.ini}}</span></div>
    <div class="wp" data-for="p : pins" data-class-on="p.on" data-style-left="p.x" data-style-top="p.y" data-event-click="wmev('pin', it_index)" data-event-mousescroll="wmev('wheel')"><span>{{p.letter}}</span></div>
    <div id="lch">
      <div class="lc" data-class-on="people" data-event-click="wmev('chip', 0)"><div class="ok"></div><span>People</span></div>
      <div class="lc" data-class-on="events" data-event-click="wmev('chip', 1)"><div class="ok"></div><span>Events</span></div>
      <div class="lc" data-class-on="sale" data-event-click="wmev('chip', 2)"><div class="ok"></div><span>Land for sale</span></div>
      <div class="lc mo" title="More" data-event-click="wmev('chips')"><div class="mi"></div></div>
    </div>
    <div id="zm">
      <div class="zb" title="Zoom in" data-event-click="wmev('zoom', 1)"><div class="plus"></div></div>
      <div class="zs"></div>
      <div class="zb" title="Zoom out" data-event-click="wmev('zoom', -1)"><div class="minus"></div></div>
    </div>
    <div id="zc" title="Center on you" data-event-click="wmev('me')"><div class="rc"></div></div>
    <div id="dc" data-if="cardOn">
      <div class="av big" data-if="cardFriend"><div class="avp" data-if="cardPic != 'none'" data-style-decorator="cardPic"></div><span data-if="cardPic == 'none'">{{cardIni}}</span></div>
      <div class="th big" data-if="!cardFriend"><div class="pic" data-if="cardPic != 'none'" data-style-decorator="cardPic"></div><div class="ic" data-if="cardPic == 'none'" data-class-lm="cardIcon == 'lm'" data-class-rc="cardIcon == 'rc'" data-class-pin="cardIcon == 'pin'"></div></div>
      <div class="ln"><span class="n">{{cardName}}</span><span class="s" data-if="cardSub != ''">{{cardSub}}</span><span class="s" data-if="cardLine != ''">{{cardLine}}</span></div>
      <div class="dcb">
        <div class="nbtn accent" data-event-click="wmev('teleport')">Teleport</div>
        <div class="nbtn way" data-event-click="wmev('way')"><div class="rt"></div><span data-if="!cardTracked">Show the way</span><span data-if="cardTracked">Stop showing the way</span></div>
        <div class="ib" title="More" data-event-click="wmev('more')"><div class="mi"></div></div>
      </div>
    </div>
  </div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIWorldMapDocs
