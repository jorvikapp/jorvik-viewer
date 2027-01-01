// #703 The Group window's rules (boards 25 and 25b, decision 7): what the window shows and offers for a group. Std-only,
// host-tested (scripts/check/test_newui_group.cpp, check newui-group); drawn by ssnewuigroup.cpp.
//
// A group opens like a profile (board 9b's anatomy): the insignia (a rounded square, never a person's round picture), the
// name, the founder and the member count; one row of chips says how you relate to it and what kind it is (Member with
// your title, the content rating, how joining works). A member gets Chat (filled), Call and Notices, the rarer actions in
// the more menu (Leave group last, red, asked first), "You in this group" (your title and switches, applied as you
// change them) and the tabs. Someone not in the group sees one strip that says so and holds Join with its cost, and About.
// Members is one searchable list (online first) with filters as chips; a member's eject / ban / role rows follow the
// classic members tab exactly (llpanelgrouproles.cpp). Notices read newest first.
#pragma once

#include <algorithm>
#include "../llcommon/jvcurrency.h"
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace ssgroup
{
inline constexpr const char* kMiddleDot = "\xC2\xB7";

// The classic powers the rules read (roles_constants.h; the controller static_asserts they match).
inline constexpr uint64_t kInvite         = 1ull << 1;
inline constexpr uint64_t kEject          = 1ull << 2;
inline constexpr uint64_t kAssignLimited  = 1ull << 7;
inline constexpr uint64_t kAssignMember   = 1ull << 8;
inline constexpr uint64_t kRemoveMember   = 1ull << 9;
inline constexpr uint64_t kNoticesSend    = 1ull << 42;
inline constexpr uint64_t kNoticesReceive = 1ull << 43;
inline constexpr uint64_t kBan            = 1ull << 51;
inline constexpr uint64_t kRoleCreate        = 1ull << 4;
inline constexpr uint64_t kRoleDelete        = 1ull << 5;
inline constexpr uint64_t kRoleProperties    = 1ull << 6;
inline constexpr uint64_t kRoleChangeActions = 1ull << 10;
inline constexpr uint64_t kMemberVisible     = 1ull << 47;
inline constexpr size_t   kMaxRoles          = 10;  // MAX_ROLES
inline constexpr size_t   kMaxBanned         = 500; // GB_MAX_BANNED_AGENTS

// What the window knows about the group and you.
struct Facts
{
    bool     member = false, active = false, listed = true, acceptNotices = false, receiveChat = true;
    bool     snoozeOnClose = false;
    int      snoozeMinutes = 0;
    bool     openEnrollment = false, maturePublish = false;
    int      fee = 0;
    uint64_t powers = 0;
    bool     canChangeActive = true; // RLVa @setgroup holds the active group
    bool     canIM = true;           // RLVa @startim
    bool     canJoin = true;         // RLVa (classic join's check)
};

inline std::string fmtInt(long long v)
{
    char b[32];
    std::snprintf(b, sizeof(b), "%lld", v);
    return b;
}

// ---- the chips ----
inline std::vector<std::string> chips(const Facts& f, const std::string& title)
{
    std::vector<std::string> out;
    if (f.member)
        out.push_back(title.empty() ? std::string("Member") : "Member " + std::string(kMiddleDot) + " " + title);
    out.push_back(f.maturePublish ? "Moderate content" : "General content");
    if (!f.openEnrollment)
        out.push_back("Invitation only");
    else
        out.push_back(f.fee > 0 ? "Costs " + JVCurrency::prefix() + fmtInt(f.fee) + " to join" : std::string("Anyone can join"));
    return out;
}

// ---- actions ----
enum class Act
{
    Chat,
    Call,
    Notices,
    CopyKey,
    CopyLink,
    Activate,
    Deactivate,
    Invite,
    Snooze,
    OpenClassic,
    Leave
};
struct Item
{
    Act  act;
    bool on = true, groupStart = false, bad = false, accent = false;
};
inline const char* actLabel(Act a)
{
    switch (a)
    {
        case Act::Chat:        return "Chat";
        case Act::Call:        return "Call";
        case Act::Notices:     return "Notices";
        case Act::CopyKey:     return "Copy group key";
        case Act::CopyLink:    return "Copy link (SLURL)";
        case Act::Activate:    return "Activate";
        case Act::Deactivate:  return "Deactivate";
        case Act::Invite:      return "Invite someone...";
        case Act::Snooze:      return "Snooze chat...";
        case Act::OpenClassic: return "Open classic group";
        case Act::Leave:       return "Leave group...";
    }
    return "";
}
// The row under the chips: a member's Chat (filled), Call, Notices; nothing for someone not in it (the join strip).
inline std::vector<Item> face(const Facts& f)
{
    if (!f.member)
        return {};
    Item chat{ Act::Chat };
    chat.accent = true;
    chat.on     = f.canIM;
    Item call{ Act::Call };
    call.on = f.canIM;
    return { chat, call, Item{ Act::Notices } };
}
// The more menu: copies first, then what you do with your membership, the classic window, Leave last (red).
inline std::vector<Item> more(const Facts& f)
{
    std::vector<Item> out = { Item{ Act::CopyKey }, Item{ Act::CopyLink } };
    if (f.member)
    {
        Item act{ f.active ? Act::Deactivate : Act::Activate };
        act.on         = f.canChangeActive;
        act.groupStart = true;
        out.push_back(act);
        if (f.powers & kInvite)
            out.push_back(Item{ Act::Invite });
        out.push_back(Item{ Act::Snooze });
    }
    Item classic{ Act::OpenClassic };
    classic.groupStart = true;
    out.push_back(classic);
    if (f.member)
    {
        Item leave{ Act::Leave };
        leave.groupStart = true;
        leave.bad        = true;
        leave.on         = f.canChangeActive || !f.active;
        out.push_back(leave);
    }
    return out;
}

// ---- joining ----
inline bool joinOffered(const Facts& f) { return !f.member && f.openEnrollment && f.canJoin; }
// The strip's words: fee < 0 when joining is by invitation.
inline std::string joinText(int fee)
{
    if (fee < 0)
        return "You're not a member. Joining is by invitation.";
    return fee > 0 ? "You're not a member. Joining costs " + JVCurrency::prefix() + fmtInt(fee) + "." : std::string("You're not a member. Joining is free.");
}
inline std::string joinLabel(int fee) { return fee > 0 ? "Join for " + JVCurrency::prefix() + fmtInt(fee) : std::string("Join"); }

// ---- tabs ----
enum class Tab
{
    About,
    Members,
    Roles,
    Notices,
    Land,
    Experiences
};
inline constexpr int kTabs = 6;
inline const char* tabLabel(Tab t)
{
    switch (t)
    {
        case Tab::About:       return "About";
        case Tab::Members:     return "Members";
        case Tab::Roles:       return "Roles";
        case Tab::Notices:     return "Notices";
        case Tab::Land:        return "Land";
        case Tab::Experiences: return "Experiences";
    }
    return "";
}
inline Tab clampTab(int i) { return i >= 0 && i < kTabs ? Tab(i) : Tab::About; }
// A member gets the six; someone not in the group About only (classic hides the rest, the server refuses them).
inline std::vector<Tab> tabs(bool member)
{
    if (!member)
        return { Tab::About };
    return { Tab::About, Tab::Members, Tab::Roles, Tab::Notices, Tab::Land, Tab::Experiences };
}

// ---- members ----
struct Member
{
    std::string name, title, status; // status: the classic online word, or the last login as YYYY/MM/DD, or "unknown"
    bool        owner = false;
};
enum class MemberFilter
{
    All,
    Online,
    Owners
};
inline std::string lower(std::string s)
{
    for (char& c : s)
        c = char(std::tolower((unsigned char)c));
    return s;
}
inline bool isDate(const std::string& s)
{
    return s.size() == 10 && s[4] == '/' && s[7] == '/' && std::isdigit((unsigned char)s[0]) && std::isdigit((unsigned char)s[9]);
}
// Online first (by name), then the last login, newest first, then the rest (by name); a filter and a search (the name or
// the title, any case).
inline std::vector<size_t> memberOrder(const std::vector<Member>& m, MemberFilter f, const std::string& search, const std::string& onlineWord)
{
    const std::string q = lower(search);
    std::vector<size_t> out;
    for (size_t i = 0; i < m.size(); ++i)
    {
        const bool online = m[i].status == onlineWord;
        if (f == MemberFilter::Online && !online)
            continue;
        if (f == MemberFilter::Owners && !m[i].owner)
            continue;
        if (!q.empty() && lower(m[i].name).find(q) == std::string::npos && lower(m[i].title).find(q) == std::string::npos)
            continue;
        out.push_back(i);
    }
    const auto rank = [&](size_t i) { return m[i].status == onlineWord ? 0 : isDate(m[i].status) ? 1 : 2; };
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b)
    {
        const int ra = rank(a), rb = rank(b);
        if (ra != rb)
            return ra < rb;
        if (ra == 1 && m[a].status != m[b].status)
            return m[a].status > m[b].status;
        return lower(m[a].name) < lower(m[b].name);
    });
    return out;
}
inline std::string filterLabel(MemberFilter f, size_t n)
{
    switch (f)
    {
        case MemberFilter::All:    return "All";
        case MemberFilter::Online: return "Online " + fmtInt((long long)n);
        case MemberFilter::Owners: return "Owners " + fmtInt((long long)n);
    }
    return "";
}
// Under the name: Owner, then the title.
inline std::string memberSub(const Member& m)
{
    if (m.owner)
        return m.title.empty() ? std::string("Owner") : "Owner " + std::string(kMiddleDot) + " " + m.title;
    return m.title.empty() ? std::string("Member") : m.title;
}
struct Day
{
    int y, m, d;
};
inline long daysFromCivil(int y, int m, int d)
{
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * unsigned(m + (m > 2 ? -3 : 9)) + 2) / 5 + unsigned(d) - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + long(doe) - 719468;
}
// The right column: Online, Today, Yesterday, "3 days ago" within a week, else the date (the year when not this one).
inline std::string memberWhen(const std::string& status, const std::string& onlineWord, const Day& today)
{
    if (status == onlineWord)
        return onlineWord;
    if (!isDate(status))
        return std::string();
    const int y = std::atoi(status.substr(0, 4).c_str()), mo = std::atoi(status.substr(5, 2).c_str()), d = std::atoi(status.substr(8, 2).c_str());
    if (mo < 1 || mo > 12)
        return std::string();
    const long ago = daysFromCivil(today.y, today.m, today.d) - daysFromCivil(y, mo, d);
    if (ago <= 0)
        return "Today";
    if (ago == 1)
        return "Yesterday";
    if (ago < 7)
        return fmtInt(ago) + " days ago";
    static const char* months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    std::string out = std::string(months[mo - 1]) + " " + fmtInt(d);
    if (y != today.y)
        out += ", " + fmtInt(y);
    return out;
}

