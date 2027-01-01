// #703 About this place's rules (boards 27, 27b, 27c, 27d): what the window shows and offers for a parcel. Std-only,
// host-tested (scripts/check/test_newui_land.cpp, check newui-land); filled by ssnewuilandview.h, drawn by ssnewuiland.cpp.
//
// The window is the classic About Land floater (llfloaterland.cpp) in six tabs where classic has nine. The top is
// Profile's: the place's snapshot (a rounded rectangle), its name, the region, the land's type and its area, the owner
// (and group) as links, chips (the content rating, the sale, filled when you could buy it, Yours when it is), then what a
// person does here most: Buy land (filled, when for sale to you), Buy pass (where passes are sold), Landmark, Show on map;
// the rest in the more menu, Abandon last and red. The controller reads every fact from the classic parcel and region
// (LLParcel, LLViewerRegion) and every "may change" from the classic checks (LLViewerParcelMgr::isParcelModifiableByAgent
// with the GP_LAND_* power the classic panel asks for, the estate's overrides): a control classic would grey is locked
// here and says why. Every change is sent at once, as classic sends it.
#pragma once

#include <cmath>
#include "../llcommon/jvcurrency.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace ssland
{
inline constexpr const char* kMiddleDot = "\xC2\xB7";
inline constexpr const char* kSquared   = "m\xC2\xB2";
inline constexpr const char* kEllipsis  = "\xE2\x80\xA6";
inline constexpr int kSearchMinArea     = 128; // classic's MIN_PARCEL_AREA_FOR_SEARCH
inline constexpr int kSearchFee         = 30;  // PARCEL_DIRECTORY_FEE, L$ a week

// "1,204"
inline std::string thousands(long long v)
{
    const bool neg = v < 0;
    unsigned long long u = neg ? 0ull - (unsigned long long)v : (unsigned long long)v;
    std::string digits = std::to_string(u), out;
    for (size_t i = 0; i < digits.size(); ++i)
    {
        if (i && (digits.size() - i) % 3 == 0)
            out += ',';
        out += digits[i];
    }
    return neg ? "-" + out : out;
}
inline std::string area(int m2) { return thousands(m2) + " " + kSquared; }
inline std::string money(long long l) { return JVCurrency::prefix() + thousands(l); }
// "Mar 3, 2024"
inline std::string dateWords(int year, int month, int day)
{
    static const char* kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (month < 1 || month > 12 || year <= 0)
        return std::string();
    return std::string(kMonths[month - 1]) + " " + std::to_string(day) + ", " + std::to_string(year);
}

// Who may do a thing on the parcel: classic's two boxes (others, the group), where Everyone forces the group on.
enum class Who
{
    Nobody,
    Group,
    Everyone
};
inline Who whoOf(bool everyone, bool group) { return everyone ? Who::Everyone : group ? Who::Group : Who::Nobody; }
// The two flags a choice sends (classic's onCommitAny: the group box is on whenever Everyone is).
inline void flagsOf(Who w, bool& everyone, bool& group)
{
    everyone = w == Who::Everyone;
    group    = w != Who::Nobody;
}
inline const char* whoLabel(Who w) { return w == Who::Nobody ? "Nobody" : w == Who::Group ? "Group" : "Everyone"; }

// Where teleports into the parcel land (LLParcel::ELandingType: L_NONE, L_LANDING_POINT, L_DIRECT).
enum class Landing
{
    Blocked,
    Point,
    Anywhere
};
inline const char* landingLabel(Landing l) { return l == Landing::Blocked ? "Blocked" : l == Landing::Point ? "At the landing point" : "Anywhere"; }

// The region's content rating (SIM_ACCESS_PG / MATURE / ADULT); Unknown before the region is known.
enum class Rating
{
    Unknown,
    General,
    Moderate,
    Adult
};
inline const char* ratingWord(Rating r)
{
    switch (r)
    {
        case Rating::General:  return "General";
        case Rating::Moderate: return "Moderate";
        case Rating::Adult:    return "Adult";
        case Rating::Unknown:  break;
    }
    return "";
}

// The search categories classic offers (LLParcel::ECategory, in the classic list's order and words; C_NONE is "None").
struct Category
{
    int         id;
    const char* label;
};
inline const std::vector<Category>& categories()
{
    static const std::vector<Category> k = { { 0, "None" },        { 1, "Linden Location" },  { 3, "Arts & Culture" }, { 4, "Business" },
                                             { 5, "Educational" }, { 6, "Gaming" },           { 7, "Hangout" },        { 8, "Newcomer Friendly" },
                                             { 9, "Parks & Nature" }, { 10, "Residential" },  { 11, "Shopping" },      { 14, "Rental" },
                                             { 13, "Other" } };
    return k;
}
inline std::string categoryLabel(int id)
{
    for (const Category& c : categories())
        if (c.id == id)
            return c.label;
    return id == 2 ? "Adult" : id == 12 ? "Stage" : "None"; // (the categories classic keeps but no longer offers)
}

// Everything the window knows about the parcel, its region and you. The controller fills it from LLParcel, the
// selection's LLViewerRegion and gAgent; the "may" flags are the classic panels' own checks.
struct Place
{
    bool loaded = false;  // a parcel is selected and its properties came
    bool otherRegion = false; // the selection is in another region than yours
    // what it is
    std::string name, desc, region, type; // type: the land's product ("Mainland", "Estate / Full Region")
    Rating      rating = Rating::Unknown;
    int         area   = 0;
    bool        pgOnly = false; // you see General content only (gAgent.wantsPGOnly): the rating's controls are hidden
    // whose
    std::string ownerName, groupName; // names as known (empty while they load)
    bool        isPublic = false, groupOwned = false, yours = false, leasePending = false, hasGroup = false;
    bool        inGroup  = false;  // you are in the parcel's group
    std::string claimed;           // the claim date in words ("" for public land)
    std::string traffic;           // the dwell ("1,204"), "" while it loads
    // the sale
    bool        forSale = false, withObjects = false;
    long long   price   = 0;
    std::string buyer; // the one buyer it is sold to ("" anyone)
    // what you may do (the classic buttons' checks)
    bool canBuy = false, canBuyForGroup = false, canSell = false, canDeed = false, canRelease = false, regionOwner = false,
         canReclaim = false, passSold = false, here = false, canListObjects = false, canShowLocation = true;
    int  passPrice = 0;
    float passHours = 0.f;
    // About (LLPanelLandGeneral): GP_LAND_CHANGE_IDENTITY, the group (agent only), deeding
    bool canIdentity = false, canSetGroup = false, deedEnabled = false, allowDeed = false, contribute = false;
    // the search listing (LLPanelLandOptions::refreshSearch): GP_LAND_FIND_PLACES, the region not blocking search
    bool canFind = false, searchBlocked = false, listed = false, matureOn = false; // searchBlocked: the region's REGION_FLAGS_BLOCK_PARCEL_SEARCH
    int  category = 0;
    bool hasSnapshot = false;
    // the estate's rules (LLPanelLandCovenant)
    std::string estate, estateOwner, covenant; // covenant: the estate owner's text, or classic's words why there is none
    bool        resell = true, changes = true, covenantNone = false, covenantCame = false;
    // Permissions (LLPanelLandOptions): GP_LAND_OPTIONS
    bool canOptions = false;
    Who  build = Who::Nobody, drop = Who::Everyone, scripts = Who::Everyone;
    bool fly = true, pushRestricted = false, pushByRegion = false, damage = false, seeAVs = true, limitData = true;
    // where teleports land (GP_LAND_SET_LANDING_POINT)
    bool        canLanding = false;
    Landing     landing    = Landing::Point;
    bool        hasLandingPoint = false;
    int         lx = 0, ly = 0, lz = 0, facing = 0; // the landing point, facing in compass degrees
    // Access (LLPanelLandAccess): who may come in; GP_LAND_MANAGE_ALLOWED (only where the estate lets parcels limit
    // access: accessOverride), GP_LAND_MANAGE_BANNED
    bool canAllow = false, canBan = false, accessOverride = true;
    bool anyone = true, groupAccess = false, groupKnown = false; // groupKnown: the group's name came (classic waits for it)
    bool denyAnon = false, anonByEstate = false, denyAge = false, ageByEstate = false;
    bool passes = false, passToGroup = false; // passToGroup: the window's choice (the parcel keeps no such flag, as classic)
    int  allowedCount = 0, bannedCount = 0, allowedExp = 0, blockedExp = 0;
    // Objects (LLPanelLandObjects): the counts, the return powers (GP_LAND_RETURN_*)
    int   total = 0, max = 0, regionTotal = 0, regionMax = 0, owned = 0, groupObjects = 0, others = 0, selected = 0, cleanTime = 0;
    float bonus = 1.f;
    bool  canReturnOwned = false, canReturnGroup = false, canReturnOther = false;
    // Sound & media (LLPanelLandAudio, LLPanelLandMedia): GP_LAND_CHANGE_MEDIA; avatar sounds GP_LAND_OPTIONS
    bool        canMedia = false, soundLocal = false, voiceRegion = true, voice = true, voicePrivate = false;
    bool        avAny = true, avGroup = true, obscureMoap = false;
    std::string mediaWidget = "none", mediaMime;           // the kind (LLMIMETypes' widget type) and its MIME type
    bool        mediaLoopAllowed = true, mediaScale = false, mediaLoop = false;
    // Environment (LLPanelLandEnvironment): what the classic panel would show
    enum class Env
    {
        Loading,
        Ready,
        NoSupport,   // the region has no extended environment
        OtherRegion, // the selection is not in your region
        Disallowed,  // the estate does not let parcels change it
        TooSmall     // under 128 m²
    };
    Env         env = Env::Loading;
    bool        envPower = false; // the classic check alone (canAgentUpdateParcelEnvironment)
    bool        canEnv = false, envOwn = false; // canEnv: the classic buttons' check (and not a legacy environment); envOwn: not the region's
    float       dayHours = 4.f, offsetHours = 0.f;
    // the day cycle's name and each track's (water, ground, sky 1 to 3: the classic panel's order), empty tracks marked
    std::string              dayCycleName;
    std::vector<std::string> trackNames = std::vector<std::string>(5);
    std::vector<bool>        trackEmpty = std::vector<bool>(5, true);
};

// ---- the top ----
// "Cloudsdale · Mainland · 4,096 m²"
inline std::string subLine(const Place& p)
{
    std::string s = p.region;
    const auto add = [&s](const std::string& x)
    {
        if (x.empty())
            return;
        if (!s.empty())
            s += std::string(" ") + kMiddleDot + " ";
        s += x;
    };
    add(p.type);
    if (p.area > 0)
        add(area(p.area));
    return s;
}
// The owner line's parts: the words before the owner's link, the link (empty for "you" and public land), the group's link
// after " · Group " (empty when there is none or it owns the land: then it is the owner).
struct OwnerLine
{
    std::string pre, who, group, post;
};
inline OwnerLine ownerLine(const Place& p)
{
    OwnerLine o;
    if (p.isPublic)
        o.pre = "Not owned: public land";
    else if (p.groupOwned)
    {
        o.pre = "Owned by the group ";
        o.who = p.groupName.empty() ? std::string("Loading...") : p.groupName;
    }
    else if (p.yours)
        o.pre = "Owned by you";
    else
    {
        o.pre = "Owned by ";
        o.who = p.ownerName.empty() ? std::string("Loading...") : p.ownerName;
    }
    // (a visitor finds the group among the facts, board 27; the one who may change it sees it here too)
    if (!p.isPublic && !p.groupOwned && p.hasGroup && (p.canIdentity || p.canFind || p.canSetGroup))
        o.group = p.groupName.empty() ? std::string("Loading...") : p.groupName;
    if (p.leasePending)
        o.post = " (sale pending)";
    return o;
}
struct Chip
{
    std::string label;
    bool        me = false; // filled: the sale you could take, Yours
};
// The content rating, then Yours, then the sale: for sale (filled when you could buy it), or Not for sale to the one who
// could sell it.
inline std::vector<Chip> chips(const Place& p)
{
    std::vector<Chip> out;
    if (p.rating != Rating::Unknown)
        out.push_back({ ratingWord(p.rating), false });
    if (p.yours)
        out.push_back({ "Yours", true });
    if (p.forSale)
        out.push_back({ "For sale: " + money(p.price), p.canBuy });
    else if (p.canSell)
        out.push_back({ "Not for sale", false });
    return out;
}

// What the window does: the actions under the top and the more menu's rows.
enum class Act
{
    BuyLand,
    BuyPass,
    SellLand,
    StopSelling,
    Landmark,
    ShowOnMap,
    BuyForGroup,
    Deed,
    ScriptUse,
    ListObjects,
    OpenClassic,
    Abandon,
    Reclaim
};
struct Item
{
    Act         act;
    bool        on = true, accent = false, groupStart = false, bad = false;
    std::string why; // greyed: why (the row's tip)
};
inline Item item(Act a)
{
    Item i{ a, true, false, false, false, std::string() };
    return i;
}
inline const char* actLabel(Act a)
{
    switch (a)
    {
        case Act::BuyLand:     return "Buy land\xE2\x80\xA6";
        case Act::BuyPass:     return "Buy pass\xE2\x80\xA6";
        case Act::SellLand:    return "Sell land\xE2\x80\xA6";
        case Act::StopSelling: return "Stop selling";
        case Act::Landmark:    return "Landmark";
        case Act::ShowOnMap:   return "Show on map";
        case Act::BuyForGroup: return "Buy for the group\xE2\x80\xA6";
        case Act::Deed:        return "Deed to the group\xE2\x80\xA6";
        case Act::ScriptUse:   return "Script use";
        case Act::ListObjects: return "List objects";
        case Act::OpenClassic: return "Open classic About Land";
        case Act::Abandon:     return "Abandon land\xE2\x80\xA6";
        case Act::Reclaim:     return "Reclaim land\xE2\x80\xA6";
    }
    return "";
}
// The row under the top: Buy land when you could (filled), Buy pass where passes are sold to you, Sell land (or Stop
// selling) to the one who could sell it, Landmark where you stand in it, Show on map.
inline std::vector<Item> face(const Place& p)
{
    std::vector<Item> out;
    if (!p.loaded)
        return out;
    if (p.canBuy)
    {
        Item buy = item(Act::BuyLand);
        buy.accent = true;
        out.push_back(buy);
    }
    if (p.passSold)
        out.push_back(item(Act::BuyPass));
    if (p.canSell)
        out.push_back(item(p.forSale ? Act::StopSelling : Act::SellLand));
    Item lm = item(Act::Landmark);
    lm.on  = p.here && p.canShowLocation;
    lm.why = p.here ? std::string("Your restrictions keep your location hidden") : std::string("A landmark is made where you stand: go there first");
    if (lm.on)
        lm.why.clear();
    out.push_back(lm);
    out.push_back(item(Act::ShowOnMap));
    return out;
}
// The more menu: buying for the group, deeding, the parcel's scripts and objects, the classic window, then Abandon (red)
// or, for the region's owner, Reclaim. Deed and Abandon only where the land is yours or your group's to give up.
inline std::vector<Item> more(const Place& p)
{
    std::vector<Item> out;
    Item buyGroup = item(Act::BuyForGroup);
    buyGroup.on = p.loaded && p.canBuyForGroup;
    out.push_back(buyGroup);
    if (p.yours || p.groupOwned || p.canDeed)
    {
        Item deed = item(Act::Deed);
        deed.on         = p.canDeed;
        deed.groupStart = true;
        deed.why        = p.canDeed ? std::string() : std::string("Set a group, allow deeding, and hold the group's Deed land ability");
        out.push_back(deed);
    }
    Item scripts = item(Act::ScriptUse);
    scripts.on         = p.loaded;
    scripts.groupStart = out.size() == 1;
    out.push_back(scripts);
    Item list = item(Act::ListObjects);
    list.on  = p.canListObjects;
    list.why = p.canListObjects ? std::string() : std::string("Only for a parcel in the region you are in");
    out.push_back(list);
    Item classic = item(Act::OpenClassic);
    classic.groupStart = true;
    out.push_back(classic);
    if (p.regionOwner && p.canReclaim)
    {
        Item r = item(Act::Reclaim);
        r.groupStart = true;
        r.bad        = true;
        out.push_back(r);
    }
    else if (p.canRelease)
    {
        Item a = item(Act::Abandon);
        a.groupStart = true;
        a.bad        = true;
        out.push_back(a);
    }
    return out;
}

// ---- the tabs ----
enum class Tab
{
    About,
    Permissions,
    Access,
    Objects,
    Media,
    Environment
};
inline constexpr int kTabs = 6;
inline const char* tabLabel(Tab t)
{
    switch (t)
    {
        case Tab::About:       return "About";
        case Tab::Permissions: return "Permissions";
        case Tab::Access:      return "Access";
        case Tab::Objects:     return "Objects";
        case Tab::Media:       return "Sound & media";
        case Tab::Environment: return "Environment";
    }
    return "";
}
inline Tab clampTab(int i) { return i >= 0 && i < kTabs ? Tab(i) : Tab::About; }
// You may change something on the tab (then it keeps its room: no top, board 27b).
inline bool editsTab(const Place& p, Tab t)
{
    switch (t)
    {
        case Tab::About:       return p.canIdentity || p.canFind || p.canSetGroup;
        case Tab::Permissions: return p.canOptions;
        case Tab::Access:      return p.canLanding || p.canAllow || p.canBan || p.canOptions;
        case Tab::Objects:     return p.canReturnOwned || p.canReturnGroup || p.canReturnOther;
        case Tab::Media:       return p.canMedia || (p.canOptions && p.limitData);
        case Tab::Environment: return p.canEnv && p.env == Place::Env::Ready;
    }
    return false;
}
// The top shows on About, and on another tab for someone who changes nothing there (27b: the other tabs keep their room).
// (Environment: whoever has the power reads it without the top, whatever the region allows: board 27d's locked one)
inline bool showHead(const Place& p, Tab t) { return t == Tab::About || (t == Tab::Environment ? !p.envPower : !editsTab(p, t)); }

// ---- About ----
struct Fact
{
    std::string label, value;
    bool        link = false; // the value is a name to click (the group, the estate's owner)
};
// "L$12,000 (L$2.93 per m²) to anyone, objects included"
inline std::string saleWords(const Place& p)
{
    if (!p.forSale)
        return std::string();
    char per[32];
    std::snprintf(per, sizeof(per), "%.2f", p.area > 0 ? double(p.price) / double(p.area) : 0.0);
    std::string s = money(p.price) + " (" + JVCurrency::prefix() + per + " per " + kSquared + ") to " + (p.buyer.empty() ? std::string("anyone") : p.buyer);
    s += p.withObjects ? ", objects included" : ", objects not included";
    return s;
}
// The facts under the description: the group, when it was claimed, the traffic, the sale. An editor sees the group in its
// own row (Change...) and the sale in the top.
inline std::vector<Fact> aboutFacts(const Place& p, bool editor)
{
    std::vector<Fact> out;
    if (!editor)
        out.push_back({ "Group", p.hasGroup ? (p.groupName.empty() ? std::string("Loading...") : p.groupName) : std::string("None"), p.hasGroup });
    if (!p.claimed.empty())
        out.push_back({ "Claimed", p.claimed, false });
    out.push_back({ "Traffic", p.traffic.empty() ? std::string("Loading...") : p.traffic, false });
    if (p.forSale)
        out.push_back({ "For sale", saleWords(p), false });
    return out;
}
// The estate's rules (the classic Covenant tab): the estate and its owner, the region, resale, joining and subdividing.
inline std::vector<Fact> estateFacts(const Place& p)
{
    std::vector<Fact> out;
    std::string estate = p.estate.empty() ? std::string("Loading...") : p.estate;
    if (!p.estate.empty() && !p.estateOwner.empty())
        estate += ", by " + p.estateOwner;
    out.push_back({ "Estate", estate, false });
    std::string region = p.region;
    if (!p.type.empty())
        region += std::string(" ") + kMiddleDot + " " + p.type;
    if (p.rating != Rating::Unknown)
        region += std::string(" ") + kMiddleDot + " " + ratingWord(p.rating);
    out.push_back({ "Region", region, false });
    out.push_back({ "Resale", p.resell ? "Land here may be resold" : "Land here may not be resold", false });
    out.push_back({ "Changes", p.changes ? "Parcels may be joined or subdivided" : "Parcels may not be joined or subdivided", false });
    return out;
}
inline constexpr const char* kNoCovenant = "The estate owner has written no rules for this estate.";
inline std::string covenantText(const Place& p)
{
    if (!p.covenantCame)
        return "Loading...";
    return p.covenantNone ? std::string(kNoCovenant) : p.covenant;
}
// A switch row: its words, on, whether you may turn it, and why not (a locked row says so).
struct Switch
{
    std::string label, note;
    bool        on = false, enabled = false, shown = true;
};
// Deeding (classic: only the owner, with a group they are in, may allow it; the contribution follows it).
inline Switch deedSwitch(const Place& p)
{
    Switch s{ "The group may be given this land (deeded)", "", p.allowDeed, p.deedEnabled, true };
    if (!p.deedEnabled)
        s.note = !p.yours ? "only the owner" : !p.hasGroup ? "set a group first" : "only for a group you are in";
    return s;
}
inline Switch contributeSwitch(const Place& p)
{
    Switch s{ "Give my land credit with it", "", p.contribute, p.deedEnabled && p.allowDeed, true };
    if (p.deedEnabled && !p.allowDeed)
        s.note = "allow deeding first";
    return s;
}
// Show in search (classic refreshSearch): from 128 m²; a smaller parcel already listed may only be taken off.
inline Switch listedSwitch(const Place& p)
{
    Switch s{ "Show in search", "", p.listed, false, true };
    const bool big = p.area >= kSearchMinArea;
    s.enabled = p.canFind && (big || p.listed);
    if (!p.canFind)
        s.note = p.searchBlocked ? "the estate keeps parcels out of search" : "only the owner or the group's officers";
    else if (!big && !p.listed)
        s.note = "only parcels of 128 m\xC2\xB2 or more";
    else
        s.note = JVCurrency::prefix() + std::to_string(kSearchFee) + " a week";
    return s;
}
inline bool categoryEnabled(const Place& p) { return listedSwitch(p).enabled; }
// Moderate content (classic's mature box): absent on a General region (and for General-only residents), locked on as
// Adult content on an Adult one.
inline Switch matureSwitch(const Place& p)
{
    Switch s{ "Moderate content", "", p.matureOn, p.canIdentity, true };
    if (p.pgOnly || p.rating == Rating::General || p.rating == Rating::Unknown)
        s.shown = false;
    else if (p.rating == Rating::Adult)
    {
        s.label   = "Adult content";
        s.on      = true;
        s.enabled = false;
        s.note    = "an Adult region";
    }
    else if (!p.canIdentity)
        s.note = "only the owner or the group's officers";
    return s;
}

// ---- Permissions ----
struct Choice
{
    std::string label;
    Who         who = Who::Nobody;
    bool        enabled = false;
};
// Build, Bring objects in (classic Object Entry), Run scripts: each one of Nobody, Group, Everyone.
inline std::vector<Choice> permissionChoices(const Place& p)
{
    return { { "Build", p.build, p.canOptions }, { "Bring objects in", p.drop, p.canOptions }, { "Run scripts", p.scripts, p.canOptions } };
}
enum class Perm
{
    Fly,
    Push,
    Hurt,
    See
};
inline std::vector<std::pair<Perm, Switch>> permissionSwitches(const Place& p)
{
    std::vector<std::pair<Perm, Switch>> out;
    out.push_back({ Perm::Fly, { "Fly", "", p.fly, p.canOptions, true } });
    Switch push{ "Be pushed", "", !p.pushRestricted, p.canOptions, true };
    if (p.pushByRegion)
    {
        push.on      = false;
        push.enabled = false;
        push.note    = "no pushing, set by the estate";
    }
    out.push_back({ Perm::Push, push });
    out.push_back({ Perm::Hurt, { "Be hurt", "", p.damage, p.canOptions, true } });
    Switch see{ "See and chat with people on other parcels", "", p.seeAVs, p.canOptions && p.limitData, true };
    if (p.canOptions && !p.limitData)
        see.note = "this region does not support it";
    out.push_back({ Perm::See, see });
    return out;
}
// What someone who cannot change them reads: a tick or a cross and a sentence ("Build: only the group may").
struct Can
{
    std::string text;
    bool        yes = false;
};
inline Can whoCan(const char* what, Who w, bool inGroup, const char* group, const char* nobody)
{
    if (w == Who::Everyone)
        return { what, true };
    if (w == Who::Group && inGroup)
        return { std::string(what) + ": yes, as one of the group", true };
    return { std::string(what) + ": " + (w == Who::Group ? group : nobody), false };
}
inline std::vector<Can> visitorCan(const Place& p)
{
    std::vector<Can> out;
    out.push_back(p.fly ? Can{ "Fly", true } : Can{ "Fly: no flying here", false });
    out.push_back(p.seeAVs ? Can{ "See and chat with people on other parcels", true } : Can{ "See and chat with people on other parcels: not from here", false });
    out.push_back(whoCan("Bring objects in", p.drop, p.inGroup, "only the group may", "only the owner may"));
    out.push_back(whoCan("Build", p.build, p.inGroup, "only the group may", "only the owner may"));
    out.push_back(whoCan("Run scripts", p.scripts, p.inGroup, "only the group\xE2\x80\x99s scripts run", "only the owner\xE2\x80\x99s scripts run"));
    out.push_back(p.pushRestricted || p.pushByRegion ? Can{ "Push others: no pushing here", false } : Can{ "Push others", true });
    out.push_back(p.damage ? Can{ "Be hurt: damage is on here", true } : Can{ "Be hurt: no, this place is safe", false });
    // (yes-first, as the board reads: what you may, then what you may not)
    std::vector<Can> sorted;
    for (const Can& c : out)
        if (c.yes)
            sorted.push_back(c);
    for (const Can& c : out)
        if (!c.yes)
            sorted.push_back(c);
    return sorted;
}
inline std::string teleportWords(const Place& p)
{
    switch (p.landing)
    {
        case Landing::Blocked:  return "Teleports into this place are blocked.";
        case Landing::Point:    return p.hasLandingPoint ? "Teleports land at the landing point." : "Teleports land at the landing point (none is set: anywhere).";
        case Landing::Anywhere: return "Teleports land anywhere.";
    }
    return std::string();
}

// ---- Access (board 27c) ----
inline constexpr int kMaxAccessList = 300; // PARCEL_MAX_ACCESS_LIST
inline constexpr int kMaxExperiences = 24; // PARCEL_MAX_EXPERIENCE_LIST
inline constexpr int kPassPriceMin = 1, kPassPriceMax = 500; // the classic spinners' limits
inline constexpr double kPassHoursMin = 0.01, kPassHoursMax = 24.0;
inline constexpr const char* kVisitorsWhy = "Only the people and group below may come in; everyone else sees ban lines.";
// "AB" for "Ada Brightwater", "S" for "Sky": the first letters of the first two words.
inline std::string initials(const std::string& name)
{
    std::string out;
    bool start = true;
    for (char c : name)
    {
        if (c == ' ')
        {
            start = true;
            continue;
        }
        if (start && out.size() < 2 && (unsigned char)c < 0x80)
            out += (c >= 'a' && c <= 'z') ? char(c - 'a' + 'A') : c;
        start = false;
    }
    return out.empty() ? std::string("?") : out;
}
// The access switches (their kinds name them to the controller).
enum class AccessKind
{
    Anyone,
    Payment,
    Age,
    Group,
    Passes
};
inline std::vector<std::pair<AccessKind, Switch>> accessSwitches(const Place& p)
{
    std::vector<std::pair<AccessKind, Switch>> out;
    // (where the estate does not let parcels limit access, classic shows it open to anyone, the group's box off)
    const bool anyone = p.accessOverride ? p.anyone : true;
    Switch a{ "Anyone may visit", "", anyone, p.canAllow, true };
    if (!p.accessOverride)
        a.note = "set by the estate";
    out.push_back({ AccessKind::Anyone, a });
    if (anyone)
    {
        Switch pay{ "Only people with payment info on file", "", p.denyAnon || p.anonByEstate, p.canAllow && !p.anonByEstate, true };
        if (p.anonByEstate)
            pay.note = "set by the estate";
        Switch age{ "Only people 18 or older", "", p.denyAge || p.ageByEstate, p.canAllow && !p.ageByEstate, true };
        if (p.ageByEstate)
            age.note = "set by the estate";
        out.push_back({ AccessKind::Payment, pay });
        out.push_back({ AccessKind::Age, age });
    }
    if (p.hasGroup)
    {
        // (classic: with anyone let in, the group's box is only offered with one of the two limits on)
        const bool limits = (p.denyAnon || p.anonByEstate) != (p.denyAge || p.ageByEstate);
        Switch g{ "Members of " + (p.groupName.empty() ? std::string("the group") : p.groupName) + " may visit", "",
                  p.accessOverride && p.groupAccess, p.canAllow && p.groupKnown && (!anyone || limits), true };
        if (p.canAllow && anyone && !limits)
            g.note = "only with one of the limits above";
        out.push_back({ AccessKind::Group, g });
    }
    if (!anyone)
        out.push_back({ AccessKind::Passes, { "Sell passes", "", p.passes, p.canAllow, true } });
    return out;
}
// Always allowed's heading: why there is no Add -- the estate keeps access (classic greys its Add then).
inline std::string allowedNote(const Place& p) { return p.accessOverride ? std::string() : std::string("set by the estate"); }
// The tip card of a switch or choice (owner, 2026-12-14): what it does, in a sentence or two; empty when it needs none.
inline std::string tipFor(const std::string& label)
{
    static const std::pair<const char*, const char*> kTips[] = {
        { "Build", "Who may rez objects here, from their inventory or by building new ones. You can always build on your own land." },
        { "Bring objects in", "Who may move objects onto this parcel from outside it: vehicles, thrown or physical objects crossing the edge. Rezzing here is Build." },
        { "Run scripts", "Whose scripts run on this parcel. Other people's scripts stop while they are here, including most of what they wear." },
        { "Fly", "Whether visitors may fly here. You can always fly on your own land." },
        { "Be pushed", "Whether scripts may push people here. Off, only your own scripts can push." },
        { "Be hurt", "Damage: weapons can hurt people here, and someone whose health runs out is sent home." },
        { "See and chat with people on other parcels", "Off: people outside this parcel cannot see the avatars on it or read its chat, and people here cannot see out." },
        { "Anyone may visit", "Off: only the allowed people, the group if it may visit, and pass holders can come in. Everyone else meets ban lines." },
        { "Only people with payment info on file", "Only accounts with payment information on file may come in." },
        { "Only people 18 or older", "Only accounts verified as 18 or older may come in." },
        { "Sell passes", "Visitors not otherwise allowed can buy a pass to come in for a while." },
        { "Teleports land", "Where teleports into this parcel arrive. Blocked: nobody can teleport in. At the landing point: always there. Anywhere: where they aimed." },
        { "Landing point", "The spot teleports arrive at when Teleports land is At the landing point." },
        { "Show in search", "Lists this parcel in Places search with its name and description, for a weekly fee." },
        { "Moderate content", "Marks the parcel as Moderate in search. What is allowed here still follows the region's rating." },
        { "Adult content", "The region is Adult, so this parcel is listed as Adult." },
        { "The group may be given this land (deeded)", "Lets the parcel be deeded to its group, which then owns it and pays for it from members' land credit." },
        { "Give my land credit with it", "When deeded, your land credit goes with the parcel so the group can hold it." },
        { "Keep gesture and object sounds on this parcel", "Sounds from gestures and objects here are heard only by people on this parcel." },
        { "Voice chat", "Whether people here can talk with voice." },
        { "Private voice: only this parcel hears it", "Voice on this parcel is its own channel: people on it hear each other, not the people next door." },
        { "Scale to fit", "Media fills the face it plays on, stretched if needed." },
        { "Loop", "The media starts over when it ends." },
        { "Keep media on prims to this parcel", "Media on faces here plays only for people on this parcel." },
    };
    for (const auto& [l, t] : kTips)
        if (label == l)
            return t;
    if (label.rfind("Members of ", 0) == 0)
        return "Members of the parcel's group may come in even when Anyone may visit is off.";
    return std::string();
}

inline bool passesEditable(const Place& p) { return p.canAllow && p.accessOverride && !p.anyone && p.passes; }
// "L$10", "1 hour", "1.5 hours"
inline std::string hoursText(double h)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%.2f", h);
    std::string s = b;
    while (!s.empty() && s.back() == '0')
        s.pop_back();
    if (!s.empty() && s.back() == '.')
        s.pop_back();
    return s;
}
// A typed number: its value, or why it is refused (said, never corrected for you).
struct Parsed
{
    bool        ok = false;
    double      value = 0.0;
    std::string error;
};
inline bool numberOf(const std::string& text, bool whole, double& out)
{
    size_t b = text.find_first_not_of(" \t"), e = text.find_last_not_of(" \t");
    if (b == std::string::npos)
        return false;
    const std::string t = text.substr(b, e - b + 1);
    bool dot = false, digit = false;
    for (char c : t)
    {
        if (c >= '0' && c <= '9')
            digit = true;
        else if (c == '.' && !whole && !dot)
            dot = true;
        else
            return false;
    }
    if (!digit || t.size() > 9)
        return false;
    out = std::atof(t.c_str());
    return true;
}
inline Parsed passPrice(const std::string& text)
{
    Parsed r;
    double v = 0.0;
    if (!numberOf(text, true, v) || v < kPassPriceMin || v > kPassPriceMax)
        r.error = JVCurrency::text("Type a pass price from L$1 to L$500.");
    else
    {
        r.ok    = true;
        r.value = v;
    }
    return r;
}
inline Parsed passHours(const std::string& text)
{
    Parsed r;
    double v = 0.0;
    if (!numberOf(text, false, v) || v < kPassHoursMin || v > kPassHoursMax)
        r.error = "Type the hours a pass lasts, from 0.01 to 24.";
    else
    {
        r.ok    = true;
        r.value = v;
    }
    return r;
}
inline Parsed returnMinutes(const std::string& text)
{
    Parsed r;
    double v = 0.0;
    if (!numberOf(text, true, v) || v > 999999)
        r.error = "Type the minutes as a whole number, 0 for never.";
    else
    {
        r.ok    = true;
        r.value = v;
    }
    return r;
}
// The landing point's words: "128, 64, 23, facing north".
inline const char* compass(int degrees)
{
    static const char* k[] = { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" };
    const int d = ((degrees % 360) + 360) % 360;
    return k[((d + 22) / 45) % 8];
}
inline std::string landingPointWords(const Place& p)
{
    if (!p.hasLandingPoint)
        return "None set";
    return std::to_string(p.lx) + ", " + std::to_string(p.ly) + ", " + std::to_string(p.lz) + ", facing " + compass(p.facing);
}
// "2 of 300"
inline std::string countOf(int n, int max) { return thousands(n) + " of " + thousands(max); }
// What is left of a pass or a ban (classic's own steps): "6 hours left", "1 hour left", "40 min. left", "30 sec. left".
inline std::string timeLeft(long long seconds)
{
    if (seconds < 0)
        seconds = 0;
    if (seconds >= 7200)
        return std::to_string(seconds / 3600) + " hours left";
    if (seconds >= 3600)
        return "1 hour left";
    if (seconds >= 120)
        return std::to_string(seconds / 60) + " min. left";
    if (seconds >= 60)
        return "1 min. left";
    return std::to_string(seconds) + " sec. left";
}
// An entry's time (until: when it ends, 0 for ever; now: the time now).
inline std::string entryWhen(long long until, long long now, bool banned)
{
    if (until == 0)
        return banned ? std::string("Always") : std::string();
    return timeLeft(until - now);
}
inline std::string experiencesCount(int allowed, int blocked)
{
    if (!allowed && !blocked)
        return std::string();
    return std::to_string(allowed) + " allowed, " + std::to_string(blocked) + " blocked";
}
inline constexpr const char* kNoExperiences = "No experiences are allowed or blocked here.";

// ---- Objects (board 27c) ----
struct ObjectRow
{
    std::string label;
    int         count = 0;
    bool        can = false; // Show and Return (classic: the count, and the power to return them)
};
// Yours (or the group's, or the owner's), set to the group, others'.
inline std::vector<ObjectRow> objectRows(const Place& p)
{
    const std::string own = p.groupOwned ? "The group's" : p.yours ? "Yours" : "The owner's";
    return { { own, p.owned, p.owned > 0 && p.canReturnOwned },
             { "Set to the group", p.groupObjects, p.groupObjects > 0 && p.canReturnGroup },
             { "Others\xE2\x80\x99", p.others, p.others > 0 && p.canReturnOther } };
}
inline bool canReturnAny(const Place& p) { return p.canReturnOwned || p.canReturnGroup || p.canReturnOther; }
// The parcel's share of what it may hold (0..1).
inline float impactShare(const Place& p) { return p.max > 0 ? float(p.total > p.max ? p.max : p.total) / float(p.max) : 0.f; }
inline std::vector<Fact> impactFacts(const Place& p)
{
    std::vector<Fact> out;
    out.push_back({ "This parcel", thousands(p.total) + " of " + thousands(p.max), false });
    std::string region = thousands(p.regionTotal) + " of " + thousands(p.regionMax);
    if (p.regionTotal > p.regionMax)
        region += ", " + thousands(p.regionTotal - p.regionMax) + " will be deleted";
    else
        region += ", " + thousands(p.regionMax - p.regionTotal) + " free";
    out.push_back({ "Region", region, false });
    if (p.bonus != 1.f)
    {
        char b[32];
        std::snprintf(b, sizeof(b), "%.2f", double(p.bonus));
        out.push_back({ "Object bonus", std::string(b) + "\xC3\x97", false });
    }
    return out;
}
inline constexpr const char* kObjectsLocked = "Only the owner, or the group's officers with the ability, can show or return objects here.";
// A day for the owners list ("today", "Dec 2", "Dec 2, 2024"); y/m/d of the most recent object, and of today.
inline std::string ownerDay(int y, int m, int d, int ty, int tm, int td)
{
    static const char* kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (y <= 0 || m < 1 || m > 12)
        return std::string();
    if (y == ty && m == tm && d == td)
        return "today";
    std::string s = std::string(kMonths[m - 1]) + " " + std::to_string(d);
    if (y != ty)
        s += ", " + std::to_string(y);
    return s;
}
inline std::string ownerWhen(int count, const std::string& day) { return day.empty() ? thousands(count) : thousands(count) + " " + kMiddleDot + " " + day; }

// ---- Sound & media (board 27d) ----
inline Who avWho(const Place& p) { return p.avAny ? Who::Everyone : p.avGroup ? Who::Group : Who::Nobody; }
inline bool canAvSounds(const Place& p) { return p.canOptions && p.limitData; }
// The sound and voice switches (their kinds name them to the controller).
enum class SoundKind
{
    Local,
    Voice,
    VoicePrivate,
    Scale,
    Loop,
    Obscure
};
inline std::vector<std::pair<SoundKind, Switch>> soundSwitches(const Place& p)
{
    return { { SoundKind::Local, { "Keep gesture and object sounds on this parcel", "", p.soundLocal, p.canMedia, true } } };
}
inline std::vector<std::pair<SoundKind, Switch>> voiceSwitches(const Place& p)
{
    std::vector<std::pair<SoundKind, Switch>> out;
    Switch v{ "Voice chat", "", p.voice, p.canMedia && p.voiceRegion, true };
    if (!p.voiceRegion)
    {
        v.on   = false;
        v.note = "the estate turned voice off";
    }
    out.push_back({ SoundKind::Voice, v });
    out.push_back({ SoundKind::VoicePrivate, { "Private voice: only this parcel hears it", "", p.voicePrivate, p.canMedia && p.voice && p.voiceRegion, true } });
    return out;
}
inline std::vector<std::pair<SoundKind, Switch>> mediaSwitches(const Place& p)
{
    std::vector<std::pair<SoundKind, Switch>> out;
    out.push_back({ SoundKind::Scale, { "Scale to fit", "", p.mediaScale, p.canMedia, true } });
    Switch loop{ "Loop", "", p.mediaLoopAllowed && p.mediaLoop, p.canMedia && p.mediaLoopAllowed, true };
    if (!p.mediaLoopAllowed)
        loop.note = p.mediaWidget == "web" ? "not for web pages" : "not for this kind";
    out.push_back({ SoundKind::Loop, loop });
    out.push_back({ SoundKind::Obscure, { "Keep media on prims to this parcel", "", p.obscureMoap, p.canMedia, true } });
    return out;
}
// A media kind in words (LLMIMETypes' widget types; another kind keeps its classic label).
inline std::string mediaKindLabel(const std::string& widget, const std::string& classic)
{
    if (widget == "web")
        return "Web page";
    if (widget == "movie")
        return "Movie";
    if (widget == "image")
        return "Image";
    if (widget == "audio")
        return "Audio";
    if (widget == "none")
        return "None";
    return classic.empty() ? widget : classic;
}
// The kind's MIME type as shown beside it ("text/html"; nothing for none/none).
inline std::string mimeShown(const std::string& mime) { return mime == "none/none" ? std::string() : mime; }

// ---- Environment (board 27d) ----
inline constexpr float kDayHoursMin = 4.f, kDayHoursMax = 168.f, kOffsetMin = -11.5f, kOffsetMax = 12.f, kEnvStep = 0.5f;
// Why the parcel's environment cannot change here (the one locked line), "" when it can be shown.
inline std::string envWhy(const Place& p)
{
    switch (p.env)
    {
        case Place::Env::NoSupport:   return "This region does not support environment settings.";
        case Place::Env::OtherRegion: return "Environment settings work only for a parcel in the region you are in.";
        case Place::Env::Disallowed:  return "The estate manager does not let parcels change their environment here.";
        case Place::Env::TooSmall:    return "A parcel needs 128 m\xC2\xB2 or more for its own environment.";
        case Place::Env::Loading:
        case Place::Env::Ready:       break;
    }
    return std::string();
}
inline std::string envNote(const Place& p)
{
    if (p.env == Place::Env::Loading)
        return "Loading...";
    if (p.env != Place::Env::Ready)
        return "This parcel uses the region\xE2\x80\x99s environment.";
    return std::string(); // (ready: the summary says whose it is)
}
// "4 hours", "1 hour", "-0.5 hours"
inline std::string hoursWords(float h) { const std::string t = hoursText(h); return t + (t == "1" || t == "-1" ? " hour" : " hours"); }
// "Its own day cycle, 4 hours a day, offset 0 hours"
inline std::string envSummary(const Place& p)
{
    if (p.env != Place::Env::Ready)
        return std::string();
    return std::string(p.envOwn ? "Its own day cycle" : "The region\xE2\x80\x99s day cycle") + ", " + hoursWords(p.dayHours) + " a day, offset " +
           hoursWords(p.offsetHours);
}
// The classic slider values: the day's length in hours, the offset in hours (more than 12 shown as before midnight).
inline float dayHoursOf(long long seconds) { return float(seconds) / 3600.f; }
inline float offsetHoursOf(long long seconds)
{
    float h = float(seconds) / 3600.f;
    if (h > 12.f)
        h -= 24.f;
    return h;
}
// The offset sent (onSldDayOffsetChanged: 0 or less is sent as the next day's).
inline long long offsetSecondsOf(float hours)
{
    if (hours <= 0.f)
        hours += 24.f;
    return (long long)std::llround(double(hours) * 3600.0);
}
// A track's name as the classic panel gives it (getNameForTrackIndex): the day cycle's name on a track it uses, the
// settings' own name, "(region environment)" for an empty ground or water, else the track below's in brackets.
inline std::string trackName(const Place& p, int index)
{
    if (index < 0 || index >= 5)
        return "(none)"; // (classic: "(empty)"; the board's word)
    std::string n;
    if (p.dayCycleName.empty())
    {
        n = index < int(p.trackNames.size()) ? p.trackNames[size_t(index)] : std::string();
        if (n.empty() && index <= 1)
            n = "(region environment)";
    }
    else if (index < int(p.trackEmpty.size()) && !p.trackEmpty[size_t(index)])
        n = p.dayCycleName;
    if (n.empty())
    {
        n = trackName(p, index - 1);
        if (!n.empty() && n.front() != '(')
            n = "(" + n + ")";
    }
    return n;
}
// The Tracks list, top down: Sky 3, Sky 2, Sky 1, Ground, Water.
inline std::vector<Fact> envTracks(const Place& p)
{
    if (p.env != Place::Env::Ready)
        return {};
    return { { "Sky 3", trackName(p, 4) }, { "Sky 2", trackName(p, 3) }, { "Sky 1", trackName(p, 2) }, { "Ground", trackName(p, 1) },
             { "Water", trackName(p, 0) } };
}
// The name over the summary: the day cycle's, or the sky's where you stand.
inline std::string envTitle(const Place& p)
{
    if (!p.dayCycleName.empty())
        return p.dayCycleName;
    const std::string sky = trackName(p, 2);
    return sky.empty() || sky.front() == '(' ? std::string(p.envOwn ? "Its own environment" : "The region\xE2\x80\x99s environment") : sky;
}
// A slider's value on its classic step (0.5 h), inside its range.
inline float envSnap(float v, float lo, float hi)
{
    if (v < lo)
        v = lo;
    if (v > hi)
        v = hi;
    return std::floor(v / kEnvStep + 0.5f) * kEnvStep;
}
// Time of day here (classic udpateApparentTimeOfDay): "6:40 PM (78%)"; "" when the cycle is under 1 s or has no offset.
inline std::string timeOfDay(long long nowSeconds, long long dayLengthSeconds, long long offsetSeconds, bool use24)
{
    if (dayLengthSeconds < 1 || offsetSeconds < 1)
        return std::string();
    const long long t = nowSeconds + offsetSeconds;
    const float perc = float(t % dayLengthSeconds) / float(dayLengthSeconds);
    const int second = int(perc * 86400.f), hour = second / 3600, minute = (second % 3600) / 60;
    int shownHour = hour;
    if (!use24)
    {
        if (shownHour < 1)
            shownHour = 12;
        if (shownHour > 12)
            shownHour -= 12;
    }
    char b[48];
    std::snprintf(b, sizeof(b), "%d:%02d%s (%d%%)", shownHour, minute, use24 ? "" : (hour >= 12 ? " PM" : " AM"), int(100 * perc));
    return b;
}

// The lock line a tab shows to someone who may change nothing on it.
inline constexpr const char* kOnlyOwner = "Only the owner, or the group's officers with the ability, can change these.";
} // namespace ssland
