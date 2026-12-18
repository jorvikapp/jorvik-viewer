/**
 * @file ssnewuiicons.h
 * @brief The new interface's one icon set: which icon of the set a tool grid command draws.
 *
 * Standard library only, so the rules are tested on the host (scripts/check/test_newui_icons.cpp).
 *
 * The set is the line icons drawn in the design (24-unit grid, round caps and joins, rule 10.6): on the
 * boards and in the appendix "The icon set" of doc/design/mockups.html. They are skin textures named
 * NewUI_<Name>_Icon (phosphor/newui-<name>.svg, a PNG fallback), made by scripts/ui/newui_board_icons.py
 * from that page, which also keeps the table of what each is for. Every command of
 * app_settings/commands.xml has a row here (the newui-icons check holds that); a command added later
 * keeps its classic icon until it gets one.
 */
#pragma once

#include <cstring>

namespace ssicons
{
struct Entry
{
    const char* command; // the command's name in app_settings/commands.xml
    const char* texture; // the set's icon for it
};

// The tool grid and the pins. First the commands the boards draw (boards 1, 5; the pins' menus).
inline constexpr Entry kCommandIcons[] = {
    { "speak", "NewUI_Speak_Icon" },
    { "inventory", "NewUI_Inventory_Icon" },
    { "appearance", "NewUI_Appearance_Icon" },
    { "favorite_wearables", "NewUI_Outfits_Icon" },
    { "snapshot", "NewUI_Camera_Icon" },
    { "map", "NewUI_Map_Icon" },
    { "minimap", "NewUI_MiniMap_Icon" },
    { "area_search", "NewUI_AreaSearch_Icon" },
    { "gestures", "NewUI_Gestures_Icon" },
    { "places", "NewUI_Landmarks_Icon" },
    { "people", "NewUI_Contacts_Icon" },
    { "chat", "NewUI_Chat_Icon" },
    { "preferences", "NewUI_Settings_Icon" },
    { "search", "NewUI_Search_Icon" },
    { "quick_prefs", "NewUI_GraphicsPresets_Icon" },
    { "teleport_history", "NewUI_Recent_Icon" },
    { "build", "NewUI_Object_Icon" },
    // The same thing as an icon the boards draw: the command opens what that icon stands for.
    { "aboutland", "NewUI_Place_Icon" },        // About land: the place (the place chip's icon)
    { "move", "NewUI_Movement_Icon" },          // Walk / run / fly: Movement
    { "profile", "NewUI_Person_Icon" },         // your profile: a person
    { "regiontracker", "NewUI_Region_Icon" },   // regions and their state: a region
    { "snapshottodisk", "NewUI_Download_Icon" }, // a picture straight to disk: Save to disk
    // Drawn in the appendix for the commands no board shows.
    { "avatar", "NewUI_Avatar_Icon" },
    { "compass", "NewUI_Compass_Icon" },
    { "debug", "NewUI_Debug_Icon" },
    { "destinations", "NewUI_Destinations_Icon" },
    { "weather", "NewUI_Weather_Icon" },
    { "ao", "NewUI_Animation_Icon" },
    { "radar", "NewUI_Radar_Icon" },
    { "group_titles", "NewUI_Tag_Icon" },
    { "howto", "NewUI_Guidebook_Icon" },
    { "local_assets", "NewUI_File_Icon" },
    { "marketplace", "NewUI_Marketplace_Icon" },
    { "marketplacelistings", "NewUI_Shop_Icon" },
    { "personal_lighting", "NewUI_Lighting_Icon" },
    { "picks", "NewUI_Picks_Icon" },
    { "poser", "NewUI_Pose_Icon" },
    { "scripts", "NewUI_Scripts_Icon" },
    { "stats", "NewUI_Statistics_Icon" },
    { "view", "NewUI_View_Icon" },
    { "reporter", "NewUI_Report_Icon" },
    { "gridstatus", "NewUI_GridStatus_Icon" },
    { "myenvironments", "NewUI_Environments_Icon" },
    { "360capture", "NewUI_Capture360_Icon" },
    { "lightbox", "NewUI_PhotoStudio_Icon" },
    { "video_studio", "NewUI_VideoStudio_Icon" },
    { "scopes", "NewUI_Scopes_Icon" },
    { "recorder", "NewUI_Recorder_Icon" },
    { "performance", "NewUI_Performance_Icon" },
    { "webbrowser", "NewUI_Browser_Icon" },
    { "avatar_align", "NewUI_Alignment_Icon" },
    { "face_nearest_avatar", "NewUI_FaceNearest_Icon" },
};

// The set's icon for a command, or "" for a name the table does not have (its classic icon stays).
inline const char* forCommand(const char* name)
{
    if (!name)
        return "";
    for (const Entry& e : kCommandIcons)
        if (std::strcmp(e.command, name) == 0)
            return e.texture;
    return "";
}
// The floater (its name in LLFloaterReg) -> the command that opens it, for a pinned tab or setting:
// it shows the icon of the window it belongs to (the command's icon above). Only floaters a command
// opens; Settings pages are "preferences".
struct Window
{
    const char* floater;
    const char* command;
};
inline constexpr Window kWindowCommands[] = {
    { "about_land", "aboutland" },
    { "photo_studio", "lightbox" }, // (Photo Studio's command keeps its old id)
    { "appearance", "appearance" },
    { "avatar_welcome_pack", "avatar" },
    { "build", "build" },
    { "im_container", "chat" },
    { "compass", "compass" },
    { "destinations", "destinations" },
    { "gestures", "gestures" },
    { "sl_ao", "ao" },
    { "wearable_favorites", "favorite_wearables" },
    { "area_search", "area_search" },
    { "fs_radar", "radar" },
    { "fs_group_titles", "group_titles" },
    { "guidebook", "howto" },
    { "inventory", "inventory" },
    { "local_assets", "local_assets" },
    { "world_map", "map" },
    { "marketplace", "marketplacelistings" },
    { "mini_map", "minimap" },
    { "moveview", "move" },
    { "people", "people" },
    { "env_adjust_snapshot", "personal_lighting" },
    { "places", "places" },
    { "fs_teleporthistory", "teleport_history" },
    { "quick_prefs", "quick_prefs" },
    { "sl_pose_studio", "poser" },
    { "preferences", "preferences" },
    { "region_tracker", "regiontracker" },
    { "my_scripts", "scripts" },
    { "stats", "stats" },
    { "search", "search" },
    { "snapshot", "snapshot" },
    { "camera", "view" },
    { "reporter", "reporter" },
    { "grid_status", "gridstatus" },
    { "my_environments", "myenvironments" },
    { "360capture", "360capture" },
    { "recorder", "recorder" },
    { "performance", "performance" },
};

// Windows no command opens, but a menu does (or that a command opens under another floater name): the
// window's icon directly (board 43). A floater is in kWindowCommands or here, not both.
struct WindowIcon
{
    const char* floater;
    const char* texture;
};
inline constexpr WindowIcon kWindowIcons[] = {
    // the new interface's windows with no classic window's icon to borrow (their header's icon, decision 26)
    { "profile", "NewUI_Person_Icon" },
    { "group_profile", "NewUI_Contacts_Icon" },
    { "image", "NewUI_Texture_Icon" },
    { "settings_monitor", "NewUI_Statistics_Icon" },
    { "photo_scopes", "NewUI_Scopes_Icon" },
    { "photo_seam", "NewUI_Scopes_Icon" },
    { "animation_explorer", "NewUI_Animation_Icon" },
    { "beacons", "NewUI_Beacons_Icon" },
    { "blocked", "NewUI_Privacy_Icon" },
    { "build_options", "NewUI_Building_Icon" },
    { "bumps", "NewUI_Statistics_Icon" },
    { "conversation", "NewUI_Chat_Icon" },
    { "experiences", "NewUI_Experiences_Icon" },
    { "font_test", "NewUI_Debug_Icon" },
    { "fs_kill_feed", "NewUI_Combat_Icon" },
    { "fs_poser", "NewUI_Pose_Icon" },
    { "fs_sound_emitter_blacklist", "NewUI_SoundBlacklist_Icon" },
    { "game_control_debug", "NewUI_Debug_Icon" },
    { "game_control_overlay", "NewUI_Controls_Icon" },
    { "gesture_sets", "NewUI_Gestures_Icon" },
    { "gmdx_loadouts", "NewUI_Loadouts_Icon" },
    { "god_tools", "NewUI_Debug_Icon" },
    { "imcontacts", "NewUI_Contacts_Icon" },
    { "inventory_thumbnails_helper", "NewUI_Inventory_Icon" },
    { "lagmeter", "NewUI_Performance_Icon" },
    { "land_holdings", "NewUI_Place_Icon" },
    { "marketplace_listings", "NewUI_Shop_Icon" },
    { "mem_leaking", "NewUI_Debug_Icon" },
    { "music_ticker", "NewUI_Play_Icon" },
    { "notification_well_window", "NewUI_Bell_Icon" },
    { "notifications_console", "NewUI_Bell_Icon" },
    { "pathfinding_characters", "NewUI_Pathfinding_Icon" },
    { "pathfinding_console", "NewUI_Pathfinding_Icon" },
    { "perms_default", "NewUI_Lock_Icon" },
    { "region_debug_console", "NewUI_Debug_Icon" },
    { "region_info", "NewUI_Region_Icon" },
    { "rlv_behaviours", "NewUI_Restrictions_Icon" },
    { "rlv_console", "NewUI_Debug_Icon" },
    { "rlv_locks", "NewUI_Lock_Icon" },
    { "rlv_strings", "NewUI_Restrictions_Icon" },
    { "scene_load_stats", "NewUI_Statistics_Icon" },
    { "script_debug", "NewUI_Scripts_Icon" },
    { "settings_color", "NewUI_Settings_Icon" },
    { "sl_about", "NewUI_Info_Icon" },
    { "sl_ao_editor", "NewUI_Animation_Icon" },
    { "sl_first_run", "NewUI_Guidebook_Icon" },
    { "sl_pose_creator", "NewUI_Pose_Icon" },
    { "slapp_test", "NewUI_Debug_Icon" },
    { "sound_explorer", "NewUI_Volume_Icon" },
    { "toybox", "NewUI_Toybox_Icon" },
    { "transaction_log", "NewUI_Payment_Icon" },
    { "ui_preview", "NewUI_Debug_Icon" },
    { "viewer_import", "NewUI_Download_Icon" },
    { "window_size", "NewUI_Debug_Icon" },
};

// A tab's or setting's own icon (a drawing of its own), by its command-index id ("section:<floater>/
// <tab chain>", "section:native/<page>", "setting:<floater>/<control>"). Drawn per board 41.
struct Own
{
    const char* id;
    const char* texture;
};
inline constexpr Own kOwnIcons[] = {
    // The Edit window's tabs (floater "build"; the Object tab keeps the window's own icon, the same drawing).
    { "section:build/General", "NewUI_General_Icon" },
    { "section:build/Features", "NewUI_Features_Icon" },
    { "section:build/Texture", "NewUI_Texture_Icon" },
    { "section:build/Contents", "NewUI_Contents_Icon" },
    { "section:build/Links", "NewUI_Link_Icon" },
    // Menu items pinned to a bar that open their window through a function of their own (no floater
    // name to look up): the window's drawing in the set.
    { "menu:/World/weather_menu_item", "NewUI_Weather_Icon" },
    { "menu:/Me/Photo Studio", "NewUI_PhotoStudio_Icon" },
    { "menu:/Avatar/SL AO Enabled", "NewUI_Animation_Icon" },
    { "menu:/Communicate/SL AO Enabled", "NewUI_Animation_Icon" },
    { "menu:/World/Take Snapshot", "NewUI_Camera_Icon" },
    { "menu:/World/Video Studio", "NewUI_VideoStudio_Icon" },
    { "menu:/BuildTools/Show Build Tools", "NewUI_Object_Icon" },
};

// An inventory folder with a drawing of its own (board 41): "trash", "inbox" (Received items) and
// "library"; "" for any other folder, which keeps the folder type's classic icon.
inline const char* forFolderKind(const char* kind)
{
    if (!kind)
        return "";
    if (std::strcmp(kind, "trash") == 0)
        return "NewUI_Trash_Icon";
    if (std::strcmp(kind, "inbox") == 0)
        return "NewUI_Inbox_Icon";
    if (std::strcmp(kind, "library") == 0)
        return "NewUI_Library_Icon";
    return "";
}

// The icon of the window `floater` (its command's, else the direct table's), or "" when it has none.
inline const char* forWindow(const char* floater)
{
    if (!floater)
        return "";
    for (const Window& w : kWindowCommands)
        if (std::strcmp(w.floater, floater) == 0)
            return forCommand(w.command);
    for (const WindowIcon& w : kWindowIcons)
        if (std::strcmp(w.floater, floater) == 0)
            return w.texture;
    return "";
}

// The icon a pinned tab or setting shows: its own drawing when it has one, else the window it
// belongs to, else "" (the generic panel / menu icon stays).
inline const char* forEntry(const char* id, const char* floater)
{
    if (id && *id)
        for (const Own& o : kOwnIcons)
            if (*o.id && std::strcmp(o.id, id) == 0)
                return o.texture;
    return forWindow(floater);
}
} // namespace ssicons
