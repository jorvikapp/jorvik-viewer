// #703 Tests for the Group window's pure rules (indra/newview/ssnewuigrouprules.h; boards 25 and 25b): the chips under
// the name, the actions and the more menu (member, owner, RLVa, not a member), the tabs, the join strip's words, the
// members list (order, filters, search, the when column) and a member's menu (the classic members tab's rules), the
// notices list, and the "You in this group" rows.
#include "ssnewuigrouprules.h"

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
using namespace ssgroup;
template <class I> std::string labels(const std::vector<I>& v)
{
    std::string s;
    for (const I& i : v)
    {
        if (i.groupStart)
            s += "| ";
        s += actLabel(i.act);
        if (i.accent)
            s += "*";
        if (!i.on)
            s += "~";
        if (i.bad)
            s += "!";
        s += ", ";
    }
    return s;
}
std::string joined(const std::vector<std::string>& v)
{
    std::string s;
    for (const std::string& x : v)
        s += x + "; ";
    return s;
}
Facts member()
{
    Facts f;
    f.member = true;
    f.listed = f.acceptNotices = f.receiveChat = true;
    f.openEnrollment = true;
    return f;
}
std::string order(const std::vector<size_t>& v)
{
    std::string s;
    for (size_t i : v)
        s += std::to_string(i);
    return s;
}
} // namespace