// A member's menu: the classic members tab's rules (llpanelgrouproles.cpp): eject and ban never yourself and never an
// owner; eject with remove-from-role and eject, or as an owner; ban with remove-from-role and ban access; roles with
// any assign or remove power (the classic Roles tab does the assigning).
enum class MAct
{
    Profile,
    Message,
    AssignRole,
    Eject,
    Ban
};
struct MItem
{
    MAct act;
    bool on = true, groupStart = false, bad = false, accent = false;
};
inline const char* actLabel(MAct a)
{
    switch (a)
    {
        case MAct::Profile:    return "Profile";
        case MAct::Message:    return "Message";
        case MAct::AssignRole: return "Assign role...";
        case MAct::Eject:      return "Eject...";
        case MAct::Ban:        return "Ban...";
    }
    return "";
}
inline std::vector<MItem> memberMenu(bool self, bool targetOwner, bool agentOwner, uint64_t powers)
{
    std::vector<MItem> out = { MItem{ MAct::Profile } };
    if (!self)
        out.push_back(MItem{ MAct::Message });
    bool first = true;
    const auto add = [&](MAct a, bool bad)
    {
        MItem i{ a };
        i.groupStart = first;
        i.bad        = bad;
        first        = false;
        out.push_back(i);
    };
    if (powers & (kAssignMember | kAssignLimited | kRemoveMember))
        add(MAct::AssignRole, false);
    const bool removes = (powers & kRemoveMember) != 0;
    if (!self && !targetOwner && (agentOwner || (removes && (powers & kEject))))
        add(MAct::Eject, true);
    if (!self && !targetOwner && removes && (powers & kBan))
        add(MAct::Ban, true);
    return out;
}

