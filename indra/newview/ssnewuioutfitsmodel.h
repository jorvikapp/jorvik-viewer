// #703 The new interface's outfit windows (decision 22, the design owner's of 2026-11-29): the Appearance panel
// (the outfit chooser, ssnewuioutfits.cpp kind "outfits") and Edit outfit (kind "outfit_editor"). Their pure rules,
// standard headers only, tested by scripts/check/test_newui_outfits.cpp (the newui-outfits check):
//  - the My Outfits tree as rows (folders first, then outfits, in the order the caller gives: the classic list's,
//    by name or favourites first per OutfitListSortOrder), a closed folder hiding what it holds, and its search;
//  - the worn outfit's mark, a word (rule 6.1);
//  - the Wearing list: body parts, clothing, attachments (by point) and temporary attachments, each group under its
//    line with its count, what each row's control says (none for a body part, which cannot be taken off);
//  - the save buttons' state;
//  - Edit outfit's opened outfit (its Selected outfit section): what each piece's row says and offers.
// The windows only present these and call the classic functions (rule 11.7).
#pragma once

#include "ssnewuiparts.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ssoutfits
{
constexpr float kRowDp  = 22.f; // a dense row (rule 5.2: a long list of things)
constexpr float kHeadDp = 28.f; // a group's line in Wearing (caption, at the bottom of a 28 dp row)
constexpr float kLayerDp = 36.f; // a layer in Wearing's stack: its name over a caption (decision 37, board 45)
constexpr int   kMaxDepth = 64; // the tree is walked no deeper (a cycle in a broken inventory ends there)

// ---- the Outfits list ----

// One node of the My Outfits tree as the inventory has it: a folder (a plain category of the tree) or an outfit.
struct Node
{
    std::string id, parent;  // `parent`: the folder it is in, or the root's id
    std::string name;        // as shown
    std::string folded;      // the name lower-cased, for the search
    bool        folder   = false;
    bool        favorite = false;
};

// A row of the Outfits list.
struct Line
{
    size_t node  = 0;     // into the nodes
    int    depth = 0;     // 0 at the root
    bool   open  = false; // a folder shown open: its rows follow
};

namespace detail
{
inline void walk(const std::vector<Node>& nodes, const std::vector<std::vector<size_t>>& kids, size_t at, int depth,
                 const std::set<std::string>& open, const std::string& filter, bool inherit, const std::vector<char>& shown,
                 std::vector<Line>& out)
{
    if (depth >= kMaxDepth)
        return;
    // folders first, each group in the order given
    for (int pass = 0; pass < 2; ++pass)
        for (size_t k : kids[at])
        {
            const Node& n = nodes[k];
            if (n.folder != (pass == 0))
                continue;
            const bool self = !filter.empty() && n.folded.find(filter) != std::string::npos;
            if (!filter.empty() && !inherit && !shown[k])
                continue;
            Line l;
            l.node  = k;
            l.depth = depth;
            l.open  = n.folder && (filter.empty() ? open.count(n.id) != 0 : true); // (a search shows its folders open)
            out.push_back(l);
            if (l.open)
                walk(nodes, kids, k, depth + 1, open, filter, inherit || self, shown, out);
        }
}

// Whether node `k` shows under `filter`: its name has it, or a folder of it shows (a match inside).
inline bool mark(const std::vector<Node>& nodes, const std::vector<std::vector<size_t>>& kids, size_t k, const std::string& filter,
                 std::vector<char>& shown, int depth)
{
    bool any = nodes[k].folded.find(filter) != std::string::npos;
    if (nodes[k].folder && depth < kMaxDepth)
        for (size_t c : kids[k])
            any = mark(nodes, kids, c, filter, shown, depth + 1) || any;
    shown[k] = any ? 1 : 0;
    return any;
}
} // namespace detail

// The tree's rows under `root`: in each folder its folders first, then its outfits, each in the order the nodes
// come in (the caller sorts them as the classic list does); a folder not in `open` hides what it holds. With a
// `filter` (lower-cased): only the outfits and folders whose name has it, the folders on their way, and everything
// inside a folder whose name has it, every folder shown open.
inline std::vector<Line> lines(const std::vector<Node>& nodes, const std::string& root, const std::set<std::string>& open,
                               const std::string& filter = std::string())
{
    // kids[i] for node i; the root's children in the extra last slot
    const size_t rootSlot = nodes.size();
    std::vector<std::vector<size_t>> kids(nodes.size() + 1);
    std::map<std::string, size_t> folders;
    for (size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].folder)
            folders.emplace(nodes[i].id, i);
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        if (nodes[i].parent == root)
        {
            kids[rootSlot].push_back(i);
            continue;
        }
        const auto p = folders.find(nodes[i].parent);
        if (p != folders.end() && p->second != i)
            kids[p->second].push_back(i);
    }
    std::vector<char> shown(nodes.size(), 0);
    if (!filter.empty())
        for (size_t k : kids[rootSlot])
            detail::mark(nodes, kids, k, filter, shown, 0);
    std::vector<Line> out;
    detail::walk(nodes, kids, rootSlot, 0, open, filter, false, shown, out);
    return out;
}

