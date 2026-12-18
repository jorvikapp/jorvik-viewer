// #703 The Edit window's document (decision 29, board 33): data model "edit" (ssnewuieditview.h), controller ssnewuiedit.cpp.
// One docked column, top to bottom (rule 12.3): the header (<whead/>, the path to what is selected on the line under it:
// linkset > link > faces, an earlier step selects it whole; boards 33, 33j, 33l), the tool row (Move, Rotate, Stretch,
// Align as one segmented control, + Create beside it), what a click selects (Linkset | Link | Face) with the arrows that
// step it and the Grid menu at its end, Stretch's two switches or Align's hint under it, the six tabs,
// the tab's groups (each folds by its head), and the footer with the land impact and Reset
// changed. Object (Placement as one X / Y / Z table in the axes' colours, Behaviour's four switches, Shape with only the
// fields of its type), General, Features and Texture (boards 33c, 33j, 33k: Surface, Material with the PBR / Blinn-Phong
// switch, Placement as one table, Media; the banner over the world while Blinn-Phong is previewed), Content (board 33e:
// New script and Permissions… first, Reset scripts as a link, the object's items as Inventory's rows, the drop line, the
// item count in the footer) and Links (board 33f: the filter with Link / Unlink beside it, the links as Inventory's rows,
// the faces of one link as a table of the same rows, the link count in the footer) are built: every tab is native.
// Sizes in dp, colours the kit's (the axes' three are board 33's).
#pragma once