int main()
{
    // ---- the chips (board 25: how you relate to it, what kind it is, how joining works) ----
    {
        Facts f = member();
        expect(joined(chips(f, "Cuter Mare")) == "Member · Cuter Mare; General content; Anyone can join; ", "a member: title, rating, joining");
        expect(joined(chips(f, "")) == "Member; General content; Anyone can join; ", "no title: Member");
        f.maturePublish = true;
        f.fee = 50;
        expect(joined(chips(f, "")) == "Member; Moderate content; Costs L$50 to join; ", "moderate, a fee");
        f.openEnrollment = false;
        expect(joined(chips(f, "")) == "Member; Moderate content; Invitation only; ", "closed: invitation only");
        Facts n;
        n.openEnrollment = true;
        n.fee = 50;
        n.maturePublish = true;
        expect(joined(chips(n, "")) == "Moderate content; Costs L$50 to join; ", "not a member: no Member chip");
        expect(std::strcmp(kMiddleDot, "\xC2\xB7") == 0, "the chip's dot is U+00B7");
    }

    // ---- the actions and the more menu ----
    {
        Facts f = member();
        expect(labels(face(f)) == "Chat*, Call, Notices, ", "a member: Chat filled, Call, Notices");
        expect(labels(more(f)) == "Copy group key, Copy link (SLURL), | Activate, Snooze chat..., | Open classic group, | Leave group...!, ",
               "a member's more menu (no Invite without the power)");
        f.powers = kInvite;
        f.active = true;
        expect(labels(more(f)) == "Copy group key, Copy link (SLURL), | Deactivate, Invite someone..., Snooze chat..., | Open classic group, | Leave group...!, ",
               "the active group deactivates; Invite with the power");
        f.canChangeActive = false;
        expect(labels(more(f)) == "Copy group key, Copy link (SLURL), | Deactivate~, Invite someone..., Snooze chat..., | Open classic group, | Leave group...~!, ",
               "RLVa holding the active group: no switching, no leaving it");
        f.active = false;
        expect(labels(more(f)).find("| Activate~, ") != std::string::npos && labels(more(f)).find("Leave group...!, ") != std::string::npos,
               "RLVa: another group cannot be activated, can be left");
        f = member();
        f.canIM = false;
        expect(labels(face(f)) == "Chat*~, Call~, Notices, ", "RLVa @startim: Chat and Call grayed");
        Facts n;
        expect(face(n).empty(), "not a member: no action row (the join strip)");
        expect(labels(more(n)) == "Copy group key, Copy link (SLURL), | Open classic group, ", "not a member's more menu");
    }

    // ---- the join strip ----
    {
        Facts n;
        n.openEnrollment = true;
        expect(joinOffered(n) && joinText(0) == "You're not a member. Joining is free." && joinLabel(0) == "Join",
               "free: Join");
        expect(joinText(50) == "You're not a member. Joining costs L$50." && joinLabel(50) == "Join for L$50", "a fee says it");
        n.canJoin = false;
        expect(!joinOffered(n), "RLVa @setgroup... no joining: no Join");
        n.canJoin = true;
        n.openEnrollment = false;
        expect(!joinOffered(n) && joinText(-1) == "You're not a member. Joining is by invitation.", "closed: no Join, says so");
        expect(!joinOffered(member()), "a member: no strip");
    }

    // ---- the tabs ----
    {
        expect(tabs(true).size() == 6 && tabs(true)[0] == Tab::About && tabs(true)[1] == Tab::Members && tabs(true)[2] == Tab::Roles &&
                   tabs(true)[3] == Tab::Notices && tabs(true)[4] == Tab::Land && tabs(true)[5] == Tab::Experiences,
               "a member: the six, in the board's order");
        expect(tabs(false).size() == 1 && tabs(false)[0] == Tab::About, "not a member: About (classic hides the rest; the server refuses them)");
        expect(std::strcmp(tabLabel(Tab::Experiences), "Experiences") == 0 && std::strcmp(tabLabel(Tab::Members), "Members") == 0, "tab words");
        expect(clampTab(-1) == Tab::About && clampTab(99) == Tab::About && clampTab(3) == Tab::Notices, "a tab index clamps");
    }

    // ---- members: order, filters, search, when ----
    {
        std::vector<Member> m = {
            { "Ada Brightwater", "Member", "2026/11/29", false },
            { "Sky Line", "Founder", "Online", true },
            { "Pixel Sprocket", "Member", "2026/10/14", false },
            { "Lumos Blackwood", "Weather Team", "Online", false },
            { "Moonbeam Dusk", "Cuter Mare", "2026/11/02", false },
            { "Nobody Known", "Member", "unknown", false },
        };
        expect(order(memberOrder(m, MemberFilter::All, "", "Online")) == "310425", "online first (by name), then last on, newest first; unknown last");
        expect(order(memberOrder(m, MemberFilter::Online, "", "Online")) == "31", "Online filter");
        expect(order(memberOrder(m, MemberFilter::Owners, "", "Online")) == "1", "Owners filter");
        expect(order(memberOrder(m, MemberFilter::All, "weather", "Online")) == "3", "search matches the title");
        expect(order(memberOrder(m, MemberFilter::All, "SKY", "Online")) == "1", "search ignores case");
        expect(filterLabel(MemberFilter::Online, 37) == "Online 37" && filterLabel(MemberFilter::All, 9) == "All" && filterLabel(MemberFilter::Owners, 3) == "Owners 3",
               "filter chips carry their count (All does not)");
        expect(memberSub(m[1]) == "Owner · Founder" && memberSub(m[0]) == "Member" && memberSub(Member{ "x", "", "Online", true }) == "Owner",
               "under the name: Owner, then the title");
        const Day today{ 2026, 12, 2 };
        expect(memberWhen("Online", "Online", today) == "Online", "online");
        expect(memberWhen("2026/12/02", "Online", today) == "Today" && memberWhen("2026/12/01", "Online", today) == "Yesterday",
               "today, yesterday");
        expect(memberWhen("2026/11/29", "Online", today) == "3 days ago", "within a week: days ago");
        expect(memberWhen("2026/11/02", "Online", today) == "Nov 2" && memberWhen("2025/10/14", "Online", today) == "Oct 14, 2025",
               "older: the date, the year when not this one");
        expect(memberWhen("unknown", "Online", today) == "" && memberWhen("", "Online", today) == "", "unknown: nothing");
    }

    // ---- a member's menu (llpanelgrouproles.cpp: eject/ban never yourself, never an owner; an owner ejects any non-owner) ----
    {
        expect(labels(memberMenu(false, false, false, 0)) == "Profile, Message, ", "no powers: Profile, Message");
        expect(labels(memberMenu(true, false, true, ~0ull)) == "Profile, | Assign role..., ", "yourself: no Message, no eject or ban");
        expect(labels(memberMenu(false, false, false, kEject | kRemoveMember | kBan | kAssignMember)) ==
                   "Profile, Message, | Assign role..., Eject...!, Ban...!, ",
               "the powers: assign, eject, ban");
        expect(labels(memberMenu(false, false, false, kEject)) == "Profile, Message, ", "eject needs remove-from-role too");
        expect(labels(memberMenu(false, false, false, kBan)) == "Profile, Message, ", "ban needs remove-from-role too");
        expect(labels(memberMenu(false, true, false, kEject | kRemoveMember | kBan)) == "Profile, Message, | Assign role..., ", "an owner cannot be ejected or banned");
        expect(labels(memberMenu(false, false, true, 0)) == "Profile, Message, | Eject...!, ", "an owner ejects a non-owner without the powers");
        expect(labels(memberMenu(false, true, true, ~0ull)) == "Profile, Message, | Assign role..., ", "not even an owner ejects an owner");
        expect(labels(memberMenu(false, false, false, kAssignLimited)) == "Profile, Message, | Assign role..., ", "the limited assign power");
        expect(labels(memberMenu(false, false, false, kRemoveMember)) == "Profile, Message, | Assign role..., ", "remove from role: the roles too");
    }

    // ---- eject / ban: asked in the window, the destroying answer named ----
    {
        const RemoveWords e = removeWords(MAct::Eject, "Ada Brightwater", "Cloudsdale");
        expect(e.title == "Eject Ada Brightwater from Cloudsdale?" && e.button == "Eject" && e.message.find("join again") != std::string::npos,
               "eject: who, from what, the answer says Eject");
        const RemoveWords b = removeWords(MAct::Ban, "", "Cloudsdale");
        expect(b.title == "Ban this member from Cloudsdale?" && b.button == "Ban" && b.message.find("ban is lifted") != std::string::npos,
               "ban: a name not known yet");
    }

    // ---- notices ----
    {
        std::vector<Notice> n = { { "a", "Welcome, new members", "Sky Line", 100, false },
                                  { "b", "Friday sky race!", "Sky Line", 300, true },
                                  { "c", "New weather schedule", "Lumos Blackwood", 200, false } };
        expect(order(noticeOrder(n, "")) == "120", "newest first");
        expect(order(noticeOrder(n, "LUMOS")) == "2" && order(noticeOrder(n, "race")) == "1", "search: subject or sender, any case");
        expect(canRead(kNoticesReceive) && !canRead(0) && canSend(kNoticesSend) && !canSend(kNoticesReceive), "the notice powers");
        expect(!sendable("") && !sendable("   ") && sendable(" Hi "), "a notice needs a subject");
        expect(noticeWhen(0, "6:12 PM", "Nov 20") == "today, 6:12 PM" && noticeWhen(1, "6:12 PM", "Nov 20") == "yesterday" &&
                   noticeWhen(5, "6:12 PM", "Nov 20") == "Nov 20",
               "when: today with the time, yesterday, else the date");
    }

    // ---- You in this group ----
    {
        Facts f = member();
        std::vector<Setting> s = settings(f, true);
        std::string k;
        for (const Setting& x : s)
            k += std::string(settingLabel(x.kind)) + (x.on ? "+" : "-") + ", ";
        expect(k == "Title+, Receive notices+, Receive group chat+, Snooze chat when closed-, Show in my profile+, Name tag color+, ",
               "the rows, in classic's order, the switches as they stand");
        expect(settings(f, false).size() == 5, "no Name tag color while group colors are off");
        expect(settings(Facts{}, true).empty(), "not a member: no rows");
        f.snoozeOnClose = true;
        f.snoozeMinutes = 30;
        expect(settings(f, true)[3].on && settings(f, true)[3].minutes == 30, "snooze on close and its minutes");
    }

    // ---- About's facts ----
    {
        auto text = [](const std::vector<FactRow>& v)
        {
            std::string s;
            for (const FactRow& r : v)
                s += r.label + ": " + r.value + "; ";
            return s;
        };
        Facts f = member();
        expect(text(aboutFacts(f, true)) == "Joining: Anyone can join, free; Content: General; In search: Shown; ", "a member's facts");
        f.fee = 50;
        f.maturePublish = true;
        expect(text(aboutFacts(f, false)) == "Joining: Anyone can join, L$50; Content: Moderate; In search: Hidden; ", "a fee, moderate, hidden");
        f.openEnrollment = false;
        expect(text(aboutFacts(f, true)).rfind("Joining: By invitation; ", 0) == 0, "closed: by invitation");
        Facts n;
        n.openEnrollment = true;
        expect(text(aboutFacts(n, true)) == "Joining: Anyone can join, free; Content: General; ", "not a member: no In search row");
    }

    // ---- the snooze's words and choices ----
    {
        expect(durationText(15) == "15 min" && durationText(60) == "1 hour" && durationText(240) == "4 hours" && durationText(90) == "1 h 30 min",
               "a duration in words");
        expect(snoozeValue(0, 15) == "15 min" && snoozeValue(-1, 15) == "15 min" && snoozeValue(120, 15) == "2 hours", "unset: the default's");
        expect(kSnoozeChoices[0] == 0 && kSnoozeChoices[1] == 15 && kSnoozeChoices[5] == 240, "the choices: the default, then 15 min .. 4 hours");
        expect(snoozeChoiceLabel(0, 15) == "Default (15 min)" && snoozeChoiceLabel(60, 15) == "1 hour", "a choice's words");
    }

    // ---- Roles (board 25c): what you may change in a role, the classic Roles tab's rules ----
    {
        Role everyone; everyone.everyone = true; everyone.name = "Everyone";
        Role owners;   owners.owner = true;      owners.name = "Owners";
        Role officers; officers.id = "o"; officers.name = "Officers";
        const uint64_t all = kRoleProperties | kRoleChangeActions | kRoleCreate | kRoleDelete | kAssignMember | kRemoveMember;
        RoleCan c = roleCan(officers, all, false, false, 4);
        expect(c.name && c.title && c.about && c.visible && c.abilities && c.add && c.remove && c.copy && c.del, "roles: an officer with every role power changes all of a plain role");
        c = roleCan(everyone, all, false, true, 4);
        expect(!c.name && c.title && !c.about && !c.add && !c.remove && !c.del && c.abilities, "roles: Everyone keeps its name, about and members; its title and abilities change");
        c = roleCan(owners, all, false, false, 4);
        expect(!c.name && c.title && !c.visible && !c.abilities && !c.add && !c.del, "roles: Owners keeps its name, its abilities, who is in it (to a non-owner)");
        expect(roleCan(owners, 0, true, true, 4).add, "roles: an owner adds owners");
        expect(!roleCan(officers, kAssignLimited, false, false, 4).add && roleCan(officers, kAssignLimited, false, true, 4).add,
               "roles: limited assign adds only to your own roles");
        c = roleCan(officers, 0, false, false, 4);
        expect(!c.name && !c.title && !c.about && !c.visible && !c.abilities && !c.add && !c.remove && !c.copy && !c.del, "roles: no powers, nothing changes");
        expect(!roleCan(officers, all, false, false, kMaxRoles).copy && !canCreateRole(all, kMaxRoles) && canCreateRole(kRoleCreate, 9),
               "roles: ten roles at most (copy and New role stop there)");
        expect(removable(owners, "me", "me", true) && !removable(owners, "me", "other", true) && removable(officers, "me", "other", true) &&
                   !removable(officers, "me", "other", false),
               "roles: an owner leaves Owners only by themselves; others with the remove power");
    }
    // ---- abilities: the classic action sets in the window's groups; the ban list's two companions ----
    {
        expect(std::string(abilityGroup("Membership")) == "Membership" && std::string(abilityGroup("Parcel Access")) == "Parcels" &&
                   std::string(abilityGroup("Parcel Management")) == "Parcels" && std::string(abilityGroup("Notices")) == "Notices and chat" &&
                   std::string(abilityGroup("Chat")) == "Notices and chat" && std::string(abilityGroup("Group Identity")) == "Group identity" &&
                   std::string(abilityGroup("Object Management")) == "Objects" && std::string(abilityGroup("experience_tools_experience")) == "Experiences" &&
                   std::string(abilityGroup("Something new")) == "Something new",
               "abilities: the classic sets in the window's groups (an unknown one under its own name)");
        expect(abilityLock(kEject, kBan) == "Comes with Manage the ban list" && abilityLock(kRemoveMember, kBan) != "" &&
                   abilityLock(kEject, 0) == "" && abilityLock(kInvite, kBan) == "",
               "abilities: with the ban list, eject and remove from roles stay on");
        expect(withAbility(0, kBan, true) == (kBan | kEject | kRemoveMember) && withAbility(kBan | kEject | kRemoveMember, kBan, false) == (kEject | kRemoveMember) &&
                   withAbility(kInvite, kInvite, false) == 0 && withAbility(0, kInvite, true) == kInvite,
               "abilities: turning the ban list on brings its companions; off leaves them");
        expect(dangerousAbility(kAssignMember) && dangerousAbility(kRoleChangeActions) && !dangerousAbility(kInvite) && !dangerousAbility(kAssignLimited),
               "abilities: giving assign-to-any-role or change-abilities asks first (classic AssignDangerous*)");
        expect(ofText(3, 7) == "3 of 7", "abilities: a group's count");
        expect(abilityLabel("member invite", "Invite People to this Group") == "Invite people to this group" &&
                   abilityLabel("member eject", "x") == "Eject members in only the Everyone role" &&
                   abilityLabel("allow ban", "x") == "Manage the ban list" &&
                   abilityLabel("role assign member limited", "x") == "Assign members to your own roles" &&
                   abilityLabel("something new", "Do Something New") == "Do Something New",
               "abilities: the board's plain words for the classic actions (an unknown one keeps the classic words)");
        expect(banWhen({ 2026, 11, 30 }, { 2026, 12, 5 }) == "Banned Nov 30" && banWhen({ 2025, 6, 3 }, { 2026, 12, 5 }) == "Banned Jun 3, 2025" &&
                   banWhen({ 0, 0, 0 }, { 2026, 12, 5 }) == "",
               "bans: the day, its year when not this one; none when the server sent none");
        const DangerWords dw = dangerWords(kAssignMember, "Assign members to any role", "Officers");
        expect(dw.title == "Give this ability?" && dw.button == "Give it" && dw.message.find("Officers") != std::string::npos &&
                   dw.message.find("Assign members to any role") != std::string::npos && dw.message.find("roles with more abilities") != std::string::npos &&
                   dangerWords(kRoleChangeActions, "x", "y").message.find("every ability") != std::string::npos,
               "abilities: the two dangerous ones ask with the classic warning's meaning");
        const DangerWords ow = ownerWords("Owners", "Ada Brightwater");
        expect(ow.title == "Add Ada Brightwater to Owners?" && ow.button == "Add" && ow.message.find("only they can") != std::string::npos,
               "roles: adding to Owners asks first (classic AddGroupOwnerWarning): no one else can take them out");
    }
    // ---- a role's edits: changed, member changes, names for new and copied roles, the order, the foot ----
    {
        Role a; a.id = "r"; a.name = "Officers"; a.title = "Officer"; a.powers = kInvite; a.members = { "x", "y" };
        RoleDraft d; d.base = a; d.now = a;
        expect(!changed(d), "draft: untouched is unchanged");
        d.now.title = "Sky Marshal";
        expect(changed(d), "draft: a new title is a change");
        d.now = a; d.now.members = { "y", "x" };
        expect(!changed(d), "draft: the same members in another order are no change");
        d.now.members = { "y", "z" };
        std::vector<std::string> add, rem;
        memberChanges(d.base, d.now, add, rem);
        expect(changed(d) && add == std::vector<std::string>{ "z" } && rem == std::vector<std::string>{ "x" }, "draft: who was added and removed");
        RoleDraft n; n.created = true;
        expect(changed(n), "draft: a new role is a change until saved");
        expect(newRoleName({ "Everyone", "Officers" }) == "New role" && newRoleName({ "New role" }) == "New role 2" &&
                   newRoleName({ "New role", "New role 2" }) == "New role 3",
               "names: New role, then numbered");
        expect(copyName("Officers", { "Officers" }) == "Officers copy" && copyName("Officers", { "Officers", "Officers copy" }) == "Officers copy 2",
               "names: a copy");
        std::vector<Role> rs(4);
        rs[0].name = "Weather Team"; rs[1].name = "Owners"; rs[1].owner = true; rs[2].name = "Everyone"; rs[2].everyone = true; rs[3].name = "DJs";
        const std::vector<size_t> o = roleOrder(rs);
        expect(o == std::vector<size_t>{ 2, 1, 3, 0 }, "order: Everyone, Owners, then by name");
        expect(footText("Officers") == "Officers has changes not saved", "foot: what is not saved");
    }
    // ---- the ban list ----
    {
        expect(canBan(kBan, 3) && !canBan(kBan, kMaxBanned) && !canBan(0, 0), "bans: with ban access, 500 at most");
        expect(banCap(3) == "3 of 500. Someone banned cannot join and is not invited.", "bans: the count and what it means");
        std::vector<Ban> b = { { "1", "Static Spark", 100 }, { "2", "Grumble Cloud", 300 }, { "3", "Hailstone", 50 } };
        expect(banOrder(b, "") == std::vector<size_t>{ 1, 0, 2 } && banOrder(b, "hail") == std::vector<size_t>{ 2 }, "bans: newest first, a search by name");
    }
    // ---- Assign role on a member's menu: the roles as checks ----
    {
        std::vector<Role> rs(3);
        rs[0].everyone = true; rs[0].name = "Everyone";
        rs[1].id = "o"; rs[1].owner = true; rs[1].name = "Owners";
        rs[2].id = "d"; rs[2].name = "DJs"; rs[2].members = { "m" };
        const std::vector<RoleCheck> chk = assignChecks(rs, "m", "me", kAssignMember | kRemoveMember, false, { "d" });
        expect(chk.size() == 2 && chk[0].role == 1 && !chk[0].on && !chk[0].enabled && chk[1].role == 2 && chk[1].on && chk[1].enabled,
               "assign: every role but Everyone, a check where they are in it, dim where you cannot change it");
    }

    // ---- Land (board 25d): the parcels, the totals, what you give ----
    {
        expect(grouped(4096) == "4,096" && grouped(-1150) == "-1,150" && grouped(12) == "12" && grouped(1234567) == "1,234,567" &&
                   grouped(0) == "0" && grouped(100000) == "100,000",
               "land: thousands grouped");
        expect(areaText(4096, 4096) == "4,096 m\xC2\xB2" && areaText(2048, 4096) == "2,048 / 4,096 m\xC2\xB2",
               "land: the area, billable / actual where they differ (classic)");
        expect(parcelSub("Cloudsdale", "Mainland") == "Cloudsdale \xC2\xB7 Mainland" && parcelSub("Cloudsdale", "") == "Cloudsdale" &&
                   parcelSub("Cloudsdale", "(unknown)") == "Cloudsdale",
               "land: the region and the land's type; no type when the server gave none");
        expect(parcelCount(1) == "1 parcel" && parcelCount(3) == "3 parcels" && parcelCount(0).empty(), "land: the count beside Land");
        expect(landInUse({ 4096 }) == 4096 && landInUse({ 0, 2048, 1024 }) == 3072 && landInUse({}) == 0,
               "land: in use sums the parcels' billable area; a totals block alone carries it (classic processGroupLand)");
        const LandTotals ok = landTotals(8192, 7168);
        expect(ok.given == 8192 && ok.inUse == 7168 && ok.free == 1024 && !ok.over, "land: what is still free");
        const LandTotals over = landTotals(2048, 4096);
        expect(over.free == -2048 && over.over, "land: more in use than given is over");
        expect(squareMetres(-2048) == "\xE2\x88\x92" "2,048 m\xC2\xB2" && squareMetres(1024) == "1,024 m\xC2\xB2", "land: a negative figure with a minus sign");
        expect(std::string(kOverWords) == "The group uses more land than its members give. Give more below, or ask an owner.", "land: the over line");
    }
    {
        expect(contributionMax(2048, 2048) == 4096 && contributionMax(512, 0) == 512 && contributionMax(512, -1024) == 0,
               "you give: at most what you give now and your free land (classic), never below nothing");
        expect(contributionHint(4096, 2048) == "up to 4,096 m\xC2\xB2, your free land included" && contributionHint(1024, 0) == "up to 1,024 m\xC2\xB2",
               "you give: the hint");
        Contribution c = contribution("2048", 1024, 4096);
        expect(c.error.empty() && c.value == 2048 && c.changed, "you give: a number within the limit is sent");
        c = contribution(" 2,048 ", 1024, 4096);
        expect(c.error.empty() && c.value == 2048, "you give: spaces and a thousands comma read as the number");
        c = contribution("1024", 1024, 4096);
        expect(c.error.empty() && !c.changed, "you give: the same number sends nothing");
        for (const char* bad : { "", "abc", "-5", "12.5", "99999999999" })
        {
            c = contribution(bad, 1024, 4096);
            expect(c.error == "Type the m\xC2\xB2 you give: a whole number, 0 or more." && !c.changed, "you give: not a whole number is refused, said why");
        }
        c = contribution("5000", 1024, 4096);
        expect(c.error == "You can give up to 4,096 m\xC2\xB2." && !c.changed, "you give: over the limit is refused, not lowered for you");
    }
    // ---- Group L$: the three reports a week at a time ----
    {
        expect(money(12480) == "L$12,480" && money(-1150) == "\xE2\x88\x92L$1,150" && money(0) == "L$0", "money: L$, the minus sign");
        const Day today{ 2025, 12, 6 };
        const Day d = parseDay("2025-11-30");
        expect(d.y == 2025 && d.m == 11 && d.d == 30 && parseDay("nope").y == 0 && parseDay("2025-13-01").y == 0, "money: the server's dates");
        expect(dayText(d, today) == "Nov 30" && dayText({ 2024, 11, 30 }, today) == "Nov 30, 2024" && dayText({ 0, 0, 0 }, today).empty(),
               "money: a day, its year when not this one");
        expect(weekLabel(0, d, today) == "This week" && weekLabel(1, { 2025, 11, 23 }, today) == "Week of Nov 23" &&
                   weekLabel(2, { 0, 0, 0 }, today) == "2 weeks ago",
               "money: the week");
        expect(!canEarlier(Report::Planning, 0) && !canLater(Report::Planning, 0), "money: Planning is this week only (classic sends 0)");
        expect(canEarlier(Report::Details, 0) && canEarlier(Report::Sales, 7) && !canEarlier(Report::Details, kWeeksBack), "money: eight weeks back at most");
        expect(!canLater(Report::Sales, 0) && canLater(Report::Sales, 1), "money: not past this week");
        const std::vector<MoneyLine> p = planning(true, 12480, 3200, -1150);
        expect(p.size() == 4 && p[0].label == "Balance" && p[0].amount == "L$12,480" && p[0].gap && p[1].label == "Credits" &&
                   p[2].label == "Debits" && p[2].amount == "\xE2\x88\x92L$1,150" && p[3].label == "Total" && p[3].amount == "L$2,050" && p[3].total,
               "money: Planning is the balance, then the week's credits, debits and total");
        expect(planning(false, 12480, 3200, -1150).size() == 3, "money: the balance only for this week (classic)");
        expect(planningNote({ 2025, 11, 30 }, { 2025, 12, 7 }, today) == "The week began Nov 30. The next stipend day is Dec 7." &&
                   planningNote({ 2025, 11, 30 }, { 0, 0, 0 }, today) == "The week began Nov 30.",
               "money: the week and the stipend day");
        const std::vector<MoneyLine> dl = details({ { "Land fee", -500 }, { "Nothing", 0 }, { "Sales", 3200 } });
        expect(dl.size() == 3 && dl[0].label == "Land fee" && dl[1].label == "Sales" && dl[2].label == "Total" && dl[2].amount == "L$2,700" && dl[2].total,
               "money: Details lists every credit and debit but the empty ones, then the total");
        expect(saleText("Ada Brightwater", 5000, "Race HUD") == "Ada Brightwater bought Race HUD" &&
                   saleText("Lumos", 5008, "Donation Jar") == "Lumos paid into Donation Jar" &&
                   saleText("Static Spark", 5006, "Practice Track") == "Static Spark bought a pass to Practice Track" &&
                   saleText("Hailstone", 9003, "Friday Sky Race") == "Hailstone paid the fee for Friday Sky Race" &&
                   saleText("Hailstone", 9004, "Friday Sky Race") == "Hailstone paid the prize for Friday Sky Race" &&
                   saleText("Ada", 5001, "") == "Ada paid the group" && saleText("Ada", 1234, "Thing") == "Ada Thing",
               "money: a sale in words (classic GroupMoney* verbs)");
        expect(saleDay("2025-12-04 10:11:12", today) == "Dec 4" && saleDay("Thu Dec  4 10:11:12 2025", today) == "Dec 4" &&
                   saleDay("Thu Dec  4 10:11:12 2024", today) == "Dec 4, 2024" && saleDay("soon", today) == "soon",
               "money: a sale's day, else the server's words");
    }
    // ---- Experiences (board 25e) ----
    {
        expect(ratingWord(13) == "General" && ratingWord(21) == "Moderate" && ratingWord(42) == "Adult" && ratingWord(0).empty(),
               "experiences: the rating (SIM_ACCESS_*)");
        expect(std::string(kNoExperiences) == "This group has no experiences." &&
                   std::string(kNoExperiencesWhy) == "A group gets one when an owner makes an experience and gives it to the group.",
               "experiences: none, and why");
    }

    if (gFailures)
        return 1;
    std::printf("ok\n");
    return 0;
}
