// #703 The modal surface's document (ssnewuiconfirm.cpp, model "confirm"): for a modal question a catcher
// over the whole window that holds the pointer; on it, centred, the kit's card, 400 dp wide: the title in
// the title weight (where there is one), the message (it keeps its lines; a long one scrolls inside, at most
// 300 dp), a link's address muted in a field with Copy inside it at its end (the kit's .infield / .fbtn), a segmented choice, a text field, a list
// to pick a row from, then the foot: "Don't show again" or the dialog's toggle at the left, the buttons at
// the right (ssdialog::plan): the others, the safe one (Esc), the action last, filled with the accent unless it destroys
// (then plain, in the bad colour), its right edge on the card's content edge; the toggle
// on the message's left edge, its label body size (a control's label, not a caption), all on one centre line. Colours, corners and heights are the kit's
// (.ncard, .nbtn, .field, .infield, .fbtn, .segmented, .toggle).
#pragma once

namespace SSNewUIConfirmDocs
{
inline constexpr const char* kConfirmRml = R"rml(<rml><head><title>confirm</title><style>
body { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: none; z-index: 10000; /* above every document */
       display: flex; flex-direction: column; align-items: center; justify-content: center; } /* the card centred both ways (rule 2.9) */
#catch { position: absolute; left: 0; top: 0; right: 0; bottom: 0; pointer-events: auto; cursor: default; }
/* 16 dp in on every side, its parts 8 dp apart, the foot 16 (rule 5.2). No percentage max-height: in RmlUi's
   column flex it cut the card's height short of its parts (by 9 to 40 dp), so the message, the one part that may
   shrink, was squeezed under its one line and scrolled (in-world 2026-11-30, the quit question); the message and
   the list carry their own max-heights. No part shrinks either. */
#cfm { position: relative; width: 400dp; gap: 8dp; padding: 16dp; }
#cfm > * { flex: 0 0 auto; }
#cfm .ttl { display: block; font-size: $fontTitle; font-weight: $weightStrong; line-height: 20dp; color: $text; }
#cfm .q { display: block; line-height: 20dp; color: $text; }
#cfm .mtext { display: block; max-height: 300dp; overflow-y: auto; padding-right: 6dp; color: $text; }
#cfm .mtext p { display: block; line-height: 20dp; white-space: pre-wrap; word-break: break-word; }
#cfm .mtext p + p { margin-top: 8dp; } /* (not margin-bottom with :last-child: data-for keeps its hidden template last) */
#cfm .upb { display: block; height: 4dp; border-radius: 2dp; background-color: $borderStrong; }
#cfm .upb .f { display: block; height: 4dp; border-radius: 2dp; background-color: $accent; }
#cfm .addr .ftext { font-size: $fontCaption; color: $muted; }
#cfm .field { height: 28dp; line-height: 26dp; }
#cfm .cap { display: block; margin-bottom: -4dp; font-size: $fontCaption; line-height: 14dp; color: $muted; }
#cfm .clist { display: block; max-height: 168dp; overflow-y: auto; box-sizing: border-box; padding: 3dp; border: 1dp $border;
              border-radius: $radiusControl; background-color: $field; }
#cfm .crow { display: block; height: 24dp; line-height: 24dp; padding: 0 8dp; border-radius: $radiusSegment; white-space: nowrap;
             overflow: hidden; text-overflow: ellipsis; color: $text; cursor: pointer; }
