// #703 About this place (boards 27, 27b, 27c, 27d): the native window for the classic About Land floater (LLFloaterLand,
// llfloaterland.cpp), on the window framework (ssnewuiwindow.h), routed from every way classic opens it (the routing table,
// ssnewuiwindowroute.h: the place chip's menu, World, the land's right-click, the toolbar, the navigation bar). What it shows
// and offers is ssnewuilandrules.h (ssland, host-tested); the document SSNewUILandDocs::kLandRml, its model ssnewuilandview.h.
//
// Data: the classic floater's own paths, never a new one. The parcel is the classic floating selection
// (LLViewerParcelMgr::getFloatingParcelSelection), chosen as LLFloaterLand::onOpen chooses it (the parcel selected, or else
// the one you stand on) and held while the window is open (the land stays selected, as the classic floater holds it); its
// properties, dwell and lists come as they come for the classic floater (LLViewerParcelMgr::processParcelProperties) and an
// LLParcelObserver says so. Each control is the classic panel's: the same checks (isParcelModifiableByAgent with the panel's
// GP_LAND_* power, the estate's overrides) and the same send (the parcel changed, then sendParcelPropertiesUpdate) at once,
// as classic sends it. Text fields send when you leave them and are never overwritten while you type. The estate's rules
// are the classic covenant request (EstateCovenantRequest) and its reply, handed here too (ssNewUILandCovenant). Buying,
// selling, deeding, abandoning and passes go through the classic windows and questions (startBuyLand, startSellLand,
// startDeedLandToGroup, startReleaseLand, LLPanelLandGeneral::onClickBuyPass); joining and subdividing stay in the land tool.
// "Open classic About Land" opens the classic floater (the routing table's bypass).
#include "llviewerprecompiledheaders.h"

#include "ssnewuiprofilepage.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuilanddocs.h"
#include "ssnewuilandrules.h"
#include "ssnewuilandview.h"
#include "ssnewuitexpicker.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuiavatar.h"
#include "ssnewuichatmarkup.h"
#include "ssrmluiatlas.h"

#include "fsareasearch.h" // #1321: List objects
#include "llagent.h"
#include "llappviewer.h" // gDisconnected
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llcachename.h"
#include "llcallbacklist.h"
#include "llfloaterland.h" // LLPanelLandGeneral::onClickBuyPass (the classic question)
#include "llfloaterreg.h"
#include "llfloaterworldmap.h"
#include "llgroupactions.h"
#include "llnotificationsutil.h"
#include "llparcel.h"
#include "lltexturectrl.h"
#include "lluictrlfactory.h"
#include "llenvironment.h"
#include "llexperiencecache.h"
#include "llfloatereditextdaycycle.h"
#include "llfloaterurlentry.h"
#include "llinventorymodel.h"
#include "llmimetypes.h"
#include "llsettingspicker.h"
#include "llviewercontrol.h"
#include "llfloaterexperiencepicker.h"
#include "llfloateravatarpicker.h"
#include "llfloaterbanduration.h"
#include "llpanelexperiencepicker.h"
#include "llselectmgr.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "llviewerwindow.h"
#include "llrootview.h"
#include "llregionflags.h"
#include "message.h"
#include "rlvactions.h"
#include "roles_constants.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <set>

namespace
{
constexpr F64   kRefreshPeriod = 0.25; // names, the dwell, the picture: 4x a second while open
constexpr F64   kCovenantAgain = 60.0; // classic's COVENANT_REFRESH_TIME_SEC: the estate's rules asked again
constexpr char  kKind[]        = "land";
constexpr float kPanelW = 600.f, kPanelH = 660.f; // boards 27 to 27d

// the window's menus (the view's menuKind: what the open one is for)
enum class Pop
{
    None,
    More,
    Group,
    Category,
    Row,    // a list row's
    AddExp, // Experiences' Add...
    Kind    // the media's kind
};
constexpr S32 kEnvMinArea = 128; // LLPanelEnvironmentInfo::MINIMUM_PARCEL_SIZE
constexpr F64 kEnvSettle = 0.6; // a day slider's change is sent once it has rested this long (classic: on mouse up)

// A slider's value from its change event (a string, or a number).
float realOf(const Rml::Variant& v)
{
    if (v.GetType() == Rml::Variant::STRING)
        return float(std::atof(v.Get<Rml::String>().c_str()));
    return v.Get<float>();
}
// The parcel's media MIME type, the default (none/none) when it has none.
std::string mediaMime(const LLParcel* p)
{
    const std::string& t = p ? p->getMediaType() : LLStringUtil::null;
    return t.empty() ? LLMIMETypes::getDefaultMimeType() : t;
}

std::string decorator(const char* kind, const std::string& source)
{
    return source.empty() ? std::string("none") : std::string(kind) + "('" + source + "')";
}

// The classic Objects tab's messages (llfloaterland.cpp): highlight, return, the auto-return time.
} // namespace
void send_parcel_select_objects(S32 parcel_local_id, U32 return_type, uuid_list_t* return_ids);
void send_return_objects_message(S32 parcel_local_id, S32 return_type, uuid_list_t* owner_ids);
void send_other_clean_time_message(S32 parcel_local_id, S32 other_clean_time);
namespace
{
constexpr F64 kOwnersWait = 30.0; // an owners reply is this window's for this long after it asked (several packets)

// One row of the classic owners list (ParcelObjectOwnersReply).
struct Owner
{
    LLUUID id;
    bool   group = false;
    S32    count = 0;
    U32    time  = 0;
};

// The parcel's data came (properties, the dwell, the lists): the window shows it at the next frame.
class ParcelWatch final : public LLParcelObserver
{
public:
    explicit ParcelWatch(bool& stale) : mStale(stale) {}
    void changed() override { mStale = true; }

private:
    bool& mStale;
};

// The estate's rules as the classic covenant reply gives them (process_covenant_reply, onCovenantLoadComplete): kept for
// the window that opens later, as the classic panel keeps its text.
struct Covenant
{
    LLUUID      region, owner;
    std::string estate, text;
    bool        none = false, came = false;
};
Covenant gCovenant;

// The panel the classic texture picker is handed (its owner): one hidden, disabled panel in the root view for the session,
// so a picker left open after the window closed never points at a deleted view; the UI's teardown deletes it.
LLPanel* pickerHelper()
{
    static LLHandle<LLPanel> sHelper;
    if (LLPanel* p = sHelper.get())
        return p;
    LLPanel::Params params;
    LLPanel*        p = LLUICtrlFactory::create<LLPanel>(params);
    p->setVisible(false);
    p->setEnabled(false);
    if (LLView* root = gViewerWindow ? gViewerWindow->getRootView() : nullptr)
        root->addChild(p);
    sHelper = p->getHandle();
    return p;
}

class LandWindow final : public SSNewUIWindow
{
public:
    LandWindow() : mWatch(mStale)
    {
        mV.loading = true;
        hold();
        LLViewerParcelMgr::getInstance()->addObserver(&mWatch);
        mObserving = true;
    }
    ~LandWindow() override
    {
        *mAlive = false;
        stopObserving();
    }

    const char* rml() const override { return SSNewUILandDocs::kLandRml; }
    const char* model() const override { return "land"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sslandv::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        if (mEnvPending && now >= mEnvCommitAt)
            commitEnvSliders();
        if (now >= mNextRefresh || mStale)
        {
            mNextRefresh = now + kRefreshPeriod;
            mStale       = false;
            refresh(now);
        }
        return false; // (dirty() marks the window changed)
    }
    void mediaChanged() override { mStale = true; }
    void onClosed() override
    {
        *mAlive = false;
        commitFields(); // (a field you were typing in: sent as leaving it would)
        commitEnvSliders();
        ssNewUICloseTexPicker(key);
        if (mEditConn.connected())
            mEditConn.disconnect();
        for (LLHandle<LLFloater>* h : { &mPicker, &mMediaPicker, &mEnvPicker, &mUrlEntry }) // (their answers were this window's)
            if (LLFloater* f = h->get())
                f->closeFloater();
        stopObserving();
        mSel = nullptr; // (the land is let go: deselectUnused clears it when nothing else holds it)
        mClosed = true;
    }
    bool onReturn(Rml::Element* field, MASK) override
    {
        const std::string id = field ? field->GetId() : std::string();
        if (id == "lname")
            commitName();
        else if (id == "lprice" || id == "lhours")
            commitPass(id == "lprice");
        else if (id == "lclean")
            commitClean();
        else if (id == "lmusic")
            commitMusic();
        else if (id == "lmdesc")
            commitMediaDesc();
        else
            return false;
        return true;
    }
    // Opened again (ssNewUIShowLand): the selection may be another parcel now; the window follows it (the floating one).
    void reveal(const std::string& arg) override
    {
        hold();
        mStale = true;
    }

    // The estate's rules came (ssNewUILandCovenant): shown when they are this window's region's.
    void covenantCame() { mStale = true; }

    // The classic floater, once (the bypass), on the same selection.
    void openClassic()
    {
        SSNewUIWindows::instance().close(this);
        SSNewUIClassicWindow classic;
        LLFloaterReg::showInstance("about_land");
    }

private:
    LLParcelSelectionHandle mSel;
    bool                    mStale = true; // (before mWatch: it holds a reference)
    ParcelWatch             mWatch;
    sslandv::View           mV;
    ssparts::Events         mEvents;
    ssland::Place           mPlace;
    ssland::Tab             mTab = ssland::Tab::About;
    bool                    mObserving = false, mClosed = false;
    F64                     mNextRefresh = 0.0, mCovenantAsked = -1.0;
    LLUUID                  mCovenantRegion;
    Pop                     mPop = Pop::None;
    std::string             mSnapKeep;
    std::shared_ptr<bool>   mAlive = std::make_shared<bool>(true);
    // the name and description as last written into the fields (the parcel's), and the parcel they were for
    std::string             mNameShown, mDescShown;
    S32                     mFieldsFor = -1;
    LLUUID                  mFieldsRegion;
    LLHandle<LLFloater>     mPicker;
    std::string             mPriceShown, mHoursShown, mCleanShown; // the pass's and auto return's fields, as last written
    bool                    mPassToGroup = false; // Sell passes: To the group (the window's, as the classic combo's)
    // the lists' selected rows (the board's highlight while its menu is open)
    LLUUID                  mSelAllowed, mSelBanned, mSelExp, mSelOwner;
    // the owners list (the classic Objects tab's request and reply)
    std::vector<Owner>      mOwners;
    F64                     mOwnersAskedAt = -1.0;
    bool                    mOwnersFirst = false, mOwnersCame = false;
    S32                     mOwnersFor = -1;
    std::set<LLUUID>        mExpAsked;
    // Sound & media: the fields as last written, the texture's thumbnail, the classic pickers asked
    std::string             mMusicShown, mMediaDescShown, mThumbKeep;
    LLHandle<LLFloater>     mMediaPicker, mUrlEntry;
    // Environment (the classic panel's): the parcel's, asked when its tab shows, kept with the parcel's version
    LLEnvironment::EnvironmentInfo::ptr_t mEnv;
    S32                     mEnvFor = INVALID_PARCEL_ID, mEnvVersion = INVALID_PARCEL_ENVIRONMENT_VERSION;
    LLUUID                  mEnvRegion;
    bool                    mEnvAsked = false, mEnvPending = false; // pending: a day slider moved, not sent yet
    F64                     mEnvCommitAt = 0.0;
    float                   mDayPending = 4.f, mOffsetPending = 0.f;
    LLHandle<LLFloater>     mEnvPicker;
    boost::signals2::connection mEditConn;

