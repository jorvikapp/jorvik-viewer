// #703 The texture and material picker's document (proposal 32, boards 38 and 38b): data model "texpick"
// (ssnewuitexpickerview.h), controller ssnewuitexpicker.cpp. A workbench (rule 12.3): the header names the slot and the faces
// (<whead/>, the subject as its muted status); the tool row is the source (Inventory | On disk | Bake) with Pick from world
// at its end; the permission filter's line under it when it hides anything (rule 12.4); Now with what the faces have and
// the slot's own buttons; the search with Grid and List beside it; the places (Recent, On this object, Favorites) above
// the folders that hold what the slot takes on the left, the folder's tiles or the search's rows on the right with the
// chosen one's line under them; the footer with Preview on the faces, Cancel and Choose (the accent, last).
// Layout only: colours and type are the kit's.
#pragma once

namespace SSNewUITexPickerDocs
{
inline constexpr const char* kTexPickerRml = R"rml(<rml><head><title>texpick</title><style>
.wtic { display: block; decorator: llimage(NewUI_Texture_Icon solid); }
.wframe.mat .wtic { decorator: llimage(Inv_Material solid); }
#tpbody { padding: 8dp 10dp 0 10dp; gap: 8dp; }
/* the tool row: the sources sized to their words, Pick from world at its end */
.tprow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; }
.tprow .segmented { flex: 0 0 auto; height: 28dp; box-sizing: border-box; }
.tprow .seg { flex: 0 0 auto; padding: 0 12dp; height: 22dp; line-height: 22dp; white-space: nowrap; }
.tprow .seg.on { font-weight: $weightStrong; }
.tprow .seg.off { opacity: 0.45; cursor: default; }
.tprow .spacer { flex: 1 1 0; }
.tprow .nbtn { display: flex; flex-direction: row; align-items: center; gap: 6dp; min-width: 0; padding: 0 10dp; }
.tprow .nbtn.on { background-color: $selected; border-color: $accent; }
.tprow .pfw { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_PickFromWorld_Icon solid); image-color: $text; }
/* the filter's line: said before the first click */
.tplock { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 auto; padding: 5dp 10dp; border-radius: $radiusControl;
          background-color: $chip; font-size: $fontCaption; color: $text; }
.tplock .ic { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Lock_Icon solid); image-color: $accentText; }
/* Now: what the faces have, and the slot's buttons */
.tpnow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 40dp; height: 40dp; box-sizing: border-box; padding: 0 6dp 0 10dp;
         border: 1dp $border; border-radius: $radiusControl; background-color: $chip; }