// The worn outfit's mark (rule 6.1, a word in the row's caption): "worn", and "worn, changed" once what is worn
// differs from it; nothing on any other outfit.
inline const char* wornWord(bool isBase, bool dirty)
{
    if (!isBase)
        return "";
    return dirty ? "worn, changed" : "worn";
}

// ---- the save buttons ----

// "Save changes": on while an outfit is worn (the base outfit), what is worn differs from it and no outfit change
// is under way; greyed otherwise, saying why (rule 6.2). "Save as new…" is always beside it, greyed only while an
// outfit change is under way.
struct Save
{
    bool        on = false;
    std::string why;   // the greyed button's reason (on pointing)
    bool        asNewOn = true;
    std::string asNewWhy;
};
inline Save saveState(bool hasBase, bool dirty, bool locked, const std::string& baseName)
{
    Save s;
    if (locked)
    {
        s.why = s.asNewWhy = "Wait until the outfit has finished changing";
        s.asNewOn = false;
        return s;
    }
    if (!hasBase)
        s.why = "You are not wearing a saved outfit: save it as a new one";
    else if (!dirty)
        s.why = "Nothing changed since you put on " + baseName;
    else
    {
        s.on  = true;
        s.why = "Save what you are wearing into " + baseName;
    }
    s.asNewWhy = "Save what you are wearing as a new outfit";
    return s;
}

// What the outfit area says the worn outfit is ("" for no saved outfit): the name, or "Unsaved outfit".
inline std::string currentName(bool hasBase, const std::string& baseName) { return hasBase ? baseName : std::string("Unsaved outfit"); }

// ---- the Wearing list ----

enum class Group
{
    Layers,    // Wearing's stack (decision 37, board 45): the skin and what paints over it, top first
    BodyParts,
    Clothing,
    Attachments,
    Temporary, // temporary attachments (not in the inventory: Edit outfit only)
    Gestures,  // an outfit's gestures (Edit outfit's opened outfit only: never in what is worn)
    Count
};

inline const char* groupLabel(Group g)
{
    switch (g)
    {
    case Group::Layers: return "Skin and layers";
    case Group::BodyParts: return "Body parts";
    case Group::Clothing: return "Clothing";
    case Group::Attachments: return "Attachments";
    case Group::Temporary: return "Temporary attachments";
    case Group::Gestures: return "Gestures";
    default: return "";
    }
}

// What a group's line says in its count's place ("" the count).
inline const char* groupNote(Group g) { return g == Group::Layers ? "The top one paints last" : ""; }

// Where a wearable type paints in the bake, as the avatar's layer sets order it (skin, tattoo, universal, then the
// clothing from the body out, the alpha masking last); -1 for what paints nothing (body parts but the skin, physics).
inline int layerRank(const std::string& type)
{
    static const char* const kOrder[][2] = {
        { "skin", "" }, { "tattoo", "" }, { "universal", "" }, { "undershirt", "underpants" }, { "socks", "gloves" },
        { "shirt", "pants" }, { "shoes", "" }, { "skirt", "" }, { "jacket", "" }, { "alpha", "" },
    };
    for (int i = 0; i < int(sizeof(kOrder) / sizeof(kOrder[0])); ++i)
        if (type == kOrder[i][0] || (kOrder[i][1][0] && type == kOrder[i][1]))
            return i;
    return -1;
}