    // ---- helpers ----
    template <typename T> void set(T& field, const T& value, const char* variable)
    {
        if (field == value)
            return;
        field = value;
        dirty(variable);
    }
    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }
    std::string source(const LLUUID& id, float wDp, float hDp, std::string& keep)
    {
        if (id.isNull())
        {
            keep.clear();
            return std::string();
        }
        const F32   area = wDp * hDp * ratio() * ratio();
        std::string src  = SSRmlUiAtlas::instance().viewerImageSource(LLViewerTextureManager::getFetchedTexture(id, FTT_DEFAULT, true,
                                                                                                               LLGLTexture::BOOST_UI),
                                                                      area);
        if (src.empty() && !keep.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(keep, area))
            src = keep;
        keep = src;
        return src;
    }
    void stopObserving()
    {
        if (mObserving && LLViewerParcelMgr::instanceExists())
            LLViewerParcelMgr::getInstance()->removeObserver(&mWatch);
        mObserving = false;
    }
    // The classic floater's selection (LLFloaterLand::onOpen): the floating one, which follows what you select.
    void hold() { mSel = LLViewerParcelMgr::getInstance()->getFloatingParcelSelection(); }
    LLParcel* parcel() const
    {
        LLParcel* p = mSel ? mSel->getParcel() : nullptr;
        return p && p->getLocalID() != INVALID_PARCEL_ID && !gDisconnected ? p : nullptr;
    }
    static LLViewerRegion* region() { return LLViewerParcelMgr::getInstance()->getSelectionRegion(); }
    bool focused(const char* id) const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetId() == id;
    }
    static std::string avatarName(const LLUUID& id)
    {
        LLAvatarName av;
        if (id.notNull() && LLAvatarNameCache::get(id, &av))
            return ssnewui::newuiAvatarName(av, ssnewui::newuiShowUsernames());
        return std::string();
    }
    static LandWindow* byKey(const std::string& k) { return dynamic_cast<LandWindow*>(SSNewUIWindows::instance().find(k)); }
    static std::string groupName(const LLUUID& id)
    {
        std::string name;
        if (id.notNull() && gCacheName && !gCacheName->getGroupName(id, name))
            name.clear();
        return name;
    }

    // ---- what the window knows (the classic panels' refresh(), their checks) ----
    ssland::Place place() const
    {
        ssland::Place p;
        LLViewerParcelMgr* pm     = LLViewerParcelMgr::getInstance();
        LLParcel*          parcel = this->parcel();
        LLViewerRegion*    reg    = region();
        if (!parcel)
            return p;
        p.loaded      = true;
        p.otherRegion = reg && gAgent.getRegion() && reg != gAgent.getRegion();
        p.name        = parcel->getName();
        p.desc        = parcel->getDesc();
        p.area        = parcel->getArea();
        p.pgOnly      = gAgent.wantsPGOnly();
        p.canShowLocation = RlvActions::canShowLocation();
        if (reg)
        {
            p.region = reg->getName();
            p.type   = reg->getLocalizedSimProductName();
            const U8 access = reg->getSimAccess();
            p.rating = access == SIM_ACCESS_PG ? ssland::Rating::General : access == SIM_ACCESS_MATURE ? ssland::Rating::Moderate
                     : access == SIM_ACCESS_ADULT ? ssland::Rating::Adult : ssland::Rating::Unknown;
            p.resell  = !reg->getRegionFlag(REGION_FLAGS_BLOCK_LAND_RESELL);
            p.changes = reg->getRegionFlag(REGION_FLAGS_ALLOW_PARCEL_CHANGES);
        }
        // whose (LLPanelLandGeneral::refresh, refreshNames)
        const LLUUID& owner = parcel->getOwnerID();
        const LLUUID& group = parcel->getGroupID();
        p.isPublic     = parcel->isPublic();
        p.groupOwned   = parcel->getIsGroupOwned();
        p.yours        = !p.groupOwned && owner == gAgent.getID();
        p.leasePending = parcel->getOwnershipStatus() == LLParcel::OS_LEASE_PENDING;
        p.hasGroup     = group.notNull();
        p.inGroup      = p.hasGroup && gAgent.isInGroup(group);
        p.ownerName    = p.groupOwned ? std::string() : avatarName(owner);
        p.groupName    = groupName(group);
        if (!p.isPublic)
        {
            const std::time_t when = parcel->getClaimDate();
            if (const std::tm* t = when > 0 ? std::localtime(&when) : nullptr)
                p.claimed = ssland::dateWords(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
        }
        S32  area = 0, claim = 0, rent = 0;
        bool forSale = false;
        F32  dwell   = DWELL_NAN;
        pm->getDisplayInfo(&area, &claim, &rent, &forSale, &dwell);
        if (dwell != DWELL_NAN)
            p.traffic = ssland::thousands(llround(dwell));
        // the sale
        p.forSale     = parcel->getForSale();
        p.price       = parcel->getSalePrice();
        p.withObjects = parcel->getSellWithObjects();
        if (parcel->getAuthorizedBuyerID().notNull())
            p.buyer = parcel->getAuthorizedBuyerID() == gAgent.getID() ? std::string("you") : avatarName(parcel->getAuthorizedBuyerID());
        // what you may do (the classic buttons' checks)
        p.canBuy         = pm->canAgentBuyParcel(parcel, false);
        p.canBuyForGroup = pm->canAgentBuyParcel(parcel, true);
        const bool regionXfer        = reg && !reg->getRegionFlag(REGION_FLAGS_BLOCK_LAND_RESELL);
        const bool managerSellable   = !parcel->getAuctionID() && gAgent.canManageEstate() && reg && owner == reg->getOwner();
        const bool ownerSellable     = regionXfer && !parcel->getAuctionID() && LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_SET_SALE_INFO);
        p.canSell        = managerSellable || ownerSellable;
        p.canDeed        = parcel->getAllowDeedToGroup() && p.hasGroup && gAgent.hasPowerInGroup(group, GP_LAND_DEED) && !p.groupOwned;
        p.regionOwner    = reg && reg->getOwner() == gAgent.getID();
        p.canReclaim     = !p.isPublic && owner != gAgent.getID();
        p.canRelease     = LLViewerParcelMgr::isParcelOwnedByAgent(parcel, GP_LAND_RELEASE) ||
                       (gAgent.canManageEstate() && reg && owner != reg->getOwner());
        p.passSold       = owner != gAgent.getID() && parcel->getParcelFlag(PF_USE_PASS_LIST) && !pm->isCollisionBanned();
        p.passPrice      = parcel->getPassPrice();
        p.passHours      = parcel->getPassHours();
        const LLParcel* mine = pm->getAgentParcel();
        p.here           = mine && reg && reg == gAgent.getRegion() && mine->getLocalID() == parcel->getLocalID();
        p.canListObjects = gAgent.getRegion() && reg == gAgent.getRegion();
        // About (LLPanelLandGeneral): identity, the group (yours only), deeding
        p.canIdentity = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_CHANGE_IDENTITY);
        p.canSetGroup = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_NO_POWERS) && !p.groupOwned;
        p.deedEnabled = owner == gAgent.getID() && p.hasGroup && p.inGroup;
        p.allowDeed   = parcel->getAllowDeedToGroup();
        p.contribute  = parcel->getContributeWithDeed();
        // the search listing (LLPanelLandOptions::refreshSearch) and the rating's box
        p.searchBlocked = reg && reg->getRegionFlag(REGION_FLAGS_BLOCK_PARCEL_SEARCH);
        p.canFind       = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_FIND_PLACES) && reg && !p.searchBlocked;
        p.listed        = parcel->getParcelFlag(PF_SHOW_DIRECTORY);
        p.category      = int(parcel->getCategory());
        p.matureOn      = parcel->getMaturePublish();
        p.hasSnapshot   = parcel->getSnapshotID().notNull();
        // the estate's rules (the covenant reply, for this region)
        if (reg && gCovenant.region == reg->getRegionID())
        {
            p.estate       = gCovenant.estate;
            p.covenantCame = gCovenant.came;
            p.covenantNone = gCovenant.none;
            p.covenant     = gCovenant.text;
            p.estateOwner  = gCovenant.owner.notNull() ? avatarName(gCovenant.owner) : std::string();
        }
        // Permissions (LLPanelLandOptions::refresh)
        p.canOptions     = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_OPTIONS);
        p.build          = ssland::whoOf(parcel->getAllowModify(), parcel->getAllowGroupModify());
        p.drop           = ssland::whoOf(parcel->getAllowAllObjectEntry(), parcel->getAllowGroupObjectEntry());
        p.scripts        = ssland::whoOf(parcel->getAllowOtherScripts(), parcel->getAllowGroupScripts());
        p.fly            = parcel->getAllowFly();
        p.pushRestricted = parcel->getRestrictPushObject();
        p.pushByRegion   = parcel->getRegionPushOverride();
        p.damage         = parcel->getAllowDamage();
        p.seeAVs         = parcel->getSeeAVs();
        p.limitData      = parcel->getHaveNewParcelLimitData();
        // where teleports land
        p.canLanding      = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_SET_LANDING_POINT);
        p.landing         = ssland::Landing(llclamp(S32(parcel->getLandingType()), 0, 2));
        const LLVector3 at = parcel->getUserLocation();
        p.hasLandingPoint = !at.isExactlyZero();
        p.lx = ll_round(at.mV[VX]);
        p.ly = ll_round(at.mV[VY]);
        p.lz = ll_round(at.mV[VZ]);
        const LLVector3 look = parcel->getUserLookAt();
        p.facing = S32(((U32)((atan2(look[1], -look[0]) + F_PI * 2) * RAD_TO_DEG + 0.5) - 90) % 360); // (classic's compass degrees)
        // Access (LLPanelLandAccess::refresh, refresh_ui)
        p.accessOverride = parcel->getRegionAllowAccessOverride();
        p.canAllow       = p.accessOverride && LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_MANAGE_ALLOWED);
        p.canBan         = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_MANAGE_BANNED);
        p.anyone         = !parcel->getParcelFlag(PF_USE_ACCESS_LIST);
        p.groupAccess    = parcel->getParcelFlag(PF_USE_ACCESS_GROUP);
        p.groupKnown     = !p.groupName.empty();
        p.anonByEstate   = parcel->getRegionDenyAnonymousOverride();
        p.ageByEstate    = parcel->getRegionDenyAgeUnverifiedOverride();
        p.denyAnon       = parcel->getParcelFlag(PF_DENY_ANONYMOUS);
        p.denyAge        = parcel->getParcelFlag(PF_DENY_AGEUNVERIFIED);
        p.passes         = parcel->getParcelFlag(PF_USE_PASS_LIST);
        p.passToGroup    = mPassToGroup;
        p.allowedCount   = S32(parcel->mAccessList.size());
        p.bannedCount    = S32(parcel->mBanList.size());
        p.allowedExp     = S32(parcel->getExperienceKeysByType(EXPERIENCE_KEY_TYPE_ALLOWED).size());
        p.blockedExp     = S32(parcel->getExperienceKeysByType(EXPERIENCE_KEY_TYPE_BLOCKED).size());
        // Objects (LLPanelLandObjects::refresh): never more than the region's limit, whatever the bonus
        p.regionMax    = parcel->getSimWideMaxPrimCapacity();
        p.regionTotal  = parcel->getSimWidePrimCount();
        p.max          = ll_round(parcel->getMaxPrimCapacity() * parcel->getParcelPrimBonus());
        if (reg)
        {
            p.regionMax = llmin(p.regionMax, S32(reg->getMaxTasks()));
            p.max       = llmin(p.max, S32(reg->getMaxTasks()));
        }
        p.total          = parcel->getPrimCount();
        p.owned          = parcel->getOwnerPrimCount();
        p.groupObjects   = parcel->getGroupPrimCount();
        p.others         = parcel->getOtherPrimCount();
        p.selected       = parcel->getSelectedPrimCount();
        p.bonus          = parcel->getParcelPrimBonus();
        p.cleanTime      = parcel->getCleanOtherTime();
        p.canReturnOwned = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_RETURN_GROUP_OWNED);
        p.canReturnGroup = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_RETURN_GROUP_SET);
        p.canReturnOther = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_RETURN_NON_GROUP);
        // Sound & media (LLPanelLandAudio::refresh, LLPanelLandMedia::refresh)
        p.canMedia         = LLViewerParcelMgr::isParcelModifiableByAgent(parcel, GP_LAND_CHANGE_MEDIA);
        p.soundLocal       = parcel->getSoundLocal();
        p.voiceRegion      = reg && reg->isVoiceEnabled();
        p.voice            = parcel->getParcelFlagAllowVoice();
        p.voicePrivate     = !parcel->getParcelFlagUseEstateVoiceChannel();
        p.avAny            = parcel->getAllowAnyAVSounds();
        p.avGroup          = parcel->getAllowGroupAVSounds() || p.avAny; // (on when Everyone is)
        p.obscureMoap      = parcel->getObscureMOAP();
        p.mediaMime        = mediaMime(parcel);
        p.mediaWidget      = LLMIMETypes::widgetType(p.mediaMime);
        p.mediaLoopAllowed = LLMIMETypes::findAllowLooping(p.mediaMime);
        p.mediaScale       = parcel->getMediaAutoScale() != 0;
        p.mediaLoop        = parcel->getMediaLoop() != 0;
        envInto(p, parcel, reg);
        return p;
    }
    // The Environment tab's state (LLPanelLandEnvironment::refresh, setControlsEnabled, canEdit) and the parcel's settings.
    void envInto(ssland::Place& p, LLParcel* parcel, LLViewerRegion* reg) const
    {
        using Env             = ssland::Place::Env;
        LLViewerRegion* mine  = gAgent.getRegion();
        p.envPower            = LLEnvironment::instance().canAgentUpdateParcelEnvironment(parcel);
        if (!LLEnvironment::instance().isExtendedEnvironmentEnabled())
            p.env = Env::NoSupport;
        else if (!mine || (reg && reg->getRegionID() != mine->getRegionID()))
            p.env = Env::OtherRegion;
        else if (!mine->getAllowEnvironmentOverride())
            p.env = Env::Disallowed;
        else if (parcel->getArea() < kEnvMinArea)
            p.env = Env::TooSmall;
        else if (!mEnv || mEnvFor != parcel->getLocalID())
            p.env = Env::Loading;
        else
        {
            p.env         = Env::Ready;
            p.canEnv      = p.envPower && !mEnv->mIsLegacy;
            p.envOwn      = !mEnv->mIsDefault;
            p.dayHours    = mEnvPending ? mDayPending : ssland::dayHoursOf(mEnv->mDayLength.value());
            p.offsetHours = mEnvPending ? mOffsetPending : ssland::offsetHoursOf(mEnv->mDayOffset.value());
            p.dayCycleName = mEnv->mDayCycleName;
            for (S32 i = 0; i < 5; ++i)
            {
                p.trackNames[size_t(i)] = mEnv->mNameList[size_t(i)];
                p.trackEmpty[size_t(i)] = !mEnv->mDayCycle || mEnv->mDayCycle->isTrackEmpty(i);
            }
        }
    }

    // The estate's rules: asked as the classic Covenant tab asks (its region changed, or a minute went by).
    void askCovenant(F64 now)
    {
        LLViewerRegion* reg = region();
        if (!reg)
            return;
        if (mCovenantRegion == reg->getRegionID() && mCovenantAsked >= 0.0 && now < mCovenantAsked + kCovenantAgain)
            return;
        mCovenantRegion = reg->getRegionID();
        mCovenantAsked  = now;
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessage("EstateCovenantRequest");
        msg->nextBlockFast(_PREHASH_AgentData);
        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
        msg->sendReliable(reg->getHost());
    }

    void refresh(F64 now)
    {
        askEnv(parcel());
        mPlace = place();
        if (mPlace.loaded)
            askCovenant(now);
        setTitle("About this place");
        sslandv::View n = mV;
        sslandv::fillHead(n, mPlace, mTab);
        // the fields: from the parcel when it is another parcel or its text changed, never while you type in them
        LLParcel* p = parcel();
        const S32 id = p ? p->getLocalID() : -1;
        const LLUUID regionId = region() ? region()->getRegionID() : LLUUID::null;
        const bool other = id != mFieldsFor || regionId != mFieldsRegion;
        sslandv::fillAbout(n, mPlace, false);
        if (other || (!focused("lname") && mPlace.name != mNameShown))
        {
            n.fName    = mPlace.name;
            mNameShown = mPlace.name;
        }
        if (other || (!focused("ldesc") && mPlace.desc != mDescShown))
        {
            n.fDesc    = mPlace.desc;
            mDescShown = mPlace.desc;
        }
        n.desc = ssnewui::chatMarkup(ssprofile::keepBlankLines(mPlace.desc));
        sslandv::fillPermissions(n, mPlace);
        sslandv::fillAccess(n, mPlace);
        sslandv::fillObjects(n, mPlace);
        sslandv::fillMedia(n, mPlace);
        sslandv::fillEnvironment(n, mPlace);
        n.mediaKind = kindLabel(mPlace.mediaWidget);
        n.timeNow   = timeNow();
        if (p)
        {
            syncField(n.fMusic, p->getMusicURL(), "lmusic", mMusicShown, other);
            syncField(n.fMediaDesc, p->getMediaDesc(), "lmdesc", mMediaDescShown, other);
            n.mediaUrl = p->getMediaURL();
            syncField(n.fPrice, std::to_string(p->getPassPrice()), "lprice", mPriceShown, other);
            syncField(n.fHours, ssland::hoursText(p->getPassHours()), "lhours", mHoursShown, other);
            syncField(n.fClean, std::to_string(p->getCleanOtherTime()), "lclean", mCleanShown, other);
        }
        if (other)
        {
            n.accessErr.clear();
            n.objectsErr.clear();
            mSelAllowed = mSelBanned = mSelExp = mSelOwner = LLUUID::null;
            mOwners.clear();
            mOwnersCame = false;
            mOwnersAskedAt = -1.0;
            mPassToGroup = false;
        }
        lists(n, p);
        if (mTab == ssland::Tab::Objects && ssland::canReturnAny(mPlace) && mOwnersAskedAt < 0.0)
            askOwners(now);
        const std::string snap = source(p ? p->getSnapshotID() : LLUUID::null, 128.f, 84.f, mSnapKeep);
        n.snapOn = !snap.empty();
        n.snap   = decorator("llphoto", snap);
        if (mTab == ssland::Tab::Media) // (the media's texture, fetched only while its tab shows)
        {
            const std::string thumb = source(p ? p->getMediaID() : LLUUID::null, 44.f, 30.f, mThumbKeep);
            n.thumbOn = !thumb.empty();
            n.thumb   = decorator("llphoto", thumb);
        }
        mFieldsFor    = id;
        mFieldsRegion = regionId;
        put(n);
    }
    // A field from the parcel: when it is another parcel, or the parcel's value changed and you are not typing in it.
    void syncField(std::string& field, const std::string& value, const char* id, std::string& shown, bool other)
    {
        if (other || (!focused(id) && value != shown))
        {
            field = value;
            shown = value;
        }
    }
    // The lists: allowed, banned (LLPanelLandAccess::refresh: a time left, Always), experiences (allowed, blocked), the
    // owners (the classic owners list's reply), each sorted by name.
    void lists(sslandv::View& n, LLParcel* p)
    {
        n.allowed.clear();
        n.banned.clear();
        n.exps.clear();
        n.owners.clear();
        if (!p)
            return;
        const long long now = (long long)time(nullptr);
        const auto byName = [](std::vector<sslandv::ListRow>& v)
        {
            std::stable_sort(v.begin(), v.end(), [](const sslandv::ListRow& a, const sslandv::ListRow& b)
                             { return LLStringUtil::compareInsensitive(a.name, b.name) < 0; });
        };
        const auto person = [&](const LLAccessEntry& e, bool banned, const LLUUID& sel)
        {
            sslandv::ListRow r;
            const std::string name = avatarName(e.mID);
            r.name     = name.empty() ? std::string("Loading...") : name;
            r.initials = ssland::initials(name);
            r.when     = ssland::entryWhen((long long)e.mTime, now, banned);
            r.id       = e.mID.asString();
            r.selected = e.mID == sel;
            return r;
        };
        for (const auto& it : p->mAccessList)
            n.allowed.push_back(person(it.second, false, mSelAllowed));
        for (const auto& it : p->mBanList)
            n.banned.push_back(person(it.second, true, mSelBanned));
        byName(n.allowed);
        byName(n.banned);
        // experiences: the cache's names, asked once each where it has none
        for (U32 type : { (U32)EXPERIENCE_KEY_TYPE_ALLOWED, (U32)EXPERIENCE_KEY_TYPE_BLOCKED })
            for (const auto& it : p->getExperienceKeysByType(type))
            {
                const LLUUID id = it.second.mID;
                sslandv::ListRow r;
                r.name = experienceName(id);
                r.initials = ssland::initials(r.name == "Loading..." ? std::string() : r.name);
                r.when = type == EXPERIENCE_KEY_TYPE_ALLOWED ? "Allowed" : "Blocked";
                r.bad = type == EXPERIENCE_KEY_TYPE_BLOCKED;
                r.id = id.asString();
                r.selected = id == mSelExp;
                n.exps.push_back(r);
            }
        byName(n.exps);
        // the owners
        if (ssland::canReturnAny(mPlace))
        {
            const std::time_t t = std::time(nullptr);
            const std::tm today = *std::localtime(&t);
            for (const Owner& o : mOwners)
            {
                sslandv::ListRow r;
                const std::string name = o.group ? groupName(o.id) : avatarName(o.id);
                r.name = name.empty() ? std::string("Loading...") : o.id == gAgent.getID() ? name + " (you)" : name;
                r.initials = ssland::initials(name);
                std::string day;
                if (o.time)
                {
                    const std::time_t when = (std::time_t)o.time;
                    if (const std::tm* w = std::localtime(&when))
                        day = ssland::ownerDay(w->tm_year + 1900, w->tm_mon + 1, w->tm_mday, today.tm_year + 1900, today.tm_mon + 1, today.tm_mday);
                }
                r.when = ssland::ownerWhen(o.count, day);
                r.id = o.id.asString();
                r.selected = o.id == mSelOwner;
                n.owners.push_back(r);
            }
            byName(n.owners);
            n.ownersHead = mOwnersCame ? ssland::thousands(S32(mOwners.size())) : std::string();
            n.ownersBusy = mOwnersAskedAt >= 0.0 && !mOwnersCame;
            n.ownersNote = n.ownersBusy ? "Searching..." : (mOwnersCame && mOwners.empty() ? "None found." : "");
        }
        else
        {
            n.ownersHead.clear();
            n.ownersBusy = false;
            n.ownersNote.clear();
        }
    }
    std::string experienceName(const LLUUID& id)
    {
        if (LLExperienceCache::instanceExists())
        {
            const LLSD& d = LLExperienceCache::instance().get(id);
            if (d.has(LLExperienceCache::NAME))
                return d[LLExperienceCache::NAME].asString();
            if (mExpAsked.insert(id).second)
            {
                const std::weak_ptr<bool> alive = mAlive;
                const bool asked = LLExperienceCache::instance().get(id, [this, alive](const LLSD&)
                                                  {
                                                      if (const std::shared_ptr<bool> a = alive.lock(); a && *a)
                                                          mStale = true;
                                                  }).accepted();
                if (!asked)
                    mExpAsked.erase(id); // (refused for now: asked again at a later refresh)
            }
        }
        return "Loading...";
    }
    S32 experienceProperties(const LLUUID& id) const
    {
        if (!LLExperienceCache::instanceExists())
            return 0;
        const LLSD& d = LLExperienceCache::instance().get(id);
        return d.has(LLExperienceCache::PROPERTIES) ? d[LLExperienceCache::PROPERTIES].asInteger() : 0;
    }
    // The model takes `n`, each variable that changed marked (a field you type in is never written to unless it changed).
    void put(const sslandv::View& n)
    {
        set(mV.loading, n.loading, "loading");
        set(mV.none, n.none, "none");
        set(mV.headOn, n.headOn, "headOn");
        set(mV.snapOn, n.snapOn, "snapOn");
        set(mV.name, n.name, "name");
        set(mV.sub, n.sub, "sub");
        set(mV.snap, n.snap, "snap");
        set(mV.ownPre, n.ownPre, "ownPre");
        set(mV.ownWho, n.ownWho, "ownWho");
        set(mV.ownGroup, n.ownGroup, "ownGroup");
        set(mV.ownPost, n.ownPost, "ownPost");
        set(mV.chips, n.chips, "chips");
        set(mV.face, n.face, "face");
        set(mV.tabs, n.tabs, "tabs");
        set(mV.tab, n.tab, "tab");
        set(mV.editor, n.editor, "editor");
        set(mV.rulesOpen, n.rulesOpen, "rulesOpen");
        set(mV.desc, n.desc, "desc");
        set(mV.fName, n.fName, "fName");
        set(mV.fDesc, n.fDesc, "fDesc");
        set(mV.identityOn, n.identityOn, "identityOn");
        set(mV.groupOn, n.groupOn, "groupOn");
        set(mV.groupName, n.groupName, "groupName");
        set(mV.aboutSw, n.aboutSw, "aboutSw");
        set(mV.facts, n.facts, "facts");
        set(mV.searchSw, n.searchSw, "searchSw");
        set(mV.ratingSw, n.ratingSw, "ratingSw");
        set(mV.category, n.category, "category");
        set(mV.categoryOn, n.categoryOn, "categoryOn");
        set(mV.snapEdit, n.snapEdit, "snapEdit");
        set(mV.estate, n.estate, "estate");
        set(mV.covenant, n.covenant, "covenant");
        set(mV.covText, n.covText, "covText");
        set(mV.canPerm, n.canPerm, "canPerm");
        set(mV.segs, n.segs, "segs");
        set(mV.permSw, n.permSw, "permSw");
        set(mV.cans, n.cans, "cans");
        set(mV.teleport, n.teleport, "teleport");
        set(mV.lockLine, n.lockLine, "lockLine");
        set(mV.accSw, n.accSw, "accSw");
        set(mV.accMore, n.accMore, "accMore");
        set(mV.passSw, n.passSw, "passSw");
        set(mV.passUnit, n.passUnit, "passUnit");
        set(mV.accCaption, n.accCaption, "accCaption");
        set(mV.passOn, n.passOn, "passOn");
        set(mV.passEdit, n.passEdit, "passEdit");
        set(mV.passGroupOn, n.passGroupOn, "passGroupOn");
        set(mV.passTo, n.passTo, "passTo");
        set(mV.fPrice, n.fPrice, "fPrice");
        set(mV.fHours, n.fHours, "fHours");
        set(mV.landing, n.landing, "landing");
        set(mV.landPoint, n.landPoint, "landPoint");
        set(mV.landEdit, n.landEdit, "landEdit");
        set(mV.allowedHead, n.allowedHead, "allowedHead");
        set(mV.allowedNote, n.allowedNote, "allowedNote");
        set(mV.bannedHead, n.bannedHead, "bannedHead");
        set(mV.expHead, n.expHead, "expHead");
        set(mV.allowed, n.allowed, "allowed");
        set(mV.banned, n.banned, "banned");
        set(mV.exps, n.exps, "exps");
        set(mV.allowAdd, n.allowAdd, "allowAdd");
        set(mV.banAdd, n.banAdd, "banAdd");
        set(mV.expAdd, n.expAdd, "expAdd");
        set(mV.accessErr, n.accessErr, "accessErr");
        set(mV.impactW, n.impactW, "impactW");
        set(mV.impact, n.impact, "impact");
        set(mV.objRows, n.objRows, "objRows");
        set(mV.satCount, n.satCount, "satCount");
        set(mV.fClean, n.fClean, "fClean");
        set(mV.ownersHead, n.ownersHead, "ownersHead");
        set(mV.ownersNote, n.ownersNote, "ownersNote");
        set(mV.objectsErr, n.objectsErr, "objectsErr");
        set(mV.cleanOn, n.cleanOn, "cleanOn");
        set(mV.ownersOn, n.ownersOn, "ownersOn");
        set(mV.ownersBusy, n.ownersBusy, "ownersBusy");
        set(mV.listOn, n.listOn, "listOn");
        set(mV.owners, n.owners, "owners");
        set(mV.soundSw, n.soundSw, "soundSw");
        set(mV.voiceSw, n.voiceSw, "voiceSw");
        set(mV.mediaSw, n.mediaSw, "mediaSw");
        set(mV.avSeg, n.avSeg, "avSeg");
        set(mV.mediaEdit, n.mediaEdit, "mediaEdit");
        set(mV.thumbOn, n.thumbOn, "thumbOn");
        set(mV.thumb, n.thumb, "thumb");
        set(mV.fMusic, n.fMusic, "fMusic");
        set(mV.fMediaDesc, n.fMediaDesc, "fMediaDesc");
        set(mV.mediaKind, n.mediaKind, "mediaKind");
        set(mV.mime, n.mime, "mime");
        set(mV.mediaUrl, n.mediaUrl, "mediaUrl");
        set(mV.envReady, n.envReady, "envReady");
        set(mV.envEdit, n.envEdit, "envEdit");
        set(mV.envOwn, n.envOwn, "envOwn");
        set(mV.envWhy, n.envWhy, "envWhy");
        set(mV.envNote, n.envNote, "envNote");
        set(mV.envTitle, n.envTitle, "envTitle");
        set(mV.envSummary, n.envSummary, "envSummary");
        set(mV.timeNow, n.timeNow, "timeNow");
        set(mV.dayText, n.dayText, "dayText");
        set(mV.offsetText, n.offsetText, "offsetText");
        set(mV.dayHours, n.dayHours, "dayHours");
        set(mV.offsetHours, n.offsetHours, "offsetHours");
        set(mV.tracks, n.tracks, "tracks");
    }
    void setTab(ssland::Tab t)
    {
        if (t != mTab)
            commitEnvSliders();
        mTab   = t;
        mStale = true;
        refresh(LLTimer::getElapsedSeconds());
    }

    // ---- changes, sent as classic sends them: the parcel changed, then the whole parcel's update ----
    void send(LLParcel* p)
    {
        LLViewerParcelMgr::getInstance()->sendParcelPropertiesUpdate(p);
        mStale = true;
    }
    // The name and the description (LLPanelLandGeneral::onCommitAny): sent when changed, with the classic check.
    void commitName()
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_IDENTITY) || mV.fName == p->getName())
            return;
        p->setName(mV.fName);
        mNameShown = mV.fName;
        send(p);
    }
    void commitDesc()
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_IDENTITY) || mV.fDesc == p->getDesc())
            return;
        p->setDesc(mV.fDesc);
        mDescShown = mV.fDesc;
        send(p);
    }
    void commitFields()
    {
        if (!parcel() || parcel()->getLocalID() != mFieldsFor)
            return;
        if (mV.editor)
        {
            commitName();
            commitDesc();
        }
        if (mV.fPrice != mPriceShown)
            commitPass(true);
        if (mV.fHours != mHoursShown)
            commitPass(false);
        if (mV.fClean != mCleanShown)
            commitClean();
        if (mV.fMusic != mMusicShown)
            commitMusic();
        if (mV.fMediaDesc != mMediaDescShown)
            commitMediaDesc();
    }
    void toggle(int kind)
    {
        LLParcel* p = parcel();
        if (!p)
            return;
        if (kind >= sslandv::kAnyone && kind <= sslandv::kPasses) // (Access: its own send)
        {
            commitAccess(kind);
            return;
        }
        if (kind >= sslandv::kSoundLocal && kind <= sslandv::kObscure) // (Sound & media)
        {
            commitSound(kind);
            return;
        }
        const ssland::Place& f = mPlace;
        switch (kind)
        {
            case sslandv::kDeed: // (LLPanelLandGeneral: the owner, with a group they are in)
                if (!ssland::deedSwitch(f).enabled)
                    return;
                p->setParcelFlag(PF_ALLOW_DEED_TO_GROUP, !p->getAllowDeedToGroup());
                break;
            case sslandv::kContribute:
                if (!ssland::contributeSwitch(f).enabled)
                    return;
                p->setContributeWithDeed(!p->getContributeWithDeed());
                break;
            case sslandv::kListed: // (refreshSearch's checks)
                if (!ssland::listedSwitch(f).enabled)
                    return;
                p->setParcelFlag(PF_SHOW_DIRECTORY, !p->getParcelFlag(PF_SHOW_DIRECTORY));
                break;
            case sslandv::kMature:
                if (!ssland::matureSwitch(f).enabled)
                    return;
                p->setParcelFlag(PF_MATURE_PUBLISH, !p->getMaturePublish());
                break;
            case sslandv::kFly:
            case sslandv::kPush:
            case sslandv::kHurt:
            case sslandv::kSee:
            {
                if (!LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_OPTIONS))
                    return;
                if (kind == sslandv::kFly)
                    p->setParcelFlag(PF_ALLOW_FLY, !p->getAllowFly());
                else if (kind == sslandv::kPush)
                {
                    if (p->getRegionPushOverride())
                        return; // (the estate's: locked, as classic)
                    p->setParcelFlag(PF_RESTRICT_PUSHOBJECT, !p->getRestrictPushObject());
                }
                else if (kind == sslandv::kHurt)
                    p->setParcelFlag(PF_ALLOW_DAMAGE, !p->getAllowDamage());
                else
                {
                    if (!p->getHaveNewParcelLimitData())
                        return;
                    p->setSeeAVs(!p->getSeeAVs());
                }
                break;
            }
            default:
                return;
        }
        send(p);
    }
    // Build / Bring objects in / Run scripts (LLPanelLandOptions::onCommitAny: Everyone sends the group's box on too).
    void choose(int which, int value)
    {
        LLParcel* p = parcel();
        if (p && which == 4 && value >= 0 && value <= 2) // avatar sounds (LLPanelLandAudio: Everyone sends the group's on too)
        {
            if (!LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_OPTIONS) || !p->getHaveNewParcelLimitData())
                return;
            p->setAllowAnyAVSounds(value == 2);
            p->setAllowGroupAVSounds(value >= 1);
            send(p);
            return;
        }
        if (p && which == 3 && value >= 0 && value <= 2) // where teleports land (LLPanelLandOptions: GP_LAND_SET_LANDING_POINT)
        {
            if (!LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_SET_LANDING_POINT) || S32(p->getLandingType()) == value)
                return;
            p->setLandingType(LLParcel::ELandingType(value));
            send(p);
            return;
        }
        if (!p || which < 0 || which > 2 || value < 0 || value > 2 || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_OPTIONS))
            return;
        bool everyone = false, group = false;
        ssland::flagsOf(ssland::Who(value), everyone, group);
        if (which == 0)
        {
            p->setParcelFlag(PF_CREATE_OBJECTS, everyone);
            p->setParcelFlag(PF_CREATE_GROUP_OBJECTS, group);
        }
        else if (which == 1)
        {
            p->setParcelFlag(PF_ALLOW_ALL_OBJECT_ENTRY, everyone);
            p->setParcelFlag(PF_ALLOW_GROUP_OBJECT_ENTRY, group);
        }
        else
        {
            // Damage allowed on the region: the server keeps scripts running, so classic refuses to turn them off, and says so.
            LLViewerRegion* reg = region();
            if (reg && reg->getAllowDamage() && ((!everyone && p->getParcelFlag(PF_ALLOW_OTHER_SCRIPTS)) || (!group && p->getParcelFlag(PF_ALLOW_GROUP_SCRIPTS))))
            {
                LLNotificationsUtil::add("UnableToDisableOutsideScripts");
                return;
            }
            p->setParcelFlag(PF_ALLOW_OTHER_SCRIPTS, everyone);
            p->setParcelFlag(PF_ALLOW_GROUP_SCRIPTS, group);
        }
        send(p);
    }
    void setGroup(const LLUUID& group) // (LLPanelLandGeneral::setGroup)
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_NO_POWERS) || p->getIsGroupOwned() || p->getGroupID() == group)
            return;
        p->setGroupID(group);
        send(p);
    }
    void setCategory(int category)
    {
        LLParcel* p = parcel();
        if (!p || !ssland::categoryEnabled(mPlace) || int(p->getCategory()) == category)
            return;
        p->setCategory(LLParcel::ECategory(category));
        send(p);
    }
    // A texture through the picker (the new interface's when it runs, else classic's), with the classic controls'
    // settings (none allowed, copy and transfer only), applied on Choose to the parcel it was asked for: the snapshot, or
    // the texture the media shows on.
    static void applyTexture(const std::string& myKey, S32 parcelId, bool media, const LLUUID& asset)
    {
        const U64   power = media ? GP_LAND_CHANGE_MEDIA : GP_LAND_CHANGE_IDENTITY;
        LandWindow* w     = byKey(myKey);
        LLParcel*   q     = w ? w->parcel() : nullptr;
        if (!q || q->getLocalID() != parcelId || !LLViewerParcelMgr::isParcelModifiableByAgent(q, power) ||
            (media ? q->getMediaID() : q->getSnapshotID()) == asset)
            return;
        if (media)
            q->setMediaID(asset);
        else
            q->setSnapshotID(asset);
        w->send(q);
    }
    void pickTexture(bool media)
    {
        LLParcel*   p     = parcel();
        const U64   power = media ? GP_LAND_CHANGE_MEDIA : GP_LAND_CHANGE_IDENTITY;
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, power))
            return;
        if (ssNewUITexPickerOn())
        {
            const std::string myKey    = key;
            const S32         parcelId = p->getLocalID();
            SSTexPickRequest  r;
            r.slot          = sstexpick::Slot::ParcelPicture;
            r.owner         = myKey;
            r.title         = media ? "Media texture" : "Parcel picture";
            r.subject       = p->getName();
            r.current       = media ? p->getMediaID() : p->getSnapshotID();
            r.blankId       = IMG_WHITE;
            r.transparentId = IMG_INVISIBLE;
            r.valid         = [myKey, parcelId, power]()
            {
                LandWindow* w = byKey(myKey);
                LLParcel*   q = w ? w->parcel() : nullptr;
                return q && q->getLocalID() == parcelId && LLViewerParcelMgr::isParcelModifiableByAgent(q, power);
            };
            r.choose   = [myKey, parcelId, media](const LLUUID& asset, const LLUUID&) { applyTexture(myKey, parcelId, media, asset); };
            r.fallback = [myKey, media]()
            {
                if (LandWindow* w = byKey(myKey))
                    w->pickTextureClassic(media);
            };
            if (ssNewUIOpenTexPicker(std::move(r)))
                return;
        }
        pickTextureClassic(media);
    }
    void pickTextureClassic(bool media)
    {
        LLParcel*   p     = parcel();
        const U64   power = media ? GP_LAND_CHANGE_MEDIA : GP_LAND_CHANGE_IDENTITY;
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, power))
            return;
        LLHandle<LLFloater>& handle = media ? mMediaPicker : mPicker;
        if (LLFloater* open = handle.get())
        {
            open->setMinimized(false);
            open->setVisibleAndFrontmost(true);
            return;
        }
        const LLUUID now = media ? p->getMediaID() : p->getSnapshotID();
        LLFloaterTexturePicker* picker = new LLFloaterTexturePicker(pickerHelper(), now, LLUUID::null, IMG_INVISIBLE, IMG_WHITE, false, true,
                                                                    media ? "MEDIA TEXTURE" : "SELECT PHOTO", PERM_COPY | PERM_TRANSFER,
                                                                    PERM_COPY | PERM_TRANSFER, false, nullptr, PICK_TEXTURE);
        handle = picker->getHandle();
        const std::string myKey = key;
        const S32 parcelId = p->getLocalID();
        picker->setOnFloaterCommitCallback(
            [myKey, parcelId, media](LLTextureCtrl::ETexturePickOp op, LLPickerSource, const LLUUID& asset, const LLUUID&, const LLUUID&)
            {
                if (op == LLTextureCtrl::TEXTURE_SELECT)
                    applyTexture(myKey, parcelId, media, asset);
            });
        picker->setLocalTextureEnabled(false);
        picker->setBakeTextureEnabled(false);
        picker->setCanApply(false, true, false);
        gFloaterView->addChild(picker);
        picker->openFloater();
        picker->setFocus(true);
    }

    // ---- Access (LLPanelLandAccess::onCommitAny: the whole access state from what shows, then sent) ----
    void commitAccess(int kind)
    {
        LLParcel* p = parcel();
        if (!p || !mPlace.canAllow)
            return;
        for (const auto& s : ssland::accessSwitches(mPlace))
            if (sslandv::kAnyone + int(s.first) == kind && !s.second.enabled)
                return;
        // what shows now (classic reads its boxes: the estate's limits show on)
        bool anyone = !p->getParcelFlag(PF_USE_ACCESS_LIST);
        bool group  = p->getParcelFlag(PF_USE_ACCESS_GROUP);
        bool anon   = p->getRegionDenyAnonymousOverride() || p->getParcelFlag(PF_DENY_ANONYMOUS);
        bool age    = p->getRegionDenyAgeUnverifiedOverride() || p->getParcelFlag(PF_DENY_AGEUNVERIFIED);
        bool passes = p->getParcelFlag(PF_USE_PASS_LIST);
        switch (kind)
        {
            case sslandv::kAnyone: anyone = !anyone; break;
            case sslandv::kPayment: anon = !anon; break;
            case sslandv::kAge: age = !age; break;
            case sslandv::kGroupVisit:
                group = !group;
                if (group && passes && !anyone) // (onCommitGroupCheck: the passes go back to anyone)
                    mPassToGroup = false;
                break;
            case sslandv::kPasses: passes = !passes; break;
            default: break; // (the passes' choice, price or hours: sent as they show)
        }
        bool useGroup = group && !groupName(p->getGroupID()).empty(); // (classic: not before the group's name is known)
        bool payment = false, ageLimit = false, useList = false, usePass = false;
        if (anyone)
        {
            payment  = anon;
            ageLimit = age;
        }
        else
        {
            useList = true;
            usePass = passes;
            if (useGroup && usePass && mPassToGroup)
                useGroup = false; // (passes to the group: its members pay too, as classic sends it)
        }
        p->setParcelFlag(PF_USE_ACCESS_GROUP, useGroup);
        p->setParcelFlag(PF_USE_ACCESS_LIST, useList);
        p->setParcelFlag(PF_USE_PASS_LIST, usePass);
        p->setParcelFlag(PF_USE_BAN_LIST, true);
        p->setParcelFlag(PF_DENY_ANONYMOUS, payment);
        p->setParcelFlag(PF_DENY_AGEUNVERIFIED, ageLimit);
        send(p);
    }
    void passTo(int to)
    {
        if (!ssland::passesEditable(mPlace) || (to == 1 && !mPlace.hasGroup) || mPassToGroup == (to == 1))
            return;
        mPassToGroup = to == 1;
        commitAccess(0);
    }
    // The pass's price and hours: sent when you leave the field; a number classic refuses is said, never changed for you.
    void commitPass(bool price)
    {
        LLParcel* p = parcel();
        if (!p || !ssland::passesEditable(mPlace))
            return;
        const ssland::Parsed v = price ? ssland::passPrice(mV.fPrice) : ssland::passHours(mV.fHours);
        set(mV.accessErr, v.error, "accessErr");
        if (!v.ok)
            return;
        if (price)
        {
            if (p->getPassPrice() == S32(v.value))
                return;
            p->setPassPrice(S32(v.value));
            mPriceShown = mV.fPrice;
        }
        else
        {
            if (std::fabs(p->getPassHours() - F32(v.value)) < 0.001f)
                return;
            p->setPassHours(F32(v.value));
            mHoursShown = mV.fHours;
        }
        commitAccess(0);
    }
    // The landing point (LLPanelLandOptions::onClickSet / onClickClear): where you stand, in this parcel only.
    void setLanding(bool here)
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_SET_LANDING_POINT))
            return;
        if (here)
        {
            LLParcel* mine = LLViewerParcelMgr::getInstance()->getAgentParcel();
            if (!mine)
                return;
            if (mine->getLocalID() != p->getLocalID())
            {
                LLNotificationsUtil::add("MustBeInParcel");
                return;
            }
            p->setUserLocation(gAgent.getPositionAgent());
            p->setUserLookAt(gAgent.getFrameAgent().getAtAxis());
        }
        else
        {
            p->setUserLocation(LLVector3::zero);
            p->setUserLookAt(LLVector3::zero);
        }
        send(p);
    }
    // Always allowed / Banned: the classic avatar picker (and, to ban, the classic ban duration), then the lists sent.
    void addPeople(bool ban, Rml::Element* at)
    {
        LLParcel* p = parcel();
        if (!p || (ban ? !mV.banAdd : !mV.allowAdd))
            return;
        const std::string myKey = key;
        LLFloaterAvatarPicker* picker = LLFloaterAvatarPicker::show(
            [myKey, ban](const uuid_vec_t& ids, const std::vector<LLAvatarName>&)
            {
                LandWindow* w = dynamic_cast<LandWindow*>(SSNewUIWindows::instance().find(myKey));
                if (!w || ids.empty())
                    return;
                if (!ban)
                    w->allow(ids[0]);
                else
                {
                    const std::string k = myKey;
                    LLFloaterBanDuration::show([k](const uuid_vec_t& banned, S32 duration)
                                               {
                                                   if (LandWindow* l = dynamic_cast<LandWindow*>(SSNewUIWindows::instance().find(k)))
                                                       l->banPeople(banned, duration);
                                               },
                                               ids);
                }
            },
            ban, false, false, "about_land", nullptr);
        (void)picker;
        (void)at;
    }
    // (LLPanelLandAccess::callbackAvatarCBAccess: allowed, and off the ban list)
    void allow(const LLUUID& id)
    {
        LLParcel* p = parcel();
        if (!p || !mPlace.canAllow || !p->addToAccessList(id, 0))
            return;
        U32 lists = AL_ACCESS;
        if (p->removeFromBanList(id))
            lists |= AL_BAN;
        LLViewerParcelMgr::getInstance()->sendParcelAccessListUpdate(lists);
        mStale = true;
    }
    // (callbackAvatarCBBanned2: banned for the duration, and off the allowed list)
    void banPeople(const uuid_vec_t& ids, S32 duration)
    {
        LLParcel* p = parcel();
        if (!p || !mPlace.canBan)
            return;
        U32 lists = 0;
        for (const LLUUID& id : ids)
            if (p->addToBanList(id, duration))
            {
                lists |= AL_BAN;
                if (p->removeFromAccessList(id))
                    lists |= AL_ACCESS;
            }
        if (lists)
        {
            LLViewerParcelMgr::getInstance()->sendParcelAccessListUpdate(lists);
            mStale = true;
        }
    }
    void unlist(const LLUUID& id, bool ban)
    {
        LLParcel* p = parcel();
        if (!p || (ban ? !mPlace.canBan : !mPlace.canAllow))
            return;
        if (ban ? p->removeFromBanList(id) : p->removeFromAccessList(id))
            LLViewerParcelMgr::getInstance()->sendParcelAccessListUpdate(ban ? AL_BAN : AL_ACCESS);
        mStale = true;
    }
    // Experiences (LLPanelLandExperiences): the classic experience picker with its filters; a key's type set, then sent.
    void pickExperience(bool block)
    {
        if (!mV.expAdd)
            return;
        LLFloaterExperiencePicker::filter_list filters;
        if (block) // (no privileged or grid-wide ones)
            filters.push_back(boost::bind(LLPanelExperiencePicker::FilterWithoutProperties, _1,
                                          LLExperienceCache::PROPERTY_PRIVILEGED | LLExperienceCache::PROPERTY_GRID));
        else // (only experiences that are not grid-wide)
            filters.push_back(boost::bind(LLPanelExperiencePicker::FilterWithProperty, _1, LLExperienceCache::PROPERTY_GRID));
        const std::string myKey = key;
        LLFloaterExperiencePicker::show(
            [myKey, block](const uuid_vec_t& ids)
            {
                if (LandWindow* w = dynamic_cast<LandWindow*>(SSNewUIWindows::instance().find(myKey)))
                    for (const LLUUID& id : ids)
                        w->setExperience(id, block ? EXPERIENCE_KEY_TYPE_BLOCKED : EXPERIENCE_KEY_TYPE_ALLOWED);
            },
            LLUUID::generateNewID(), false, true, filters, nullptr);
    }
    void setExperience(const LLUUID& id, U32 type)
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_OPTIONS))
            return;
        U32 lists = 0;
        for (U32 t : { (U32)EXPERIENCE_KEY_TYPE_ALLOWED, (U32)EXPERIENCE_KEY_TYPE_BLOCKED })
            if (p->getExperienceKeysByType(t).count(id) || t == type)
                lists |= t == EXPERIENCE_KEY_TYPE_ALLOWED ? AL_ALLOW_EXPERIENCE : AL_BLOCK_EXPERIENCE;
        p->setExperienceKeyType(id, type);
        LLViewerParcelMgr::getInstance()->sendParcelAccessListUpdate(lists);
        mStale = true;
    }

    // ---- Objects (LLPanelLandObjects): highlight, return through the classic questions, auto return, the owners ----
    static U32 returnType(int row) { return row == 0 ? RT_OWNER : row == 1 ? RT_GROUP : RT_OTHER; }
    void showObjects(int row)
    {
        LLParcel* p = parcel();
        if (!p || row < 0 || row > 2 || !ssland::objectRows(mPlace)[size_t(row)].can)
            return;
        send_parcel_select_objects(p->getLocalID(), returnType(row), nullptr);
    }
    // After a classic question: the highlight goes, the parcel is asked again (callbackReturn*).
    static void afterReturn()
    {
        LLSelectMgr::getInstance()->unhighlightAll();
        if (LLParcel* p = LLViewerParcelMgr::getInstance()->getFloatingParcelSelection()->getParcel())
            LLViewerParcelMgr::getInstance()->sendParcelPropertiesUpdate(p);
    }
    static LLParcel* parcelFor(S32 localId)
    {
        LLParcel* p = LLViewerParcelMgr::getInstance()->getFloatingParcelSelection()->getParcel();
        return p && p->getLocalID() == localId ? p : nullptr;
    }
    void returnObjects(int row)
    {
        LLParcel* p = parcel();
        if (!p || row < 0 || row > 2 || !ssland::objectRows(mPlace)[size_t(row)].can)
            return;
        const S32 local = p->getLocalID();
        send_parcel_select_objects(local, returnType(row), nullptr);
        LLSD args;
        const LLUUID owner = p->getOwnerID();
        if (row == 0) // (onClickReturnOwnerObjects)
        {
            args["N"] = llformat("%d", p->getOwnerPrimCount());
            const bool self = owner == gAgent.getID();
            if (!self)
                args["NAME"] = LLSLURL("agent", owner, "completename").getSLURLString();
            LLNotificationsUtil::add(self ? "ReturnObjectsOwnedBySelf" : "ReturnObjectsOwnedByUser", args, LLSD(),
                                     [local, owner, self](const LLSD& n, const LLSD& r)
                                     {
                                         if (LLNotificationsUtil::getSelectedOption(n, r) == 0 && parcelFor(local))
                                         {
                                             LLSD a;
                                             if (self)
                                                 LLNotificationsUtil::add("OwnedObjectsReturned");
                                             else
                                             {
                                                 a["NAME"] = LLSLURL("agent", owner, "completename").getSLURLString();
                                                 LLNotificationsUtil::add("OtherObjectsReturned", a);
                                             }
                                             send_return_objects_message(local, RT_OWNER, nullptr);
                                         }
                                         afterReturn();
                                     });
        }
        else if (row == 1) // (onClickReturnGroupObjects)
        {
            const std::string group = groupName(p->getGroupID());
            args["NAME"] = group;
            args["N"]    = llformat("%d", p->getGroupPrimCount());
            LLNotificationsUtil::add("ReturnObjectsDeededToGroup", args, LLSD(),
                                     [local, group](const LLSD& n, const LLSD& r)
                                     {
                                         if (LLNotificationsUtil::getSelectedOption(n, r) == 0 && parcelFor(local))
                                         {
                                             LLSD a;
                                             a["GROUPNAME"] = group;
                                             LLNotificationsUtil::add("GroupObjectsReturned", a);
                                             send_return_objects_message(local, RT_GROUP, nullptr);
                                         }
                                         afterReturn();
                                     });
        }
        else // (onClickReturnOtherObjects)
        {
            args["N"] = llformat("%d", p->getOtherPrimCount());
            const char* question = "ReturnObjectsNotOwnedBySelf";
            if (p->getIsGroupOwned())
            {
                args["NAME"] = groupName(p->getGroupID());
                question     = "ReturnObjectsNotOwnedByGroup";
            }
            else if (owner != gAgent.getID())
            {
                args["NAME"] = LLSLURL("agent", owner, "completename").getSLURLString();
                question     = "ReturnObjectsNotOwnedByUser";
            }
            LLNotificationsUtil::add(question, args, LLSD(),
                                     [local](const LLSD& n, const LLSD& r)
                                     {
                                         if (LLNotificationsUtil::getSelectedOption(n, r) == 0 && parcelFor(local))
                                         {
                                             LLNotificationsUtil::add("UnOwnedObjectsReturned");
                                             send_return_objects_message(local, RT_OTHER, nullptr);
                                         }
                                         afterReturn();
                                     });
        }
    }
    // One owner's objects (onClickReturnOwnerList): highlighted, then the classic question.
    void showOwner(const Owner& o)
    {
        LLParcel* p = parcel();
        if (!p || !ssland::canReturnAny(mPlace))
            return;
        uuid_list_t ids{ o.id };
        send_parcel_select_objects(p->getLocalID(), RT_LIST, &ids);
    }
    void returnOwner(const Owner& o)
    {
        LLParcel* p = parcel();
        if (!p || !ssland::canReturnAny(mPlace))
            return;
        const S32 local = p->getLocalID();
        uuid_list_t ids{ o.id };
        send_parcel_select_objects(local, RT_LIST, &ids);
        const std::string name = o.group ? groupName(o.id) : avatarName(o.id);
        LLSD args;
        args["NAME"] = name;
        args["N"]    = llformat("%d", o.count);
        const bool group = o.group;
        const LLUUID id = o.id;
        LLNotificationsUtil::add(group ? "ReturnObjectsDeededToGroup" : "ReturnObjectsOwnedByUser", args, LLSD(),
                                 [local, group, id, name](const LLSD& n, const LLSD& r)
                                 {
                                     if (LLNotificationsUtil::getSelectedOption(n, r) == 0 && parcelFor(local))
                                     {
                                         LLSD a;
                                         if (group)
                                         {
                                             a["GROUPNAME"] = name;
                                             LLNotificationsUtil::add("GroupObjectsReturned", a);
                                         }
                                         else
                                         {
                                             a["NAME"] = name;
                                             LLNotificationsUtil::add("OtherObjectsReturned2", a);
                                         }
                                         uuid_list_t list{ id };
                                         send_return_objects_message(local, RT_LIST, &list);
                                     }
                                     afterReturn();
                                 });
    }
    // Auto return (onCommitClean): sent when changed; a value classic would read as 0 is refused, said why.
    void commitClean()
    {
        LLParcel* p = parcel();
        if (!p || !ssland::canReturnAny(mPlace))
            return;
        const ssland::Parsed v = ssland::returnMinutes(mV.fClean);
        set(mV.objectsErr, v.error, "objectsErr");
        if (!v.ok || S32(v.value) == p->getCleanOtherTime())
            return;
        p->setCleanOtherTime(S32(v.value));
        mCleanShown = mV.fClean;
        send_other_clean_time_message(p->getLocalID(), S32(v.value));
        mStale = true;
    }
    // The owners list (onClickRefresh): asked of the selection's region; its reply comes to ssNewUILandOwnersReply.
    void askOwners(F64 now)
    {
        LLParcel*       p   = parcel();
        LLViewerRegion* reg = region();
        if (!p || !reg || !ssland::canReturnAny(mPlace))
            return;
        mOwnersAskedAt = now;
        mOwnersFirst   = true;
        mOwnersCame    = false;
        mOwnersFor     = p->getLocalID();
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_ParcelObjectOwnersRequest);
        msg->nextBlockFast(_PREHASH_AgentData);
        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
        msg->nextBlockFast(_PREHASH_ParcelData);
        msg->addS32Fast(_PREHASH_LocalID, p->getLocalID());
        msg->sendReliable(reg->getHost());
        mStale = true;
    }

