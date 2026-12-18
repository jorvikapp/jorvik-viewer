// #703 The layer editor (decision 37, board 45b): one worn BOM layer (a skin, tattoo or universal), its channels shown
// against the channels the worn body actually reads, beside Appearance. Opened by LLAgentWearables::editWearable (so
// Appearance's Edit and the inventory's Edit both come here; the inventory wears the layer first, as before) while the
// new interface runs; the classic editor stays one row away in the layer's ⋯.
// Every change is the classic editor's own call on the worn wearable (setLocalTexture, setClothesColor, then
// wearableUpdated), shown on you at once while appearance editing is on (LLVOAvatarSelf::onCustomizeStart, without the
// camera move); Save is the editor's Save (trySaveWearable relinking it in the outfit, which asks for the bake), Save as…
// its Save As (the same name prompt), Revert its revertValues. Nothing is retried after a refusal: the managers say so.
// The rules are ssnewuilayereditrules.h's.
#include "llviewerprecompiledheaders.h"

#include "ssnewuilayers.h"
#include "ssnewuilayereditdocs.h"
#include "ssnewuilayereditrules.h"
#include "ssnewuicolorpicker.h"
#include "ssnewuimenus.h"
#include "ssnewuipartsbind.h"
#include "ssnewuitexpicker.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowroute.h"
#include "ssrmluiatlas.h"

#include "llagent.h"
#include "llagentwearables.h"
#include "llappearancemgr.h"
#include "llavatarappearance.h"
#include "llinventoryfunctions.h"
#include "llinventoryicon.h"
#include "llinventorymodel.h"
#include "lllocaltextureobject.h"
#include "llnotificationsutil.h"
#include "llviewerinventory.h"
#include "llviewertexturelist.h"
#include "llviewerwearable.h"
#include "llvoavatarself.h"
#include "llwearabletype.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <map>
#include <string>
#include <vector>

void handle_rebake_textures(); // (llviewermenu.cpp: World > Rebake)

namespace
{
constexpr char  kKind[] = "layer_editor";
constexpr float kTileDp = 64.f;
bool            gBypassOnce = false; // the layer's "Classic editor" row: the next editWearable goes to classic

// A channel's tile.
struct Tile
{
    std::string name, te, pic = "none", empty, tip;
    bool        changed = false, asking = false;
};

struct View
{
    std::string       name, emptyText, otherText, tint = "transparent", tintHex, status, bakeBtn = "Rebake", bakeTip,
                      saveTip = "Save the layer: others see it once the bake is done", goneText = "This layer is no longer worn.";
    std::vector<Tile> body, other;
    bool              worn = true, hasTint = false, otherOpen = false, saveOn = false, revertOn = false, saveAsOn = false,
                      bakeFailed = false;
};

bool bindView(Rml::DataModelConstructor& m, View& v, const ssparts::Dispatch& dispatch)
{
    if (auto t = m.RegisterStruct<Tile>())
    {
        t.RegisterMember("name", &Tile::name);
        t.RegisterMember("te", &Tile::te);
        t.RegisterMember("pic", &Tile::pic);
        t.RegisterMember("empty", &Tile::empty);
        t.RegisterMember("tip", &Tile::tip);
        t.RegisterMember("changed", &Tile::changed);
        t.RegisterMember("asking", &Tile::asking);
    }
    m.RegisterArray<std::vector<Tile>>();
    bool ok = true;
    ok &= bool(m.Bind("name", &v.name));
    ok &= bool(m.Bind("emptyText", &v.emptyText));
    ok &= bool(m.Bind("otherText", &v.otherText));
    ok &= bool(m.Bind("tint", &v.tint));
    ok &= bool(m.Bind("tintHex", &v.tintHex));
    ok &= bool(m.Bind("status", &v.status));
    ok &= bool(m.Bind("bakeBtn", &v.bakeBtn));
    ok &= bool(m.Bind("bakeTip", &v.bakeTip));
    ok &= bool(m.Bind("saveTip", &v.saveTip));
    ok &= bool(m.Bind("goneText", &v.goneText));
    ok &= bool(m.Bind("body", &v.body));
    ok &= bool(m.Bind("other", &v.other));
    ok &= bool(m.Bind("worn", &v.worn));
    ok &= bool(m.Bind("hasTint", &v.hasTint));
    ok &= bool(m.Bind("otherOpen", &v.otherOpen));
    ok &= bool(m.Bind("saveOn", &v.saveOn));
    ok &= bool(m.Bind("revertOn", &v.revertOn));
    ok &= bool(m.Bind("saveAsOn", &v.saveAsOn));
    ok &= bool(m.Bind("bakeFailed", &v.bakeFailed));
    ok &= ssparts::bindEvent(m, "lev", dispatch);
    return ok;
}

// One channel of the layer: its texture slot, bake channel, the texture it has now and had when saved.
struct Channel
{
    S32    te     = -1;
    int    baked  = -1;
    LLUUID now, saved, def;
};

class LayerEditWindow final : public SSNewUIWindow
{
public:
    ~LayerEditWindow() override { leave(); }

