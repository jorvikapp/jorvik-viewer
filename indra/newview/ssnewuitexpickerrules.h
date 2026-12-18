// #703 The texture and material picker's rules (proposal 32, boards 38 and 38b): which slot takes what, which buttons
// "Now" offers, the sources, which items may go on the faces (classic's permission filter), search, sorting, the folder
// tree and the lines the window says. Standard library only: host-tested by scripts/check/test_newui_texpicker.cpp (the
// newui-texpicker check). The controller is ssnewuitexpicker.cpp, its document ssnewuitexpickerdocs.h.
#pragma once

#include <algorithm>
#include <cstddef>
#include <set>
#include <string>
#include <vector>

namespace sstexpick
{
// The slot that asked: a Blinn-Phong map, a PBR map (an override of the material), the PBR material, a light's
// projected texture (Features), or a picture another window keeps: a profile photo (Profile) or a parcel's picture or
// media texture (About this place). A picture is a texture set when it is chosen, never shown on faces first.
enum class Slot
{
    Diffuse,
    Normal,
    Specular,
    PbrBase,
    PbrNormal,
    PbrMetalRough,
    PbrEmissive,
    Material,
    Projector,
    ProfilePhoto,
    ParcelPicture
};

inline bool isMaterial(Slot s) { return s == Slot::Material; }
inline bool isPicture(Slot s) { return s == Slot::ProfilePhoto || s == Slot::ParcelPicture; }
inline bool isPbrMap(Slot s) { return s == Slot::PbrBase || s == Slot::PbrNormal || s == Slot::PbrMetalRough || s == Slot::PbrEmissive; }

// The header's title: the slot as the Edit window labels it.
inline const char* slotTitle(Slot s)
{
    switch (s)
    {
    case Slot::Diffuse: return "Diffuse";
    case Slot::Normal: return "Normal";
    case Slot::Specular: return "Specular";
    case Slot::PbrBase: return "Base color";
    case Slot::PbrNormal: return "Normal";
    case Slot::PbrMetalRough: return "Metal-rough";
    case Slot::PbrEmissive: return "Emissive";
    case Slot::Material: return "PBR material";
    case Slot::Projector: return "Projected texture";
    case Slot::ProfilePhoto: return "Profile photo";
    case Slot::ParcelPicture: return "Parcel picture";
    }
    return "";
}
inline const char* noun(Slot s, bool plural) { return isMaterial(s) ? (plural ? "materials" : "material") : (plural ? "textures" : "texture"); }

// ---- "Now": what the faces have, and beside it classic's Default, Blank, Transparent and None, each only where the slot
// takes it (decision 32): Transparent on the color maps, None where the slot may be empty (classic's allow_no_texture:
// not the diffuse texture), Default where classic has a default image for the slot ----
enum Quick : unsigned
{
    QuickDefault     = 1u << 0,
    QuickBlank       = 1u << 1,
    QuickTransparent = 1u << 2,
    QuickNone        = 1u << 3
};
inline unsigned quick(Slot s)
{
    switch (s)
    {
    case Slot::Diffuse: return QuickDefault | QuickBlank | QuickTransparent;
    case Slot::Normal: return QuickDefault | QuickBlank | QuickNone;
    case Slot::Specular: return QuickDefault | QuickBlank | QuickNone;
    case Slot::PbrBase: return QuickDefault | QuickBlank | QuickTransparent | QuickNone;
    case Slot::PbrNormal:
    case Slot::PbrMetalRough:
    case Slot::PbrEmissive:
    case Slot::Material:
    case Slot::Projector: return QuickBlank | QuickNone;
    case Slot::ProfilePhoto: return 0; // (classic's photo picker: no buttons; Profile's own menu removes the photo)
    case Slot::ParcelPicture: return QuickBlank | QuickTransparent | QuickNone; // (classic's land texture controls)
    }
    return 0;
}
inline const char* quickLabel(Quick q)
{
    switch (q)
    {
    case QuickDefault: return "Default";
    case QuickBlank: return "Blank";
    case QuickTransparent: return "Transparent";
    case QuickNone: return "None";
    }
    return "";
}
// The buttons in their order (the board's: Default, Blank, Transparent, None).
inline std::vector<Quick> quickButtons(Slot s)
{
    std::vector<Quick> out;
    for (Quick q : { QuickDefault, QuickBlank, QuickTransparent, QuickNone })
        if (quick(s) & q)
            out.push_back(q);
    return out;
}

// ---- the sources (the tool row): Inventory, On disk (classic's Local), Bake (classic's Bake on Mesh, the diffuse texture
// only, as classic's panel enables it); a picture takes inventory textures only (a local file is this computer's alone) ----
enum class Source
{
    Inventory,
    OnDisk,
    Bake
};
inline std::vector<Source> sources(Slot s)
{
    if (isPicture(s))
        return { Source::Inventory };
    std::vector<Source> out = { Source::Inventory, Source::OnDisk };
    if (s == Slot::Diffuse)
        out.push_back(Source::Bake);
    return out;
}
// Where the picker opens: on Bake when every face carries a Bake channel (which one may differ; Now marks it when they
// agree) and the slot offers Bake, else on Inventory (faces mixing bakes and textures too).
inline Source startSource(Slot s, bool allBaked)
{
    if (allBaked)
        for (Source x : sources(s))
            if (x == Source::Bake)
                return Source::Bake;
    return Source::Inventory;
}
// A tile's tint: a material's base color factor (0..1 sRGB, clamped) as "#rrggbb", the picture's image-color.
inline std::string tintText(float r, float g, float b)
{
    auto byte = [](float v) { return int(std::min(1.f, std::max(0.f, v)) * 255.f + 0.5f); };
    static const char* const hex = "0123456789abcdef";
    std::string out = "#";
    for (int v : { byte(r), byte(g), byte(b) })
    {
        out += hex[v >> 4];
        out += hex[v & 15];
    }
    return out;
}
inline const char* sourceLabel(Source s)
{
    switch (s)
    {
    case Source::Inventory: return "Inventory";
    case Source::OnDisk: return "On disk";
    case Source::Bake: return "Bake";
    }
    return "";
}
// Pick from world (classic's pipette): textures only, as classic hides it for materials (a face carries no material item).
inline bool pickFromWorld(Slot s) { return !isMaterial(s); }

// A file On disk takes: an image for a texture, a .gltf or .glb for a material (classic's local lists).
inline std::string extension(const std::string& file)
{
    const size_t dot = file.find_last_of('.');
    const size_t sep = file.find_last_of("/\\");
    if (dot == std::string::npos || (sep != std::string::npos && dot < sep))
        return std::string();
    std::string ext = file.substr(dot + 1);
    for (char& c : ext)
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
    return ext;
}
inline bool diskFileFits(const std::string& file, Slot s)
{
    const std::string ext = extension(file);
    if (isMaterial(s))
        return ext == "gltf" || ext == "glb";
    return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "tga" || ext == "bmp" || ext == "webp";
}
// A path's last part (On disk names a file by it).
inline std::string fileName(const std::string& path)
{
    const size_t sep = path.find_last_of("/\\");
    return sep == std::string::npos ? path : path.substr(sep + 1);
}

// ---- permissions: only what may go on the faces is listed (classic's immediate filter) ----
struct Perm
{
    bool copy = true, modify = true, transfer = true;
    bool operator==(const Perm& o) const { return copy == o.copy && modify == o.modify && transfer == o.transfer; }
};
// The faces take only items you can copy and transfer: on an attachment (the server cannot change permissions in the
// object you wear) and on every PBR map (an override needs them: classic's PBR map controls), except for a god.
// A parcel's picture takes them always (classic's land controls' filter); a profile photo takes any texture.
inline bool needsCopyTransfer(Slot s, bool attachment, bool god)
{
    if (isPicture(s))
        return s == Slot::ParcelPicture;
    return attachment || (isPbrMap(s) && !god);
}
inline bool allowed(const Perm& p, bool needCopyTransfer) { return !needCopyTransfer || (p.copy && p.transfer); }
// The detail line's permissions: "copy, modify, transfer", "copy, transfer"; none of them "no copy, modify or transfer".
inline std::string permWords(const Perm& p)
{
    std::string out;
    auto add = [&out](bool on, const char* w)
    {
        if (on)
            out += (out.empty() ? "" : ", ") + std::string(w);
    };
    add(p.copy, "copy");
    add(p.modify, "modify");
    add(p.transfer, "transfer");
    return out.empty() ? std::string("no copy, modify or transfer") : out;
}
// The line at the top while the filter hides items (rule 12.4: said before the first click), with how many it hides.
inline std::string restrictionLine(Slot s, bool attachment, int hidden)
{
    std::string line = attachment ? std::string("Worn: only ") + noun(s, true) + " you can copy and transfer are listed."
                                  : std::string(isPicture(s) ? "This picture" : "This map") + " takes only " + noun(s, true) +
                                        " you can copy and transfer.";
    if (hidden == 1)
        line += " 1 other is hidden.";
    else if (hidden > 1)
        line += " " + std::to_string(hidden) + " others are hidden.";
    return line;
}
// Copy texture key: as Inventory's Copy Asset UUID, only for an item with full permissions.
inline bool canCopyKey(const Perm& p, bool inInventory) { return inInventory && p.copy && p.modify && p.transfer; }

// ---- search and order ----
inline char lowerChar(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
inline std::string lower(std::string s)
{
    for (char& c : s)
        c = lowerChar(c);
    return s;
}
// Every word of the query is in the name, case aside (the query's spaces split it).
inline bool matches(const std::string& name, const std::string& query)
{
    const std::string n = lower(name);
    size_t i = 0;
    while (i < query.size())
    {
        while (i < query.size() && query[i] == ' ')
            ++i;
        size_t j = i;
        while (j < query.size() && query[j] != ' ')
            ++j;
        if (j > i && n.find(lower(query.substr(i, j - i))) == std::string::npos)
            return false;
        i = j;
    }
    return true;
}
inline bool hasQuery(const std::string& query) { return query.find_first_not_of(' ') != std::string::npos; }
// Names in order, case aside, a run of digits by its value ("tile2" before "tile10"), as people number their textures.
inline bool nameLess(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size())
    {
        const bool da = a[i] >= '0' && a[i] <= '9', db = b[j] >= '0' && b[j] <= '9';
        if (da && db)
        {
            size_t ie = i, je = j;
            while (ie < a.size() && a[ie] == '0')
                ++ie;
            while (je < b.size() && b[je] == '0')
                ++je;
            size_t ie2 = ie, je2 = je;
            while (ie2 < a.size() && a[ie2] >= '0' && a[ie2] <= '9')
                ++ie2;
            while (je2 < b.size() && b[je2] >= '0' && b[je2] <= '9')
                ++je2;
            if (ie2 - ie != je2 - je)
                return ie2 - ie < je2 - je;
            const int c = a.compare(ie, ie2 - ie, b, je, je2 - je);
            if (c != 0)
                return c < 0;
            i = ie2;
            j = je2;
            continue;
        }
        const char ca = lowerChar(a[i]), cb = lowerChar(b[j]);
        if (ca != cb)
            return ca < cb;
        ++i;
        ++j;
    }
    if ((a.size() - i) != (b.size() - j))
        return a.size() - i < b.size() - j;
    return a < b; // (the same but for case: a stable order)
}

// ---- the lines ----
inline std::string countLine(int n, Slot s)
{
    if (n <= 0)
        return std::string("No ") + noun(s, true);
    return std::to_string(n) + " " + noun(s, n != 1);
}
inline std::string foundLine(int n, int folders)
{
    if (n <= 0)
        return "Nothing found";
    return std::to_string(n) + " found in " + std::to_string(folders) + (folders == 1 ? " folder" : " folders");
}
inline std::string sizeText(int w, int h)
{
    if (w <= 0 || h <= 0)
        return std::string();
    return std::to_string(w) + " \xC3\x97 " + std::to_string(h); // (×, rule 4.6)
}
// The detail line under the grid: name, size when known, permissions (board 38).
inline std::string detailLine(const std::string& name, int w, int h, const std::string& perms)
{
    std::string out = name;
    const std::string size = sizeText(w, h);
    if (!size.empty())
        out += " \xC2\xB7 " + size;
    if (!perms.empty())
        out += " \xC2\xB7 " + perms;
    return out;
}

// ---- Recent: the last chosen first, each once, at most 24, kept between sessions ----
constexpr size_t kRecentMax = 24;
inline void remember(std::vector<std::string>& list, const std::string& key)
{
    if (key.empty())
        return;
    list.erase(std::remove(list.begin(), list.end(), key), list.end());
    list.insert(list.begin(), key);
    if (list.size() > kRecentMax)
        list.resize(kRecentMax);
}

// ---- paging: the grid and the list show a page at a time (the thumbnails a page needs, no more); More adds one ----
constexpr int kPage = 36;
inline int shown(int total, int pages) { return std::max(0, std::min(total, std::max(1, pages) * kPage)); }
inline int moreLeft(int total, int pages) { return std::max(0, total - shown(total, pages)); }

// ---- the folder tree: the folders that hold something the slot takes, and the folders above them ----
struct Folder
{
    std::string name;
    int         parent = -1; // -1: a top folder (My Inventory's own folders, and the Library)
    int         direct = 0;  // its own items the slot takes
    int         total  = 0;  // ... with those of the folders under it (sumTotals)
    bool        library = false;
};
inline void sumTotals(std::vector<Folder>& f)
{
    for (Folder& x : f)
        x.total = 0;
    for (size_t i = 0; i < f.size(); ++i)
    {
        int guard = 0;
        for (int at = int(i); at >= 0 && at < int(f.size()) && guard < 256; at = f[size_t(at)].parent, ++guard)
            f[size_t(at)].total += f[i].direct;
    }
}
struct TreeRow
{
    int  folder = -1;
    int  depth = 0;
    bool open = false, twisty = false;
    int  count = 0; // its own items (none: no number shown)
};
// The rows in order: each level by name, the Library's top folder after My Inventory's; a folder's folders under it while
// it is open. Folders holding nothing the slot takes are not rows.
inline std::vector<TreeRow> treeRows(const std::vector<Folder>& f, const std::set<int>& open)
{
    std::vector<std::vector<int>> kids(f.size() + 1);
    for (size_t i = 0; i < f.size(); ++i)
    {
        if (f[i].total <= 0)
            continue;
        const int p = f[i].parent;
        kids[p >= 0 && p < int(f.size()) ? size_t(p) : f.size()].push_back(int(i));
    }
    for (auto& k : kids)
        std::sort(k.begin(), k.end(), [&f](int a, int b)
        {
            if (f[size_t(a)].library != f[size_t(b)].library && f[size_t(a)].parent < 0 && f[size_t(b)].parent < 0)
                return !f[size_t(a)].library;
            return nameLess(f[size_t(a)].name, f[size_t(b)].name);
        });
    std::vector<TreeRow> out;
    std::vector<std::pair<int, int>> stack; // (folder, depth), last first
    for (auto it = kids[f.size()].rbegin(); it != kids[f.size()].rend(); ++it)
        stack.push_back({ *it, 0 });
    while (!stack.empty() && out.size() < 4096)
    {
        const auto [at, depth] = stack.back();
        stack.pop_back();
        TreeRow r;
        r.folder = at;
        r.depth  = depth;
        r.twisty = !kids[size_t(at)].empty();
        r.open   = r.twisty && open.count(at) != 0;
        r.count  = f[size_t(at)].direct;
        out.push_back(r);
        if (r.open && depth < 32)
            for (auto it = kids[size_t(at)].rbegin(); it != kids[size_t(at)].rend(); ++it)
                stack.push_back({ *it, depth + 1 });
    }
    return out;
}
// A folder with items of its own shows them; one with only folders under it shows everything under it.
inline bool listsBelow(const Folder& f) { return f.direct == 0; }
inline bool isUnder(const std::vector<Folder>& f, int folder, int ancestor)
{
    int guard = 0;
    for (int at = folder; at >= 0 && at < int(f.size()) && guard < 256; at = f[size_t(at)].parent, ++guard)
        if (at == ancestor)
            return true;
    return false;
}
// A folder's path from the top, as names (the breadcrumb) or as one line ("Materials › Leather", a search result's).
inline std::vector<std::string> pathNames(const std::vector<Folder>& f, int folder)
{
    std::vector<std::string> out;
    int guard = 0;
    for (int at = folder; at >= 0 && at < int(f.size()) && guard < 256; at = f[size_t(at)].parent, ++guard)
        out.insert(out.begin(), f[size_t(at)].name);
    return out;
}
inline std::string pathText(const std::vector<Folder>& f, int folder)
{
    std::string out;
    for (const std::string& n : pathNames(f, folder))
        out += (out.empty() ? "" : " \xE2\x80\xBA ") + n;
    return out;
}
// The distinct folders a list of items' folders spans ("in 4 folders").
inline int folderCount(const std::vector<int>& folders)
{
    std::set<int> s(folders.begin(), folders.end());
    return int(s.size());
}

// ---- Bake (classic's Bake on Mesh channels): the channel's name, its BAKED_ code on pointing ----
struct Bake
{
    const char* label;
    const char* code;
};
inline constexpr Bake kBakes[] = { { "Head", "BAKED_HEAD" },         { "Upper body", "BAKED_UPPER" }, { "Lower body", "BAKED_LOWER" },
                                   { "Eyes", "BAKED_EYES" },         { "Skirt", "BAKED_SKIRT" },      { "Hair", "BAKED_HAIR" },
                                   { "Left arm", "BAKED_LEFTARM" },  { "Left leg", "BAKED_LEFTLEG" }, { "Aux 1", "BAKED_AUX1" },
                                   { "Aux 2", "BAKED_AUX2" },        { "Aux 3", "BAKED_AUX3" } };
constexpr int kBakeCount = int(sizeof(kBakes) / sizeof(kBakes[0]));

// ---- the ... menu's own rows (decision 32): the key moves there, Show in Inventory ----
enum class MoreAct
{
    UseKey,
    CopyKey,
    ShowInInventory
};
struct MoreRow
{
    MoreAct     act;
    std::string label;
    bool        on = true;
};
inline std::vector<MoreRow> moreRows(Slot s, bool copyKey, bool inInventory)
{
    const std::string n = noun(s, false);
    return { { MoreAct::UseKey, "Use a " + n + " key\xE2\x80\xA6", true },
             { MoreAct::CopyKey, "Copy " + n + " key", copyKey },
             { MoreAct::ShowInInventory, "Show in Inventory", inInventory } }; // (no classic row: Edit has the door)
}

// ---- preview on the faces (classic's live preview; Cancel takes it back) ----
// Blinn-Phong's normal and specular maps are put back by sending the one map again (classic's cancel), so faces whose
// maps differ cannot be put back one by one: those preview only when the faces agree. Every other slot puts each face
// back as it was.
// A picture has no faces: it is set on Choose.
inline bool canPreview(Slot s, bool facesAgree)
{
    return !isPicture(s) && !((s == Slot::Normal || s == Slot::Specular) && !facesAgree);
}
// The places above the folders: On this object only where the choice goes on the selected faces.
inline bool onObject(Slot s) { return !isPicture(s); }

// A typed key: 36 characters in the 8-4-4-4-12 form, hex digits, spaces around it ignored; "" when it is not one.
inline std::string parseKey(const std::string& text)
{
    const size_t b = text.find_first_not_of(" \t\r\n"), e = text.find_last_not_of(" \t\r\n");
    if (b == std::string::npos)
        return std::string();
    const std::string k = text.substr(b, e - b + 1);
    if (k.size() != 36)
        return std::string();
    for (size_t i = 0; i < k.size(); ++i)
    {
        const char c = k[i];
        if (i == 8 || i == 13 || i == 18 || i == 23)
        {
            if (c != '-')
                return std::string();
        }
        else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return std::string();
    }
    return lower(k);
}
} // namespace sstexpick