// Eject / Ban asked in the window (classic: EjectGroupMemberWarning / BanGroupMemberWarning): the question, what it
// means, and the destroying answer's word (red, never the default; Cancel is).
struct RemoveWords
{
    std::string title, message, button;
};
inline RemoveWords removeWords(MAct a, const std::string& who, const std::string& group)
{
    const std::string name = who.empty() ? std::string("this member") : who;
    if (a == MAct::Ban)
        return { "Ban " + name + " from " + group + "?", "They leave the group at once and cannot join it again until the ban is lifted.", "Ban" };
    return { "Eject " + name + " from " + group + "?", "They leave the group at once. They can join again if it is open to anyone.", "Eject" };
}

// ---- notices ----
struct Notice
{
    std::string id, subject, from;
    uint32_t    time = 0;
    bool        attachment = false;
};
inline std::vector<size_t> noticeOrder(const std::vector<Notice>& n, const std::string& search)
{
    const std::string q = lower(search);
    std::vector<size_t> out;
    for (size_t i = 0; i < n.size(); ++i)
        if (q.empty() || lower(n[i].subject).find(q) != std::string::npos || lower(n[i].from).find(q) != std::string::npos)
            out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) { return n[a].time > n[b].time; });
    return out;
}
inline bool canRead(uint64_t powers) { return (powers & kNoticesReceive) != 0; }
inline bool canSend(uint64_t powers) { return (powers & kNoticesSend) != 0; }
inline bool sendable(const std::string& subject) { return subject.find_first_not_of(" \t\r\n") != std::string::npos; }
// "today, 6:12 PM", "yesterday", else the date (the controller formats the time and the date).
inline std::string noticeWhen(int daysAgo, const std::string& time, const std::string& date)
{
    if (daysAgo <= 0)
        return "today, " + time;
    if (daysAgo == 1)
        return "yesterday";
    return date;
}

