// #703 The world map (decision 38, board 46c): a kit window with your friends, landmarks and recent places on the left and
// the map beside them. The map is one <ssmap> scene (ssnewuimapscene.h): the sea, the map server's tiles (LLWorldMap's
// loader, #723: this only says what it shows and reads the tiles already there), people, events, land for sale and
// infohubs, you. The rules: sswm (ssworldmapmodel.h); the document: ssnewuiworldmapdocs.h.
#include "llviewerprecompiledheaders.h"

#include "llagent.h"
#include "llagentcamera.h"
#include "llcallbacklist.h"
#include "llavataractions.h"
#include "llcallingcard.h"
#include "llinventoryfunctions.h"
#include "llinventorymodelbackgroundfetch.h"
#include "llinventorymodel.h"
#include "lllandmark.h"
#include "lllandmarklist.h"
#include "llfloatersidepanelcontainer.h"
#include "llremoteparcelrequest.h"
#include "llworldmapmessage.h"
#include "message.h"
#include "llparcel.h"
#include "llqueryflags.h"
#include "llteleporthistorystorage.h"
#include "lltracker.h"
#include "llui.h"
#include "lluicolortable.h"
#include "llviewercamera.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "llworld.h"
#include "llworldmap.h"
#include "llworldmipmap.h"
#include "rlvactions.h"
#include "ssfriendlocations.h"
#include "ssnewuiavatar.h"
#include "ssnewuiperson.h"
#include "ssnewuiminimap.h"
#include "ssnewuimapelement.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiworldmapdocs.h"
#include "ssrmluiatlas.h"
#include "ssworldmapmodel.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr int   kSimInfoLevel = 3;     // as the classic map: region names, people and items only this close (LLWorldMapView)
constexpr float kIconDp       = 16.f;  // an event's, an infohub's, land for sale's icon
constexpr float kMarkHitDp    = 14.f;  // a friend's initials, for a click on the map
constexpr float kDotHitDp     = 10.f;  // what is picked (its dot): a click on it again unpicks it
constexpr F64   kGlideS       = .45;   // a pick's glide (owner, 2026-12-15)
constexpr F64   kTurnS        = .5;    // Show the way's turn of the camera
constexpr size_t kRowsMost    = 300;   // a list's rows (landmarks can be thousands)
const ssmap::RGBA kSea{ 0x1b, 0x40, 0x60, 255 }; // where the map server has no region (board 46c's sea)

struct Row
{
    Rml::String name, sub, ini, pic = "none";
    int         kind = 0; // 0 a friend, 1 a landmark, 2 a recent place, 3 a group's heading (sub: its count), 4 a search result
    bool        on   = false;
};
struct Pin
{
    Rml::String x, y, letter;
    bool        on = false;
    bool operator==(const Pin& o) const { return x == o.x && y == o.y && letter == o.letter && on == o.on; }
};
struct Label
{
    Rml::String x, y, text;
    bool operator==(const Label& o) const { return x == o.x && y == o.y && text == o.text; }
};
struct Mark
{
    Rml::String x, y, ini, name, pic; // pic: their profile picture's decorator ("none" until it is here: the initials)
    bool        on = false;
    bool operator==(const Mark& o) const { return x == o.x && y == o.y && ini == o.ini && name == o.name && pic == o.pic && on == o.on; }
};

// What a row or the card is about.
struct Entry
{
    sswm::Pick  pick = sswm::Pick::None;
    LLUUID      id, asset; // a friend; a landmark's item and asset; a place's parcel
    std::string name, sub, desc, rating;
    LLUUID      snap;      // a place's picture
    char        letter = 0; // a search result's pin
    LLVector3d  pos;
    bool        havePos = false;
    bool operator==(const Entry& o) const { return pick == o.pick && id == o.id && name == o.name && pos == o.pos; }
};

std::string dpStr(float v) { return std::to_string(int(std::lround(v))) + "dp"; }

ssmap::RGBA rgba(const LLColor4& c)
{
    auto b = [](F32 v) { return uint8_t(llclamp(S32(std::lround(v * 255.f)), 0, 255)); };
    return { b(c.mV[VRED]), b(c.mV[VGREEN]), b(c.mV[VBLUE]), b(c.mV[VALPHA]) };
}

sswm::D2 d2(const LLVector3d& p) { return { p.mdV[VX], p.mdV[VY] }; }

std::string regionName(const LLVector3d& pos)
{
    const LLSimInfo* sim = LLWorldMap::getInstance()->simInfoFromPosGlobal(pos);
    return sim ? sim->getName() : std::string();
}

class WorldMap;
WorldMap* gOpen = nullptr;

constexpr size_t kPlacesMost = 10, kRegionsMost = 8;

std::string ratingOfFlags(U8 flags) { return flags & 0x2 ? "Adult" : flags & 0x1 ? "Moderate" : "General"; }
std::string firstLine(const std::string& text)
{
    const size_t n = text.find_first_of("\r\n");
    return n == std::string::npos ? text : text.substr(0, n);
}

class WorldMap final : public SSNewUIWindow, public LLRemoteParcelInfoObserver
{
public:
    ~WorldMap() override
    {
        forgetPlaces();
        if (gOpen == this)
            gOpen = nullptr;
    }

