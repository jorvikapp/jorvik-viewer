// #703 Tests for About this place's pure rules (indra/newview/ssnewuilandrules.h; boards 27, 27b, 27c, 27d): the top (the
// line under the name, the owner line, the chips), the actions and the more menu (a visitor, a buyer, the owner, the
// region's owner), the tabs and where the top shows, About (the facts, the sale in words, deeding, the search listing,
// the rating's box, the estate's rules), Permissions (the choices' flags, the switches' locks, what a visitor reads),
// Access (the switches and their classic locks, the passes' numbers, the landing point, the lists' times) and Objects (the
// land impact, the rows, the owners' days, auto return's minutes).
#include "ssnewuilandrules.h"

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
using namespace ssland;
std::string labels(const std::vector<Item>& v)
{
    std::string s;
    for (const Item& i : v)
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
std::string cans(const std::vector<Can>& v)
{
    std::string s;
    for (const Can& c : v)
        s += (c.yes ? "+" : "-") + c.text + "; ";
    return s;
}
// A visitor's view of a resident's parcel on a Moderate region (board 27).
Place visitor()
{
    Place p;
    p.loaded    = true;
    p.name      = "Driftwood Cove";
    p.region    = "Cloudsdale";
    p.type      = "Mainland";
    p.rating    = Rating::Moderate;
    p.area      = 4096;
    p.ownerName = "Ada Brightwater";
    p.groupName = "Sky Racers";
    p.hasGroup  = true;
    p.claimed   = "Mar 3, 2024";
    p.traffic   = "1,204";
    p.here      = true;
    p.canListObjects = true;
    return p;
}
// The owner's view (board 27b): every power.
Place owner()
{
    Place p     = visitor();
    p.yours     = true;
    p.ownerName.clear();
    p.inGroup   = true;
    p.canIdentity = p.canSetGroup = p.canFind = p.canOptions = p.canLanding = true;
    p.canSell   = p.canRelease = true;
    p.deedEnabled = true;
    return p;
}
} // namespace