public:
    // A ParcelObjectOwnersReply (processParcelObjectOwnersReply): this window's while it waits for one (true).
    bool takeOwners(LLMessageSystem* msg)
    {
        if (mClosed || mOwnersAskedAt < 0.0 || LLTimer::getElapsedSeconds() > mOwnersAskedAt + kOwnersWait)
            return false;
        if (!parcel() || parcel()->getLocalID() != mOwnersFor)
            return false;
        if (mOwnersFirst)
        {
            mOwners.clear();
            mOwnersFirst = false;
        }
        const S32 rows = msg->getNumberOfBlocksFast(_PREHASH_Data);
        for (S32 i = 0; i < rows; ++i)
        {
            Owner o;
            bool  online = false;
            msg->getUUIDFast(_PREHASH_Data, _PREHASH_OwnerID, o.id, i);
            msg->getBOOLFast(_PREHASH_Data, _PREHASH_IsGroupOwned, o.group, i);
            msg->getS32Fast(_PREHASH_Data, _PREHASH_Count, o.count, i);
            msg->getBOOLFast(_PREHASH_Data, _PREHASH_OnlineStatus, online, i);
            if (msg->has("DataExtended"))
                msg->getU32("DataExtended", "TimeStamp", o.time, i);
            if (o.id.notNull())
                mOwners.push_back(o);
        }
        mOwnersCame = true;
        mStale      = true;
        return true;
    }