// "A", "A and B", "A, B and C" (`last` between the last two; ", " between all when `last` is null).
inline std::string listWords(const std::vector<std::string>& v, const char* last = " and ")
{
    std::string s;
    for (size_t i = 0; i < v.size(); ++i)
        s += (i == 0 ? "" : (last && i + 1 == v.size()) ? last : ", ") + v[i];
    return s;
}

// A layer's caption: its kind and the channels it paints ("Universal · Upper, Lower"), "every channel" when it
// paints all of a universal's (more than the three a skin or tattoo has).
inline std::string layerSub(const std::string& kind, const std::vector<std::string>& paints, size_t typeChannels)
{
    if (paints.empty())
        return kind;
    if (paints.size() >= typeChannels && typeChannels > 3)
        return kind + " \xC2\xB7 every channel";
    return kind + " \xC2\xB7 " + listWords(paints, nullptr);
}

// An alpha's caption: what it hides, all of a channel (the invisible texture) or part of one (any other).
inline std::string alphaSub(const std::vector<std::string>& all, const std::vector<std::string>& part)
{
    std::string s = "Alpha \xC2\xB7 hides ";
    if (all.empty() && part.empty())
        return s + "nothing";
    if (!all.empty())
        s += "all of " + listWords(all, part.empty() ? " and " : nullptr);
    if (!part.empty())
        s += std::string(all.empty() ? "" : ", ") + "part of " + listWords(part);
    return s;
}

// Only an alpha that hides every channel the body shows is a warning: the one case almost never wanted. The viewer
// cannot know why one is worn, so it never takes one off by itself.
inline bool alphaWarns(const std::vector<std::string>& all, const std::vector<std::string>& bodyReads)
{
    if (bodyReads.empty())
        return false;
    for (const std::string& c : bodyReads)
        if (std::find(all.begin(), all.end(), c) == all.end())
            return false;
    return true;
}

// The body line's caption: the bake channels the worn body shows ("Reads Upper · Lower"; "" none found).
inline std::string bodyCaption(const std::vector<std::string>& reads)
{
    std::string s;
    for (const std::string& c : reads)
        s += (s.empty() ? "Reads " : " \xC2\xB7 ") + c;
    return s;
}

// The bake line, always under Wearing's stack: where the server's bake of what is worn stands, and its button.
// `state`: LLAppearanceMgr::BakeState (0 up to date, 1 baking, 2 waiting for the edit to end, 3 failed); `local`: a worn
// layer has changes not saved (they show only to you).
struct BakeLine
{
    std::string text, button, tip;
    bool        failed = false;
};
inline BakeLine bakeLine(int state, bool local)
{
    BakeLine b;
    b.button = "Rebake";
    b.tip    = "Asks the server to build your look again from what you wear now. For when others see an old color, or a blurry body";
    if (state == 3)
    {
        b.text   = "Failed";
        b.button = "Try again";
        b.failed = true;
    }
    else if (local)
        b.text = "A layer has changes only you see";
    else if (state == 2)
        b.text = "Waiting for you to finish editing";
    else if (state == 1)
        b.text = "Baking";
    else
        b.text = "Up to date";
    return b;
}

// One worn thing.
struct Worn
{
    std::string id;           // the worn item (its inventory id; an object's id for a temporary attachment)
    std::string name;
    std::string folded;       // the name lower-cased, for the search
    Group       group = Group::Clothing;
    int         order = 0;    // within the group: body parts and clothing by type then layer
    std::string where;        // the caption: the wearable's type, the attachment's point
    std::string sortKey;      // attachments: by point, then name (lower-cased; the caller builds it)
    std::string icon;         // the inventory's icon for it ("" none)
    bool        removable = true; // RLVa may lock it; a body part never is
    // a layer (Group::Layers): its caption under the name, its tint ("" none), the texture its thumb shows (""
    // none), and whether it is the alpha warning (it hides everything the body shows)
    std::string sub, tint, pic;
    bool        warn = false;
    bool        hidden  = false; // hidden in your own view only (the eye, stage 1b); nothing saved or sent
    bool        movable = false; // its grip can move it among the layers of its type (more than one, clothing)
    int         type    = -1;    // its wearable type (a grip moves it only among its own type)
};

