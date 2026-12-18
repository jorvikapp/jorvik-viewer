#include "llviewerprecompiledheaders.h"
#include "ssnewuichatcards.h"
#include "ssnewuiavatar.h"
#include "ssnewuipersoncard.h" // ssperson::hoverCardText
#include "llurlregistry.h"
#include "llchatimagecache.h"
#include "llchatimagepreview.h"
#include "llslurl.h"
#include "lluri.h"
#include "llagent.h"
#include "llremoteparcelrequest.h"
#include "llviewerregion.h"
#include "llworldmap.h"
#include "llworldmapmessage.h"
#include "llregionhandle.h"
#include "llviewernetwork.h"
#include "llviewertexture.h"
#include "llinventorymodel.h"
#include "ssrmluiatlas.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llfloatersidepanelcontainer.h"
#include "llfloaterreg.h"
#include "llurlaction.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llframetimer.h"
#include "sschatimageplay.h"
#include <algorithm>
#include <array>
#include <memory>
#include <new>

namespace
{
constexpr size_t kPlaces = 32;
constexpr F32 kPictureArea = 256.f * 144.f;

struct Place final : LLRemoteParcelInfoObserver
{
    std::string url, title, text;
    LLUUID parcel, snapshot;
    LLVector3d global;
    F64 used = 0, nextLookup = 0, nextRegionRequest = 0;
    bool located = false, requesting = false, ready = false;