private:
    // A list row's menu (the board's: Profile, then what the row's owner may do).
    void rowMenu(Rml::Event& e, int kind, int i)
    {
        const int button = buttonOf(e);
        e.StopPropagation();
        if (button > 1 || i < 0)
            return;
        std::vector<ssparts::MenuRow> rows;
        if (kind == 0 || kind == 1) // allowed, banned
        {
            const std::vector<sslandv::ListRow>& list = kind == 0 ? mV.allowed : mV.banned;
            if (size_t(i) >= list.size())
                return;
            LLUUID id;
            id.set(list[size_t(i)].id, false);
            (kind == 0 ? mSelAllowed : mSelBanned) = id;
            const bool ban = kind == 1;
            rows.push_back(menuRow("Profile", true, false, false, [id]() { LLAvatarActions::showProfile(id); }));
            rows.push_back(menuRow(ban ? "Lift the ban" : "Remove from the list", ban ? mPlace.canBan : mPlace.canAllow, true, true,
                                   [this, id, ban]() { if (!mClosed) unlist(id, ban); }));
        }
        else if (kind == 2) // experiences
        {
            if (size_t(i) >= mV.exps.size())
                return;
            LLUUID id;
            id.set(mV.exps[size_t(i)].id, false);
            mSelExp = id;
            const bool blocked = mV.exps[size_t(i)].bad, can = mPlace.canOptions;
            const S32  props   = experienceProperties(id);
            const bool movable = blocked ? !(props & LLExperienceCache::PROPERTY_GRID)
                                         : !(props & (LLExperienceCache::PROPERTY_PRIVILEGED | LLExperienceCache::PROPERTY_GRID));
            rows.push_back(menuRow("Profile", true, false, false, [id]() { LLFloaterReg::showInstance("experience_profile", id, true); }));
            rows.push_back(menuRow(blocked ? "Allow it instead" : "Block it instead", can && movable, false, false, [this, id, blocked]()
                                   { if (!mClosed) setExperience(id, blocked ? EXPERIENCE_KEY_TYPE_ALLOWED : EXPERIENCE_KEY_TYPE_BLOCKED); }));
            rows.push_back(menuRow("Remove from the list", can, true, true,
                                   [this, id]() { if (!mClosed) setExperience(id, EXPERIENCE_KEY_TYPE_NONE); }));
        }
        else // the owners
        {
            if (size_t(i) >= mV.owners.size())
                return;
            LLUUID id;
            id.set(mV.owners[size_t(i)].id, false);
            const auto it = std::find_if(mOwners.begin(), mOwners.end(), [&id](const Owner& o) { return o.id == id; });
            if (it == mOwners.end())
                return;
            const Owner o = *it;
            mSelOwner = id;
            rows.push_back(menuRow("Profile", true, false, false, [o]()
                                   {
                                       if (o.group)
                                           LLGroupActions::show(o.id);
                                       else
                                           LLAvatarActions::showProfile(o.id);
                                   }));
            rows.push_back(menuRow("Show their objects", true, false, false, [this, o]() { if (!mClosed) showOwner(o); }));
            rows.push_back(menuRow("Return their objects\xE2\x80\xA6", true, true, true, [this, o]() { if (!mClosed) returnOwner(o); }));
        }
        mStale = true;
        const float r = ratio();
        mPop = Pop::Row;
        set(mV.menuKind, int(Pop::Row), "menuKind");
        showMenu(std::move(rows), (e.GetParameter<float>("mouse_x", 0.f) - doc->GetAbsoluteLeft()) / r,
                 (e.GetParameter<float>("mouse_y", 0.f) - doc->GetAbsoluteTop()) / r + 2.f, {}, 200.f);
    }
    void openAddExp(Rml::Element* at)
    {
        if (!mV.expAdd)
            return;
        std::vector<ssparts::MenuRow> rows;
        rows.push_back(menuRow("Allow an experience\xE2\x80\xA6", true, false, false, [this]() { if (!mClosed) pickExperience(false); }));
        rows.push_back(menuRow("Block an experience\xE2\x80\xA6", true, false, false, [this]() { if (!mClosed) pickExperience(true); }));
        openMenuAt(Pop::AddExp, std::move(rows), 200.f, at, true);
    }

    // ---- Sound & media (LLPanelLandAudio, LLPanelLandMedia: the parcel changed, then the whole parcel's update) ----
    void commitSound(int kind)
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_MEDIA))
            return;
        switch (kind)
        {
            case sslandv::kSoundLocal: p->setParcelFlag(PF_SOUND_LOCAL, !p->getSoundLocal()); break;
            case sslandv::kVoice:
            {
                LLViewerRegion* reg = region();
                if (!reg || !reg->isVoiceEnabled()) // (the estate's: locked, as classic)
                    return;
                p->setParcelFlag(PF_ALLOW_VOICE_CHAT, !p->getParcelFlagAllowVoice());
                break;
            }
            case sslandv::kVoicePrivate:
            {
                LLViewerRegion* reg = region();
                if (!reg || !reg->isVoiceEnabled() || !p->getParcelFlagAllowVoice())
                    return;
                p->setParcelFlag(PF_USE_ESTATE_VOICE_CHAN, !p->getParcelFlagUseEstateVoiceChannel());
                break;
            }
            case sslandv::kMediaScale: p->setMediaAutoScale(p->getMediaAutoScale() ? 0 : 1); break;
            case sslandv::kMediaLoop:
                if (!LLMIMETypes::findAllowLooping(mediaMime(p))) // (DEV-10042: no loop for static kinds)
                    return;
                p->setMediaLoop(p->getMediaLoop() ? 0 : 1);
                break;
            case sslandv::kObscure: p->setObscureMOAP(!p->getObscureMOAP()); break;
            default: return;
        }
        send(p);
    }
    // The music's address (onCommitMusicUrl): trimmed, kept in the classic stream history, sent.
    void commitMusic()
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_MEDIA))
            return;
        std::string url = mV.fMusic;
        LLStringUtil::trim(url);
        if (url == p->getMusicURL())
            return;
        if (!url.empty())
        {
            LLSD       streams = gSavedSettings.getLLSD("StreamList");
            bool       found   = false;
            const LLSD audio   = streams["audio"];
            for (LLSD::array_const_iterator i = audio.beginArray(); i != audio.endArray(); ++i)
                found = found || LLStringUtil::compareInsensitive(i->asString(), url) == 0;
            if (!found)
                streams["audio"].append(url);
            gSavedSettings.setLLSD("StreamList", streams);
        }
        p->setMusicURL(url);
        mMusicShown = url;
        send(p);
    }
    void commitMediaDesc()
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_MEDIA) || mV.fMediaDesc == p->getMediaDesc())
            return;
        p->setMediaDesc(mV.fMediaDesc);
        mMediaDescShown = mV.fMediaDesc;
        send(p);
    }
    // The kind (onCommitType): another kind takes its default MIME type.
    void setKind(const std::string& widget)
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_MEDIA) || LLMIMETypes::widgetType(mediaMime(p)) == widget)
            return;
        p->setMediaType(LLMIMETypes::findDefaultMimeType(widget));
        send(p);
    }
    static std::string kindLabel(const std::string& widget)
    {
        const auto it = LLMIMETypes::sWidgetMap.find(widget);
        return ssland::mediaKindLabel(widget, it == LLMIMETypes::sWidgetMap.end() ? std::string() : it->second.mLabel);
    }
    void openKinds(Rml::Element* at)
    {
        if (!mPlace.canMedia)
            return;
        std::vector<ssparts::MenuRow> view;
        std::string                   noneWidget;
        for (const auto& w : LLMIMETypes::sWidgetMap)
        {
            const std::string widget = w.first;
            if (w.second.mDefaultMimeType == LLMIMETypes::getDefaultMimeType())
            {
                noneWidget = widget; // (last, as the classic list has it)
                continue;
            }
            view.push_back(menuRow(kindLabel(widget), true, false, false, [this, widget]() { if (!mClosed) setKind(widget); },
                                   widget == mPlace.mediaWidget));
        }
        if (!noneWidget.empty())
            view.push_back(menuRow(kindLabel(noneWidget), true, true, false, [this, noneWidget]() { if (!mClosed) setKind(noneWidget); },
                                   noneWidget == mPlace.mediaWidget));
        openMenuAt(Pop::Kind, std::move(view), 180.f, at, false);
    }
    // The media's address: the classic URL entry asks (it finds the MIME type), then the address and the type are sent
    // as the panel's setMediaType and setMediaURL send them.
    void changeUrl()
    {
        LLParcel* p = parcel();
        if (!p || !LLViewerParcelMgr::isParcelModifiableByAgent(p, GP_LAND_CHANGE_MEDIA))
            return;
        const std::string myKey = key;
        const S32 parcelId = p->getLocalID();
        mUrlEntry = LLFloaterURLEntry::show(
            [myKey, parcelId](const std::string& url, const std::string& mime)
            {
                LandWindow* w = byKey(myKey);
                LLParcel*   q = w ? w->parcel() : nullptr;
                if (!q || q->getLocalID() != parcelId || !LLViewerParcelMgr::isParcelModifiableByAgent(q, GP_LAND_CHANGE_MEDIA))
                    return;
                std::string trimmed = url;
                LLStringUtil::trim(trimmed);
                q->setMediaType(mime);
                q->setMediaCurrentURL(url);
                q->setMediaURL(trimmed);
                w->send(q);
            },
            p->getMediaURL());
    }

    // ---- Environment (LLPanelLandEnvironment, LLPanelEnvironmentInfo) ----
    // Asked as the classic panel asks: for the parcel shown, in your region, again when the parcel's version changes.
    void askEnv(LLParcel* p)
    {
        if (!p || mTab != ssland::Tab::Environment || !LLEnvironment::instance().isExtendedEnvironmentEnabled())
            return;
        LLViewerRegion* mine = gAgent.getRegion();
        LLViewerRegion* reg  = region();
        if (!mine || (reg && reg->getRegionID() != mine->getRegionID()))
            return;
        const S32  id      = p->getLocalID();
        const S32  version = p->getParcelEnvironmentVersion();
        const bool other   = id != mEnvFor || mine->getRegionID() != mEnvRegion;
        if (!other && mEnvAsked && version == mEnvVersion)
            return;
        if (other)
        {
            mEnv.reset();
            mEnvPending = false;
        }
        mEnvFor     = id;
        mEnvRegion  = mine->getRegionID();
        mEnvVersion = version;
        mEnvAsked   = true;
        LLEnvironment::instance().requestParcel(id, envCallback());
    }
    LLEnvironment::environment_apply_fn envCallback() const
    {
        const std::string myKey = key;
        return [myKey](S32 parcelId, LLEnvironment::EnvironmentInfo::ptr_t env)
        {
            if (LandWindow* w = byKey(myKey))
                w->envCame(parcelId, env);
        };
    }
    void envCame(S32 parcelId, LLEnvironment::EnvironmentInfo::ptr_t env)
    {
        if (mClosed || parcelId != mEnvFor || !env) // (another parcel's: discarded, as classic)
            return;
        mEnv        = env;
        mEnvPending = false;
        mStale      = true;
        // the open day editor follows the parcel's day (updateEditFloater)
        LLFloaterEditExtDayCycle* ed = dynamic_cast<LLFloaterEditExtDayCycle*>(LLFloaterReg::findInstance("env_edit_extdaycycle"));
        if (!ed || !ed->isInVisibleChain() || !mEditConn.connected())
            return;
        LLParcel* p = parcel();
        if (!env->mDayCycle || !p || !LLEnvironment::instance().canAgentUpdateParcelEnvironment(p))
        {
            mEditConn.disconnect();
            if (ed->isDirty())
                ed->refresh();
            else
                ed->closeFloater();
        }
        else if (ed->getEditingAssetId() != env->mDayCycle->getAssetId())
            ed->setEditDayCycle(env->mDayCycle);
    }
    bool envEditable()
    {
        LLParcel* p = parcel();
        return p && mEnv && mPlace.env == ssland::Place::Env::Ready && mPlace.canEnv && p->getLocalID() == mEnvFor &&
               LLEnvironment::instance().canAgentUpdateParcelEnvironment(p);
    }
    // A day slider moved: shown at once, sent once it rests (classic sends on mouse up).
    void slideEnv(bool length, float hours)
    {
        if (!envEditable())
            return;
        const float day = ssland::dayHoursOf(mEnv->mDayLength.value()), off = ssland::offsetHoursOf(mEnv->mDayOffset.value());
        const float v   = length ? ssland::envSnap(hours, ssland::kDayHoursMin, ssland::kDayHoursMax)
                                 : ssland::envSnap(hours, ssland::kOffsetMin, ssland::kOffsetMax);
        if (!mEnvPending)
        {
            if (v == (length ? day : off)) // (the slider set from the parcel's value: nothing moved)
                return;
            mDayPending    = day;
            mOffsetPending = off;
        }
        (length ? mDayPending : mOffsetPending) = v;
        mEnvPending  = true;
        mEnvCommitAt = LLTimer::getElapsedSeconds() + kEnvSettle;
        mStale       = true;
    }
    void commitEnvSliders() // (commitDayLenOffsetChanges)
    {
        if (!mEnvPending)
            return;
        mEnvPending = false;
        mStale      = true;
        if (!envEditable())
            return;
        const S64 len = S64(std::llround(double(mDayPending) * 3600.0)), off = S64(ssland::offsetSecondsOf(mOffsetPending));
        if (len == mEnv->mDayLength.value() && ssland::offsetHoursOf(off) == ssland::offsetHoursOf(mEnv->mDayOffset.value()))
            return;
        mEnv->mDayLength = S64Seconds(len); // (as classic: the panel's copy shows the change until the answer comes)
        mEnv->mDayOffset = S64Seconds(off);
        LLEnvironment::instance().updateParcel(mEnvFor, LLSettingsDay::ptr_t(), S32(len), S32(off), LLEnvironment::altitudes_vect_t(), envCallback());
    }
    // Time of day here (udpateApparentTimeOfDay), from the shown length and offset.
    std::string timeNow() const
    {
        if (mPlace.env != ssland::Place::Env::Ready || !mEnv)
            return std::string();
        const long long len = mEnvPending ? std::llround(double(mDayPending) * 3600.0) : (long long)mEnv->mDayLength.value();
        const long long off = mEnvPending ? ssland::offsetSecondsOf(mOffsetPending) : (long long)mEnv->mDayOffset.value();
        static LLCachedControl<bool> use24(gSavedSettings, "Use24HourClock", false);
        return ssland::timeOfDay((long long)LLDate::now().secondsSinceEpoch(), len, off, use24);
    }
    // Use one from inventory... (onBtnSelect, onPickerCommitted: the item's name, its no-modify / no-transfer flags)
    void envPick()
    {
        if (!envEditable())
            return;
        LLFloaterSettingsPicker* picker = static_cast<LLFloaterSettingsPicker*>(mEnvPicker.get());
        if (!picker)
        {
            picker     = new LLFloaterSettingsPicker(pickerHelper(), LLUUID::null);
            mEnvPicker = picker->getHandle();
            const std::string myKey = key;
            picker->setCommitCallback([myKey](LLUICtrl*, const LLSD& data)
                                      {
                                          if (LandWindow* w = byKey(myKey))
                                              w->envPicked(data["ItemId"].asUUID());
                                      });
        }
        LLUUID item;
        if (mEnv->mDayCycle)
            item = LLFloaterSettingsPicker::findItemID(mEnv->mDayCycle->getAssetId(), false);
        picker->setSettingsFilter(LLSettingsType::ST_NONE);
        picker->setSettingsItemId(item);
        picker->openFloater();
        picker->setFocus(true);
    }
    void envPicked(const LLUUID& itemId)
    {
        LLInventoryItem* item = gInventory.getItem(itemId);
        if (!item || !envEditable())
            return;
        commitEnvSliders();
        U32 flags = 0;
        if (!item->getPermissions().allowOperationBy(PERM_MODIFY, gAgent.getID()))
            flags |= LLSettingsBase::FLAG_NOMOD;
        if (!item->getPermissions().allowOperationBy(PERM_TRANSFER, gAgent.getID()))
            flags |= LLSettingsBase::FLAG_NOTRANS;
        LLEnvironment::instance().updateParcel(mEnvFor, item->getAssetUUID(), item->getName(), LLEnvironment::NO_TRACK, S32(mEnv->mDayLength.value()),
                                               S32(mEnv->mDayOffset.value()), flags, LLEnvironment::altitudes_vect_t(), envCallback());
    }
    // Customize... (onBtnEdit): the classic day cycle editor, its commit this window's while it is open.
    void envEdit()
    {
        if (!envEditable())
            return;
        commitEnvSliders();
        LLSD params(LLSDMap(LLFloaterEditExtDayCycle::KEY_EDIT_CONTEXT, LLFloaterEditExtDayCycle::VALUE_CONTEXT_PARCEL)(
            LLFloaterEditExtDayCycle::KEY_DAY_LENGTH, S32(mEnv->mDayLength.value())));
        LLFloaterEditExtDayCycle* ed = dynamic_cast<LLFloaterEditExtDayCycle*>(LLFloaterReg::getInstance("env_edit_extdaycycle", params));
        if (!ed)
            return;
        if (!mEditConn.connected())
        {
            const std::string myKey = key;
            mEditConn = ed->setEditCommitSignal([myKey](LLSettingsDay::ptr_t day)
                                                {
                                                    if (LandWindow* w = byKey(myKey))
                                                        w->envEdited(day);
                                                });
        }
        ed->openFloater(params);
        if (mEnv->mDayCycle)
        {
            ed->setEditDayCycle(mEnv->mDayCycle);
            ed->setEditName(mEnv->mDayCycleName);
        }
        else
            ed->setEditDefaultDayCycle();
    }
    void envEdited(LLSettingsDay::ptr_t day) // (onEditCommitted)
    {
        LLEnvironment::instance().clearEnvironment(LLEnvironment::ENV_EDIT);
        LLEnvironment::instance().updateEnvironment();
        if (!day || !envEditable())
            return;
        const size_t was = mEnv->mDayCycle ? mEnv->mDayCycle->getHash() : 0;
        if (day->getHash() == was)
            return;
        LLEnvironment::instance().updateParcel(mEnvFor, day, S32(mEnv->mDayLength.value()), S32(mEnv->mDayOffset.value()),
                                               LLEnvironment::altitudes_vect_t(), envCallback());
    }
    // Use the region's (onBtnDefault): asked first, as classic asks.
    void envReset()
    {
        if (!envEditable())
            return;
        const std::string myKey = key;
        const S32 parcelId = mEnvFor;
        LLNotificationsUtil::add("SettingsConfirmReset", LLSD(), LLSD(),
                                 [myKey, parcelId](const LLSD& notif, const LLSD& resp)
                                 {
                                     if (LLNotificationsUtil::getSelectedOption(notif, resp) != 0)
                                         return;
                                     LandWindow* w = byKey(myKey);
                                     LLEnvironment::instance().resetParcel(parcelId, w ? w->envCallback() : LLEnvironment::environment_apply_fn());
                                 });
    }

    // ---- the actions ----
    void act(ssland::Act a)
    {
        LLViewerParcelMgr* pm = LLViewerParcelMgr::getInstance();
        LLParcel*          p  = parcel();
        switch (a)
        {
            case ssland::Act::BuyLand:     if (mPlace.canBuy) pm->startBuyLand(false); break;
            case ssland::Act::BuyForGroup: if (mPlace.canBuyForGroup) pm->startBuyLand(true); break;
            case ssland::Act::BuyPass:     if (mPlace.passSold) LLPanelLandGeneral::onClickBuyPass(nullptr); break; // (classic's LandBuyPass question)
            case ssland::Act::SellLand:    if (mPlace.canSell) pm->startSellLand(); break;
            case ssland::Act::StopSelling: // (LLPanelLandGeneral::onClickStopSellLand)
                if (p && mPlace.canSell)
                {
                    p->setParcelFlag(PF_FOR_SALE, false);
                    p->setSalePrice(0);
                    p->setAuthorizedBuyerID(LLUUID::null);
                    send(p);
                }
                break;
            case ssland::Act::Landmark:    if (mPlace.here && mPlace.canShowLocation) LLFloaterReg::showInstance("add_landmark"); break;
            case ssland::Act::ShowOnMap:
                if (LLViewerRegion* reg = region(); reg && p)
                    if (LLFloaterWorldMap* map = LLFloaterWorldMap::getInstance())
                    {
                        map->trackLocation(reg->getPosGlobalFromRegion(p->getCenterpoint()));
                        LLFloaterReg::showInstance("world_map", "center");
                    }
                break;
            case ssland::Act::Deed:        if (mPlace.canDeed) pm->startDeedLandToGroup(); break;
            case ssland::Act::ScriptUse:   if (p) LLFloaterReg::showInstance("script_limits"); break;
            case ssland::Act::ListObjects: // (LLPanelLandObjects::onClickListObjects: Area Search on this parcel)
                if (p && mPlace.canListObjects)
                    if (FSAreaSearch* search = LLFloaterReg::showTypedInstance<FSAreaSearch>("area_search"))
                        search->pinParcel(p->getLocalID());
                break;
            case ssland::Act::OpenClassic: openClassic(); return;
            case ssland::Act::Abandon:     if (mPlace.canRelease) pm->startReleaseLand(); break;
            case ssland::Act::Reclaim:     if (mPlace.regionOwner && mPlace.canReclaim) pm->reclaimParcel(); break;
        }
        mStale = true;
    }

    // ---- its menus (the window's, decision 26) ----
    static ssparts::MenuRow menuRow(const std::string& label, bool on, bool sep, bool bad, std::function<void()> run, bool check = false,
                                    const std::string& note = std::string())
    {
        ssparts::MenuRow r;
        r.label = label;
        r.off   = !on;
        r.sep   = sep;
        r.bad   = bad;
        r.check = check;
        r.on    = check;
        r.note  = note;
        r.run   = std::move(run);
        return r;
    }
    bool menuFor(Pop kind) const { return menuOpen() && mPop == kind; }
    // Opens `rows` `width` dp wide under `at` (`right`: its right edge at the element's).
    void openMenuAt(Pop kind, std::vector<ssparts::MenuRow> rows, float width, Rml::Element* at, bool right)
    {
        if (!doc || !at || rows.empty())
            return;
        const float r    = ratio();
        const float left = (at->GetAbsoluteLeft() - doc->GetAbsoluteLeft()) / r;
        const float x    = right ? left + at->GetOffsetWidth() / r - width : left;
        const float y    = (at->GetAbsoluteTop() - doc->GetAbsoluteTop() + at->GetOffsetHeight()) / r + 4.f;
        mPop             = kind;
        set(mV.menuKind, int(kind), "menuKind");
        showMenu(std::move(rows), x, y, {}, width);
    }
    void openMore(Rml::Element* at)
    {
        std::vector<ssparts::MenuRow> view;
        for (const ssland::Item& i : ssland::more(mPlace))
        {
            const ssland::Act a = i.act;
            view.push_back(menuRow(ssland::actLabel(a), i.on, i.groupStart, i.bad, [this, a]() { if (!mClosed) act(a); }));
        }
        openMenuAt(Pop::More, std::move(view), 220.f, at, true);
    }
    // The group: picked from your groups (the classic group picker's list), or none.
    void openGroups(Rml::Element* at)
    {
        LLParcel* p = parcel();
        if (!p || !mPlace.canSetGroup)
            return;
        const LLUUID now = p->getGroupID();
        std::vector<ssparts::MenuRow> view;
        view.push_back(menuRow("None", true, false, false, [this]() { if (!mClosed) setGroup(LLUUID::null); }, now.isNull()));
        for (const LLGroupData& g : gAgent.mGroups)
        {
            const LLUUID id = g.mID;
            view.push_back(menuRow(g.mName, true, view.size() == 1, false, [this, id]() { if (!mClosed) setGroup(id); }, id == now));
        }
        openMenuAt(Pop::Group, std::move(view), 240.f, at, true);
    }
    void openCategories(Rml::Element* at)
    {
        if (!mPlace.loaded || !ssland::categoryEnabled(mPlace))
            return;
        std::vector<ssparts::MenuRow> view;
        for (const ssland::Category& c : ssland::categories())
        {
            const int id = c.id;
            view.push_back(menuRow(c.label, true, false, false, [this, id]() { if (!mClosed) setCategory(id); }, id == mPlace.category));
        }
        openMenuAt(Pop::Category, std::move(view), 200.f, at, true);
    }
    // A menu button (pressed, not clicked: .wmenukeep): its menu toggles.
    template <typename Open> void menuButton(Rml::Event& e, Pop kind, Open open)
    {
        const int button = buttonOf(e);
        e.StopPropagation(); // (the body's press would close what this opens)
        if (button != 0)
            return;
        if (menuFor(kind))
            closeMenu();
        else
            open(e.GetCurrentElement());
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {}); // (a press anywhere: the frame closes an open menu)
        mEvents.onLeft("owner", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            LLParcel* p = parcel();
            if (!p)
                return;
            if (p->getIsGroupOwned()) // (LLPanelLandGeneral::onClickProfile)
                LLGroupActions::show(p->getGroupID());
            else if (p->getOwnerID().notNull())
                LLAvatarActions::showProfile(p->getOwnerID());
        });
        mEvents.onLeft("group", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (LLParcel* p = parcel(); p && p->getGroupID().notNull())
                LLGroupActions::show(p->getGroupID());
        });
        mEvents.onLeft("fact", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || size_t(i) >= mV.facts.size() || !mV.facts[size_t(i)].link)
                return;
            if (LLParcel* p = parcel(); p && p->getGroupID().notNull() && mV.facts[size_t(i)].label == "Group")
                LLGroupActions::show(p->getGroupID());
        });
        mEvents.on("more", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::More, [this](Rml::Element* at) { openMore(at); }); });
        mEvents.onLeft("act", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::vector<ssland::Item> face = ssland::face(mPlace);
            const int                       i    = a.num(0);
            if (i >= 0 && size_t(i) < face.size() && face[size_t(i)].on)
                act(face[size_t(i)].act);
        });
        mEvents.onLeft("tab", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i >= 0 && i < ssland::kTabs)
                setTab(ssland::Tab(i));
        });
        mEvents.on("fName", [this](Rml::Event&, const ssparts::EvArgs&) { commitName(); });
        mEvents.on("fDesc", [this](Rml::Event&, const ssparts::EvArgs&) { commitDesc(); });
        mEvents.onLeft("tog", [this](Rml::Event&, const ssparts::EvArgs& a) { toggle(a.num(0)); });
        mEvents.onLeft("seg", [this](Rml::Event&, const ssparts::EvArgs& a) { choose(a.num(0), a.num(1)); });
        mEvents.on("pickGroup", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::Group, [this](Rml::Element* at) { openGroups(at); }); });
        mEvents.on("pickCategory", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            menuButton(e, Pop::Category, [this](Rml::Element* at) { openCategories(at); });
        });
        mEvents.onLeft("snapshot", [this](Rml::Event&, const ssparts::EvArgs&) { pickTexture(false); });
        mEvents.onLeft("rules", [this](Rml::Event&, const ssparts::EvArgs&) { set(mV.rulesOpen, !mV.rulesOpen, "rulesOpen"); });
        // Access
        mEvents.onLeft("passTo", [this](Rml::Event&, const ssparts::EvArgs& a) { passTo(a.num(0)); });
        mEvents.on("fPrice", [this](Rml::Event&, const ssparts::EvArgs&) { commitPass(true); });
        mEvents.on("fHours", [this](Rml::Event&, const ssparts::EvArgs&) { commitPass(false); });
        mEvents.onLeft("setLanding", [this](Rml::Event&, const ssparts::EvArgs&) { setLanding(true); });
        mEvents.onLeft("clearLanding", [this](Rml::Event&, const ssparts::EvArgs&) { setLanding(false); });
        mEvents.onLeft("addAllowed", [this](Rml::Event& e, const ssparts::EvArgs&) { addPeople(false, e.GetCurrentElement()); });
        mEvents.onLeft("addBanned", [this](Rml::Event& e, const ssparts::EvArgs&) { addPeople(true, e.GetCurrentElement()); });
        mEvents.on("addExp", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::AddExp, [this](Rml::Element* at) { openAddExp(at); }); });
        mEvents.on("allowedRow", [this](Rml::Event& e, const ssparts::EvArgs& a) { rowMenu(e, 0, a.num(0)); });
        mEvents.on("bannedRow", [this](Rml::Event& e, const ssparts::EvArgs& a) { rowMenu(e, 1, a.num(0)); });
        mEvents.on("expRow", [this](Rml::Event& e, const ssparts::EvArgs& a) { rowMenu(e, 2, a.num(0)); });
        // Objects
        mEvents.onLeft("show", [this](Rml::Event&, const ssparts::EvArgs& a) { showObjects(a.num(0)); });
        mEvents.onLeft("ret", [this](Rml::Event&, const ssparts::EvArgs& a) { returnObjects(a.num(0)); });
        mEvents.on("fClean", [this](Rml::Event&, const ssparts::EvArgs&) { commitClean(); });
        mEvents.onLeft("ownersAgain", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mV.ownersBusy)
                askOwners(LLTimer::getElapsedSeconds());
        });
        mEvents.onLeft("listObjects", [this](Rml::Event&, const ssparts::EvArgs&) { act(ssland::Act::ListObjects); });
        mEvents.on("ownerRow", [this](Rml::Event& e, const ssparts::EvArgs& a) { rowMenu(e, 3, a.num(0)); });
        // Sound & media
        mEvents.on("fMusic", [this](Rml::Event&, const ssparts::EvArgs&) { commitMusic(); });
        mEvents.on("fMediaDesc", [this](Rml::Event&, const ssparts::EvArgs&) { commitMediaDesc(); });
        mEvents.on("pickKind", [this](Rml::Event& e, const ssparts::EvArgs&) { menuButton(e, Pop::Kind, [this](Rml::Element* at) { openKinds(at); }); });
        mEvents.onLeft("mediaUrl", [this](Rml::Event&, const ssparts::EvArgs&) { changeUrl(); });
        mEvents.onLeft("mediaTexture", [this](Rml::Event&, const ssparts::EvArgs&) { pickTexture(true); });
        // Environment
        mEvents.on("dayLen", [this](Rml::Event&, const ssparts::EvArgs& a) { if (!a.empty()) slideEnv(true, realOf(a[0])); });
        mEvents.on("dayOffset", [this](Rml::Event&, const ssparts::EvArgs& a) { if (!a.empty()) slideEnv(false, realOf(a[0])); });
        mEvents.onLeft("envPick", [this](Rml::Event&, const ssparts::EvArgs&) { envPick(); });
        mEvents.onLeft("envEdit", [this](Rml::Event&, const ssparts::EvArgs&) { envEdit(); });
        mEvents.onLeft("envReset", [this](Rml::Event&, const ssparts::EvArgs&) { envReset(); });
    }
};

