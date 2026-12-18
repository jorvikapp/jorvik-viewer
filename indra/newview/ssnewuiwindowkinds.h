// #703 The native windows the framework knows (ssnewuiwindow.h): each window's file registers its
// kind. Doc: doc/newui-windows.md (parity per window).
#pragma once

#include "indra_constants.h" // EMouseClickType
#include "ssnewuiwindowroute.h"
#include "lluuid.h"

#include <string>
#include <vector>
class LLSD;

class SSNewUIWindow;
class SSNewUIWindows;
class LLSD;
// The routing table's state now (ssnewuiwindowroute.h; classic code asks it: the group floaters).
ssroute::State ssNewUIRouteState();
bool ssNewUIShowConversation(const LLUUID& session);
// Enter in play (the start_chat key): with the native Chat panel showing, its line in the conversation it
// shows; closed, the stream's own line over the world (SSNewUIStream::openLine, sschatfeed::enterGoes), or the
// panel on Nearby chat with its line where the stream cannot. `typing`: a letter typed in the world
// (LetterKeysFocusChatBar), the line takes the keyboard at once so the letter lands in it. False when the
// native chat is off (the classic bar).
bool ssNewUIStartChat(bool typing = false);
// #703 Stream: a Chat panel shows Nearby chat now (open, not folded or behind a tab, not on Contacts): the
// stream is empty meanwhile (rule 8.6).
bool ssNewUIChatShowsNearby();
// Ctrl+F with the pointer over a Chat panel and nothing else taking it: that panel's find bar opens (true).
bool ssNewUIChatFindUnderPointer();
// A Chat panel shows `session`'s conversation now (as above): its messages need no line in the stream.
bool ssNewUIChatShows(const LLUUID& session);
// #1711 A message whose kind's new message action is Open Conversations (notify_of_message; null: nearby):
// with no Chat panel showing, one opens on its conversation without taking the keyboard or activation
// from what had them; one showing stays as it is (its counts say it). False while the native chat is off.
bool ssNewUIOpenForMessage(const LLUUID& session);
// #703 Login: the new interface is this session's but its windows have not started (ssroute::coming): offline
// IMs come in before. Their conversations are still the Chat panel's: nothing classic opens for them, and
// ssNewUIOpenForMessage meanwhile keeps the newest for when the windows run.
bool ssNewUIChatComing();
// The windows run and the ones open last time are back (ssnewuiwindow.cpp): the Chat panel opens on the
// conversation kept at login, if any, as ssNewUIOpenForMessage would have.
void ssNewUIChatStarted();
// The status area's chat chip: unread conversations, waiting requests, the newest unread one (read only).
void ssNewUIChatWaiting(int& conversations, int& requests, LLUUID& newest);

// ---- Inventory (ssnewuiinventory.cpp) ----
// "Show in inventory" / "Show in main inventory" / "Find original": while the native Inventory is routed,
// it opens (or comes up) on All with no search, `item`'s folders open, `item` selected and scrolled to.
// False while it is not routed: the classic code shows it in the classic Inventory.
bool ssNewUIShowInInventory(const LLUUID& item);
// Whether the native Inventory is routed now: the classic "active inventory panel" helper opens no classic one.
bool ssNewUIInventoryRoutes();
// Whether (x, y) (UI units, y up as LLView) is over one of the new interface's windows (what shows there is the window,
// not the world behind it).
bool ssNewUIWindowAt(S32 x, S32 y);
// The folder of the native Inventory's folder row at (x, y) (UI units, y up as LLView), if that row is what shows there
// (no other window over it); null otherwise. Files dropped there upload into it (decision 27, board 30d).
LLUUID ssNewUIInventoryFolderAt(S32 x, S32 y);