// ---- You in this group: classic's own settings, in its order, applied as they change ----
enum class SettingKind
{
    Title,
    ReceiveNotices,
    ReceiveChat,
    Snooze,
    ShowInProfile,
    TagColour
};
struct Setting
{
    SettingKind kind;
    bool        on = false;
    int         minutes = 0; // Snooze: 0 uses the default snooze time
};
inline const char* settingLabel(SettingKind k)
{
    switch (k)
    {
        case SettingKind::Title:          return "Title";
        case SettingKind::ReceiveNotices: return "Receive notices";
        case SettingKind::ReceiveChat:    return "Receive group chat";
        case SettingKind::Snooze:         return "Snooze chat when closed";
        case SettingKind::ShowInProfile:  return "Show in my profile";
        case SettingKind::TagColour:      return "Name tag color";
    }
    return "";
}
inline std::vector<Setting> settings(const Facts& f, bool colours)
{
    if (!f.member)
        return {};
    std::vector<Setting> out = { { SettingKind::Title, true },
                                 { SettingKind::ReceiveNotices, f.acceptNotices },
                                 { SettingKind::ReceiveChat, f.receiveChat },
                                 { SettingKind::Snooze, f.snoozeOnClose, f.snoozeMinutes },
                                 { SettingKind::ShowInProfile, f.listed } };
    if (colours)
        out.push_back({ SettingKind::TagColour, true });
    return out;
}

// About's facts under the charter: how joining works, the content rating, and (to a member) whether the group
// shows in search (the classic General tab's "Show in search", the group's mShowInList).
struct FactRow
{
    std::string label, value;
};
inline std::vector<FactRow> aboutFacts(const Facts& f, bool inSearch)
{
    std::vector<FactRow> out;
    out.push_back({ "Joining", !f.openEnrollment ? std::string("By invitation")
                                                 : f.fee > 0 ? "Anyone can join, " + JVCurrency::prefix() + fmtInt(f.fee) : std::string("Anyone can join, free") });
    out.push_back({ "Content", f.maturePublish ? "Moderate" : "General" });
    if (f.member)
        out.push_back({ "In search", inSearch ? "Shown" : "Hidden" });
    return out;
}

// The snooze (classic: minutes, unset = the GroupSnoozeTime setting's): its words, and the choices its menu offers
// (0: the default).
inline std::string durationText(int minutes)
{
    if (minutes < 60)
        return std::to_string(minutes) + " min";
    const int h = minutes / 60, m = minutes % 60;
    std::string s = m ? std::to_string(h) + " h" : std::to_string(h) + (h == 1 ? " hour" : " hours");
    if (m)
        s += " " + std::to_string(m) + " min";
    return s;
}
inline std::string snoozeValue(int minutes, int defaultMinutes) { return durationText(minutes > 0 ? minutes : defaultMinutes); }
inline constexpr int kSnoozeChoices[] = { 0, 15, 30, 60, 120, 240 };
inline std::string snoozeChoiceLabel(int minutes, int defaultMinutes)
{
    return minutes > 0 ? durationText(minutes) : "Default (" + durationText(defaultMinutes) + ")";
}
// ---- Roles (board 25c): the roles on the left, the chosen one on the right, saved together ----
// A role as the window holds it: its members by id. Everyone is the role with the null id (everyone is in it); Owners
// the group's owner role.
struct Role
{
    std::string              id, name, title, about;
    uint64_t                 powers   = 0;
    bool                     everyone = false, owner = false;
    std::vector<std::string> members;
    long long                count = -1; // the server's count while its members are not all known (Everyone: the group's); -1 members.size()
};

// What you may change in a role: the classic Roles tab's rules (llpanelgrouproles.cpp): the name never Owners' or
// Everyone's, the about never Everyone's, Owners' abilities and visibility never; adding to a role as the classic
// agentCanAddToRole (an owner anywhere, limited assign to your own roles, assign to any but Owners); removing with the
// remove power; copy with create while there is room, delete never Owners or Everyone.
struct RoleCan
{
    bool name = false, title = false, about = false, visible = false, abilities = false, add = false, remove = false, copy = false, del = false;
};
inline bool canCreateRole(uint64_t powers, size_t roles) { return (powers & kRoleCreate) != 0 && roles < kMaxRoles; }
inline RoleCan roleCan(const Role& r, uint64_t powers, bool agentOwner, bool agentInRole, size_t roles)
{
    const bool props = (powers & kRoleProperties) != 0;
    RoleCan    c;
    c.name      = props && !r.owner && !r.everyone;
    c.title     = props;
    c.about     = props && !r.everyone;
    c.visible   = props && !r.owner;
    c.abilities = !r.owner && (powers & kRoleChangeActions) != 0;
    c.add       = !r.everyone && (agentOwner || ((powers & kAssignLimited) && agentInRole) || ((powers & kAssignMember) && !r.owner));
    c.remove    = !r.everyone && (powers & kRemoveMember) != 0;
    c.copy      = canCreateRole(powers, roles);
    c.del       = !r.owner && !r.everyone && (powers & kRoleDelete) != 0;
    return c;
}
// Whether `member` can be taken out of `r` (its chip's cross): an owner leaves Owners only by themselves.
inline bool removable(const Role& r, const std::string& self, const std::string& member, bool canRemove)
{
    return canRemove && !r.everyone && (!r.owner || member == self);
}