    // ---- search (board 46d): regions by name from the map server, places from search ----
    void placesReply(LLMessageSystem* msg)
    {
        LLUUID agent, query;
        msg->getUUIDFast(_PREHASH_AgentData, _PREHASH_AgentID, agent);
        msg->getUUIDFast(_PREHASH_QueryData, _PREHASH_QueryID, query);
        if (agent != gAgent.getID() || query.isNull() || query != mPlacesQuery)
            return;
        const S32 n = msg->getNumberOfBlocksFast(_PREHASH_QueryReplies);
        for (S32 i = 0; i < n && mPlaces.size() < kPlacesMost; ++i)
        {
            Entry e;
            msg->getUUIDFast(_PREHASH_QueryReplies, _PREHASH_ParcelID, e.id, i);
            msg->getStringFast(_PREHASH_QueryReplies, _PREHASH_Name, e.name, i);
            if (e.id.isNull() || std::any_of(mPlaces.begin(), mPlaces.end(), [&](const Entry& o) { return o.id == e.id; }))
                continue;
            e.pick = sswm::Pick::Place;
            mPlaces.push_back(e);
            LLRemoteParcelInfoProcessor::getInstance()->addObserver(e.id, this);
            LLRemoteParcelInfoProcessor::getInstance()->sendParcelInfoRequest(e.id);
        }
        mListDirty = mSceneDirty = true;
    }
    void processParcelInfo(const LLParcelData& d) override
    {
        for (Entry& e : mPlaces)
            if (e.id == d.parcel_id)
            {
                e.pos     = LLVector3d(d.global_x, d.global_y, d.global_z);
                e.havePos = true;
                e.sub     = d.sim_name;
                e.desc    = firstLine(d.desc);
                e.rating  = ratingOfFlags(d.flags);
                e.snap    = d.snapshot_id;
                if (mCardOn && mSel.pick == sswm::Pick::Place && mSel.id == e.id)
                    mSel = e;
            }
        mListDirty = mSceneDirty = true;
    }
    void setParcelID(const LLUUID&) override {}
    void setErrorStatus(S32, const std::string&) override {}
    const char* rml() const override { return SSNewUIWorldMapDocs::kWorldMapRml; }
    const char* model() const override { return "worldmap"; }
    const char* openField() const override { return "wmFind"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (auto r = m.RegisterStruct<Row>())
        {
            r.RegisterMember("name", &Row::name);
            r.RegisterMember("sub", &Row::sub);
            r.RegisterMember("ini", &Row::ini);
            r.RegisterMember("kind", &Row::kind);
            r.RegisterMember("pic", &Row::pic);
            r.RegisterMember("on", &Row::on);
        }
        m.RegisterArray<std::vector<Row>>();
        if (auto l = m.RegisterStruct<Label>())
        {
            l.RegisterMember("x", &Label::x);
            l.RegisterMember("y", &Label::y);
            l.RegisterMember("text", &Label::text);
        }
        m.RegisterArray<std::vector<Label>>();
        if (auto k = m.RegisterStruct<Mark>())
        {
            k.RegisterMember("x", &Mark::x);
            k.RegisterMember("y", &Mark::y);
            k.RegisterMember("ini", &Mark::ini);
            k.RegisterMember("name", &Mark::name);
            k.RegisterMember("pic", &Mark::pic);
            k.RegisterMember("on", &Mark::on);
        }
        m.RegisterArray<std::vector<Mark>>();
        if (auto k = m.RegisterStruct<Pin>())
        {
            k.RegisterMember("x", &Pin::x);
            k.RegisterMember("y", &Pin::y);
            k.RegisterMember("letter", &Pin::letter);
            k.RegisterMember("on", &Pin::on);
        }
        m.RegisterArray<std::vector<Pin>>();
        m.Bind("pins", &mPins);
        m.Bind("searching", &mSearching);
        m.Bind("cardPic", &mCardPic);
        m.Bind("query", &mQuery);
        m.Bind("tab", &mTab);
        m.Bind("rows", &mRows);
        m.Bind("head", &mHead);
        m.Bind("count", &mCount);
        m.Bind("emptyText", &mEmpty);
        m.Bind("names", &mNames);
        m.Bind("marks", &mMarks);
        m.Bind("people", &mPeople);
        m.Bind("events", &mEvents);
        m.Bind("sale", &mSale);
        m.Bind("cardOn", &mCardOn);
        m.Bind("cardFriend", &mCardFriend);
        m.Bind("cardTracked", &mCardTracked);
        m.Bind("cardIni", &mCardIni);
        m.Bind("cardIcon", &mCardIcon);
        m.Bind("cardName", &mCardName);
        m.Bind("cardSub", &mCardSub);
        m.Bind("cardLine", &mCardLine);
        m.BindEventCallback("wmev", [this](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            { onEvent(ev, a.empty() ? std::string() : a[0].Get<Rml::String>(), a.size() > 1 ? a[1].Get<int>() : 0); });
        gOpen = this;
        mView.centre      = d2(gAgent.getPositionGlobal());
        mView.pxPerRegion = 128.f;
        reveal(arg);
        pickTracked();
        LLWorldMap::getInstance()->reloadItems();
        // the landmarks' folders, as the classic map starts them
        LLInventoryModelBackgroundFetch::instance().start(gInventory.findCategoryUUIDForType(LLFolderType::FT_LANDMARK));
        return true;
    }

    void reveal(const std::string& what) override
    {
        // "center": what is tracked (a landmark, a place, a person: the classic callers' showInstance("world_map", "center"))
        if (what == "center" && LLTracker::getTrackingStatus() != LLTracker::TRACKING_NOTHING)
        {
            const LLVector3d at = LLTracker::getTrackedPositionGlobal();
            if (!at.isExactlyZero())
            {
                Entry e;
                e.pick    = sswm::Pick::Spot;
                e.name    = LLTracker::getLabel();
                e.pos     = at;
                e.havePos = true;
                select(e, true);
            }
        }
        // "x,y": a global spot (the mini map's click)
        double x = 0.0, y = 0.0;
        if (std::sscanf(what.c_str(), "%lf,%lf", &x, &y) == 2)
            mView.centre = { x, y };
        mSceneDirty = true;
    }

    void onClosed() override
    {
        forgetPlaces();
        SSFriendLocations::instance().want(false);
        LLWorldMap::getInstance()->dropImagePriorities();
        if (gOpen == this)
            gOpen = nullptr;
    }

    bool sync(F64 now) override
    {
        if (!doc)
            return false;
        SSFriendLocations::instance().want(mTab == 0);
        SSFriendLocations::instance().tick(now);
        if (mQuery != mTyped)
        {
            mTyped   = mQuery;
            mTypedAt = now;
        }
        std::string send;
        const bool  wanted = sswm::querySend(mQuery, mTypedAt, now, send);
        if (wanted && send != mSent)
            startSearch(send);
        else if (!wanted && mQuery.find_first_not_of(" \t") == std::string::npos && !mSent.empty())
            stopSearch();
        set(mSearching, !mSent.empty(), "searching");
        if (mQuery != mListQuery || now >= mNextList || mListDirty)
        {
            buildRows();
            mNextList  = now + (mSent.empty() && mTab != 0 ? 1.0 : .25); // (pictures and results: kept fresh)
            mListDirty = false;
        }
        if (mPendingLandmark.notNull())
            landmarkArrived();
        bindChips();
        if (mGliding)
        {
            const F64 t  = (LLTimer::getTotalSeconds() - mGlideAt) / kGlideS;
            mView.centre = sswm::glideAt(mGlideFrom, mGlideTo, t);
            mGliding     = t < 1.0;
            mSceneDirty  = true;
            changed      = true;
        }
        if (mSceneDirty || now >= mNextScene)
        {
            compose();
            mNextScene  = now + .1;
            mSceneDirty = false;
        }
        bindCard();
        const bool out = changed;
        changed        = false;
        return out;
    }

private:
    // ---- binding helpers ----
    template <typename T> void set(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }

    ssmap::MapElement* mapEl() const { return doc ? dynamic_cast<ssmap::MapElement*>(doc->GetElementById("wmap")) : nullptr; }
    float dp() const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        return c ? c->GetDensityIndependentPixelRatio() : 1.f;
    }