// ---- Profile (board 9b, ssnewuiprofile.cpp) ----
// `who`'s native profile, one per person (open: raised; `view` a tab or "pick:<id>", ssprofile::reveal);
// `toggle`: open and in front, it closes (asking first with unsaved changes). True when the native profile
// took the request (shown, or refused as the classic one would be: nothing opens); false while Profile is
// not routed (the new interface off or abandoned): the classic profile opens.
bool ssNewUIShowProfile(const LLUUID& who, const std::string& view = std::string(), bool toggle = false);
// A native profile of `who` is open (RLVa counts an open profile: LLAvatarActions::profileVisible).
bool ssNewUIProfileOpen(const LLUUID& who);
// Closes `who`'s native profile (LLAvatarActions::hideProfile), unsaved changes dropped as classic's hide.
void ssNewUICloseProfile(const LLUUID& who);
// The person a Profile panel shows (null for another kind).
class SSNewUIWindow;
LLUUID ssNewUIProfileWho(const SSNewUIWindow* w);
// `who`'s classic profile, once (the panel's "Open classic profile"): classifieds and the web feed live there.
void ssNewUIOpenClassicProfile(const LLUUID& who);
// While one lives, the classic profile floaters open classic (the routing table's bypass): classic code that
// needs the classic floater itself (a pick or a classified created or edited there).
struct SSNewUIClassicProfile
{
    SSNewUIClassicProfile();
    ~SSNewUIClassicProfile();
    SSNewUIClassicProfile(const SSNewUIClassicProfile&) = delete;
    SSNewUIClassicProfile& operator=(const SSNewUIClassicProfile&) = delete;
    bool was;
};

// ---- Appearance (decision 22, ssnewuioutfits.cpp) ----
// While one lives, every classic floater opens classic (the routing table's bypass): classic code that needs the
// classic floater itself, e.g. the Appearance floater as the wearable editor (LLSidepanelAppearance::editWearable).
struct SSNewUIClassicWindow
{
    SSNewUIClassicWindow();
    ~SSNewUIClassicWindow();
    SSNewUIClassicWindow(const SSNewUIClassicWindow&) = delete;
    SSNewUIClassicWindow& operator=(const SSNewUIClassicWindow&) = delete;
    bool was;
};
// The classic Appearance floater is busy: it shows (a wearable is being edited in it, or it was opened from a
// panel's classic row), or the camera customises the avatar. Its requests then stay classic (ssroute::appearanceTarget).
bool ssNewUIClassicAppearanceBusy();
// ---- the item previews (board r6, ssnewuipreviews.cpp) ----
// The classic preview floater `floater` ("preview_anim") of `item` (`object`: an item in that object's
// contents; null: yours) opens as its native window, one per item (open: raised). `action` "play:Inworld" /
// "play:Locally" plays the animation at once, as the inventory's Play rows ask the classic preview to. Opened at
// the next idle, never inside a click. True when the native preview took the request (shown, or refused as the
// classic floater would be); false while it is not routed (the new interface off, or the classic row's bypass):
// the classic preview opens.
bool ssNewUIShowPreview(const std::string& floater, const LLUUID& item, const LLUUID& object = LLUUID(),
                        const std::string& action = std::string(), bool toggle = false);
// LLPreview::hide: closes `item`'s native preview (`noSaving`: without asking about unsaved changes).
void ssNewUIHidePreview(const LLUUID& item, bool noSaving = false);
// The where menu's classic row for a preview: the classic preview of the same item opens once, in its place.
void ssNewUIOpenClassicPreview(SSNewUIWindow* w);
bool ssNewUIIsPreviewKind(const std::string& kind);
// A mouse side button (#1189) while a gesture window's shortcut waits for keys: it binds itself there (your own
// gestures only), as LLPreviewGesture::pickSideButton does for the classic key list. True when a window took it.
bool ssNewUIGesturePickSideButton(EMouseClickType button, MASK mask, bool down);
// ---- the chat image preview (ssnewuiimagepreview.cpp) ----
// The image from a chat link `url` in its native window, one per link (open: raised; `toggle`: open and in front, it
// closes), opened at the next idle, never inside the click. True when the native window took the request (shown, or
// refused as the classic window would be: nothing opens); false while it is not routed (the new interface off or
// abandoned, or the classic row's bypass): the classic window opens.
bool ssNewUIShowImagePreview(const std::string& url, bool toggle = false);
bool ssNewUIIsImagePreview(const SSNewUIWindow* w);
// Its where menu's classic row: the classic window for the same link opens once, in its place.
void ssNewUIOpenClassicImagePreview(SSNewUIWindow* w);