namespace SSNewUIEditDocs
{
inline constexpr const char* kEditRml = R"rml(<rml><head><title>edit</title><style>
#ebody { padding: 8dp 10dp 0 10dp; gap: 6dp; }
.ehead { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 20dp; height: 20dp; }
.ehead .cube { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Object_Icon solid); image-color: $accent; }
.ehead .crw { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 1 auto; min-width: 0; }
.ehead .sep { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronRight_Icon solid); image-color: $muted; } /* (an icon: the font's › sat low) */
.ehead .cr { flex: 0 1 auto; min-width: 0; color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; cursor: pointer; }
.ehead .cr:hover { color: $text; text-decoration: underline; }
.ehead .cr.cur { color: $accent; font-weight: $weightStrong; cursor: default; text-decoration: none; }
.ehead .lk { flex: 0 0 auto; margin-left: 2dp; color: $muted; font-size: $fontCaption; white-space: nowrap; }
/* Link / Unlink: quiet, like a group head's actions, on every tab and tool */
.ehead .spacer { flex: 1 1 0; }
.ehead .hbtn { flex: 0 0 auto; height: 20dp; line-height: 20dp; padding: 0 8dp; border-radius: $radiusControl; color: $muted; font-size: $fontCaption; cursor: pointer; white-space: nowrap; }
.ehead .hbtn:hover { background-color: $hover; color: $text; }
/* the tool row: one segmented control, + Create beside it */
.trow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; cursor: default; } /* (the kit's .trow is a clickable list row) */
.tseg { display: flex; flex-direction: row; gap: 2dp; flex: 1 1 0; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.tsg { flex: 1 1 0; height: 22dp; line-height: 22dp; text-align: center; border-radius: 5dp; color: $muted; white-space: nowrap; cursor: pointer; }
.tsg:hover { background-color: $hover; color: $text; }
.tsg.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
.trow .nbtn { min-width: 0; padding: 0 10dp; }
/* the options line */
.orow { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 28dp; height: 28dp; margin-top: 4dp; font-size: $fontCaption; }
.orow.o2 { flex: 0 0 24dp; height: 24dp; gap: 12dp; }
/* Linkset | Link | Face: the tool row's segments, sized to their words */
.orow .tseg.scope { flex: 0 0 auto; height: 28dp; box-sizing: border-box; }
.orow .scope .tsg { flex: 0 0 auto; padding: 0 9dp; font-size: $fontBody; }
/* Grid and its choice, one menu button at the row's end */
.gdd { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; height: 28dp; box-sizing: border-box; padding: 0 8dp 0 9dp;
       border: 1dp $border; border-radius: 7dp; background-color: $field; font-size: $fontBody; white-space: nowrap; cursor: pointer; }
.gdd:hover { border-color: $borderStrong; }
.gdd .m { color: $muted; }
.gdd .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.orow .lb { color: $muted; }
.orow .sw { display: flex; flex-direction: row-reverse; justify-content: flex-end; align-items: center; gap: 6dp; cursor: pointer; white-space: nowrap; } /* the switch after its words */
.orow .spacer { flex: 1 1 0; }
.gband { display: flex; flex-direction: column; gap: 6dp; flex: 0 0 auto; margin: 2dp 0 4dp 0; padding: 8dp; border: 1dp $border; border-radius: $radiusControl;
         font-size: $fontCaption; }
.gbr { display: flex; flex-direction: row; align-items: center; gap: 8dp; height: 24dp; }
.gbr .gc { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 auto; }
.gbr .spacer { flex: 1 1 0; }
.gbr .lb { color: $muted; white-space: nowrap; }
.gbr .gc:first-child .lb:first-child { width: 52dp; } /* a row's first label: one column (Step, Extents, Reference) */
.gbr .gf { display: flex; flex-direction: row; align-items: center; width: 64dp; height: 24dp; box-sizing: border-box; padding: 0 6dp 0 8dp; }
.gbr .gf input { flex: 1 1 0; min-width: 0; text-align: right; }
.gbr .gf .u { flex: 0 0 auto; margin-left: 3dp; color: $muted; }
.gbr .sw { display: flex; flex-direction: row; align-items: center; gap: 6dp; cursor: pointer; white-space: nowrap; } /* the switch before its words */
.gchips { display: flex; flex-direction: row; gap: 4dp; flex: 1 1 0; min-width: 0; }
.gchips .gch { cursor: pointer; padding: 0 6dp; }
.gchips .gch:hover { background-color: $hover; }
.gchips .gch.on { background-color: $selected; font-weight: $weightStrong; }
.gbr .gop { flex: 1 1 0; }
.gbr .gop input.range { flex: 1 1 0; width: auto; }
.gbr .gval { flex: 0 0 auto; min-width: 38dp; text-align: right; white-space: nowrap; }
.gbr .dd.box.gfin { min-width: 64dp; width: 64dp; } /* (1/2 to 1/32: a short box) */
.gbr .gnow { gap: 4dp; flex: 0 1 auto; min-width: 0; white-space: nowrap; overflow: hidden; }
.gbr .gnow .gv { font-weight: $weightStrong; white-space: nowrap; }
.gbr .gref { display: flex; flex-direction: row; align-items: center; gap: 5dp; max-width: 150dp; }
.gbr .gri { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_Object_Icon solid); image-color: $accent; }
.gbr .gpick { display: flex; flex-direction: row; align-items: center; gap: 5dp; }
.gbr .gpi { width: 14dp; height: 14dp; flex: 0 0 14dp; decorator: llimage(NewUI_PickFromWorld_Icon solid); image-color: $text; }
#etip { position: absolute; z-index: 10; width: 280dp; visibility: hidden; pointer-events: none; }
#etip.shown { visibility: visible; }
#etip .tipcard { background-color: $solidRaised; } /* over the panel, no blur behind it: opaque */
.orow .hint { color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.lnk { color: $accent; cursor: pointer; white-space: nowrap; }
.lnk:hover { text-decoration: underline; }
.dd { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 auto; height: 22dp; box-sizing: border-box; padding: 0 6dp 0 6dp;
      border-radius: 6dp; color: $text; cursor: pointer; white-space: nowrap; }
.dd:hover { background-color: $hover; }
.dd .cv { width: 10dp; height: 10dp; flex: 0 0 10dp; decorator: llimage(NewUI_ChevronDown_Icon solid); image-color: $muted; }
.dd.box { border: 1dp $border; background-color: $field; min-width: 120dp; }
.dd.box { gap: 8dp; padding: 0 8dp 0 8dp; }
.dd.box .t { flex: 1 1 auto; min-width: 0; overflow: hidden; text-overflow: ellipsis; } /* (the chevron stays inside the box) */
.nc .dd.box { flex: 0 1 auto; min-width: 0; width: 132dp; } /* (a two-column row's box: one width, "Convex hull" and "Alpha blending" fit) */
.dd.off { cursor: default; color: $muted; }
.dd.off .cv { display: none; }
/* the arrows beside Linkset | Link | Face: as tall as it */
.arw { display: flex; align-items: center; justify-content: center; width: 28dp; height: 28dp; flex: 0 0 28dp; box-sizing: border-box; border: 1dp $border;
       border-radius: 7dp; cursor: pointer; }
.arw + .arw { margin-left: -3dp; }
.arw:hover { background-color: $hover; }
.arw .ic { width: 12dp; height: 12dp; decorator: llimage(NewUI_ChevronLeft_Icon solid); image-color: $text; }
.arw .ic.nx { decorator: llimage(NewUI_ChevronRight_Icon solid); }
/* the tabs: across the window, the line under them edge to edge */
#ebody .tabs { margin: 0 -10dp; padding: 0 10dp 0 4dp; height: 32dp; gap: 2dp; flex: 0 0 32dp; }
#ebody .tab { height: 28dp; line-height: 26dp; margin-top: 4dp; padding: 0 9dp; tab-index: none; white-space: nowrap; max-width: none; }
#ebody .tab.on { font-weight: $weightStrong; }
#ebody .tab:focus { background-color: transparent; }
/* the page */
#ep { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-height: 0; padding: 2dp 2dp 8dp 2dp; overflow-y: auto; }
#ep scrollbarvertical { width: 4dp; background-color: transparent; }
#ep scrollbarvertical slidertrack { width: 4dp; }
#ep scrollbarvertical sliderbar { width: 4dp; margin: 0; background-color: $borderStrong; border-radius: 2dp; }
.empty { display: block; flex: 0 0 auto; padding: 10dp 2dp; color: $muted; line-height: 18dp; }
/* a group: its head folds it; Copy and Paste for Placement */
.gh { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 30dp; height: 30dp; margin-top: 4dp; border-bottom: 1dp $border; cursor: pointer; }
.gh .chev { flex: 0 0 auto; margin: 0 4dp 0 4dp; transform: rotate(135deg); } /* the kit's chevron, pointing right */
.gh .chev.down { transform: rotate(225deg); margin-top: -4dp; }
.gh .t { font-weight: $weightStrong; color: $text; }
.gh .why { color: $muted; font-size: $fontCaption; margin-left: 4dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; flex: 0 1 auto; min-width: 0; }
.gh .spacer { flex: 1 1 0; }
.pview { display: flex; flex-direction: row; align-items: center; cursor: pointer; white-space: nowrap; margin: 6dp 0 2dp 0; padding-right: 10dp; } /* words, the switch at the right edge */
.pview .spacer { flex: 1 1 0; }
.gh.flat { cursor: default; }
/* a group head's actions are quiet: no box until pointed at */
.gh .nbtn { display: flex; flex-direction: row; align-items: center; gap: 4dp; height: 22dp; line-height: 22dp; min-width: 0; padding: 0 6dp; font-size: $fontCaption;
            border-width: 0; background-color: transparent; color: $muted; }
.gh .nbtn:hover { background-color: $hover; color: $text; }
.gh .nbtn:hover .ic { image-color: $text; }
.gh .nbtn.off:hover { background-color: transparent; color: $muted; }
/* (a flex box lays out elements only: its words are a <span>) */
.gh .nbtn .ic { width: 12dp; height: 12dp; flex: 0 0 12dp; image-color: $muted; }
.gh .nbtn .ic.cp { decorator: llimage(NewUI_Copy_Icon solid); }
.gh .nbtn .ic.ps { decorator: llimage(NewUI_Paste_Icon solid); }
/* Placement: X, Y, Z across in their colours, the unit at the row's end, a menu per row */
.plrow.axes { flex: 0 0 22dp; height: 22dp; margin-top: 4dp; }
.plrow.axes .ax { flex: 1 1 0; min-width: 0; height: 22dp; padding: 0 6dp; display: flex; justify-content: center; align-items: center; }
.plrow.axes .rbtns { visibility: hidden; }
.axb { width: 16dp; height: 16dp; line-height: 16dp; border-radius: 3dp; text-align: center; font-size: $fontCaption; font-weight: $weightStrong; color: #ffffff; }
.axb.x { background-color: #ef5b5b; }
.axb.y { background-color: #5bd17a; color: #10261a; }
.axb.z { background-color: #5b9bef; }
/* Placement: tight, so a region coordinate (154.052) fits each field with the row's copy and paste beside it */
.plrow { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 30dp; height: 30dp; }
.plrow .lab { flex: 0 0 58dp; width: 58dp; display: flex; flex-direction: row; align-items: center; gap: 4dp; white-space: nowrap; }
.dot { width: 5dp; height: 5dp; flex: 0 0 5dp; border-radius: 3dp; background-color: $accent; }
.nodot { width: 5dp; flex: 0 0 5dp; }
.plrow .field { flex: 1 1 0; min-width: 0; height: 26dp; padding: 0 5dp; line-height: 24dp; }
.plrow .field input { text-align: right; }
.plrow .field.ro { background-color: transparent; }
.plrow .field.ro input { color: $muted; }
.plrow .unit { flex: 0 0 10dp; width: 10dp; color: $muted; font-size: $fontCaption; }
.rbtns { display: flex; flex-direction: row; gap: 0; flex: 0 0 44dp; width: 44dp; }
.rbtn { display: flex; align-items: center; justify-content: center; width: 22dp; height: 22dp; flex: 0 0 22dp; border-radius: $radiusControl; cursor: pointer; }
.rbtn:hover { background-color: $hover; }
.rbtn .ic { width: 14dp; height: 14dp; image-color: $muted; }
.rbtn:hover .ic { image-color: $text; }
.rbtn .ic.cp { decorator: llimage(NewUI_Copy_Icon solid); }
.rbtn .ic.ps { decorator: llimage(NewUI_Paste_Icon solid); }
/* a Copy or Paste that just worked shows a tick for a moment; one with nothing to paste, a warning tint */
.rbtn.done .ic, .gh .nbtn.done .ic { decorator: llimage(NewUI_Check_Icon solid); image-color: $ok; }
.gh .nbtn.done { color: $text; }
.rbtn.fail .ic, .gh .nbtn.fail .ic { image-color: $warn; }
.gh .nbtn.fail { color: $warn; }
.rbtn.off { cursor: default; }
.rbtn.off:hover { background-color: transparent; }
.rbtn.off .ic { image-color: $border; }
/* Behaviour: four switches in two columns; a mixed one shows its knob in the middle */
.flags { display: flex; flex-direction: row; flex-wrap: wrap; flex: 0 0 auto; padding: 4dp 0; }
.fl { display: flex; flex-direction: row-reverse; justify-content: space-between; align-items: center; gap: 8dp; width: 50%; height: 30dp; padding-right: 14dp; box-sizing: border-box; cursor: pointer; }
.fl.dis { color: $muted; cursor: default; }
.fl.dis .toggle { opacity: 0.45; }
.toggle.mixed { background-color: $borderStrong; }
.toggle.mixed .knob { left: 9dp; }
/* Shape: the type and hollow on one line, then the tables */
.srw { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 32dp; height: 32dp; }
.srw .lab { flex: 1 1 0; min-width: 0; white-space: nowrap; }
.srw .field { flex: 0 0 90dp; width: 90dp; height: 26dp; padding: 0 8dp; line-height: 24dp; }
.srw .field input { text-align: right; }
.srw .field.ro { background-color: transparent; }
.srw .field.ro input { color: $muted; }
.srw .gap { flex: 0 0 8dp; }
.shd { display: flex; flex-direction: row; gap: 8dp; flex: 0 0 18dp; height: 18dp; margin-top: 4dp; font-size: $fontCaption; color: $muted; }
.shd .lab { flex: 1 1 0; }
.shd .c { flex: 0 0 90dp; width: 90dp; text-align: right; }
.rows, .srows { display: flex; flex-direction: column; flex: 0 0 auto; }
.note { display: block; flex: 0 0 auto; color: $muted; font-size: $fontCaption; padding: 4dp 0; }
.wfoot .lnk { font-size: $fontCaption; }
/* General: a label column, the value beside it */
.grw { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 32dp; height: 32dp; }
.grw .lab { flex: 0 0 104dp; width: 104dp; color: $muted; white-space: nowrap; }
.grw .field { flex: 1 1 0; min-width: 0; height: 26dp; line-height: 24dp; }
.grw .field.ro { background-color: transparent; }
.grw .field.ro input { color: $muted; }
.grw .field.price { flex: 0 0 110dp; width: 110dp; }
.grw .field.price input { text-align: right; }
.grw .spacer { flex: 1 1 0; }
.grw .who { flex: 0 1 auto; }   /* a long group name gives way: Change..., Deed and Share keep their width */
.grw .lnk, .grw .nbtn, .grw .sw { flex: 0 0 auto; }
.grw .sw { display: flex; flex-direction: row-reverse; justify-content: flex-end; align-items: center; gap: 6dp; cursor: pointer; white-space: nowrap; } /* the switch after its words */
.grw .sw.dis { color: $muted; cursor: default; }
.grw .sw.dis .toggle { opacity: 0.45; }
.who { color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; min-width: 0; }
.who.link { color: $accent; font-weight: $weightStrong; cursor: pointer; }
.who.link:hover { text-decoration: underline; }
.sent { display: block; flex: 0 0 auto; color: $muted; padding: 6dp 0 2dp 0; line-height: 18dp; }
.warn { display: block; flex: 0 0 auto; color: $warn; font-size: $fontCaption; padding: 2dp 0; }
/* Permissions: Move, Copy, Modify, Transfer across; a cell that cannot apply is empty */
.pg { display: flex; flex-direction: row; align-items: center; flex: 0 0 26dp; height: 26dp; }
.pg .lab { flex: 0 0 104dp; width: 104dp; white-space: nowrap; }
.pg .c { flex: 1 1 0; display: flex; justify-content: center; font-size: $fontCaption; color: $muted; }
.pg.rowh { flex: 0 0 20dp; height: 20dp; }
.cbx { width: 16dp; height: 16dp; box-sizing: border-box; border: 1.5dp $borderStrong; border-radius: 5dp; cursor: pointer; }
.cbx:hover { border-color: $accent; }
.cbx.on { background-color: $accent; border-color: $accent; decorator: llimage(NewUI_Check_Icon solid); image-color: $onAccent; }
.cbx.mixed { background-color: $borderStrong; }
.cbx.dis { opacity: 0.45; cursor: default; }
.sale2 { display: flex; flex-direction: row; flex-wrap: wrap; flex: 0 0 auto; }
.sale2 .sw { width: 50%; height: 32dp; justify-content: space-between; padding-right: 14dp; box-sizing: border-box; }
/* Features: a group's switch sits in its head; the numbers two to a line */
.gh .toggle { flex: 0 0 30dp; }
.gh .toggle.dis { opacity: 0.45; }
.ng { display: flex; flex-direction: row; flex-wrap: wrap; flex: 0 0 auto; }
.nc { display: flex; flex-direction: row; align-items: center; gap: 8dp; width: 50%; height: 34dp; box-sizing: border-box; padding-right: 10dp; }
.nc .lab { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.nc .field { flex: 0 0 74dp; width: 74dp; height: 26dp; line-height: 24dp; padding: 0 8dp; }
.nc .field input { text-align: right; }
.nc .field.ro { background-color: transparent; }
.nc .field.ro input { color: $muted; }
.nc .dd.box { min-width: 0; flex: 0 0 96dp; width: 96dp; }
.swatch { flex: 0 0 74dp; width: 74dp; height: 22dp; border: 1dp $borderStrong; border-radius: 6dp; cursor: pointer; }
.swatch.ro { cursor: default; }
.well { flex: 0 0 34dp; width: 34dp; height: 34dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 6dp; cursor: pointer; }
.well.ro { cursor: default; }
.well .pic { width: 100%; height: 100%; border-radius: 5dp; }
.frow { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 34dp; height: 34dp; }
.frow .lab { flex: 0 0 60dp; width: 60dp; }
.frow .fa { flex: 1 1 0; min-width: 0; display: flex; flex-direction: row; align-items: center; gap: 4dp; }
.frow .field { flex: 1 1 0; min-width: 0; height: 26dp; line-height: 24dp; padding: 0 8dp; }
.frow .field input { text-align: right; }
.frow .field.ro { background-color: transparent; }
.seg2 { display: flex; flex-direction: row; gap: 2dp; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.seg2 .s { padding: 0 12dp; height: 20dp; line-height: 20dp; border-radius: 5dp; color: $muted; cursor: pointer; }
.seg2 .s.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
.seg2.ro .s { cursor: default; }
/* Texture (boards 33c, 33j, 33k, 33l): a label, its field, a switch at the right; the material's maps in the same label column */
.trw { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 32dp; height: 32dp; }
.trw .lab { flex: 0 0 120dp; width: 120dp; display: flex; flex-direction: row; align-items: center; gap: 4dp; white-space: nowrap; }
.trw .lab.short { flex: 0 0 auto; width: auto; }
.trw .field { flex: 0 0 74dp; width: 74dp; height: 26dp; line-height: 24dp; padding: 0 8dp; }
.trw .field input { text-align: right; }
/* Transparency: its % a unit inside the field, after the number; Alpha: room between the word and its menu */
.trw .field.pct { display: flex; flex-direction: row; align-items: center; padding: 0 6dp 0 8dp; }
.trw .field.pct input { flex: 1 1 0; min-width: 0; }
.trw .field.pct .u { flex: 0 0 auto; margin-left: 3dp; color: $muted; }
.trw .lab2 { flex: 0 0 auto; margin-right: 6dp; white-space: nowrap; }
.trw .field.ro { background-color: transparent; }
.trw .field.ro input { color: $muted; }
.trw .spacer { flex: 1 1 0; }
.trw.surf { margin-top: 4dp; }
.twhy { flex: 0 0 auto; margin-top: 6dp; color: $muted; font-size: $fontCaption; }
.trw .sw { display: flex; flex-direction: row-reverse; justify-content: flex-end; align-items: center; gap: 6dp; cursor: pointer; white-space: nowrap; } /* the switch after its words */
.trw .sw.dis { color: $muted; cursor: default; }
.trw .sw.dis .toggle { opacity: 0.45; }
.trw .dd.box { min-width: 0; flex: 0 0 120dp; width: 120dp; }
.trw .dd.box.wide { flex: 0 0 140dp; width: 140dp; }
/* the switch, and Copy PBR to Blinn beside it on a face with PBR (either side) */
.tside { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 28dp; height: 28dp; margin-top: 6dp; }
.tside .nbtn { flex: 0 0 auto; height: 28dp; line-height: 26dp; min-width: 0; padding: 0 10dp; font-size: $fontCaption; white-space: nowrap; }
.tswitch { display: flex; flex-direction: row; gap: 2dp; flex: 1 1 auto; min-width: 0; height: 28dp; box-sizing: border-box; padding: 2dp; border: 1dp $border; border-radius: 7dp; background-color: $chip; }
.tswitch .s { flex: 1 1 0; height: 22dp; line-height: 22dp; text-align: center; border-radius: 5dp; color: $muted; cursor: pointer; }
.tswitch .s:hover { background-color: $hover; color: $text; }
.tswitch .s.on { background-color: $selected; color: $text; font-weight: $weightStrong; }
.tswitch.ro .s { cursor: default; }
.tcard { display: flex; flex-direction: column; flex: 0 0 auto; margin-top: 4dp; } /* no box of its own: the group's head folds it */
.tmap { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 30dp; height: 30dp; }
/* the map the texture picker is open for: outlined while it is (decision 32); its own width, nothing moves */
.tmap.picking { margin: 0 -5dp; padding: 0 4dp; border: 1dp $accent; border-radius: 6dp; }
.tmap .lab { flex: 0 0 120dp; width: 120dp; display: flex; flex-direction: row; align-items: center; gap: 4dp; white-space: nowrap; overflow: hidden; }
.tmap .nm { flex: 1 1 0; min-width: 0; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.tmap .nm.none { color: $muted; }
.tmap .dd.box { min-width: 0; flex: 0 0 104dp; width: 104dp; }
.tth { flex: 0 0 22dp; width: 22dp; height: 22dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 4dp; cursor: pointer; }
.tth.empty { border: 1dp $border; }
.tth.ro { cursor: default; }
.tth .pic { width: 100%; height: 100%; border-radius: 3dp; }
.tswatch { flex: 0 0 22dp; width: 22dp; height: 22dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 5dp; cursor: pointer; }
.tswatch.ro { cursor: default; }
.tsep { flex: 0 0 1dp; height: 1dp; margin: 4dp 0 2dp 0; background-color: $border; }
/* Metallic in the label column, Roughness at the row's end */
.tnums .tnc { display: flex; flex-direction: row; align-items: center; gap: 8dp; }
.tnums .tnc + .tnc { margin-left: auto; }
.tnums .tnc + .tnc .lab { flex: 0 0 auto; width: auto; }
/* PBR: the material as a field (thumbnail, name, arrow); Save and Edit quiet words beside it */
.tpick { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 40dp; height: 40dp; }
.qbtn { flex: 0 0 auto; height: 26dp; line-height: 26dp; padding: 0 8dp; border-radius: $radiusControl; color: $muted; cursor: pointer; white-space: nowrap; }
.qbtn:hover { background-color: $hover; color: $text; }
.mfield { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 1 1 0; min-width: 0; height: 34dp; box-sizing: border-box; padding: 0 8dp 0 3dp;
          border: 1dp $border; border-radius: 8dp; background-color: $field; cursor: pointer; }
.mfield:hover { border-color: $borderStrong; }
.mfield.picking, .mfield.picking:hover { border-color: $accent; }
.mfield.ro { cursor: default; background-color: transparent; }
.mfield .tth { flex: 0 0 28dp; width: 28dp; height: 28dp; border-radius: 6dp; }
.mfield .tth.split { decorator: linear-gradient(135deg, $borderStrong 50%, $chip 50%); } /* (several materials: two halves) */
.mfield .nm { flex: 1 1 0; min-width: 0; font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
/* Placement: Scale H, Scale V, Offset H, Offset V, Rotation across, a row per map */
.thd { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 20dp; height: 20dp; margin-top: 4dp; font-size: $fontCaption; color: $muted; }
.thd .lab, .tpr .lab { flex: 0 0 108dp; width: 108dp; }
.thd .c { flex: 1 1 0; min-width: 0; text-align: center; white-space: nowrap; }
.tpr { display: flex; flex-direction: row; align-items: center; gap: 4dp; flex: 0 0 30dp; height: 30dp; }
.tpr .lab { display: flex; flex-direction: row; align-items: center; gap: 4dp; white-space: nowrap; overflow: hidden; }
.tpr .field { flex: 1 1 0; min-width: 0; height: 26dp; padding: 0 6dp; line-height: 24dp; }
.tpr .field input { text-align: right; }
.tpr .field.ro { background-color: transparent; }
.tpr .field.ro input { color: $muted; }
/* Media: what plays, its address and how, then its three buttons */
.tmedia { display: flex; flex-direction: row; align-items: center; gap: 10dp; flex: 0 0 auto; padding: 6dp 0; }
.tmedia .tile { flex: 0 0 80dp; width: 80dp; height: 46dp; display: flex; align-items: center; justify-content: center; border-radius: 6dp; background-color: $selected; }
.tmedia .tile .ic { width: 16dp; height: 16dp; decorator: llimage(NewUI_Play_Icon solid); image-color: $text; }
.tmedia .tx { display: flex; flex-direction: column; flex: 1 1 0; min-width: 0; gap: 2dp; }
.tmedia .tx .a { font-weight: $weightStrong; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.tmedia .tx .b { color: $muted; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.tbtns { display: flex; flex-direction: row; flex-wrap: wrap; gap: 8dp; flex: 0 0 auto; padding: 4dp 0; }
.tbtns .nbtn { min-width: 0; padding: 0 10dp; }
/* the banner over the world while Blinn-Phong is previewed: top centre of the screen (the controller places it) */
/* Content (board 33e): New script and Permissions… first, Reset scripts as a link at the right; the items as Inventory's
   22 dp rows (in the page's flow here: no virtual list), the kind or a script's state at the row's end; the drop line */
.crow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; }
/* (a flex box lays out elements only: its words are a <span>) */
.crow .nbtn { display: flex; flex-direction: row; align-items: center; gap: 6dp; min-width: 0; padding: 0 10dp; }
.crow .nbtn .ic { width: 12dp; height: 12dp; flex: 0 0 12dp; decorator: llimage(NewUI_Add_Icon solid); image-color: $text; }
.crow .nbtn.off .ic { image-color: $muted; }
.crow .spacer { flex: 1 1 0; }
.clist { display: flex; flex-direction: column; flex: 0 0 auto; }
.clist .vrow { position: relative; left: auto; right: auto; flex: 0 0 22dp; }
.clist .vrow .kind { flex: 0 0 auto; color: $muted; font-size: $fontCaption; white-space: nowrap; }
.clist .vrow .pm { flex: 0 0 auto; display: flex; flex-direction: row; gap: 3dp; }
.clist .vrow .pm div { width: 13dp; height: 13dp; flex: 0 0 13dp; image-color: $muted; }
.clist .pm .nocopy { decorator: llimage(NewUI_NoCopy_Icon solid); }
.clist .pm .nomod { decorator: llimage(NewUI_NoModify_Icon solid); }
.clist .pm .notrans { decorator: llimage(NewUI_NoTransfer_Icon solid); }
.cdrop { display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4dp; flex: 0 0 auto; margin-top: 10dp;
         padding: 20dp 12dp; border: 1dp $borderStrong; border-radius: 10dp; text-align: center; }
.cdrop .ic { width: 16dp; height: 16dp; flex: 0 0 16dp; decorator: llimage(NewUI_Download_Icon solid); image-color: $muted; }
.cdrop .t { font-weight: $weightStrong; color: $text; }
.cdrop .h { color: $muted; font-size: $fontCaption; }
.cdrop.off .t { color: $muted; }
/* Links (board 33f): the filter with Link / Unlink beside it; the links and the faces of one link as Inventory's 22 dp
   rows (.clist: in the page's flow), the faces' columns under a caption head */
.lfrow { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 0 0 28dp; height: 28dp; }
.lfrow .wsearch { flex: 1 1 0; min-width: 0; height: 26dp; }
.lfrow .nbtn { min-width: 0; padding: 0 10dp; }
.lfrow .gdd.ctype { height: 26dp; }
.clist .vrow .crename { flex: 1 1 0; min-width: 0; height: 20dp; padding: 0 4dp; border: 1dp $borderStrong; border-radius: 4dp; background-color: $field; }
.lfrow .gdd.ctype.on { font-weight: $weightStrong; }
.gh .cnt { flex: 0 0 auto; color: $muted; font-size: $fontCaption; }
.clist .vrow .lno { flex: 0 0 20dp; width: 20dp; text-align: right; color: $muted; font-size: $fontCaption; }
.clist .vrow.off .label { color: $muted; }
.clist .vrow .tag { flex: 0 0 auto; color: $muted; font-size: $fontCaption; }
.fhd { display: flex; flex-direction: row; align-items: center; gap: 6dp; flex: 0 0 20dp; height: 20dp; padding: 0 8dp; margin-top: 2dp;
       font-size: $fontCaption; color: $muted; white-space: nowrap; }
.fhd .lno { flex: 0 0 20dp; width: 20dp; text-align: right; }
.fhd .label { flex: 1 1 0; }
.fth { flex: 0 0 18dp; width: 18dp; height: 18dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 4dp; }
.fth .pic { width: 100%; height: 100%; border-radius: 3dp; }
.fsw { flex: 0 0 14dp; width: 14dp; height: 14dp; box-sizing: border-box; border: 1dp $borderStrong; border-radius: 3dp; }
.fty { flex: 0 0 76dp; width: 76dp; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.fal { flex: 0 0 44dp; width: 44dp; color: $muted; font-size: $fontCaption; white-space: nowrap; }
/* Create (board 33g): the shapes, four to a row, a picture over its name; the chosen one in the accent */
#ecr { display: flex; flex-direction: column; gap: 2dp; flex: 1 1 0; min-height: 0; padding: 2dp 2dp 8dp 2dp; overflow-y: auto; }
#ecr .gh { cursor: default; }
.shg { display: flex; flex-direction: row; flex-wrap: wrap; gap: 6dp; margin: 4dp 0 10dp; }
.shp { display: flex; flex-direction: column; align-items: center; justify-content: center; gap: 4dp; width: 23.5%; height: 52dp; box-sizing: border-box;
       border: 1dp $border; border-radius: $radiusControl; color: $text; font-size: $fontCaption; cursor: pointer; }
.shp:hover { background-color: $hover; }
.shp.on { border-color: $accent; background-color: $selected; }
.shp .pic { width: 20dp; height: 20dp; image-color: $text; }
.lhint { display: block; flex: 0 0 auto; margin-top: 6dp; color: $muted; font-size: $fontCaption; line-height: 16dp; }
.lhint.pamb { margin-top: 0; margin-bottom: 4dp; } /* (under the probe's Ambiance: why it shows nothing now) */
#ebanner, #egbanner { position: absolute; display: flex; flex-direction: row; align-items: center; gap: 12dp; height: 32dp; box-sizing: border-box; padding: 0 14dp;
           border: 1dp $borderStrong; border-radius: 16dp; background-color: $solidRaised; white-space: nowrap; pointer-events: auto; z-index: 10; }
#ebanner .bt, #egbanner .bt { font-weight: $weightStrong; color: $text; }
body.window.popped #ebanner, body.window.popped #egbanner { display: none; }
</style></head><body><div data-model="edit" class="wframe">
<whead/>
<div id="ebody" class="wbody" data-event-mousedown="edev('body')">
  <!-- the path to what is selected (boards 33, 33j, 33l): linkset › link › faces; an earlier step selects it whole -->
  <div class="ehead" data-if="!nothing"><div class="cube"></div>
    <div class="crw" data-for="c : crumbs"><div class="sep" data-if="c.sep"></div><span class="cr" data-class-cur="c.cur" data-attr-title="c.tip" data-event-click="edev('crumb', c.level)">{{c.label}}</span></div>
    <span class="lk" data-if="where != ''">{{where}}</span><div class="spacer"></div><div class="hbtn" data-if="canLink" tipw="Link the selected objects; the last one selected becomes the root (Ctrl+L)" data-event-click="edev('link')">Link</div><div class="hbtn" data-if="canUnlink" title="Unlink the selection (Ctrl+Shift+L)" data-event-click="edev('unlink')">Unlink</div></div>
  <div class="trow">
    <div class="tseg"><div class="tsg" data-for="t : tools" data-class-on="t.on" data-attr-tt="t.label" data-attr-tw="t.what" data-attr-tk="t.key" data-attr-tl="t.line" data-event-click="edev('tool', it_index)">{{t.label}}</div></div>
    <div id="ecreate" class="nbtn" data-class-on="creating" tt="Create" tw="A click in the world places a new shape, or a copy of the selection." tk="Ctrl B" tl="again or a second press: back to editing · Esc: back to editing, or closes when building began here" data-event-click="edev('create')">+ Create</div>
  </div>
  <!-- what a click selects, the arrows that step it (classic's stepping), the grid at the right -->
  <div class="orow" data-if="!creating">
    <div class="tseg scope">
      <div class="tsg" data-class-on="scope == 0" tipw="A click in the world selects the whole linkset" data-event-click="edev('scope', 0)">Linkset</div>
      <div class="tsg" data-class-on="scope == 1" title="A click selects one link" data-event-click="edev('scope', 1)">Link</div>
      <div class="tsg" data-class-on="scope == 2" tipw="Click a face to select it; Shift+click to select more faces" data-event-click="edev('scope', 2)">Face</div>
    </div>
    <div class="arw" data-if="scopeSteps &amp;&amp; !nothing" data-attr-tipw="scope == 2 ? 'Previous face, back into the previous link from the first (Ctrl+,). Shift adds it' : 'Previous link (Ctrl+,). Shift adds it'" data-event-click="edev('step', 0, -1)"><div class="ic"></div></div>
    <div class="arw" data-if="scopeSteps &amp;&amp; !nothing" data-attr-tipw="scope == 2 ? 'Next face, on into the next link after the last (Ctrl+.). Shift adds it' : 'Next link (Ctrl+.). Shift adds it'" data-event-click="edev('step', 0, 1)"><div class="ic nx"></div></div>
    <div class="spacer"></div>
    <div id="egrid" class="gdd wmenukeep" data-if="optGrid" tipw="The grid: World, Local or Reference (the move and rotate arrows follow it too), Snap to grid, Grid options" data-event-mousedown="edev('grid')"><span class="m">Grid</span><span>{{gridMode}}</span><div class="cv"></div></div>
  </div>
  <div class="orow o2" data-if="!creating &amp;&amp; (optBoth || optStretch || hint != '')">
    <div class="sw" data-if="optBoth" data-event-click="edev('both')"><div class="toggle" data-class-on="both"><div class="knob"></div></div><span>Both sides</span></div>
    <div class="sw" data-if="optStretch" data-event-click="edev('stretch')"><div class="toggle" data-class-on="stretch"><div class="knob"></div></div><span>Stretch textures</span></div>
    <span class="hint" data-if="hint != ''">{{hint}}</span>
  </div>
  <!-- Create (board 33g): Keep Create on and the hint; the shapes; Copy selection with its switch and two options -->
  <div class="orow o2" data-if="creating">
    <div class="sw" tipw="Stay in Create after placing an object (off: back to Move with the new object selected)" data-event-click="edev('keepCreate')"><div class="toggle" data-class-on="keepCreate"><div class="knob"></div></div><span>Keep Create on</span></div>
    <span class="hint">Click in the world to place a shape</span>
  </div>
  <!-- Grid options (board 40c): the settings classic's Grid options window sets, the same ones, in place under the options
       line; each control's tip card (tt/tw/tlo/thi/tk/tl, camera mode's format) shows after a rest (syncTip) -->
  <div class="gband" data-if="optGridLink &amp;&amp; gridOpen">
    <div class="gbr">
      <div class="gc" tt="Step" tw="The size of one grid square, and of each snap." tlo="0.01 m · fine" thi="5 m · coarse"><span class="lb">Step</span><div class="field gf"><input id="eg-res" class="bare" type="text" maxlength="8" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')" data-value="gridRes"/><span class="u">m</span></div></div>
      <div class="gchips"><span class="chip gch" data-class-on="gridStepAt == 0" data-event-click="edev('gridStep', 0)">0.01</span><span class="chip gch" data-class-on="gridStepAt == 1" data-event-click="edev('gridStep', 1)">0.05</span><span class="chip gch" data-class-on="gridStepAt == 2" data-event-click="edev('gridStep', 2)">0.1</span><span class="chip gch" data-class-on="gridStepAt == 3" data-event-click="edev('gridStep', 3)">0.25</span><span class="chip gch" data-class-on="gridStepAt == 4" data-event-click="edev('gridStep', 4)">0.5</span><span class="chip gch" data-class-on="gridStepAt == 5" data-event-click="edev('gridStep', 5)">1</span></div>
    </div>
    <div class="gbr">
      <div class="gc" tt="Extents" tw="How far from the selection the grid is drawn." tlo="1 m" thi="50 m"><span class="lb">Extents</span><div class="field gf"><input id="eg-size" class="bare" type="text" maxlength="8" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')" data-value="gridSize"/><span class="u">m</span></div></div>
      <div class="gc gop" tt="Opacity" tw="How strongly the grid lines show." tlo="0 % · hidden" thi="100 % · solid"><span class="lb">Opacity</span><input type="range" class="range" min="0" max="1" step="0.05" data-attr-value="gridOpacity" data-event-change="edev('gridOpacity', ev.value)"/><span class="gval">{{gridOpacityText}} %</span></div>
    </div>
    <div class="gbr">
      <div class="gc" tt="Finer up close" tw="Snaps to fractions of a step as the camera nears." tk="Click" tl="on or off · finest: 1/2 to 1/32"><div class="sw" data-event-click="edev('gridSub')"><div class="toggle" data-class-on="gridSub"><div class="knob"></div></div><span>Finer up close</span></div><span class="lb">to</span><div id="egfin" class="dd box gfin wmenukeep" data-class-off="!gridSub" data-event-mousedown="edev('gridFinest')"><span class="t">{{gridFinest}}</span><div class="cv"></div></div></div>
      <div class="spacer"></div>
      <div class="gc gnow" tt="Snap now" tw="The step the snap uses at the camera's distance now." tk="Read only" tl="changes as the camera moves"><span class="lb">snaps to</span><span class="gv">{{gridSnapNow}} m</span><span class="lb">here</span></div>
    </div>
    <div class="gbr">
      <div class="gc" tt="Snap under the pointer" tw="Snaps to the grid point under the pointer, not the one nearest the object." tk="Click" tl="on or off"><div class="sw" data-event-click="edev('gridMouse')"><div class="toggle" data-class-on="gridMouse"><div class="knob"></div></div><span>Snap under the pointer</span></div></div>
      <div class="gc" tt="Cross sections" tw="Lights where the grid's plane cuts through objects." tk="Click" tl="on or off"><div class="sw" data-event-click="edev('gridCross')"><div class="toggle" data-class-on="gridCross"><div class="knob"></div></div><span>Cross sections</span></div></div>
    </div>
    <div class="gbr" data-if="gridRefOn">
      <div class="gc" tt="Reference" tw="The object the grid lines up with in Reference mode." tk="Pick in world" tl="click an object · Shift+G uses the selection"><span class="lb">Reference</span><span class="chip gref"><span class="gri"></span><span>{{gridRefName}}</span></span><div class="nbtn gpick" data-class-on="gridPicking" data-event-click="edev('gridPick')"><span class="gpi"></span><span data-if="!gridPicking">Pick in world</span><span data-if="gridPicking">Cancel picking</span></div></div>
    </div>
  </div>
  <div id="ecr" data-if="creating">
    <div class="gh"><span class="t">Shape</span></div>
    <div class="shg"><div class="shp" data-for="s : shapes" data-class-on="s.on" data-event-click="edev('createShape', it_index)"><div class="pic" data-style-decorator="s.icon"></div><span>{{s.label}}</span></div></div>
    <div class="gh"><span class="t">Copy selection</span><div class="spacer"></div>
      <div class="toggle" data-class-on="copySel" tipw="A click places a copy of what is selected instead of a new shape" data-event-click="edev('copySel')"><div class="knob"></div></div></div>
    <div class="orow o2" data-if="copySel">
      <div class="sw" tipw="The copy's center lands on the surface clicked (off: its edge rests on it)" data-event-click="edev('copyCenter')"><div class="toggle" data-class-on="copyCenter"><div class="knob"></div></div><span>Center the copy</span></div>
      <div class="sw" tipw="The copy turns to the surface clicked (off: it keeps the original's rotation)" data-event-click="edev('copyRotate')"><div class="toggle" data-class-on="copyRotate"><div class="knob"></div></div><span>Turn it to the surface</span></div>
    </div>
    <span class="lhint">{{createNote}}</span>
  </div>
  <div class="tabs" data-if="!creating"><div class="tab" data-for="t : tabs" data-class-on="t.on" data-event-click="edev('tab', it_index)">{{t.label}}</div></div>
  <div id="ep" data-if="!creating">
    <div class="empty" data-if="nothing">{{nothingText}}</div>
    <!-- Features: Light -->
    <div class="gh" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; lightShown" data-event-click="edev('fold', 6)">
      <div class="chev" data-class-down="lightOn &amp;&amp; lightOpen"></div><span class="t">Light</span><span class="why" data-if="featRO">{{featWhy}}</span>
      <div class="spacer"></div>
      <div class="toggle" data-class-on="lightOn" data-class-dis="featRO" data-attr-title="featWhy" data-event-click="edev('fswitch', 0)"><div class="knob"></div></div>
    </div>
    <div class="rows" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; lightShown &amp;&amp; lightOn &amp;&amp; lightOpen">
      <div class="ng">
        <div class="nc"><span class="lab">Color</span><div class="swatch" data-class-ro="featRO" data-style-background-color="lightColour" data-attr-title="featWhy" data-event-click="edev('colour')"></div></div>
        <div class="nc" data-for="n : lightNums"><span class="lab">{{n.label}}</span><div class="field" data-class-ro="featRO" data-attr-title="featWhy"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="featRO" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')"/></div></div>
      </div>
      <div class="grw"><span class="lab">Projects</span><div class="well" data-class-ro="featRO" title="Choose a texture to project" data-event-click="edev('projector')"><div class="pic" data-if="projOn" data-style-decorator="projPic"></div></div><span class="who">{{projText}}</span></div>
      <div class="ng" data-if="projOn">
        <div class="nc" data-for="n : projNums"><span class="lab">{{n.label}}</span><div class="field" data-class-ro="featRO" data-attr-title="featWhy"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="featRO" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')"/></div></div>
      </div>
    </div>
    <!-- Features: Flexible path -->
    <div class="gh" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; flexShown" data-event-click="edev('fold', 7)">
      <div class="chev" data-class-down="flexOn &amp;&amp; flexOpen"></div><span class="t">Flexible path</span>
      <div class="spacer"></div>
      <div class="toggle" data-class-on="flexOn" data-class-dis="featRO" data-attr-title="featWhy" data-event-click="edev('fswitch', 1)"><div class="knob"></div></div>
    </div>
    <div class="rows" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; flexShown &amp;&amp; flexOn &amp;&amp; flexOpen">
      <div class="ng">
        <div class="nc" data-for="n : flexNums"><span class="lab">{{n.label}}</span><div class="field" data-class-ro="featRO" data-attr-title="featWhy"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="featRO" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')"/></div></div>
      </div>
      <div class="frow"><span class="lab">Force</span>
        <div class="fa" data-for="n : forceNums"><span class="axb" data-class-x="it_index == 0" data-class-y="it_index == 1" data-class-z="it_index == 2">{{n.label}}</span><div class="field" data-class-ro="featRO"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="featRO" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')"/></div></div>
      </div>
    </div>
    <!-- Features: Reflection probe -->
    <div class="gh" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; probeShown" data-event-click="edev('fold', 8)">
      <div class="chev" data-class-down="probeOn &amp;&amp; probeOpen"></div><span class="t">Reflection probe</span>
      <div class="spacer"></div>
      <div class="toggle" data-class-on="probeOn" data-class-dis="featRO" data-attr-title="featWhy" data-event-click="edev('fswitch', 2)"><div class="knob"></div></div>
    </div>
    <div class="rows" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; probeShown &amp;&amp; probeOn &amp;&amp; probeOpen">
      <div class="grw"><span class="lab">Shape</span>
        <div class="seg2" data-class-ro="featRO || probeMirror.on"><span class="s" data-class-on="probeBox" data-event-click="edev('probeShape', 0)">Box</span><span class="s" data-class-on="!probeBox" data-event-click="edev('probeShape', 1)">Sphere</span></div></div>
      <div class="ng">
        <div class="nc" data-for="n : probeNums"><span class="lab">{{n.label}}</span><div class="field" data-class-ro="featRO || probeMirror.on" data-attr-title="featWhy"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="featRO || probeMirror.on" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')"/></div></div>
      </div>
      <span class="lhint pamb" data-if="probeAmbNote != ''">{{probeAmbNote}}</span>
      <div class="grw sale2">
        <div class="sw" data-class-dis="!probeDynamic.enabled" data-event-click="edev('probeFlag', 0)"><div class="toggle" data-class-on="probeDynamic.on"><div class="knob"></div></div><span>Dynamic</span></div>
        <div class="sw" data-if="mirrors" data-class-dis="!probeMirror.enabled" data-event-click="edev('probeFlag', 1)"><div class="toggle" data-class-on="probeMirror.on"><div class="knob"></div></div><span>Mirror</span></div>
      </div>
    </div>
    <!-- Features: Physics -->
    <div class="gh" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; physShown" data-event-click="edev('fold', 9)">
      <div class="chev" data-class-down="physOpen"></div><span class="t">Physics</span><span class="why" data-if="physRO">{{featWhy}}</span>
      <div class="spacer"></div>
    </div>
    <div class="rows" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; physShown &amp;&amp; physOpen">
      <div class="ng">
        <div class="nc"><span class="lab">Shape</span><div id="ephys" class="dd box wmenukeep" data-class-off="physRO" data-event-mousedown="edev('physShape')"><span class="t">{{physShape}}</span><div class="cv"></div></div></div>
        <div class="nc"><span class="lab">Material</span><div id="emat" class="dd box wmenukeep" data-class-off="physRO" data-event-mousedown="edev('material')"><span class="t">{{material}}</span><div class="cv"></div></div></div>
        <div class="nc" data-for="n : physNums"><span class="lab" data-attr-title="n.tip">{{n.label}}</span><div class="field" data-class-ro="physRO" data-attr-title="physRO ? featWhy : n.tip"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="physRO" data-event-focus="edev('focus')" data-event-blur="edev('feat')" data-event-mousescroll="edev('wheel')"/></div></div>
      </div>
      <div class="pview" data-event-click="edev('physView')"><span>Show the physics shape while editing</span><div class="spacer"></div><div class="toggle" data-class-on="physView"><div class="knob"></div></div></div>
    </div>
    <!-- Features: Animated mesh -->
    <div class="gh" data-if="tab == 2 &amp;&amp; !nothing &amp;&amp; animShown">
      <div class="nodot"></div><span class="t">Animated mesh</span>
      <div class="spacer"></div>
      <div class="toggle" data-class-on="animated.on" data-class-dis="!animated.enabled" data-event-click="edev('fswitch', 3)"><div class="knob"></div></div>
    </div>
    <!-- General: the untitled group -->
    <div class="grw" data-if="tab == 0 &amp;&amp; !nothing"><span class="lab">Name</span>
      <div class="field" data-class-ro="gNameRO" data-attr-title="gWhy"><input id="eg-name" class="bare" type="text" maxlength="63" data-value="gName" data-attrif-disabled="gNameRO" data-event-focus="edev('focus')" data-event-blur="edev('text')"/></div></div>
    <div class="grw" data-if="tab == 0 &amp;&amp; !nothing"><span class="lab">Description</span>
      <div class="field" data-class-ro="gNameRO" data-attr-title="gWhy"><input id="eg-desc" class="bare" type="text" maxlength="127" placeholder="Description" data-value="gDesc" data-attrif-disabled="gNameRO" data-event-focus="edev('focus')" data-event-blur="edev('text')"/></div></div>
    <div class="grw" data-if="tab == 0 &amp;&amp; !nothing"><span class="lab">Creator</span><span class="who" data-class-link="creatorLink" data-event-click="edev('who', 0)">{{creator}}</span></div>
    <div class="grw" data-if="tab == 0 &amp;&amp; !nothing"><span class="lab">Owner</span><span class="who" data-class-link="ownerLink" data-event-click="edev('who', 1)">{{owner}}</span></div>
    <div class="grw" data-if="tab == 0 &amp;&amp; !nothing"><span class="lab">Group</span><span class="who" data-class-link="groupLink" data-event-click="edev('who', 2)">{{group}}</span>
      <span class="lnk" data-if="groupChange" data-event-click="edev('groupChange')">Change&#8230;</span>
      <div class="nbtn" data-if="deed" data-event-click="edev('deed')">Deed</div>
      <div class="spacer"></div>
      <div class="sw" data-class-dis="!share.enabled" data-event-click="edev('share')"><div class="toggle" data-class-on="share.on &amp;&amp; !share.mixed" data-class-mixed="share.mixed"><div class="knob"></div></div><span>Share</span></div></div>
    <!-- When clicked -->
    <div class="gh" data-if="tab == 0 &amp;&amp; !nothing" data-event-click="edev('fold', 3)">
      <div class="chev" data-class-down="clickOpen"></div><span class="t">When clicked</span>
      <div class="spacer"></div>
    </div>
    <div class="grw" data-if="tab == 0 &amp;&amp; !nothing &amp;&amp; clickOpen"><span class="lab">Click to</span>
      <div id="eclick" class="dd wmenukeep" data-class-off="clickRO" data-attr-title="gWhy" data-event-mousedown="edev('clickMenu')"><span>{{clickTo}}</span><div class="cv"></div></div></div>
    <!-- Permissions -->
    <div class="gh" data-if="tab == 0 &amp;&amp; !nothing" data-event-click="edev('fold', 4)">
      <div class="chev" data-class-down="permOpen"></div><span class="t">Permissions</span>
      <div class="spacer"></div>
    </div>
    <div class="rows" data-if="tab == 0 &amp;&amp; !nothing &amp;&amp; permOpen">
      <span class="sent">{{permOwner}}</span>
      <div class="pg rowh"><span class="lab"></span><span class="c">Move</span><span class="c">Copy</span><span class="c">Modify</span><span class="c">Transfer</span></div>
      <div class="pg"><span class="lab">Anyone</span><div class="c" data-for="c : anyone"><div class="cbx" data-if="c.show" data-class-on="c.on &amp;&amp; !c.mixed" data-class-mixed="c.mixed" data-class-dis="!c.enabled" data-event-click="edev('perm', 0, it_index)"></div></div></div>
      <div class="pg"><span class="lab">Next owner</span><div class="c" data-for="c : nextOwner"><div class="cbx" data-if="c.show" data-class-on="c.on &amp;&amp; !c.mixed" data-class-mixed="c.mixed" data-class-dis="!c.enabled" data-event-click="edev('perm', 1, it_index)"></div></div></div>
      <span class="sent" data-if="permNext != ''">{{permNext}}</span>
    </div>
    <!-- Sale and search -->
    <div class="gh" data-if="tab == 0 &amp;&amp; !nothing" data-event-click="edev('fold', 5)">
      <div class="chev" data-class-down="saleOpen"></div><span class="t">Sale and search</span>
      <div class="spacer"></div>
    </div>
    <div class="rows" data-if="tab == 0 &amp;&amp; !nothing &amp;&amp; saleOpen">
      <div class="grw sale2">
        <div class="sw" data-class-dis="!forSale.enabled" data-event-click="edev('forSale')"><div class="toggle" data-class-on="forSale.on &amp;&amp; !forSale.mixed" data-class-mixed="forSale.mixed"><div class="knob"></div></div><span>For sale</span></div>
        <div class="sw" data-class-dis="!search.enabled" data-event-click="edev('search')"><div class="toggle" data-class-on="search.on &amp;&amp; !search.mixed" data-class-mixed="search.mixed"><div class="knob"></div></div><span>Show in search</span></div>
      </div>
      <div class="grw" data-if="forSale.on"><span class="lab">Price</span>
        <div class="field price" data-class-ro="priceRO"><input id="eg-price" class="bare" type="text" maxlength="10" data-value="price" data-attrif-disabled="priceRO" data-event-focus="edev('focus')" data-event-blur="edev('text')"/></div><span class="unit">L$</span></div>
      <div class="grw" data-if="forSale.on"><span class="lab">Sell</span>
        <div id="ekind" class="dd wmenukeep" data-class-off="kindRO" data-event-mousedown="edev('kindMenu')"><span>{{saleKind}}</span><div class="cv"></div></div></div>
      <span class="warn" data-if="forSale.on &amp;&amp; saleWarn != ''">{{saleWarn}}</span>
    </div>
    <!-- Placement -->
    <div class="gh" data-if="tab == 1 &amp;&amp; !nothing" data-event-click="edev('fold', 0)">
      <div class="chev" data-class-down="placeOpen"></div><span class="t">Placement</span><span class="why" data-if="placeLocked">{{placeWhy}}</span>
      <div class="spacer"></div>
      <div class="nbtn" title="Copy position, size and rotation" data-event-click="edev('copy', -1)"><div class="ic cp"></div><span>Copy</span></div>
      <div class="nbtn" title="Paste position, size and rotation" data-class-off="placeLocked" data-event-click="edev('paste', -1)"><div class="ic ps"></div><span>Paste</span></div>
    </div>
    <div class="plrow axes" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; placeOpen"><div class="lab"></div><div class="ax"><span class="axb x">X</span></div><div class="ax"><span class="axb y">Y</span></div><div class="ax"><span class="axb z">Z</span></div><span class="unit"></span><div class="rbtns"><div class="rbtn"></div><div class="rbtn"></div></div></div>
    <div class="rows" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; placeOpen">
    <div class="plrow" data-for="r : place">
      <div class="lab"><span>{{r.label}}</span></div>
      <div class="field" data-for="c : r.cells" data-class-ro="r.locked" data-attr-title="r.why"><input class="bare" type="text" maxlength="16" data-attr-id="c.id" data-value="c.text" data-attrif-disabled="r.locked" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/></div>
      <span class="unit">{{r.unit}}</span>
      <div class="rbtns"><div class="rbtn" data-attr-title="r.copyTip" data-event-click="edev('rowCopy', it_index)"><div class="ic cp"></div></div><div class="rbtn" data-class-off="r.locked" data-attr-title="r.pasteTip" data-event-click="edev('rowPaste', it_index)"><div class="ic ps"></div></div></div>
    </div>
    </div>
    <span class="lhint" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; placeOpen &amp;&amp; manyNote != ''">{{manyNote}}</span>
    <!-- Behaviour -->
    <div class="gh" data-if="tab == 1 &amp;&amp; !nothing" data-event-click="edev('fold', 1)">
      <div class="chev" data-class-down="behaveOpen"></div><span class="t">Behavior</span><span class="why" data-if="behaveLocked">{{behaveWhy}}</span>
      <div class="spacer"></div>
    </div>
    <div class="flags" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; behaveOpen">
      <div class="fl" data-for="f : flags" data-class-dis="!f.enabled" data-attr-title="behaveWhy" data-event-click="edev('flag', it_index)"><div class="toggle" data-class-on="f.on &amp;&amp; !f.mixed" data-class-mixed="f.mixed"><div class="knob"></div></div><span>{{f.label}}</span></div>
    </div>
    <!-- Shape -->
    <div class="gh" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; shapeOn" data-event-click="edev('fold', 2)">
      <div class="chev" data-class-down="shapeOpen"></div><span class="t">Shape</span><span class="why" data-if="shapeLocked">{{shapeWhy}}</span>
      <div class="spacer"></div>
    </div>
    <div class="srw" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; shapeOn &amp;&amp; shapeOpen">
      <span class="lab">Type</span>
      <div id="etype" class="dd box wmenukeep" data-class-off="shapeLocked || mesh" data-attr-title="shapeWhy" data-event-mousedown="edev('type')"><span class="t">{{shapeType}}</span><div class="cv"></div></div>
      <div class="gap"></div>
      <span class="lab" data-if="!sculpt &amp;&amp; !mesh">Hollow %</span>
      <div class="field" data-if="!sculpt &amp;&amp; !mesh" data-class-ro="shapeLocked"><input id="es-hollow" class="bare" type="text" maxlength="8" data-value="hollow" data-attrif-disabled="shapeLocked" data-event-focus="edev('focus')" data-event-blur="edev('shape')" data-event-mousescroll="edev('wheel')"/></div>
    </div>
    <div class="srw" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; shapeOn &amp;&amp; shapeOpen &amp;&amp; holeOn">
      <span class="lab">Hole</span>
      <div id="ehole" class="dd box wmenukeep" data-class-off="shapeLocked" data-event-mousedown="edev('hole')"><span class="t">{{hole}}</span><div class="cv"></div></div>
    </div>
    <span class="note" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; shapeOn &amp;&amp; shapeOpen &amp;&amp; sculpt">{{sculptText}}</span>
    <div class="rows" data-if="tab == 1 &amp;&amp; !nothing &amp;&amp; shapeOn &amp;&amp; shapeOpen">
    <div class="srows" data-for="r : shape">
      <div class="shd" data-if="r.kind == 0"><span class="lab"></span><span class="c">{{r.a}}</span><span class="c">{{r.b}}</span></div>
      <div class="srw" data-if="r.kind == 1">
        <span class="lab">{{r.label}}</span>
        <div class="field" data-class-ro="shapeLocked || r.readOnly"><input class="bare" type="text" maxlength="10" data-attr-id="r.ida" data-value="r.a" data-attrif-disabled="shapeLocked || r.readOnly" data-event-focus="edev('focus')" data-event-blur="edev('shape')" data-event-mousescroll="edev('wheel')"/></div>
        <div class="field" data-class-ro="shapeLocked || r.readOnly"><input class="bare" type="text" maxlength="10" data-attr-id="r.idb" data-value="r.b" data-attrif-disabled="shapeLocked || r.readOnly" data-event-focus="edev('focus')" data-event-blur="edev('shape')" data-event-mousescroll="edev('wheel')"/></div>
      </div>
      <div class="srw" data-if="r.kind == 2">
        <span class="lab">{{r.label}}</span>
        <div class="field" data-class-ro="shapeLocked || r.readOnly"><input class="bare" type="text" maxlength="10" data-attr-id="r.ida" data-value="r.a" data-attrif-disabled="shapeLocked || r.readOnly" data-event-focus="edev('focus')" data-event-blur="edev('shape')" data-event-mousescroll="edev('wheel')"/></div>
      </div>
    </div>
    </div>
    <!-- Texture: Glow and Hide water, one row, no group (nothing to fold); a read-only selection says why first -->
    <div class="twhy" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; texRO">{{texWhy}}</div>
    <div class="trw surf" data-if="tab == 3 &amp;&amp; !nothing">
      <div class="lab"><div class="dot" data-if="glow.changed"></div><div class="nodot" data-if="!glow.changed"></div><span>Glow</span></div>
      <div class="field" data-class-ro="texRO" data-attr-title="texWhy"><input id="et-glow" class="bare" type="text" maxlength="10" data-value="glow.text" data-attrif-disabled="texRO" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/></div>
      <div class="spacer"></div>
      <div class="sw" data-class-dis="!hideWater.enabled" data-attr-title="hideWaterWhy" data-event-click="edev('hideWater')"><div class="toggle" data-class-on="hideWater.on &amp;&amp; !hideWater.mixed" data-class-mixed="hideWater.mixed"><div class="knob"></div></div><span>Hide water</span></div>
    </div>
    <!-- Texture: Material -->
    <div class="gh" data-if="tab == 3 &amp;&amp; !nothing" data-event-click="edev('fold', 11)">
      <div class="chev" data-class-down="matOpen"></div><span class="t">Material</span>
      <div class="spacer"></div>
    </div>
    <div class="rows" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; matOpen">
      <div class="tside">
      <div class="tswitch" data-class-ro="texRO"><span class="s" data-class-on="pbr" data-event-click="edev('side', 0)">PBR</span><span class="s" data-class-on="!pbr" data-attr-title="bpTip" data-event-click="edev('side', 1)">Blinn-Phong</span></div>
        <div class="nbtn" data-if="bpTip != ''" data-class-off="texRO" tipw="Copy each selected face's PBR base color and normal textures (with tint, alpha mode and texture transforms) into its Blinn-Phong slots. The PBR material stays applied" data-event-click="edev('copyPbr')">Copy PBR to Blinn</div>
      </div>
      <div class="tcard">
        <div class="tpick" data-if="pbr">
          <div id="etmat" class="mfield" data-class-ro="matRO" data-class-picking="matPicking" data-attr-tipw="texWhy != '' ? texWhy : 'Choose a material from your inventory'" data-event-click="edev('pbrPick')"><div class="tth" data-class-empty="matEmpty" data-class-split="matMixed"><div class="pic" data-if="!matEmpty" data-style-decorator="matPic"></div></div><span class="nm">{{matName}}</span></div>
          <span class="qbtn" data-if="canSave" tipw="Save these faces' material, with what is changed here, to your inventory as a new material" data-event-click="edev('matSave')">Save</span>
          <span class="qbtn" data-if="canEditMat" title="Edit this material in the material editor" data-event-click="edev('matEdit')">Edit</span>
        </div>
        <div class="twhy" data-if="pbr &amp;&amp; matWhy != ''">{{matWhy}}</div>
        <!-- the material's maps: one column of labels as every group, a thumbnail, the texture's name, the tint at the end -->
        <div class="rows" data-if="pbr &amp;&amp; mapsShown">
          <div class="tmap" data-for="m : pbrMaps" data-class-picking="m.picking">
            <div class="lab"><div class="dot" data-if="m.changed"></div><span>{{m.label}}</span></div>
            <div class="tth" data-attr-id="m.id" data-class-empty="m.empty" data-class-ro="texRO || pbrRO" data-attr-title="pbrWhy" data-event-click="edev('map', 0, it_index)"><div class="pic" data-if="!m.empty" data-style-decorator="m.pic"></div></div>
            <span class="nm" data-class-none="m.empty">{{m.name}}</span>
            <div class="tswatch" data-if="m.tintOn" title="Tint" data-class-ro="texRO || pbrRO" data-style-background-color="m.tint" data-event-click="edev('tint', 0, it_index)"></div>
          </div>
        </div>
        <div class="tsep" data-if="pbr &amp;&amp; mapsShown"></div>
        <div class="trw tnums" data-if="pbr &amp;&amp; mapsShown">
          <div class="tnc" data-for="n : metalNums"><div class="lab"><div class="dot" data-if="n.changed"></div><span>{{n.label}}</span></div><div class="field" data-class-ro="texRO || pbrRO" data-attr-title="pbrWhy"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')" data-attrif-disabled="texRO || pbrRO"/></div></div>
        </div>
        <div class="rows" data-if="!pbr">
          <div class="tmap" data-for="m : bpMaps" data-class-picking="m.picking">
            <div class="lab"><div class="dot" data-if="m.changed"></div><span>{{m.label}}</span></div>
            <div class="tth" data-attr-id="m.id" data-class-empty="m.empty" data-class-ro="texRO" data-event-click="edev('map', 1, it_index)"><div class="pic" data-if="!m.empty" data-style-decorator="m.pic"></div></div>
            <span class="nm" data-class-none="m.empty">{{m.name}}</span>
            <div class="tswatch" data-if="m.tintOn" title="Tint" data-class-ro="texRO" data-style-background-color="m.tint" data-event-click="edev('tint', 1, it_index)"></div>
            <div class="dd box wmenukeep" data-if="m.menuLabel != ''" data-attr-id="m.menuId" data-class-off="texRO" data-attr-title="m.menuLabel" data-event-mousedown="edev('mapMenu', it_index)"><span class="t">{{m.menu}}</span><div class="cv"></div></div>
          </div>
          <div class="ng" data-if="bpNums.size &gt; 0">
            <div class="nc" data-for="n : bpNums"><span class="lab">{{n.label}}</span><div class="field" data-class-ro="texRO" data-attr-title="texWhy"><input class="bare" type="text" maxlength="10" data-attr-id="n.id" data-value="n.text" data-attrif-disabled="texRO" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/></div></div>
          </div>
        </div>
        <div class="tsep" data-if="!pbr || pbrMapsOn"></div>
        <div class="trw" data-if="!pbr || pbrMapsOn">
          <div class="lab"><div class="dot" data-if="transp.changed"></div><span>Transparency</span></div>
          <div class="field pct" data-class-ro="texRO || (pbr &amp;&amp; pbrRO)" data-attr-title="pbr ? pbrWhy : texWhy"><input class="bare" type="text" maxlength="10" data-attr-id="transp.id" data-value="transp.text" data-attrif-disabled="texRO || (pbr &amp;&amp; pbrRO)" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/><span class="u">%</span></div>
          <div class="spacer"></div>
          <span class="lab2">Alpha</span>
          <div id="etalpha" class="dd box wmenukeep" data-class-off="alphaRO" data-attr-title="alphaWhy" data-event-mousedown="edev('alphaMenu')"><span class="t">{{alphaMode}}</span><div class="cv"></div></div>
        </div>
        <div class="trw" data-if="cutoffOn &amp;&amp; (!pbr || pbrMapsOn)">
          <div class="lab"><span>Alpha cutoff</span></div>
          <div class="field" data-class-ro="texRO || (pbr &amp;&amp; pbrRO)" data-attr-title="pbr ? pbrWhy : texWhy"><input class="bare" type="text" maxlength="10" data-attr-id="cutoff.id" data-value="cutoff.text" data-attrif-disabled="texRO || (pbr &amp;&amp; pbrRO)" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/></div>
        </div>
        <div class="trw" data-if="!pbr"><div class="sw" data-class-dis="!fullbright.enabled" data-attr-title="texWhy" data-event-click="edev('fullbright')"><div class="toggle" data-class-on="fullbright.on &amp;&amp; !fullbright.mixed" data-class-mixed="fullbright.mixed"><div class="knob"></div></div><span>Full Bright</span></div></div>
        <div class="trw" data-if="pbr &amp;&amp; pbrMapsOn"><div class="sw" data-class-dis="!doubleSided.enabled" data-attr-title="texWhy" data-event-click="edev('doubleSided')"><div class="toggle" data-class-on="doubleSided.on &amp;&amp; !doubleSided.mixed" data-class-mixed="doubleSided.mixed"><div class="knob"></div></div><span>Double sided</span></div></div>
      </div>
    </div>
    <!-- Texture: Placement -->
    <div class="gh" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; tplOn" data-event-click="edev('fold', 12)">
      <div class="chev" data-class-down="tplOpen"></div><span class="t">Placement</span>
      <div class="spacer"></div>
      <div class="nbtn" data-if="alignOn" title="Align current texture layers" data-event-click="edev('align')"><span>Align</span></div>
    </div>
    <div class="rows" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; tplOn &amp;&amp; tplOpen">
      <div class="trw" data-if="mappingOn">
        <div class="lab short"><span>Mapping</span></div>
        <div id="etexgen" class="dd box wmenukeep" data-class-off="texRO" data-attr-title="texWhy" data-event-mousedown="edev('texgen')"><span class="t">{{mapping}}</span><div class="cv"></div></div>
        <div class="spacer"></div>
        <div class="sw" data-if="syncOn" data-class-dis="!sync.enabled" data-event-click="edev('sync')"><div class="toggle" data-class-on="sync.on"><div class="knob"></div></div><span>Synchronize materials</span></div>
      </div>
      <div class="thd"><span class="lab"></span><span class="c">Scale H</span><span class="c">Scale V</span><span class="c">Offset H</span><span class="c">Offset V</span><span class="c">Rotation</span></div>
      <div class="tpr" data-for="r : tplace">
        <div class="lab" data-attr-title="r.tip"><div class="dot" data-if="r.changed"></div><div class="nodot" data-if="!r.changed"></div><span>{{r.label}}</span></div>
        <div class="field" data-for="c : r.cells" data-class-ro="r.locked" data-attr-title="r.why"><input class="bare" type="text" maxlength="12" data-attr-id="c.id" data-value="c.text" data-attrif-disabled="r.locked" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/></div>
      </div>
      <div class="trw" data-if="rpmOn">
        <div class="lab short"><div class="dot" data-if="rpm.changed"></div><span>Repeats per meter</span></div>
        <div class="field" data-class-ro="texRO" data-attr-title="texWhy"><input id="et-rpm" class="bare" type="text" maxlength="10" data-value="rpm.text" data-attrif-disabled="texRO" data-event-focus="edev('focus')" data-event-blur="edev('cell')" data-event-mousescroll="edev('wheel')"/></div>
        <div class="spacer"></div>
        <div class="sw" data-if="planarOn" data-class-dis="!planar.enabled" tipw="Align textures on all selected faces with the last selected face" data-event-click="edev('planar')"><div class="toggle" data-class-on="planar.on"><div class="knob"></div></div><span>Align planar faces</span></div>
      </div>
    </div>
    <!-- Texture: Media -->
    <!-- no media: one row, its Add media at the right; the group (fold, pin) comes with media -->
    <div class="gh flat" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; !hasMedia">
      <div class="chev" style="visibility: hidden;"></div><span class="t">Media</span>
      <div class="spacer"></div>
      <div class="nbtn" data-class-off="!canAddMedia" data-attr-tipw="mediaWhy != '' ? mediaWhy : 'Add media to the selected faces'" data-event-click="edev('addMedia')"><span>Add media</span></div>
    </div>
    <div class="gh" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; hasMedia" data-event-click="edev('fold', 13)">
      <div class="chev" data-class-down="mediaOpen"></div><span class="t">Media</span>
      <div class="spacer"></div>
    </div>
    <div class="rows" data-if="tab == 3 &amp;&amp; !nothing &amp;&amp; hasMedia &amp;&amp; mediaOpen">
      <div class="tmedia" data-if="hasMedia"><div class="tile"><div class="ic"></div></div>
        <div class="tx"><span class="a">{{mediaTitle}}</span><span class="b">{{mediaUrl}}</span><span class="b">{{mediaHow}}</span></div></div>
      <div class="tbtns" data-if="hasMedia">
        <div class="nbtn" data-class-off="mediaRO" data-attr-title="mediaWhy" data-event-click="edev('mediaSettings')">Media settings&#8230;</div>
        <div class="nbtn" data-class-off="mediaRO" data-attr-title="mediaWhy" data-event-click="edev('fitMedia')">Fit to face</div>
        <div class="nbtn" data-class-off="mediaRO" data-attr-title="mediaWhy" data-event-click="edev('removeMedia')">Remove media</div>
      </div>
    </div>
    <!-- Content (board 33e) -->
    <!-- (several objects: Permissions… and Reset scripts act on them all, as classic; New script says why it cannot) -->
    <div class="crow" data-if="tab == 4 &amp;&amp; !nothing">
      <div class="nbtn" data-class-off="!content.canNew" data-attr-title="content.newWhy" data-event-click="edev('cnew')"><div class="ic"></div><span>New script</span></div>
      <div class="nbtn" data-class-off="!content.canPerms" tipw="Adjust the permissions of the contents of the selected objects" data-event-click="edev('cperms')"><span>Permissions&#8230;</span></div>
      <div class="spacer"></div>
      <span class="lnk" data-if="content.canReset" tipw="Reset every script in the selected object's contents that you can modify" data-event-click="edev('creset')">Reset scripts</span>
    </div>
    <span class="sent" data-if="tab == 4 &amp;&amp; !nothing &amp;&amp; content.line != ''">{{content.line}}</span>
    <div class="lfrow" data-if="tab == 4 &amp;&amp; !nothing &amp;&amp; content.show">
      <div class="field wsearch"><div class="sico"></div><input id="ec-filter" class="bare" type="text" maxlength="64" data-value="contentQuery" placeholder="Filter by name"/><div class="fclr" title="Clear the filter" data-if="contentQuery != ''" data-event-click="edev('cclear')"><div class="x"></div></div></div>
      <div class="gdd ctype wmenukeep" data-class-on="contentTypeOn" title="Show only contents of the types you pick" data-event-mousedown="edev('ctype')"><span>{{contentType}}</span><div class="cv"></div></div>
    </div>
    <div class="clist" data-if="tab == 4 &amp;&amp; !nothing &amp;&amp; content.show">
      <div class="vrow" data-for="r : content.rows" data-class-selected="r.selected" data-event-mousedown="edev('crow', it_index)" data-event-dblclick="edev('copen', it_index)">
        <div class="ico" data-style-decorator="r.deco"></div>
        <div class="label" data-if="!r.renaming">{{r.name}}</div>
        <input class="bare crename" data-attr-id="r.renaming ? 'ec-rename' : ''" data-if="r.renaming" type="text" maxlength="63" data-event-blur="edev('crenameBlur')" data-event-mousedown="edev('crenameIn')" data-event-dblclick="edev('crenameIn')"/>
        <div class="pm" data-if="r.noCopy || r.noModify || r.noTransfer"><div class="nocopy" title="No copy" data-if="r.noCopy"></div><div class="nomod" title="No modify" data-if="r.noModify"></div><div class="notrans" title="No transfer" data-if="r.noTransfer"></div></div>
        <span class="kind">{{r.kind}}</span>
      </div>
    </div>
    <div class="cdrop" data-if="tab == 4 &amp;&amp; !nothing &amp;&amp; content.show" data-class-off="!content.canDrop" data-attr-title="content.dropWhy"><div class="ic"></div><span class="t">Drop items here from Inventory</span><span class="h">Hold Ctrl to add a script that isn’t running</span></div>
    <!-- Links (board 33f) -->
    <!-- (Link and Unlink as the header's: shown while classic's enable rules allow them) -->
    <div class="lfrow" data-if="tab == 5 &amp;&amp; !nothing">
      <div class="field wsearch"><div class="sico"></div><input id="el-filter" class="bare" type="text" maxlength="64" data-value="linkQuery" placeholder="Filter by name, description or link number"/><div class="fclr" title="Clear the filter" data-if="linkQuery != ''" data-event-click="edev('lclear')"><div class="x"></div></div></div>
      <div class="nbtn" data-if="canLink" tipw="Link the selected objects; the last one selected becomes the root (Ctrl+L)" data-event-click="edev('link')">Link</div>
      <div class="nbtn" data-if="canUnlink" title="Unlink the selection (Ctrl+Shift+L)" data-event-click="edev('unlink')">Unlink</div>
    </div>
    <div class="gh" data-if="tab == 5 &amp;&amp; !nothing &amp;&amp; linkset.show" data-event-click="edev('fold', 15)">
      <div class="chev" data-class-down="linksOpen"></div><span class="t">Links</span>
      <div class="spacer"></div><span class="cnt">{{linkset.count}}</span>
    </div>
    <div class="clist" data-if="tab == 5 &amp;&amp; !nothing &amp;&amp; linkset.show &amp;&amp; linksOpen">
      <div class="vrow" data-for="r : linkset.rows" data-class-selected="r.selected" data-class-off="r.off" data-attr-title="r.tip" data-event-click="edev('lrow', it_index)">
        <span class="lno">{{r.number}}</span>
        <div class="label">{{r.name}}</div>
        <span class="tag" data-if="r.root">root</span>
      </div>
    </div>
    <div class="gh" data-if="tab == 5 &amp;&amp; !nothing &amp;&amp; linkset.facesOn" data-event-click="edev('fold', 16)">
      <div class="chev" data-class-down="facesOpen"></div><span class="t">Faces of {{linkset.faceLink}}</span>
      <div class="spacer"></div><span class="cnt">{{linkset.faceCount}}</span>
    </div>
    <div class="fhd" data-if="tab == 5 &amp;&amp; !nothing &amp;&amp; linkset.facesOn &amp;&amp; facesOpen"><span class="lno">#</span><div class="fth" style="visibility: hidden;"></div><div class="fsw" style="visibility: hidden;"></div><span class="fty">Type</span><span class="fal">Alpha</span><span class="label">Texture</span></div>
    <div class="clist" data-if="tab == 5 &amp;&amp; !nothing &amp;&amp; linkset.facesOn &amp;&amp; facesOpen">
      <div class="vrow" data-for="f : linkset.faces" data-class-selected="f.selected" data-event-click="edev('lface', it_index)" data-event-dblclick="edev('lfopen', it_index)">
        <span class="lno">{{f.number}}</span>
        <div class="fth"><div class="pic" data-if="!f.empty" data-style-decorator="f.pic"></div></div>
        <div class="fsw" data-style-background-color="f.colour"></div>
        <span class="fty">{{f.type}}</span>
        <span class="fal">{{f.alpha}}</span>
        <div class="label">{{f.texture}}</div>
      </div>
    </div>
    <span class="lhint" data-if="tab == 5 &amp;&amp; !nothing &amp;&amp; linkset.show">Click a row to select that link or face in the world; double-click a face to open it in Texture.</span>
  </div>
</div>
<div id="egbanner" data-if="gridPicking &amp;&amp; !bannerOn" data-style-left="bannerX" data-style-top="bannerY"><span class="bt">Picking the grid's reference</span><span class="lnk" data-event-click="edev('gridPick')">Cancel</span></div>
<div id="ebanner" data-if="bannerOn" data-style-left="bannerX" data-style-top="bannerY"><span class="bt">Selected faces show their Blinn-Phong fallback</span><span class="lnk" data-event-click="edev('backToPbr')">Back to PBR</span></div>
<div class="wfoot">
  <span class="info" data-if="creating">{{createFoot}}</span>
  <span class="info" data-if="!creating"><span id="eimpact" data-if="tab &lt; 4" tt="Land impact" data-attr-tw="impactTip">{{impact}}</span><span data-if="tab == 4">{{content.footer}}</span><span data-if="tab == 5">{{linkset.footer}}</span><span data-if="changedOn">{{changedText}}</span></span>
  <span class="lnk" data-if="changedOn &amp;&amp; !creating" data-event-click="edev('reset')">Reset changed</span>
  <div class="spacer"></div>
</div>
<div id="etip"><div class="tipcard"><div class="tt">{{tip}}</div><div class="tw">{{tipWhat}}</div>
  <div class="ts" data-if="tipLow != ''"><div class="lo"><span class="chev left"></span>{{tipLow}}</div><div class="hi">{{tipHigh}}<span class="chev right"></span></div></div>
  <div class="tc" data-if="tipLine != ''"><span class="hk" data-if="tipKey != ''">{{tipKey}}</span>{{tipLine}}</div></div></div>
<wgrip/>
</div></body></rml>)rml";
} // namespace SSNewUIEditDocs