    ~Place() override
    {
        if (parcel.notNull() && LLRemoteParcelInfoProcessor::instanceExists())
            LLRemoteParcelInfoProcessor::getInstance()->removeObserver(parcel, this);
    }
    void processParcelInfo(const LLParcelData& data) override
    {
        if (data.parcel_id != parcel) return;
        try
        {
            auto newTitle = utf8str_truncate(data.name, 96);
            auto newText = utf8str_truncate(data.desc, 256);
            title.swap(newTitle); text.swap(newText); snapshot = data.snapshot_id;
            ready = true; requesting = false;
        }
        catch (const std::bad_alloc&) { requesting = false; }
    }
    void setParcelID(const LLUUID& id) override
    {
        if (id.isNull()) { requesting = false; return; }
        auto* processor = LLRemoteParcelInfoProcessor::getInstance();
        if (parcel.notNull() && parcel != id) processor->removeObserver(parcel, this);
        parcel = id;
        processor->addObserver(parcel, this);
        processor->sendParcelInfoRequest(parcel); // existing coalescing / timeout
    }
    void setErrorStatus(S32, const std::string&) override { requesting = false; }
};
std::array<std::unique_ptr<Place>, kPlaces> sPlaces;
F64 sNextLookup = 0;
struct ImageEntry
{
    LLUUID asset;
    LLPointer<LLViewerTexture> texture;
    F64 used = 0;
};
std::array<ImageEntry, 32> sImages;
F64 sNextImage = 0;

std::string inlineAsset(const LLUUID& asset)
{
    const F64 now = LLTimer::getTotalSeconds();
    ImageEntry* entry = nullptr;
    for (auto& candidate : sImages)
        if (candidate.texture && candidate.asset == asset) { entry = &candidate; break; }
    if (!entry)
    {
        if (now < sNextImage) return {};
        for (auto& candidate : sImages)
            if (!candidate.texture || now - candidate.used > 30.0) { entry = &candidate; break; }
        if (!entry) return {}; // no fetch before bounded-slot admission
        ImageEntry next;
        next.asset = asset; next.used = now;
        sNextImage = now + .25;
        next.texture = ssnewui::sizedPicture(asset, kPictureArea);
        *entry = std::move(next);
    }
    entry->used = now;
    return SSRmlUiAtlas::instance().viewerImageSource(entry->texture, kPictureArea);
}


std::string picture(const LLUUID& id)
{
    if (id.isNull()) return {};
    return SSRmlUiAtlas::instance().viewerImageSource(
        ssnewui::sizedPicture(id, kPictureArea), kPictureArea);
}

Place* place(const std::string& url)
{
    if (!RlvActions::canShowLocation()) return nullptr;
    const F64 now = LLTimer::getTotalSeconds();
    Place* result = nullptr;
    for (auto& entry : sPlaces) if (entry && entry->url == url) { result = entry.get(); break; }
    if (!result)
        for (auto& entry : sPlaces)
            if (!entry || now - entry->used > 60.0)
            {
                // New observer identity makes late capability replies harmless.
                auto replacement = std::make_unique<Place>();
                replacement->url = url;
                entry = std::move(replacement); result = entry.get(); break;
            }
    if (!result) return nullptr;
    result->used = now;
    if (result->ready || now < result->nextLookup || now < sNextLookup) return result;
    result->requesting = false; // a lost UDP/capability answer may retry after the deadline
    result->nextLookup = now + 60.0;
    const LLSLURL target(url);
    if (target.getType() != LLSLURL::LOCATION || !gAgent.getRegion()) return result;
    if (!target.getGrid().empty() && LLGridManager::getInstance()->getGrid(target.getGrid()) != LLGridManager::getInstance()->getGrid()) return result;
    sNextLookup = now + .25; result->nextLookup = now + 60.0;
    if (const auto* sim = LLWorldMap::getInstance()->simInfoFromName(target.getRegion()))
    {
        result->global = from_region_handle(sim->getHandle()) + LLVector3d(target.getPosition());
        result->located = true;
        const auto capability = gAgent.getRegion()->getCapability("RemoteParcelRequest");
        if (!capability.empty())
        {
            result->requesting = LLRemoteParcelInfoProcessor::getInstance()->requestRegionParcelInfo(
                capability, LLUUID::null, target.getPosition(), result->global, result->getObserverHandle());
        }
    }
    else
    {
        // This overload populates the shared map cache WITHOUT replacing the
        // navigation callback (the callback overload has a single global slot).
        if (now >= result->nextRegionRequest)
        {
            LLWorldMapMessage::getInstance()->sendNamedRegionRequest(target.getRegion());
            result->nextRegionRequest = now + 60.0;
        }
        result->nextLookup = now + 1.0;
    }
    return result;
}

bool isImageUrl(const std::string& url)
{
    std::string host, reason;
    return LLChatImageCache::checkUrl(url, host, reason) && LLChatImageCache::looksLikeImage(url, host);
}

// #265 An animated image card's player (ssnewuichatcards.h): its link, play time, and the lease of the frame it shows
// (frames 1..n: frame 0 is the card's own still, ChatCardView::pictureSource, whose lease the window keeps).
struct Player
{
    std::string url; // empty: free (its lease may still retire one frame)
    sschatimg::Clock clock;
    SSRmlUiFrameLease lease;
    U32 askedFrame = 0, advancedFrame = 0;
    F64 askedAt = 0;
    int rank = 0;
};
std::array<Player, sschatimg::kMaxPlayingCards> sPlayers;
U32 sPlayersFrame = 0;
bool sPlayersSeen = false;

bool resting(const Player& p, U32 frame) { return frame - p.askedFrame > 1; } // not asked for this frame or the last

S32 animateSetting()
{
    static LLCachedControl<S32> animate(gSavedSettings, "ChatImageAnimate", 2);
    return animate();
}

// A player for `url`: a free one, else the one resting longest, else one playing further down (a higher rank) than this
// card; none when every player plays a card at least as new.
Player* admit(const std::string& url, int rank, U32 frame)
{
    Player* pick = nullptr;
    for (auto& p : sPlayers)
        if (p.url.empty()) { pick = &p; break; }
    if (!pick)
        for (auto& p : sPlayers)
            if (resting(p, frame) && (!pick || p.askedAt < pick->askedAt)) pick = &p;
    if (!pick)
        for (auto& p : sPlayers)
            if (p.rank > rank && (!pick || p.rank > pick->rank)) pick = &p;
    if (!pick) return nullptr;
    pick->lease.hide(); // (the card it played shows its still at its window's next sync; the lease goes a frame later)
    pick->url = url;
    pick->clock.rest();
    pick->advancedFrame = frame - 1;
    return pick;
}

// The frame for now (once a frame): the cache's animation looked up again (its pointers live only until the cache
// changes); evicted or no longer animated, the player shows nothing and the card its own state.
void advance(Player& p, F64 now)
{
    S32 width = 0, height = 0;
    const LLChatImageAnim* anim = nullptr;
    if (!LLChatImageCache::instance().getThumbnail(p.url, width, height, &anim) || !anim || !anim->isAnimated())
    {
        p.lease.hide();
        return;
    }
    p.clock.advance(now);
    bool finished = false; // (played out: the last frame stays, and its lease is only touched)
    const size_t index = std::min(anim->frameAt(p.clock.playTime, finished), anim->frames.size() - 1);
    if (index == 0)
        p.lease.hide(); // the card's still is the first frame
    else
        p.lease.show(anim->frames[index].get(), kPictureArea, now);
}
}