    const char* rml() const override { return SSNewUILayerEditDocs::kLayerEditRml; }
    const char* model() const override { return "layeredit"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return bindView(m, mV, mEvents.dispatcher());
    }

    // The layer to edit (the window's arg, or a later Edit): another one asks first when this one has changes.
    void reveal(const std::string& what) override
    {
        const LLUUID item(what);
        if (item.isNull() || item == mItem)
            return;
        if (!changedNow())
        {
            take(item);
            return;
        }
        ask(ssnewui::unsavedQuestion(mSavedName, [this, item](S32 option)
                                     {
                                         if (option == 0)
                                             save();
                                         else if (option == 1)
                                             revert();
                                         if (option == 0 || option == 1)
                                             take(item);
                                     }));
    }

    bool closeRequested() override
    {
        if (asking())
            return false;
        if (!changedNow())
            return true;
        ask(ssnewui::unsavedQuestion(mSavedName, [this](S32 option)
                                     {
                                         if (option == 0)
                                             save();
                                         else if (option == 1)
                                             revert();
                                         if ((option == 0 || option == 1) && !mClosed)
                                             SSNewUIWindows::instance().close(this);
                                     }));
        return false;
    }
    void onClosed() override
    {
        mClosed = true;
        leave();
    }

    bool sync(F64 now) override
    {
        if (mItem.isNull() && !arg.empty())
            take(LLUUID(arg));
        if (now < mNext)
            return false;
        mNext = now + 0.25;
        if (now >= mBodyNext)
        {
            mBodyNext = now + 1.0;
            std::string              body;
            std::vector<std::string> reads;
            ssCollectBody(body, reads, &mBodyReads);
            mBodyFound = !body.empty();
        }
        refresh();
        return false;
    }