// A layer's caption: what it paints, or that it is hidden in your own view only.
inline std::string layerCaption(const Worn& w) { return w.hidden ? std::string("Hidden here only, still worn") : w.sub; }

// A line of the Wearing list: a group's line (its label and count) or a worn thing.
struct WornLine
{
    bool   header = false;
    bool   open   = true; // a group's line: its things show
    bool   tall   = false; // a layer's row (kLayerDp)
    Group  group  = Group::Clothing;
    size_t item   = 0; // into the worn things
    int    count  = 0; // a group's line: how many
};

// What a row's control says: "Take off" for clothing or a layer, "Detach" for an attachment (classic's words), nothing for a
// body part (it can only be replaced) or a locked one.
inline const char* actionWord(const Worn& w)
{
    if (!w.removable || w.group == Group::BodyParts || w.group == Group::Gestures)
        return "";
    return w.group == Group::Clothing || w.group == Group::Layers ? "Take off" : "Detach";
}

// The lines: each group that has something, in Group's order, its line then its things (body parts and clothing by
// `order`, attachments by `sortKey`, each kept stable; the layers top first, the last to paint first). `filter`
// (lower-cased) keeps the things whose name has it. A group in `folded` shows its line only, unless there is a search.
inline std::vector<WornLine> wornLines(const std::vector<Worn>& items, const std::string& filter = std::string(), bool headers = true,
                                       const std::set<Group>* folded = nullptr)
{
    std::vector<WornLine> out;
    for (int g = 0; g < int(Group::Count); ++g)
    {
        std::vector<size_t> in;
        for (size_t i = 0; i < items.size(); ++i)
            if (int(items[i].group) == g && (filter.empty() || items[i].folded.find(filter) != std::string::npos))
                in.push_back(i);
        if (in.empty())
            continue;
        const bool byPoint = g == int(Group::Attachments) || g == int(Group::Temporary);
        const bool layers  = g == int(Group::Layers);
        std::stable_sort(in.begin(), in.end(), [&](size_t a, size_t b)
                         {
                             if (byPoint)
                                 return items[a].sortKey < items[b].sortKey;
                             return layers ? items[a].order > items[b].order : items[a].order < items[b].order;
                         });
        const bool open = !headers || !filter.empty() || !folded || !folded->count(Group(g));
        if (headers)
        {
            WornLine h;
            h.header = true;
            h.open   = open;
            h.group  = Group(g);
            h.count  = int(in.size());
            out.push_back(h);
        }
        if (!open)
            continue;
        for (size_t i : in)
        {
            WornLine l;
            l.group = Group(g);
            l.item  = i;
            l.tall  = layers;
            out.push_back(l);
        }
    }
    return out;
}

// The line a layer dragged by its grip lands on: `delta` rows from line `from` (up is negative), within the run of
// layers of its own type (a layer paints among its type only; the types' order is the bake's). `from` itself when it
// is not a layer's line.
inline size_t dragTarget(const std::vector<WornLine>& lines, const std::vector<Worn>& items, size_t from, int delta)
{
    if (from >= lines.size() || lines[from].header || lines[from].group != Group::Layers)
        return from;
    const int type = items[lines[from].item].type;
    auto same = [&](long i) { return i >= 0 && i < long(lines.size()) && !lines[size_t(i)].header && lines[size_t(i)].group == Group::Layers &&
                                     items[lines[size_t(i)].item].type == type; };
    long at = long(from);
    const int step = delta < 0 ? -1 : 1;
    for (int n = 0; n != delta && same(at + step); n += step)
        at += step;
    return size_t(at);
}

// ---- Edit outfit's opened outfit (the Selected outfit section, #703) ----