// ---- Group (boards 25 / 25b, ssnewuigroup.cpp) ----
// `group`'s native window, one per group (open: raised; `action` the classic floater's: "show_notices" opens it on
// Notices, "refresh" / "refresh_notices" ask an open one again and open nothing, "close" closes it). Opened at the
// next idle, never inside a click. True when the native window took the request (shown, or refused as the classic
// floater would be: nothing opens); false while Group is not routed (the new interface off, or the classic row's
// bypass) or for creating a group ("create", a null group): the classic floater opens.
bool ssNewUIShowGroup(const LLUUID& group, const std::string& action = std::string(), bool toggle = false);
// LLGroupActions::refresh / refresh_notices ("refresh", "refresh_notices", "show_notices"): an open native window of
// `group` takes it (true); none open: false.
bool ssNewUIGroupAction(const LLUUID& group, const std::string& action);
// LLGroupActions::closeGroup: `group`'s native window closes.
void ssNewUICloseGroup(const LLUUID& group);
// The where menu's classic row: the classic group floater of the same group opens once, in its place.
void ssNewUIOpenClassicGroup(SSNewUIWindow* w);
// The notices list's reply (LLPanelGroupNotices::processGroupNoticesListReply): an open native window of its group
// lists it too (the classic floater's panel still gets it).
class LLMessageSystem;
void ssNewUIGroupNoticesReply(LLMessageSystem* msg);
// A group's PlacesReply (process_places_reply): the native window whose query it answers takes it (true); else false
// and the classic Land tab gets it.
bool ssNewUIGroupPlacesReply(LLMessageSystem* msg);
// A group money report's reply (LLPanelGroupLandMoney::processGroupAccount*Reply; report 0 summary, 1 details, 2
// transactions): the native window whose request it answers takes it (true); else false and classic looks.
bool ssNewUIGroupMoneyReply(LLMessageSystem* msg, int report);
// A requested notice (LLPanelGroup::showNotice): the native window of `group` that opened it takes it, and owns
// `offer` (true); else false and classic shows it.
class LLOfferInfo;
bool ssNewUIGroupNotice(const LLUUID& group, const std::string& subject, const std::string& message, const std::string& itemName,
                        LLOfferInfo* offer);

// ---- About this place (boards 27 to 27d, ssnewuiland.cpp) ----
// The native About this place (open: raised, on the parcel classic would show: the selected one, else the one you stand
// on; `key`'s current_parcel the one you stand on). Opened at the next idle, never inside a click. True when the native
// window took the request (shown, or refused as the classic floater would be: nothing opens); false while it is not
// routed (the new interface off, or the classic row's bypass): the classic floater opens.
bool ssNewUIShowLand(const LLSD& key, bool toggle = false);
// The classic floater is closed (a teleport, RLVa's @showloc): the native window closes too.
void ssNewUICloseLand();
// The estate's rules (process_covenant_reply, onCovenantLoadComplete): what came, each part when it came (null: not in
// this reply). `none`: the estate has no covenant (the text is classic's line saying so).
void ssNewUILandCovenant(const LLUUID& region, const std::string* estate, const LLUUID* owner, const std::string* text, bool none);
// A ParcelObjectOwnersReply (LLPanelLandObjects::processParcelObjectOwnersReply): the native window takes it while it
// waits for one it asked for (true); else false and the classic Objects tab gets it.
class LLMessageSystem;
bool ssNewUILandOwnersReply(LLMessageSystem* msg);

void ssNewUIRegisterChat(SSNewUIWindows& windows);      // ssnewuichat.cpp: "chat" (conversations)
void ssNewUIRegisterPeople(SSNewUIWindows& windows);    // ssnewuipeople.cpp: "people"
void ssNewUIRegisterInventory(SSNewUIWindows& windows); // ssnewuiinventory.cpp: "inventory" (several)
void ssNewUIRegisterProfile(SSNewUIWindows& windows);   // ssnewuiprofile.cpp: "profile" (one per person)
void ssNewUIRegisterOutfits(SSNewUIWindows& windows);   // ssnewuioutfits.cpp: "outfits" and "outfit_editor"
void ssNewUIRegisterPreviews(SSNewUIWindows& windows);  // ssnewuipreviews.cpp: the item previews (one per item)
void ssNewUIRegisterImagePreview(SSNewUIWindows& windows); // ssnewuiimagepreview.cpp: "image" (one per link)
void ssNewUIRegisterGroup(SSNewUIWindows& windows);        // ssnewuigroup.cpp: "group" (one per group)
void ssNewUIRegisterLand(SSNewUIWindows& windows);         // ssnewuiland.cpp: "land" (About this place)