    void inventoryDropAt(Rml::Element* hover, MASK, bool drop, EDragAndDropType type, void* cargo, EAcceptance* accept,
                         std::string& tooltip) override
    {
        // a texture from the inventory dropped on a tile: that channel's texture, shown on you at once
        *accept = ACCEPT_NO;
        S32 te = -1;
        for (Rml::Element* e = hover; e && te < 0; e = e->GetParentNode())
            if (e->IsClassSet("ltile"))
                te = std::atoi(e->GetAttribute<Rml::String>("te", "-1").c_str());
        const LLViewerInventoryItem* item = static_cast<const LLViewerInventoryItem*>(cargo);
        if (te < 0 || type != DAD_TEXTURE || !item || !wearable())
            return;
        *accept = ACCEPT_YES_SINGLE;
        tooltip = "Put it on this channel";
        if (drop)
            setTexture(te, item->getAssetUUID());
    }

private:
    void addEvents()
    {
        mEvents.on("tile", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.size())
                pickTexture(S32(a.num(0)));
        });
        mEvents.on("other", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            mV.otherOpen = !mV.otherOpen;
            dirty("otherOpen");
        });
        mEvents.on("tint", [this](Rml::Event&, const ssparts::EvArgs&) { pickTint(); });
        mEvents.on("more", [this](Rml::Event& e, const ssparts::EvArgs&) { openMore(&e); });
        mEvents.on("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.saveOn)
                save();
        });
        mEvents.on("saveAs", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.saveAsOn)
                saveAs();
        });
        mEvents.on("revert", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.revertOn)
                revert();
        });
        mEvents.on("rebake", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            handle_rebake_textures();
            mNext = 0;
        });
    }

    LLViewerWearable* wearable() const { return mItem.notNull() ? gAgentWearables.getWearableFromItemID(mItem) : nullptr; }
    bool              indexOf(const LLViewerWearable* w, U32& index) const { return w && gAgentWearables.getWearableIndex(w, index); }

    // Starts on `item`: appearance editing on (the edits show on you at once), the name field its name.
    void take(const LLUUID& item)
    {
        ssNewUICloseTexPicker(key);
        ssNewUICloseColorPicker(key);
        mItem = item;
        const LLViewerInventoryItem* it = gInventory.getItem(item);
        mSavedName = it ? it->getName() : std::string();
        mV.name    = mSavedName;
        dirty("name");
        if (!mEditing && isAgentAvatarValid())
        {
            LLVOAvatarSelf::onCustomizeStart(true); // (no camera move: you see the body as you look at it)
            mEditing = true;
        }
        mNext = 0;
    }
    // Ends appearance editing (the outfit is read again and a bake asked for, as when the classic editor closes).
    void leave()
    {
        ssNewUICloseTexPicker(key);
        ssNewUICloseColorPicker(key);
        if (mEditing && isAgentAvatarValid())
            LLVOAvatarSelf::onCustomizeEnd(true);
        mEditing = false;
    }

    bool changedNow() const
    {
        const LLViewerWearable* w = wearable();
        return w && (w->isDirty() || (!mV.name.empty() && mV.name != mSavedName));
    }

    std::vector<Channel> channels(const LLViewerWearable* w) const
    {
        std::vector<Channel> out;
        if (!w)
            return out;
        bool seen[LLAvatarAppearanceDefines::BAKED_NUM_INDICES] = {};
        for (const auto& entry : LLAvatarAppearance::getDictionary()->getTextures())
        {
            const auto* t = entry.second;
            if (!t || !t->mIsLocalTexture || t->mWearableType != w->getType() || t->mBakedTextureIndex >= LLAvatarAppearanceDefines::BAKED_NUM_INDICES ||
                seen[t->mBakedTextureIndex])
                continue;
            seen[t->mBakedTextureIndex] = true;
            Channel c;
            c.te    = entry.first;
            c.baked = int(t->mBakedTextureIndex);
            const LLLocalTextureObject* lto = w->getLocalTextureObject(entry.first);
            c.now   = lto ? lto->getID() : LLUUID::null;
            c.saved = w->getSavedTextureID(entry.first);
            c.def   = w->getDefaultTextureImageID(LLAvatarAppearanceDefines::ETextureIndex(entry.first));
            out.push_back(c);
        }
        std::sort(out.begin(), out.end(), [](const Channel& a, const Channel& b) { return a.baked < b.baked; });
        return out;
    }

    void refresh()
    {
        LLViewerWearable* w = wearable();
        const bool worn = w != nullptr;
        if (worn != mV.worn)
        {
            mV.worn = worn;
            dirty("worn");
        }
        if (w)
        {
            const LLViewerInventoryItem* it = gInventory.getItem(mItem);
            setTitle(it ? it->getName() : w->getName());
            // the header is the item's type icon and its name, nothing more (decision 26)
            const std::string icon = it ? LLInventoryIcon::getIconName(it->getType(), it->getInventoryType(), it->getFlags())
                                        : std::string("NewUI_File_Icon");
            if (doc && (doc != mIconDoc || icon != mIconShown))
                if (Rml::Element* ic = doc->QuerySelector(".wtic"))
                {
                    ic->SetProperty("display", "block");
                    ic->SetProperty("decorator", "llimage(" + icon + " solid)");
                    mIconDoc   = doc;
                    mIconShown = icon;
                    changed    = true;
                }
        }
        // tiles
        const std::vector<Channel> chans = channels(w);
        std::vector<int>           baked;
        for (const Channel& c : chans)
            baked.push_back(c.baked);
        const sslayer::Split split = sslayer::split(baked, mBodyReads);
        std::map<LLUUID, F32> want;
        auto tileOf = [&](int b)
        {
            Tile t;
            for (const Channel& c : chans)
                if (c.baked == b)
                {
                    t.name    = ssLayerChannelName(b);
                    t.te      = std::to_string(c.te);
                    t.changed = c.now != c.saved && c.saved.notNull();
                    t.asking  = mAsking == c.te;
                    const bool none = c.now.isNull() || c.now == c.def;
                    t.empty = none ? "None" : c.now == IMG_INVISIBLE ? "Clear" : "";
                    t.tip   = std::string(t.name) + (none ? ": nothing on it. Click to choose a texture, or drag one here" :
                                                           ". Click to choose another texture, or drag one here");
                    if (!none && c.now != IMG_INVISIBLE)
                    {
                        want[c.now] = kTileDp;
                        const auto th = mThumbs.find(c.now);
                        if (th != mThumbs.end() && !th->second.empty())
                            t.pic = "llphoto('" + th->second + "')";
                    }
                }
            return t;
        };
        std::vector<Tile> body, other;
        for (int b : split.onBody)
            body.push_back(tileOf(b));
        for (int b : split.other)
            other.push_back(tileOf(b));
        if (thumbs(want))
            mNext = 0; // (a thumb came: show it)
        setTiles(mV.body, body, "body");
        setTiles(mV.other, other, "other");
        setText(mV.emptyText, sslayer::onBodyEmpty(mBodyFound), "emptyText");
        setText(mV.otherText, sslayer::otherCaption(other.size()), "otherText");
        // tint
        const S32 tintTe = w ? ssLayerTintTe(w->getType()) : -1;
        setFlag(mV.hasTint, tintTe >= 0, "hasTint");
        if (tintTe >= 0)
        {
            const LLColor4 c = w->getClothesColor(tintTe);
            const std::string h = sslayer::hex(c.mV[VRED], c.mV[VGREEN], c.mV[VBLUE]);
            setText(mV.tint, h, "tint");
            setText(mV.tintHex, h, "tintHex");
        }
        // status and buttons
        const bool dirtyNow = w && w->isDirty();
        const bool renamed  = w && !mV.name.empty() && mV.name != mSavedName;
        const int  state    = int(LLAppearanceMgr::instance().bakeState());
        const ssoutfits::BakeLine bake = ssoutfits::bakeLine(state, false);
        setText(mV.status, sslayer::statusLine(state, dirtyNow || renamed), "status");
        setText(mV.bakeBtn, bake.button, "bakeBtn");
        setText(mV.bakeTip, bake.tip, "bakeTip");
        setFlag(mV.bakeFailed, bake.failed && !(dirtyNow || renamed), "bakeFailed");
        const LLViewerInventoryItem* it = gInventory.getItem(mItem);
        const bool canCopy = it && it->getPermissions().allowCopyBy(gAgent.getID());
        const sslayer::Buttons btn = sslayer::buttons(dirtyNow, renamed, worn, canCopy);
        setFlag(mV.saveOn, btn.save, "saveOn");
        setFlag(mV.revertOn, btn.revert, "revertOn");
        setFlag(mV.saveAsOn, btn.saveAs, "saveAsOn");
    }

    void setTiles(std::vector<Tile>& now, const std::vector<Tile>& next, const char* var)
    {
        bool same = now.size() == next.size();
        for (size_t i = 0; same && i < now.size(); ++i)
            same = now[i].te == next[i].te && now[i].pic == next[i].pic && now[i].changed == next[i].changed &&
                   now[i].asking == next[i].asking && now[i].empty == next[i].empty;
        if (same)
            return;
        now = next;
        dirty(var);
    }
    void setText(std::string& now, const std::string& next, const char* var)
    {
        if (now != next)
        {
            now = next;
            dirty(var);
        }
    }
    void setFlag(bool& now, bool next, const char* var)
    {
        if (now != next)
        {
            now = next;
            dirty(var);
        }
    }

    // The tiles' thumbs from the atlas's lease pool (as the texture picker's): true when one changed.
    bool thumbs(const std::map<LLUUID, F32>& want)
    {
        Rml::Context* c     = doc ? doc->GetContext() : nullptr;
        const F32     ratio = c ? c->GetDensityIndependentPixelRatio() : 1.f;
        bool          changed = false;
        std::map<LLUUID, std::string> next;
        for (const auto& [id, dp] : want)
        {
            const F32        area = dp * dp * ratio * ratio;
            LLViewerTexture* tex  = LLViewerTextureManager::getFetchedTexture(id, FTT_DEFAULT, true, LLGLTexture::BOOST_THUMBNAIL);
            std::string      src  = tex ? SSRmlUiAtlas::instance().viewerImageSource(tex, area) : std::string();
            const auto       old  = mThumbs.find(id);
            if (src.empty() && old != mThumbs.end() && !old->second.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(old->second, area))
                src = old->second;
            if (old == mThumbs.end() || old->second != src)
                changed = true;
            next[id] = src;
        }
        for (const auto& [id, src] : mThumbs)
            if (!next.count(id) && !src.empty())
                SSRmlUiAtlas::instance().forgetViewerImageSource(src);
        mThumbs.swap(next);
        return changed;
    }

    // A channel's texture, shown on you at once (the classic editor's texture control commit).
    void setTexture(S32 te, const LLUUID& asset)
    {
        LLViewerWearable* w = wearable();
        U32               index = 0;
        if (!w || !indexOf(w, index) || !isAgentAvatarValid() || asset.isNull())
            return;
        gAgentAvatarp->setLocalTexture(LLAvatarAppearanceDefines::ETextureIndex(te), LLViewerTextureManager::getFetchedTexture(asset), false, index);
        gAgentAvatarp->wearableUpdated(w->getType());
        mNext = 0;
    }
    void setTint(const LLColor4& color)
    {
        LLViewerWearable* w = wearable();
        if (!w || !isAgentAvatarValid())
            return;
        const S32 te = ssLayerTintTe(w->getType());
        if (te < 0)
            return;
        w->setClothesColor(te, color);
        gAgentAvatarp->wearableUpdated(w->getType());
        mNext = 0;
    }

    void pickTexture(S32 te)
    {
        LLViewerWearable* w = wearable();
        if (!w)
            return;
        Channel ch;
        for (const Channel& c : channels(w))
            if (c.te == te)
                ch = c;
        if (ch.te < 0)
            return;
        const LLUUID     item   = mItem;
        const LLUUID     before = ch.now;
        SSTexPickRequest r;
        r.owner         = key;
        r.title         = ssLayerChannelName(ch.baked);
        r.subject       = w->getName();
        r.current       = before;
        r.defaultId     = ch.def;
        r.blankId       = IMG_WHITE;
        r.transparentId = IMG_INVISIBLE;
        r.preview       = [this, te](const LLUUID& asset, const LLUUID&) { setTexture(te, asset); };
        r.revert        = [this, te, before]() { setTexture(te, before); };
        r.choose        = [this, te](const LLUUID& asset, const LLUUID&) { setTexture(te, asset); };
        r.valid         = [item]() { return gAgentWearables.getWearableFromItemID(item) != nullptr; };
        r.fallback      = [item]() { gBypassOnce = true; LLAgentWearables::editWearable(item); };
        r.asking        = [this, te](bool on)
        {
            mAsking = on ? te : -1;
            mNext   = 0;
        };
        ssNewUIOpenTexPicker(std::move(r));
    }

    void pickTint()
    {
        LLViewerWearable* w = wearable();
        const S32         te = w ? ssLayerTintTe(w->getType()) : -1;
        if (te < 0)
            return;
        const LLUUID       item   = mItem;
        const LLColor4     before = w->getClothesColor(te);
        SSColorPickRequest r;
        r.owner    = key;
        r.title    = "Tint";
        r.subject  = w->getName();
        r.current  = before;
        r.preview  = [this](const LLColor4& c, float) { setTint(c); };
        r.revert   = [this, before]() { setTint(before); };
        r.choose   = [this](const LLColor4& c, float) { setTint(c); };
        r.valid    = [item]() { return gAgentWearables.getWearableFromItemID(item) != nullptr; };
        r.fallback = [item]() { gBypassOnce = true; LLAgentWearables::editWearable(item); };
        ssNewUIOpenColorPicker(std::move(r));
    }

    void openMore(const Rml::Event* e) // (e: null when the keys opened it)
    {
        const LLUUID item = mItem;
        std::vector<SSNewUIMenus::Action> rows;
        SSNewUIMenus::Action classic;
        classic.label = "Open in the classic editor";
        classic.off   = !wearable() || changedNow();
        classic.run   = [item]()
        {
            gBypassOnce = true;
            LLAgentWearables::editWearable(item);
        };
        rows.push_back(classic);
        SSNewUIMenus::Action original;
        original.label = "Show original";
        original.run   = [item]() { show_item_original(item); };
        rows.push_back(original);
        // under the ⋯ button, its right edge with the button's
        Rml::Element* b = doc ? doc->GetElementById("lmore") : nullptr;
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        const float   r = c && c->GetDensityIndependentPixelRatio() > 0.f ? c->GetDensityIndependentPixelRatio() : 1.f;
        float         x = 0.f, y = 0.f;
        if (b)
        {
            x = (b->GetAbsoluteLeft() - doc->GetAbsoluteLeft() + b->GetOffsetWidth()) / r - ssparts::kMenuWidthDp;
            y = (b->GetAbsoluteTop() - doc->GetAbsoluteTop() + b->GetOffsetHeight()) / r + 2.f;
        }
        showMenu(SSNewUIMenus::rowsOf(std::move(rows)), std::max(0.f, x), y, {}, ssparts::kMenuWidthDp, e == nullptr);
    }

    void save()
    {
        LLViewerWearable* w = wearable();
        U32               index = 0;
        if (!w || !indexOf(w, index))
            return;
        // as the editor's Save: relinked in the outfit (its link's description, the layer order, kept), which asks for the bake
        std::string desc;
        const LLInventoryModel::item_array_t links = LLAppearanceMgr::instance().findCOFItemLinks(mItem);
        const bool linked = !links.empty() && links.front() && links.front()->getIsLinkType();
        if (linked)
            desc = links.front()->getActualDescription();
        std::string name = mV.name;
        LLStringUtil::trim(name);
        if (name.empty())
            name = mSavedName;
        const auto admitted = gAgentWearables.trySaveWearable(w->getType(), index, name, linked, desc);
        if (!inventory_operation_admitted(admitted))
            return;
        mSavedName = name;
        mNext      = 0;
    }
    void saveAs()
    {
        LLSD args;
        args["DESC"] = mV.name.empty() ? mSavedName : mV.name;
        const LLUUID item = mItem;
        LLNotificationsUtil::add("SaveWearableAs", args, LLSD(), [this, item](const LLSD& n, const LLSD& response)
                                 {
                                     if (LLNotificationsUtil::getSelectedOption(n, response) != 0 || mClosed || item != mItem)
                                         return;
                                     std::string name = response["message"].asString();
                                     LLStringUtil::trim(name);
                                     LLViewerWearable* w = wearable();
                                     U32               index = 0;
                                     if (name.empty() || !w || !indexOf(w, index))
                                         return;
                                     std::string desc;
                                     const LLInventoryModel::item_array_t links = LLAppearanceMgr::instance().findCOFItemLinks(item);
                                     if (!links.empty() && links.front() && links.front()->getIsLinkType())
                                         desc = links.front()->getActualDescription();
                                     inventory_operation_admitted(gAgentWearables.trySaveWearableAs(w->getType(), index, name, desc, false));
                                 });
    }
    void revert()
    {
        LLViewerWearable* w = wearable();
        if (w && w->isDirty())
        {
            w->revertValues();
            if (isAgentAvatarValid())
                gAgentAvatarp->wearableUpdated(w->getType());
        }
        mV.name = mSavedName;
        dirty("name");
        mNext = 0;
    }

    View                          mV;
    ssparts::Events               mEvents;
    LLUUID                        mItem;
    std::string                   mIconShown;           // the header icon as shown, on the document it was set on
    Rml::ElementDocument*         mIconDoc = nullptr;
    std::string                   mSavedName;
    std::vector<int>              mBodyReads;
    bool                          mBodyFound = false, mEditing = false, mClosed = false;
    S32                           mAsking = -1; // the tile the texture picker is open for
    std::map<LLUUID, std::string> mThumbs;
    F64                           mNext = 0, mBodyNext = 0;
};

void registerKind()
{
    static bool done = false;
    if (done)
        return;
    done = true;
    // floats beside Appearance (its left), temporary: never reopened at login
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Layer";
    k.place   = { -344.f, 56.f, 340.f, 470.f };
    k.minW    = 300.f;
    k.minH    = 360.f;
    k.restore = false;
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<LayerEditWindow>(); };
    SSNewUIWindows::instance().registerKind(k);
}
} // namespace

void ssNewUILayerEditorBypassOnce() { gBypassOnce = true; }

bool ssNewUIOpenLayerEditor(const LLUUID& item)
{
    if (gBypassOnce)
    {
        gBypassOnce = false;
        return false;
    }
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || !ssroute::nativeOn(kKind, windows.routeState()))
        return false;
    const LLViewerWearable* w = gAgentWearables.getWearableFromItemID(item);
    if (!w || !sslayer::editable(LLWearableType::getInstance()->getTypeName(w->getType())))
        return false;
    registerKind();
    SSNewUIWindow* win = windows.open(kKind, item.asString());
    if (!win)
        return false;
    win->reveal(item.asString());
    return true;
}