// The classic action sets (role_actions.xml) in the window's groups: the parcel sets as one, notices and chat as one.
inline const char* abilityGroup(const char* set)
{
    static const char* const kMap[][2] = { { "Membership", "Membership" }, { "Roles", "Roles" }, { "Group Identity", "Group identity" },
                                           { "Parcel Management", "Parcels" }, { "Parcel Identity", "Parcels" }, { "Parcel Settings", "Parcels" },
                                           { "Parcel Powers", "Parcels" }, { "Parcel Access", "Parcels" }, { "Parcel Content", "Parcels" },
                                           { "Object Management", "Objects" }, { "Accounting", "Accounting" }, { "Notices", "Notices and chat" },
                                           { "Chat", "Notices and chat" }, { "experience_tools_experience", "Experiences" } };
    for (const auto& m : kMap)
        if (std::strcmp(set, m[0]) == 0)
            return m[1];
    return set;
}
inline std::string abilityGroup(const std::string& set) { return abilityGroup(set.c_str()); }
// An ability's words (board 25c): plain sentence case for the classic actions (role_actions.xml, by name); one the
// list does not know keeps the classic description.
inline std::string abilityLabel(const std::string& action, const std::string& classic)
{
    static const char* const kWords[][2] = {
        { "member invite", "Invite people to this group" },
        { "member eject", "Eject members in only the Everyone role" },
        { "allow ban", "Manage the ban list" },
        { "member options", "Change open enrollment and the joining fee" },
        { "role create", "Create new roles" },
        { "role delete", "Delete roles" },
        { "role properties", "Change role names, titles and descriptions" },
        { "role assign member limited", "Assign members to your own roles" },
        { "role assign member", "Assign members to any role" },
        { "role remove member", "Remove members from roles" },
        { "role change actions", "Give and take abilities in roles" },
        { "group change identity", "Change the charter, insignia and search listing" },
        { "land deed", "Deed and buy land for the group" },
        { "land release", "Abandon land" },
        { "land set sale info", "Set land for sale" },
        { "land divide join", "Subdivide and join parcels" },
        { "land find places", "Show a place in search and set its category" },
        { "land change identity", "Change parcel name, description and content rating" },
        { "land set landing point", "Set the landing point and teleport routing" },
        { "land change media", "Change music and media" },
        { "land edit", "Turn Edit terrain on or off" },
        { "land options", "Change About Land options" },
        { "land change environment", "Change the environment and day cycle" },
        { "land allow edit land", "Always edit terrain" },
        { "land allow fly", "Always fly" },
        { "land allow create", "Always create objects" },
        { "land allow direct teleport", "Ignore the landing point" },
        { "land allow set home", "Set home on group land" },
        { "land allow host event", "Host events on group land" },
        { "land manage allowed", "Manage parcel access lists" },
        { "land manage banned", "Manage parcel ban lists" },
        { "land manage passes", "Change who can buy passes" },
        { "land admin", "Eject and freeze residents on parcels" },
        { "land return group owned", "Return objects owned by the group" },
        { "land return group set", "Return objects set to the group" },
        { "land return non group", "Return objects not set to the group" },
        { "land gardening", "Landscape with Linden plants" },
        { "object deed", "Deed objects to the group" },
        { "object manipulate", "Move, copy and modify group objects" },
        { "object set sale", "Set group objects for sale" },
        { "accounting accountable", "Pay group liabilities and get dividends" },
        { "notices send", "Send notices" },
        { "notices receive", "Get notices and read past ones" },
        { "join group chat", "Join group chat" },
        { "join voice chat", "Join group voice chat" },
        { "moderate group chat", "Moderate group chat" },
    };
    for (const auto& w : kWords)
        if (action == w[0])
            return w[1];
    return classic;
}
// An ability that cannot be turned off while another is on, and why (classic: the ban list keeps eject and remove).
inline std::string abilityLock(uint64_t bit, uint64_t rolePowers)
{
    if ((rolePowers & kBan) && (bit == kEject || bit == kRemoveMember))
        return "Comes with Manage the ban list";
    return std::string();
}
// The role's powers after turning `bit` on or off: the ban list brings eject and remove from roles with it.
inline uint64_t withAbility(uint64_t powers, uint64_t bit, bool on)
{
    if (!on)
        return powers & ~bit;
    powers |= bit;
    if (bit == kBan)
        powers |= kEject | kRemoveMember;
    return powers;
}
// Giving these asks first (classic AssignDangerousActionWarning / AssignDangerousAbilityWarning).
inline bool dangerousAbility(uint64_t bit) { return bit == kAssignMember || bit == kRoleChangeActions; }
inline std::string ofText(int on, int of) { return std::to_string(on) + " of " + std::to_string(of); }
// Giving a dangerous ability asks (classic AssignDangerousActionWarning / AssignDangerousAbilityWarning, plainer).
struct DangerWords
{
    std::string title, message, button;
};
inline DangerWords dangerWords(uint64_t bit, const std::string& ability, const std::string& role)
{
    DangerWords w;
    w.title  = "Give this ability?";
    w.button = "Give it";
    w.message = "Anyone in " + role + " with \xE2\x80\x9C" + ability + "\xE2\x80\x9D can " +
                (bit == kRoleChangeActions ? std::string("give themselves every ability, up to nearly an owner's power.")
                                           : std::string("put themselves and others in roles with more abilities than they have, up to nearly an owner's power."));
    return w;
}