// ---- the script window (board 28b, ssnewuiscript.cpp) ----
// The classic script editor's request (`floater` preview_script: your script, the key its item; preview_scriptedit:
// a script in an object, the key's taskid and itemid) opens the native window, one per script (open: raised), at the
// next idle. True when the native window took it (shown, or refused as the classic editor would be: nothing opens);
// false while it is not routed (the new interface off, or the classic row's bypass): the classic editor opens.
bool ssNewUIShowScript(const std::string& floater, const LLSD& key, bool toggle = false);
bool ssNewUIIsScript(const SSNewUIWindow* w);
// LLPreview::hide / a script removed from its object: its native window closes (`noSaving`: without asking).
void ssNewUIHideScript(const LLUUID& item, bool noSaving = false);
// The where menu's classic row: the classic editor of the same script opens once, in its place.
void ssNewUIOpenClassicScript(SSNewUIWindow* w);
// LLLiveLSLEditor::processScriptRunningReply: an open native window of that script takes its running state and
// compile target too (the classic editor's still gets it); the Edit window's Content tab its running state.
void ssNewUIScriptRunningReply(const LLUUID& object, const LLUUID& item, bool running, bool mono, bool luau, bool luauLanguage);
void ssNewUIRegisterScript(SSNewUIWindows& windows); // ssnewuiscript.cpp: "script" (one per script)

// ---- the notecard window (board 28b, ssnewuinotecard.cpp) ----
// The classic notecard preview's request (preview_notecard: the key is your notecard's item, or an object's taskid and
// itemid) opens the native window, one per notecard (open: raised); false when the native window is off.
bool ssNewUIShowNotecard(const LLSD& key, bool toggle = false);
bool ssNewUIIsNotecard(const SSNewUIWindow* w);
// LLPreview::hide / a notecard removed from its object: its native window closes (`noSaving`: without asking).
void ssNewUIHideNotecard(const LLUUID& item, bool noSaving = false);
// The where menu's classic row: the classic preview of the same notecard opens once, in its place.
void ssNewUIOpenClassicNotecard(SSNewUIWindow* w);
void ssNewUIRegisterNotecard(SSNewUIWindows& windows); // ssnewuinotecard.cpp: "notecard" (one per notecard)

// ---- Upload (boards 30 to 30e, ssnewuiupload.cpp) ----
// `files` join the Upload window's list (a file already listed, by any spelling of its path, is one row: read again when
// it was not sent) and it opens or comes up; `into` the folder they go to (null: each kind's folder). Opened at the next
// idle, never inside a click. False while the window cannot open (the new interface off or abandoned): nothing is added.
bool ssNewUIShowUpload(const std::vector<std::string>& files, const LLUUID& into = LLUUID::null);
// The pin's picker cancelled: the window opens (at the next idle) when its list holds a sent row, kept after it closed
// (the rows that uploaded until they fade, failed or stopped ones for Retry). False: nothing kept, nothing opens.
// The Upload command opens the window (owner, 2026-12-07); true when its list is empty, and the file picker comes with
// it then (a cancelled picker leaves the window open). With rows listed the window alone opens: Add files is in it.
// A pick that went elsewhere (one model file) closes the window again when it lists nothing.
bool ssNewUIOpenUpload();
void ssNewUICloseUploadIfEmpty();
// The files a classic upload request names (the routing table's key): upload_image / upload_sound / upload_anim_* give
// "filename", bulk_upload "files" (an array); a string or an array of strings is taken as it is.
std::vector<std::string> ssNewUIUploadFilesOf(const LLSD& key);
// #703 Settings › Building and uploads › Uploads (board 32) at one of its cards: the Upload window's ⋯ row, and the
// model window's Naming… (board 31). Opened at the next idle.
void ssNewUIShowUploadSettings(const std::string& card = "Level-of-detail names");
// The where menu's classic row: the focused file's own classic uploader opens with that one file (a picture's, a
// sound's, an animation's, the model uploader for a model, the classic bulk list for a material); greyed with no row
// focused, a script or a notecard (the classic bulk list cannot upload text), or one that cannot upload. The list stays.
void ssNewUIOpenClassicUpload(SSNewUIWindow* w);
// True, once, for a sound the classic row just sent to its classic uploader: upload_single_file asks it before anything
// can end the upload and opens the preview under the bypass after the decode (the other uploaders open inside the row's).
bool ssNewUIUploadOpensClassic(const std::string& file);
// Whether the Upload window is routed now: the pin's picker, the classic uploaders and dropped files go to it.
bool ssNewUIUploadRoutes();
// Files dragged from outside the viewer, at (x, y) (UI units, y up as LLView) while `tracking`: the Upload window's drop
// area lights while they are over the window (board 30d), and goes out when they leave it or the drag ends.
void ssNewUIUploadDragOver(bool tracking, S32 x = 0, S32 y = 0);
// A folder uploads can go into (Into, a drop on an Inventory folder): one of yours, not the library, the Trash, Current
// Outfit or Marketplace listings (nor in them).
bool ssNewUIUploadFolderOk(const LLUUID& id);
void ssNewUIRegisterUpload(SSNewUIWindows& windows); // ssnewuiupload.cpp: "upload" (one)