#cfm .cpar { color: $muted; }
#cfm .cnm { font-weight: $weightStrong; }
#cfm .cmore { display: block; padding: 4dp 8dp; font-size: $fontCaption; color: $muted; }
#cfm .crow:hover { background-color: $hover; }
#cfm .crow.on { background-color: $selected; }
#cfm .foot { display: flex; flex-direction: row; flex-wrap: wrap; align-items: center; justify-content: flex-end; gap: 8dp; margin-top: 8dp; } /* 16 dp under the body, the card's padding */
#cfm .ign { display: flex; flex-direction: row; align-items: center; gap: 8dp; flex: 1 1 0; min-width: 0; cursor: pointer; }
#cfm .ign span { flex: 0 1 auto; min-width: 0; line-height: 20dp; color: $text; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; } /* a control's label, body size, as every kit toggle row's (not a caption) */
#cfm .ign.own { flex: 0 0 auto; }
#cfm .ign.own span { white-space: normal; }
#cfm .gap { flex: 1 1 0; }
#cfm .foot .nbtn.off { opacity: 0.45; cursor: default; }
#cfm .foot .nbtn.bad { color: $bad; } /* a destructive answer: plain, never filled */
</style></head><body><div data-model="confirm">
<div id="catch" data-if="shown &amp;&amp; blocking" data-event-mousedown="catcher(true)" data-event-mouseup="catcher(false)"></div>
<div id="cfm" class="ncard" data-if="shown">
  <div class="ttl" data-if="title != ''">{{title}}</div>
  <div class="q" data-if="web &amp;&amp; !fromWeb">Open <span class="nwho">{{host}}</span> in your web browser?</div>
  <div class="q" data-if="web &amp;&amp; fromWeb">A web page wants to open <span class="nwho">{{host}}</span> in your web browser.</div>
  <div class="mtext" data-if="!web &amp;&amp; paras.size &gt; 0"><p data-for="p : paras">{{p}}</p></div>
  <div class="upb" data-if="hasProgress"><div class="f" data-style-width="progressWidth"></div></div>
  <div class="infield addr" data-if="web" data-attr-title="url"><span class="ftext">{{url}}</span><div class="fbtn" data-event-click="copy()">{{copyLabel}}</div></div>
  <div class="segmented" data-if="segments.size &gt; 0"><div class="seg" data-for="g : segments" data-class-on="it_index == segment" data-event-click="segmentPick(it_index)">{{g}}</div></div>
  <div class="field" data-if="fieldShown &amp;&amp; !password"><input id="mfield" class="bare" type="text" data-value="text" data-attr-maxlength="maxChars" data-attr-placeholder="placeholder"/></div>
  <div class="field" data-if="fieldShown &amp;&amp; password"><input id="mpass" class="bare" type="password" data-value="text" data-attr-maxlength="maxChars"/></div>
  <div class="cap" data-if="(choicesShown || narrowing) &amp;&amp; choiceLabel != ''">{{choiceLabel}}</div>
  <div class="clist" data-if="narrowing"><div class="crow" data-for="r : rows" data-class-on="it_index == choice" data-event-click="choicePick(it_index)"><span class="cpar">{{r.parents}}</span><span class="cnm">{{r.name}}</span></div><div class="cmore" data-if="more != ''">{{more}}</div></div>
  <div class="clist" data-if="choicesShown &amp;&amp; !narrowing"><div class="crow" data-for="c : choices" data-class-on="it_index == choice" data-event-click="choicePick(it_index)">{{c}}</div></div>
  <div class="ign own" data-if="toggleShown &amp;&amp; toggleOwnRow" data-event-click="toggleFlip()"><div class="toggle" data-class-on="toggleOn"><div class="knob"></div></div><span>{{toggleLabel}}</span></div>
  <div class="foot">
    <div class="ign" data-if="toggleShown &amp;&amp; !toggleOwnRow" data-event-click="toggleFlip()"><div class="toggle" data-class-on="toggleOn"><div class="knob"></div></div><span>{{toggleLabel}}</span></div>
    <div class="gap" data-if="!toggleShown || toggleOwnRow"></div>
    <div class="nbtn" data-for="b : buttons" data-class-accent="b.primary" data-class-bad="b.bad" data-class-off="b.off" data-event-click="answer(b.index)">{{b.label}}</div>
  </div>
</div>
</div></body></rml>)rml";
}