ssnewui::ChatCardRef ssnewui::chatCardRef(const std::string& text)
{
    try
    {
        std::string rest = text.substr(0, LLUrlRegistry::getUrlScanLength(text));
        LLUrlSearchState state;
        LLUrlMatch match;
        for (unsigned count = 0; count < 32 && LLUrlRegistry::instance().findUrl(rest, match,
                &LLUrlRegistryNullCallback, false, false, &state); ++count)
        {
            const size_t end = size_t(match.getEnd()) + 1;
            if (end > rest.size() || end <= match.getStart()) break;
            const std::string url = match.getUrl();
            const auto style = match.getStyle();
            if (url.size() <= 1024 && !(style.is_link.isProvided() && !style.is_link()))
            {
                const LLSLURL slurl(url);
                if (slurl.getType() == LLSLURL::LOCATION) return {ChatCardKind::Place, {}, url};
                if (slurl.getType() == LLSLURL::APP)
                {
                    const auto path = slurl.getAppPath();
                    LLUUID id;
                    if (path.size() > 0 && id.set(path[0].asString(), false) && id.notNull())
                    {
                        if (slurl.getAppCmd() == "agent") return {ChatCardKind::Avatar, id, url};
                        if (slurl.getAppCmd() == "texture" || slurl.getAppCmd() == "snapshot")
                            return {ChatCardKind::Image, id, url};
                        if (slurl.getAppCmd() == "inventory")
                        {
                            const auto* item = gInventory.getItem(id);
                            if (item && (item->getType() == LLAssetType::AT_TEXTURE || item->getInventoryType() == LLInventoryType::IT_SNAPSHOT))
                                return {ChatCardKind::InventoryImage, id, url};
                        }
                    }
                }
                if (isImageUrl(url)) return {ChatCardKind::Image, {}, url};
            }
            rest.erase(0, end); state.advance(end);
        }
    }
    catch (const std::bad_alloc&) {}
    return {};
}

ssnewui::ChatCardView ssnewui::chatCardView(const ChatCardRef& ref, const LLChat& chat, bool alreadyShown)
{
    try
    {
        if (ref.kind == ChatCardKind::Avatar && avatarPresentationAllowed(ref.id))
        {
            const auto profile = avatarProfile(ref.id, kPictureArea);
            const std::string title = newuiAvatarName(ref.id);
            // a friend's says Friend: the friend colour alone marks them elsewhere unless SLFriendIcon is on
            return {title, ssperson::hoverCardText(avatarNameState(ref.id).friendFlag, LLTrans::getString("NewUIPersonFriendTip"),
                                                   profile.caption, profile.bio), profile.pictureSource};
        }
        if (ref.kind == ChatCardKind::Place)
        {
            if (auto* entry = place(ref.url))
                return {entry->title.empty() ? LLSLURL(ref.url).getLocationString() : entry->title,
                        entry->text, picture(entry->snapshot)};
        }
        if (ref.kind == ChatCardKind::Image || ref.kind == ChatCardKind::InventoryImage)
        {
            LLUUID asset = ref.id;
            if (ref.kind == ChatCardKind::InventoryImage)
            {
                const auto* item = gInventory.getItem(ref.id);
                if (!item) return {};
                asset = item->getAssetUUID();
            }
            if (!LLChatImagePreview::canPreviewMessage(chat)) return {};
            if (asset.notNull()) return {"Image", "Open image", inlineAsset(asset)};
            std::string host, reason;
            if (!LLChatImageCache::checkUrl(ref.url, host, reason)) return {};
            auto& cache = LLChatImageCache::instance();
            const bool automatic = LLChatImagePreview::shouldAutoLoad(chat, host);
            const auto state = cache.getState(ref.url, &reason);
            if (automatic && !alreadyShown && state == LLChatImageCache::STATE_NONE) cache.request(ref.url);
            S32 width = 0, height = 0;
            const LLChatImageAnim* anim = nullptr;
            if (auto* texture = cache.getThumbnail(ref.url, width, height, &anim))
            {
                ChatCardView result{"Image", "Open image", SSRmlUiAtlas::instance().viewerImageSource(texture, kPictureArea),
                                    height > 0 ? F32(width) / F32(height) : 0.f};
                result.animated = anim && anim->isAnimated();
                return result;
            }
            ChatCardView result{"Image", "Click to load image", {}};
            result.keepPrevious = false; // obey cache eviction; do not pin dropped thumbnails
            if (state == LLChatImageCache::STATE_FAILED) result.text = "Click to retry: " + reason;
            else if (state == LLChatImageCache::STATE_QUEUED || state == LLChatImageCache::STATE_FETCHING ||
                     state == LLChatImageCache::STATE_DECODING || (automatic && !alreadyShown)) result.text = "Loading image…";
            else if (alreadyShown) result.text = "Click to reload image";
            return result;
        }
    }
    catch (const std::bad_alloc&) {}
    return {};
}