// ---- The model window (boards 31 to 31e, ssnewuimodel.cpp) ----
// One model file opens the model window (one: the hidden uploader is its engine), its uploads going `into` that folder
// (null: the Objects folder). False when the windows are not running.
bool ssNewUIShowModel(const std::string& file, const LLUUID& into = LLUUID::null);
// Whether the model window is routed now: every way in with one model file asks it.
bool ssNewUIModelRoutes();
// The where menu's classic row: the same model with its settings in the classic model uploader; the window closes.
void ssNewUIOpenClassicModel(SSNewUIWindow* w);
void ssNewUIRegisterModel(SSNewUIWindows& windows); // ssnewuimodel.cpp: "model" (one)

// ---- Chat history (board 36, ssnewuihistory.cpp) ----
// The classic Conversation log ("conversation") and history viewer ("preview_conversation": `key` a session id, null for
// Nearby chat, or a person's account and complete names when the log holds no entry for them) open the native window, at
// the next idle (never inside a click); `toggle` closes it when it is open and in front. True when it took the request;
// false while it is not routed.
bool ssNewUIShowHistory(const std::string& floater, const LLSD& key, bool toggle = false);
void ssNewUIRegisterHistory(SSNewUIWindows& windows); // ssnewuihistory.cpp: "history" (one)

// ---- Edit (decision 29, board 33, ssnewuiedit.cpp) ----
// The classic Edit floater's request ("build", `key` a tab name) opens the native Edit window at the next idle (open:
// that tab shown); while classic Edit is the open one its requests stay classic. True when it took the request; false
// while it is not routed. Build mode's own ways in (SLBuildMode::enter) open it through the hooks registered below.
bool ssNewUIShowEdit(const LLSD& key, bool toggle = false);
// Classic's Grid Options request (Ctrl+Shift+B): the open Edit window shows or hides its Grid options; false when none is
// open (the classic window then).
bool ssNewUIEditGridOptions(bool toggle); // toggle: closes it when open; else it only opens
bool ssNewUIEditToggleCreate();            // Edit open: Create on, or back to editing (Ctrl+B); false: not open
bool ssNewUIEditLeaveCreate();             // Esc while creating: back to editing if Create came from it, else build mode ends; false: not creating
bool ssNewUIIsEdit(const SSNewUIWindow* w);
// Its "Open classic Edit" row: classic Edit on the same tab in its place, build mode carried over.
void ssNewUIOpenClassicEdit(SSNewUIWindow* w);
void ssNewUIRegisterEdit(SSNewUIWindows& windows); // ssnewuiedit.cpp: "edit" (one)

// ---- Land (decision 30, boards 34 and 34b, ssnewuilandtools.cpp) ----
// The land tools (select land, terraform) are Edit's other half: no classic request opens it (classic's land tools are
// the same floater's panel); build mode's per-frame show opens it while a land tool is current (SLBuildMode::showNative).
bool ssNewUIIsLandTools(const SSNewUIWindow* w);
void ssNewUIRegisterLandTools(SSNewUIWindows& windows); // ssnewuilandtools.cpp: "landtools" (one)

