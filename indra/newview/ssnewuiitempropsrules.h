// #703 The item Properties window's rules (boards 39 and 39b, proposal 33): one inventory item, or several at once.
// What each control shows and whether it can change follows classic's item panel (LLSidepanelItemInfo::refreshFromItem):
// the same per-item tests, merged over the selection as on (every item), off (none) or mixed (some). Several items: a change
// goes to every item that can take it and that you can modify; the ones you cannot modify are named in one note at the
// top (rule 12.4) and skipped, as For sale skips what you cannot transfer. Standard library only, so the check suite tests
// it on the host (scripts/check/test_newui_itemprops.cpp); the controller is ssnewuiitemprops.cpp.
#pragma once

#include "slbuildrules.h" // the permission bits, the sale kinds, joinVerbs

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace ssitemprops
{
using slbuild::kPermCopy;
using slbuild::kPermModify;
using slbuild::kPermMove;
using slbuild::kPermTransfer;
using slbuild::SaleKind;

constexpr int kNameMax  = 63;          // lldbstrings.h DB_INV_ITEM_NAME_STR_LEN
constexpr int kDescMax  = 127;         // DB_INV_ITEM_DESC_STR_LEN
constexpr int kPriceMax = 999999999;   // nine digits (classic's price field)
constexpr int kUndoMax  = 20;          // the window's Undo steps (oldest dropped)

// ---- what it is ----
enum class Kind { Texture, Photo, Sound, CallingCard, Landmark, Object, Notecard, Script, Clothing, BodyPart, Animation, Gesture,
                  Settings, Material, Other };

// Mirrored from llinventorytype.h so the rules stay standard-library only.
constexpr int kItTexture = 0, kItSound = 1, kItCallingCard = 2, kItLandmark = 3, kItObject = 6, kItNotecard = 7, kItLsl = 10,
              kItSnapshot = 15, kItAttachment = 17, kItWearable = 18, kItAnimation = 19, kItGesture = 20, kItMesh = 22,
              kItSettings = 25, kItMaterial = 26;

// `bodyPart`: a wearable whose asset is a body part (shape, skin, hair, eyes), not clothing.
inline Kind kindOf(int invType, bool bodyPart)
{
    switch (invType)
    {
    case kItTexture: return Kind::Texture;
    case kItSnapshot: return Kind::Photo;
    case kItSound: return Kind::Sound;
    case kItCallingCard: return Kind::CallingCard;
    case kItLandmark: return Kind::Landmark;
    case kItObject:
    case kItAttachment:
    case kItMesh: return Kind::Object;
    case kItNotecard: return Kind::Notecard;
    case kItLsl: return Kind::Script;
    case kItWearable: return bodyPart ? Kind::BodyPart : Kind::Clothing;
    case kItAnimation: return Kind::Animation;
    case kItGesture: return Kind::Gesture;
    case kItSettings: return Kind::Settings;
    case kItMaterial: return Kind::Material;
    default: return Kind::Other;
    }
}

inline const char* kindWord(Kind k, bool plural)
{
    switch (k)
    {
    case Kind::Texture: return plural ? "textures" : "Texture";
    case Kind::Photo: return plural ? "photos" : "Photo";
    case Kind::Sound: return plural ? "sounds" : "Sound";
    case Kind::CallingCard: return plural ? "calling cards" : "Calling card";
    case Kind::Landmark: return plural ? "landmarks" : "Landmark";
    case Kind::Object: return plural ? "objects" : "Object";
    case Kind::Notecard: return plural ? "notecards" : "Notecard";
    case Kind::Script: return plural ? "scripts" : "Script";
    case Kind::Clothing: return plural ? "clothing items" : "Clothing";
    case Kind::BodyPart: return plural ? "body parts" : "Body part";
    case Kind::Animation: return plural ? "animations" : "Animation";
    case Kind::Gesture: return plural ? "gestures" : "Gesture";
    case Kind::Settings: return plural ? "environment settings" : "Environment settings";
    case Kind::Material: return plural ? "materials" : "Material";
    default: return plural ? "other items" : "Item";
    }
}

// Kind's value: one item's kind; several, a count per kind, the most first ("3 objects, 2 textures"; rule 3.2: counts
// need no judgement). One of a kind reads "1 notecard".
inline std::string kindLine(const std::vector<Kind>& kinds)
{
    if (kinds.size() == 1)
        return kindWord(kinds[0], false);
    std::vector<std::pair<int, int>> counts; // (count, kind)
    for (Kind k : kinds)
    {
        auto it = std::find_if(counts.begin(), counts.end(), [k](const std::pair<int, int>& c) { return c.second == int(k); });
        if (it == counts.end())
            counts.push_back({ 1, int(k) });
        else
            ++it->first;
    }
    std::stable_sort(counts.begin(), counts.end(), [](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a.first > b.first; });
    std::string s;
    for (const auto& c : counts)
    {
        if (!s.empty())
            s += ", ";
        if (c.first == 1)
        {
            std::string w = kindWord(Kind(c.second), false);
            if (!w.empty() && w[0] >= 'A' && w[0] <= 'Z')
                w[0] = char(w[0] - 'A' + 'a');
            s += "1 " + w;
        }
        else
            s += std::to_string(c.first) + " " + kindWord(Kind(c.second), true);
    }
    return s;
}

// ---- when it came ----
struct Stamp
{
    bool known = false;
    int  year = 0, month = 1, day = 1, hour = 0, minute = 0; // local time; month 1-12
};

inline const char* monthName(int m)
{
    static const char* const names[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    return names[std::clamp(m, 1, 12) - 1];
}

inline std::string dayText(const Stamp& s, bool withYear)
{
    char b[32];
    if (withYear)
        std::snprintf(b, sizeof(b), "%s %d, %d", monthName(s.month), s.day, s.year);
    else
        std::snprintf(b, sizeof(b), "%s %d", monthName(s.month), s.day);
    return b;
}

// "Dec 9, 2026, 8:14 PM" (American English, rule 4.11); an item the server gave no date reads Unknown, as classic.
inline std::string dateText(const Stamp& s)
{
    if (!s.known)
        return "Unknown";
    const int h12 = s.hour % 12 == 0 ? 12 : s.hour % 12;
    char      b[24];
    std::snprintf(b, sizeof(b), ", %d:%02d %s", h12, s.minute, s.hour < 12 ? "AM" : "PM");
    return dayText(s, true) + b;
}

inline bool before(const Stamp& a, const Stamp& b)
{
    const long long x = (((a.year * 13LL + a.month) * 32 + a.day) * 24 + a.hour) * 60 + a.minute;
    const long long y = (((b.year * 13LL + b.month) * 32 + b.day) * 24 + b.hour) * 60 + b.minute;
    return x < y;
}

// Several items: the first and last day ("Nov 30 to Dec 9, 2026"); one day, that day; all unknown, Unknown.
inline std::string dateRange(const std::vector<Stamp>& stamps)
{
    if (stamps.size() == 1)
        return dateText(stamps[0]);
    const Stamp* lo = nullptr;
    const Stamp* hi = nullptr;
    for (const Stamp& s : stamps)
    {
        if (!s.known)
            continue;
        if (!lo || before(s, *lo))
            lo = &s;
        if (!hi || before(*hi, s))
            hi = &s;
    }
    if (!lo)
        return "Unknown";
    if (lo->year == hi->year && lo->month == hi->month && lo->day == hi->day)
        return dayText(*lo, true);
    return dayText(*lo, lo->year != hi->year) + " to " + dayText(*hi, true);
}

// ---- names and keys ----
// "4c1d07e2-…-c2e19a3f": the first and last eight digits (the whole key is copied).
inline std::string shortKey(const std::string& key)
{
    if (key.size() < 20)
        return key;
    return key.substr(0, 8) + "-\xE2\x80\xA6-" + key.substr(key.size() - 8);
}

// Distinct names in their order, two shown then a count ("A, B and 3 more"); a name repeated counts once.
inline std::string namesLine(const std::vector<std::string>& names, size_t shown = 2)
{
    std::vector<std::string> d;
    for (const std::string& n : names)
        if (std::find(d.begin(), d.end(), n) == d.end())
            d.push_back(n);
    std::string s;
    for (size_t i = 0; i < d.size() && i < shown; ++i)
        s += (i ? ", " : "") + d[i];
    if (d.size() > shown)
        s += " and " + std::to_string(d.size() - shown) + " more";
    return s;
}

// ---- one item, as classic's panel reads it ----
struct Item
{
    std::string name;
    Kind kind = Kind::Other;
    int  base = 0, owner = 0, group = 0, everyone = 0, next = 0; // the permission masks
    bool link = false;            // a link (its permissions are its target's)
    bool cannotRestrict = false;  // LLInventoryType::cannotRestrictPermissions (calling cards, landmarks)
    bool complete = true;         // isFinished
    bool inTrash = false;
    bool objModify = true;        // in an object's contents: you may modify that object
    bool canManipulate = false;   // allowOperation(PERM_OWNER, GP_OBJECT_MANIPULATE): you own it (or its group lets you)
    bool canSetSale = false;      // allowOperation(PERM_OWNER, GP_OBJECT_SET_SALE)
    bool canTransfer = false;     // allowOperation(PERM_TRANSFER, GP_OBJECT_MANIPULATE)
    bool canSellCopy = false;     // allowOperation(PERM_COPY, GP_OBJECT_SET_SALE)
    bool canModify = false;       // allowOperation(PERM_MODIFY, GP_OBJECT_MANIPULATE)
    bool object = false;          // an object (Contents can be sold; a change sets the flags it takes on rez)
    int  saleType = 0;            // 0 not for sale, else SaleKind
    int  price = 0;
};

inline bool isSettings(const Item& i) { return i.kind == Kind::Settings; }

// What classic lets change on one item (refreshFromItem's setEnabled calls), and what it shows.
struct Can
{
    bool permsShown = false; // the permission and sale rows (hidden in the Trash and for calling cards and landmarks)
    bool shareShown = false; // Group, Anyone and the Selling rows (hidden for environment settings)
    bool name = false, desc = false, share = false, anyone = false, nextModify = false, nextCopy = false, nextTransfer = false,
         forSale = false, sale = false; // sale: Sell and Price (for sale only)
};

inline Can can(const Item& i)
{
    Can c;
    const bool modifiable = i.canModify && i.objModify && i.complete && !i.inTrash;
    c.desc       = modifiable;
    c.name       = modifiable && i.kind != Kind::CallingCard; // (classic: calling cards are not renamed)
    c.permsShown = !i.inTrash && !i.cannotRestrict;
    c.shareShown = c.permsShown && !isSettings(i);
    if (!c.permsShown)
        return c;
    c.share  = !i.link && i.objModify && i.canManipulate && c.shareShown;
    c.anyone = c.share && (i.owner & kPermCopy) && (i.owner & kPermTransfer);
    const bool sellable = i.objModify && i.canSetSale && i.canTransfer;
    c.forSale      = sellable && i.complete && c.shareShown;
    c.nextModify   = sellable && (i.base & kPermModify);
    c.nextCopy     = sellable && (i.base & kPermCopy) && !isSettings(i);
    c.nextTransfer = sellable && (i.next & kPermCopy);
    c.sale         = c.forSale && i.saleType != 0;
    return c;
}

// Several items: a change goes only to the ones you can modify (the board's note names the rest).
inline bool editable(const Item& i) { return can(i).desc; }

// ---- the window's state ----
struct Box
{
    bool on = false, mixed = false, enabled = false;
    bool operator==(const Box& o) const { return on == o.on && mixed == o.mixed && enabled == o.enabled; }
};

// The value a click sets: a mixed or off box goes on, an on one off (the switch and the boxes alike).
inline bool clicked(const Box& b) { return b.mixed || !b.on; }

enum class Field { Share, Anyone, NextModify, NextCopy, NextTransfer, ForSale, Sale, Description, Name };

inline bool canField(const Can& c, Field f)
{
    switch (f)
    {
    case Field::Share: return c.share;
    case Field::Anyone: return c.anyone;
    case Field::NextModify: return c.nextModify;
    case Field::NextCopy: return c.nextCopy;
    case Field::NextTransfer: return c.nextTransfer;
    case Field::ForSale: return c.forSale;
    case Field::Sale: return c.sale;
    case Field::Description: return c.desc;
    case Field::Name: return c.name;
    }
    return false;
}

// The items a change of `f` goes to: one item as classic allows it; several, those that allow it and that you can
// modify (the rest skipped, as the note says before the change).
inline std::vector<size_t> targets(const std::vector<Item>& items, Field f)
{
    std::vector<size_t> out;
    const bool multi = items.size() > 1;
    for (size_t i = 0; i < items.size(); ++i)
        if (canField(can(items[i]), f) && (!multi || editable(items[i])))
            out.push_back(i);
    return out;
}

// One box merged over the items that show it: on (every one), mixed (some), enabled (a change would reach one).
template <typename Has> Box merge(const std::vector<Item>& items, Field f, Has has)
{
    Box  b;
    int  shown = 0, set = 0;
    for (const Item& i : items)
    {
        if (!can(i).permsShown)
            continue;
        ++shown;
        if (has(i))
            ++set;
    }
    b.on      = shown > 0 && set == shown;
    b.mixed   = set > 0 && set < shown;
    b.enabled = !targets(items, f).empty();
    return b;
}

// Whether an item has the value a box shows (Group: all three of Modify, Copy, Move).
inline bool hasField(const Item& i, Field f)
{
    constexpr int share = kPermCopy | kPermModify | kPermMove;
    switch (f)
    {
    case Field::Share: return (i.group & share) == share;
    case Field::Anyone: return (i.everyone & kPermCopy) != 0;
    case Field::NextModify: return (i.next & kPermModify) != 0;
    case Field::NextCopy: return (i.next & kPermCopy) != 0;
    case Field::NextTransfer: return (i.next & kPermTransfer) != 0;
    case Field::ForSale: return i.saleType != 0;
    default: return false;
    }
}

// The value a click on a box sets, from the items it reaches (a mixed box whose skipped items make it mixed still
// changes the others): off when every one of them has it, on otherwise. One item: as clicked() on its box.
inline bool clickTo(const std::vector<Item>& items, Field f)
{
    const std::vector<size_t> to = targets(items, f);
    for (size_t k : to)
        if (!hasField(items[k], f))
            return true;
    return to.empty();
}

// An object's contents, read by the window: a change reloads them (dirtyInventory), so they are asked for again
// whenever its items are missing and nothing is on its way. `asked`: asked since its items were last found. With
// none found, `coming` says whether to wait (true) or that the items are gone (false: the window goes).
struct ContentsStep
{
    bool ask = false, asked = false, coming = false;
};
inline ContentsStep contentsStep(bool found, bool pending, bool asked)
{
    ContentsStep s;
    s.asked = found ? false : asked;
    if (!found && !s.asked && !pending)
        s.ask = s.asked = true;
    s.coming = pending || s.ask;
    return s;
}

// `text` cut to at most `bytes` bytes on a UTF-8 character boundary (the inventory's description limit is in bytes).
inline std::string cutUtf8(const std::string& text, size_t bytes)
{
    if (text.size() <= bytes)
        return text;
    size_t end = bytes;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
        --end; // (text[end] continues the character before it: that character goes whole)
    return text.substr(0, end);
}

// Your own rights, one box each (Modify, Copy, Transfer): never enabled.
inline Box yours(const std::vector<Item>& items, int bit)
{
    Box b;
    int set = 0;
    for (const Item& i : items)
        if (i.owner & bit)
            ++set;
    b.on    = !items.empty() && set == int(items.size());
    b.mixed = set > 0 && set < int(items.size());
    return b;
}

// What the next owner gets, in the grid's order (one item, or several that agree).
inline std::string nextLine(int next)
{
    std::vector<std::string> may;
    if (next & kPermModify)
        may.push_back("modify");
    if (next & kPermCopy)
        may.push_back("copy");
    if (next & kPermTransfer)
        may.push_back("transfer");
    if (may.empty())
        return "The next owner can only use it.";
    return "The next owner may " + slbuild::joinVerbs(may) + " it.";
}

// The note at the top (several items): who a change skips, named, before any change (rule 12.4).
inline std::string namedOnes(const std::vector<std::string>& names)
{
    if (names.size() == 1)
        return names[0];
    if (names.size() == 2)
        return names[0] + " and " + names[1];
    return names[0] + ", " + names[1] + " and " + std::to_string(names.size() - 2) + " more";
}

inline std::string skipNote(const std::vector<Item>& items)
{
    if (items.size() < 2)
        return std::string();
    std::vector<std::string> noModify, noTransfer;
    size_t                   rest = 0;
    for (const Item& i : items)
    {
        if (!editable(i))
            noModify.push_back(i.name);
        else
        {
            ++rest;
            if (can(i).shareShown && !can(i).forSale)
                noTransfer.push_back(i.name);
        }
    }
    std::string note;
    if (!noModify.empty())
    {
        if (rest == 0)
            note = "You can't modify any of these " + std::to_string(items.size()) + " items: nothing here can change.";
        else
        {
            const bool one = noModify.size() == 1;
            note = namedOnes(noModify) + (one ? " is" : " are") + " no-modify: changes skip " + (one ? "it" : "them") +
                   " and go to the other " + std::to_string(rest) + ".";
        }
    }
    if (!noTransfer.empty())
    {
        const bool one = noTransfer.size() == 1;
        if (!note.empty())
            note += " ";
        note += namedOnes(noTransfer) + " can't be transferred: For sale skips " + (one ? "it." : "them.");
    }
    return note;
}

struct Shown
{
    bool        multi = false;
    int         count = 0;
    std::string title, note;
    bool        nameEdit = false, descEdit = false, descMixed = false;
    std::string name, desc;
    std::string kind, acquired;
    bool        permsShown = false, shareShown = false;
    Box         share, anyone, you[3], next[3], forSale; // you / next: Modify, Copy, Transfer
    std::string nextText;
    int         saleKind = 0; // 0: none or mixed
    bool        saleKindMixed = false, saleEdit = false, contentsShown = false, copySale = false;
    std::string price;        // digits ("" mixed)
    bool        priceMixed = false;
    std::string saleWarn;     // L$0: free to take
    bool        rezNote = false; // an object: a sale or next owner change takes effect when it is rezzed
};

inline Shown shown(const std::vector<Item>& items)
{
    Shown s;
    s.count = int(items.size());
    s.multi = items.size() > 1;
    if (items.empty())
        return s;
    const Item& first = items[0];
    s.title = s.multi ? std::to_string(items.size()) + " items" : first.name;
    s.note  = skipNote(items);
    s.name  = first.name;
    s.nameEdit = !s.multi && can(first).name;
    s.desc     = std::string(); // (the controller fills the shared description: the rules see no descriptions)
    s.descEdit = !targets(items, Field::Description).empty();

    std::vector<Kind> kinds;
    for (const Item& i : items)
    {
        kinds.push_back(i.kind);
        s.permsShown = s.permsShown || can(i).permsShown;
        s.shareShown = s.shareShown || can(i).shareShown;
    }
    s.kind = kindLine(kinds);
    if (!s.permsShown)
        return s;

    constexpr int share = kPermCopy | kPermModify | kPermMove;
    s.share = merge(items, Field::Share, [](const Item& i) { return (i.group & share) == share; });
    // classic: a group that has some of the three but not all reads tentative (mixed) on one item too
    for (const Item& i : items)
        if (can(i).permsShown && (i.group & share) != 0 && (i.group & share) != share)
            s.share.mixed = true, s.share.on = false;
    s.anyone  = merge(items, Field::Anyone, [](const Item& i) { return (i.everyone & kPermCopy) != 0; });
    const int bits[3] = { kPermModify, kPermCopy, kPermTransfer };
    const Field nf[3] = { Field::NextModify, Field::NextCopy, Field::NextTransfer };
    for (int b = 0; b < 3; ++b)
    {
        s.you[b]  = yours(items, bits[b]);
        const int bit = bits[b];
        s.next[b] = merge(items, nf[b], [bit](const Item& i) { return (i.next & bit) != 0; });
    }
    const bool nextMixed = s.next[0].mixed || s.next[1].mixed || s.next[2].mixed;
    if (!s.multi)
        s.nextText = nextLine(first.next);
    else
    {
        const size_t to = targets(items, Field::NextModify).size() + targets(items, Field::NextCopy).size() +
                          targets(items, Field::NextTransfer).size();
        size_t mod = 0;
        for (const Item& i : items)
            if (editable(i))
                ++mod;
        if (mod < items.size() && mod > 0 && to > 0)
            s.nextText = "A box you set goes to the " + std::to_string(mod) + " you can modify.";
        else if (nextMixed)
            s.nextText = "A box you set goes to all " + std::to_string(items.size()) + ".";
        else
            s.nextText = nextLine(first.next);
    }

    s.forSale = merge(items, Field::ForSale, [](const Item& i) { return i.saleType != 0; });
    s.saleEdit = !targets(items, Field::Sale).empty();
    s.contentsShown = true;
    s.copySale      = false;
    int  kind = -1, price = -1;
    bool kindSame = true, priceSame = true, anyObject = false;
    for (const Item& i : items)
    {
        if (!i.object)
            s.contentsShown = false;
        anyObject = anyObject || i.object;
        if (i.canSellCopy)
            s.copySale = true;
        const int k = i.saleType, p = i.saleType ? i.price : 0; // (classic shows L$0 and Copy while it is not for sale)
        const int kk = k ? k : int(SaleKind::Copy);
        if (kind < 0)
            kind = kk, price = p;
        else
        {
            kindSame  = kindSame && kk == kind;
            priceSame = priceSame && p == price;
        }
    }
    s.saleKindMixed = !kindSame;
    s.saleKind      = kindSame ? kind : 0;
    s.priceMixed    = !priceSame;
    s.price         = priceSame ? std::to_string(price) : std::string();
    if (s.forSale.on && priceSame && price == 0)
        s.saleWarn = "At L$0 anyone can take it for free.";
    s.rezNote = anyObject;
    return s;
}

// ---- a change, item by item ----
// Turning For sale on keeps an item's own sale kind (Copy when it had none, as classic's list shows), and Copy becomes
// Original where you may not sell a copy (classic's updateSaleInfo); the price is the one classic's field shows (L$0 while
// it was not for sale).
struct Sale
{
    int type = 0, price = 0;
};
inline Sale saleOn(const Item& i)
{
    Sale s;
    s.type  = i.saleType ? i.saleType : int(SaleKind::Copy);
    s.price = i.saleType ? i.price : 0;
    if (s.type == int(SaleKind::Copy) && !i.canSellCopy)
        s.type = int(SaleKind::Original);
    if (s.type == int(SaleKind::Contents) && !i.object)
        s.type = int(SaleKind::Original);
    return s;
}
inline int saleKindFor(const Item& i, int wanted)
{
    if (wanted == int(SaleKind::Copy) && !i.canSellCopy)
        return int(SaleKind::Original);
    if (wanted == int(SaleKind::Contents) && !i.object)
        return int(SaleKind::Original);
    return wanted;
}

// The price typed: digits (an "L$" before them and spaces around are fine), 0 to kPriceMax; false for anything else,
// which is said, never corrected.
inline bool parsePrice(const std::string& text, int& out)
{
    size_t a = text.find_first_not_of(" \t");
    size_t b = text.find_last_not_of(" \t");
    if (a == std::string::npos)
        return false;
    std::string t = text.substr(a, b - a + 1);
    if (t.size() >= 2 && (t[0] == 'L' || t[0] == 'l') && t[1] == '$')
        t = t.substr(2);
    if (t.empty() || t.size() > 9)
        return false;
    long long v = 0;
    for (char ch : t)
    {
        if (ch < '0' || ch > '9')
            return false;
        v = v * 10 + (ch - '0');
    }
    if (v > kPriceMax)
        return false;
    out = int(v);
    return true;
}
inline const char* priceError() { return "A price is a whole number of L$, 0 or more."; }

// A name classic's field would take (LLTextValidate::validateASCIIPrintableNoPipe): printable ASCII without |, not empty,
// at most kNameMax characters.
inline bool nameOk(const std::string& name)
{
    if (name.empty() || name.size() > size_t(kNameMax) || name.find_first_not_of(' ') == std::string::npos)
        return false;
    for (unsigned char ch : name)
        if (ch < 32 || ch > 126 || ch == '|')
            return false;
    return true;
}
inline const char* nameError() { return "A name uses plain letters, numbers and punctuation, without |."; }

// A partial failure (decision 33's cost): how many could not be sent; never retried by itself.
inline std::string failedLine(int failed, int tried)
{
    if (failed <= 0)
        return std::string();
    if (tried <= 1)
        return "It could not be changed. Try again.";
    return std::to_string(failed) + " of " + std::to_string(tried) + " could not be changed. Try again.";
}

// Items whose change the inventory service refused after it showed: back as they were.
inline std::string wentBackLine(int back)
{
    if (back <= 0)
        return std::string();
    if (back == 1)
        return "One item could not be saved and is back as it was. Try again.";
    return std::to_string(back) + " items could not be saved and are back as they were. Try again.";
}


// The Undo row's words for the change it takes back.
inline const char* fieldLabel(Field f)
{
    switch (f)
    {
    case Field::Share: return "Group";
    case Field::Anyone: return "Anyone";
    case Field::NextModify: return "Next owner Modify";
    case Field::NextCopy: return "Next owner Copy";
    case Field::NextTransfer: return "Next owner Transfer";
    case Field::ForSale: return "For sale";
    case Field::Sale: return "Sell";
    case Field::Description: return "Description";
    case Field::Name: return "Name";
    }
    return "";
}

// The top-right bar's name while a change to many items saves: "Next owner Copy, 144 items".
inline std::string savingName(Field field, size_t count)
{
    return std::string(fieldLabel(field)) + ", " + std::to_string(count) + (count == 1 ? " item" : " items");
}

// ---- tooltips (camera mode's format: the name, one line on what it does, the range) ----
inline const char* tipShare() { return "Group\nShare with group: the group may modify, copy and move it"; }
inline const char* tipAnyone() { return "Anyone\nLet anyone copy this item"; }
inline const char* tipYou() { return "You\nYour own rights, set by the owner before you: they cannot be changed here"; }
inline const char* tipNext(int column)
{
    static const char* const tips[3] = { "Next owner: Modify\nThe next owner may change it",
                                         "Next owner: Copy\nThe next owner may make copies of it",
                                         "Next owner: Transfer\nThe next owner may give it or sell it on" };
    return tips[std::clamp(column, 0, 2)];
}
inline const char* tipForSale() { return "For sale\nSell it when it is rezzed in world"; }
inline const char* tipSaleKind(int kind)
{
    switch (kind)
    {
    case int(SaleKind::Original): return "Original\nThe buyer gets this one, and you no longer have it";
    case int(SaleKind::Copy): return "Copy\nThe buyer gets a copy, and you keep this one";
    default: return "Contents\nThe buyer gets what is inside it";
    }
}
inline const char* tipPrice() { return "Price\nWhat a buyer pays\nL$0 to L$999,999,999"; }
inline const char* tipKey(bool multi) { return multi ? "Copy all\nCopy the items' keys, one per line" : "Copy\nCopy the item's key"; }
inline const char* tipChange() { return "Change\nChoose the item's thumbnail picture"; }
} // namespace ssitemprops