    // ---- the list ----
    void buildRows()
    {
        mListQuery = mQuery;
        std::string q = mQuery;
        LLStringUtil::toLower(q);
        auto wanted = [&](std::string n)
        {
            LLStringUtil::toLower(n);
            return q.empty() || n.find(q) != std::string::npos;
        };
        std::vector<Entry> entries;
        std::vector<Row>   rows;
        if (!mSent.empty())
            searchRows(entries, rows);
        else if (mTab == 0)
        {
            LLCollectMappableBuddies collect;
            LLAvatarTracker::instance().applyFunctor(collect);
            const auto&                  where = SSFriendLocations::instance().where();
            std::vector<sswm::FriendIn>  in;
            const LLViewerRegion*        here  = gAgent.getRegion();
            for (const auto& [id, name] : collect.mMappable)
            {
                sswm::FriendIn f;
                f.id   = id.asString();
                f.name = name;
                if (const auto it = where.find(id); it != where.end())
                {
                    f.located = true;
                    f.region  = regionName(it->second);
                    f.here    = here && here->pointInRegionGlobal(it->second);
                    if (f.region.empty())
                    {
                        // a region the map has not heard of yet: ask for its block
                        const S32 gx = S32(it->second.mdV[VX] / REGION_WIDTH_METERS), gy = S32(it->second.mdV[VY] / REGION_WIDTH_METERS);
                        LLWorldMap::getInstance()->updateRegions(gx, gy, gx, gy, 1);
                    }
                }
                if (wanted(name))
                    in.push_back(std::move(f));
            }
            for (const sswm::FriendRow& r : sswm::friendRows(in))
            {
                Entry e;
                e.pick    = sswm::Pick::Friend;
                e.id      = LLUUID(r.id);
                e.name    = r.name;
                if (const auto it = where.find(e.id); it != where.end())
                {
                    e.pos     = it->second;
                    e.havePos = true;
                }
                entries.push_back(e);
                rows.push_back({ r.name, r.sub, sswm::initials(r.name), friendPic(e.id, 30.f), 0, false });
                // picked before their spot came: the card and the map follow it now
                if (mCardOn && mSel.pick == sswm::Pick::Friend && mSel.id == e.id && !mSel.havePos && e.havePos)
                {
                    mSel         = e;
                    mView.centre = d2(e.pos);
                    mSceneDirty  = true;
                }
            }
            set(mHead, Rml::String("On the map"), "head");
            set(mEmpty, Rml::String(q.empty() ? "No friend shares their location now." : "No friend by that name shares their location."), "emptyText");
        }
        else if (mTab == 1)
        {
            LLInventoryModel::cat_array_t  cats;
            LLInventoryModel::item_array_t items;
            LLIsType                       isLandmark(LLAssetType::AT_LANDMARK);
            gInventory.collectDescendentsIf(gInventory.getRootFolderID(), cats, items, LLInventoryModel::EXCLUDE_TRASH, isLandmark);
            std::set<LLUUID> seen;
            for (const auto& item : items)
            {
                if (!item || item->getIsLinkType() || !seen.insert(item->getAssetUUID()).second || !wanted(item->getName()))
                    continue;
                Entry e;
                e.pick  = sswm::Pick::Landmark;
                e.id    = item->getUUID();
                e.asset = item->getAssetUUID();
                e.name  = item->getName();
                if (gLandmarkList.assetExists(e.asset))
                    if (LLLandmark* lm = gLandmarkList.getAsset(e.asset))
                        e.havePos = lm->getGlobalPos(e.pos);
                entries.push_back(e);
            }
            std::stable_sort(entries.begin(), entries.end(),
                             [](const Entry& a, const Entry& b) { return LLStringUtil::compareDict(a.name, b.name) < 0; });
            if (entries.size() > kRowsMost)
                entries.resize(kRowsMost);
            for (const Entry& e : entries)
                rows.push_back({ e.name, e.havePos ? regionName(e.pos) : std::string(), "", "none", 1, false });
            set(mHead, Rml::String(), "head");
            set(mEmpty, Rml::String(q.empty() ? "No landmarks yet." : "No landmark by that name."), "emptyText");
        }
        else
        {
            const auto& items = LLTeleportHistoryStorage::getInstance()->getItems();
            for (auto it = items.rbegin(); it != items.rend() && entries.size() < 50; ++it)
            {
                if (!wanted(it->mTitle))
                    continue;
                Entry e;
                e.pick    = sswm::Pick::Spot;
                e.name    = it->mTitle;
                e.pos     = it->mGlobalPos;
                e.havePos = true;
                entries.push_back(e);
                rows.push_back({ e.name, "", "", "none", 2, false });
            }
            set(mHead, Rml::String(), "head");
            set(mEmpty, Rml::String(q.empty() ? "No places visited yet." : "No recent place by that name."), "emptyText");
        }
        for (size_t i = 0; i < entries.size(); ++i)
            rows[i].on = mCardOn && entries[i].pick != sswm::Pick::None && entries[i].pick == mSel.pick && entries[i].id == mSel.id &&
                         entries[i].name == mSel.name;
        set(mCount, int(rows.size()), "count");
        bool same = rows.size() == mRows.size();
        for (size_t i = 0; same && i < rows.size(); ++i)
            same = rows[i].name == mRows[i].name && rows[i].sub == mRows[i].sub && rows[i].on == mRows[i].on && rows[i].kind == mRows[i].kind &&
                   rows[i].pic == mRows[i].pic;
        mEntries = std::move(entries);
        if (!same)
        {
            mRows = std::move(rows);
            dirty("rows");
        }
    }

