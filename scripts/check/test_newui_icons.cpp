// #703 Tests for the new interface's one icon set (indra/newview/ssnewuiicons.h): which icon of the set
// each command of the tool grid draws. Every command has one (rule 10.6: no classic bitmap left).
#include "ssnewuiicons.h"
#include "ssnewuiwindowicon.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        ++gFailures;
    }
}
} // namespace

int main()
{
    using namespace ssicons;

    // The commands the boards give an icon (pins of boards 1 / 5, the side bar of board 5).
    expect(std::string(forCommand("speak")) == "NewUI_Speak_Icon", "speak: the microphone");
    expect(std::string(forCommand("inventory")) == "NewUI_Inventory_Icon", "inventory: the box");
    expect(std::string(forCommand("appearance")) == "NewUI_Appearance_Icon", "appearance: the shirt");
    expect(std::string(forCommand("favorite_wearables")) == "NewUI_Outfits_Icon", "outfits: the hanger");
    expect(std::string(forCommand("snapshot")) == "NewUI_Camera_Icon", "snapshot: the camera");
    expect(std::string(forCommand("map")) == "NewUI_Map_Icon", "map: the folded map");
    expect(std::string(forCommand("minimap")) == "NewUI_MiniMap_Icon", "mini-map: its own map");
    expect(std::string(forCommand("area_search")) == "NewUI_AreaSearch_Icon", "area search: the radar");
    expect(std::string(forCommand("gestures")) == "NewUI_Gestures_Icon", "gestures: the hand");
    expect(std::string(forCommand("places")) == "NewUI_Landmarks_Icon", "places: the flag of Landmarks");

    // The commands the boards do not show: drawn in the design's icon set appendix.
    expect(std::string(forCommand("scopes")) == "NewUI_Scopes_Icon", "scopes: the curve on its axes");
    expect(std::string(forCommand("stats")) == "NewUI_Statistics_Icon", "statistics: the bar chart");
    expect(std::string(forCommand("performance")) == "NewUI_Performance_Icon", "graphics speed: the gauge");
    expect(std::string(forCommand("reporter")) == "NewUI_Report_Icon", "report abuse: the alert");
    expect(std::string(forCommand("webbrowser")) == "NewUI_Browser_Icon", "web browser: the browser window");
    expect(std::string(forCommand("view")) == "NewUI_View_Icon", "camera controls: the eye");
    expect(std::string(forCommand("ao")) == "NewUI_Animation_Icon", "AO: the walking figure");
    expect(std::string(forCommand("lightbox")) == "NewUI_PhotoStudio_Icon", "Photo Studio: the aperture");
    expect(std::string(forCommand("360capture")) == "NewUI_Capture360_Icon", "360 snapshot: the orbit");
    expect(std::string(forCommand("avatar_align")) == "NewUI_Alignment_Icon", "avatar alignment: the figure between guides");

    // A command that is the same thing as an icon of the set shares it.
    expect(std::string(forCommand("aboutland")) == "NewUI_Place_Icon", "about land: the place");
    expect(std::string(forCommand("move")) == "NewUI_Movement_Icon", "walk / run / fly: Movement");
    expect(std::string(forCommand("profile")) == "NewUI_Person_Icon", "profile: the person");
    expect(std::string(forCommand("regiontracker")) == "NewUI_Region_Icon", "region tracker: the region");
    expect(std::string(forCommand("snapshottodisk")) == "NewUI_Download_Icon", "snapshot to disk: Save to disk");

    // A name that is no command (one added later, before it gets its icon): "" keeps its classic icon.
    expect(std::string(forCommand("no_such_command")).empty(), "unknown command: nothing");
    expect(std::string(forCommand("")).empty(), "empty name: nothing");
    expect(std::string(forCommand("Speak")).empty(), "names are exact, lower case as in commands.xml");

    // Every name the table gives is a texture of the set: NewUI_<Name>_Icon.
    for (const Entry& e : kCommandIcons)
    {
        const std::string n = e.texture;
        expect(n.rfind("NewUI_", 0) == 0 && n.size() > 11 && n.compare(n.size() - 5, 5, "_Icon") == 0,
               "every mapped texture is NewUI_<Name>_Icon");
        expect(e.command[0] != '\0', "every row names a command");
    }
    // No command twice.
    for (const Entry& a : kCommandIcons)
        for (const Entry& b : kCommandIcons)
            expect(&a == &b || std::strcmp(a.command, b.command) != 0, "a command has one icon");

    // A pinned tab or setting shows its window's icon; its own wins; no window icon keeps the generic.
    expect(std::string(forWindow("preferences")) == "NewUI_Settings_Icon", "Settings pages: the Settings icon");
    expect(std::string(forWindow("inventory")) == "NewUI_Inventory_Icon", "Inventory tabs: the box");
    expect(std::string(forEntry("section:native/graphics", "preferences")) == "NewUI_Settings_Icon", "a section: its window's icon");
    expect(std::string(forEntry("setting:build/x", "build")) == "NewUI_Object_Icon", "a setting: its window's icon");
    expect(std::string(forEntry("section:x/y", "no_such_floater")).empty(), "no window icon: generic fallback");
    expect(std::string(forEntry(nullptr, nullptr)).empty(), "null: nothing");
    expect(std::string(forWindow("toybox")) == "NewUI_Toybox_Icon", "a window with no command: the direct table");
    expect(std::string(forEntry("window:rlv_console", "rlv_console")) == "NewUI_Debug_Icon", "a developer window: Debug");
    expect(std::string(forEntry("menu:/Me/Photo Studio", "")) == "NewUI_PhotoStudio_Icon", "a menu item with its own function: its own icon");
    expect(std::string(forEntry("menu:/World/Take Snapshot", "")) == "NewUI_Camera_Icon", "Take Snapshot: the camera");
    for (const WindowIcon& w : kWindowIcons)
    {
        expect(*w.texture != '\0', "every direct window row names an icon");
        expect(*forWindow(w.floater) != '\0', "a direct row resolves");
        for (const Window& v : kWindowCommands)
            expect(std::strcmp(w.floater, v.floater) != 0, "a floater is in the command table or the direct one, not both");
    }
    expect(std::string(forEntry("menu:/World/weather_menu_item", "")) == "NewUI_Weather_Icon", "a pinned menu item: its own drawing (Weather)");
    // Every window's header shows its icon (decision 26, amended 2026-12-13): its document's own, else its classic
    // window's, else its kind's own row. Each native kind that draws none of its own resolves to one.
    for (const char* kind : { "chat", "inventory", "outfits", "outfit_editor", "people", "settings_monitor", "preferences", "image",
                              "landtools", "history", "photo_scopes", "photo_seam", "group", "edit", "land", "profile", "photo_studio" })
    {
        if (sswinicon::of("", kind).empty())
            std::printf("  no header icon: %s\n", kind);
        expect(!sswinicon::of("", kind).empty(), "every native window kind has a header icon");
    }
    expect(sswinicon::ofDocument("<style>.wtic { display: block; decorator: llimage(Inv_Notecard solid); }</style>") == "Inv_Notecard",
           "a document's own header icon is read from its style");
    expect(sswinicon::of(".wtic { decorator: llimage(Inv_Mesh solid); }", "inventory") == "Inv_Mesh", "a document's own icon wins over its kind's");
    expect(sswinicon::ofDocument(".wtick.on { image-color: red; } .x { decorator: llimage(A solid); }").empty(), "another rule's image is not the header's");
    expect(sswinicon::ofDocument(".wmenu .wtick.on { decorator: llimage(NewUI_Check_Icon solid); }").empty(), ".wtick is not the header's icon");
    expect(std::string(forFolderKind("trash")) == "NewUI_Trash_Icon", "the Trash folder: the bin");
    expect(std::string(forFolderKind("inbox")) == "NewUI_Inbox_Icon", "Received items: the inbox");
    expect(std::string(forFolderKind("library")) == "NewUI_Library_Icon", "the Library: the shelf");
    expect(std::string(forFolderKind("clothing")).empty() && std::string(forFolderKind(nullptr)).empty(), "any other folder keeps its own icon");
    for (const Window& w : kWindowCommands)
    {
        expect(*forCommand(w.command) != '\0', "every window row names a command with a set icon");
        for (const Window& v : kWindowCommands)
            expect(&w == &v || std::strcmp(w.floater, v.floater) != 0, "a floater has one row");
    }

    if (gFailures)
        return 1;
    std::printf("newui icons: ok\n");
    return 0;
}