LandWindow* findLand()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (LandWindow* l = dynamic_cast<LandWindow*>(w))
                return l;
    return nullptr;
}

// Opens (or toggles) the window; run from the idle loop, never inside a click (ssNewUIShowLand). The parcel is chosen as
// LLFloaterLand::onOpen chooses it: the one you stand on when asked for (the navigation bar's current_parcel) or when
// nothing is selected, else the selection.
void showLandNow(bool currentParcel, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || !LLFloaterReg::canShowInstance("about_land", LLSD()))
        return;
    LandWindow* open = findLand();
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        windows.close(open);
        return;
    }
    LLViewerParcelMgr* pm = LLViewerParcelMgr::getInstance();
    if (currentParcel || pm->selectionEmpty())
        pm->selectParcelAt(gAgent.getPositionGlobal());
    if (SSNewUIWindow* w = windows.open(kKind))
        w->reveal(std::string());
}
} // namespace

bool ssNewUIShowLand(const LLSD& key, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssroute::opensNative(kKind, windows.routeState()))
        return false; // the classic floater, as before (or inside the bypass: "Open classic About Land")
    if (!LLFloaterReg::canShowInstance("about_land", key))
        return true; // refused as the classic one would be (RLVa @showloc): nothing opens
    const bool current = key.isMap() && key["current_parcel"].asBoolean();
    // Opened at the next idle, never here: About this place is asked for from inside RmlUi clicks (the place chip's menu),
    // and opening a window there changes documents while the click's data-event expression still runs.
    doOnIdleOneTime([current, toggle]() { showLandNow(current, toggle); });
    return true;
}

