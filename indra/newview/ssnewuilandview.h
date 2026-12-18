// #703 About this place's data model (boards 27 to 27d; data model "land", SSNewUILandDocs::kLandRml): what the document
// binds, and the one event it sends (lev). RmlUi only, no viewer code: the controller (ssnewuiland.cpp) fills it from the
// parcel, the lab (rmluilab_newui.cpp) from the boards' samples, through the same fill functions and bind(), so the
// document and both stay in step. The frame's variables (title, status, the menu, a question) are the framework's.
#pragma once

#include "ssnewuilandrules.h"
#include "ssnewuipartsbind.h"

#include <RmlUi/Core/DataModelHandle.h>

#include <cstdio>

#include <string>
#include <vector>

namespace sslandv
{
struct ActRow
{
    std::string label, tip;
    bool        on = true, accent = false;
    bool operator==(const ActRow& o) const { return label == o.label && tip == o.tip && on == o.on && accent == o.accent; }
};
struct ChipRow
{
    std::string label;
    bool        me = false;
    bool operator==(const ChipRow& o) const { return label == o.label && me == o.me; }
};
struct TabRow
{
    std::string label;
    bool operator==(const TabRow& o) const { return label == o.label; }
};
struct Fact
{
    std::string label, value;
    bool        link = false;
    bool operator==(const Fact& o) const { return label == o.label && value == o.value && link == o.link; }
};
// A switch row (its kind names it to the controller: ssnewuiland.cpp's Toggle).
struct SwRow
{
    std::string label, note;
    int         kind = 0;
    bool        on = false, enabled = false;
    std::string tip; // its tip card (ssland::tipFor)
    bool operator==(const SwRow& o) const { return label == o.label && note == o.note && kind == o.kind && on == o.on && enabled == o.enabled && tip == o.tip; }
};
// A choice of Nobody / Group / Everyone (`which` names it to the controller).
struct SegRow
{
    std::string label;
    int         which = 0, value = 0;
    bool        enabled = false;
    std::string tip; // its tip card (ssland::tipFor)
    bool operator==(const SegRow& o) const { return label == o.label && which == o.which && value == o.value && enabled == o.enabled && tip == o.tip; }
};
// A person, group or experience in a list (Always allowed, Banned, Experiences, By owner).
struct ListRow
{
    std::string name, initials, when, id;
    bool        bad = false, selected = false; // bad: the when in red (Blocked)
    bool operator==(const ListRow& o) const
    {
        return name == o.name && initials == o.initials && when == o.when && id == o.id && bad == o.bad && selected == o.selected;
    }
};
// An Objects row: whose objects, how many, Show and Return... (when you may).
struct ObjRow
{
    std::string label, count;
    bool        can = false;
    bool operator==(const ObjRow& o) const { return label == o.label && count == o.count && can == o.can; }
};
struct CanRow
{
    std::string text;
    bool        yes = false;
    bool operator==(const CanRow& o) const { return text == o.text && yes == o.yes; }
};

// The switches' kinds (SwRow::kind, the controller's toggles).
enum Toggle
{
    kDeed = 1,
    kContribute,
    kListed,
    kMature,
    kFly,
    kPush,
    kHurt,
    kSee,
    kAnyone = 20, // + ssland::AccessKind
    kPayment,
    kAge,
    kGroupVisit,
    kPasses,
    kSoundLocal = 30, // + ssland::SoundKind
    kVoice,
    kVoicePrivate,
    kMediaScale,
    kMediaLoop,
    kObscure,
};

struct View
{
    bool loading = true, none = false; // none: no parcel (between regions, disconnected)
    // the top
    bool        headOn = true, snapOn = false;
    std::string name, sub, snap = "none", ownPre, ownWho, ownGroup, ownPost;
    std::vector<ChipRow> chips;
    std::vector<ActRow>  face;
    int                  menuKind = 0; // the window's menu open for: 1 more, 2 the group, 3 the category
    // the tabs
    std::vector<TabRow> tabs;
    int                 tab = 0;
    // About: a visitor's facts, or an editor's fields
    bool        editor = false, rulesOpen = false;
    std::string desc, descEmpty = "No description.";
    std::string fName, fDesc; // the fields: set from the parcel when it changes, never while you type
    bool        identityOn = false, groupOn = false;
    std::string groupName;
    std::vector<SwRow> aboutSw;
    std::vector<Fact>  facts;
    // the search listing (editor)
    std::vector<SwRow> searchSw, ratingSw; // ratingSw: the rating's box, under the category (none on a General region)
    std::string        category;
    bool               categoryOn = false, snapEdit = false;
    // the estate's rules
    std::vector<Fact> estate;
    std::string       covenant;
    bool              covText = false; // the estate owner's own words (not a line saying there are none)
    // Permissions
    bool                canPerm = false;
    std::vector<SegRow> segs;
    std::vector<SwRow>  permSw;
    std::vector<CanRow> cans;
    std::string         teleport;
    std::string         lockLine; // a tab you may change nothing on: why
    // Access
    std::vector<SwRow>   accSw, accMore; // Anyone may visit; then the limits and the group (the passes have their own row)
    SwRow                passSw;
    std::string          accCaption, passUnit = "hours";
    bool                 passOn = false, passEdit = false, passGroupOn = false;
    int                  passTo = 0; // 0 anyone, 1 the group
    std::string          fPrice, fHours; // the pass's fields: set from the parcel, never while you type
    SegRow               landing;
    std::string          landPoint;
    bool                 landEdit = false;
    std::string          allowedHead, bannedHead, expHead, allowedNote;
    std::vector<ListRow> allowed, banned, exps;
    bool                 allowAdd = false, banAdd = false, expAdd = false;
    std::string          accessErr;
    // Objects
    std::string          impactW = "0%";
    std::vector<Fact>    impact;
    std::vector<ObjRow>  objRows;
    std::string          satCount, fClean, ownersHead, ownersNote, objectsErr;
    bool                 cleanOn = false, ownersOn = false, ownersBusy = false, listOn = false;
    std::vector<ListRow> owners;
    // Sound & media
    std::vector<SwRow> soundSw, voiceSw, mediaSw;
    SegRow             avSeg;
    bool               mediaEdit = false, thumbOn = false;
    std::string        fMusic, fMediaDesc;          // the fields: set from the parcel, never while you type
    std::string        mediaKind, mime, mediaUrl;   // the address: read only, Change... asks for another
    std::string        thumb = "none";
    // Environment
    bool              envReady = false, envEdit = false, envOwn = false;
    std::string       envWhy, envNote, envTitle, envSummary, timeNow, dayText, offsetText;
    float             dayHours = 4.f, offsetHours = 0.f;
    std::vector<Fact> tracks;
};

// ---- filling (the controller and the lab alike) ----
inline void fillHead(View& v, const ssland::Place& p, ssland::Tab tab)
{
    v.loading = false;
    v.none    = !p.loaded;
    v.headOn  = p.loaded && ssland::showHead(p, tab);
    v.name    = p.loaded ? (p.name.empty() ? std::string("(Unnamed land)") : p.name) : std::string("No land selected");
    v.sub     = ssland::subLine(p);
    const ssland::OwnerLine o = ssland::ownerLine(p);
    v.ownPre   = o.pre;
    v.ownWho   = o.who;
    v.ownGroup = o.group;
    v.ownPost  = o.post;
    v.chips.clear();
    for (const ssland::Chip& c : ssland::chips(p))
        v.chips.push_back({ c.label, c.me });
    v.face.clear();
    for (const ssland::Item& i : ssland::face(p))
        v.face.push_back({ ssland::actLabel(i.act), i.why, i.on, i.accent });
    v.tabs.clear();
    for (int i = 0; i < ssland::kTabs; ++i)
        v.tabs.push_back({ ssland::tabLabel(ssland::Tab(i)) });
    v.tab = int(tab);
    // a tab where you may change nothing says why (Access, Objects; Permissions reads as what you may do)
    v.lockLine.clear();
    if (p.loaded && !ssland::editsTab(p, tab))
    {
        if (tab == ssland::Tab::Access)
            v.lockLine = ssland::kOnlyOwner;
        else if (tab == ssland::Tab::Objects)
            v.lockLine = ssland::kObjectsLocked;
        else if (tab == ssland::Tab::Media || (tab == ssland::Tab::Environment && p.env == ssland::Place::Env::Ready && !p.envPower))
            v.lockLine = ssland::kOnlyOwner;
    }
}
inline SwRow swRow(const ssland::Switch& s, int kind) { return { s.label, s.note, kind, s.on, s.enabled, ssland::tipFor(s.label) }; }
// About: `fieldsFromParcel` writes the name and description fields (the controller passes false while one is focused
// or the parcel's text has not changed since it last wrote them).
inline void fillAbout(View& v, const ssland::Place& p, bool fieldsFromParcel)
{
    v.editor     = ssland::editsTab(p, ssland::Tab::About);
    v.desc       = p.desc; // (the controller marks its links up: ssnewui::chatMarkup)
    v.identityOn = p.canIdentity;
    v.groupOn    = p.canSetGroup;
    v.groupName  = p.hasGroup ? (p.groupName.empty() ? std::string("Loading...") : p.groupName) : std::string("None");
    if (fieldsFromParcel)
    {
        v.fName = p.name;
        v.fDesc = p.desc;
    }
    v.aboutSw = { swRow(ssland::deedSwitch(p), kDeed), swRow(ssland::contributeSwitch(p), kContribute) };
    v.facts.clear();
    for (const ssland::Fact& f : ssland::aboutFacts(p, v.editor))
        v.facts.push_back({ f.label, f.value, f.link });
    v.searchSw = { swRow(ssland::listedSwitch(p), kListed) };
    v.ratingSw.clear();
    const ssland::Switch mature = ssland::matureSwitch(p);
    if (mature.shown)
        v.ratingSw.push_back(swRow(mature, kMature));
    v.category   = ssland::categoryLabel(p.category);
    v.categoryOn = ssland::categoryEnabled(p);
    v.snapEdit   = p.canIdentity;
    v.estate.clear();
    for (const ssland::Fact& f : ssland::estateFacts(p))
        v.estate.push_back({ f.label, f.value, f.link });
    v.covenant = ssland::covenantText(p);
    v.covText  = p.covenantCame && !p.covenantNone;
}
inline void fillPermissions(View& v, const ssland::Place& p)
{
    v.canPerm = p.canOptions;
    v.segs.clear();
    int which = 0;
    for (const ssland::Choice& c : ssland::permissionChoices(p))
        v.segs.push_back({ c.label, which++, int(c.who), c.enabled, ssland::tipFor(c.label) });
    v.permSw.clear();
    for (const auto& s : ssland::permissionSwitches(p))
        v.permSw.push_back(swRow(s.second, kFly + int(s.first)));
    v.cans.clear();
    for (const ssland::Can& c : ssland::visitorCan(p))
        v.cans.push_back({ c.text, c.yes });
    v.teleport = ssland::teleportWords(p);
}

// Access: the switches, the passes, the landing (the lists are the controller's: names and times come from the viewer).
inline void fillAccess(View& v, const ssland::Place& p)
{
    v.accSw.clear();
    v.accMore.clear();
    v.passSw = SwRow{};
    for (const auto& s : ssland::accessSwitches(p))
    {
        const SwRow r = swRow(s.second, kAnyone + int(s.first));
        if (s.first == ssland::AccessKind::Anyone)
            v.accSw.push_back(r);
        else if (s.first == ssland::AccessKind::Passes)
            v.passSw = r;
        else
            v.accMore.push_back(r);
    }
    v.passUnit = ssland::hoursText(p.passHours) == "1" ? "hour" : "hours";
    v.accCaption  = p.accessOverride && !p.anyone ? ssland::kVisitorsWhy : "";
    v.passOn      = p.accessOverride && !p.anyone;
    v.passEdit    = ssland::passesEditable(p);
    v.passGroupOn = v.passEdit && p.hasGroup;
    v.passTo      = p.passToGroup ? 1 : 0;
    v.landing     = { "Teleports land", 3, int(p.landing), p.canLanding, ssland::tipFor("Teleports land") };
    v.landPoint   = ssland::landingPointWords(p);
    v.landEdit    = p.canLanding;
    v.allowedHead = ssland::countOf(p.allowedCount, ssland::kMaxAccessList);
    v.bannedHead  = ssland::countOf(p.bannedCount, ssland::kMaxAccessList);
    v.expHead     = ssland::experiencesCount(p.allowedExp, p.blockedExp);
    v.allowedNote = ssland::allowedNote(p);
    v.allowAdd    = p.canAllow && p.allowedCount < ssland::kMaxAccessList;
    v.banAdd      = p.canBan && p.bannedCount < ssland::kMaxAccessList;
    v.expAdd      = p.canOptions && p.allowedExp + p.blockedExp < 2 * ssland::kMaxExperiences;
}
// Objects: the counts and what you may do with them (the owners list is the controller's).
inline void fillObjects(View& v, const ssland::Place& p)
{
    char w[16];
    std::snprintf(w, sizeof(w), "%.1f%%", double(ssland::impactShare(p)) * 100.0);
    v.impactW = w;
    v.impact.clear();
    for (const ssland::Fact& f : ssland::impactFacts(p))
        v.impact.push_back({ f.label, f.value, f.link });
    v.objRows.clear();
    for (const ssland::ObjectRow& r : ssland::objectRows(p))
        v.objRows.push_back({ r.label, ssland::thousands(r.count), r.can });
    v.satCount = ssland::thousands(p.selected);
    v.cleanOn  = ssland::canReturnAny(p);
    v.ownersOn = ssland::canReturnAny(p);
    v.listOn   = p.canListObjects;
}

// Sound & media (the music and the media's About fields, and the texture's thumbnail, are the controller's).
inline void fillMedia(View& v, const ssland::Place& p)
{
    v.soundSw.clear();
    v.voiceSw.clear();
    v.mediaSw.clear();
    for (const auto& s : ssland::soundSwitches(p))
        v.soundSw.push_back(swRow(s.second, kSoundLocal + int(s.first)));
    for (const auto& s : ssland::voiceSwitches(p))
        v.voiceSw.push_back(swRow(s.second, kSoundLocal + int(s.first)));
    for (const auto& s : ssland::mediaSwitches(p))
        v.mediaSw.push_back(swRow(s.second, kSoundLocal + int(s.first)));
    v.avSeg     = { "Avatar sounds", 4, int(ssland::avWho(p)), ssland::canAvSounds(p) };
    v.mediaEdit = p.canMedia;
    v.mime      = ssland::mimeShown(p.mediaMime);
    v.mediaKind = ssland::mediaKindLabel(p.mediaWidget, std::string()); // (the controller names a kind of its own)
}
// Environment: the state, the summary, the sliders (their values only from the parcel's), the tracks.
inline void fillEnvironment(View& v, const ssland::Place& p)
{
    v.envReady   = p.env == ssland::Place::Env::Ready;
    v.envEdit    = v.envReady && p.canEnv;
    v.envOwn     = p.envOwn;
    v.envWhy     = ssland::envWhy(p);
    v.envNote    = ssland::envNote(p);
    v.envTitle   = v.envReady ? ssland::envTitle(p) : std::string();
    v.envSummary = ssland::envSummary(p);
    v.dayHours   = p.dayHours;
    v.offsetHours = p.offsetHours;
    v.dayText    = ssland::hoursText(p.dayHours);
    v.offsetText = ssland::hoursText(p.offsetHours);
    v.tracks.clear();
    for (const ssland::Fact& f : ssland::envTracks(p))
        v.tracks.push_back({ f.label, f.value, f.link });
}

// The document's one event: lev('name', ...) with the mouse event.
inline bool bind(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto r = m.RegisterStruct<ActRow>())
    {
        r.RegisterMember("label", &ActRow::label);
        r.RegisterMember("tip", &ActRow::tip);
        r.RegisterMember("on", &ActRow::on);
        r.RegisterMember("accent", &ActRow::accent);
    }
    if (auto r = m.RegisterStruct<ChipRow>())
    {
        r.RegisterMember("label", &ChipRow::label);
        r.RegisterMember("me", &ChipRow::me);
    }
    if (auto r = m.RegisterStruct<TabRow>())
        r.RegisterMember("label", &TabRow::label);
    if (auto r = m.RegisterStruct<Fact>())
    {
        r.RegisterMember("label", &Fact::label);
        r.RegisterMember("value", &Fact::value);
        r.RegisterMember("link", &Fact::link);
    }
    if (auto r = m.RegisterStruct<SwRow>())
    {
        r.RegisterMember("label", &SwRow::label);
        r.RegisterMember("note", &SwRow::note);
        r.RegisterMember("kind", &SwRow::kind);
        r.RegisterMember("on", &SwRow::on);
        r.RegisterMember("enabled", &SwRow::enabled);
        r.RegisterMember("tip", &SwRow::tip);
    }
    if (auto r = m.RegisterStruct<SegRow>())
    {
        r.RegisterMember("label", &SegRow::label);
        r.RegisterMember("which", &SegRow::which);
        r.RegisterMember("value", &SegRow::value);
        r.RegisterMember("enabled", &SegRow::enabled);
        r.RegisterMember("tip", &SegRow::tip);
    }
    if (auto r = m.RegisterStruct<CanRow>())
    {
        r.RegisterMember("text", &CanRow::text);
        r.RegisterMember("yes", &CanRow::yes);
    }
    m.RegisterArray<std::vector<ActRow>>();
    m.RegisterArray<std::vector<ChipRow>>();
    m.RegisterArray<std::vector<TabRow>>();
    m.RegisterArray<std::vector<Fact>>();
    m.RegisterArray<std::vector<SwRow>>();
    m.RegisterArray<std::vector<SegRow>>();
    m.RegisterArray<std::vector<CanRow>>();
    if (auto r = m.RegisterStruct<ListRow>())
    {
        r.RegisterMember("name", &ListRow::name);
        r.RegisterMember("initials", &ListRow::initials);
        r.RegisterMember("when", &ListRow::when);
        r.RegisterMember("id", &ListRow::id);
        r.RegisterMember("bad", &ListRow::bad);
        r.RegisterMember("selected", &ListRow::selected);
    }
    if (auto r = m.RegisterStruct<ObjRow>())
    {
        r.RegisterMember("label", &ObjRow::label);
        r.RegisterMember("count", &ObjRow::count);
        r.RegisterMember("can", &ObjRow::can);
    }
    m.RegisterArray<std::vector<ListRow>>();
    m.RegisterArray<std::vector<ObjRow>>();
    bool ok = true;
    ok &= bool(m.Bind("loading", &v.loading));
    ok &= bool(m.Bind("none", &v.none));
    ok &= bool(m.Bind("headOn", &v.headOn));
    ok &= bool(m.Bind("snapOn", &v.snapOn));
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("sub", &v.sub));
    ok &= bool(m.Bind("snap", &v.snap));
    ok &= bool(m.Bind("ownPre", &v.ownPre));
    ok &= bool(m.Bind("ownWho", &v.ownWho));
    ok &= bool(m.Bind("ownGroup", &v.ownGroup));
    ok &= bool(m.Bind("ownPost", &v.ownPost));
    ok &= bool(m.Bind("chips", &v.chips));
    ok &= bool(m.Bind("face", &v.face));
    ok &= bool(m.Bind("menuKind", &v.menuKind));
    ok &= bool(m.Bind("tabs", &v.tabs));
    ok &= bool(m.Bind("tab", &v.tab));
    ok &= bool(m.Bind("editor", &v.editor));
    ok &= bool(m.Bind("rulesOpen", &v.rulesOpen));
    ok &= bool(m.Bind("desc", &v.desc));
    ok &= bool(m.Bind("descEmpty", &v.descEmpty));
    ok &= bool(m.Bind("fName", &v.fName));
    ok &= bool(m.Bind("fDesc", &v.fDesc));
    ok &= bool(m.Bind("identityOn", &v.identityOn));
    ok &= bool(m.Bind("groupOn", &v.groupOn));
    ok &= bool(m.Bind("groupName", &v.groupName));
    ok &= bool(m.Bind("aboutSw", &v.aboutSw));
    ok &= bool(m.Bind("facts", &v.facts));
    ok &= bool(m.Bind("searchSw", &v.searchSw));
    ok &= bool(m.Bind("ratingSw", &v.ratingSw));
    ok &= bool(m.Bind("category", &v.category));
    ok &= bool(m.Bind("categoryOn", &v.categoryOn));
    ok &= bool(m.Bind("snapEdit", &v.snapEdit));
    ok &= bool(m.Bind("estate", &v.estate));
    ok &= bool(m.Bind("covenant", &v.covenant));
    ok &= bool(m.Bind("covText", &v.covText));
    ok &= bool(m.Bind("canPerm", &v.canPerm));
    ok &= bool(m.Bind("segs", &v.segs));
    ok &= bool(m.Bind("permSw", &v.permSw));
    ok &= bool(m.Bind("cans", &v.cans));
    ok &= bool(m.Bind("teleport", &v.teleport));
    ok &= bool(m.Bind("lockLine", &v.lockLine));
    ok &= bool(m.Bind("accSw", &v.accSw));
    ok &= bool(m.Bind("accMore", &v.accMore));
    ok &= bool(m.Bind("passSw", &v.passSw));
    ok &= bool(m.Bind("passUnit", &v.passUnit));
    ok &= bool(m.Bind("accCaption", &v.accCaption));
    ok &= bool(m.Bind("passOn", &v.passOn));
    ok &= bool(m.Bind("passEdit", &v.passEdit));
    ok &= bool(m.Bind("passGroupOn", &v.passGroupOn));
    ok &= bool(m.Bind("passTo", &v.passTo));
    ok &= bool(m.Bind("fPrice", &v.fPrice));
    ok &= bool(m.Bind("fHours", &v.fHours));
    ok &= bool(m.Bind("landing", &v.landing));
    ok &= bool(m.Bind("landPoint", &v.landPoint));
    ok &= bool(m.Bind("landEdit", &v.landEdit));
    ok &= bool(m.Bind("allowedHead", &v.allowedHead));
    ok &= bool(m.Bind("allowedNote", &v.allowedNote));
    ok &= bool(m.Bind("bannedHead", &v.bannedHead));
    ok &= bool(m.Bind("expHead", &v.expHead));
    ok &= bool(m.Bind("allowed", &v.allowed));
    ok &= bool(m.Bind("banned", &v.banned));
    ok &= bool(m.Bind("exps", &v.exps));
    ok &= bool(m.Bind("allowAdd", &v.allowAdd));
    ok &= bool(m.Bind("banAdd", &v.banAdd));
    ok &= bool(m.Bind("expAdd", &v.expAdd));
    ok &= bool(m.Bind("accessErr", &v.accessErr));
    ok &= bool(m.Bind("impactW", &v.impactW));
    ok &= bool(m.Bind("impact", &v.impact));
    ok &= bool(m.Bind("objRows", &v.objRows));
    ok &= bool(m.Bind("satCount", &v.satCount));
    ok &= bool(m.Bind("fClean", &v.fClean));
    ok &= bool(m.Bind("ownersHead", &v.ownersHead));
    ok &= bool(m.Bind("ownersNote", &v.ownersNote));
    ok &= bool(m.Bind("objectsErr", &v.objectsErr));
    ok &= bool(m.Bind("cleanOn", &v.cleanOn));
    ok &= bool(m.Bind("ownersOn", &v.ownersOn));
    ok &= bool(m.Bind("ownersBusy", &v.ownersBusy));
    ok &= bool(m.Bind("listOn", &v.listOn));
    ok &= bool(m.Bind("owners", &v.owners));
    ok &= bool(m.Bind("soundSw", &v.soundSw));
    ok &= bool(m.Bind("voiceSw", &v.voiceSw));
    ok &= bool(m.Bind("mediaSw", &v.mediaSw));
    ok &= bool(m.Bind("avSeg", &v.avSeg));
    ok &= bool(m.Bind("mediaEdit", &v.mediaEdit));
    ok &= bool(m.Bind("thumbOn", &v.thumbOn));
    ok &= bool(m.Bind("fMusic", &v.fMusic));
    ok &= bool(m.Bind("fMediaDesc", &v.fMediaDesc));
    ok &= bool(m.Bind("mediaKind", &v.mediaKind));
    ok &= bool(m.Bind("mime", &v.mime));
    ok &= bool(m.Bind("mediaUrl", &v.mediaUrl));
    ok &= bool(m.Bind("thumb", &v.thumb));
    ok &= bool(m.Bind("envReady", &v.envReady));
    ok &= bool(m.Bind("envEdit", &v.envEdit));
    ok &= bool(m.Bind("envOwn", &v.envOwn));
    ok &= bool(m.Bind("envWhy", &v.envWhy));
    ok &= bool(m.Bind("envNote", &v.envNote));
    ok &= bool(m.Bind("envTitle", &v.envTitle));
    ok &= bool(m.Bind("envSummary", &v.envSummary));
    ok &= bool(m.Bind("timeNow", &v.timeNow));
    ok &= bool(m.Bind("dayText", &v.dayText));
    ok &= bool(m.Bind("offsetText", &v.offsetText));
    ok &= bool(m.Bind("dayHours", &v.dayHours));
    ok &= bool(m.Bind("offsetHours", &v.offsetHours));
    ok &= bool(m.Bind("tracks", &v.tracks));
    ok &= ssparts::bindEvent(m, "lev", dispatch);
    return ok;
}
} // namespace sslandv