.tpnow .lb { flex: 0 0 auto; color: $muted; font-size: $fontCaption; margin-right: 4dp; }
.tpnow .th { flex: 0 0 26dp; width: 26dp; height: 26dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 5dp; }
.tpnow .th.empty { border: 1dp $border; }
.tpnow .th .pic { width: 100%; height: 100%; border-radius: 4dp; }
.tpnow .nm { flex: 0 1 auto; min-width: 0; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.tpnow .sz { flex: 0 0 auto; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.tpnow .spacer { flex: 1 1 0; }
.tpnow .nbtn { min-width: 0; height: 26dp; line-height: 24dp; padding: 0 10dp; }
.tpnow .nbtn.off { opacity: 0.45; cursor: default; }
.tpnow .nbtn.off:hover { background-color: transparent; }
/* a material's sphere (board 38b): a lit ball until its picture (its own, else its base color texture) shows */
.sph { border-radius: 50%; decorator: radial-gradient(circle at 35% 30%, #e9d2bc 0%, #9a7354 38%, #3d2a1c 80%, #1d140d 100%); }
.tpnow .th.sph, .tp .th.sph, .tl .th.sph { border-width: 0; }
/* Use a texture key */
.tpkey { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 26dp; height: 26dp; }
.tpkey .field { flex: 1 1 0; height: 26dp; line-height: 24dp; }
.tpkey .field input { width: 100%; }
.tpkey .why { flex: 0 0 auto; color: $bad; font-size: $fontCaption; white-space: nowrap; }
.tpkey .nbtn { min-width: 0; height: 26dp; line-height: 24dp; padding: 0 10dp; }
/* search, Grid and List */
.tpsrch { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 28dp; height: 28dp; }
.tpsrch .wsearch { flex: 1 1 0; height: 28dp; line-height: 26dp; margin-right: 4dp; }
.tpsrch .vb { width: 28dp; height: 28dp; flex: 0 0 28dp; box-sizing: border-box; border-radius: $radiusControl; cursor: pointer; display: flex;
              align-items: center; justify-content: center; }
.tpsrch .vb:hover { background-color: $hover; }
.tpsrch .vb.on { background-color: $selected; }
.tpsrch .vb .ic { width: 16dp; height: 16dp; image-color: $muted; }
.tpsrch .vb.on .ic { image-color: $text; }
.tpsrch .vb .ic.g { decorator: llimage(NewUI_GridView_Icon solid); }
.tpsrch .vb .ic.l { decorator: llimage(NewUI_ListView_Icon solid); }
/* the two columns */
.tpmain { display: flex; flex-direction: row; gap: 0; flex: 1 1 0; min-height: 0; }
.tpside { display: flex; flex-direction: column; flex: 0 0 196dp; width: 196dp; min-height: 0; overflow-y: auto; padding: 0 10dp 8dp 0;
          border-right: 1dp $border; }
.tpside scrollbarvertical, .tpgrid scrollbarvertical, .tplist scrollbarvertical { width: 4dp; background-color: transparent; }
.tpside scrollbarvertical sliderbar, .tpgrid scrollbarvertical sliderbar, .tplist scrollbarvertical sliderbar { width: 4dp; background-color: $borderStrong; border-radius: 2dp; }
.sr { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 26dp; height: 26dp; padding: 0 6dp; border-radius: $radiusControl;
      white-space: nowrap; cursor: pointer; }
.sr:hover { background-color: $hover; }
.sr.on { background-color: $selected; font-weight: $weightStrong; }
.sr .tw { width: 10dp; height: 10dp; flex: 0 0 10dp; image-color: $muted; }
.sr .tw { cursor: pointer; }
.sr .tw.c { decorator: llimage(NewUI_ChevronRight_Icon solid); }
.sr .tw.o { decorator: llimage(NewUI_ChevronDown_Icon solid); }
.sr .ic { width: 14dp; height: 14dp; flex: 0 0 14dp; image-color: $muted; }
.sr .ic.recent { decorator: llimage(NewUI_Recent_Icon solid); }
.sr .ic.object { decorator: llimage(NewUI_OnObject_Icon solid); }
.sr .ic.fav { decorator: llimage(NewUI_Star_Icon solid); }
.sr .ic.folder { decorator: llimage(NewUI_Folder_Icon solid); }
.sr .ic.library { decorator: llimage(NewUI_Library_Icon solid); }
.sr .t { flex: 1 1 0; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.sr .n { flex: 0 0 auto; color: $muted; font-size: $fontCaption; font-weight: normal; }
.tpsep { flex: 0 0 1dp; height: 1dp; margin: 6dp 0; background-color: $border; }
.tpright { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; min-height: 0; padding: 0 0 0 12dp; }
.tpright.full { padding: 0; }
.tpwhere { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 24dp; height: 24dp; font-size: $fontCaption; color: $muted; white-space: nowrap; }
.tpwhere .cr { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; cursor: pointer; }
.tpwhere .cr:hover { color: $text; text-decoration: underline; }
.tpwhere .cr.last { color: $text; font-weight: $weightStrong; cursor: default; text-decoration: none; }
.tpwhere .sp { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; }
.tpwhere .spacer { flex: 1 1 0; }
.tpwhere .w { flex: 0 0 auto; }
.tpwhere .nbtn { min-width: 0; height: 22dp; line-height: 20dp; padding: 0 8dp; font-size: $fontCaption; color: $text; }
.tpwhere .nbtn.off { opacity: 0.45; cursor: default; }
/* the grid: tiles in rows, the name under each */
.tpgrid { display: flex; flex-direction: row; flex-wrap: wrap; align-content: flex-start; gap: 8dp; flex: 1 1 0; min-height: 0; overflow-y: auto; padding: 4dp 0; }
.tp { display: flex; flex-direction: column; gap: 4dp; flex: 0 0 88dp; width: 88dp; padding: 3dp; box-sizing: border-box; border-radius: 6dp; cursor: pointer; }
.tp:hover { background-color: $hover; }
.tp.on { background-color: $selected; }
.tp .th { position: relative; width: 82dp; height: 82dp; box-sizing: border-box; border: 1dp $border; border-radius: 5dp; }
.tp .th .pic { width: 100%; height: 100%; border-radius: 4dp; }
.tp .th.sph { width: 70dp; height: 70dp; margin: 6dp; }
.tp .nm { font-size: $fontCaption; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.tp.on .nm { font-weight: $weightStrong; }
.badge { position: absolute; left: 4dp; top: 4dp; height: 16dp; line-height: 16dp; padding: 0 6dp; border-radius: 8dp; background-color: $solidRaised;
         font-size: $fontCaption; font-weight: $weightStrong; color: $text; }
/* the list: one row each, the folder at its end */
.tplist { display: flex; flex-direction: column; flex: 1 1 0; min-height: 0; overflow-y: auto; padding: 2dp 0; }
.tl { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 30dp; height: 30dp; padding: 0 6dp; border-radius: $radiusControl;
      white-space: nowrap; cursor: pointer; }
.tl:hover { background-color: $hover; }
.tl.on { background-color: $selected; }
.tl .th { position: relative; flex: 0 0 22dp; width: 22dp; height: 22dp; box-sizing: border-box; border: 1dp $border; border-radius: 4dp; }
.tl .th .pic { width: 100%; height: 100%; border-radius: 3dp; }
.tl .nm { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; }
.tl.on .nm { font-weight: $weightStrong; }
.tl .nowb { flex: 0 0 auto; height: 16dp; line-height: 14dp; padding: 0 6dp; border: 1dp $borderStrong; border-radius: 8dp; font-size: $fontCaption; }
.tl .spacer { flex: 1 1 0; }
.tl .pth { flex: 0 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; color: $muted; font-size: $fontCaption; }
.tpmore { flex: 0 0 auto; margin: 6dp 0; align-self: center; }
.tpempty { display: block; flex: 0 0 auto; padding: 16dp 4dp; color: $muted; line-height: 18dp; }
.tpdetail { flex: 0 0 26dp; height: 26dp; line-height: 26dp; border-top: 1dp $border; font-size: $fontCaption; color: $muted; white-space: nowrap; overflow: hidden;
            text-overflow: ellipsis; }
/* the footer: Preview on the faces, Cancel, Choose */
.wfoot .sw { display: flex; flex-direction: row; align-items: center; gap: 8dp; cursor: pointer; white-space: nowrap; }
.wfoot .sw.off { opacity: 0.45; cursor: default; }
.wfoot .nbtn.off { opacity: 0.45; cursor: default; }
</style></head><body><div data-model="texpick" class="wframe" data-class-mat="material">
<whead/>
<div id="tpbody" class="wbody" data-event-mousedown="tpev('body')">
  <div class="tprow">
    <div class="segmented"><div class="seg" data-for="s : sources" data-class-on="s.on" data-class-off="s.off" data-attr-title="s.tip" data-event-click="tpev('source', it_index)">{{s.label}}</div></div>
    <div class="spacer"></div>
    <div class="nbtn" data-if="pickShown" data-class-on="picking" tipw="Click a face in the world to use its texture (one you have in your inventory)" data-event-click="tpev('pick')"><div class="pfw"></div><span>Pick from world</span></div>
  </div>
  <div class="tplock" data-if="restrict != ''"><div class="ic"></div><span>{{restrict}}</span></div>
  <div class="tpnow">
    <span class="lb">Now</span>
    <div class="th" data-class-empty="nowEmpty &amp;&amp; !material" data-class-sph="material &amp;&amp; nowPic == 'none' &amp;&amp; !nowEmpty"><div class="pic" data-if="nowPic != 'none'" data-style-decorator="nowPic" data-style-image-color="nowTint"></div></div>
    <span class="nm">{{nowName}}</span>
    <span class="sz" data-if="nowSize != ''">{{nowSize}}</span>
    <div class="spacer"></div>
    <div class="nbtn" data-for="q : quick" data-class-off="q.off" data-attr-title="q.tip" data-event-click="tpev('quick', it_index)">{{q.label}}</div>
  </div>
  <div class="tpkey" data-if="keyOn">
    <div class="field"><input id="tp-key" class="bare" type="text" maxlength="40" placeholder="Paste a key" data-value="keyText"/></div>
    <span class="why" data-if="keyWhy != ''">{{keyWhy}}</span>
    <div class="nbtn" data-event-click="tpev('keyUse')">Use</div>
    <div class="nbtn" data-event-click="tpev('keyClose')">Close</div>
  </div>
  <div class="tpsrch" data-if="!disk">
    <div class="field wsearch"><div class="sico"></div><input id="tp-find" class="bare" type="text" data-value="query" data-attr-placeholder="material ? 'Search materials in every folder' : 'Search textures in every folder'"/><div class="fclr" title="Clear search" data-if="query != ''"><div class="x"></div></div></div>
    <div class="vb" title="Grid" data-class-on="grid" data-event-click="tpev('view', 0)"><div class="ic g"></div></div>
    <div class="vb" title="List" data-class-on="!grid" data-event-click="tpev('view', 1)"><div class="ic l"></div></div>
  </div>
  <div class="tpmain">
    <div class="tpside" data-if="side">
      <div class="sr" data-for="p : places" data-class-on="p.on" data-event-click="tpev('place', it_index)"><div class="ic" data-attr-class="'ic ' + p.icon"></div><span class="t">{{p.label}}</span><span class="n">{{p.count}}</span></div>
      <div class="tpsep" data-if="tree.size &gt; 0"></div>
      <div class="sr" data-for="r : tree" data-class-on="r.on" data-event-click="tpev('folder', it_index)">
        <div data-style-flex="'0 0 ' + (r.depth * 14) + 'dp'"></div>
        <div class="tw" data-class-c="r.twisty &amp;&amp; !r.open" data-class-o="r.twisty &amp;&amp; r.open" data-event-click="tpev('twist', it_index)"></div>
        <div data-attr-class="'ic ' + r.icon"></div><span class="t">{{r.label}}</span><span class="n">{{r.count}}</span>
      </div>
    </div>
    <div class="tpright" data-class-full="!side">
      <div class="tpwhere">
        <div data-for="c : crumbs" style="display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 1 auto; min-width: 0;"><div class="sp" data-if="it_index &gt; 0"></div><span class="cr" data-class-last="it_index == crumbs.size - 1" data-event-click="tpev('crumb', it_index)">{{c}}</span></div>
        <span class="w" data-if="crumbs.size == 0">{{where}}</span>
        <div class="spacer"></div>
        <span class="w" data-if="crumbs.size &gt; 0">{{where}}</span>
        <div class="nbtn" data-if="disk" title="Add image files from this computer" data-event-click="tpev('add')">Add&#8230;</div>
        <div class="nbtn" data-if="disk" data-class-off="!diskSel" tipw="Remove the chosen file from the list (the file stays on disk)" data-event-click="tpev('remove')">Remove</div>
        <div class="nbtn" data-if="disk" data-class-off="!diskUpload" title="Upload the chosen file to your inventory" data-event-click="tpev('upload')">Upload&#8230;</div>
      </div>
      <div class="tpgrid" data-if="grid &amp;&amp; tiles.size &gt; 0">
        <div class="tp" data-for="t : tiles" data-class-on="t.on" data-attr-title="t.tip" data-event-click="tpev('tile', it_index)" data-event-dblclick="tpev('tileTwice', it_index)">
          <div class="th" data-class-sph="t.sphere"><div class="pic" data-if="t.pic != 'none'" data-style-decorator="t.pic" data-style-image-color="t.tint"></div><span class="badge" data-if="t.now">Now</span></div>
          <span class="nm">{{t.name}}</span>
        </div>
        <div class="nbtn tpmore" data-if="more != ''" data-event-click="tpev('more')">{{more}}</div>
      </div>
      <div class="tplist" data-if="!grid &amp;&amp; tiles.size &gt; 0">
        <div class="tl" data-for="t : tiles" data-class-on="t.on" data-attr-title="t.tip" data-event-click="tpev('tile', it_index)" data-event-dblclick="tpev('tileTwice', it_index)">
          <div class="th" data-class-sph="t.sphere"><div class="pic" data-if="t.pic != 'none'" data-style-decorator="t.pic" data-style-image-color="t.tint"></div></div>
          <span class="nm">{{t.name}}</span><span class="nowb" data-if="t.now">Now</span>
          <div class="spacer"></div><span class="pth">{{t.path}}</span>
        </div>
        <div class="nbtn tpmore" data-if="more != ''" data-event-click="tpev('more')">{{more}}</div>
      </div>
      <div class="tpempty" data-if="tiles.size == 0">{{empty}}</div>
      <div class="tpdetail">{{detail}}</div>
    </div>
  </div>
</div>
<div class="wfoot">
  <div class="sw" data-if="faces" data-class-off="previewOff" data-attr-title="previewTip" data-event-click="tpev('preview')"><div class="toggle" data-class-on="preview &amp;&amp; !previewOff"><div class="knob"></div></div><span>Preview on the faces</span></div>
  <div class="spacer"></div>
  <div class="nbtn" data-event-click="tpev('cancel')">Cancel</div>
  <div class="nbtn accent" data-class-off="!canChoose" data-event-click="tpev('choose')">Choose</div>
</div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUITexPickerDocs
