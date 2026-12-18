# New interface: native windows (#703)

The new interface (UIRenderer 2) rebuilds the classic floaters as native RmlUi windows on the kit:
each its own movable panel in camera mode's style. They replace the experimental side docks
(`UINewDocksDev`, retired).

**Rule (decision 12, rule 11.4):** a native panel replaces a classic window once it does the window's
main job. The native windows run whenever `UIRenderer 2` does. One routing table
(`ssnewuiwindowroute.h`) decides which classic windows open as native panels:

- **People: native.** Every way of opening the classic People that goes through `LLFloaterReg` or
  `LLFloaterSidePanelContainer::showPanel` opens the native People: pins and the tool grid, the menus
  and their keys, the command surface, SLURLs, other code. People's group info and group creation open
  in the group floaters while People is native (it has neither). At login the classic People's saved
  visibility opens nothing; the native People comes back if it was open.
- **Profile: native** (board 9b). Both classic profile floaters (`profile`, `legacy_profile`) open the
  native Profile, one panel per person: the person card and menu, Menu > Me > Profile, Ctrl+K, the
  Profile toolbar command (it toggles yours), SLURLs, classic lists. "Open classic profile" (its more
  button and its where-it-lives menu) opens that person's classic profile; classifieds, the web feed and
  creating or editing a pick stay there (`SSNewUIClassicProfile` lets those classic paths open it). An
  open native profile counts as an open profile for RLVa.
- **Group: native** (boards 25 / 25b / 25c / 25d / 25e). The classic group floater (`group_profile`) opens the
  native Group window, one per group: `LLGroupActions::show` (a group's info from anywhere: a profile's group
  row, the groups list, chat), a group SLURL, search. "Open classic group" (its more menu and its
  where-it-lives menu) opens the classic floater once. Creating a group stays classic.
- **Script and notecard: native** (board 28b). The classic script editors (`preview_script` for yours,
  `preview_scriptedit` for one in an object) open the native script window, and the classic notecard preview
  (`preview_notecard`) the native notecard window, one window per script or notecard. "Open classic script" /
  "Open classic notecard" (the where-it-lives menu) opens the classic one of the same item once.
- **About this place: native** (boards 27 / 27b / 27c / 27d). The classic About Land floater (`about_land`) opens
  the native window on the parcel classic would show (the floating selection: what you selected, else where you
  stand): the World menu, the land's right-click menu, the place field, the mini-map, the toolbar command. "Open classic About Land" (its more menu and its
  where-it-lives menu) opens the classic floater once on the same selection. One window; a teleport and RLVa's
  @showloc close it as they close the classic one.
- **Upload: native** (decision 27, boards 30 to 30e). The Upload pin (the top bar, a pin bar, Ctrl+K) opens the
  Upload window; with an empty list the file picker comes with it (a cancelled picker leaves the window open), with
  rows listed the window alone opens, Add files beside them. The classic uploaders (`upload_image`, `upload_sound`,
  `upload_anim_bvh`, `upload_anim_anim`, `bulk_upload`) open it with their files; files dropped on the world, a
  window or an Inventory folder (that folder becomes Into) go to it; a click on the empty window's drop area
  chooses files as Add files does. A row that uploaded shows where it went for 10 s after its batch ends, then fades out (nothing fades while the pointer is on the list, or for a second after it leaves) and the
  rows under it move up; failed or stopped rows stay for Retry, below files added later under "Not uploaded (N)".
  Adding files selects the first one added. Each row has a remove button (x) on hover. Clear is at the toolbar's right end; the footer has Cancel
  left of Upload (it closes the window as its X does; not while it uploads, when Stop is there). One model file
  opens the model window (below); a build-mode drop of a picture or material on an object is still a local texture (not when it
  lands on a native window). A chat image's "Upload to inventory" and the Pose Creator keep their classic
  uploader (they hand over a scratch file). "Open classic uploader" (the where-it-lives menu) opens the focused
  file's own classic uploader once with that file alone (the classic bulk list for a material); it is greyed for a
  script or a notecard (the classic bulk list cannot upload text) and for a file that cannot be uploaded.
  The more menu's own rows are Add files…, Add a folder…, Clear the list and Upload settings…, which opens
  Settings at Building and uploads › Uploads (board 32; `ssNewUIShowUploadSettings`, which takes a card for the
  model window's Naming…); Open classic uploader stays the last row (decision 12.1).
- **Settings › Building and uploads › Uploads** (board 32). Its rows are Settings rows of their own
  (`scripts/ui/settings_direct.py`, owner `setting`): bound straight to the saved settings, with no classic control
  behind them (no additions to the classic interface). Level-of-detail names (`MeshLodNaming`, Automatic by default;
  When unsure; Try a name; the five `Mesh*Suffix` patterns), Names, What a file becomes, New models (Collides as)
  and Where uploads go (the classic folder rows, the next-owner switches). Classic's model uploader keeps its own
  Settings tab; its suffix presets still set the naming while it is not Custom.
- **Model: native** (decision 27, boards 31 to 31d). Every way in with one model file opens the model window: the
  menu's and a folder's Upload model (a picker; that folder becomes where it goes), a picked or dropped `.dae` /
  `.glb` / `.gltf`, Local Assets, and a model row's "Open in the model window" in the Upload window. The menu's and a
  folder's several-models command picks into the Upload window. A model file that arrives while the window holds
  another goes to the Upload window as a row; the open one stays. "Open classic model uploader" shows the same model
  with its settings in the classic uploader, and the window closes. The classic uploader's floater (`upload_model`)
  is the window's hidden engine, so it is never routed itself.
- **Inventory: native by default.** It renames, cuts / copies / pastes, multi-selects with ranges, takes
  drops, searches and runs the classic item menus, so the classic ways in (Ctrl+I, the menus, its pin,
  the command surface's "Search my inventory for ...", login) open it. "Show in inventory", "Show in
  main inventory" and "Find original" open it on All with the item's folders open and the item selected
  (ssNewUIShowInInventory); Received Items and the classic Filters dialog are reached through "Open
  classic Inventory".
- **Conversations: native with the new interface** (the design owner's decision, 2026-11-27; until then
  only with the maintainer's development option `UINewWindowsDev`, removed 2026-12-14 with Edit, its land
  tools and pickers, Properties and Photo Studio opening natively too). The ways in
  that go through `LLFloaterReg` and the conversation hooks open the native Conversations; a few classic
  paths still open the classic conversations window directly (decision 12's cost).
- **Appearance: native** (decision 22, the maintainer's of 2026-11-29). The classic Appearance floater
  (`appearance`, floater_my_appearance) is three windows in one; the request's `type` picks the native one
  (`ssroute::appearanceTarget`): none or `my_outfits` the outfit chooser (kind `outfits`, titled Appearance; none
  reopens its last view), `now_wearing` its Wearing view, `edit_outfit` Edit outfit (kind `outfit_editor`); any other
  type (`edit_shape`, `edit_physics`) opens the classic wearable editor, and while the classic floater shows or the
  camera customises the avatar every request is the classic floater's (`ssNewUIClassicAppearanceBusy`). So the
  Appearance pin, the Menu's My outfits… and Edit outfit parts…, Ctrl+K, the `appearance` SLURL and
  classic code open the native panels. `LLSidepanelAppearance::editWearable` opens the classic floater inside
  `SSNewUIClassicWindow` (the routing table's bypass), since the wearable editor is that floater's own page. The outfit
  list classic code shows after a save (`showPanel("appearance", "panel_outfits_inventory", ...)`) routes to the
  chooser. "Open classic Appearance" (both panels' where-it-lives menu) opens the classic floater on the page the
  panel stands for.
- **Everything else: classic.**

**Slipstream's own windows are native only (#1669).** Like Camera mode and Video Studio they have no
classic version and show in every UIRenderer mode, the classic UI included. Unlike those two they are
ordinary windows over the live interface, not full-screen modes: `ssnativewindows.h` hosts them in the
RmlUi host's context (the host installs itself on the first open), gives them first refusal of the pointer
over their documents and the keyboard while one of their fields types, and, with the classic UI, puts the
layer below the classic menus and modal dialogs. The frame is the kit's (`<whead/>`, `<wgrip/>`): move by
the title, resize by the grip, kept on screen, the rect saved in the old floater's rect control. The first
one is **Weather** (`slweatherview.cpp`, document `slweatherdoc.h`; logic `slweatherpanel.cpp`): World >
Weather, the `weather` toolbar command and `secondlife:///app/openfloater/sl_weather` open it; the
`weather-window` check guards it, `scripts/ui/weather_render.py` renders it offscreen.

**Own window (#1013, decision 3).** The more button of a native-only window (Weather, Pose Studio, Pose
Creator) opens its "where it lives" menu: Float, Own window, Back to its first place. Own window moves it
into an operating-system window of its own through the classic pop-out (`LLFloaterPopout`: the SDL window,
its Vulkan swapchain, the input routing and the saved state in `NativeFloaterWindows`, keyed by the
window's name). A chrome-less carrier floater stands in for the window there; its input view takes that
window's pointer, wheel, keys and text, and the document is loaded in an RmlUi context of its own
(`ssrmluihost.h`: one backend per window, its own copy of the skin atlas) drawn into that window's
swapchain at that window's display scale x UI scale. The document fills the window (no border, rounding or
grip: the OS frames it). Float, Back to its first place and the OS close button put it back where it
floated; its own close button closes it, and it opens out again next time (the classic "popped" state).
Theme and UI-scale changes reach it at its window's pace (10 Hz unfocused, 60 Hz focused). Its tooltips
do not show (the recorder draws the document only). Photo Studio's pane windows stay windows of its one
in-viewer document. The new interface's panels do not offer Own window yet. The `native-popout` check
guards the wiring; `doc/testplans/native-floater-windows.md` lists the live tests.

The panel's "Open classic ..." row still opens the classic window. With the new interface off, or its
RmlUi host failed, everything is classic as before.

Settings follows the owner-requested Task atlas replacement whenever `UIRenderer=2`,
independently of the development gate for the other windows. It opens one settings
area immediately and shares original commit/validation controllers without opening
classic Preferences. See [Native Settings](newui-preferences.md) for coverage,
transactions and validation limits.

The native Conversations come with the new interface (`--set UIRenderer 2`).

## The framework (`ssnewuiwindow.h`)

- **Document.** One RML document per window kind (`ssnewuiwindowdocs.h`), with the kit's frame
  templates: `<whead/>` (title, the more button's "where it lives" menu with the classic window last, close; no minimise button, a double-click on the header still folds it) and `<wgrip/>` (the resize grip). A window with tools in its header row writes `<whead>tools</whead>` instead (Settings' search and Changed): the same header, the tools after the title, hidden while the header holds dock tabs or is folded. The surface is the
  `$solid` token, opaque in both themes. It is translucent (0.92, `$surface`) only where the blur
  backs it, so text never sits on raw glass.
- **Controller.** Each window has an `SSNewUIWindow` controller bound to the viewer's real models.
- **Geometry.** Position and size are kept in UI units (`ssnewuiwindowlayout.h`, tested by the
  `newui-windows` check):
  - the title bar moves the window and the grip resizes it;
  - edges snap within 10 dp to the screen edges and to other windows' edges;
  - windows stay fully on screen, and are clamped again when the window size, the UI scale or the
    menu bar changes.
- **Z order and focus.** A click raises a window and makes it the active one: its title is lit and
  it takes the keys.
  - **Esc** lets the active window go (it is no longer the active one; the next Esc is the world's),
    as Esc unfocuses a classic floater. It never closes a window: its close button and its command
    do. In a field, the first Esc leaves the field and the second lets the window go.
  - **Tab / Shift+Tab** move through the window's controls.
  - **Lists** take Up / Down / PgUp / PgDn and Enter.
  - **Losing focus.** A click on the world or on a classic floater, or a classic view taking the
    keyboard, ends the active state.
  - **Limit.** The RmlUi layer draws above all LLView floaters, so native windows are always in
    front of classic ones.
- **Saved state.** Position, size, open and minimised state are saved per window key in
  `UINewWindowState` (Persist 1). Windows that were open come back at login, inventory windows
  included; torn-off conversations do not.
- **Instances.** Kinds that allow it run several instances: torn-off conversations and extra
  inventory windows. Each instance has its own data model (`inv`, `inv2`, ...) and its own saved
  key (`inventory`, `inventory.2`, ...).
- **Theme switch and camera mode.** A theme switch reloads the documents and keeps their state.
  Camera mode hides the windows and shows them again afterwards.

## Writing a window (decision 26)

Every window is written one way; People, Inventory, Appearance, Edit outfit, Conversations, Profile, Group, About
this place, the item previews and the picture window already are, and the windows still to come follow the same
steps. The `newui-views` check holds each listed window to it.

- **The view header**, `ssnewui<window>view.h`, RmlUi and the std library only (no viewer code):
  - the view struct, everything the document binds (rows as structs of their own, a list's
    `SSNewUIScroll`);
  - one `bind(m, view, dispatch)` that registers them and the window's one event through
    `ssparts::bindEvent(m, "<event>", dispatch)`. Give the event a short name of its own (`plev`,
    `inev`, `chev`, ...); never `ev`, which RmlUi reserves.
- **The rules** a window applies (ordering, words, what a row offers) go in a std-only header with
  tests in `scripts/check/`, as `ssnewuipeoplelist.h` and `ssnewuiinventoryrules.h` do.
- **The document** (`ssnewuiwindowdocs.h`, or a docs header of its own): `<whead/>`, a `.wbody`, a
  `.wfoot` when it has actions, `<wgrip/>`; the kit's parts (`.nbtn`, `.wsearch`, `.vrow`, `.vrow.sec`).
  The window's menu and questions are put in by `ssparts::withWindowParts`. Every `data-event-*` calls
  the one event: `plev('press', it_index, r.id)`.
- **The controller**, an `SSNewUIWindow`, holds the view (`mV`) and an event table
  (`ssparts::Events mEvents`):
  - `bind()` is `if (mEvents.empty()) addEvents(); return <ns>::bind(m, mV, mEvents.dispatcher());`;
  - `addEvents()` fills the table: `mEvents.on("name", [this](Rml::Event& e, const ssparts::EvArgs& a)
    { ... })`, `onLeft` for a left-button-only handler, `guard` for what every handler needs (a closed
    window answers nothing). The arguments count from the first one after the name: `a.num(0)`,
    `a.str(1)`, `a[0]`;
  - a name the document sends on purpose with nothing to do gets an empty handler that says why;
    any other unhandled name is a mistake, said once in the log (and caught by `newui-views` first);
  - a changed value is `mV.x = ...; dirty("x");`. A question is `ask(...)`, a menu `showMenu(...)`.
- **The lab** binds the window's model through the same `<ns>::bind` with a dispatch that does
  nothing, and its scenes fill the same view struct, so it cannot drift from the viewer. A change that
  should not show is proved by rendering the window's scenes before and after
  (`.superpowers/tools/wf-render.sh`) and comparing them pixel for pixel. `SL_NEWUI_OVERFLOW=1` makes the lab list every
  visible button, segment, tab, chip or menu row that pokes out of its parent, scene by scene (a row of buttons wider
  than its card); the whole lab is clear of them.
- **The checks:** add the window to `WINDOWS` in `scripts/check/checks/newui_views.py`. A window's
  own rules read its code through `scripts/check/checks/_newui.py` (`window()`, `handler()`,
  `sent_events()`), not by slicing source text, so the next change to how windows are written changes
  that one file.

### Settings' rows (stage 3)

Settings builds its pages as markup from the catalogue, so its rows move to bound templates one kind at a time.
`ssprefs::describe()` (`ssnewuiprefsview.h`) decides what a row shows as an `ssprefs::Row` (its `RowKind`, words,
state, buttons, choices); `rowMarkup()` draws it. While a page is built inside `ssprefs::CollectRows`, a row of a
kind in `boundKind()` adds itself to the page's `RowSlots` and its control reads `rows[slot]` (bound by
`ssprefs::bindRows`, `ssnewuiprefsrowbind.h`), so its state changes without the markup changing; the viewer takes the
collected rows only from markup that is shown (`syncRows`). Outside a collector (fixtures, tests) every row is
literal markup. To convert a kind: add it to `boundKind()`, draw its bound form beside the literal one in
`rowMarkup()`, register the members it reads in `bindRows()`, and prove the lab's Settings scenes pixel-identical. Then run the lab's event audit (`newui-prefsevents`: grep `PREFS-EVENTS` in its log; it must end `ok`): bound controls
must fire nothing while the page loads or its rows change, and a click must fire its one event for its own row. A
range input reports a change whenever its value moves, including when its bound `min` clamps it; the viewer acts on a
slider's change only while the focus is in that slider (`ssprefs::userChange`). A number's edit is answered with its words *and*
value together (`ssprefs::showNumber`): "rows" made dirty with the last refresh's value would put the slider back
there mid-drag, and the echo guard compares with the setting as it reads now, not the last refresh. A bound slider's `min`, `max`
and `step` are markup, only its `value` is bound: RmlUi applies a model's attributes in no set order, and a value
applied under the old step or bounds is rounded or clamped and stays there (0.5 under a step of 1 drew the Sound
mixer at full). The lab's `newui-prefssound` measures every thumb against its value (`PREFS-SLIDERS ok`).

**Deferred (the owner, 2026-12-01).** Settings is converted as far as its frame, its rows' frames and every row kind
except two; the rest waits, in this order, each step safe to stop after:
1. Cost badges through the rows (they are updated in place by id today, `applyCost`).
2. Text fields (`TextEdit`, `Field`): bound only while unfocused, the old text put back when an edit is refused.
3. Lists (`Choice`): the kit's own dropdown in place of `<select>` (RmlUi's select cannot hide a bound option, and
   rebuilding one fires changes with real values).
4. Cards, columns, tabs and the sidebar drawn from data (C++ keeps the layout rules, the document draws them).
5. One document event and an event table (about 60 names across the page, Debug settings, the Performance explorer
   and the panels).
6. The special cards (feature heads and levels, quality presets, sound rows, the alerts table, hold-back banners,
   the report's screenshot, search cards, About), Debug settings and the Performance explorer, each with a lab
   scene; then the markup generator goes.

## Viewer vs lab

These were seen in the real viewer (garbage, 4K, GTX 1080) and not in the lab. All are fixed, and
the checks now catch them:

- **`llimage()` in `newui-inventory.rml`.** Empty rows assembled `'llimage(' + icon + ')'` in markup.
  The controller now binds the whole decorator, `none` when empty. newui-kit refuses decorators
  assembled in markup, and the lab's instancer now refuses empty names as the viewer's does.
- **`width: ;` and `decorator: ;`.** Bound styles are applied before the controller fills them, so
  string members bound to a style start with a value. newui-kit checks every such member.
- **See-through windows.** Glass is off on targets above 2560x1600 and on HDR, so a 0.92 surface
  had no blur behind it and showed the scene's detail under the text. Windows are opaque
  (`$solid`) unless the blur is on.
- **Italic.** The kit's Inter has no italic face, so emotes use a bold name.

Still open: the bar, the command surface and the tip card keep the 0.92 glass tokens without the
blur at 4K (`currentTokens` always asks for glass). They are small and mostly sit on the bar, but
the same `$solid` treatment would suit them.

Lab renders comparable with the viewer use `slrmluilab --size 3840x2160 --density 1.7` (garbage's
UI scale at 4K).

Tests without a pointer: the `NewUI` event API (`slctl.py event NewUI '{"op":...}'`) has these ops:
- `open`, `close`, `place`, `minimise`, `list`;
- `peek`: opens the tool grid as if hovered;
- `input`, per window:
  - chat: `line`, `send`, `tab`;
  - people: `view`, `filter`, `select`, `menu`;
  - inventory: `view`, `filter`, `select`, `toggle`, `menu`.

## Tool grid: pull-up tab

- **Tab.** A small tab sits flush with the bottom edge, or on the bar when `UINewBarAtBottom` is set.
- **Hover.** The pointer on the tab slides the grid up. The grid hides 300 ms after the pointer
  leaves it.
- **Lock.** The grid's grip locks it open (the grip turns accent) and unlocks it. The state is kept
  in `UINewToolGridLocked`, which replaces `UINewToolGridCollapsed`.
- **Push to talk.** A held tool keeps the grid open; if the grid is hidden while a tool is held, the
  tool is released.
- **Camera mode** still hides the grid.

## Parity per window

### Conversations (nearby chat + IM): `ssnewuichat.cpp`

Done:
- **Conversation rail.** Nearby chat plus every IM session (P2P, group, ad-hoc) has a circular
  picture, selection marker and unread count in a fixed left gutter. Hover or keyboard focus
  expands names over the messages without reflow. One-to-one IMs show presence and a typing
  ellipsis (three opacity steps/second, no model rebuild). The selected conversation is marked
  read under the classic rule. Right-click uses the standard avatar/group menu plus Close
  conversation (`LLIMMgr::leaveSession`, retaining group snooze).
- **Contacts.** The plus opens searchable friends/groups, online/recent first, with pictures and
  the same outgoing/incoming friend permissions as People. Search examines all friends before
  the bounded 16-friends/16-groups display cap. Permission buttons never select/send an IM.
  Outgoing modifications use the classic action and confirmation; incoming rights are read-only.
- **History.**
  - Nearby: `LLNearbyChatLog`, the last 200 lines.
  - IM: this session's messages plus the on-disk history tail (`requestLogTail`), with older lines
    greyed.
  - Timestamps follow `IMShowTime`; names and `/me` emotes are shown as in the classic history;
    system lines are greyed.
  - The wheel and PgUp / PgDn scroll it.
- **Sending nearby.** It uses the chat bar's own path (`LLFloaterIMNearbyChat::sendChatText`, now
  shared): `/N` channels, the channel selector, gestures, `/shout` and `/whisper` triggers, chat
  commands, OOC and poses, auto split.
  - Enter keys: Ctrl+Enter shouts, Shift+Enter whispers, Alt+Enter is OOC (each per its FS setting).
  - Typing plays the typing animation.
- **Sending IM.** It uses the classic conversation's path (`LLFloaterIMSession::composeIM` /
  `filterSendIM`, now shared): RLV IM restrictions, OOC, poses, `/N` to chat channels, auto split.
  Messages are queued until the session is initialised. One-to-one IMs send the typing notice.
- **Line editing.** Up / Down bring back sent lines. Tab completes the name of someone nearby or in
  the conversation, with a suggestion list.
- **Tear-off.** "Pop out" tears a conversation off into its own window (several at once); "Dock"
  puts it back.
- **Peer actions:** Profile, Offer teleport and Pay (one-to-one); Group info (group).
- **Started anywhere.** A conversation started anywhere (People, a profile's IM button, a group's
  chat) opens here (`sl_show_conversation`).

Missing (the reasons Conversations stays classic by default):
- **Text.** Links (SLURLs, URLs, inline names) are not clickable, there is no text selection or
  copy in the history, and no emoji picker. Emoji glyphs do not render: the RmlUi faces have no
  colour emoji.
- **Participants and voice.** There is no participant list or moderation for group and ad-hoc
  chat, and no voice controls (call / hang up / speaker levels).
- **Offers and the typing notice.** Inline offers (inventory, friendship, teleport) shown in the
  conversation are not drawn as buttons. Incoming one-to-one typing is shown in the rail; the
  textual notice remains a separate parity item.
- **History.** There is no search in the history (Ctrl+F). "Load more" history beyond the on-disk
  tail is missing.
- **Incoming conversations.** New incoming IMs follow the classic notifications (toasts and the
  classic window per the user's settings). Nothing raises the native window on its own.
- **Chat bar.** The mouselook chat bar and the classic nearby chat bar stay classic.

### People: `ssnewuipeople.cpp`

Done:
- **Lists.** Friends (online first), Nearby (within `NearMeRange`, by distance), Groups (the active
  one marked), Recent and Blocked, with a filter per list, a count and a scroll position thumb.
- **Actions.** All of them run through the viewer's own functions:
  - avatars: IM, Profile, Offer teleport, Request teleport, Call, Pay, Show on map, Share, Invite to
    group, Add / Remove friend, Block / Unblock, Block / Unblock their sounds (the per-person sound block:
    LLMuteList's sounds-only entry, `LLAvatarActions::setSoundBlocked`; absent while fully blocked; in the world
    menu it is the last row of the person menu's More so the top keeps its nine rows);
  - groups: Chat, Group info, Call, Activate, Leave, Create a group, Search groups;
  - blocked: Unblock, Profile; a sounds-only entry is listed "Resident · sounds only" with Unblock their
    sounds, Block fully, Profile (as classic Blocked's "(sounds only)" type).
- **Where they are.** The four main actions are buttons. The rest are in a context menu (right
  click, or the "more" button).
- **Keys.** Double-click or Enter starts an IM (group chat on Groups). Up / Down / PgUp / PgDn move
  the selection, also from the filter field.

Missing:
- **Selection.** Several people cannot be selected at once: no conference IM or multi-person
  teleport offer.
- **Friends.** No contact sets, no online / offline sub-sections, no friend permissions view or
  edit. Friend-count and online-status toasts stay classic.
- **Nearby.** No mini-map pane, voice indicators, distance sort switch or "sort by name" options.
- **Groups.** No group title, notice or profile pane inside the window (Group info opens the classic
  group floater).
- **Recent.** No timestamps or sort options. Blocked has no "block by name" entry.
- **Avatars.** No avatar icons or profile pictures in the rows.

### Profile: `ssnewuiprofile.cpp`

Done (board 9b, decision 7; rules in `ssnewuiprofilepage.h`):
- **The top.** Picture with presence, name (a friend's in the friend colour, the logo's blue, with the icon), user name and Copy (UUID,
  User name, Name, SLurl, Web profile link), birth date and age, partner as a name handle.
- **Actions.** Message, Offer teleport, Pay, Show on map (a friend who lets you find them); more: Add
  friend, Open classic profile, Remove friend, Block / Unblock, Report. Through `SSNewUIPerson::run`.
- **Tabs.** About (text with links, interests, languages, first two groups), Picks (tiles; a pick opens
  inside with Teleport), Groups, First life, Notes (saved as you type).
- **Yours.** Every field visible: About you, interests, languages, first life, Show me in search, Hide my
  age (where classic offers it); Change picture (upload, inventory, remove; applies at once as classic);
  the footer with Discard and Save; closing with changes asks first; Preview as others.
- **Data.** Only the classic paths: `LLAvatarPropertiesProcessor` (AgentProfile; the UDP reply for
  interests), `LLPanelProfileTab::saveAgentProfileField`, `sendInterestsInfoUpdate`.

Missing:
- **Classifieds, the web feed, creating / editing / deleting picks, friend permissions**: the classic
  profile (one row away).
- **Text selection.** The About text's links open, but its text cannot be drag-selected; a right press
  offers "Copy text" (the whole text).
- **Group roles.** The capability's group list carries no title or role, so no "Member" / "Officer".

### Group: `ssnewuigroup.cpp`

Done (boards 25, 25b and 25c; rules in `ssnewuigrouprules.h`):
- **The top.** Insignia (or initials), name, founder (opens their profile), member count, chips (you and
  your title, the content rating, how joining works). A member's actions: Chat, Call, Notices; more: Copy
  group key, Copy link (SLURL), Activate / Deactivate, Invite someone..., Snooze chat..., Open classic
  group, Leave group... (RLVa greys Chat / Call under @startim and Activate / Leave of the held group).
- **Not a member.** A join strip with the fee ("Join for L$50"), or "by invitation"; only About (classic
  hides the rest, the server refuses them).
- **You in this group** (About, applied at once as the classic General tab's apply): Title (a menu of
  your titles), Receive notices, Receive group chat, Snooze chat when closed (and for how long), Show in
  my profile, Name tag colour (the classic colour picker; Clear).
- **About.** Charter with links, joining, content, shown in search.
- **Members.** The classic members tab's requests on first show; online first, then by last login;
  All / Online / Owners and search by name or title; only the rows in view are built. Right-click:
  Profile, Message, Assign role (a submenu of the roles, checked where they have it, applied at once;
  adding to Owners asks), Eject... and Ban... by the classic tab's rules, asked in the window. Invite with
  the power.
- **Roles** (board 25c; the classic Roles and ban list tabs' requests and calls). The roles down the left
  (Everyone, Owners, then by name), New role, Banned. A role: name, title, about, shown in the members
  list, its members as chips (a cross where you may take them out; Add offers the group's members, online
  first), its abilities in the classic catalogue's groups (role_actions.xml, plain words, searchable).
  Edits wait in the window until Save (the classic apply: words, then each ability, then who has it);
  Discard drops them; leaving the role or closing the window with edits asks (Don't Save, Cancel, Save);
  another tab keeps them. Right-click a role: Copy role, Delete role... (asked). Giving "Assign members to
  any role" or "Give and take abilities in roles" asks; with Manage the ban list on, eject and remove stay
  on. What may change follows the classic rules (`ssgroup::roleCan`). Banned: newest first, searchable;
  Ban people opens the avatar picker, then the classic ban window with them in it (its checks and
  messages); right-click: Profile, Unban.
- **Land** (board 25d; the classic Land & L$ tab's requests). The group's parcels (name, region and land
  type, area as billable / actual where they differ); double-click shows one on the map, right-click: Show on
  map, Copy link. Land in use, given by members, still free (the warning colour and a line when the group
  uses more than it is given). You give: typed, sent when you leave the field or press Enter; at most what
  you give now plus your free land (read once, as classic); a number that is not whole or is over the limit
  is refused with the reason under the field, what you typed left as it is. Group L$: Planning (the balance,
  the week's credits, debits and total, the next stipend day), Details (every credit and debit) and Sales
  (who paid for what, by day), a week at a time up to eight weeks back (Planning is this week only).
- **Experiences** (board 25e). The group's experiences with each one's description and rating from the
  experience cache; a click opens the classic experience profile; right-click: Profile, Copy link. The tab
  counts them once the list has come; with none, it says so and why.
- **Notices.** The list on first show (with the power to receive), newest first, searchable; a notice
  opens in place with its attachment, taken once from its chip (a held offer is declined when another
  opens or the window closes). New notice: subject, message, an inventory item dropped on the window.
- **Data.** Only the classic paths: `LLGroupMgr` (properties, titles, members, roles, role members, role
  and role member changes, title update, ejects, bans) through an observer, `gAgent` group data and `setUserGroupFlags`,
  `LLGroupOptionsMgr`, `LLGroupColorMap`, the notices messages and `send_group_notice`, the group-owned
  places query (`send_places_query`), `gAgent`'s group contribution, the `GroupAccount*Request` messages,
  `LLExperienceCache::getGroupExperiences`. The notices list reply and a requested notice reach the native
  window through hooks in `LLPanelGroupNotices` and `LLPanelGroup::showNotice`; the classic panel still gets
  its own. A group's PlacesReply (`process_places_reply`) and the money replies
  (`LLPanelGroupLandMoney::processGroupAccount*Reply`) go to the native window whose request they answer
  (its own transaction and request ids), else to classic.

Missing:
- **Editing the group's own settings** (charter, insignia, enrolment): the classic floater.
- **Group L$ beyond the classic reports.** The three reports are the classic ones; no export, no chart.
- **Roles at the first size.** At 540 x 640 the abilities show about four rows under the role's fields;
  the window grows.
- **Unread notices.** The Notices tab counts the notices; nothing tracks which were read.
- **Member pictures.** Rows show initials.

### About this place: `ssnewuiland.cpp`

Done (boards 27, 27b, 27c and 27d; rules in `ssnewuilandrules.h`, tests in `scripts/check/test_newui_land.cpp`):
- **The top.** The parcel's snapshot, name, region, land type and area, the owner (and the group, for someone who
  may change About) as links, chips (rating, yours, for sale). Actions by who you are: Buy land... / Buy pass... for
  a visitor, Sell land... / Stop selling, Landmark (only where you stand), Show on map; more: Buy for the group...,
  Deed to the group..., Script use, List objects, Open classic About Land, Abandon land... or Reclaim land... for
  the region's owner. Each runs the classic window or question. The top shows on About, and on the other tabs
  only to someone who may change nothing there.
- **About.** A visitor reads the description (links marked up) and the facts; someone with the power edits name
  and description (sent on leaving the field or Enter, never overwritten while typed in), the group (a menu of
  your groups), deeding, the search listing, category, rating and snapshot (the classic texture picker). The
  estate's rules come from the classic covenant reply; the owner reads them on asking.
- **Permissions.** Build, drop objects, run scripts (Nobody / Group / Everyone), fly, push, damage, see avatars,
  with the estate's locks said; a visitor reads what they may do here and how teleports arrive.
- **Access.** Anyone may visit, the payment and age limits (the estate's overrides locked), the group, passes
  (price, hours, to anyone or the group), where teleports land and the landing point; Always allowed and Banned
  (the classic pickers, the ban duration window), Experiences (allow or block through the classic picker). A
  typed number classic would bend is refused with the range under it.
- **Objects.** The land impact against the parcel's and the region's limit, the counts with Show and Return...
  (the classic questions), sat on or selected, auto return, the owners list (asked when an owner opens the tab;
  a row's menu: Profile, Show their objects, Return their objects...), List objects.
- **Sound & media.** The music address (trimmed, kept in the classic stream history), gesture and object sounds
  kept here, avatar sounds (Nobody / Group / Everyone), voice and private voice (locked where the estate turned
  voice off), the media's kind (with its MIME type), address (Change... opens the classic URL entry, which finds
  the type), its words, the texture it shows on (the classic picker), scale, loop (not for kinds that cannot),
  media on prims kept here.
- **Environment.** The parcel's own or the region's: the day cycle's name and summary, Use one from inventory...
  (the classic settings picker), Customize... (the classic day cycle editor), Use the region's (asked first), day
  length and offset (sent once a slider rests), the time of day here, the tracks' names as classic gives them.
  Where it cannot change (no extended environment, another region, the estate's lock, under 128 m²) one line
  says why.
- **Data.** Only the classic paths: the floating parcel selection and its observer, `isParcelModifiableByAgent`
  with the classic panels' `GP_LAND_*` powers, `sendParcelPropertiesUpdate` / `sendParcelAccessListUpdate`, the
  Objects tab's messages (select, return, auto return, the owners request; the reply reaches the native window
  while it waits), the covenant request and reply, `LLEnvironment`'s parcel requests and updates.

Missing:
- **Media size.** Width and height are not shown; a change here leaves the parcel's as they are (classic re-sends
  0 for kinds that cannot be resized).
- **The music history as a list.** Addresses are recorded as classic records them; the field offers none.
- **Environment altitudes.** Region-only in classic; not shown.
- **Dropping settings on a track.** The classic panel's drop targets; use Use one from inventory... instead.
- **The swatch** is a fixed picture, not drawn from the sky.

### Item previews: `ssnewuipreviews.cpp`

Done (board r6 "Item previews"; rules in `ssnewuipreviewrules.h`, routed from `preview_anim`, `preview_sound`,
`preview_gesture`, one window per item, yours or an object's):
- **Animation.** Play for everyone (the animation request) / Play just for me (the local motion); the playing one
  is Stop, the other switches; nothing moves while it plays. Description in place when modifiable. Details:
  priority, length, ease in / out, loops, joints, the fold remembered (`UINewPreviewAnimDetails`).
- **Sound.** The waveform (the classic scrub bar's peaks) with current / length inside; the playhead moves only
  while it plays just for you; click or drag to seek. Play for everyone (once in world) / Play just for me (Stop
  while it plays; Space); Loop just for me. The player is the classic one's engine part (`SLSoundPreview`).
- **Gesture.** Trigger, Replace with, the shortcut (press the keys), the controller button, the description;
  steps drawn as groups and waits; a step's settings under it; Add a step's menu; drag, Alt+Up / Alt+Down, Remove;
  Active, Preview, Save (Ctrl+S), the unsaved-changes question. `LLPreviewGesture`'s load, rules and save path.

Missing:
- **Dragging the item out of the window** (classic's preview body drags the item): drag it from the inventory.
- **Unsaved gesture changes at quit**: not asked (the native windows close with the viewer).

### Script: `ssnewuiscript.cpp`

Done (board 28b, option B; the editor is `ssnewuicodeeditor.h` on the host-tested model `ssnewuicodeedit.h`, its
colours `ssnewuicodesyntax.h`, its rows `ssnewuicodepaint.h`; routed from `preview_script` and `preview_scriptedit`):
- **The editor.** Only the lines in view are drawn. Line numbers, the classic editor's keys (word moves, Home / End,
  Page Up / Down, Tab and Shift+Tab in steps of 4, Enter keeps the indent and adds one after `{`, Ctrl+Z / Y,
  the clipboard), a press, double and triple press, drag selection, the wheel (Shift: sideways), the context menu.
  Colours from the region's keyword file (LSL) or the viewer's (SLua), built again when the region's file arrives.
- **Completion and help.** After two letters of a word (outside comments and strings), the language's words that
  start with them, functions and constants first, with their arguments and the first line of their help; Up / Down,
  Tab or Enter puts it in (a function or an event with its `(`), Esc leaves it. Pointing at a word shows the
  classic keyword tooltip. Keyword help (Shift+F1, the more menu): see Help below. In LSL the script's own names
  come first (board 29; `ssnewuilslassist.h`), nearest first: parameters and locals, then globals, functions,
  states, each with its kind and type ("local · integer"), a function with its arguments; the language's words say
  theirs too ("function · vector", "constant · integer"). Pointing at your own name says its type, kind and line
  ("Global integer, declared on line 2."), a function its signature, and "Ctrl+click goes there." away from the
  declaration. One script model (`sslsl::Model`) serves the check and every feature: built 0.3 s after typing stops
  (with the check off or the preprocessor on too), or at once for a command; dropped when the keyword file changes.
  Argument hints: in a call, the function's signature shows over the line (under it on the first line in view) with
  the argument being typed underlined and its line of help, for the script's functions and the language's; the call
  is read from the text around the caret (no model per keystroke); Esc hides it until the caret moves.
- **Problems.** The compiler's errors as a dot in the margin and the message under the line, the count in the
  footer (a click goes to the next); errors without a line are the footer's word (with the preprocessor on, the
  marks are on the preprocessed code's lines). The compile's marks follow edits: lines added or removed above one
  move it, editing its own line drops it.
- **Checks while typing.** An LSL script is read by our own model (`ssnewuilsl*`, namespace `sslsl`, host-tested by
  the `lsl-model` check with a corpus under `scripts/check/data/lsl`) 0.3 s after typing stops, and its mistakes
  are marked (board 29, decision 28): the check's marks have a ring in the margin, a thin line under the word and an
  outlined message ending "While typing"; the save's keep their look and end "Last save". The line being typed
  waits: its check marks come once the caret leaves it or after 2 s of rest (`ssnewuiscriptmarks.h`). The footer
  says how many of each beside the count; with the preprocessor on it says "Not checked: the preprocessor is on".
  What is marked: syntax, unknown names / functions / states / labels / events, a name declared
  twice, argument counts, event parameters, misplaced `return`, no default state; and types
  (`ssnewuilsltypes.cpp`): a value of the wrong type (assignments, arguments, returns), a call with no value used as
  one, a string added to a number. Only what every server compiler
  rejects; where unsure it says nothing. One mistake gives one mark (an unclosed string or comment says so, and
  nothing after it is marked); at most 500 marks, the first in the text. Unknown names are marked only once the
  region's own keyword file is in, and never on OpenSim. Both kinds of mark follow the edits until the next check or
  compile. On a line both mark, the compiler's wins. Off for SLua, with the
  preprocessor (its text is not plain LSL), and by the more menu's "Check while typing"
  (`SlipstreamLSLCheckWhileTyping`, on by default).
- **Format** (Ctrl+Shift+F, the more menu's row; `ssnewuilslformat.h`): the selection's lines, else all, indented by
  structure as one undo step: four spaces a level (LSL: braces, and one for the single statement after an `if` /
  `else` / `for` / `while` / `do` header; SLua: `function` / `do` / `then` / `repeat` / `{` to `end` / `until` /
  `}`), a statement over lines keeping its relative indent, trailing spaces gone, three blank lines or more made two.
  Strings, comments, a block comment's inside and `#` lines are left as they are. The footer says "Formatted ·
  Ctrl+Z undoes it", "Already formatted", or "Not formatted: fix line N first" (unbalanced braces or blocks, a
  string or comment never closed). LSL and SLua, with or without the preprocessor; not when read only.
- **Moving** (board 29; `ssnewuilslnav.h`). Ctrl+click on the script's own name, or F12 at the caret, goes to
  where it is declared (a function, variable, state or label): with Ctrl held the names that can be followed are
  underlined; on arrival the name is selected and its line tinted for a second. F12 on a name of the language opens
  its help. Alt+Left goes back to where the caret was before the jump (go to definition, the outline, Go to line), Alt+Right
  forward again: the window's own history of 50 places, not saved. The uses of the script's own name at the caret
  (two places or more) are boxed, the caret's brighter, with a pill at the top right: the name, "2 of 3", previous /
  next (each selects that place); shown only while the model matches the text (gone on the first edit, back 0.3 s
  after typing stops). LSL only.
- **Outline** (board 29 A; `ssnewuilsloutline.h`). The header shows where the caret is, "default > timer" (a
  function's name; "Outline" outside every body), from the last model. A click opens the list under it (the keyboard
  stays in the code), Ctrl+Shift+O opens it to type: Globals, Functions, States with their events, each with its
  type; typing keeps the names that contain it ("touch_start  in default · line 26", "2 names"). Up / Down, Enter
  goes, Esc closes; a move of the caret in the code closes it. Going there selects the name, tints its line a moment
  and is remembered (Alt+Left comes back). LSL only.
- **Folding** (board 29; `ssnewuicodefold.h`, `Model::folds()`). Each function, state, event and block over two
  lines or more has a faint chevron in the line number's right margin; a press shuts it (the chevron turns right and
  bright, the lines after the first hidden, a "4 lines" chip after the text) or opens it, as does a press on the
  chip. The rows, the scroll bar and Up / Down count visible lines only; a jump, a find, the shown problem or the
  caret moving into a fold opens it. The folds follow the edits (an edit inside one opens it) and the next build
  keeps a shut one while its first line still starts a fold. Not saved. LSL only.
- **Rename** (F2 at the script's own name; `ssnewuicodelinked.h`, `sslsl::renameCheck`). The name becomes a field
  framed in the accent and every place of it (declaration and uses) changes as it is typed, one undo step. Under it:
  "Enter renames all 3 · Esc cancels". Esc takes it all back; a press elsewhere, the focus leaving or another
  command ends it (taken back when the name is refused). Refused in words, the frame red, Enter doing nothing: a name
  already declared where it would be seen ("x is already declared", across functions, variables, states and labels),
  a word or name of the language, not a name, empty. On a name of the language: "llSay is part of the language: it
  cannot be renamed". Not with the preprocessor on (said in the footer), not when read only. LSL only.
- **Find, Go to line.** A bar over the code (the person's own keys from the classic menu: Ctrl+F, Ctrl+G): matches
  shown in the text, "3 of 7", previous / next, Replace and All (one undo step).
- **The classic paths.** Load and save as `LLPreviewLSL` / `LLLiveLSLEditor`: the upload with its target (LSO2,
  Mono, and the SLua ones where the region runs SLua), Running and Reset in an object, experiences, load and save
  to a file, the external editor, the LSL preprocessor (read when the window opens), the unsaved-changes question.

- **Help.** Keyword help opens the classic help window (`floater_lsl_guide`) for the word at the caret; with
  "Follow cursor" it follows the word the caret rests on, closing with the window.
- **Preprocessed code.** With the preprocessor on, the more menu shows its output in the editor, read only, the
  compile's problems on its lines (the count's click goes there); the source is what is saved.

Missing:
- Nothing of the classic window's (its help window is the classic floater itself).
- Three type rules wait for an in-world compile and are not marked meanwhile (`scripts/check/data/lsl/unsure/`,
  `UNSURE.md`): a non-list where a list is wanted (`list l = 5;`, an argument), and a key added to a string.

### Notecard: `ssnewuinotecard.cpp`

Done (board 28b; the same editor in wrap mode; routed from `preview_notecard`):
- **What opens.** A notecard of yours with something in it opens for reading (a reading size, no box; Edit at the
  bottom right when it may change; who made it, a click opens their profile). A new, empty one and one in an object
  open in the editor. One that may not change reads only; in an object it offers Keep a copy (into Notecards).
- **The editor.** Wrapped lines (Up / Down by row), the size against the 64 KB limit, Save (Ctrl+S), Revert,
  Delete notecard (asked first), find and replace (Ctrl+F), the unsaved-changes question.
- **Items.** Embedded items are chips with their icon and name; a click opens one as classic does (a landmark, a
  texture, a profile; others are copied to inventory first). An item dragged from inventory goes in at the caret
  (only items whose next owner may copy, modify and transfer them). An unseen classic text editor keeps the items,
  so the notecard's import and export are classic's.

- **Links** are found as classic finds them; when reading, one shows its label as classic does (a resident's or a
  group's name, once known), whole, and a click opens it; while editing it shows its text and Ctrl+click opens it.
  The pointer on one shows what it opens. **A dropped item** goes in under the pointer.
- **The description** is a field while editing (Enter or leaving saves, Esc puts it back), else a line under the
  header. **The external editor** from the more menu; its saves come back and are saved.

Missing:
- Nothing of the classic window's.

### Chat image preview: `ssnewuiimagepreview.cpp`

Done (rules in `ssnewuiimagepreviewrules.h`; routed from `chat_image_preview`, one window per link):
- **Header.** The link's file name (or its host) as the title; more: Copy link, Upload to inventory (once
  loaded), the placements, Open classic image preview; close.
- **The picture.** Fitted to the window, aspect kept, never past 1:1, on a subtle checker where it is
  transparent (the `llpicture` decorator); an animated GIF / WebP plays unless ChatImageAnimate is "never".
  Loading shows the kit's spinner, a failure the kit's state with the reason (never a blank).
- **Footer.** Size, type and bytes; Save to disk; Open in browser (the accent).
- **Paths.** The classic window's: `LLChatImageCache::requestFull`, `LLUrlAction::openURLExternal` (the link
  policy and the confirm), `LLUrlAction::copyURLToClipboard`, `LLFloaterChatImage::saveImage` /
  `uploadImage` (the same file picker and upload floater).
- **Keys.** Ctrl+C copies the link (`image_preview_copy_link`), Esc closes. Its place and size are kept.

Missing:
- Nothing of the classic window's; its inline previews in the chat log are the Chat panel's cards.

### Upload: `ssnewuiupload.cpp`

Done (decision 27, boards 30 to 30e; rules in `ssnewuiuploadrules.h`, tests in
`scripts/check/test_newui_upload_window.cpp`; the engine is `LLBulkUpload`):
- **The list.** One row per file (any number; a file added twice is one row, read again when it was not sent),
  read on the upload threads, each with its kind, name (editable; a material file has none, its materials keep
  their own), size and fee. Kinds come from the file: a `.txt` with a top-level `default` state is a script, any
  other a notecard (setting `UploadTextFilesAs`); a `.glb` / `.gltf` is a model, a model with materials, or
  materials. Several rows selected change kind together. A file that cannot be read (an empty animation, a `.bvh`
  without its HIERARCHY or longer than 60 s, a `.lsl` with no code, a broken picture, a sound over 10 minutes) gets
  a row with the reason and is left out of the count. A row's right-click menu has Remove, for every selected row
  (greyed while it uploads); Delete does the same.
- **Each kind's settings.** A picture's detected transparency, full size and lossless (128 px or less); a sound's
  length and parts (over 30 s it uploads as 29.9 s parts) and the music notecard; an animation's length and a link
  to the classic animation uploader for its settings; a script's check; a notecard's lines; a material's
  textures and fee. A model's land impact, fee and a summary of its settings (board 31d); its settings are the model
  window's (below).
- **Into.** Each kind's folder, or a folder dropped on Into or on an Inventory folder row.
- **Upload.** The footer reads "Upload 5 for L$44" (no other question: the fee on the button is the consent),
  "Upload 3, free", or "L$44, you have L$30" (off). At most 256 files go per press; the rest wait for the next.
- **Uploading.** One top-right bar per press. Rows say Waiting, Preparing, Uploading, "N of M parts", done (a
  link to where it went), or failed with the reason and whether it was charged, with Retry for an uncharged
  failure. Stop: the file in flight finishes and is charged, the rest stay listed. The end line: "5 uploaded for
  L$44, 1 failed: not charged", its L$ what each item cost (a material failing after its textures were uploaded
  counts as charged). The list cannot change while it uploads. Closing the window drops the rows that uploaded;
  the rest (not uploaded yet, failed or stopped with Retry) stay for the next window. Closed while it uploads, every
  row stays as it is. The Upload pin opens the window, with the file picker only when the list is empty. Upload always shows, greyed when there is nothing to send.
- **Names.** Materials keep their own names, textures the file's image names, else "<material> (Base Color)"
  (setting `UploadMaterialNames`: `own`, or `file` for the classic "<file> (<material>): <map>").

Missing:
- **Description, Preview as, Compile as**, a material's alpha mode and double-sided, the picture and sound
  previews, the waveform.
- **Animation settings** (priority, loop, hand pose): the classic animation uploader, linked from the pane.
- **A `.webp`** is listed as a file that cannot be uploaded: the viewer's image reader has no WebP, so neither this
  window nor the classic image uploader takes it.

### Model: `ssnewuimodel.cpp`

Done (decision 27, boards 31 to 31f; rules in `ssnewuimodelrules.h`, tests in
`scripts/check/test_newui_model_window.cpp`; the engine is the hidden classic uploader, driven through
`LLModelUploadDriver` by `SSNewUIModelEngine`):
- **The preview.** The classic uploader's own preview texture, with its view toggles over it (Skin weights and Joints
  only for a rigged model). A click on a link picks it (a ray against the links' boxes, on the click only); a drag
  orbits.
- **Distance.** A track per link with its four levels' spans (each link at its own size, the default object
  detail), the ticks and a handle; the line "At 8 m: chair Medium, cushion Low", each link drawn at that level.
- **Land impact and fee, always current.** Download, Physics and Server, the part that sets it marked; the quote is
  asked once when read, then about a second after the last change, one at a time, and Upload waits for a quote of
  exactly the current settings.
- **Sections.** Detail (each level's source, triangles and share of High; a level found beside the file by its name
  says so), Physics by what it does (Lowest detail, A box, Convex hulls, A file...) with Analyse and its methods
  under Advanced in plain words (their classic names on pointing), Rigging only for a rigged file, Size and textures,
  Name and Root link. Each section folds to a summary.
- **Problems.** On their section; one that stops the upload says what to change in the file, with Load again.
- **Several models.** Rows of the Upload window, each quoted with its land impact and fee and uploaded with the
  rest; a row opens the window with its settings and gets them back on closing, and "Same settings for the other
  N" gives them to the other models (each keeps its name, its level files and its physics file).

- **Materials with the model** (31e, 31f; `ssuploadmaterialrules.h`, `ssnewuimodelbundle.*`, `ssuploadmaterialrecord.*`).
  A `.glb` with materials shows a Materials section (each with its faces, textures and fee, a shared texture paid
  once, by the first material that uses it), Put them on, Into, and a Root link menu that is picked. The upload is one
  batch: a folder named after the file, the model, then the materials; a material that failed is retried alone,
  reusing the textures already up, never sending the model again. The first rez of the model offers once, as a card,
  to put each material on its face.

Missing:
- **Naming...** on a level found by its name: Settings › Uploads (board 32) is built, but the link to it
  (`ssNewUIShowUploadSettings`) is not wired from the model window yet.
- **Materials**: not yet tested in world; the Edit window's later menu is still to come (Ruling 9).
- **The classic-only controls**: each level's optimizer method and error threshold, physics Error tolerance and
  Raycast fill, the pelvis Z-offset. They keep the classic defaults and are set in the classic uploader ("Open
  classic model uploader").

### Inventory: `ssnewuiinventory.cpp`

Done:
- **Tree.** The folder tree over the real inventory model (`LLInventoryRows`): folders first, by
  name, then the Library. Opening a folder fetches it.
- **Views.** All (the tree; with a search, a flat list of matches with their folder), Recent (since
  the last logoff) and Worn, with a search per view.
- **Actions.** All go through the inventory's own functions:
  - Open (the double click's action) and Properties;
  - Wear (replace) and Add, for items and folders (`LLAppearanceMgr`);
  - Take off / Detach;
  - New folder;
  - Delete, through `LLInventoryGallery::confirmDelete`, now shared: the same worn-item checks and
    confirmations, then to the Trash.
- **Keys.** Up / Down / PgUp / PgDn, Left / Right close and open folders, Enter opens or wears,
  Delete deletes.
- **Drag out.** Items and folders drag onto the world, an avatar or a classic window through the
  classic drag tool.
- **Several windows.** "New window" opens another inventory window.
- **Rows.** Item icons and a "worn" mark.

Missing:
- **Drop in.** Nothing can be dropped onto the native inventory, from the world or between folders,
  so items cannot be moved or reorganised by drag.
- **Edits.** No rename, cut / copy / paste, paste as link or multi-select.
- **Filters and sorting.** No type filters (Filters panel), sort options, folder-only view or
  "show empty folders".
- **Inventory views.** No inbox / received items or marketplace listings handling, no gallery
  view, favourites or outfit editing.
- **Other actions.** No item-specific actions beyond open / wear / delete: give to avatar,
  teleport (landmarks), play (gestures / sounds / animations), edit (scripts / notecards / objects
  in world). "Open" on those opens their classic floaters.
- **Library.** Library items cannot be copied into the inventory by drag.

### Appearance and Edit outfit: `ssnewuioutfits.cpp` (decision 22)

The rules are `ssnewuioutfitsmodel.h` (tested by `scripts/check/test_newui_outfits.cpp`); the `newui-outfits` check
guards the kinds, documents, doors and write paths; `scripts/ui/outfits_render.py` renders both offscreen.

Done, against the classic floater (LLPanelOutfitsInventory, LLOutfitsList, LLPanelWearing, LLPanelOutfitEdit,
LLSidepanelAppearance):
- **Outfit list** (chooser's Outfits, Edit outfit's Outfits section). My Outfits with its folders, the classic order
  (`OutfitListSortOrder`: by name or favourites first), folding, search (an outfit, or a folder and all it holds).
  In the chooser, one click on an outfit wears it in place of what is worn (`LLAppearanceMgr::replaceCurrentOutfit`,
  as the gallery's click; refused while an outfit change is under way or under RLVa's folder lock). In Edit outfit,
  choosing an outfit (a click, the arrows, Enter) wears nothing: it opens the outfit in Selected outfit (the owner,
  2026-12-12). The worn outfit's "worn" / "worn, changed".
- **Selected outfit** (Edit outfit, between Outfits and This outfit; LLOutfitsList's expanded outfit, read as
  `LLWearableItemsList::updateList` reads it: `LLFindOutfitItems`, the folder and its folders, not the Trash). The
  chosen outfit's name, how many of its pieces are worn, its links and the items kept in its folder; its pieces grouped
  as Wearing (gestures last), the worn ones marked "worn". Each row's Wear and Add (`tryWearItemOnAvatar` on the
  link's target, the inventory's Wear and Add; a body part only Wear) or, when worn, Take off / Detach (This outfit's
  own `removeItemsFromAvatar`); its right click the same and Show original, a worn piece This outfit's menu. Wear
  outfit and Add items (`replaceCurrentOutfit`, `addCategoryToCurrentOutfit`, the outfit menu's gates) and the
  section's more button (Replace current outfit, Add outfit items, Take off outfit items) wear the whole outfit by
  choice only. A read only: nothing in the outfit or the Current Outfit folder is written by opening it; `Delete`
  does nothing there. Polled with the tree (1 s) and what is worn (0.5 s): a rename, a change of its contents and
  which pieces are worn follow; deleted, trashed or moved out of My Outfits, the section empties.
- **Outfit menu** (menu_outfit_tab.xml): Replace current outfit, Add outfit items, Take off outfit items, Edit outfit,
  Save to this outfit, favourites, Image…, Rename outfit, Delete outfit (asked first, the classic rule asked again on
  the answer; absent for the worn outfit). **Folder menu** (menu_outfit_folder.xml): New folder…, Save current outfit
  here…, favourites, Rename folder, Delete folder. **Gear / sort** (menu_outfit_gear.xml, menu_outfit_list_sort.xml):
  New folder…, Group outfits into folders by prefix…, Sort favorites to top, Expand / Collapse all folders.
- **Wearing** (LLPanelWearing, LLCOFWearables): body parts, clothing (type and layer), attachments by point, temporary
  attachments (Edit outfit); Take off / Detach per row (body parts never, RLVa locks respected), Edit, Touch, Replace,
  Create new, Move closer to / further from the body, Show original; clothing layer and attachment counts.
- **Save** (LLPanelOutfitsInventory / LLPanelOutfitEdit): Save changes (`updateBaseOutfit`, greyed with its reason),
  Save as new… (`LLFloaterSaveOutfitAs`, the new interface's card), Undo changes (`wearBaseOutfit`).
- **Add to outfit** (LLPanelOutfitEdit's add panel): the wearables not worn (`LLFindWearablesEx`), by kind or wearable
  type, a search, Wear / Add (`tryWearItemOnAvatar`, the inventory's Wear and Add), sort by name, most recent or type,
  New… (`LLAgentWearables::createWearable`).
- **Shared, not copied:** the tree's folder actions, the outfit delete and Save to this outfit are `LLOutfitListBase`
  statics the classic list calls too.

Missing (one row away, "Open classic Appearance"):
- **Wearable editor.** Editing shape, skin and clothing is still the classic floater's page.
- **Gallery.** Outfit pictures as tiles; an outfit's picture is set from Image….
- **Several at once:** every list chooses one row; classic takes off, detaches or wears a multi-selection.
- **Add panel:** the classic folder view of the add list, and Shop.
- **Favourites of items:** an item's favourite and the Favorite Wearables rows of the Wearing menu (outfits' and
  folders' favourites are in).
- **Smaller classic options:** "Show entire outfit in search", sorting Wearing by name or complexity, copying the
  outfit's list to the clipboard, the classic outfit list's inline outfit contents (the items of each outfit),
  "Inventory settings...".
- **Temporary attachments' names:** listed by their point (classic asks the region for their names).
- **Drag and drop** in the outfit tree (moving outfits between folders) and onto the panels.

## What was verified in the real viewer (garbage, 2026-11-19)

All of these ran on the 4K box with `UIRenderer 2`, driven through `LLViewerWindow`'s own input
handlers (the TESTCTL `mouse` / `key` commands) or the `NewUI` event API.

**Verified, with native windows on:**
- **Window frame:**
  - dragging a window by its title moves it and snaps it to the screen edge;
  - a double-click on the title minimises it and restores it;
  - the close button closes it;
  - the windows reload under the light theme.
- **Keys:**
  - a click in the chat line takes the keyboard and typing goes into the field;
  - the first Esc leaves the field and the second closed the window (since 2026-11-26 the second
    lets the window go and it stays open);
  - Ctrl+K opens the command surface over the windows and Esc closes it.
- **Pointer:**
  - a right press on an inventory row, moved and released, starts no drag;
  - a left press on a row, moved 10 units and released inside the window, drops nothing;
  - with the Me menu open over People, clicking its first item opened the profile.
- **Chat.** A nearby chat line sent from Conversations went out through the chat bar's path and
  came back in the history.
- **Saved state.** UINewWindowState is written, and all four windows (inventory.2 included) came
  back after a restart.
- **Inventory windows.** Several of them run at once; the Worn view, folders, the context menus and
  the selection all work.
- **Tool grid:**
  - hovering the tab opens the grid and it closes after the pointer leaves;
  - the lock follows its setting;
  - the grid's Conversations button toggles the native window.
- **Log.** No RmlUi warnings.

**Verified, with native windows off:**
- The command surface opens, searches and closes.
- The event API is absent.

**Observed but not resolved (injected input only):**
- In one native-windows-on run, the first injected click on the grid's Conversations cell opened
  the classic Map instead; the next click toggled native Conversations.
- In the native-windows-off run, an injected hover on the tab did not open the grid, so the
  "grid opens classic Conversations" path was not exercised.

Neither was seen with the event API's `peek`. Both need a run with a real pointer.

**Not exercised in the viewer** (implemented; unit tests or code review only):
- IM send through `composeIM` / `filterSendIM`, IM tabs and unread badges, closing a tab
  (`leaveSession`), tear-off and dock.
- The start-IM hook (People's IM, a profile's IM).
- Ctrl / Shift / Alt+Enter, and Tab name completion with real nearby names.
- People actions beyond opening the menu.
- Dragging an item out onto the world or an avatar.
- Delete with its confirmations, and wear / take off.
- The UI-scale clamp. It is covered by `test_newui_window_layout.cpp`; a live `UIScaleFactor`
  change did not resize the UI until a restart.
- The always-visible tab close mark (ce54c6ceb7), checked in the lab only.

## What the tool grid opens

| Button | Opens |
| --- | --- |
| Conversations / Nearby Chat (`chat`) | native Conversations |
| People (`people`) | native People |
| Profile (`profile`) | your native Profile (toggles) |
| Inventory (`inventory`) | native Inventory |
| Appearance (`appearance`) | Appearance, the outfit chooser |
| Photo Studio (`lightbox`) | native Photo Studio |
| everything else | the command, as the classic toolbar |

The command surface opens the same windows (it opens the classic names, which the routing table
sends on); its "Search my inventory for ..." opens the native Inventory with the search applied.
A native panel's "Open
classic ..." row opens the classic window.

## Test steps (owner)

1. **Start.** Launch with `--set UIRenderer 2` (`UIRenderer 2` needs a
   restart if it was not already set).
2. **Tool grid.**
   - Hover the small tab at the bottom centre: the grid slides up. Move away: it goes after a
     moment.
   - Click its grip: it stays (the grip lit). Click again to unlock.
3. **Conversations.** Open Conversations from the grid.
   - Type in nearby chat. Try Ctrl+Enter (shout), Up (last line) and Tab after typing the start of
     a nearby name.
   - Move the window by its title, resize it by the corner, drag it near an edge (it snaps) and
     minimise it.
4. **People.** Open People.
   - Right-click a friend: try IM (it opens in Conversations), Profile and Offer teleport.
   - Try the Groups list, the filter, and Esc (it lets the window go; it stays open).
5. **Inventory** (Ctrl+I, its button or the command surface's "Search my inventory for ...").
   - Open it, open folders and search. Wear and take off an item, delete a test item (you
     are asked first), and drag an object onto the ground.
   - "New window" opens a second inventory window.
6. **Saved state.** Relaunch: the windows come back where they were.

### Conversations rail follow-up

The rail slides over 180ms with eased width, reserving the same width in the
flex layout so messages, the header and compose row reflow together. Only its
clickable rows or keyboard focus expand it; empty rail space does not. Capture
is marked dirty during the short transition without rebuilding the chat model.

Grouped headers have a single hover timestamp. Avatar-name cards print inline
only for a person posting the link. Object/system name links and other avatar
links without a matching printed card show a pointer-adjacent, screen-clamped
hover card using the existing cached profile presentation. Nearby omits presence
dots; lists where presence is informative keep them.

Avatar links inside messages use the same classic avatar context-menu builder as
sender headers and rail bubbles, targeting the linked person even in object or
system chat. Reply to resolves that person's cached display name at click time.
P2P headers offer Zoom in only while the classic connected-region rule permits
it, refreshed on the existing metadata poll and rechecked at activation.

### Inline requests

Native Conversations reads live LLNotifications forms for inline offers and
visible teleport/friend/inventory/group/payment/permission requests. Buttons use
form names, labels and enable rules; clicks revalidate and pass the existing
response template to the existing responder. No inventory, teleport or payment
protocol is implemented by the native view. Classic group-notice attachment
buttons delegate to the live group toast's handlers and share its outcome state.
Answers, cancellation, expiry and reposted forms update in the existing metadata
poll, including responses from other UI. Supplemental requests without an IM are
shown in Nearby; no new session is started. Retention is capped at 128 references
per window and 80 materialised rows. Core toasts remain available at overflow.


Native resident names use the cached display name independently of classic name-tag preferences.
More > **Append (username) to display names** (also searchable in the command surface) controls
`UINewShowUsernames`, default off. The optional account suffix is omitted for default/equal names.
People and the contacts picker sort by display name and match both names, even with the suffix off.
Unknown UUIDs show Loading... until the existing async name cache resolves them. Object/group/system
names and explicit user-authored link labels are not reformatted.


Settings also absorbs performance/statistics and viewer-meta controllers, with independent `settings_monitor` chart/tree pop-outs. Both are available with the new interface independent of the development window gate. See [native Settings](newui-preferences.md) for destinations, callback authority, numeric validity and CPU/software validation.
