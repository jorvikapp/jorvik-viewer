// #703 The Group window's data model (boards 25 and 25b; data model "group", SSNewUIGroupDocs::kGroupRml): what the
// document binds, and the one event it sends (grev). RmlUi only, no viewer code: the controller (ssnewuigroup.cpp) fills
// it from the viewer, the lab (rmluilab_newui.cpp) from a sample, through the same bind(), so the document and both stay
// in step. The frame's variables (title, status, the menu, a question) are the framework's.
#pragma once

#include "ssnewuigrouprules.h"
#include "ssnewuipartsbind.h"
#include "ssnewuiwinparts.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <functional>
#include <set>
#include <string>
#include <vector>

namespace ssgroupv
{
struct ActRow
{
    std::string label;
    bool        on = true, accent = false;
    bool operator==(const ActRow& o) const { return label == o.label && on == o.on && accent == o.accent; }
};
struct TabRow
{
    std::string label, count; // count: "1,284", "2 new", or empty
    bool operator==(const TabRow& o) const { return label == o.label && count == o.count; }
};
// "You in this group": one row per ssgroup::SettingKind (kind is its int), its words and what it shows.
struct SetRow
{
    std::string label, value; // value: the title's words, the snooze's "30 min"
    int         kind = 0;
    bool        on = false;
    std::string swatch = "none"; // the name tag colour (a background colour), "none" unset
    bool operator==(const SetRow& o) const { return label == o.label && value == o.value && kind == o.kind && on == o.on && swatch == o.swatch; }
};
struct Fact
{
    std::string label, value;
    bool operator==(const Fact& o) const { return label == o.label && value == o.value; }
};
struct FilterChip
{
    std::string label;
    bool        on = false;
    bool operator==(const FilterChip& o) const { return label == o.label && on == o.on; }
};
// A member row slot (a fixed pool; `used` marks the shown ones, `top` in dp from the list's top).
struct MemRow
{
    std::string name, sub, when, initials, id, pic = "none";
    bool        picOn = false, online = false, used = false, selected = false;
    float       top = 0.f;
    bool operator==(const MemRow& o) const
    {
        return name == o.name && sub == o.sub && when == o.when && initials == o.initials && id == o.id && pic == o.pic && picOn == o.picOn &&
               online == o.online && used == o.used && selected == o.selected && top == o.top;
    }
};
struct NoticeRow
{
    std::string subject, from, when, id, attachment, body; // body: shown while the notice is open
    bool        open = false, loading = false, attachOn = true;
    bool operator==(const NoticeRow& o) const
    {
        return subject == o.subject && from == o.from && when == o.when && id == o.id && attachment == o.attachment && body == o.body &&
               open == o.open && loading == o.loading && attachOn == o.attachOn;
    }
};
// Roles (board 25c): a role in the list, a member chip, an ability or its group's row, a banned resident.
struct RoleRow
{
    std::string name, count;
    bool        selected = false, changed = false;
    bool operator==(const RoleRow& o) const { return name == o.name && count == o.count && selected == o.selected && changed == o.changed; }
};
struct ChipRow
{
    std::string name;
    bool        x = false; // its cross: you may take them out
    bool operator==(const ChipRow& o) const { return name == o.name && x == o.x; }
};
struct AbRow
{
    std::string label, count, tip;
    bool        group = false, open = false, on = false, enabled = false;
    bool operator==(const AbRow& o) const
    {
        return label == o.label && count == o.count && tip == o.tip && group == o.group && open == o.open && on == o.on && enabled == o.enabled;
    }
};
struct BanRow
{
    std::string name, when, initials;
    bool        selected = false;
    bool operator==(const BanRow& o) const { return name == o.name && when == o.when && initials == o.initials && selected == o.selected; }
};

struct ParcelRow
{
    std::string name, sub, area;
    bool        selected = false;
    bool operator==(const ParcelRow& o) const { return name == o.name && sub == o.sub && area == o.area && selected == o.selected; }
};
struct MoneyRow
{
    std::string day, label, amount;
    bool        gap = false, total = false, neg = false;
    bool operator==(const MoneyRow& o) const
    {
        return day == o.day && label == o.label && amount == o.amount && gap == o.gap && total == o.total && neg == o.neg;
    }
};
struct ExpRow
{
    std::string name, about, rating, initial;
    bool        selected = false;
    bool operator==(const ExpRow& o) const
    {
        return name == o.name && about == o.about && rating == o.rating && initial == o.initial && selected == o.selected;
    }
};

struct View
{
    bool loading = true;
    // the top
    std::string name, initials, pic = "none", founder, founderId, count;
    bool        picOn = false;
    std::vector<std::string> chips;
    std::vector<ActRow>      face;
    int                      menuKind = 0; // the window's menu opened for: 1 more, 2 the title, 3 the snooze, 4 a member, 5 a notice
    // someone not in the group: the join strip
    bool        joinShown = false, joinOn = false;
    std::string joinText, joinLabel;
    // You in this group
    std::vector<SetRow> settings;
    // the tabs
    std::vector<TabRow> tabs;
    int                 tab = 0;
    // About
    std::string       charter, charterEmpty = "No charter.";
    std::vector<Fact> facts;
    // Members
    std::string             mSearch, mEmpty;
    std::vector<FilterChip> mFilters;
    std::vector<MemRow>     members;
    SSNewUIScroll           mScroll;
    bool                    canInvite = false, mLoading = false;
    // Notices
    std::string            nSearch, nEmpty;
    std::vector<NoticeRow> notices;
    bool                   canSend = false, nLoading = false, composing = false, sendOn = false;
    std::string            cSubject, cBody, cAttach, cHint = "Drop an inventory item here to attach it";
    // Roles: the list (rView 1 a role, 2 Banned, 0 nothing yet), the chosen role, the ban list
    std::vector<RoleRow> roles;
    bool                 newRoleOn = false, rLoading = false;
    int                  rView = 0;
    std::string          bCount;
    std::string          rName, rTitle, rAbout, rMemCount, rMore, rAbCount, rAbSearch, rLock, rFoot;
    bool                 rNameOn = false, rTitleOn = false, rAboutOn = false, rVisible = false, rVisibleOn = false, rAddOn = false, rChanged = false;
    std::vector<ChipRow> rMembers;
    std::vector<AbRow>   abilities;
    std::string          bSearch, bCap;
    std::vector<BanRow>  bans;
    bool                 canBanOn = false;
    // Land (board 25d): the parcels, the totals, You give; Group L$ (report 0 Planning, 1 Details, 2 Sales)
    std::vector<ParcelRow> parcels;
    bool                   lLoading = false, lTotals = false, lOver = false, cGiveOn = false;
    std::string            lCount, lInUse, lGiven, lFree, cGive, giveHint, cError;
    int                    report = 0;
    std::string            week, mNote;
    bool                   wEarlier = false, wLater = false, moneyLoading = false;
    std::vector<MoneyRow>  moneyLines;
    // Experiences (board 25e)
    std::vector<ExpRow> exps;
    bool                xLoading = false;
};

// ---- filling Roles (the controller and the lab alike) ----
// An ability as the classic catalogue has it (role_actions.xml): its set, its words, its power.
struct AbilityDef
{
    std::string set, label;
    uint64_t    bit = 0;
};
struct RolesIn
{
    std::vector<ssgroup::Role>       roles;        // the server's, a role being made last
    int                              selected = -1; // into roles; -1 none
    bool                             banned   = false;
    ssgroup::RoleDraft               draft;        // the selected role's edits
    std::vector<AbilityDef>          catalogue;
    std::set<std::string>            openGroups;
    bool                             allMembers = false; // "9 more" pressed
    uint64_t                         powers     = 0;
    bool                             agentOwner = false;
    std::vector<std::string>         agentRoles;
    std::string                      self;
    std::function<std::string(const std::string&)> nameOf; // a member id's name
    std::vector<ssgroup::Ban>        bans;
    std::vector<std::string>         banWhen;      // each ban's words ("Banned Nov 30")
    std::string                      banSearch, abilitySearch;
};
inline constexpr size_t kRoleChips = 3; // the chips shown before "N more" (board 25c)

inline std::string initialsOf(const std::string& n)
{
    std::string out;
    const size_t sp = n.find(' ');
    if (!n.empty())
        out += n[0];
    if (sp != std::string::npos && sp + 1 < n.size())
        out += n[sp + 1];
    return out;
}

// Which tab rows the role list shows, the chosen role's page, or the ban list. Returns the shown abilities' bits, in
// row order (0 for a group's row), so a click on row i turns bits[i].
inline std::vector<uint64_t> fillRoles(View& v, const RolesIn& in)
{
    std::vector<uint64_t> bits;
    v.roles.clear();
    const std::vector<size_t> order = ssgroup::roleOrder(in.roles);
    for (size_t i : order)
    {
        const ssgroup::Role& r = int(i) == in.selected ? in.draft.now : in.roles[i];
        RoleRow row;
        row.name     = r.name;
        row.count    = ssgroup::fmtInt(r.count >= 0 ? r.count : (long long)r.members.size());
        row.selected = !in.banned && int(i) == in.selected;
        row.changed  = row.selected && ssgroup::changed(in.draft);
        v.roles.push_back(row);
    }
    v.newRoleOn = ssgroup::canCreateRole(in.powers, in.roles.size()) && !in.draft.created;
    v.bCount    = std::to_string(in.bans.size());
    v.rMembers.clear();
    v.abilities.clear();
    v.bans.clear();
    v.rView = in.banned ? 2 : in.selected >= 0 && in.selected < int(in.roles.size()) ? 1 : 0;
    if (v.rView == 2)
    {
        for (size_t i : ssgroup::banOrder(in.bans, in.banSearch))
            v.bans.push_back({ in.bans[i].name, i < in.banWhen.size() ? in.banWhen[i] : std::string(), initialsOf(in.bans[i].name), false });
        v.canBanOn = ssgroup::canBan(in.powers, in.bans.size());
        v.bCap     = ssgroup::banCap(in.bans.size());
        v.rChanged = false;
        return bits;
    }
    if (v.rView != 1)
    {
        v.rChanged = false;
        return bits;
    }
    const ssgroup::Role& r    = in.draft.now;
    const bool           mine = std::find(in.agentRoles.begin(), in.agentRoles.end(), r.id) != in.agentRoles.end();
    const ssgroup::RoleCan can = ssgroup::roleCan(r, in.powers, in.agentOwner, mine, in.roles.size());
    v.rName = r.name; v.rTitle = r.title; v.rAbout = r.about;
    v.rNameOn = can.name || in.draft.created; v.rTitleOn = can.title || in.draft.created; v.rAboutOn = can.about || in.draft.created;
    v.rVisible   = (r.powers & ssgroup::kMemberVisible) != 0;
    v.rVisibleOn = can.visible || in.draft.created;
    v.rAddOn     = can.add && !in.draft.created; // (a role is made on Save: its members after)
    v.rMemCount  = r.everyone ? std::string() : ssgroup::fmtInt(r.count >= 0 ? r.count : (long long)r.members.size());
    if (!r.everyone)
    {
        const size_t shown = in.allMembers ? r.members.size() : std::min(kRoleChips, r.members.size());
        for (size_t i = 0; i < shown; ++i)
            v.rMembers.push_back({ in.nameOf ? in.nameOf(r.members[i]) : r.members[i], ssgroup::removable(r, in.self, r.members[i], can.remove) });
        v.rMore = shown < r.members.size() ? std::to_string(r.members.size() - shown) + " more" : std::string();
    }
    else
        v.rMore.clear();
    // the abilities, in the catalogue's groups (first seen first), a group open when asked or while searching
    const std::string q = ssgroup::lower(in.abilitySearch);
    std::vector<std::string> groups;
    for (const AbilityDef& a : in.catalogue)
        if (std::find(groups.begin(), groups.end(), ssgroup::abilityGroup(a.set)) == groups.end())
            groups.push_back(ssgroup::abilityGroup(a.set));
    int allOn = 0;
    for (const AbilityDef& a : in.catalogue)
        allOn += (r.powers & a.bit) ? 1 : 0;
    v.rAbCount = ssgroup::ofText(allOn, int(in.catalogue.size()));
    v.rLock    = r.owner ? "Owners always have every ability." : std::string();
    for (const std::string& g : groups)
    {
        int on = 0, of = 0;
        std::vector<const AbilityDef*> match;
        for (const AbilityDef& a : in.catalogue)
        {
            if (ssgroup::abilityGroup(a.set) != g)
                continue;
            ++of;
            on += (r.powers & a.bit) ? 1 : 0;
            if (q.empty() || ssgroup::lower(a.label).find(q) != std::string::npos || ssgroup::lower(g).find(q) != std::string::npos)
                match.push_back(&a);
        }
        if (match.empty())
            continue;
        const bool open = !q.empty() || in.openGroups.count(g) > 0;
        AbRow gr;
        gr.label = g; gr.count = ssgroup::ofText(on, of); gr.group = true; gr.open = open; gr.enabled = true;
        v.abilities.push_back(gr);
        bits.push_back(0);
        if (!open)
            continue;
        for (const AbilityDef* a : match)
        {
            AbRow ar;
            ar.label = a->label;
            ar.on    = (r.powers & a->bit) != 0;
            const std::string lock = ssgroup::abilityLock(a->bit, r.powers);
            ar.enabled = can.abilities && lock.empty();
            ar.tip     = !lock.empty() ? lock : r.owner ? std::string("Owners always have every ability") : !can.abilities ? std::string("Your roles cannot change abilities") : std::string();
            v.abilities.push_back(ar);
            bits.push_back(a->bit);
        }
    }
    v.rChanged = ssgroup::changed(in.draft);
    v.rFoot    = ssgroup::footText(r.name.empty() ? std::string("This role") : r.name);
    return bits;
}

// ---- filling Land and Experiences (the controller and the lab alike) ----
struct Parcel
{
    std::string name, region, type;
    int         billable = 0, actual = 0;
    double      globalX = 0, globalY = 0;
};
struct LandIn
{
    std::vector<Parcel> parcels;
    int                 selected = -1;
    bool                loading  = true;  // no PlacesReply yet
    bool                totals   = false; // a totals block came
    long long           given = 0, inUse = 0;
    long long           stored = 0, freeLeft = 0; // your contribution, your free land
    std::string         error;                    // You give refused (ssgroup::contribution)
    ssgroup::Report     report   = ssgroup::Report::Planning;
    int                 weeksAgo = 0;
    ssgroup::Day        start{ 0, 0, 0 }, today{ 0, 0, 0 };
    bool                moneyLoading = true;
    std::vector<ssgroup::MoneyLine> lines;
    std::string         note; // under the report: the week and the stipend day (Planning), why Sales, or none
};
// v.cGive is the field: the controller sets it when the stored figure comes or changes, never while you type.
inline void fillLand(View& v, const LandIn& in)
{
    v.lLoading = in.loading;
    v.parcels.clear();
    for (size_t i = 0; i < in.parcels.size(); ++i)
    {
        const Parcel& p = in.parcels[i];
        v.parcels.push_back({ p.name, ssgroup::parcelSub(p.region, p.type), ssgroup::areaText(p.billable, p.actual), int(i) == in.selected });
    }
    v.lCount  = ssgroup::parcelCount(in.parcels.size());
    v.lTotals = in.totals;
    const ssgroup::LandTotals t = ssgroup::landTotals(in.given, in.inUse);
    v.lInUse  = ssgroup::squareMetres(t.inUse);
    v.lGiven  = ssgroup::squareMetres(t.given);
    v.lFree   = ssgroup::squareMetres(t.free);
    v.lOver   = in.totals && t.over;
    v.cGiveOn = true;
    v.giveHint = ssgroup::contributionHint(ssgroup::contributionMax(in.stored, in.freeLeft), in.freeLeft);
    v.cError  = in.error;
    v.report       = int(in.report);
    v.week         = ssgroup::weekLabel(in.weeksAgo, in.start, in.today);
    v.wEarlier     = ssgroup::canEarlier(in.report, in.weeksAgo);
    v.wLater       = ssgroup::canLater(in.report, in.weeksAgo);
    v.moneyLoading = in.moneyLoading;
    v.moneyLines.clear();
    for (const ssgroup::MoneyLine& l : in.lines)
        v.moneyLines.push_back({ l.day, l.label, l.amount, l.gap, l.total, l.amount.rfind(ssgroup::kMinus, 0) == 0 });
    v.mNote = in.note;
}
// An experience's icon: its name's first letter (a whole UTF-8 character), upper case where ASCII.
inline std::string firstLetter(const std::string& n)
{
    if (n.empty())
        return std::string();
    const unsigned char c = (unsigned char)n[0];
    size_t len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
    if (len > n.size())
        len = 1;
    std::string out = n.substr(0, len);
    if (len == 1)
        out[0] = char(std::toupper(c));
    return out;
}
struct Experience
{
    std::string id, name, about;
    int         maturity = 0;
};
inline void fillExperiences(View& v, const std::vector<Experience>& x, int selected, bool loading)
{
    v.xLoading = loading;
    v.exps.clear();
    for (size_t i = 0; i < x.size(); ++i)
    {
        const std::string n = x[i].name.empty() ? std::string("Loading\xE2\x80\xA6") : x[i].name;
        v.exps.push_back({ n, x[i].about, ssgroup::ratingWord(x[i].maturity), firstLetter(x[i].name), int(i) == selected });
    }
}

// The document's one event: grev('name', ...) with the mouse event; a row's index first.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<ActRow>())
    {
        r.RegisterMember("label", &ActRow::label);
        r.RegisterMember("on", &ActRow::on);
        r.RegisterMember("accent", &ActRow::accent);
    }
    if (auto r = m.RegisterStruct<TabRow>())
    {
        r.RegisterMember("label", &TabRow::label);
        r.RegisterMember("count", &TabRow::count);
    }
    if (auto r = m.RegisterStruct<SetRow>())
    {
        r.RegisterMember("label", &SetRow::label);
        r.RegisterMember("value", &SetRow::value);
        r.RegisterMember("kind", &SetRow::kind);
        r.RegisterMember("on", &SetRow::on);
        r.RegisterMember("swatch", &SetRow::swatch);
    }
    if (auto r = m.RegisterStruct<Fact>())
    {
        r.RegisterMember("label", &Fact::label);
        r.RegisterMember("value", &Fact::value);
    }
    if (auto r = m.RegisterStruct<FilterChip>())
    {
        r.RegisterMember("label", &FilterChip::label);
        r.RegisterMember("on", &FilterChip::on);
    }
    if (auto r = m.RegisterStruct<MemRow>())
    {
        r.RegisterMember("name", &MemRow::name);
        r.RegisterMember("sub", &MemRow::sub);
        r.RegisterMember("when", &MemRow::when);
        r.RegisterMember("initials", &MemRow::initials);
        r.RegisterMember("id", &MemRow::id);
        r.RegisterMember("pic", &MemRow::pic);
        r.RegisterMember("picOn", &MemRow::picOn);
        r.RegisterMember("online", &MemRow::online);
        r.RegisterMember("used", &MemRow::used);
        r.RegisterMember("selected", &MemRow::selected);
        r.RegisterMember("top", &MemRow::top);
    }
    if (auto r = m.RegisterStruct<NoticeRow>())
    {
        r.RegisterMember("subject", &NoticeRow::subject);
        r.RegisterMember("from", &NoticeRow::from);
        r.RegisterMember("when", &NoticeRow::when);
        r.RegisterMember("id", &NoticeRow::id);
        r.RegisterMember("attachment", &NoticeRow::attachment);
        r.RegisterMember("body", &NoticeRow::body);
        r.RegisterMember("open", &NoticeRow::open);
        r.RegisterMember("loading", &NoticeRow::loading);
        r.RegisterMember("attachOn", &NoticeRow::attachOn);
    }
    m.RegisterArray<std::vector<ActRow>>();
    m.RegisterArray<std::vector<TabRow>>();
    m.RegisterArray<std::vector<SetRow>>();
    m.RegisterArray<std::vector<Fact>>();
    m.RegisterArray<std::vector<FilterChip>>();
    m.RegisterArray<std::vector<MemRow>>();
    m.RegisterArray<std::vector<NoticeRow>>();
    if (auto r = m.RegisterStruct<RoleRow>())
    {
        r.RegisterMember("name", &RoleRow::name);
        r.RegisterMember("count", &RoleRow::count);
        r.RegisterMember("selected", &RoleRow::selected);
        r.RegisterMember("changed", &RoleRow::changed);
    }
    if (auto r = m.RegisterStruct<ChipRow>())
    {
        r.RegisterMember("name", &ChipRow::name);
        r.RegisterMember("x", &ChipRow::x);
    }
    if (auto r = m.RegisterStruct<AbRow>())
    {
        r.RegisterMember("label", &AbRow::label);
        r.RegisterMember("count", &AbRow::count);
        r.RegisterMember("tip", &AbRow::tip);
        r.RegisterMember("group", &AbRow::group);
        r.RegisterMember("open", &AbRow::open);
        r.RegisterMember("on", &AbRow::on);
        r.RegisterMember("enabled", &AbRow::enabled);
    }
    if (auto r = m.RegisterStruct<BanRow>())
    {
        r.RegisterMember("name", &BanRow::name);
        r.RegisterMember("when", &BanRow::when);
        r.RegisterMember("initials", &BanRow::initials);
        r.RegisterMember("selected", &BanRow::selected);
    }
    if (auto r = m.RegisterStruct<ParcelRow>())
    {
        r.RegisterMember("name", &ParcelRow::name);
        r.RegisterMember("sub", &ParcelRow::sub);
        r.RegisterMember("area", &ParcelRow::area);
        r.RegisterMember("selected", &ParcelRow::selected);
    }
    if (auto r = m.RegisterStruct<MoneyRow>())
    {
        r.RegisterMember("day", &MoneyRow::day);
        r.RegisterMember("label", &MoneyRow::label);
        r.RegisterMember("amount", &MoneyRow::amount);
        r.RegisterMember("gap", &MoneyRow::gap);
        r.RegisterMember("total", &MoneyRow::total);
        r.RegisterMember("neg", &MoneyRow::neg);
    }
    if (auto r = m.RegisterStruct<ExpRow>())
    {
        r.RegisterMember("name", &ExpRow::name);
        r.RegisterMember("about", &ExpRow::about);
        r.RegisterMember("rating", &ExpRow::rating);
        r.RegisterMember("initial", &ExpRow::initial);
        r.RegisterMember("selected", &ExpRow::selected);
    }
    m.RegisterArray<std::vector<ParcelRow>>();
    m.RegisterArray<std::vector<MoneyRow>>();
    m.RegisterArray<std::vector<ExpRow>>();
    m.RegisterArray<std::vector<RoleRow>>();
    m.RegisterArray<std::vector<ChipRow>>();
    m.RegisterArray<std::vector<AbRow>>();
    m.RegisterArray<std::vector<BanRow>>();
    m.RegisterArray<std::vector<std::string>>();
    bool ok = true;
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("initials", &v.initials));
    ok &= bool(m.Bind("pic", &v.pic));
    ok &= bool(m.Bind("picOn", &v.picOn));
    ok &= bool(m.Bind("founder", &v.founder));
    ok &= bool(m.Bind("founderId", &v.founderId));
    ok &= bool(m.Bind("count", &v.count));
    ok &= bool(m.Bind("chips", &v.chips));
    ok &= bool(m.Bind("face", &v.face));
    ok &= bool(m.Bind("menuKind", &v.menuKind));
    ok &= bool(m.Bind("joinShown", &v.joinShown));
    ok &= bool(m.Bind("joinOn", &v.joinOn));
    ok &= bool(m.Bind("joinText", &v.joinText));
    ok &= bool(m.Bind("joinLabel", &v.joinLabel));
    ok &= bool(m.Bind("settings", &v.settings));
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("charter", &v.charter));
    ok &= bool(m.Bind("charterEmpty", &v.charterEmpty));
    ok &= bool(m.Bind("facts", &v.facts));
    ok &= bool(m.Bind("mSearch", &v.mSearch));
    ok &= bool(m.Bind("mEmpty", &v.mEmpty));
    ok &= bool(m.Bind("mFilters", &v.mFilters));
    ok &= bool(m.Bind("members", &v.members));
    ok &= bool(m.Bind("mCount", &v.mScroll.count));
    ok &= bool(m.Bind("mThumbTop", &v.mScroll.thumbTop));
    ok &= bool(m.Bind("mThumbH", &v.mScroll.thumbH));
    ok &= bool(m.Bind("canInvite", &v.canInvite));
    ok &= bool(m.Bind("mLoading", &v.mLoading));
    ok &= bool(m.Bind("nSearch", &v.nSearch));
    ok &= bool(m.Bind("nEmpty", &v.nEmpty));
    ok &= bool(m.Bind("notices", &v.notices));
    ok &= bool(m.Bind("canSend", &v.canSend));
    ok &= bool(m.Bind("nLoading", &v.nLoading));
    ok &= bool(m.Bind("composing", &v.composing));
    ok &= bool(m.Bind("sendOn", &v.sendOn));
    ok &= bool(m.Bind("cSubject", &v.cSubject));
    ok &= bool(m.Bind("cBody", &v.cBody));
    ok &= bool(m.Bind("cAttach", &v.cAttach));
    ok &= bool(m.Bind("cHint", &v.cHint));
    ok &= bool(m.Bind("roles", &v.roles));
    ok &= bool(m.Bind("newRoleOn", &v.newRoleOn));
    ok &= bool(m.Bind("rLoading", &v.rLoading));
    ok &= bool(m.Bind("rView", &v.rView));
    ok &= bool(m.Bind("bCount", &v.bCount));
    ok &= bool(m.Bind("rName", &v.rName));
    ok &= bool(m.Bind("rTitle", &v.rTitle));
    ok &= bool(m.Bind("rAbout", &v.rAbout));
    ok &= bool(m.Bind("rNameOn", &v.rNameOn));
    ok &= bool(m.Bind("rTitleOn", &v.rTitleOn));
    ok &= bool(m.Bind("rAboutOn", &v.rAboutOn));
    ok &= bool(m.Bind("rVisible", &v.rVisible));
    ok &= bool(m.Bind("rVisibleOn", &v.rVisibleOn));
    ok &= bool(m.Bind("rAddOn", &v.rAddOn));
    ok &= bool(m.Bind("rMemCount", &v.rMemCount));
    ok &= bool(m.Bind("rMore", &v.rMore));
    ok &= bool(m.Bind("rMembers", &v.rMembers));
    ok &= bool(m.Bind("rAbCount", &v.rAbCount));
    ok &= bool(m.Bind("rAbSearch", &v.rAbSearch));
    ok &= bool(m.Bind("rLock", &v.rLock));
    ok &= bool(m.Bind("abilities", &v.abilities));
    ok &= bool(m.Bind("rChanged", &v.rChanged));
    ok &= bool(m.Bind("rFoot", &v.rFoot));
    ok &= bool(m.Bind("bSearch", &v.bSearch));
    ok &= bool(m.Bind("bCap", &v.bCap));
    ok &= bool(m.Bind("bans", &v.bans));
    ok &= bool(m.Bind("canBanOn", &v.canBanOn));
    ok &= bool(m.Bind("parcels", &v.parcels));
    ok &= bool(m.Bind("lLoading", &v.lLoading));
    ok &= bool(m.Bind("lTotals", &v.lTotals));
    ok &= bool(m.Bind("lOver", &v.lOver));
    ok &= bool(m.Bind("cGiveOn", &v.cGiveOn));
    ok &= bool(m.Bind("lCount", &v.lCount));
    ok &= bool(m.Bind("lInUse", &v.lInUse));
    ok &= bool(m.Bind("lGiven", &v.lGiven));
    ok &= bool(m.Bind("lFree", &v.lFree));
    ok &= bool(m.Bind("cGive", &v.cGive));
    ok &= bool(m.Bind("giveHint", &v.giveHint));
    ok &= bool(m.Bind("cError", &v.cError));
    ok &= bool(m.Bind("report", &v.report));
    ok &= bool(m.Bind("week", &v.week));
    ok &= bool(m.Bind("mNote", &v.mNote));
    ok &= bool(m.Bind("wEarlier", &v.wEarlier));
    ok &= bool(m.Bind("wLater", &v.wLater));
    ok &= bool(m.Bind("moneyLoading", &v.moneyLoading));
    ok &= bool(m.Bind("moneyLines", &v.moneyLines));
    ok &= bool(m.Bind("exps", &v.exps));
    ok &= bool(m.Bind("xLoading", &v.xLoading));
    ok &= ssparts::bindEvent(m, "grev", dispatch);
    return ok;
}
} // namespace ssgroupv