int main()
{
    // ---- the tip cards (owner, 2026-12-14): every switch and choice says what it does ----
    {
        Place p = owner();
        p.accessOverride = true;
        p.anyone = false;
        std::vector<std::string> labels{ "Teleports land", "Landing point" };
        for (const auto& s : permissionChoices(p)) labels.push_back(s.label);
        for (const auto& s : permissionSwitches(p)) labels.push_back(s.second.label);
        for (const auto& s : accessSwitches(p)) labels.push_back(s.second.label);
        for (const auto& s : soundSwitches(p)) labels.push_back(s.second.label);
        for (const auto& s : voiceSwitches(p)) labels.push_back(s.second.label);
        for (const auto& s : mediaSwitches(p)) labels.push_back(s.second.label);
        labels.push_back(deedSwitch(p).label);
        labels.push_back(contributeSwitch(p).label);
        labels.push_back(listedSwitch(p).label);
        labels.push_back(matureSwitch(p).label);
        for (const std::string& l : labels)
            expect(!tipFor(l).empty(), ("a tip for " + l).c_str());
        expect(tipFor("Bring objects in").find("Build") != std::string::npos, "Bring objects in says how it differs from Build");
        expect(tipFor("Members of Anyone's Group").find("group") != std::string::npos, "the group's row, whatever its name");
        expect(tipFor("Something else").empty(), "no tip for what has none");
    }
    // ---- the top ----
    {
        expect(thousands(0) == "0" && thousands(999) == "999" && thousands(1204) == "1,204" && thousands(-1234567) == "-1,234,567",
               "words: thousands");
        expect(area(4096) == "4,096 m\xC2\xB2" && money(12000) == "L$12,000", "words: area, money");
        expect(dateWords(2024, 3, 3) == "Mar 3, 2024" && dateWords(2024, 13, 1).empty() && dateWords(0, 1, 1).empty(), "words: a date");
        const Place v = visitor();
        expect(subLine(v) == "Cloudsdale \xC2\xB7 Mainland \xC2\xB7 4,096 m\xC2\xB2", "top: region, type, area");
        OwnerLine o = ownerLine(v);
        expect(o.pre == "Owned by " && o.who == "Ada Brightwater" && o.group.empty() && o.post.empty(), "top: the owner's link (a visitor's group is a fact)");
        expect(ownerLine(owner()).group == "Sky Racers", "top: the group's link for the one who may change it");
        Place g = v;
        g.groupOwned = true;
        o = ownerLine(g);
        expect(o.pre == "Owned by the group " && o.who == "Sky Racers" && o.group.empty(), "top: a group's land names the group once");
        Place pub = v;
        pub.isPublic = true;
        pub.hasGroup = false;
        expect(ownerLine(pub).pre == "Not owned: public land" && ownerLine(pub).who.empty(), "top: public land");
        expect(ownerLine(owner()).pre == "Owned by you" && ownerLine(owner()).who.empty(), "top: yours");
        Place pend = v;
        pend.leasePending = true;
        expect(ownerLine(pend).post == " (sale pending)", "top: a sale pending");
        Place loading = v;
        loading.ownerName.clear();
        expect(ownerLine(loading).who == "Loading...", "top: a name still loading");
        std::vector<Chip> c = chips(v);
        expect(c.size() == 1 && c[0].label == "Moderate" && !c[0].me, "chips: the rating only");
        Place sale = v;
        sale.forSale = true;
        sale.price   = 12000;
        sale.canBuy  = true;
        c = chips(sale);
        expect(c.size() == 2 && c[1].label == "For sale: L$12,000" && c[1].me, "chips: for sale to you is filled");
        sale.canBuy = false;
        expect(!chips(sale)[1].me, "chips: for sale to someone else is not");
        c = chips(owner());
        expect(c.size() == 3 && c[1].label == "Yours" && c[1].me && c[2].label == "Not for sale", "chips: Yours, Not for sale to its seller");
    }
    // ---- the actions and the more menu ----
    {
        Place v = visitor();
        expect(labels(face(v)) == "Landmark, Show on map, ", "actions: a visitor where they stand");
        v.here = false;
        const std::vector<Item> f = face(v);
        expect(labels(f) == "Landmark~, Show on map, " && f[0].why == "A landmark is made where you stand: go there first",
               "actions: Landmark greyed elsewhere, said why");
        v.here            = true;
        v.canShowLocation = false;
        expect(face(v)[0].why == "Your restrictions keep your location hidden", "actions: Landmark greyed under @showloc");
        Place buy = visitor();
        buy.forSale = buy.canBuy = true;
        buy.passSold = true;
        expect(labels(face(buy)) == "Buy land\xE2\x80\xA6*, Buy pass\xE2\x80\xA6, Landmark, Show on map, ", "actions: Buy land filled, Buy pass");
        expect(labels(face(owner())) == "Sell land\xE2\x80\xA6, Landmark, Show on map, ", "actions: the owner sells");
        Place selling = owner();
        selling.forSale = true;
        expect(labels(face(selling)).rfind("Stop selling, ", 0) == 0, "actions: Stop selling while for sale");
        expect(face(Place{}).empty(), "actions: none before the parcel came");
        expect(labels(more(visitor())) == "Buy for the group\xE2\x80\xA6~, | Script use, List objects, | Open classic About Land, ",
               "more: a visitor");
        expect(labels(more(owner())) == "Buy for the group\xE2\x80\xA6~, | Deed to the group\xE2\x80\xA6~, Script use, List objects, | Open classic About Land, | "
                                         "Abandon land\xE2\x80\xA6!, ",
               "more: the owner, Abandon last and red");
        Place deed = owner();
        deed.canDeed = true;
        expect(more(deed)[1].on && more(deed)[1].why.empty(), "more: Deed when classic allows it");
        Place ro = visitor();
        ro.regionOwner = ro.canReclaim = ro.canRelease = true;
        expect(labels(more(ro)).find("Reclaim land\xE2\x80\xA6!") != std::string::npos && labels(more(ro)).find("Abandon") == std::string::npos,
               "more: the region's owner reclaims instead");
        Place far = visitor();
        far.canListObjects = false;
        expect(!more(far)[2].on && more(far)[2].why == "Only for a parcel in the region you are in", "more: List objects only in your region");
    }
    // ---- the tabs ----
    {
        expect(std::string(tabLabel(Tab::Media)) == "Sound & media" && kTabs == 6 && clampTab(9) == Tab::About && clampTab(5) == Tab::Environment,
               "tabs: six, Sound & media");
        const Place v = visitor(), o = owner();
        expect(showHead(v, Tab::About) && showHead(o, Tab::About), "tabs: the top always on About");
        expect(showHead(v, Tab::Permissions) && !showHead(o, Tab::Permissions), "tabs: the owner's Permissions keeps its room (27b)");
        expect(showHead(v, Tab::Access) && !showHead(o, Tab::Access), "tabs: so does the owner's Access");
    }
    // ---- About ----
    {
        Place v = visitor();
        std::vector<Fact> f = aboutFacts(v, false);
        expect(f.size() == 3 && f[0].label == "Group" && f[0].value == "Sky Racers" && f[0].link && f[1].value == "Mar 3, 2024" &&
                   f[2].label == "Traffic" && f[2].value == "1,204",
               "about: a visitor's facts");
        expect(aboutFacts(owner(), true).size() == 2, "about: the editor's group has its own row");
        v.forSale = true;
        v.price   = 12000;
        v.withObjects = true;
        expect(saleWords(v) == "L$12,000 (L$2.93 per m\xC2\xB2) to anyone, objects included", "about: the sale in words");
        v.buyer       = "you";
        v.withObjects = false;
        expect(saleWords(v) == "L$12,000 (L$2.93 per m\xC2\xB2) to you, objects not included", "about: sold to one buyer");
        expect(aboutFacts(v, false).back().label == "For sale", "about: the sale is a fact");
        // deeding
        Place o = owner();
        Switch d = deedSwitch(o);
        expect(d.enabled && d.note.empty() && !contributeSwitch(o).enabled && contributeSwitch(o).note == "allow deeding first",
               "about: the owner may allow deeding, the credit follows it");
        o.allowDeed = true;
        expect(contributeSwitch(o).enabled, "about: the credit once deeding is allowed");
        Place nog = owner();
        nog.deedEnabled = false;
        nog.hasGroup    = false;
        expect(!deedSwitch(nog).enabled && deedSwitch(nog).note == "set a group first", "about: deeding needs a group");
        expect(deedSwitch(visitor()).note == "only the owner", "about: deeding is the owner's");
        // the search listing
        Switch s = listedSwitch(owner());
        expect(s.enabled && s.note == "L$30 a week", "search: the fee");
        Place small = owner();
        small.area = 64;
        expect(!listedSwitch(small).enabled && listedSwitch(small).note == "only parcels of 128 m\xC2\xB2 or more" && !categoryEnabled(small),
               "search: small parcels may not list");
        small.listed = true;
        expect(listedSwitch(small).enabled, "search: a small parcel listed may be taken off");
        Place blocked = owner();
        blocked.canFind       = false;
        blocked.searchBlocked = true;
        expect(!listedSwitch(blocked).enabled && listedSwitch(blocked).note == "the estate keeps parcels out of search", "search: the estate blocks it");
        expect(listedSwitch(visitor()).note == "only the owner or the group's officers", "search: a visitor");
        expect(categoryLabel(0) == "None" && categoryLabel(11) == "Shopping" && categoryLabel(14) == "Rental" && categoryLabel(2) == "Adult" &&
                   categories().size() == 13 && categories().front().id == 0,
               "search: the categories");
        // the rating's box
        Place pg = owner();
        pg.rating = Rating::General;
        expect(!matureSwitch(pg).shown, "rating: none on a General region");
        Place pgOnly = owner();
        pgOnly.pgOnly = true;
        expect(!matureSwitch(pgOnly).shown, "rating: none for a General-only resident");
        expect(matureSwitch(owner()).shown && matureSwitch(owner()).enabled && matureSwitch(owner()).label == "Moderate content", "rating: Moderate");
        Place adult = owner();
        adult.rating = Rating::Adult;
        const Switch a = matureSwitch(adult);
        expect(a.label == "Adult content" && a.on && !a.enabled && a.note == "an Adult region", "rating: locked on in an Adult region");
        // the estate's rules
        Place e = visitor();
        expect(covenantText(e) == "Loading..." && estateFacts(e)[0].value == "Loading...", "estate: loading");
        e.covenantCame = true;
        e.covenantNone = true;
        e.estate       = "Mainland";
        expect(covenantText(e) == kNoCovenant, "estate: no rules");
        e.covenantNone = false;
        e.covenant     = "No skyboxes below 300 m.";
        e.estateOwner  = "Lumos";
        e.resell       = false;
        const std::vector<Fact> ef = estateFacts(e);
        expect(covenantText(e) == "No skyboxes below 300 m." && ef.size() == 4 && ef[0].value == "Mainland, by Lumos" &&
                   ef[1].value == "Cloudsdale \xC2\xB7 Mainland \xC2\xB7 Moderate" && ef[2].value == "Land here may not be resold" &&
                   ef[3].value == "Parcels may be joined or subdivided",
               "estate: the rules and the region's facts");
    }
    // ---- Permissions ----
    {
        bool everyone = true, group = true;
        flagsOf(Who::Nobody, everyone, group);
        expect(!everyone && !group, "choice: Nobody sends both off");
        flagsOf(Who::Group, everyone, group);
        expect(!everyone && group, "choice: Group");
        flagsOf(Who::Everyone, everyone, group);
        expect(everyone && group, "choice: Everyone sends the group on too (classic)");
        expect(whoOf(true, false) == Who::Everyone && whoOf(false, true) == Who::Group && whoOf(false, false) == Who::Nobody, "choice: read back");
        const std::vector<Choice> c = permissionChoices(owner());
        expect(c.size() == 3 && c[0].label == "Build" && c[1].label == "Bring objects in" && c[2].label == "Run scripts" && c[0].enabled,
               "choice: the three rows");
        expect(!permissionChoices(visitor())[0].enabled, "choice: locked for a visitor");
        Place o = owner();
        o.pushByRegion = true;
        auto sw = permissionSwitches(o);
        expect(sw.size() == 4 && sw[1].second.label == "Be pushed" && !sw[1].second.enabled && sw[1].second.note == "no pushing, set by the estate",
               "switch: pushing locked by the estate");
        o.limitData = false;
        sw = permissionSwitches(o);
        expect(!sw[3].second.enabled && sw[3].second.note == "this region does not support it", "switch: see others needs the region's support");
        // what a visitor reads
        Place v = visitor();
        v.build = Who::Group;
        v.drop  = Who::Everyone;
        v.scripts = Who::Nobody;
        v.fly   = false;
        expect(cans(visitorCan(v)) == "+See and chat with people on other parcels; +Bring objects in; +Push others; -Fly: no flying here; "
                                      "-Build: only the group may; -Run scripts: only the owner\xE2\x80\x99s scripts run; -Be hurt: no, this place is safe; ",
               "visitor: yes first, then no");
        v.inGroup = true;
        expect(cans(visitorCan(v)).find("+Build: yes, as one of the group") != std::string::npos, "visitor: a member of the group may");
        v.pushRestricted = true;
        expect(cans(visitorCan(v)).find("-Push others: no pushing here") != std::string::npos, "visitor: no pushing");
        Place t = visitor();
        expect(teleportWords(t) == "Teleports land at the landing point (none is set: anywhere)." , "teleport: no point set");
        t.hasLandingPoint = true;
        expect(teleportWords(t) == "Teleports land at the landing point.", "teleport: the point");
        t.landing = Landing::Blocked;
        expect(teleportWords(t) == "Teleports into this place are blocked.", "teleport: blocked");
        t.landing = Landing::Anywhere;
        expect(teleportWords(t) == "Teleports land anywhere." && std::string(landingLabel(Landing::Point)) == "At the landing point", "teleport: anywhere");
    }

    // ---- Access (board 27c) ----
    {
        expect(initials("Ada Brightwater") == "AB" && initials("Sky") == "S" && initials("  lumos   black wood") == "LB" && initials("") == "?",
               "lists: initials");
        Place o = owner();
        o.canAllow = o.canBan = true;
        o.anyone   = false;
        o.groupKnown = true;
        o.groupAccess = true;
        o.passes = true;
        auto sw = accessSwitches(o);
        expect(sw.size() == 3 && sw[0].second.label == "Anyone may visit" && !sw[0].second.on && sw[1].first == AccessKind::Group &&
                   sw[1].second.label == "Members of Sky Racers may visit" && sw[1].second.on && sw[1].second.enabled &&
                   sw[2].first == AccessKind::Passes && sw[2].second.on,
               "access: limited, the group and passes");
        expect(passesEditable(o), "access: the passes' fields");
        o.anyone = true;
        sw = accessSwitches(o);
        expect(sw.size() == 4 && sw[1].first == AccessKind::Payment && sw[2].first == AccessKind::Age && sw[3].first == AccessKind::Group &&
                   !sw[3].second.enabled && sw[3].second.note == "only with one of the limits above" && !passesEditable(o),
               "access: anyone, the two limits, the group only with one limit (classic)");
        o.denyAge = true;
        expect(accessSwitches(o)[3].second.enabled, "access: one limit lets the group in");
        o.anonByEstate = true;
        sw = accessSwitches(o);
        expect(sw[1].second.on && !sw[1].second.enabled && sw[1].second.note == "set by the estate" && !sw[3].second.enabled,
               "access: the estate's limit is locked on");
        Place noOverride = owner();
        noOverride.accessOverride = false;
        noOverride.anyone = false;
        sw = accessSwitches(noOverride);
        expect(sw[0].second.on && sw[0].second.note == "set by the estate" && !sw[0].second.enabled, "access: the estate keeps it open");
        expect(allowedNote(noOverride) == "set by the estate" && allowedNote(owner()).empty(),
               "Always allowed: why there is no Add (the estate keeps access, as the classic Add greyed)");
        Place unknown = owner();
        unknown.canAllow = true;
        unknown.anyone = false;
        unknown.groupKnown = false;
        expect(!accessSwitches(unknown)[1].second.enabled, "access: the group waits for its name (classic)");
        // the passes' numbers: said, never corrected
        expect(passPrice("10").ok && passPrice("10").value == 10 && passPrice(" 500 ").ok, "passes: a price");
        for (const char* bad : { "", "0", "501", "abc", "1.5", "-3" })
            expect(!passPrice(bad).ok && passPrice(bad).error == "Type a pass price from L$1 to L$500.", "passes: a price refused");
        expect(passHours("1").ok && passHours("0.25").ok && passHours("24").ok, "passes: hours");
        for (const char* bad : { "0", "24.5", "x", "" })
            expect(!passHours(bad).ok && passHours(bad).error == "Type the hours a pass lasts, from 0.01 to 24.", "passes: hours refused");
        expect(hoursText(1.f) == "1" && hoursText(1.5f) == "1.5" && hoursText(0.25f) == "0.25", "passes: hours shown");
        // the landing point
        Place l = owner();
        expect(landingPointWords(l) == "None set", "landing: none");
        l.hasLandingPoint = true;
        l.lx = 128; l.ly = 64; l.lz = 23; l.facing = 0;
        expect(landingPointWords(l) == "128, 64, 23, facing north", "landing: the point and its facing");
        expect(std::string(compass(90)) == "east" && std::string(compass(225)) == "south-west" && std::string(compass(350)) == "north" &&
                   std::string(compass(-90)) == "west",
               "landing: compass words");
        // the lists
        expect(countOf(2, 300) == "2 of 300", "lists: count");
        expect(entryWhen(0, 1000, false).empty() && entryWhen(0, 1000, true) == "Always", "lists: for ever");
        expect(entryWhen(1000 + 6 * 3600 + 5, 1000, true) == "6 hours left" && entryWhen(1000 + 3700, 1000, false) == "1 hour left" &&
                   entryWhen(1000 + 2400, 1000, false) == "40 min. left" && entryWhen(1000 + 70, 1000, false) == "1 min. left" &&
                   entryWhen(1000 + 30, 1000, false) == "30 sec. left" && entryWhen(500, 1000, false) == "0 sec. left",
               "lists: time left (classic's steps)");
        expect(experiencesCount(1, 1) == "1 allowed, 1 blocked" && experiencesCount(0, 0).empty(), "lists: experiences");
        expect(editsTab(o, Tab::Access) && !editsTab(visitor(), Tab::Access), "access: whose tab");
    }
    // ---- Objects (board 27c) ----
    {
        Place o = owner();
        o.total = 1270; o.max = 2048; o.regionTotal = 12400; o.regionMax = 20000;
        o.owned = 910; o.groupObjects = 310; o.others = 50; o.selected = 2;
        o.canReturnOwned = o.canReturnGroup = o.canReturnOther = true;
        std::vector<Fact> f = impactFacts(o);
        expect(f.size() == 2 && f[0].value == "1,270 of 2,048" && f[1].value == "12,400 of 20,000, 7,600 free", "objects: the impact");
        expect(impactShare(o) > 0.62f && impactShare(o) < 0.63f, "objects: the bar");
        o.regionTotal = 20400;
        o.bonus = 1.5f;
        f = impactFacts(o);
        expect(f[1].value == "20,400 of 20,000, 400 will be deleted" && f.size() == 3 && f[2].value == "1.50\xC3\x97", "objects: over, and the bonus");
        std::vector<ObjectRow> r = objectRows(o);
        expect(r.size() == 3 && r[0].label == "Yours" && r[0].count == 910 && r[0].can && r[1].label == "Set to the group" && r[2].label == "Others\xE2\x80\x99",
               "objects: the rows");
        o.canReturnOther = false;
        o.groupObjects = 0;
        r = objectRows(o);
        expect(!r[1].can && !r[2].can, "objects: none to return, or no power");
        Place g = visitor();
        g.groupOwned = true;
        expect(objectRows(g)[0].label == "The group's" && objectRows(visitor())[0].label == "The owner's", "objects: whose");
        expect(!editsTab(visitor(), Tab::Objects) && editsTab(o, Tab::Objects), "objects: whose tab");
        expect(ownerDay(2026, 12, 6, 2026, 12, 6) == "today" && ownerDay(2026, 12, 2, 2026, 12, 6) == "Dec 2" &&
                   ownerDay(2025, 10, 14, 2026, 12, 6) == "Oct 14, 2025" && ownerDay(0, 0, 0, 2026, 12, 6).empty(),
               "objects: an owner's day");
        expect(ownerWhen(910, "today") == "910 \xC2\xB7 today" && ownerWhen(1204, "") == "1,204", "objects: an owner's count");
        expect(returnMinutes("30").ok && returnMinutes("0").ok && !returnMinutes("-1").ok && !returnMinutes("1.5").ok && !returnMinutes("abc").ok &&
                   returnMinutes("abc").error == "Type the minutes as a whole number, 0 for never.",
               "objects: auto return minutes, said when refused");
    }

    { // Sound & media (board 27d)
        Place m = visitor();
        expect(!editsTab(m, Tab::Media), "media: a visitor's");
        m.canMedia = true;
        expect(editsTab(m, Tab::Media), "media: GP_LAND_CHANGE_MEDIA edits it");
        m.canMedia = false;
        m.canOptions = true;
        m.limitData = true;
        expect(editsTab(m, Tab::Media) && canAvSounds(m), "media: avatar sounds alone (GP_LAND_OPTIONS and the new limit data)");
        m.limitData = false;
        expect(!canAvSounds(m), "media: avatar sounds need the new limit data");
        m.avAny = false;
        m.avGroup = true;
        expect(avWho(m) == Who::Group, "media: avatar sounds, the group");
        m.avGroup = false;
        expect(avWho(m) == Who::Nobody, "media: avatar sounds, nobody");
        m.avAny = true;
        expect(avWho(m) == Who::Everyone, "media: avatar sounds, everyone (the group's box goes with it)");
        Place v = visitor();
        v.canMedia = true;
        v.voice = true;
        auto vs = voiceSwitches(v);
        expect(vs.size() == 2 && vs[0].second.enabled && vs[0].second.on && vs[1].second.enabled, "media: voice switches");
        v.voice = false;
        vs = voiceSwitches(v);
        expect(!vs[1].second.enabled, "media: private voice needs voice");
        v.voice = true;
        v.voiceRegion = false;
        vs = voiceSwitches(v);
        expect(!vs[0].second.enabled && !vs[0].second.on && vs[0].second.note == "the estate turned voice off" && !vs[1].second.enabled,
               "media: the estate turned voice off");
        v.mediaWidget = "web";
        v.mediaLoopAllowed = false;
        v.mediaLoop = true;
        auto ms = mediaSwitches(v);
        expect(ms.size() == 3 && ms[1].second.label == "Loop" && !ms[1].second.on && !ms[1].second.enabled && ms[1].second.note == "not for web pages",
               "media: no loop for a web page");
        v.mediaLoopAllowed = true;
        ms = mediaSwitches(v);
        expect(ms[1].second.on && ms[1].second.enabled && ms[1].second.note.empty(), "media: loop for a movie");
        v.canMedia = false;
        expect(!mediaSwitches(v)[0].second.enabled && !soundSwitches(v)[0].second.enabled, "media: locked without the power");
        expect(mediaKindLabel("web", "Web Content") == "Web page" && mediaKindLabel("none", "None") == "None" && mediaKindLabel("odd", "Odd kind") == "Odd kind",
               "media: the kinds' names");
        expect(mimeShown("none/none").empty() && mimeShown("text/html") == "text/html", "media: the MIME type shown");
    }
    { // Environment (board 27d)
        Place e = visitor();
        expect(envNote(e) == "Loading..." && envWhy(e).empty() && !editsTab(e, Tab::Environment), "environment: loading");
        e.env = Place::Env::Disallowed;
        expect(envWhy(e) == "The estate manager does not let parcels change their environment here." &&
                   envNote(e) == "This parcel uses the region\xE2\x80\x99s environment.",
               "environment: the estate's lock");
        e.env = Place::Env::TooSmall;
        expect(!envWhy(e).empty() && envTracks(e).empty() && envSummary(e).empty(), "environment: too small");
        e.env = Place::Env::Ready;
        e.envOwn = true;
        e.canEnv = true;
        e.dayHours = 4.f;
        e.offsetHours = 0.f;
        expect(editsTab(e, Tab::Environment) && envNote(e).empty(), "environment: ready");
        expect(envSummary(e) == "Its own day cycle, 4 hours a day, offset 0 hours", "environment: the summary");
        e.dayHours = 1.f;
        e.offsetHours = -0.5f;
        expect(envSummary(e) == "Its own day cycle, 1 hour a day, offset -0.5 hours", "environment: the summary's units");
        e.dayCycleName = "Cloudsdale Sunset";
        e.trackEmpty = { false, false, false, true, true };
        e.trackNames = { "Default water", "", "", "", "" };
        std::vector<Fact> t = envTracks(e);
        expect(t.size() == 5 && t[0].label == "Sky 3" && t[0].value == "(Cloudsdale Sunset)" && t[2].value == "Cloudsdale Sunset" &&
                   t[3].value == "Cloudsdale Sunset" && t[4].value == "Cloudsdale Sunset",
               "environment: a day cycle's tracks (an empty one shows the one below, in brackets)");
        expect(envTitle(e) == "Cloudsdale Sunset", "environment: the title");
        e.dayCycleName.clear();
        e.trackNames = { "Default water", "", "Clear sky", "", "" };
        t = envTracks(e);
        expect(t[4].value == "Default water" && t[3].value == "(region environment)" && t[2].value == "Clear sky" && t[1].value == "(Clear sky)" &&
                   t[0].value == "(Clear sky)",
               "environment: fixed settings' tracks");
        expect(envTitle(e) == "Clear sky", "environment: a sky's name");
        expect(dayHoursOf(4 * 3600) == 4.f && offsetHoursOf(18 * 3600) == -6.f && offsetHoursOf(12 * 3600) == 12.f, "environment: the sliders' values");
        expect(offsetSecondsOf(-6.f) == 18 * 3600 && offsetSecondsOf(0.f) == 24 * 3600 && offsetSecondsOf(3.5f) == 12600, "environment: the offset sent");
        expect(envSnap(3.f, kDayHoursMin, kDayHoursMax) == 4.f && envSnap(4.3f, kDayHoursMin, kDayHoursMax) == 4.5f && envSnap(200.f, kDayHoursMin, kDayHoursMax) == 168.f,
               "environment: the slider's steps");
        expect(timeOfDay(0, 4 * 3600, 3 * 3600, false) == "6:00 PM (75%)" && timeOfDay(0, 4 * 3600, 3 * 3600, true) == "18:00 (75%)" &&
                   timeOfDay(0, 4 * 3600, 0, false).empty(),
               "environment: the time of day here");
        Place locked = e;
        locked.canEnv = false;
        expect(!editsTab(locked, Tab::Environment) && showHead(locked, Tab::Environment), "environment: no power (the top shows)");
        locked.envPower = true;
        locked.env = Place::Env::Disallowed;
        expect(!editsTab(locked, Tab::Environment) && !showHead(locked, Tab::Environment), "environment: the estate's lock, the owner's (no top)");
    }

    if (gFailures)
        return 1;
    std::printf("ok\n");
    return 0;
}