void ssNewUICloseLand()
{
    if (!SSNewUIWindows::instance().active())
        return;
    if (LandWindow* l = findLand())
        SSNewUIWindows::instance().close(l);
}

void ssNewUILandCovenant(const LLUUID& region, const std::string* estate, const LLUUID* owner, const std::string* text, bool none)
{
    if (region.notNull() && region != gCovenant.region)
    {
        gCovenant = Covenant{};
        gCovenant.region = region;
    }
    if (estate)
        gCovenant.estate = *estate;
    if (owner)
        gCovenant.owner = *owner;
    if (text)
    {
        gCovenant.text = *text;
        gCovenant.none = none;
        gCovenant.came = true;
    }
    if (SSNewUIWindows::instance().active())
        if (LandWindow* l = findLand())
            l->covenantCame();
}

bool ssNewUILandOwnersReply(LLMessageSystem* msg)
{
    if (!msg || !SSNewUIWindows::instance().active())
        return false;
    LandWindow* l = findLand();
    return l && l->takeOwners(msg);
}

void ssNewUIRegisterLand(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "About this place";
    k.place   = { 16.f, 40.f, kPanelW, kPanelH }; // top left, under the bar (boards 27 to 27d)
    k.minW    = 460.f;
    k.minH    = 360.f;
    k.multi   = false; // one, as the classic floater
    k.restore = false; // not reopened at login (its selection is gone)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<LandWindow>(); };
    windows.registerKind(k);
}
