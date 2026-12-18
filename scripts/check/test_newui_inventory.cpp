// #703 Tests for the Inventory panel's pure rules (indra/newview/ssnewuiinventoryrules.h): which
// actions a selection is offered (the row's right-click menu holds every action the face lost),
// Delete only for removable items, the "worn" word, the line-set icon for each classic icon; the
// item menu's entries hidden / greyed and their order (round 3), the inline rename's commit.
#include "ssnewuiinventoryrules.h"

#include <cstdio>
#include <cstring>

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
const ssinv::MenuSlot* slot(const std::vector<ssinv::MenuSlot>& m, const char* name)
{
    for (const auto& e : m)
        if (!e.isMore && e.name == name)
            return &e;
    return nullptr;
}
int at(const std::vector<ssinv::MenuSlot>& m, const char* name)
{
    for (size_t i = 0; i < m.size(); ++i)
        if (!m[i].isMore && m[i].name == name)
            return int(i);
    return -1;
}
const ssinv::Entry* find(const std::vector<ssinv::Entry>& m, const char* id)
{
    for (const auto& e : m)
        if (std::strcmp(e.id, id) == 0)
            return &e;
    return nullptr;
}
} // namespace

int main()
{
    using namespace ssinv;

    // Nothing selected (a press on the empty list): New window is still reachable.
    {
        const auto m = menu(Sel(), false);
        expect(m.size() == 1 && std::strcmp(m[0].id, "newwindow") == 0 && m[0].on, "no selection: only New window");
    }
    // A wearable item, not worn: Open, Wear, Add, Properties, New window, Delete; Take off dimmed.
    {
        Sel s;
        s.sel = s.wearable = s.removable = true;
        const auto m = menu(s, false);
        expect(find(m, "open") && find(m, "open")->on, "item: Open");
        expect(find(m, "replace") && find(m, "replace")->on, "item: Wear offered");
        expect(find(m, "add") && find(m, "add")->on, "item: Add offered");
        expect(find(m, "takeoff") && !find(m, "takeoff")->on, "item not worn: Take off dimmed");
        expect(find(m, "properties"), "item: Properties");
        expect(find(m, "newwindow"), "item: New window");
        expect(find(m, "delete") && find(m, "delete")->on, "removable: Delete on");
        expect(std::strcmp(m.back().id, "delete") == 0, "Delete is last");
    }
    // Worn item: Take off on, Wear / Add dimmed.
    {
        Sel s;
        s.sel = s.wearable = s.worn = s.removable = true;
        const auto m = menu(s, false);
        expect(find(m, "takeoff")->on && !find(m, "replace")->on && !find(m, "add")->on, "worn item: Take off only");
        expect(std::strcmp(find(m, "takeoff")->label, "Take off / Detach") == 0, "worn: label says detach too");
    }
    // Not removable (library, RLVa lock, worn link): Delete dimmed, never on.
    {
        Sel s;
        s.sel = s.wearable = true;
        s.library = true;
        const auto m = menu(s, false);
        expect(find(m, "delete") && !find(m, "delete")->on, "not removable: Delete dimmed");
        expect(!deleteAllowed(s), "deleteAllowed false when not removable");
        Sel none;
        none.removable = true;
        expect(!deleteAllowed(none), "deleteAllowed false with no selection");
        s.sel = s.removable = true;
        expect(deleteAllowed(s), "deleteAllowed for a removable selection");
    }
    // A folder: open / close by state, outfit actions, new folder not in the library.
    {
        Sel s;
        s.sel = s.folder = s.wearable = s.removable = true;
        auto m = menu(s, false);
        expect(std::strcmp(find(m, "toggle")->label, "Open folder") == 0, "closed folder: Open folder");
        expect(find(m, "replace") && find(m, "add") && find(m, "takeoff") && !find(m, "takeoff")->on, "folder: outfit actions, take off dimmed");
        expect(find(m, "newfolder") && find(m, "newfolder")->on, "folder: New folder");
        expect(!find(m, "open") && !find(m, "properties"), "folder: no item Open / Properties");
        m = menu(s, true);
        expect(std::strcmp(find(m, "toggle")->label, "Close folder") == 0, "open folder: Close folder");
        s.library = true;
        s.removable = false;
        m = menu(s, false);
        expect(!find(m, "newfolder")->on, "library folder: New folder dimmed");
    }
    // The classic window and the face's old buttons are not menu rows.
    {
        Sel s;
        s.sel = s.wearable = true;
        for (const auto& e : menu(s, false))
            expect(std::strstr(e.label, "classic") == nullptr && std::strstr(e.label, "rows") == nullptr, "no classic link or count in the row menu");
    }

    // The word on a worn row.
    expect(std::strcmp(wornWord(), "worn") == 0, "the word is worn");

    // Line-set icons, never a classic bitmap.
    expect(std::strcmp(iconName("Inv_FolderClosed"), "NewUI_Folder_Icon") == 0, "closed folder");
    expect(std::strcmp(iconName("Inv_FolderOpen"), "NewUI_Folder_Icon") == 0, "open folder: same line icon");
    expect(std::strcmp(iconName("Inv_TrashClosed"), "NewUI_Folder_Icon") == 0, "special folders are folders");
    expect(std::strcmp(iconName("Inv_Shirt"), "NewUI_Appearance_Icon") == 0, "shirt: appearance");
    expect(std::strcmp(iconName("Inv_Clothing"), "NewUI_Appearance_Icon") == 0, "clothing: appearance");
    expect(std::strcmp(iconName("Inv_Animation"), "NewUI_Animation_Icon") == 0, "animation");
    expect(std::strcmp(iconName("Inv_Gesture"), "NewUI_Gestures_Icon") == 0, "gesture");
    expect(std::strcmp(iconName("Inv_Landmark"), "NewUI_Landmarks_Icon") == 0, "landmark");
    expect(std::strcmp(iconName("Inv_CallingCard"), "NewUI_Person_Icon") == 0, "calling card");
    expect(std::strcmp(iconName("Inv_Object"), "NewUI_Object_Icon") == 0, "object");
    expect(std::strcmp(iconName("Inv_Script"), "NewUI_Scripts_Icon") == 0, "script");
    expect(std::strcmp(iconName("Inv_Notecard"), "NewUI_File_Icon") == 0, "notecard: file");
    expect(std::strcmp(iconName("Inv_Texture"), "NewUI_File_Icon") == 0, "texture: file");
    expect(std::strcmp(iconName("Inv_Whatever"), "NewUI_File_Icon") == 0, "unknown: file");
    expect(std::strcmp(iconName(""), "NewUI_File_Icon") == 0, "empty: file");

    // A flat view's label names the folder; the tree's does not.
    expect(rowLabel("Boots", "Shoes", true) == "Boots  -  Shoes", "flat row names its folder");
    expect(rowLabel("Boots", "Shoes", false) == "Boots", "tree row is the name");
    expect(rowLabel("Boots", "", true) == "Boots", "flat row without a folder");

    // ---- the item menu (round 3) ----
    // An entry no selected type's own rules list is hidden, even when the selection-wide wear check
    // greyed it (a script: Wear, Add, Attach To, Attach To HUD); listed and runnable now: shown; listed but
    // not runnable now (Paste with nothing copied, Rename on a no-modify item): greyed.
    expect(entryShow(false, false) == Show::Hidden, "not listed, greyed by the selection-wide check: hidden");
    expect(entryShow(false, true) == Show::Hidden, "not listed: hidden");
    expect(entryShow(true, false) == Show::Greyed, "listed, not possible now: greyed");
    expect(entryShow(true, true) == Show::Shown, "listed and possible: shown");

    // A script as the classic rules list it (the menu the owner reported): Properties at the top level right
    // above the editing group, the rest under More, Delete last; no wear entries.
    {
        const std::vector<std::string> script = { "Share", "Open", "Properties", "thumbnail", "Copy Asset UUID", "Show in Main Panel",
                                                  "Rename", "Cut", "Copy", "Paste", "Paste As Link", "Replace Links", "Delete",
                                                  "New folder from selected", "Add to Favorites", "Pin to Toolbar" };
        const auto m = itemMenu(script);
        expect(at(m, "Open") == 0 && !m[0].lineAbove, "script: Open first, no line above it");
        expect(at(m, "Properties") >= 0, "script: Properties at the top level");
        expect(at(m, "Properties") + 1 == at(m, "Rename"), "script: Properties right above Rename");
        expect(at(m, "Properties") > at(m, "Show in Main Panel"), "script: Properties after the opening entries");
        expect(slot(m, "Rename") && slot(m, "Rename")->lineAbove, "script: a line above the editing group");
        expect(!slot(m, "Wearable And Object Wear") && !slot(m, "Attach To"), "script: no wear entries");
        expect(!m.empty() && m.back().name == "Delete" && m.back().bad && m.back().lineAbove, "script: Delete last, bad, a line above");
        const MenuSlot* more = nullptr;
        for (const auto& e : m)
            if (e.isMore) more = &e;
        expect(more && more->lineAbove, "script: More with a line above");
        expect(more && more->more.size() == 7 && more->more[0] == "Share" && more->more[1] == "thumbnail",
               "script: More holds the rest in the classic order");
        bool propsInMore = false;
        for (const auto& name : more ? more->more : std::vector<std::string>())
            propsInMore |= name == "Properties";
        expect(!propsInMore, "script: Properties is not in More");
    }
    // No line starts the menu and no More is empty: only Delete; only editing entries; only More entries.
    {
        const auto onlyDelete = itemMenu({ "Delete" });
        expect(onlyDelete.size() == 1 && !onlyDelete[0].lineAbove && onlyDelete[0].bad, "only Delete: one row, no line");
        const auto editing = itemMenu({ "Copy", "Paste" });
        expect(editing.size() == 2 && !editing[0].lineAbove && !editing[1].lineAbove, "only editing: no line, no More");
        const auto rest = itemMenu({ "Share", "Copy UUID" });
        expect(rest.size() == 1 && rest[0].isMore && !rest[0].lineAbove && rest[0].more.size() == 2, "only More entries: More first, no line");
        expect(itemMenu({}).empty(), "nothing listed: no rows");
        // Clothing and objects are added, never worn in place of what is on (the owner, 2026-12-15): Wear goes
        // wherever Add is listed; a body part (no Add) keeps Wear.
        const auto clothing = itemMenu({ "Wearable And Object Wear", "Wearable Add", "Attach To", "Properties" });
        expect(!slot(clothing, "Wearable And Object Wear") && clothing[0].name == "Wearable Add", "clothing: Add first, no Wear");
        bool wearInMore = false;
        for (const auto& r : clothing)
            for (const auto& m : r.more)
                wearInMore = wearInMore || m == "Wearable And Object Wear";
        expect(!wearInMore, "clothing: Wear not under More either");
        const auto bodyPart = itemMenu({ "Wearable And Object Wear", "Properties" });
        expect(slot(bodyPart, "Wearable And Object Wear") != nullptr, "a body part keeps Wear");
        expect(activateWithAdd({ "Wearable And Object Wear", "Wearable Add" }) && !activateWithAdd({ "Wearable And Object Wear" }),
               "a double click adds where Add is listed");
        const auto noProps = itemMenu({ "Open", "Rename" });
        expect(noProps.size() == 2 && !slot(noProps, "Properties"), "Properties only when listed");
    }
    // A wearable: Add first (no Wear), then Open, Properties.
    {
        const auto m = itemMenu({ "Open", "Properties", "Wearable And Object Wear", "Wearable Add", "Rename", "Delete" });
        expect(at(m, "Wearable And Object Wear") < 0 && at(m, "Wearable Add") == 0 && at(m, "Open") == 1 && at(m, "Properties") == 2,
               "wearable: Add, Open, Properties");
    }

    // ---- the inline rename: what a commit renames to ("" for nothing) ----
    expect(renamedTo("Old", "New") == "New", "rename: a new name");
    expect(renamedTo("Old", "  New name \t") == "New name", "rename: trimmed");
    expect(renamedTo("Old", "").empty(), "rename: empty does nothing");
    expect(renamedTo("Old", "   ").empty(), "rename: blank does nothing");
    expect(renamedTo("Old", "Old").empty(), "rename: unchanged does nothing");
    expect(renamedTo("Old", " Old ").empty(), "rename: unchanged once trimmed does nothing");
    expect(renamedTo("Old", "old") == "old", "rename: a case change renames");

    // Recent: since the last logoff, or the last day when that is nearer (a relog keeps what was just unpacked)
    const long long day = 24 * 3600, now = 1796600000;
    expect(recentSince(RecentRange::Login, now - 3 * day, now) == now - 3 * day, "recent: a logoff days ago, since then");
    expect(recentSince(RecentRange::Login, now - 600, now) == now - 600, "recent: since the last logoff, as the classic Recent");
    expect(recentSince(RecentRange::Session, now - 3 * day, now, now - 900) == now - 900, "recent: this session, since this login");
    expect(recentSince(RecentRange::Session, now - 3 * day, now) == now, "recent: this session before the login is known: nothing yet");
    expect(std::string(recentRangeLabel(RecentRange::Login)) == "Since last logoff" && std::string(recentRangeLabel(RecentRange::Session)) == "This session",
           "recent: the menu's words for the two");
    expect(recentRange(5) == RecentRange::Session && kRecentMenu[1] == RecentRange::Session, "recent: this session saved as 5, second in the menu");
    expect(recentSince(RecentRange::Login, 0, now) == 0, "recent: never logged off, everything");
    // ... or a span picked in the sort menu (Sky, 2026-12-14), whenever the last logoff was
    expect(recentSince(RecentRange::Hours12, now - 3 * day, now) == now - 12 * 3600, "recent: last 12 hours");
    expect(recentSince(RecentRange::Day, now - 600, now) == now - day, "recent: last day");
    expect(recentSince(RecentRange::Days3, 0, now) == now - 3 * day, "recent: last 3 days");
    expect(recentSince(RecentRange::Week, now - 600, now) == now - 7 * day, "recent: last week");
    expect(recentRange(0) == RecentRange::Login, "recent: the default is since the last logoff");
    expect(recentRange(4) == RecentRange::Week && recentRange(99) == RecentRange::Login, "recent: an unknown saved value reads as since login");
    expect(std::string(recentRangeLabel(RecentRange::Days3)) == "Last 3 days", "recent: the menu's words");
    // Recent by date: a level's folders and items in one order, newest first, a folder dated by the newest item it
    // shows (a folder named Z holding what was just picked up comes first); equal dates: the folder first, then as given
    std::vector<Dated> lv = {{100, true, 0}, {300, false, 1}, {200, true, 2}, {300, true, 3}, {300, false, 4}};
    newestFirst(lv);
    expect(lv[0].index == 3 && lv[1].index == 1 && lv[2].index == 4 && lv[3].index == 2 && lv[4].index == 0,
           "recent: newest first, folders and items together");

    // a drag held over the top or bottom visible row scrolls the list a row at a time, after a moment
    expect(dragScrollStep(0, 10, 5, 100) == -1 && dragScrollStep(9, 10, 5, 100) == 1, "the top row scrolls up, the bottom row down");
    expect(dragScrollStep(0, 10, 0, 100) == 0 && dragScrollStep(9, 10, 90, 100) == 0, "nothing past either end");
    expect(dragScrollStep(4, 10, 5, 100) == 0 && dragScrollStep(-1, 10, 5, 100) == 0, "a middle row, or no row: no scroll");
    expect(dragScrollStep(0, 0, 5, 100) == 0, "no rows fit: no scroll");
    expect(!dragScrollDue(0.2, 1.0) && dragScrollDue(0.35, 1.0), "the first step waits a moment (a quick drop on the row)");
    expect(!dragScrollDue(1.0, 0.03) && dragScrollDue(1.0, 0.07), "then a row every few frames");
    // a drag held over another view's tab switches to it
    expect(!dragTabSwitch(-1, 0, 2.0) && !dragTabSwitch(0, 0, 2.0), "no tab, or the view shown: no switch");
    expect(!dragTabSwitch(1, 0, 0.3) && dragTabSwitch(1, 0, 0.65), "another tab, held a moment: it switches");

    if (gFailures)
        return 1;
    std::printf("newui inventory view tests pass\n");
    return 0;
}