// ---- Properties (boards 39 and 39b, proposal 33, ssnewuiitemprops.cpp) ----
// `items` (your inventory's, or the contents of `object`) in the native Properties window: one window, a new request shows
// its items in it (open: raised; `toggle`: open on the same items and in front, it closes). Opened at the next idle, never
// inside a click. True when the native window took the request (shown, or refused as the classic floater would be: nothing
// opens); false while it is not routed (the maintainer's flag off, the new interface off, or the classic row's bypass): the
// classic floater opens.
bool ssNewUIShowItemProps(const std::vector<LLUUID>& items, const LLUUID& object = LLUUID::null, bool toggle = false);
bool ssNewUIIsItemProps(const SSNewUIWindow* w);
// The classic floater on the same item (several: classic's window for several); no row of its own (sswhere::subWindow).
void ssNewUIOpenClassicItemProps(SSNewUIWindow* w);
void ssNewUIRegisterItemProps(SSNewUIWindows& windows); // ssnewuiitemprops.cpp: "itemprops" (one)

// ---- Photo Studio (decision 31, boards 37 to 37c, ssnewuiphotostudio.cpp) ----
// The new window takes Photo Studio's classic names now (routed: the new interface with the maintainer's flag, not inside the
// classic row's bypass). llviewerfloaterreg.cpp's native windows of those names ask it; false: Sky's native window.
bool ssNewUIPhotoStudioRoutes();
// Opens it (`what`: "" the window, "history" its History, "scopes" its scopes) at the next idle, never inside a click;
// `toggle` with no `what`: open, it closes.
void ssNewUIShowPhotoStudio(const std::string& what, bool toggle = false);
bool ssNewUIPhotoStudioShown(); // open, or about to open
void ssNewUIClosePhotoStudio();
// Its "Open classic Photo Studio": the classic floater in its place, once (the bypass).
void ssNewUIOpenClassicPhotoStudio(SSNewUIWindow* w);
void ssNewUIRegisterPhotoStudio(SSNewUIWindows& windows); // ssnewuiphotostudio.cpp: "photo_studio" (one)
// Photo Studio's Scopes card and Compare's seam (ssnewuiphotoscopes.cpp): two small windows over the world that go with the
// Scopes and Compare toggles of the window and of camera mode's band.
void ssNewUIPhotoScopes(bool on);    // the movable card with the scope picker, the plot and "Crushed x% . Blown y%"
bool ssNewUIPhotoScopesShown();
void ssNewUIPhotoSeam(bool on);      // the handle and the labels of the Compare seam (a mark on the world, never in the photo)
void ssNewUIRegisterPhotoScopes(SSNewUIWindows& windows); // "photo_scopes" and "photo_seam"

void ssNewUIRegisterPreferences(SSNewUIWindows& windows); // ssnewuiprefs.cpp: "preferences"

void ssNewUIRegisterMetricMonitors(SSNewUIWindows& windows);

// ---- World map (decision 38, board 46c; ssnewuiworldmap.cpp) ----
void ssNewUIRegisterWorldMap(SSNewUIWindows& windows); // "world_map" (one)

// `chat`: the native chat is on (the routing table, ssnewuiwindowroute.h); off, its kind,
// command and conversation hook are not registered and the classic conversations stay as they were.
inline void ssNewUIRegisterWindows(SSNewUIWindows& windows, bool chat)
{
    if (chat)
        ssNewUIRegisterChat(windows);
    ssNewUIRegisterPeople(windows);
    ssNewUIRegisterInventory(windows);
    ssNewUIRegisterPreferences(windows);
    ssNewUIRegisterMetricMonitors(windows);
    ssNewUIRegisterProfile(windows);
    ssNewUIRegisterOutfits(windows);
    ssNewUIRegisterPreviews(windows);
    ssNewUIRegisterImagePreview(windows);
    ssNewUIRegisterGroup(windows);
    ssNewUIRegisterScript(windows);
    ssNewUIRegisterNotecard(windows);
    ssNewUIRegisterLand(windows);
    ssNewUIRegisterUpload(windows);
    ssNewUIRegisterModel(windows);
    ssNewUIRegisterHistory(windows);
    ssNewUIRegisterEdit(windows);
    ssNewUIRegisterLandTools(windows);
    ssNewUIRegisterItemProps(windows);
    ssNewUIRegisterPhotoStudio(windows);
    ssNewUIRegisterPhotoScopes(windows);
    ssNewUIRegisterWorldMap(windows);
}