// A role being edited: as the server has it, and now. A new or copied role is a change until it is saved.
struct RoleDraft
{
    Role base, now;
    bool created = false;
};
inline std::vector<std::string> sortedIds(std::vector<std::string> v)
{
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}
inline void memberChanges(const Role& base, const Role& now, std::vector<std::string>& added, std::vector<std::string>& removed)
{
    const std::vector<std::string> a = sortedIds(base.members), b = sortedIds(now.members);
    added.clear();
    removed.clear();
    std::set_difference(b.begin(), b.end(), a.begin(), a.end(), std::back_inserter(added));
    std::set_difference(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(removed));
}
inline bool changed(const RoleDraft& d)
{
    if (d.created)
        return true;
    const Role &a = d.base, &b = d.now;
    return a.name != b.name || a.title != b.title || a.about != b.about || a.powers != b.powers || sortedIds(a.members) != sortedIds(b.members);
}
inline std::string footText(const std::string& role) { return role + " has changes not saved"; }

// "New role", then "New role 2" ...; a copy "Officers copy", then "Officers copy 2" ...
inline std::string freeName(const std::string& base, const std::vector<std::string>& taken)
{
    const auto used = [&](const std::string& n) { return std::find(taken.begin(), taken.end(), n) != taken.end(); };
    if (!used(base))
        return base;
    for (int i = 2;; ++i)
        if (!used(base + " " + std::to_string(i)))
            return base + " " + std::to_string(i);
}
inline std::string newRoleName(const std::vector<std::string>& taken) { return freeName("New role", taken); }
inline std::string copyName(const std::string& name, const std::vector<std::string>& taken) { return freeName(name + " copy", taken); }

// Everyone, Owners, then the rest by name (any case).
inline std::vector<size_t> roleOrder(const std::vector<Role>& r)
{
    std::vector<size_t> o(r.size());
    for (size_t i = 0; i < o.size(); ++i)
        o[i] = i;
    const auto rank = [&](size_t i) { return r[i].everyone ? 0 : r[i].owner ? 1 : 2; };
    std::stable_sort(o.begin(), o.end(), [&](size_t a, size_t b) {
        if (rank(a) != rank(b))
            return rank(a) < rank(b);
        return lower(r[a].name) < lower(r[b].name);
    });
    return o;
}

// ---- the ban list (Roles, Banned) ----
struct Ban
{
    std::string id, name;
    long long   when = 0; // seconds since the epoch
};
// Adding someone to Owners asks (classic AddGroupOwnerWarning): no one can take them out again but themselves.
inline DangerWords ownerWords(const std::string& ownerRole, const std::string& who)
{
    DangerWords w;
    w.title   = "Add " + who + " to " + ownerRole + "?";
    w.message = "No one can take an owner out of " + ownerRole + "; only they can leave it.";
    w.button  = "Add";
    return w;
}
// A ban's day (LLGroupBanData::mBanDate): "Banned Nov 30", with its year when not this one; nothing without a date.
inline std::string banWhen(const Day& d, const Day& today)
{
    static const char* const kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (d.y <= 1970 || d.m < 1 || d.m > 12)
        return std::string();
    std::string s = std::string("Banned ") + kMonths[d.m - 1] + " " + std::to_string(d.d);
    if (d.y != today.y)
        s += ", " + std::to_string(d.y);
    return s;
}
inline bool canBan(uint64_t powers, size_t banned) { return (powers & kBan) != 0 && banned < kMaxBanned; }
inline std::string banCap(size_t banned)
{
    return std::to_string(banned) + " of " + std::to_string(kMaxBanned) + ". Someone banned cannot join and is not invited.";
}
// Newest first; a search by name (any case).
inline std::vector<size_t> banOrder(const std::vector<Ban>& b, const std::string& search)
{
    const std::string     q = lower(search);
    std::vector<size_t>   o;
    for (size_t i = 0; i < b.size(); ++i)
        if (q.empty() || lower(b[i].name).find(q) != std::string::npos)
            o.push_back(i);
    std::stable_sort(o.begin(), o.end(), [&](size_t x, size_t y) { return b[x].when > b[y].when; });
    return o;
}