void ssnewui::openChatCard(const ChatCardRef& ref, const LLChat& chat)
{
    if (ref.kind == ChatCardKind::Avatar)
    {
        if (avatarPresentationAllowed(ref.id)) LLAvatarActions::showProfile(ref.id);
    }
    else if (ref.kind == ChatCardKind::Place)
    {
        if (auto* entry = place(ref.url); entry && entry->located)
        {
            LLSD key; key["type"] = "remote_place";
            key["x"] = entry->global.mdV[VX]; key["y"] = entry->global.mdV[VY]; key["z"] = entry->global.mdV[VZ];
            LLFloaterSidePanelContainer::showPanel("places", key);
        }
    }
    else if (LLChatImagePreview::canPreviewMessage(chat))
    {
        if (ref.kind == ChatCardKind::InventoryImage || (ref.kind == ChatCardKind::Image && ref.id.notNull()))
            LLFloaterReg::showInstance("preview_texture", LLSD(ref.id));
        else if (ref.kind == ChatCardKind::Image && isImageUrl(ref.url))
        {
            auto& cache = LLChatImageCache::instance();
            const auto state = cache.getState(ref.url);
            if (state == LLChatImageCache::STATE_READY)
                LLFloaterReg::showInstance("chat_image_preview", LLSD(ref.url), true);
            else
            {
                if (state == LLChatImageCache::STATE_FAILED) cache.clearFailure(ref.url);
                cache.request(ref.url);
            }
        }
    }
}

void ssnewui::clearChatCards()
{
    for (auto& entry : sPlaces) entry.reset();
    sNextLookup = 0;
    for (auto& entry : sImages) entry = ImageEntry{};
    sNextImage = 0;
    for (auto& player : sPlayers)
    {
        player.lease.release();
        player.url.clear();
        player.clock.rest();
    }
}

void ssnewui::chatCardsFrame(F64 now)
{
    const U32 frame = LLFrameTimer::getFrameCount();
    if (sPlayersSeen && frame == sPlayersFrame) return;
    sPlayersSeen = true; sPlayersFrame = frame;
    const bool hoverOnly = animateSetting() == 1;
    for (auto& p : sPlayers)
    {
        p.lease.retireDrawn(); // replaced at the last sync: drawn over at that frame's capture
        if (p.url.empty() || !resting(p, frame)) continue;
        // Scrolled away, unhovered, its window hidden or the setting now "never": its card rests on its still (the
        // window shows that by itself once it stops asking), the frame's lease goes. On hover it starts over at the
        // next hover (as classic); else it goes on where it was if it comes back within the grace.
        p.clock.pause();
        if (hoverOnly) p.clock.rest();
        p.lease.hide();
        if (now - p.askedAt > sschatimg::kCardRestGrace)
        {
            p.url.clear();
            p.clock.rest();
        }
    }
}

std::string ssnewui::chatCardFrame(const std::string& url, int rank, F64 now)
{
    if (url.empty() || animateSetting() <= 0) return {};
    chatCardsFrame(now); // (a no-op once this frame)
    const U32 frame = LLFrameTimer::getFrameCount();
    Player* player = nullptr;
    for (auto& p : sPlayers)
        if (p.url == url) { player = &p; break; }
    if (!player) player = admit(url, rank, frame);
    if (!player) return {}; // the budget is spent on newer cards: this one shows its still
    player->askedFrame = frame; player->askedAt = now;
    player->rank = player->advancedFrame == frame ? std::min(player->rank, rank) : rank;
    if (player->advancedFrame != frame)
    {
        player->advancedFrame = frame;
        advance(*player, now);
    }
    return player->lease.source();
}
