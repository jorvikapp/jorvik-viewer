// #703 The mini map's document (decision 38, boards 46 and 46b): a square map with no frame (216 dp at first, resized by any corner, NewUIMiniMapSize) in the world's top-left
// corner (ssnewuiminimap.cpp, model "minimap"). The map is one <ssmap> (ssnewuimapelement.h) in a box that rounds it;
// over it the kit draws a group's count, the N on the rim (a disc, "North" on pointing), and, while the pointer is on it, ⋯ and × (hides it), the world
// map button and the scale; a drag on its edge moves it (kept there, NewUIMiniMapLeft / Top), a drag inside looks around (back to you after); the tip card names the person pointed at and how far they are. Shown without focus (rule 9.1). Sizes in dp,
// colors the kit's tokens.
#pragma once

namespace SSNewUIMiniMapDocs
{
inline constexpr const char* kMiniMapRml = R"rml(<rml><head><title>minimap</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; }
#mm { position: absolute; pointer-events: auto; drag: drag; }
#mmclip { position: absolute; left: 0; top: 0; right: 0; bottom: 0; border-radius: 16dp; overflow: hidden; border: 1dp $border;
          background-color: $solidRaised; }
#mmap { display: block; position: absolute; left: 0; top: 0; width: 100%; height: 100%; cursor: pointer; }
.mmcnt { position: absolute; width: 24dp; height: 14dp; margin: -7dp 0 0 -12dp; line-height: 14dp; text-align: center; font-size: $fontCaption;
         font-weight: $weightStrong; color: $onAccent; pointer-events: none; }
#mmN { position: absolute; width: 16dp; height: 16dp; margin: -8dp 0 0 -8dp; border-radius: 8dp; background-color: $disc; line-height: 16dp;
       text-align: center; font-size: $fontCaption; font-weight: $weightStrong; color: $text; }
/* the two buttons and the scale: only while the pointer is on the map */
.mmb { position: absolute; width: 24dp; height: 24dp; border-radius: 12dp; background-color: $disc;
       display: flex; align-items: center; justify-content: center; cursor: pointer; visibility: hidden; }
#mm.hover .mmb { visibility: visible; }
.mmb .ic { width: 14dp; height: 14dp; image-color: $text; }
.mmb .ic.more { decorator: llimage(NewUI_More_Icon solid); }
.mmb .ic.world { decorator: llimage(NewUI_Expand_Icon solid); }
.mmb .ic.close { decorator: llimage(NewUI_Close_Icon solid); }
#mmclose { right: 8dp; top: 8dp; }
#mmmore { right: 38dp; top: 8dp; }
#mmworld { right: 8dp; bottom: 8dp; }
#mmscale { position: absolute; left: 10dp; bottom: 10dp; height: 18dp; line-height: 18dp; padding: 0 6dp; border-radius: 9dp; font-size: $fontCaption;
           color: $text; background-color: $solidRaised; visibility: hidden; pointer-events: none; }
#mm.hover #mmscale { visibility: visible; }
/* the grip: the bottom right shows it (any corner resizes), the windows' two strokes */
#mmgrip { position: absolute; right: 1dp; bottom: 1dp; width: 16dp; height: 16dp; visibility: hidden; cursor: nwse-resize; }
#mm.hover #mmgrip { visibility: visible; }
#mmgrip div { position: absolute; height: 1.5dp; background-color: $borderStrong; transform: rotate(-45deg); }
#mmgrip .a { right: 1.5dp; bottom: 4.75dp; width: 10dp; }
#mmgrip .b { right: 2.25dp; bottom: 3dp; width: 5dp; }
#mmgrip:hover div { background-color: $text; }
/* the tip card on a person: their name, then how far */
/* (a wide box, the card in it as wide as its longest line: a map's narrow box no longer squeezed it; a dot on the
   screen's right half has it on the left) */
#mmtip { position: absolute; z-index: 10; visibility: hidden; pointer-events: none; white-space: nowrap; width: 360dp; }
#mmtip.shown { visibility: visible; }
#mmtip.flip { text-align: right; }
#mmtip .tipcard { display: inline-block; background-color: $solidRaised; }
/* a mark's or zone's name beside it; the pointer's coordinates */
.mmnm { position: absolute; margin-top: -7dp; line-height: 14dp; font-size: $fontCaption; font-weight: $weightStrong; color: $text;
        font-effect: $textOutline; white-space: nowrap; pointer-events: none; }
#mmxy { position: absolute; height: 18dp; line-height: 18dp; padding: 0 6dp; border-radius: 9dp; font-size: $fontCaption; color: $text;
        background-color: $solidRaised; white-space: nowrap; pointer-events: none; }
</style></head><body data-model="minimap">
<div id="mm" data-style-left="x" data-style-top="y" data-style-width="sz" data-style-height="sz" data-class-round="round" data-class-hover="hover" data-event-mousedown="mmev('down')" data-event-dragstart="mmev('dragstart')" data-event-drag="mmev('drag')" data-event-dragend="mmev('dragend')">
  <div id="mmclip" data-style-border-radius="rad"><ssmap id="mmap" data-event-mousemove="mmev('move')" data-event-mouseout="mmev('leave')" data-event-click="mmev('click')" data-event-mousescroll="mmev('wheel')"></ssmap>
    <div class="mmnm" data-for="n : names" data-style-left="n.x" data-style-top="n.y">{{n.text}}</div></div>
  <div class="mmcnt" data-for="c : counts" data-style-left="c.x" data-style-top="c.y">{{c.text}}</div>
  <div id="mmN" data-if="compass" data-style-left="nx" data-style-top="ny" title="North">N</div>
  <div id="mmmore" class="mmb" data-event-click="mmev('more')"><div class="ic more"></div></div>
  <div id="mmclose" class="mmb" data-event-click="mmev('close')"><div class="ic close"></div></div>
  <div id="mmworld" class="mmb" data-event-click="mmev('world')"><div class="ic world"></div></div>
  <div id="mmscale">{{scale}}</div>
  <div id="mmgrip" title="Drag to resize"><div class="a"></div><div class="b"></div></div>
  <div id="mmxy" data-if="xyOn" data-style-left="xyX" data-style-top="xyY">{{xyText}}</div>
  <div id="mmtip" data-class-shown="tipOn" data-class-flip="tipFlip" data-style-left="tipX" data-style-top="tipY"><div class="tipcard">
    <div class="tt" data-for="n : tipNames">{{n}}</div><div class="tw">{{tipLine}}</div></div></div>
</div>
</body></rml>)rml";
} // namespace SSNewUIMiniMapDocs