// ---- Assign role on a member's menu: every role but Everyone, a check where they are in it, dim where you cannot
// change it (adding: roleCan's add; taking out: removable) ----
struct RoleCheck
{
    size_t role = 0;
    bool   on = false, enabled = false;
};
inline std::vector<RoleCheck> assignChecks(const std::vector<Role>& roles, const std::string& member, const std::string& self, uint64_t powers,
                                           bool agentOwner, const std::vector<std::string>& agentRoles)
{
    std::vector<RoleCheck> out;
    for (size_t i : roleOrder(roles))
    {
        const Role& r = roles[i];
        if (r.everyone)
            continue;
        RoleCheck c;
        c.role           = i;
        c.on             = std::find(r.members.begin(), r.members.end(), member) != r.members.end();
        const bool mine  = std::find(agentRoles.begin(), agentRoles.end(), r.id) != agentRoles.end();
        const RoleCan can = roleCan(r, powers, agentOwner, mine, roles.size());
        c.enabled        = c.on ? removable(r, self, member, can.remove) : can.add;
        out.push_back(c);
    }
    return out;
}
// ---- Land (board 25d): the classic Land & L$ tab (llpanelgrouplandmoney.cpp) ----
inline std::string grouped(long long v)
{
    const bool neg = v < 0;
    std::string d = std::to_string(neg ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i)
    {
        if (i && (d.size() - i) % 3 == 0)
            out += ',';
        out += d[i];
    }
    return neg ? "-" + out : out;
}
inline constexpr const char* kSquareMetres = " m\xC2\xB2";
inline constexpr const char* kMinus        = "\xE2\x88\x92"; // U+2212, a figure's minus sign
inline std::string squareMetres(long long v) { return (v < 0 ? std::string(kMinus) + grouped(-v) : grouped(v)) + kSquareMetres; }
// A parcel's area: "billable / actual" where they differ, as the classic list has it.
inline std::string areaText(int billable, int actual)
{
    return billable == actual ? squareMetres(billable) : grouped(billable) + " / " + squareMetres(actual);
}
// Under a parcel's name: its region and the land's type (the classic "(unknown)" means the server gave none).
inline std::string parcelSub(const std::string& region, const std::string& type)
{
    if (type.empty() || type == "(unknown)")
        return region;
    return region + " " + kMiddleDot + " " + type;
}
inline std::string parcelCount(size_t n) { return n == 0 ? std::string() : n == 1 ? std::string("1 parcel") : grouped((long long)n) + " parcels"; }
// The land in use from one PlacesReply's billable areas, the totals block first: alone it carries the figure itself,
// otherwise the parcels after it add up to it (classic processGroupLand).
inline long long landInUse(const std::vector<int>& billable)
{
    if (billable.size() == 1)
        return billable[0];
    long long sum = 0;
    for (size_t i = 1; i < billable.size(); ++i)
        sum += billable[i];
    return sum;
}
struct LandTotals
{
    long long given = 0, inUse = 0, free = 0;
    bool      over  = false;
};
inline LandTotals landTotals(long long given, long long inUse) { return { given, inUse, given - inUse, given < inUse }; }
inline constexpr const char* kOverWords = "The group uses more land than its members give. Give more below, or ask an owner.";

// You give: your contribution, at most what you give now and your free land (classic applyContribution). A bad number
// is refused with the reason; classic quietly put the old one back, this says why and leaves what you typed.
inline long long contributionMax(long long stored, long long freeLeft) { return std::max(0ll, stored + freeLeft); }
inline std::string contributionHint(long long max, long long freeLeft)
{
    return "up to " + squareMetres(max) + (freeLeft > 0 ? ", your free land included" : "");
}
struct Contribution
{
    long long   value   = 0;
    bool        changed = false;
    std::string error;
};
inline Contribution contribution(const std::string& typed, long long stored, long long max)
{
    Contribution c;
    std::string digits;
    for (char ch : typed)
        if (ch != ' ' && ch != ',')
            digits += ch;
    if (digits.empty() || digits.size() > 9 || digits.find_first_not_of("0123456789") != std::string::npos)
    {
        c.error = "Type the m\xC2\xB2 you give: a whole number, 0 or more.";
        return c;
    }
    c.value = std::atoll(digits.c_str());
    if (c.value > max)
    {
        c.error = "You can give up to " + squareMetres(max) + ".";
        return c;
    }
    c.changed = c.value != stored;
    return c;
}