// Choosing an outfit in Edit outfit's tree opens it in the Selected outfit section and wears nothing (the owner,
// 2026-12-12): its pieces are listed as the inventory holds them (the classic outfit list's: clothing, body parts,
// objects, gestures; grouped as Wearing), and each row offers what the inventory offers for that piece. What a
// piece's row says (`word`, in caption) and its controls (`act1`, `act2`; "" none):
//  - worn now: "worn", and Take off / Detach where what is worn allows it (actionWord: never a body part, nor
//    what RLVa locks);
//  - not worn, and the inventory would wear it: Wear, and Add beside it (a body part only replaces: Wear alone);
//  - otherwise (a gesture, or what cannot be worn now): nothing.
struct PieceActs
{
    const char* word = "";
    const char* act1 = "";
    const char* act2 = "";
};
inline PieceActs pieceActs(const Worn& piece, bool worn, bool wearable)
{
    PieceActs a;
    if (piece.group == Group::Gestures || piece.group == Group::Temporary)
        return a;
    if (worn)
    {
        a.word = "worn";
        a.act1 = actionWord(piece);
        return a;
    }
    if (!wearable)
        return a;
    a.act1 = "Wear";
    a.act2 = piece.group == Group::BodyParts ? "" : "Add";
    return a;
}

// ---- lists of rows of two heights (Wearing's group lines are 28 dp, rows 22) ----

template <class L> float lineHeight(const L& l) { return l.header ? kHeadDp : kRowDp; }
template <> inline float lineHeight<WornLine>(const WornLine& l) { return l.header ? kHeadDp : l.tall ? kLayerDp : kRowDp; }
template <> inline float lineHeight<Line>(const Line&) { return kRowDp; }

// The shared list measure (ssparts, decision 26) over these lines, with half a dp of give for rounding.
// How many lines from `first` fit in `heightDp` (at least one when there is one).
template <class L> int fitFrom(const std::vector<L>& lines, int first, float heightDp)
{
    return ssparts::fitFrom(lines, first, heightDp + 0.5f, [](const L& l) { return lineHeight(l); });
}

// The furthest first line: from it the list's end shows.
template <class L> int lastFirst(const std::vector<L>& lines, float heightDp)
{
    return ssparts::lastFirst(lines, heightDp + 0.5f, [](const L& l) { return lineHeight(l); });
}

// The first line that shows line `at` (kept where it is when `at` already shows).
template <class L> int revealFirst(const std::vector<L>& lines, int first, int at, float heightDp)
{
    if (at < 0 || at >= int(lines.size()))
        return first;
    return ssparts::revealFirst(lines, first, at, heightDp + 0.5f, [](const L& l) { return lineHeight(l); });
}

// Undo changes asks in the window first (owner, 2026-11-30; decision 26): Undo changes, the answer that destroys and
// never the default, then Keep editing, filled and last, Enter's and Esc's. `answered` gets true to undo.
inline ssparts::Question undoQuestion(const std::string& title, const std::string& message, const std::string& undo,
                                      const std::string& keep, std::function<void(bool undo)> answered)
{
    ssparts::Question q;
    q.title   = title;
    q.message = message;
    q.buttons = { { "undo", undo, false, false, true }, { "keep", keep, true, true, false } };
    q.answer  = [answered](int i) { if (answered) answered(i == 0); };
    return q;
}

// ---- the add list (Edit outfit's "Add to outfit") ----

// The kinds the add list's choice offers before the wearable types: everything, clothing, body parts, attachments.
enum class AddKind
{
    All,
    Clothing,
    BodyParts,
    Attachments,
    Type // one wearable type (`addType`)
};
// Whether a thing of `kind` (Clothing, BodyParts or Attachments) and wearable type `type` (-1 for an object)
// passes the choice.
inline bool addMatches(AddKind choice, int addType, AddKind kind, int type)
{
    switch (choice)
    {
    case AddKind::All: return true;
    case AddKind::Type: return kind != AddKind::Attachments && type == addType;
    default: return kind == choice;
    }
}

// The add list shows at most this many matches; past it its caption asks for a narrower search.
constexpr size_t kAddMost = 500;
} // namespace ssoutfits