    void startSearch(const std::string& text)
    {
        forgetPlaces();
        mSent       = text;
        mSearchedAt = LLTimer::getTotalSeconds();
        LLWorldMapMessage::getInstance()->sendNamedRegionRequest(text); // (the regions come into the map's list)
        static LLCachedControl<bool> pg(gSavedSettings, "ShowPGSims", true), mature(gSavedSettings, "ShowMatureSims", false),
            adult(gSavedSettings, "ShowAdultSims", false);
        U32 scope = DFQ_DWELL_SORT; // (as Search's Places: its ratings, the busiest first)
        if (gAgent.wantsPGOnly())
            scope |= DFQ_PG_SIMS_ONLY;
        if (pg)
            scope |= DFQ_INC_PG;
        if (mature && gAgent.canAccessMature())
            scope |= DFQ_INC_MATURE;
        if (adult && gAgent.canAccessAdult())
            scope |= DFQ_INC_ADULT;
        mPlacesQuery.generate();
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_DirPlacesQuery);
        msg->nextBlockFast(_PREHASH_AgentData);
        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
        msg->nextBlockFast(_PREHASH_QueryData);
        msg->addUUIDFast(_PREHASH_QueryID, mPlacesQuery);
        msg->addStringFast(_PREHASH_QueryText, text);
        msg->addU32Fast(_PREHASH_QueryFlags, scope);
        msg->addS8Fast(_PREHASH_Category, LLParcel::C_ANY);
        msg->addStringFast(_PREHASH_SimName, "");
        msg->addS32Fast(_PREHASH_QueryStart, 0);
        gAgent.sendReliableMessage();
        mListDirty = mSceneDirty = true;
    }
    void stopSearch()
    {
        forgetPlaces();
        mSent.clear();
        if (mCardOn && (mSel.pick == sswm::Pick::Place || mSel.pick == sswm::Pick::Region))
        {
            mCardOn = false;
            dirty("cardOn");
        }
        mListDirty = mSceneDirty = true;
    }
    void forgetPlaces()
    {
        if (LLRemoteParcelInfoProcessor::instanceExists())
            for (const Entry& e : mPlaces)
                LLRemoteParcelInfoProcessor::getInstance()->removeObserver(e.id, this);
        mPlaces.clear();
        mPlacesQuery.setNull();
    }
    // A friend's profile picture (as People shows it; "none": their initials meanwhile).
    std::string friendPic(const LLUUID& id, float sizeDp)
    {
        const float       d   = dp();
        const std::string src = ssnewui::avatarPictureSource(id, sizeDp * sizeDp * d * d);
        return src.empty() ? std::string("none") : "llavatar('" + src + "')";
    }
    // A picture's decorator ("none" when it is not here yet).
    std::string picOf(LLViewerTexture* tex, float sizeDp)
    {
        if (!tex)
            return "none";
        const float       d   = dp();
        const std::string src = SSRmlUiAtlas::instance().viewerImageSource(tex, sizeDp * sizeDp * d * d);
        return src.empty() ? std::string("none") : "llphoto('" + src + "')";
    }
    std::string regionPic(const LLVector3d& origin, float sizeDp)
    {
        bool pending = false;
        LLViewerFetchedTexture* tex = LLWorldMap::getInstance()->peekObjectsTile(U32(origin.mdV[VX] / REGION_WIDTH_METERS),
                                                                                 U32(origin.mdV[VY] / REGION_WIDTH_METERS), 1, pending);
        return tex && !pending && tex->hasTextureData() ? picOf(tex, sizeDp) : std::string("none");
    }
    std::string placePic(const LLUUID& snap, float sizeDp)
    {
        return snap.isNull() ? std::string("none")
                             : picOf(LLViewerTextureManager::getFetchedTexture(snap, FTT_DEFAULT, true, LLGLTexture::BOOST_UI), sizeDp);
    }
    // The results: Regions (the map's regions whose name holds the query), then Places, lettered.
    void searchRows(std::vector<Entry>& entries, std::vector<Row>& rows)
    {
        std::vector<Entry> regions;
        for (const auto& [handle, sim] : LLWorldMap::getInstance()->getRegionMap())
        {
            if (!sim || !sswm::nameMatches(sim->getName(), mSent))
                continue;
            Entry e;
            e.pick    = sswm::Pick::Region;
            e.name    = sim->getName();
            e.pos     = sim->getGlobalOrigin() + LLVector3d(REGION_WIDTH_METERS * .5, REGION_WIDTH_METERS * .5, 0.0);
            e.havePos = true;
            e.rating  = sim->getAccessString();
            e.sub     = sswm::regionSub(e.rating, sim->getAgentCount());
            e.letter  = 'R';
            regions.push_back(e);
        }
        std::stable_sort(regions.begin(), regions.end(), [&](const Entry& a, const Entry& b)
                         { // (an exact name first, then the alphabet)
                             const bool ea = LLStringUtil::compareInsensitive(a.name, mSent) == 0, eb = LLStringUtil::compareInsensitive(b.name, mSent) == 0;
                             return ea != eb ? ea : LLStringUtil::compareDict(a.name, b.name) < 0;
                         });
        if (regions.size() > kRegionsMost)
            regions.resize(kRegionsMost);
        auto group = [&](const char* head, const std::vector<Entry>& list, bool region)
        {
            if (list.empty())
                return;
            entries.push_back(Entry());
            rows.push_back({ head, std::to_string(list.size()), "", "none", 3, false });
            for (Entry e : list)
            {
                e.letter = region ? 'R' : 'P';
                rows.push_back({ e.name, e.sub, "", region ? regionPic(e.pos, 30.f) : placePic(e.snap, 30.f), 4, false });
                entries.push_back(std::move(e));
            }
        };
        group("Regions", regions, true);
        group("Places", mPlaces, false);
        set(mHead, Rml::String(), "head");
        const bool waiting = LLTimer::getTotalSeconds() - mSearchedAt < 5.0;
        set(mEmpty, Rml::String(waiting ? "Searching\xe2\x80\xa6" : "Nothing found by that name."), "emptyText");
    }

    // ---- what is picked ----
    void select(const Entry& e, bool centre, bool glide = false)
    {
        mSel    = e;
        mCardOn = true;
        dirty("cardOn");
        if (centre && e.havePos)
            glide ? glideTo(d2(e.pos)) : void(mView.centre = d2(e.pos));
        if (e.pick == sswm::Pick::Landmark && !e.havePos)
            mPendingLandmark = e.asset;
        mSceneDirty = true;
        mListDirty  = true;
    }

    void landmarkArrived()
    {
        if (!gLandmarkList.assetExists(mPendingLandmark))
        {
            gLandmarkList.getAsset(mPendingLandmark); // (asks for it)
            return;
        }
        LLLandmark* lm = gLandmarkList.getAsset(mPendingLandmark);
        LLVector3d  pos;
        if (!lm || !lm->getGlobalPos(pos))
            return; // (its region's handle comes later)
        mPendingLandmark.setNull();
        if (mSel.pick == sswm::Pick::Landmark)
        {
            mSel.pos     = pos;
            mSel.havePos = true;
            glideTo(d2(pos));
            mSceneDirty  = true;
            mListDirty   = true;
        }
    }

    void bindCard()
    {
        if (!mCardOn)
            return;
        set(mCardTracked, tracked(), "cardTracked");
        const bool friendOf = mSel.pick == sswm::Pick::Friend;
        set(mCardFriend, friendOf, "cardFriend");
        set(mCardIni, Rml::String(friendOf ? sswm::initials(mSel.name) : std::string()), "cardIni");
        set(mCardIcon, Rml::String(mSel.pick == sswm::Pick::Landmark ? "lm" : "pin"), "cardIcon");
        set(mCardPic, Rml::String(friendOf                          ? friendPic(mSel.id, 40.f)
                                  : mSel.pick == sswm::Pick::Place  ? placePic(mSel.snap, 40.f)
                                  : mSel.pick == sswm::Pick::Region ? regionPic(mSel.pos, 40.f)
                                                                    : std::string("none")),
            "cardPic");
        std::string name = mSel.name, sub, line;
        if (mSel.pick == sswm::Pick::Place || mSel.pick == sswm::Pick::Region)
        {
            // a place: its region and rating, the first line of its description; a region: its rating and people
            sub  = mSel.pick == sswm::Pick::Place ? (mSel.rating.empty() ? mSel.sub : mSel.sub + " \xc2\xb7 " + mSel.rating) : mSel.sub;
            line = mSel.desc;
        }
        else if (mSel.havePos)
        {
            if (const LLSimInfo* sim = LLWorldMap::getInstance()->simInfoFromPosGlobal(mSel.pos))
            {
                const LLVector3d local = mSel.pos - sim->getGlobalOrigin();
                line = sswm::cardCoords(F32(local.mdV[VX]), F32(local.mdV[VY]), F32(local.mdV[VZ]), sim->getAccessString());
                if (name.empty())
                    name = sim->getName();
                else if (name != sim->getName())
                    sub = sim->getName();
            }
        }
        if (!RlvActions::canShowLocation() && !friendOf && mSel.pick != sswm::Pick::Place && mSel.pick != sswm::Pick::Region)
        {
            sub.clear();
            line.clear();
        }
        set(mCardName, Rml::String(name.empty() ? std::string("This spot") : name), "cardName");
        set(mCardSub, Rml::String(sub), "cardSub");
        set(mCardLine, Rml::String(line), "cardLine");
    }

    void teleport()
    {
        if (mSel.pick == sswm::Pick::Landmark && mSel.asset.notNull())
            gAgent.teleportViaLandmark(mSel.asset);
        else if (mSel.havePos)
            gAgent.teleportViaLocation(mSel.pos);
    }

    // What is picked is what Show the way shows (its button then stops it).
    bool tracked() const
    {
        switch (LLTracker::getTrackingStatus())
        {
            case LLTracker::TRACKING_AVATAR:
                return mSel.pick == sswm::Pick::Friend && LLAvatarTracker::instance().getAvatarID() == mSel.id;
            case LLTracker::TRACKING_LANDMARK:
                return mSel.pick == sswm::Pick::Landmark && LLTracker::getTrackedLandmarkAssetID() == mSel.asset;
            case LLTracker::TRACKING_LOCATION:
            {
                const LLVector3d t = LLTracker::getTrackedPositionGlobal();
                return mSel.havePos && std::hypot(t.mdV[VX] - mSel.pos.mdV[VX], t.mdV[VY] - mSel.pos.mdV[VY]) < 1.0;
            }
            default:
                return false;
        }
    }

    // The map opens with what Show the way shows picked (nothing else picked), so it can be stopped (owner, 2026-12-15).
    void pickTracked()
    {
        if (mCardOn)
            return;
        Entry e;
        e.name = LLTracker::getLabel();
        switch (LLTracker::getTrackingStatus())
        {
            case LLTracker::TRACKING_AVATAR:
                e.pick = sswm::Pick::Friend;
                e.id   = LLAvatarTracker::instance().getAvatarID();
                break;
            case LLTracker::TRACKING_LANDMARK:
                e.pick  = sswm::Pick::Landmark;
                e.asset = LLTracker::getTrackedLandmarkAssetID();
                break;
            case LLTracker::TRACKING_LOCATION: e.pick = sswm::Pick::Spot; break;
            default: return;
        }
        const LLVector3d at = LLTracker::getTrackedPositionGlobal();
        e.pos     = at;
        e.havePos = !at.isExactlyZero();
        select(e, false);
    }

    void showTheWay()
    {
        if (tracked())
        {
            LLTracker::stopTracking(false);
            return;
        }
        if (mSel.pick == sswm::Pick::Friend)
            LLTracker::trackAvatar(mSel.id, mSel.name);
        else if (mSel.pick == sswm::Pick::Landmark)
            LLTracker::trackLandmark(mSel.asset, mSel.id, mSel.name);
        else if (mSel.havePos)
            LLTracker::trackLocation(mSel.pos, mSel.name, "");
        const LLVector3d at = mSel.havePos ? mSel.pos : LLTracker::getTrackedPositionGlobal();
        if (!at.isExactlyZero())
            turnToward(at);
    }

    // Show the way: the camera turns toward it once, smoothly (owner, 2026-12-15): as the arrow keys turn it (you
    // turn with it; seated or out of your body, it goes round), in mouselook you turn.
    static void turnToward(const LLVector3d& target)
    {
        const LLVector3d d  = target - gAgentCamera.getCameraPositionGlobal();
        const LLVector3  at = LLViewerCamera::getInstance()->getAtAxis();
        const F32        ax = at.mV[VX], ay = at.mV[VY], bx = F32(d.mdV[VX]), by = F32(d.mdV[VY]);
        if (bx * bx + by * by < 4.f || ax * ax + ay * ay < 1e-4f)
            return; // (there already, or looking straight down)
        const F32 angle = std::atan2(ax * by - ay * bx, ax * bx + ay * by);
        if (std::fabs(angle) < .02f)
            return;
        const F64 start = LLTimer::getTotalSeconds();
        auto      done  = std::make_shared<F32>(0.f);
        doOnIdleRepeating([start, angle, done]
        {
            const F64 t    = std::min<F64>(1.0, (LLTimer::getTotalSeconds() - start) / kTurnS);
            const F32 k    = F32(1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t));
            const F32 step = angle * k - *done;
            *done += step;
            if (gAgentCamera.cameraMouselook())
                gAgent.yaw(step);
            else
                gAgentCamera.cameraOrbitAround(step);
            return t >= 1.0;
        });
    }

    // A pick glides the map there: from where it is, or from a view and a half short of a far one.
    void glideTo(sswm::D2 to)
    {
        const double reach = sswm::kRegionM / double(std::max(mView.pxPerRegion, 1.f)) * double(std::max(mSize.x, mSize.y)) * 1.5;
        mGlideFrom   = sswm::glideFrom(mView.centre, to, reach);
        mGlideTo     = to;
        mGlideAt     = LLTimer::getTotalSeconds();
        mGliding     = true;
        mView.centre = mGlideFrom;
        mSceneDirty  = true;
    }

    // A click on what is picked again: it is unpicked (and Show the way to it stops).
    void unselect()
    {
        if (tracked())
            LLTracker::stopTracking(false);
        mCardOn = false;
        dirty("cardOn");
        mSceneDirty = mListDirty = true;
    }

    // The friend whose initials are at `at` on the map, else -1.
    int markAt(sswm::P2 at) const
    {
        for (size_t i = 0; i < mMarkIds.size(); ++i)
        {
            const auto it = SSFriendLocations::instance().where().find(mMarkIds[i]);
            if (it == SSFriendLocations::instance().where().end())
                continue;
            const sswm::P2 p = sswm::toView(mView, d2(it->second));
            if (std::hypot(p.x - at.x, p.y - at.y) <= kMarkHitDp)
                return int(i);
        }
        return -1;
    }

    void cardMenu(float xDp, float yDp)
    {
        std::vector<ssparts::MenuRow> rows;
        const Entry                   e = mSel;
        for (const std::string& label : sswm::card(e.pick == sswm::Pick::Landmark || e.pick == sswm::Pick::Region ? sswm::Pick::Spot : e.pick).more)
        {
            ssparts::MenuRow r;
            r.label = label;
            if (label == "Copy link")
            {
                r.off = !e.havePos || !RlvActions::canShowLocation();
                r.run = [e] { ssNewUIMapCopyLink(e.pos); };
            }
            else if (label == "Profile")
                r.run = [e] { LLAvatarActions::showProfile(e.id); };
            else if (label == "Send message")
                r.run = [e] { LLAvatarActions::startIM(e.id); };
            else if (label == "About this place")
            {
                r.off = e.id.isNull();
                r.run = [e]
                {
                    LLSD key;
                    key["type"] = "remote_place";
                    key["id"]   = e.id;
                    LLFloaterSidePanelContainer::showPanel("places", key);
                };
            }
            else if (label == "About this land")
            {
                r.off = !e.havePos || !LLWorld::getInstance()->getRegionFromPosGlobal(e.pos); // (only regions you are connected to)
                r.run = [e] { ssNewUIMapAboutLand(e.pos); };
            }
            else
                r.off = true;
            rows.push_back(std::move(r));
        }
        showMenu(std::move(rows), xDp, yDp);
    }

    // The right button on the map: this spot's actions (as the mini map's).
    void spotMenu(const LLVector3d& pos, float xDp, float yDp)
    {
        std::vector<ssparts::MenuRow> rows(3);
        rows[0].label = "About this land";
        rows[0].off   = !LLWorld::getInstance()->getRegionFromPosGlobal(pos);
        rows[0].run   = [pos] { ssNewUIMapAboutLand(pos); };
        rows[1].label = "Copy link to this spot";
        rows[1].off   = !RlvActions::canShowLocation();
        rows[1].run   = [pos] { ssNewUIMapCopyLink(pos); };
        rows[2].label = "Add a mark here";
        rows[2].run   = [pos] { ssNewUIMapAddMark(pos); };
        showMenu(std::move(rows), xDp, yDp);
    }

    // ---- the chips ----
    void bindChips()
    {
        set(mPeople, bool(gSavedSettings.getBOOL("MapShowPeople")), "people");
        set(mEvents, bool(gSavedSettings.getBOOL("MapShowEvents")), "events");
        set(mSale, bool(gSavedSettings.getBOOL("MapShowLandForSale")), "sale");
    }

    void chipsMenu(float xDp, float yDp)
    {
        std::vector<ssparts::MenuRow> rows;
        for (const sswm::Chip& c : sswm::moreChips())
        {
            ssparts::MenuRow r;
            r.label             = c.label;
            r.check             = true;
            r.on                = gSavedSettings.getBOOL(c.setting);
            const std::string s = c.setting;
            r.run               = [s] { gSavedSettings.setBOOL(s, !gSavedSettings.getBOOL(s)); };
            rows.push_back(std::move(r));
        }
        showMenu(std::move(rows), xDp, yDp);
        mSceneDirty = true;
    }

    // ---- the map ----
    // A point inside the map element (dp from its top left) from a mouse event; false when it has no size.
    bool mapPoint(const Rml::Event& ev, sswm::P2& at) const
    {
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        if (!pointerIn(ev, "wmap", x, y, w, h) || w <= 0.f || h <= 0.f)
            return false;
        at = { x - w * .5f, y - h * .5f }; // (from its centre, as sswm takes it)
        return true;
    }
    // An element's top left in the window's own dp (a menu's place).
    void winPoint(const Rml::Event& ev, float& xDp, float& yDp) const
    {
        const float d = dp();
        xDp = (ev.GetParameter<float>("mouse_x", 0.f) - (doc ? doc->GetAbsoluteLeft() : 0.f)) / d;
        yDp = (ev.GetParameter<float>("mouse_y", 0.f) - (doc ? doc->GetAbsoluteTop() : 0.f)) / d;
    }

    void compose()
    {
        ssmap::MapElement* el = mapEl();
        if (!el)
            return;
        const float d = dp();
        const float w = el->GetClientWidth() / d, h = el->GetClientHeight() / d;
        mSize         = { w, h };
        ssmap::Scene sc;
        if (w <= 0.f || h <= 0.f)
        {
            el->setScene(sc);
            return;
        }
        LLWorldMap* world = LLWorldMap::getInstance();
        // the sea under all
        ssmap::Quad sea;
        sea.corners[0] = { 0.f, 0.f };
        sea.corners[1] = { w, 0.f };
        sea.corners[2] = { w, h };
        sea.corners[3] = { 0.f, h };
        sea.tint       = kSea;
        sc.quads.push_back(sea);

        // the map server's tiles at the level the zoom wants (coarser past the budget)
        const std::vector<sswm::TileRef> tiles = sswm::tiles(mView, { w, h });
        const int level = tiles.empty() ? sswm::mipLevel(mView.pxPerRegion) : tiles.front().level;
        if (!tiles.empty())
        {
            U32 x0 = U32_MAX, y0 = U32_MAX, x1 = 0, y1 = 0;
            for (const sswm::TileRef& t : tiles)
            {
                x0 = llmin(x0, t.gx);
                y0 = llmin(y0, t.gy);
                x1 = llmax(x1, t.gx);
                y1 = llmax(y1, t.gy);
            }
            world->setWantedTiles(level, x0, y0, x1, y1);
        }
        // while they load, the tiles already here at other levels stand in (else a zoom out blanked the regions)
        std::vector<sswm::TileRef> drawn;
        bool                       complete = !tiles.empty();
        for (const sswm::TileRef& t : tiles)
        {
            bool pending = false;
            LLViewerFetchedTexture* tex = world->peekObjectsTile(t.gx, t.gy, level, pending);
            complete = complete && tex && !pending && tex->hasTextureData();
        }
        if (!complete)
            for (int l : sswm::standInLevels(level))
            {
                std::vector<sswm::TileRef> more = sswm::tilesAt(mView, { w, h }, l);
                if (more.size() <= sswm::kStandInMost)
                    drawn.insert(drawn.end(), more.begin(), more.end());
            }
        drawn.insert(drawn.end(), tiles.begin(), tiles.end());
        for (const sswm::TileRef& t : drawn)
        {
            bool                    pending = false;
            LLViewerFetchedTexture* tex     = world->peekObjectsTile(t.gx, t.gy, t.level, pending);
            if (!tex || pending || !tex->hasTextureData())
                continue;
            const F32         px  = t.size.x * d;
            const std::string src = SSRmlUiAtlas::instance().viewerImageSource(tex, px * px);
            if (src.empty())
                continue;
            ssmap::Quad q;
            q.source     = src;
            q.corners[0] = { t.at.x, t.at.y };
            q.corners[1] = { t.at.x + t.size.x, t.at.y };
            q.corners[2] = { t.at.x + t.size.x, t.at.y + t.size.y };
            q.corners[3] = { t.at.x, t.at.y + t.size.y };
            // (the picture's top row is north, as RmlUi draws any picture: a v flip mirrored each tile, and a
            // coarser tile's rows of regions swapped, the stand-ins then showing apart from the tiles over them)
            sc.quads.push_back(q);
        }

        // what the loader fetches: the regions in view while they are close enough to name
        const sswm::D2 sw = sswm::spotAt(mView, { -w * .5f, h * .5f }), ne = sswm::spotAt(mView, { w * .5f, -h * .5f });
        const S32 gx0 = llmax(0, S32(std::floor(sw.x / REGION_WIDTH_METERS)) - 1), gy0 = llmax(0, S32(std::floor(sw.y / REGION_WIDTH_METERS)) - 1);
        const S32 gx1 = S32(std::floor(ne.x / REGION_WIDTH_METERS)) + 1, gy1 = S32(std::floor(ne.y / REGION_WIDTH_METERS)) + 1;
        std::vector<U64> visible;
        const bool       close = level <= kSimInfoLevel;
        if (close)
            for (S32 gy = gy0; gy <= gy1; ++gy)
                for (S32 gx = gx0; gx <= gx1; ++gx)
                    visible.push_back(grid_to_region_handle(U32(gx), U32(gy)));
        world->setWantedView(level, mView.pxPerRegion * d, visible, close, gx0, gy0, gx1, gy1);

        const sswm::P2 c{ w * .5f, h * .5f };
        auto onMap = [&](const LLVector3d& p)
        {
            const sswm::P2 v = sswm::toView(mView, d2(p));
            return ssmap::V2{ v.x + c.x, v.y + c.y };
        };
        auto inView = [&](ssmap::V2 p, float m) { return p.x >= -m && p.y >= -m && p.x <= w + m && p.y <= h + m; };

        std::vector<Label> names;
        const bool showPeople = gSavedSettings.getBOOL("MapShowPeople"), showEvents = gSavedSettings.getBOOL("MapShowEvents");
        const bool showSale = gSavedSettings.getBOOL("MapShowLandForSale"), showHubs = gSavedSettings.getBOOL("MapShowInfohubs");
        const bool showMature = gSavedSettings.getBOOL("ShowMatureEvents"), showAdult = gSavedSettings.getBOOL("ShowAdultEvents");
        static LLUIColor dotColor = LLUIColorTable::instance().getColor("MapAvatarColor", LLColor4::green);
        const ssmap::RGBA dot = rgba(dotColor), edge{ 0, 0, 0, 170 };
        const auto&       friends = SSFriendLocations::instance().where();
        auto icon = [&](const char* image, ssmap::V2 at)
        {
            LLUIImagePtr img = LLUI::getUIImage(image);
            const SSRmlUiAtlas::Entry* e = img ? SSRmlUiAtlas::instance().find(img.get()) : nullptr;
            if (!e || !e->ok)
                return;
            const float k = float(SSRmlUiAtlas::kSize), r = kIconDp * .5f;
            ssmap::Quad q;
            q.source     = "llui:atlas";
            q.corners[0] = { at.x - r, at.y - r };
            q.corners[1] = { at.x + r, at.y - r };
            q.corners[2] = { at.x + r, at.y + r };
            q.corners[3] = { at.x - r, at.y + r };
            q.uv[0]      = { e->x / k, e->y / k };
            q.uv[1]      = { (e->x + e->w) / k, e->y / k };
            q.uv[2]      = { (e->x + e->w) / k, (e->y + e->h) / k };
            q.uv[3]      = { e->x / k, (e->y + e->h) / k };
            sc.quads.push_back(q);
        };
        if (close)
        {
            for (S32 gy = gy0; gy <= gy1; ++gy)
                for (S32 gx = gx0; gx <= gx1; ++gx)
                {
                    const U64  handle = grid_to_region_handle(U32(gx), U32(gy));
                    LLSimInfo* sim    = world->simInfoFromHandle(handle);
                    if (!sim)
                        continue;
                    const ssmap::V2 nw = onMap(sim->getGlobalOrigin() + LLVector3d(0.0, REGION_WIDTH_METERS, 0.0));
                    if (sswm::namesShown(mView.pxPerRegion) && inView(nw, 0.f) && names.size() < 160)
                        names.push_back({ dpStr(nw.x + 5.f), dpStr(nw.y + 4.f), sim->getName() });
                    auto items = [&](const LLSimInfo::item_info_list_t& list, const char* image)
                    {
                        for (const LLItemInfo& it : list)
                            if (const ssmap::V2 at = onMap(it.getGlobalPosition()); inView(at, kIconDp))
                                icon(image, at);
                    };
                    if (showHubs)
                        items(sim->getInfoHub(), "map_infohub.tga");
                    if (showSale)
                        items(sim->getLandForSale(), "icon_for_sale.tga");
                    if (showEvents)
                    {
                        items(sim->getPGEvent(), "Parcel_PG_Dark");
                        if (showMature)
                            items(sim->getMatureEvent(), "Parcel_M_Dark");
                        if (showAdult)
                            items(sim->getAdultEvent(), "Parcel_R_Dark");
                    }
                    // people where you are not connected: the map server's counts (connected: the dots below)
                    if (showPeople && !LLWorld::getInstance()->getRegionFromHandle(handle))
                        for (const LLItemInfo& it : sim->getAgentLocation())
                            if (const ssmap::V2 at = onMap(it.getGlobalPosition()); inView(at, 4.f))
                                sc.markers.push_back({ at, it.getCount() > 1 ? 4.f : 3.f, dot, edge, ssmap::Kind::Dot, 0.f });
                }
            if (showPeople)
            {
                uuid_vec_t              ids;
                std::vector<LLVector3d> positions;
                LLWorld::getInstance()->getAvatars(&ids, &positions, gAgent.getPositionGlobal());
                for (size_t i = 0; i < ids.size(); ++i)
                    if (ids[i] != gAgent.getID() && !friends.count(ids[i]))
                        if (const ssmap::V2 at = onMap(positions[i]); inView(at, 4.f))
                            sc.markers.push_back({ at, 3.f, dot, edge, ssmap::Kind::Dot, 0.f });
            }
        }
        // what is picked, when it is not a friend (their initials show it)
        if (mCardOn && mSel.havePos && mSel.pick != sswm::Pick::Friend)
        {
            const ssmap::V2 at = onMap(mSel.pos);
            sc.markers.push_back({ at, 7.f, rgba(LLUIColorTable::instance().getColor("MapTrackColor", LLColor4::red)), { 255, 255, 255, 255 },
                                   ssmap::Kind::Dot, 0.f });
        }
        // you
        {
            const LLVector3 at = LLViewerCamera::getInstance()->getAtAxis();
            sc.markers.push_back({ onMap(gAgent.getPositionGlobal()), 7.f, { 255, 255, 255, 255 }, edge, ssmap::Kind::Arrow,
                                   std::atan2(at.mV[VX], at.mV[VY]) });
        }
        el->setScene(std::move(sc));

        if (names != mNames)
        {
            mNames = std::move(names);
            dirty("names");
        }
        // your friends' initials
        std::vector<Mark> marks;
        mMarkIds.clear();
        if (mTab == 0)
            for (const auto& [id, pos] : friends)
            {
                const ssmap::V2 at = onMap(pos);
                if (!inView(at, 0.f))
                    continue;
                std::string name;
                for (const Entry& e : mEntries)
                    if (e.id == id)
                        name = e.name;
                marks.push_back({ dpStr(at.x), dpStr(at.y), sswm::initials(name), name, friendPic(id, 30.f),
                                  mCardOn && mSel.pick == sswm::Pick::Friend && mSel.id == id });
                mMarkIds.push_back(id);
            }
        if (marks != mMarks)
        {
            mMarks = std::move(marks);
            dirty("marks");
        }
        // the search's lettered pins, the selected one filled
        std::vector<Pin> pins;
        mPinIdx.clear();
        for (size_t i = 0; i < mEntries.size(); ++i)
        {
            const Entry& e = mEntries[i];
            if (!e.letter || !e.havePos)
                continue;
            const ssmap::V2 at = onMap(e.pos);
            if (!inView(at, 0.f))
                continue;
            pins.push_back({ dpStr(at.x), dpStr(at.y), std::string(1, e.letter),
                             mCardOn && e.pick == mSel.pick && e.id == mSel.id && e.name == mSel.name });
            mPinIdx.push_back(i);
        }
        if (pins != mPins)
        {
            mPins = std::move(pins);
            dirty("pins");
        }
        changed = true; // (the map's mesh itself may have changed: the element rebuilt it)
    }

    void onEvent(Rml::Event& ev, const std::string& what, int n)
    {
        float x = 0.f, y = 0.f;
        if (what == "tab")
        {
            if (n != mTab)
            {
                set(mTab, n, "tab");
                mListDirty = mSceneDirty = true;
            }
        }
        else if (what == "clear")
            set(mQuery, Rml::String(), "query");
        else if (what == "row")
        {
            if (n >= 0 && size_t(n) < mEntries.size())
                select(mEntries[size_t(n)], true, true);
        }
        else if (what == "rowdown" || what == "markdown")
        {
            // a right-click on a friend (their row or their initials): their menu, as everywhere else
            LLUUID id;
            if (what == "rowdown" && n >= 0 && size_t(n) < mEntries.size() && mEntries[size_t(n)].pick == sswm::Pick::Friend)
                id = mEntries[size_t(n)].id;
            else if (what == "markdown" && n >= 0 && size_t(n) < mMarkIds.size())
                id = mMarkIds[size_t(n)];
            if (buttonOf(ev) == 1 && id.notNull())
            {
                SSNewUIPerson::instance().openMenu(id, ev, ssperson::List::Contacts);
                ev.StopPropagation();
            }
        }
        else if (what == "pin")
        {
            if (n >= 0 && size_t(n) < mPinIdx.size() && mPinIdx[size_t(n)] < mEntries.size())
                select(mEntries[mPinIdx[size_t(n)]], false);
        }
        else if (what == "mark")
        {
            if (n >= 0 && size_t(n) < mMarkIds.size())
                for (const Entry& e : mEntries)
                    if (e.id == mMarkIds[size_t(n)])
                        select(e, true);
        }
        else if (what == "chip")
        {
            const auto chips = sswm::chips();
            if (n >= 0 && size_t(n) < chips.size())
                gSavedSettings.setBOOL(chips[size_t(n)].setting, !gSavedSettings.getBOOL(chips[size_t(n)].setting));
            mSceneDirty = true;
        }
        else if (what == "chips" || what == "more")
        {
            Rml::Element* b = ev.GetCurrentElement();
            const float   d = dp();
            if (b && doc)
            {
                x = (b->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / d;
                y = (b->GetAbsoluteTop() + b->GetOffsetHeight() - doc->GetAbsoluteTop()) / d + 4.f;
            }
            what == "chips" ? chipsMenu(x, y) : cardMenu(x, y);
        }
        else if (what == "zoom")
            zoomBy(n * 2, { 0.f, 0.f });
        else if (what == "me")
            glideTo(d2(gAgent.getPositionGlobal()));
        else if (what == "teleport")
            teleport();
        else if (what == "way")
            showTheWay();
        else if (what == "down")
        {
            mDragged = false;
            sswm::P2 at;
            if (buttonOf(ev) == 1 && mapPoint(ev, at))
            {
                winPoint(ev, x, y);
                if (const int m = markAt(at); m >= 0)
                    SSNewUIPerson::instance().openMenu(mMarkIds[size_t(m)], ev, ssperson::List::Contacts);
                else
                    spotMenu(toGlobal(sswm::spotAt(mView, at)), x, y);
            }
        }
        else if (what == "dragstart")
        {
            mDragging  = true;
            mDragged   = false;
            mGliding   = false;
            mDragFrom  = { ev.GetParameter<float>("mouse_x", 0.f), ev.GetParameter<float>("mouse_y", 0.f) };
            mDragStart = mView.centre;
        }
        else if (what == "drag" || what == "dragend")
        {
            if (mDragging)
            {
                const float d  = dp();
                const float dx = (ev.GetParameter<float>("mouse_x", 0.f) - mDragFrom.x) / d, dy = (ev.GetParameter<float>("mouse_y", 0.f) - mDragFrom.y) / d;
                if (std::abs(dx) + std::abs(dy) >= 4.f)
                    mDragged = true;
                if (mDragged)
                {
                    const double m = sswm::kRegionM / double(mView.pxPerRegion);
                    mView.centre   = { mDragStart.x - double(dx) * m, mDragStart.y + double(dy) * m };
                }
                if (what == "dragend")
                    mDragging = false;
            }
        }
        else if (what == "click")
        {
            if (mDragged)
                mDragged = false;
            else if (sswm::P2 at; buttonOf(ev) == 0 && mapPoint(ev, at))
                clickAt(at);
        }
        else if (what == "wheel")
        {
            // toward you: farther, away: closer (as the mini map, the classic way round)
            const int clicks = -int(std::lround(ev.GetParameter<float>("wheel_delta_y", 0.f)));
            sswm::P2  at;
            if (clicks && mapPoint(ev, at))
                zoomBy(clicks, at);
            ev.StopPropagation();
        }
        mSceneDirty = true;
        changed     = true;
    }

    static LLVector3d toGlobal(sswm::D2 s) { return LLVector3d(s.x, s.y, 0.0); }

    void zoomBy(int clicks, sswm::P2 at)
    {
        mGliding = false;
        mView    = sswm::zoom(mView, clicks, at);
    }

    // A click on the map: a friend's initials near it, else the spot.
    void clickAt(sswm::P2 at)
    {
        if (const int m = markAt(at); m >= 0)
        {
            for (const Entry& e : mEntries)
                if (e.id == mMarkIds[size_t(m)])
                    return select(e, false);
        }
        if (mCardOn && mSel.havePos && mSel.pick != sswm::Pick::Friend)
        {
            const sswm::P2 p = sswm::toView(mView, d2(mSel.pos));
            if (std::hypot(p.x - at.x, p.y - at.y) <= kDotHitDp)
                return unselect();
        }
        Entry e;
        e.pick    = sswm::Pick::Spot;
        e.pos     = toGlobal(sswm::spotAt(mView, at));
        // the ground's height where you are connected, else the classic map's 0 (a teleport lands on the ground)
        if (LLViewerRegion* r = LLWorld::getInstance()->getRegionFromPosGlobal(e.pos))
            e.pos.mdV[VZ] = r->getLandHeightRegion(r->getPosRegionFromGlobal(e.pos));
        e.havePos = true;
        select(e, false);
    }

    // ---- state ----
    sswm::View         mView;
    sswm::P2           mSize;
    std::vector<Entry> mEntries;
    std::vector<LLUUID> mMarkIds;
    std::vector<size_t> mPinIdx;
    std::vector<Entry>  mPlaces;   // the places search found (their spots come one by one)
    LLUUID              mPlacesQuery;
    std::string         mTyped, mSent; // what the field held last; what was searched for (empty: the tabs show)
    F64                 mTypedAt = 0.0, mSearchedAt = 0.0;
    Entry              mSel;
    LLUUID             mPendingLandmark;
    Rml::Vector2f      mDragFrom;
    sswm::D2           mDragStart;
    bool               mDragging = false, mDragged = false;
    sswm::D2           mGlideFrom, mGlideTo;
    F64                mGlideAt = 0.0;
    bool               mGliding = false;
    bool               mSceneDirty = true, mListDirty = true;
    F64                mNextScene = 0.0, mNextList = 0.0;
    Rml::String        mListQuery;
    // bound
    Rml::String        mQuery, mHead, mEmpty, mCardIni, mCardIcon, mCardName, mCardSub, mCardLine;
    int                mTab = 0, mCount = 0;
    std::vector<Row>   mRows;
    std::vector<Label> mNames;
    std::vector<Mark>  mMarks;
    std::vector<Pin>   mPins;
    Rml::String        mCardPic = "none";
    bool               mSearching = false;
    bool               mPeople = true, mEvents = false, mSale = false, mCardOn = false, mCardFriend = false, mCardTracked = false;
};
} // namespace

// Search's places replies (LLFloaterDirectory::processSearchPlacesReply hands each on): the world map's own query.
void ssNewUIWorldMapPlacesReply(LLMessageSystem* msg)
{
    if (gOpen && msg)
        gOpen->placesReply(msg);
}

void ssNewUIRegisterWorldMap(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = "world_map";
    k.title   = "World map";
    k.place   = { 136, 48, 1008, 616 };
    k.minW    = 640;
    k.minH    = 420;
    k.restore = false;
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<WorldMap>(); };
    windows.registerKind(k);
}