// ---- Group L$: Planning, Details and Sales a week at a time (classic LLGroupMoney*TabEventHandler) ----
enum class Report
{
    Planning,
    Details,
    Sales
};
inline constexpr int kWeekDays  = 7; // SUMMARY_INTERVAL
inline constexpr int kWeeksBack = 8; // SUMMARY_MAX
inline bool canEarlier(Report r, int weeksAgo) { return r != Report::Planning && weeksAgo < kWeeksBack; }
inline bool canLater(Report r, int weeksAgo) { return r != Report::Planning && weeksAgo > 0; }
inline std::string money(long long v) { return v < 0 ? std::string(kMinus) + JVCurrency::prefix() + grouped(-v) : JVCurrency::prefix() + grouped(v); }
inline const char* monthWord(int m)
{
    static const char* const kMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    return m >= 1 && m <= 12 ? kMonths[m - 1] : "";
}
// The server's "2025-11-30"; { 0, 0, 0 } when it is not one.
inline Day parseDay(const std::string& s)
{
    int y = 0, m = 0, d = 0;
    if (s.size() < 10 || std::sscanf(s.c_str(), "%4d-%2d-%2d", &y, &m, &d) != 3 || m < 1 || m > 12 || d < 1 || d > 31)
        return { 0, 0, 0 };
    return { y, m, d };
}
inline std::string dayText(const Day& d, const Day& today)
{
    if (d.y <= 0 || d.m < 1 || d.m > 12)
        return std::string();
    std::string s = std::string(monthWord(d.m)) + " " + std::to_string(d.d);
    if (d.y != today.y)
        s += ", " + std::to_string(d.y);
    return s;
}
inline std::string weekLabel(int weeksAgo, const Day& start, const Day& today)
{
    if (weeksAgo <= 0)
        return "This week";
    const std::string day = dayText(start, today);
    if (!day.empty())
        return "Week of " + day;
    return weeksAgo == 1 ? std::string("Last week") : std::to_string(weeksAgo) + " weeks ago";
}
// One row of a report: a day (Sales), the words, the amount; gap after it, or the total.
struct MoneyLine
{
    std::string day, label, amount;
    bool        gap = false, total = false;
};
// Planning: the balance (this week only, as classic), then the week's credits, debits (negative) and total.
inline std::vector<MoneyLine> planning(bool thisWeek, long long balance, long long credits, long long debits)
{
    std::vector<MoneyLine> v;
    if (thisWeek)
        v.push_back({ "", "Balance", money(balance), true, false });
    v.push_back({ "", "Credits", money(credits), false, false });
    v.push_back({ "", "Debits", money(debits), false, false });
    v.push_back({ "", "Total", money(credits + debits), false, true });
    return v;
}
inline std::string planningNote(const Day& start, const Day& nextStipend, const Day& today)
{
    std::string s;
    const std::string began = dayText(start, today), next = dayText(nextStipend, today);
    if (!began.empty())
        s = "The week began " + began + ".";
    if (!next.empty())
        s += (s.empty() ? "" : " ") + std::string("The next stipend day is ") + next + ".";
    return s;
}
// Details: every credit and debit (classic skips the empty ones), then the total.
inline std::vector<MoneyLine> details(const std::vector<std::pair<std::string, long long>>& entries)
{
    std::vector<MoneyLine> v;
    long long total = 0;
    for (const auto& e : entries)
    {
        total += e.second;
        if (e.second != 0)
            v.push_back({ "", e.first, money(e.second), false, false });
    }
    v.push_back({ "", "Total", money(total), false, true });
    return v;
}
// A sale in words (the classic GroupMoney* verbs; TRANS_* in lltransactiontypes.h).
inline std::string saleText(const std::string& who, int type, const std::string& item)
{
    const char* verb = nullptr;
    switch (type)
    {
        case 5000: verb = "bought"; break;            // TRANS_OBJECT_SALE
        case 5001: return who + " paid the group";    // TRANS_GIFT
        case 5006: verb = "bought a pass to"; break;  // TRANS_LAND_PASS_SALE
        case 5008: verb = "paid into"; break;         // TRANS_PAY_OBJECT
        case 9003: verb = "paid the fee for"; break;  // TRANS_EVENT_FEE
        case 9004: verb = "paid the prize for"; break; // TRANS_EVENT_PRIZE
        default: break;
    }
    if (!verb)
        return item.empty() ? who : who + " " + item;
    return item.empty() ? who + " " + verb : who + " " + verb + " " + item;
}
// A sale's day from the server's time ("2025-12-04 ..." or "Thu Dec  4 10:11:12 2025"); its words as they are otherwise.
inline std::string saleDay(const std::string& time, const Day& today)
{
    const Day iso = parseDay(time);
    if (iso.y)
        return dayText(iso, today);
    char wd[8] = {}, mon[8] = {};
    int d = 0, h = 0, mi = 0, se = 0, y = 0;
    if (std::sscanf(time.c_str(), "%7s %7s %d %d:%d:%d %d", wd, mon, &d, &h, &mi, &se, &y) == 7)
        for (int m = 1; m <= 12; ++m)
            if (std::strcmp(mon, monthWord(m)) == 0)
                return dayText({ y, m, d }, today);
    return time;
}
inline constexpr const char* kNoSales   = "No sales this week.";
inline constexpr const char* kSalesWhy  = "Sales are what residents paid the group: items, passes, fees. Details lists every credit and debit.";
inline constexpr const char* kLandHint  = "Double-click a parcel to see it on the map. Right-click: Show on map, Copy link.";
inline constexpr const char* kNoLand    = "The group owns no land.";

// ---- Experiences (board 25e): the classic Experiences tab, with each one's words and rating ----
inline std::string ratingWord(int maturity)
{
    switch (maturity)
    {
        case 13: return "General";  // SIM_ACCESS_PG
        case 21: return "Moderate"; // SIM_ACCESS_MATURE
        case 42: return "Adult";    // SIM_ACCESS_ADULT
        default: return std::string();
    }
}
inline constexpr const char* kNoExperiences    = "This group has no experiences.";
inline constexpr const char* kNoExperiencesWhy = "A group gets one when an owner makes an experience and gives it to the group.";
inline constexpr const char* kExperiencesHint  = "The experiences this group owns. Click one for its profile. Right-click: Profile, Copy link.";
} // namespace ssgroup
