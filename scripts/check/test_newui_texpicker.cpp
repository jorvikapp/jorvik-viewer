// #703 Tests for the texture and material picker's rules (indra/newview/ssnewuitexpickerrules.h; proposal 32, boards 38
// and 38b): the buttons each slot offers, the sources, the permission filter and its line, search, the order of names,
// the folder tree, Recent, paging, the ... menu's rows, when the faces can preview and typed keys.
#include "ssnewuitexpickerrules.h"

#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
bool has(unsigned set, unsigned bit) { return (set & bit) != 0; }
} // namespace

int main()
{
    using namespace sstexpick;

    // ---- Now's buttons: each only where the slot takes it ----
    expect(has(quick(Slot::Diffuse), QuickDefault) && has(quick(Slot::Diffuse), QuickBlank) && has(quick(Slot::Diffuse), QuickTransparent),
           "diffuse: Default, Blank, Transparent");
    expect(!has(quick(Slot::Diffuse), QuickNone), "diffuse: no None (classic's diffuse texture may not be empty)");
    expect(quickButtons(Slot::PbrBase).size() == 4 && quickButtons(Slot::PbrBase)[0] == QuickDefault && quickButtons(Slot::PbrBase)[3] == QuickNone,
           "base color: all four, in the board's order");
    expect(quick(Slot::Material) == (QuickBlank | QuickNone), "material: Blank and None (board 38b)");
    expect(!has(quick(Slot::Normal), QuickTransparent) && !has(quick(Slot::PbrNormal), QuickTransparent) &&
               !has(quick(Slot::PbrMetalRough), QuickTransparent) && !has(quick(Slot::PbrEmissive), QuickTransparent),
           "Transparent only on the color maps");
    for (Slot s : { Slot::Normal, Slot::Specular, Slot::PbrBase, Slot::PbrNormal, Slot::PbrMetalRough, Slot::PbrEmissive, Slot::Material, Slot::Projector })
        expect(has(quick(s), QuickNone), std::string("None where the slot may be empty: ") + slotTitle(s));
    expect(std::string(quickLabel(QuickTransparent)) == "Transparent", "labels: classic's words");

    // ---- sources, Pick from world ----
    expect(sources(Slot::Diffuse).size() == 3 && sources(Slot::Diffuse)[2] == Source::Bake, "Bake: the diffuse texture only, as classic");
    expect(sources(Slot::Material).size() == 2 && sources(Slot::PbrBase).size() == 2, "no Bake for a material or a PBR map");
    expect(std::string(sourceLabel(Source::OnDisk)) == "On disk", "Local is On disk");
    expect(pickFromWorld(Slot::Diffuse) && pickFromWorld(Slot::PbrNormal) && !pickFromWorld(Slot::Material), "Pick from world: textures only");
    expect(diskFileFits("C:\\pics\\Wood.PNG", Slot::Diffuse) && diskFileFits("a/b.tga", Slot::Normal) && !diskFileFits("a.glb", Slot::Diffuse),
           "On disk: images for a texture");
    expect(diskFileFits("leather.gltf", Slot::Material) && diskFileFits("x.GLB", Slot::Material) && !diskFileFits("x.png", Slot::Material),
           "On disk: .gltf and .glb for a material");
    expect(!diskFileFits("dir.png/file", Slot::Diffuse), "a dot in a folder name is no extension");
    expect(fileName("C:\\a\\b\\oak.png") == "oak.png" && fileName("/x/y.tga") == "y.tga" && fileName("z.jpg") == "z.jpg", "a file's name");

    // ---- permissions (classic's filter) ----
    expect(needsCopyTransfer(Slot::Diffuse, true, false) && !needsCopyTransfer(Slot::Diffuse, false, false), "attachment: copy and transfer");
    expect(needsCopyTransfer(Slot::PbrBase, false, false) && !needsCopyTransfer(Slot::PbrBase, false, true), "a PBR map: copy and transfer, but a god");
    expect(!needsCopyTransfer(Slot::Material, false, false) && needsCopyTransfer(Slot::Material, true, false), "material: on an attachment only");
    Perm noTrans;
    noTrans.transfer = false;
    expect(!allowed(noTrans, true) && allowed(noTrans, false), "no transfer: hidden only where the filter holds");
    Perm full;
    expect(allowed(full, true), "full permissions pass");
    expect(permWords(full) == "copy, modify, transfer", "perm words: all three");
    Perm ct;
    ct.modify = false;
    expect(permWords(ct) == "copy, transfer", "perm words: the board's copy, transfer");
    expect(permWords(Perm{ false, false, false }) == "no copy, modify or transfer", "perm words: none");
    expect(restrictionLine(Slot::Material, true, 3) == "Worn: only materials you can copy and transfer are listed. 3 others are hidden.",
           "the worn line, board 38b's words");
    expect(restrictionLine(Slot::Diffuse, true, 1) == "Worn: only textures you can copy and transfer are listed. 1 other is hidden.", "one hidden");
    expect(restrictionLine(Slot::PbrBase, false, 0) == "This map takes only textures you can copy and transfer.", "a PBR map, nothing hidden");
    expect(canCopyKey(full, true) && !canCopyKey(ct, true) && !canCopyKey(full, false), "copy key: full permissions, an item");

    // ---- search and order ----
    expect(matches("Saddle leather, dark", "leather") && matches("Suede, tan (leather)", "LEATHER"), "search: case aside");
    expect(matches("walnut_basecolor", "wal base") && !matches("walnut_basecolor", "wal normal"), "search: every word");
    expect(matches("anything", "") && matches("anything", "   "), "an empty query matches");
    expect(!hasQuery("   ") && hasQuery(" a "), "a query of spaces is none");
    expect(nameLess("tile2", "tile10") && !nameLess("tile10", "tile2"), "names: digits by value");
    expect(nameLess("Oak", "pine") && nameLess("oak", "Pine"), "names: case aside");
    expect(nameLess("a", "ab") && !nameLess("ab", "a"), "names: a prefix first");
    expect(nameLess("tile02", "tile3"), "names: leading zeros");
    expect(nameLess("Oak", "oak") != nameLess("oak", "Oak"), "names: a stable order for case twins");

    // ---- lines ----
    expect(countLine(12, Slot::Diffuse) == "12 textures" && countLine(1, Slot::Material) == "1 material" && countLine(0, Slot::Diffuse) == "No textures",
           "count line");
    expect(foundLine(7, 4) == "7 found in 4 folders" && foundLine(1, 1) == "1 found in 1 folder" && foundLine(0, 0) == "Nothing found", "found line");
    expect(sizeText(1024, 512) == "1024 \xC3\x97 512" && sizeText(0, 5).empty(), "size");
    expect(detailLine("walnut_basecolor", 1024, 1024, "copy, modify, transfer") ==
               "walnut_basecolor \xC2\xB7 1024 \xC3\x97 1024 \xC2\xB7 copy, modify, transfer",
           "the detail line, board 38's");
    expect(detailLine("x", 0, 0, "copy") == "x \xC2\xB7 copy", "detail: no size until known");

    // ---- Recent ----
    std::vector<std::string> recent = { "a", "b", "c" };
    remember(recent, "b");
    expect(recent.size() == 3 && recent[0] == "b" && recent[1] == "a", "recent: moved to the front, once");
    for (int i = 0; i < 40; ++i)
        remember(recent, "k" + std::to_string(i));
    expect(recent.size() == kRecentMax && recent[0] == "k39", "recent: at most 24, the last first");
    remember(recent, "");
    expect(recent[0] == "k39", "recent: nothing for no key");

    // ---- paging ----
    expect(shown(10, 1) == 10 && shown(200, 1) == kPage && shown(200, 2) == 2 * kPage && shown(200, 9) == 200, "paging");
    expect(moreLeft(200, 1) == 200 - kPage && moreLeft(10, 1) == 0, "more left");

    // ---- the folder tree ----
    // 0 Textures / 1 Building / 2 Wood (12), 3 Stone (18); 4 Skies (6) under Textures; 5 Empty (nothing); 6 Library (top),
    // 7 Library/Bricks (2); 8 Tower Loft kit (5)
    std::vector<Folder> f(9);
    f[0] = { "Textures", -1, 0 };
    f[1] = { "Building", 0, 0 };
    f[2] = { "Wood", 1, 12 };
    f[3] = { "Stone", 1, 18 };
    f[4] = { "Skies", 0, 6 };
    f[5] = { "Empty", 0, 0 };
    f[6] = { "Library", -1, 0 };
    f[6].library = true;
    f[7] = { "Bricks", 6, 2 };
    f[7].library = true;
    f[8] = { "Tower Loft kit", -1, 5 };
    sumTotals(f);
    expect(f[0].total == 36 && f[1].total == 30 && f[6].total == 2 && f[5].total == 0, "totals: a folder's and those under it");
    std::vector<TreeRow> rows = treeRows(f, {});
    expect(rows.size() == 3 && rows[0].folder == 0 && rows[1].folder == 8 && rows[2].folder == 6, "closed: the top folders, the Library last");
    expect(rows[0].twisty && !rows[0].open && rows[1].count == 5 && !rows[1].twisty, "twisty where folders are under it; own count");
    rows = treeRows(f, { 0, 1 });
    expect(rows.size() == 7, "open: Textures, Building, Stone, Wood, Skies, Tower Loft kit, Library");
    expect(rows[1].folder == 1 && rows[1].depth == 1 && rows[2].folder == 3 && rows[2].depth == 2 && rows[3].folder == 2 && rows[4].folder == 4,
           "open: by name, depth under its parent; the empty folder is no row");
    expect(listsBelow(f[1]) && !listsBelow(f[2]), "a folder of folders lists everything under it");
    expect(isUnder(f, 2, 0) && isUnder(f, 2, 2) && !isUnder(f, 2, 4), "under");
    expect(pathText(f, 2) == "Textures \xE2\x80\xBA Building \xE2\x80\xBA Wood" && pathNames(f, 7).size() == 2, "path");
    expect(folderCount({ 2, 2, 3, 7 }) == 3, "folders spanned");
    // a broken parent chain never loops
    std::vector<Folder> loop(2);
    loop[0] = { "a", 1, 1 };
    loop[1] = { "b", 0, 1 };
    sumTotals(loop);
    expect(pathNames(loop, 0).size() <= 256, "a loop ends");

    // ---- Bake ----
    expect(kBakeCount == 11 && std::string(kBakes[0].code) == "BAKED_HEAD" && std::string(kBakes[10].label) == "Aux 3", "the eleven channels");

    // ---- the ... menu ----
    std::vector<MoreRow> more = moreRows(Slot::Diffuse, false, true);
    expect(more.size() == 3 && more[0].label == "Use a texture key\xE2\x80\xA6" && !more[1].on && more[2].label == "Show in Inventory",
           "more: key rows, Show in Inventory; no classic picker (a window of Edit's: Edit has the classic door)");
    expect(moreRows(Slot::Material, true, false)[0].label == "Use a material key\xE2\x80\xA6" && !moreRows(Slot::Material, true, false)[2].on,
           "more: a material's words");

    // ---- preview ----
    expect(canPreview(Slot::Diffuse, false) && canPreview(Slot::Material, false) && canPreview(Slot::PbrBase, false), "preview: put back face by face");
    expect(!canPreview(Slot::Normal, false) && canPreview(Slot::Normal, true) && !canPreview(Slot::Specular, false), "preview: BP maps when they agree");
    // pictures (Profile's photos, a parcel's picture and media texture): textures, set on Choose
    expect(isPicture(Slot::ProfilePhoto) && isPicture(Slot::ParcelPicture) && !isPicture(Slot::Projector), "pictures");
    expect(!canPreview(Slot::ProfilePhoto, true) && !canPreview(Slot::ParcelPicture, true), "a picture is not previewed");
    expect(quick(Slot::ProfilePhoto) == 0u, "profile photo: no Now buttons (classic's)");
    expect(quickButtons(Slot::ParcelPicture).size() == 3 && quickButtons(Slot::ParcelPicture)[0] == QuickBlank &&
               quickButtons(Slot::ParcelPicture)[2] == QuickNone, "parcel picture: Blank, Transparent, None");
    expect(sources(Slot::ProfilePhoto).size() == 1 && sources(Slot::ParcelPicture)[0] == Source::Inventory, "pictures: inventory only");
    expect(!onObject(Slot::ProfilePhoto) && !onObject(Slot::ParcelPicture) && onObject(Slot::Diffuse) && onObject(Slot::Material),
           "On this object: faces only");
    expect(needsCopyTransfer(Slot::ParcelPicture, false, true) && !needsCopyTransfer(Slot::ProfilePhoto, true, false),
           "copy and transfer: a parcel's picture always, a profile photo never");
    expect(restrictionLine(Slot::ParcelPicture, false, 2) == "This picture takes only textures you can copy and transfer. 2 others are hidden.",
           "a picture's filter line");
    expect(!isMaterial(Slot::ProfilePhoto) && pickFromWorld(Slot::ParcelPicture), "pictures are textures");

    // ---- where it opens: Bake for faces that all carry bakes (the slot offering it), else Inventory ----
    expect(startSource(Slot::Diffuse, true) == Source::Bake, "diffuse, every face baked: Bake");
    expect(startSource(Slot::Diffuse, false) == Source::Inventory, "diffuse, no bake or bakes mixed with textures: Inventory");
    expect(startSource(Slot::PbrBase, true) == Source::Inventory && startSource(Slot::Material, true) == Source::Inventory &&
               startSource(Slot::ProfilePhoto, true) == Source::Inventory,
           "a slot without Bake: Inventory");

    // ---- a material's tint ----
    expect(tintText(1.f, 1.f, 1.f) == "#ffffff" && tintText(0.f, 0.5f, 1.f) == "#0080ff", "tint: sRGB bytes");
    expect(tintText(-1.f, 2.f, 0.f) == "#00ff00", "tint: clamped");

    // ---- keys ----
    expect(parseKey(" 5748DECC-F629-461C-9A36-A35A221FE21F ") == "5748decc-f629-461c-9a36-a35a221fe21f", "a key, spaces around it");
    expect(parseKey("5748decc-f629-461c-9a36-a35a221fe21").empty() && parseKey("5748decc_f629-461c-9a36-a35a221fe21f").empty() &&
               parseKey("zzzzzzzz-f629-461c-9a36-a35a221fe21f").empty() && parseKey("").empty(),
           "not a key");

    if (gFailures)
        std::printf("%d failure(s)\n", gFailures);
    return gFailures ? 1 : 0;
}
