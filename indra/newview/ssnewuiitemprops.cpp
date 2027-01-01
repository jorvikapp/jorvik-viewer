// #703 The item Properties window in the new interface (boards 39 and 39b, proposal 33): one inventory item, or several at
// once, routed from the classic "item_properties" floater (ssnewuiwindowroute.h, behind the maintainer's flag as Edit) and
// opened by Inventory's Properties for its whole selection. One window: a new request shows its items in it. What shows and
// what can change is ssnewuiitempropsrules.h (ssitemprops, host-tested), the document SSNewUIItemPropsDocs::kItemPropsRml,
// its model ssnewuiitempropsview.h.
//
// The classic panel's paths (LLSidepanelItemInfo), never a new one: a change copies the item, sets its permissions through
// LLPermissions' own setters (setGroupBits / setEveryoneBits / setNextOwnerBits, the group of a group-owned item when you
// have its power), its sale through LLSaleInfo, and on an object the flags it takes on rez; your inventory's items go to
// update_inventory_item, paced (Saver, below: shown at once, sent as the inventory service has room, a big change under
// one top-right bar; refused outright: back as it was, and the window says so), an object's contents to
// LLViewerObject::updateInventory. Changes apply at once, as classic's panel; each one (to one item or several) is one step
// of Undo (Ctrl+Z, or the ⋯ menu's Undo row). The names come from LLAvatarNameCache and the group cache, with RLVa's
// anonymised names where classic shows them. A script shows its experience as classic's panel does
// (LLExperienceCache::fetchAssociatedExperience, the name opening the experience's profile), and with DebugPermissions on
// the masks show as classic's B / O / G / E / N.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "jvcurrency.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuifieldfocus.h"
#include "ssnewuiitempropsdocs.h"
#include "ssnewuiitempropsrules.h"
#include "ssnewuiitempropsview.h"
#include "ssrmluiatlas.h"

#include "llagent.h"
#include "llavataractions.h"
#include "llavatarnamecache.h"
#include "llcachename.h"
#include "llcallbacklist.h"
#include "llclipboard.h"
#include "llexperiencecache.h"
#include "llexperienceconsumer.h"
#include "llfloater.h"
#include "llfloatermarketplacelistings.h" // LLMultiItemProperties (the classic window for several)
#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llgroupactions.h"
#include "llinventorydefines.h"
#include "llinventoryicon.h"
#include "llinventorymodel.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "lluploadqueue.h" // the top-right bar a big change saves under
#include "llcoproceduremanager.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llviewertexture.h"
#include "lltimer.h"
#include "roles_constants.h"
#include "rlvactions.h"
#include "rlvcommon.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <ctime>
#include <deque>
#include <map>
#include <memory>
#include <new>

namespace
{
constexpr char kKind[]    = "itemprops";
constexpr F64  kPollEvery = 0.5; // the items read again (names arriving, a change coming back, another window's change)

// The window's argument: "<object>|<item>,<item>,..." (object null: your inventory).
std::string argOf(const std::vector<LLUUID>& items, const LLUUID& object)
{
    std::string s = object.asString() + "|";
    for (size_t i = 0; i < items.size(); ++i)
        s += (i ? "," : "") + items[i].asString();
    return s;
}
void parseArg(const std::string& arg, std::vector<LLUUID>& items, LLUUID& object)
{
    items.clear();
    object.setNull();
    const size_t bar = arg.find('|');
    if (bar == std::string::npos)
        return;
    object.set(arg.substr(0, bar), false);
    size_t at = bar + 1;
    while (at < arg.size())
    {
        size_t end = arg.find(',', at);
        if (end == std::string::npos)
            end = arg.size();
        LLUUID id;
        if (id.set(arg.substr(at, end - at), false) && id.notNull() && std::find(items.begin(), items.end(), id) == items.end())
            items.push_back(id);
        at = end + 1;
    }
}

LLViewerObject* objectOf(const LLUUID& object) { return object.notNull() ? gObjectList.findObject(object) : nullptr; }

// The item as classic's panel finds it (LLSidepanelItemInfo::findItem).
LLViewerInventoryItem* findItem(const LLUUID& id, const LLUUID& object)
{
    if (object.isNull())
        return gInventory.getItem(id);
    LLViewerObject* o = objectOf(object);
    return o ? dynamic_cast<LLViewerInventoryItem*>(o->getInventoryObject(id)) : nullptr;
}

// The flags an object takes on rez after a change (classic's updatePermissions / updateSaleInfo).
void rezFlags(LLViewerInventoryItem& changed, const LLViewerInventoryItem& from)
{
    if (from.getType() != LLAssetType::AT_OBJECT)
        return;
    U32 flags = changed.getFlags();
    const LLPermissions& a = changed.getPermissions();
    const LLPermissions& b = from.getPermissions();
    if (a.getMaskNextOwner() != b.getMaskNextOwner())
        flags |= LLInventoryItemFlags::II_FLAGS_OBJECT_SLAM_PERM;
    if (a.getMaskEveryone() != b.getMaskEveryone())
        flags |= LLInventoryItemFlags::II_FLAGS_OBJECT_PERM_OVERWRITE_EVERYONE;
    if (a.getMaskGroup() != b.getMaskGroup())
        flags |= LLInventoryItemFlags::II_FLAGS_OBJECT_PERM_OVERWRITE_GROUP;
    if (changed.getSaleInfo() != from.getSaleInfo())
        flags |= LLInventoryItemFlags::II_FLAGS_OBJECT_SLAM_SALE;
    changed.setFlags(flags);
}

bool same(const LLViewerInventoryItem& a, const LLViewerInventoryItem& b)
{
    return a.getName() == b.getName() && a.getDescription() == b.getDescription() && a.getPermissions() == b.getPermissions() &&
           !(a.getSaleInfo() != b.getSaleInfo());
}

// Changes to your inventory's items go out paced. Sent all at once, a change to a hundred items asked the inventory service's
// queue (256 requests, shared with every other inventory action) for all of them in one frame; the rest were refused with
// an alert each and kept their old values. Here a change shows on the items at once, as before, and each item waits with
// only its latest state until there is room (at most kShare of the queue at a time, so other inventory actions keep
// working). A refusal for room waits for the next frame; any other refusal puts the item back as the server has it. A
// change to kBarFrom items or more saves under one top-right bar (the upload bar, saying Saving), whose x puts back what
// has not gone out yet. It outlives the window: closing it does not drop changes still waiting.
class Saver
{
public:
    static Saver& get()
    {
        static Saver s;
        return s;
    }

    // One item's change: shown now, sent when there is room. False: not taken (nothing changed locally).
    bool queue(const LLPointer<LLViewerInventoryItem>& changed)
    {
        try
        {
            const LLUUID& id = changed->getUUID();
            auto it = mPending.find(id);
            if (it == mPending.end())
            {
                const LLViewerInventoryItem* now = gInventory.getItem(id);
                if (!now)
                    return false;
                LLPointer<LLViewerInventoryItem> server = new (std::nothrow) LLViewerInventoryItem(now);
                if (server.isNull())
                    return false;
                mOrder.push_back(id);
                try { mPending.emplace(id, Entry{ changed, server }); }
                catch (...) { mOrder.pop_back(); throw; }
                ++mAdded;
            }
            else
                it->second.latest = changed;
            gInventory.updateItem(changed);
            if (!mIdle)
            {
                gIdleCallbacks.addFunction(&Saver::idle, nullptr);
                mIdle = true;
            }
            return true;
        }
        catch (const std::bad_alloc&)
        {
            return false;
        }
    }

    // After a change's items are queued: a big one (or one joining a running bar) shows on the bar.
    void showBar(const std::string& name)
    {
        const S32 added = mAdded;
        mAdded = 0;
        if (added <= 0)
            return;
        LLUploadTracker& t = LLUploadTracker::instance();
        if (mBar && !t.isCancelled(mBar) && running(t))
        {
            t.addItems(mBar, added, 0);
            mOnBar += size_t(added);
            return;
        }
        if (mOrder.size() < size_t(kBarFrom))
            return;
        mBar = t.begin(name, S32(mOrder.size()), 0, false, true);
        t.setSaving(mBar);
        t.setPhase(mBar, std::string(), LLUploadTracker::PHASE_UPLOADING);
        mOnBar = mOrder.size();
    }

    // Items that could not be saved and went back, since the window last asked.
    int takeFailed()
    {
        const int f = mFailed;
        mFailed = 0;
        return f;
    }

private:
    static constexpr size_t kShare   = 32; // of the inventory service queue's 256
    static constexpr int    kBarFrom = 8;

    struct Entry
    {
        LLPointer<LLViewerInventoryItem> latest, server;
    };

    bool running(const LLUploadTracker& t) const
    {
        for (const LLUploadTracker::Batch& b : t.batches())
            if (b.mId == mBar)
                return b.mFinishedAt <= 0.0;
        return false;
    }

    static void idle(void*) { get().pump(); }

    // Back as the server has it (a refusal, or the bar's x).
    void putBack(const Entry& e)
    {
        if (gInventory.getItem(e.server->getUUID()))
            gInventory.updateItem(e.server);
    }

    void pump()
    {
        LLUploadTracker* t = LLUploadTracker::instanceExists() ? LLUploadTracker::getInstance() : nullptr;
        bool changed = false;
        if (mBar && t && t->isCancelled(mBar))
        {
            // the bar's x: what has not gone out goes back
            S32 back = 0;
            for (const LLUUID& id : mOrder)
                if (auto it = mPending.find(id); it != mPending.end())
                {
                    putBack(it->second);
                    ++back;
                }
            mPending.clear();
            mOrder.clear();
            changed = back > 0;
            if (back > 0)
                t->cancelled(mBar, llmin(back, S32(mOnBar)));
            mBar = 0;
            mOnBar = 0;
        }
        LLCoprocedureManager& queue = LLCoprocedureManager::instance();
        while (!mOrder.empty() && queue.count("AIS") < kShare)
        {
            const LLUUID id = mOrder.front();
            auto it = mPending.find(id);
            if (it == mPending.end())
            {
                mOrder.pop_front();
                continue;
            }
            const LLAdmission r = update_inventory_item(it->second.latest.get(), nullptr);
            if (!r.accepted() && r.retryLater())
                break; // (no room after all: next frame)
            const bool onBar = mBar && mOnBar > 0;
            if (r.accepted())
            {
                if (onBar && t)
                    t->succeeded(mBar, id);
            }
            else
            {
                putBack(it->second);
                changed = true;
                ++mFailed;
                if (onBar && t)
                {
                    LLUploadTracker::Failure f;
                    f.mName   = it->second.latest->getName();
                    f.mReason = "not saved, back as it was";
                    t->failed(mBar, f);
                }
            }
            if (onBar)
                --mOnBar;
            mPending.erase(it);
            mOrder.pop_front();
        }
        if (changed)
            gInventory.notifyObservers();
        if (mOrder.empty())
        {
            mBar   = 0;
            mOnBar = 0;
            if (mIdle)
            {
                gIdleCallbacks.deleteFunction(&Saver::idle, nullptr);
                mIdle = false;
            }
        }
    }

    std::map<LLUUID, Entry>       mPending;
    std::deque<LLUUID>            mOrder;
    LLUploadTracker::batch_t      mBar   = 0;
    size_t                        mOnBar = 0; // items still to finish on the bar
    S32                           mAdded = 0;
    int                           mFailed = 0;
    bool                          mIdle  = false;
};

// Sends one changed item the way classic's panel does (LLSidepanelItemInfo::onCommitChanges); false when it was not
// taken (nothing changed locally then). An object's contents reload once after all of a change's sends (reloadContents):
// a reload in between would free the items the change still reads.
bool send(const LLPointer<LLViewerInventoryItem>& changed, const LLUUID& object)
{
    if (object.isNull())
        return Saver::get().queue(changed); // (shown now; sent as there is room)
    LLViewerObject* o = objectOf(object);
    if (!o)
        return false;
    o->updateInventory(changed, TASK_INVENTORY_ITEM_KEY, false);
    return true;
}

// After a change's sends to an object's contents (classic: the selected object's contents reload).
void reloadContents(const LLUUID& object)
{
    LLViewerObject* o = objectOf(object);
    if (o && o->isSelected())
        o->dirtyInventory();
}

// RLVa (classic's refreshFromItem): a creator who is also the owner, or someone nearby, is shown anonymised.
bool creatorHidden(const LLViewerInventoryItem& item)
{
    const LLUUID& creator = item.getCreatorUUID();
    const LLPermissions& perm = item.getPermissions();
    return RlvActions::isRlvEnabled() && !RlvActions::canShowName(RlvActions::SNC_DEFAULT, creator) &&
           ((perm.isOwned() && !perm.isGroupOwned() && perm.getOwner() == creator) || RlvUtil::isNearbyAgent(creator));
}
bool ownerHidden(const LLUUID& owner)
{
    return RlvActions::isRlvEnabled() && !RlvActions::canShowName(RlvActions::SNC_DEFAULT, owner);
}

std::string personName(const LLUUID& id, bool anonymous, bool& waiting)
{
    LLAvatarName name;
    if (LLAvatarNameCache::get(id, &name)) // (asks for it when it is not known yet)
        return anonymous ? RlvStrings::getAnonym(name) : name.getCompleteName();
    waiting = true;
    return "\xE2\x80\xA6";
}

ssitemprops::Stamp stampOf(time_t t)
{
    ssitemprops::Stamp s;
    if (t == 0)
        return s;
    std::tm tm{};
#if LL_WINDOWS
    if (localtime_s(&tm, &t) != 0)
        return s;
#else
    if (!localtime_r(&t, &tm))
        return s;
#endif
    s.known  = true;
    s.year   = tm.tm_year + 1900;
    s.month  = tm.tm_mon + 1;
    s.day    = tm.tm_mday;
    s.hour   = tm.tm_hour;
    s.minute = tm.tm_min;
    return s;
}

class ItemPropsWindow final : public SSNewUIWindow
{
public:
    explicit ItemPropsWindow(const std::string& arg)
    {
        if (!arg.empty())
            reveal(arg);
    }

    const char* rml() const override { return SSNewUIItemPropsDocs::kItemPropsRml; }
    const char* model() const override { return "iprops"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssipropsv::bind(m, mV, mEvents.dispatcher());
    }

    // Opened again: the new request's items show here (one window, as one inspector).
    void reveal(const std::string& arg) override
    {
        std::vector<LLUUID> items;
        LLUUID              object;
        parseArg(arg, items, object);
        if (items.empty())
            return;
        if (items != mIds || object != mObject)
        {
            leaveFields();
            mIds    = items;
            mObject = object;
            mAsked  = false;
            mExpFor.setNull();
            mUndo.clear(); // (Undo only ever reaches the items the window shows)
            setError(std::string());
            mFocusedNow.clear();
        }
        mNextPoll = 0.0;
    }

    const std::vector<LLUUID>& ids() const { return mIds; }
    const LLUUID&              object() const { return mObject; }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        applyIcon();
        if (now < mNextPoll)
            return false;
        mNextPoll = now + kPollEvery;
        if (const int back = Saver::get().takeFailed(); back > 0)
            setError(ssitemprops::wentBackLine(back));
        if (!refresh())
        {
            // gone (deleted, in the Trash, the object out of reach): the window goes, as classic's closes
            mClosed = true;
            SSNewUIWindow* self = this;
            doOnIdleOneTime([self]()
            {
                for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
                    if (w == self)
                        SSNewUIWindows::instance().close(w);
            });
        }
        return false;
    }

    bool onReturn(Rml::Element* field, MASK) override
    {
        const std::string id = field ? field->GetId() : std::string();
        if (id == "ip-name")
            commitName();
        else if (id == "ip-desc" || id == "ip-mdesc")
            commitDesc();
        else if (id == "ip-price")
            commitPrice();
        else
            return false;
        ssnewui::leaveField(field);
        gFocusMgr.setKeyboardFocus(nullptr);
        return true;
    }

    bool onKey(KEY key, MASK mask) override
    {
        if (key == 'Z' && mask == MASK_CONTROL)
        {
            undo();
            return true;
        }
        return false;
    }

    void onClosed() override
    {
        commitFields(); // (a field you were typing in: sent as leaving it would)
        mClosed = true;
    }

    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        if (!mUndo.empty())
        {
            WhereRow r;
            r.label = std::string("Undo ") + mUndo.back().label;
            r.run   = []() { if (ItemPropsWindow* w = find()) w->undo(); };
            rows.push_back(std::move(r));
        }
        LLViewerInventoryItem* one = mIds.size() == 1 ? findItem(mIds[0], mObject) : nullptr;
        if (one && mObject.isNull())
        {
            WhereRow r;
            r.label = "Show in Inventory";
            r.lineAbove = !rows.empty();
            const LLUUID id = mIds[0];
            r.run = [id]() { ssNewUIShowInInventory(id); };
            rows.push_back(std::move(r));
        }
        if (one)
        {
            // classic's Copy Asset UUID: only with full permissions
            const U32 full = PERM_MODIFY | PERM_COPY | PERM_TRANSFER;
            WhereRow  r;
            r.label = "Copy asset key";
            r.off   = (one->getPermissions().getMaskOwner() & full) != full || one->getAssetUUID().isNull();
            const LLUUID asset = one->getAssetUUID();
            r.run = [asset]() { copyText(asset.asString()); };
            rows.push_back(std::move(r));
        }
        return rows;
    }

    static ItemPropsWindow* find()
    {
        for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
            if (w && w->kind == kKind)
                if (auto* p = dynamic_cast<ItemPropsWindow*>(w))
                    return p;
        return nullptr;
    }

private:
    struct UndoStep
    {
        std::string        label;
        ssitemprops::Field field = ssitemprops::Field::Name;
        LLUUID             object;
        std::vector<LLPointer<LLViewerInventoryItem>> before;
    };

    // ---- the document's events (ssparts::Events), itev('name', ...) ----
    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed; });
        mEvents.on("focus", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            Rml::Element* t = e.GetTargetElement();
            mFocusedNow = t ? t->GetId() : std::string();
            setError(std::string());
        });
        mEvents.on("name", [this](Rml::Event&, const ssparts::EvArgs&) { mFocusedNow.clear(); commitName(); });
        mEvents.on("desc", [this](Rml::Event&, const ssparts::EvArgs&) { mFocusedNow.clear(); commitDesc(); });
        mEvents.on("price", [this](Rml::Event&, const ssparts::EvArgs&) { mFocusedNow.clear(); commitPrice(); });
        mEvents.onLeft("share", [this](Rml::Event&, const ssparts::EvArgs&) { clickShare(); });
        mEvents.onLeft("anyone", [this](Rml::Event&, const ssparts::EvArgs&) { clickAnyone(); });
        mEvents.onLeft("next", [this](Rml::Event&, const ssparts::EvArgs& a) { clickNext(a.num(0)); });
        mEvents.onLeft("forSale", [this](Rml::Event&, const ssparts::EvArgs&) { clickForSale(); });
        mEvents.onLeft("sell", [this](Rml::Event&, const ssparts::EvArgs& a) { clickSell(a.num(0)); });
        mEvents.onLeft("fold", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.num(0) == 0)
                set(mV.permOpen, !mV.permOpen, "permOpen");
            else
                set(mV.saleOpen, !mV.saleOpen, "saleOpen");
        });
        mEvents.onLeft("who", [this](Rml::Event&, const ssparts::EvArgs& a) { openWho(a.num(0)); });
        mEvents.onLeft("copy", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            std::string text;
            for (const LLUUID& id : mIds)
                text += (text.empty() ? "" : "\n") + id.asString();
            copyText(text);
        });
        mEvents.onLeft("thumb", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.thumbEdit && mIds.size() == 1) // (classic's Change thumbnail floater)
                LLFloaterReg::showInstance("change_item_thumbnail", LLSD().with("task_id", mObject).with("item_id", mIds[0]));
        });
    }

    static void copyText(const std::string& text)
    {
        const LLWString w = utf8str_to_wstring(text);
        LLClipboard::instance().copyToClipboard(w, 0, S32(w.size()));
    }

    template <typename T> void set(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }

    void setError(const std::string& text) { set(mV.error, text, "error"); }

    std::string focusedId() const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        return f && f->GetTagName() == "input" ? f->GetId() : std::string();
    }

    void leaveFields()
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        Rml::Element* f = c ? c->GetFocusElement() : nullptr;
        if (f && f->GetTagName() == "input" && f->GetOwnerDocument() == doc)
        {
            commitFields();
            ssnewui::leaveField(f);
        }
    }

    void commitFields()
    {
        const std::string f = focusedId();
        if (f == "ip-name")
            commitName();
        else if (f == "ip-desc" || f == "ip-mdesc")
            commitDesc();
        else if (f == "ip-price")
            commitPrice();
    }

    // The item type's icon before the title (several: the stack), on the kit's .wtic (a theme switch reloads the document).
    void applyIcon()
    {
        if (!doc)
            return;
        if (doc == mIconDoc && mIcon == mIconShown)
            return;
        Rml::Element* ic = doc->QuerySelector(".wtic");
        if (!ic)
            return;
        ic->SetProperty("display", "block");
        ic->SetProperty("decorator", "llimage(" + (mIcon.empty() ? std::string("NewUI_File_Icon") : mIcon) + " solid)");
        mIconDoc   = doc;
        mIconShown = mIcon;
        changed    = true;
    }

    // ---- reading the items ----
    struct Read
    {
        std::vector<LLPointer<LLViewerInventoryItem>> items; // (held: a reload of an object's contents frees its items)
        std::vector<ssitemprops::Item>                rules;
    };

    ssitemprops::Item ruleOf(LLViewerInventoryItem* item, LLViewerObject* object) const
    {
        ssitemprops::Item r;
        const LLPermissions& perm = item->getPermissions();
        r.name     = item->getName();
        r.kind     = ssitemprops::kindOf(int(item->getInventoryType()), item->getType() == LLAssetType::AT_BODYPART);
        r.base     = int(perm.getMaskBase());
        r.owner    = int(perm.getMaskOwner());
        r.group    = int(perm.getMaskGroup());
        r.everyone = int(perm.getMaskEveryone());
        r.next     = int(perm.getMaskNextOwner());
        r.link     = item->getIsLinkType();
        r.cannotRestrict = LLInventoryType::cannotRestrictPermissions(item->getInventoryType());
        r.complete = item->isFinished();
        if (mObject.isNull())
        {
            const LLUUID trash = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
            r.inTrash = item->getUUID() == trash || gInventory.isObjectDescendentOf(item->getUUID(), trash);
        }
        r.objModify     = object ? object->permOwnerModify() : true;
        r.canManipulate = gAgent.allowOperation(PERM_OWNER, perm, GP_OBJECT_MANIPULATE);
        r.canSetSale    = gAgent.allowOperation(PERM_OWNER, perm, GP_OBJECT_SET_SALE);
        r.canTransfer   = gAgent.allowOperation(PERM_TRANSFER, perm, GP_OBJECT_MANIPULATE);
        r.canSellCopy   = gAgent.allowOperation(PERM_COPY, perm, GP_OBJECT_SET_SALE);
        r.canModify     = gAgent.allowOperation(PERM_MODIFY, perm, GP_OBJECT_MANIPULATE);
        r.object        = item->getType() == LLAssetType::AT_OBJECT;
        const LLSaleInfo& sale = item->getSaleInfo();
        r.saleType = sale.isForSale() ? int(sale.getSaleType()) : 0;
        r.price    = sale.getSalePrice();
        return r;
    }

    // The items now; false when none is left to show (the window goes).
    bool read(Read& out)
    {
        LLViewerObject* object = objectOf(mObject);
        if (mObject.notNull())
        {
            if (!object || object->isDead())
                return false;
            // asked again whenever a reload (a change's dirtyInventory, another window's) left them missing
            const ssitemprops::ContentsStep st =
                ssitemprops::contentsStep(object->getInventoryObject(mIds.front()) != nullptr, object->isInventoryPending(), mAsked);
            mAsked   = st.asked;
            mComing  = st.coming;
            if (st.ask)
                object->requestInventory();
        }
        for (const LLUUID& id : mIds)
            if (LLViewerInventoryItem* item = findItem(id, mObject))
            {
                ssitemprops::Item r = ruleOf(item, object);
                if (r.inTrash)
                    continue; // (classic: no properties in the Trash)
                out.items.push_back(item);
                out.rules.push_back(std::move(r));
            }
        if (out.items.empty())
            return mObject.notNull() && object && mComing; // (contents still coming)
        return true;
    }

    bool refresh()
    {
        Read r;
        if (!read(r))
            return false;
        if (r.items.empty())
            return true; // (an object's contents on their way)
        const ssitemprops::Shown s = ssitemprops::shown(r.rules);
        LLViewerInventoryItem* first = r.items.front().get();
        const std::string focus = focusedId();
        const bool multi = s.multi;

        setTitle(s.title); // (the header: the type icon and the name, nothing more: decision 26)
        mIcon = multi ? std::string("NewUI_Contents_Icon")
                      : LLInventoryIcon::getIconName(first->getType(), first->getInventoryType(), first->getFlags());
        set(mV.multi, multi, "multi");
        set(mV.note, s.note, "note");

        // the name and the description (several: the one they share, or mixed)
        if (focus != "ip-name")
            set(mV.name, first->getName(), "name");
        set(mV.nameEdit, s.nameEdit, "nameEdit");
        bool        descSame = true;
        std::string desc     = first->getDescription();
        for (LLViewerInventoryItem* i : r.items)
            descSame = descSame && i->getDescription() == desc;
        mDescShown = descSame ? desc : std::string();
        if (focus != "ip-desc" && focus != "ip-mdesc")
            set(mV.desc, mDescShown, "desc");
        set(mV.descHint, std::string(descSame ? "Description" : "mixed"), "descHint");
        set(mV.descEdit, s.descEdit, "descEdit");

        // the thumbnail (one item)
        const LLUUID thumb = multi ? LLUUID::null : first->getThumbnailUUID();
        std::string  src;
        if (thumb.notNull())
        {
            const float d    = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
            const F32   area = 64.f * 64.f * d * d;
            src = SSRmlUiAtlas::instance().viewerImageSource(
                LLViewerTextureManager::getFetchedTexture(thumb, FTT_DEFAULT, true, LLGLTexture::BOOST_UI), area);
            if (src.empty() && !mPicKeep.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(mPicKeep, area))
                src = mPicKeep;
            mPicKeep = src;
            if (src.empty())
                mNextPoll = 0.0; // (asked again next frame until it is on the GPU)
        }
        else
            mPicKeep.clear();
        set(mV.picOn, !src.empty(), "picOn");
        set(mV.pic, src.empty() ? std::string("none") : "llphoto('" + src + "')", "pic");
        set(mV.thumbEdit, !multi && mObject.isNull() && first->getPermissions().getOwner() != ALEXANDRIA_LINDEN_ID, "thumbEdit");

        // the values
        bool                     waiting = false;
        std::vector<std::string> creators, owners;
        for (LLViewerInventoryItem* i : r.items)
        {
            const LLUUID& c = i->getCreatorUUID();
            creators.push_back(c.isNull() ? std::string("Unknown") : personName(c, creatorHidden(*i), waiting));
            const LLPermissions& p = i->getPermissions();
            if (!p.isOwned())
                owners.push_back("Public");
            else if (p.isGroupOwned())
            {
                std::string g;
                if (!gCacheName || !gCacheName->getGroupName(p.getGroup(), g) || g.empty())
                {
                    g       = "\xE2\x80\xA6";
                    waiting = true;
                }
                owners.push_back(g);
            }
            else if (p.getOwner() == gAgent.getID())
                owners.push_back("You");
            else
                owners.push_back(personName(p.getOwner(), ownerHidden(p.getOwner()), waiting));
        }
        set(mV.kind, s.kind, "kind");
        set(mV.creator, ssitemprops::namesLine(creators), "creator");
        set(mV.owner, ssitemprops::namesLine(owners), "owner");
        set(mV.creatorLink, !multi && first->getCreatorUUID().notNull() && !creatorHidden(*first), "creatorLink");
        const LLPermissions& fp = first->getPermissions();
        set(mV.ownerLink, !multi && fp.isOwned() && (fp.isGroupOwned() || (fp.getOwner() != gAgent.getID() && !ownerHidden(fp.getOwner()))),
            "ownerLink");
        std::vector<ssitemprops::Stamp> stamps;
        for (LLViewerInventoryItem* i : r.items)
            stamps.push_back(stampOf(i->getCreationDate()));
        set(mV.acquired, ssitemprops::dateRange(stamps), "acquired");
        experienceRow(multi ? nullptr : first);
        set(mV.masks, multi ? std::vector<std::string>() : masksOf(*first), "masks");
        set(mV.keyLabel, std::string(multi ? "Keys" : "Key"), "keyLabel");
        set(mV.key, multi ? std::to_string(r.items.size()) + " keys" : ssitemprops::shortKey(first->getUUID().asString()), "key");
        set(mV.copyLabel, std::string(multi ? "Copy all" : "Copy"), "copyLabel");
        set(mV.copyTip, std::string(ssitemprops::tipKey(multi)), "copyTip");

        // Permissions
        set(mV.permsShown, s.permsShown, "permsShown");
        set(mV.shareShown, s.shareShown, "shareShown");
        set(mV.share, cell(s.share, ssitemprops::tipShare()), "share");
        set(mV.anyone, cell(s.anyone, ssitemprops::tipAnyone()), "anyone");
        set(mV.shareMixedWord, s.share.mixed, "shareMixedWord");
        set(mV.anyoneMixedWord, s.anyone.mixed && multi, "anyoneMixedWord");
        set(mV.anyoneWords, s.anyone.on && !s.anyone.mixed, "anyoneWords");
        std::vector<ssipropsv::Cell> you, next;
        for (int b = 0; b < 3; ++b)
        {
            you.push_back(cell(s.you[b], ssitemprops::tipYou()));
            next.push_back(cell(s.next[b], ssitemprops::tipNext(b)));
        }
        set(mV.you, you, "you");
        set(mV.next, next, "next");
        set(mV.nextText, s.nextText, "nextText");

        // Selling
        set(mV.forSale, cell(s.forSale, ssitemprops::tipForSale()), "forSale");
        set(mV.forSaleMixedWord, s.forSale.mixed, "forSaleMixedWord");
        std::vector<ssipropsv::Seg> sell;
        for (int k = 1; k <= 3; ++k)
        {
            if (k == int(slbuild::SaleKind::Contents) && !s.contentsShown)
                continue;
            ssipropsv::Seg g;
            g.kind    = k;
            g.label   = slbuild::saleKindName(slbuild::SaleKind(k));
            g.tip     = ssitemprops::tipSaleKind(k);
            g.on      = s.saleKind == k && !s.saleKindMixed;
            g.enabled = s.saleEdit && (k != int(slbuild::SaleKind::Copy) || s.copySale);
            sell.push_back(g);
        }
        set(mV.sell, sell, "sell");
        set(mV.sellMixed, s.saleKindMixed, "sellMixed");
        set(mV.saleEdit, s.saleEdit, "saleEdit");
        mPriceShown = s.price;
        if (focus != "ip-price")
            set(mV.price, s.price, "price");
        set(mV.priceHint, std::string(s.priceMixed ? "mixed" : ""), "priceHint");
        set(mV.priceTip, JVCurrency::text(ssitemprops::tipPrice()), "priceTip");
        set(mV.saleWarn, JVCurrency::text(s.saleWarn), "saleWarn");
        set(mV.rezNote, s.rezNote, "rezNote");

        if (waiting)
            mNextPoll = std::min<F64>(mNextPoll, F64(LLTimer::getTotalSeconds()) + 0.25);
        return true;
    }

    static ssipropsv::Cell cell(const ssitemprops::Box& b, const char* tip)
    {
        ssipropsv::Cell c;
        c.on      = b.on;
        c.mixed   = b.mixed;
        c.enabled = b.enabled;
        c.tip     = tip;
        return c;
    }

    // ---- changes: to the items a change reaches (ssitemprops::targets), one Undo step ----
    template <typename Mutate> void change(ssitemprops::Field field, Mutate mutate)
    {
        Read r;
        if (!read(r) || r.items.empty())
            return;
        const std::vector<size_t> to = ssitemprops::targets(r.rules, field);
        const bool permOrSale = field != ssitemprops::Field::Name && field != ssitemprops::Field::Description;
        UndoStep   step;
        step.label  = ssitemprops::fieldLabel(field);
        step.field  = field;
        step.object = mObject;
        int tried = 0, failed = 0;
        for (size_t i : to)
        {
            LLViewerInventoryItem* item = r.items[i];
            if (permOrSale && !item->isFinished())
                continue; // (classic sends no permissions or sale for an item not yet complete)
            LLPointer<LLViewerInventoryItem> changedItem = new (std::nothrow) LLViewerInventoryItem(item);
            LLPointer<LLViewerInventoryItem> before      = new (std::nothrow) LLViewerInventoryItem(item);
            if (changedItem.isNull() || before.isNull())
            {
                ++tried;
                ++failed;
                continue;
            }
            mutate(*changedItem, *item, r.rules[i]);
            rezFlags(*changedItem, *item);
            if (same(*changedItem, *item))
                continue;
            ++tried;
            if (send(changedItem, mObject))
                step.before.push_back(before);
            else
                ++failed;
        }
        if (mObject.isNull() && !step.before.empty())
        {
            gInventory.notifyObservers();
            Saver::get().showBar(ssitemprops::savingName(field, step.before.size()));
        }
        if (mObject.notNull() && tried > failed)
            reloadContents(mObject);
        if (!step.before.empty())
        {
            mUndo.push_back(std::move(step));
            while (mUndo.size() > size_t(ssitemprops::kUndoMax))
                mUndo.pop_front();
        }
        setError(ssitemprops::failedLine(failed, tried));
        mNextPoll = 0.0;
    }

    // The group whose bits a change sets: a group-owned item's, when you have its power (classic's updatePermissions).
    static LLUUID groupFor(const LLPermissions& perm)
    {
        LLUUID owner;
        bool   groupOwned = false;
        perm.getOwnership(owner, groupOwned);
        return groupOwned && gAgent.hasPowerInGroup(owner, GP_OBJECT_MANIPULATE) ? owner : LLUUID::null;
    }

    void clickShare()
    {
        if (!mV.share.enabled)
            return;
        const bool on = clickTo(ssitemprops::Field::Share);
        change(ssitemprops::Field::Share, [on](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item&)
        {
            LLPermissions p(c.getPermissions());
            p.setGroupBits(gAgent.getID(), groupFor(p), on, PERM_MODIFY | PERM_MOVE | PERM_COPY);
            c.setPermissions(p);
        });
    }

    void clickAnyone()
    {
        if (!mV.anyone.enabled)
            return;
        const bool on = clickTo(ssitemprops::Field::Anyone);
        change(ssitemprops::Field::Anyone, [on](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item&)
        {
            LLPermissions p(c.getPermissions());
            p.setEveryoneBits(gAgent.getID(), groupFor(p), on, PERM_COPY);
            c.setPermissions(p);
        });
    }

    void clickNext(int column)
    {
        if (column < 0 || column > 2 || size_t(column) >= mV.next.size() || !mV.next[size_t(column)].enabled)
            return;
        static const PermissionBit bits[3] = { PERM_MODIFY, PERM_COPY, PERM_TRANSFER };
        static const ssitemprops::Field fields[3] = { ssitemprops::Field::NextModify, ssitemprops::Field::NextCopy,
                                                      ssitemprops::Field::NextTransfer };
        const bool          on  = clickTo(fields[column]);
        const PermissionBit bit = bits[column];
        change(fields[column], [on, bit](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item&)
        {
            LLPermissions p(c.getPermissions());
            p.setNextOwnerBits(gAgent.getID(), groupFor(p), on, bit);
            c.setPermissions(p);
        });
    }

    void clickForSale()
    {
        if (!mV.forSale.enabled)
            return;
        const bool on = clickTo(ssitemprops::Field::ForSale);
        change(ssitemprops::Field::ForSale, [on](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item& r)
        {
            LLSaleInfo sale(c.getSaleInfo());
            if (on)
            {
                if (sale.isForSale())
                    return; // (already for sale: its kind and price stay)
                const ssitemprops::Sale s = ssitemprops::saleOn(r);
                sale.setSaleType(LLSaleInfo::EForSale(s.type));
                sale.setSalePrice(s.price);
            }
            else
                sale.setSaleType(LLSaleInfo::FS_NOT);
            c.setSaleInfo(sale);
        });
    }

    void clickSell(int kind)
    {
        if (!mV.saleEdit || kind < 1 || kind > 3)
            return;
        for (const ssipropsv::Seg& g : mV.sell)
            if (g.kind == kind && !g.enabled)
                return;
        change(ssitemprops::Field::Sale, [kind](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item& r)
        {
            LLSaleInfo sale(c.getSaleInfo());
            sale.setSaleType(LLSaleInfo::EForSale(ssitemprops::saleKindFor(r, kind)));
            c.setSaleInfo(sale);
        });
    }

    void commitPrice()
    {
        if (!mV.saleEdit || mV.price == mPriceShown)
            return;
        int price = 0;
        if (!ssitemprops::parsePrice(mV.price, price))
        {
            setError(JVCurrency::text(ssitemprops::priceError())); // (said, never corrected: the typed text stays until the next edit)
            return;
        }
        change(ssitemprops::Field::Sale, [price](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item&)
        {
            LLSaleInfo sale(c.getSaleInfo());
            sale.setSalePrice(price);
            c.setSaleInfo(sale);
        });
    }

    void commitName()
    {
        if (mV.multi || !mV.nameEdit || mIds.size() != 1)
            return;
        LLViewerInventoryItem* item = findItem(mIds[0], mObject);
        if (!item || mV.name == item->getName())
            return;
        if (!ssitemprops::nameOk(mV.name))
        {
            setError(ssitemprops::nameError());
            return;
        }
        const std::string name = mV.name;
        change(ssitemprops::Field::Name, [name](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item&)
        {
            c.rename(name);
        });
    }

    void commitDesc()
    {
        if (!mV.descEdit || mV.desc == mDescShown)
            return;
        // (the field counts characters, the inventory bytes: a longer one is cut on a character boundary)
        const std::string desc = ssitemprops::cutUtf8(mV.desc, size_t(ssitemprops::kDescMax));
        change(ssitemprops::Field::Description, [desc](LLViewerInventoryItem& c, const LLViewerInventoryItem&, const ssitemprops::Item&)
        {
            c.setDescription(desc);
        });
    }

    // The value a click sets, from the items it reaches now (ssitemprops::clickTo).
    bool clickTo(ssitemprops::Field field)
    {
        Read r;
        return !read(r) || ssitemprops::clickTo(r.rules, field);
    }

    // The changed field of `back` set back to `before`'s, through the setters the change used; the rest stays as it is now.
    static void restoreField(LLViewerInventoryItem& back, const LLViewerInventoryItem& before, ssitemprops::Field field)
    {
        using F = ssitemprops::Field;
        LLPermissions       p(back.getPermissions());
        const LLPermissions& was = before.getPermissions();
        const LLUUID        group = groupFor(p);
        switch (field)
        {
        case F::Name: back.rename(before.getName()); return;
        case F::Description: back.setDescription(before.getDescription()); return;
        case F::ForSale:
        case F::Sale: back.setSaleInfo(before.getSaleInfo()); return;
        case F::Share:
        {
            const PermissionMask bits = PERM_MODIFY | PERM_MOVE | PERM_COPY;
            p.setGroupBits(gAgent.getID(), group, false, bits & ~was.getMaskGroup());
            p.setGroupBits(gAgent.getID(), group, true, bits & was.getMaskGroup());
            break;
        }
        case F::Anyone:
            p.setEveryoneBits(gAgent.getID(), group, (was.getMaskEveryone() & PERM_COPY) != 0, PERM_COPY);
            break;
        case F::NextModify:
        case F::NextCopy:
        case F::NextTransfer:
        {
            // (a next-owner change can move the other next-owner bits too: all three go back)
            const PermissionMask bits = PERM_MODIFY | PERM_COPY | PERM_TRANSFER;
            p.setNextOwnerBits(gAgent.getID(), group, false, bits & ~was.getMaskNextOwner());
            p.setNextOwnerBits(gAgent.getID(), group, true, bits & was.getMaskNextOwner());
            break;
        }
        }
        back.setPermissions(p);
    }

    // Undo: the field the last change set, back to what each item had (sent again the same way).
    void undo()
    {
        if (mUndo.empty())
            return;
        if (mUndo.back().object.notNull())
        {
            // an object's contents reloading after a change: the step waits for them, never dropped
            Read now;
            read(now); // (asks for them again when nothing is on its way)
            for (const LLPointer<LLViewerInventoryItem>& before : mUndo.back().before)
                if (!findItem(before->getUUID(), mUndo.back().object))
                {
                    if (LLViewerObject* o = objectOf(mUndo.back().object); o && !o->isDead() && mComing)
                    {
                        setError("The contents are still loading. Try Undo again in a moment.");
                        return;
                    }
                    break;
                }
        }
        UndoStep step = std::move(mUndo.back());
        mUndo.pop_back();
        int tried = 0, failed = 0;
        for (const LLPointer<LLViewerInventoryItem>& before : step.before)
        {
            LLViewerInventoryItem* now = findItem(before->getUUID(), step.object);
            if (!now)
                continue;
            LLPointer<LLViewerInventoryItem> back = new (std::nothrow) LLViewerInventoryItem(now);
            if (back.isNull())
            {
                ++tried;
                ++failed;
                continue;
            }
            restoreField(*back, *before, step.field);
            rezFlags(*back, *now);
            if (same(*back, *now))
                continue;
            ++tried;
            if (!send(back, step.object))
                ++failed;
        }
        if (step.object.isNull())
        {
            gInventory.notifyObservers();
            Saver::get().showBar(ssitemprops::savingName(step.field, size_t(tried - failed)));
        }
        else if (tried > failed)
            reloadContents(step.object);
        setError(ssitemprops::failedLine(failed, tried));
        mNextPoll = 0.0;
    }

    void openWho(int which)
    {
        if (mIds.size() != 1)
            return;
        LLViewerInventoryItem* item = findItem(mIds[0], mObject);
        if (!item)
            return;
        if (which == 2)
        {
            if (mV.expLink && mExpId.notNull())
                LLFloaterReg::showInstance("experience_profile", mExpId, true);
            return;
        }
        if (which == 0)
        {
            if (mV.creatorLink) // (classic's onClickCreator, RLVa's anonymised creator not opened)
                LLAvatarActions::showProfile(item->getCreatorUUID());
            return;
        }
        if (!mV.ownerLink)
            return;
        const LLPermissions& p = item->getPermissions();
        if (p.isGroupOwned())
            LLGroupActions::show(p.getGroup());
        else
            LLAvatarActions::showProfile(p.getOwner());
    }

    // ---- a script's experience (classic's LLSidepanelItemInfo: fetchAssociatedExperience, setAssociatedExperience) ----
    void experienceRow(LLViewerInventoryItem* item)
    {
        const bool script = item && item->getInventoryType() == LLInventoryType::IT_LSL;
        set(mV.expShown, script, "expShown");
        if (!script)
        {
            mExpFor.setNull();
            set(mV.expLink, false, "expLink");
            return;
        }
        if (mExpFor != item->getUUID())
        {
            mExpFor   = item->getUUID();
            mExpKnown = false;
            mExpId.setNull();
            LLViewerObject*   o   = mObject.notNull() ? gObjectList.findObject(mObject) : nullptr;
            const std::string url = o && o->getRegion() ? o->getRegion()->getCapability("GetMetadata") : std::string();
            const std::weak_ptr<ItemPropsWindow*> self = mSelf;
            const LLUUID                          asked = mExpFor;
            const auto admission = LLExperienceCache::instance().fetchAssociatedExperience(item->getParentUUID(), item->getUUID(), url,
                [self, asked](const LLSD& experience)
                {
                    const std::shared_ptr<ItemPropsWindow*> w = self.lock();
                    if (!w || !*w || (*w)->mExpFor != asked)
                        return;
                    if (llExperienceReadFailed(experience))
                    {
                        llExperienceReadNotice();
                        return;
                    }
                    (*w)->mExpKnown = true;
                    (*w)->mExpId    = experience.has(LLExperienceCache::EXPERIENCE_ID)
                                          ? experience[LLExperienceCache::EXPERIENCE_ID].asUUID() : LLUUID::null;
                    (*w)->mNextPoll = 0.0;
                });
            llExperienceRefusedNotice(admission, "Item associated experience");
        }
        std::string text = LLTrans::getString("LoadingData");
        bool        link = false;
        if (mExpKnown && mExpId.isNull())
            text = LLTrans::getString("ExperienceNameNull");
        else if (mExpKnown)
        {
            const LLSD& e = LLExperienceCache::instance().get(mExpId); // (asks for it when it isn't cached; the poll shows it)
            if (e.has(LLExperienceCache::NAME))
            {
                const std::string name = e[LLExperienceCache::NAME].asString();
                text = name.empty() ? LLTrans::getString("ExperienceNameUntitled") : name;
            }
            link = true;
        }
        set(mV.experience, text, "experience");
        set(mV.expLink, link, "expLink");
    }

    // ---- DebugPermissions: classic's masks (the * marks the flags an object takes on rez) ----
    static std::vector<std::string> masksOf(const LLViewerInventoryItem& item)
    {
        std::vector<std::string> out;
        if (!gSavedSettings.getBOOL("DebugPermissions"))
            return out;
        const LLPermissions& p      = item.getPermissions();
        const bool           object = item.getType() == LLAssetType::AT_OBJECT;
        const U32            flags  = object ? item.getFlags() : 0;
        out.push_back("B: " + mask_to_string(p.getMaskBase()));
        out.push_back("O: " + mask_to_string(p.getMaskOwner()));
        out.push_back(std::string((flags & LLInventoryItemFlags::II_FLAGS_OBJECT_PERM_OVERWRITE_GROUP) ? "G*: " : "G: ") +
                      mask_to_string(p.getMaskGroup()));
        out.push_back(std::string((flags & LLInventoryItemFlags::II_FLAGS_OBJECT_PERM_OVERWRITE_EVERYONE) ? "E*: " : "E: ") +
                      mask_to_string(p.getMaskEveryone()));
        out.push_back(std::string((flags & LLInventoryItemFlags::II_FLAGS_OBJECT_SLAM_PERM) ? "N*: " : "N: ") +
                      mask_to_string(p.getMaskNextOwner()));
        return out;
    }

    std::shared_ptr<ItemPropsWindow*> mSelf = std::make_shared<ItemPropsWindow*>(this);
    LLUUID                 mExpFor, mExpId;      // the script asked about, its experience (null: none)
    bool                   mExpKnown = false;
    std::vector<LLUUID>    mIds;
    LLUUID                 mObject;
    ssipropsv::View        mV;
    ssparts::Events        mEvents;
    std::deque<UndoStep>   mUndo;
    std::string            mDescShown, mPriceShown, mPicKeep, mFocusedNow;
    std::string            mIcon, mIconShown;
    Rml::ElementDocument*  mIconDoc = nullptr;
    F64                    mNextPoll = 0.0;
    bool                   mAsked = false, mComing = false, mClosed = false;
};

// Opens the window on `arg`'s items, from the idle loop (never inside a click: Inventory's menu row runs in RmlUi).
void showNow(const std::string& arg, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active())
        return;
    ItemPropsWindow* open = ItemPropsWindow::find();
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        std::vector<LLUUID> items;
        LLUUID              object;
        parseArg(arg, items, object);
        if (items == open->ids() && object == open->object())
        {
            windows.close(open);
            return;
        }
    }
    windows.open(kKind, arg);
}
} // namespace

bool ssNewUIShowItemProps(const std::vector<LLUUID>& items, const LLUUID& object, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssroute::opensNative(kKind, windows.routeState()))
        return false; // the classic window, as before (the new interface off, or inside the routing table's bypass)
    if (items.empty())
        return true;
    LLSD key = LLSD().with("id", items.front());
    if (object.notNull())
        key["object"] = object;
    if (!LLFloaterReg::canShowInstance("item_properties", key))
        return true; // refused as the classic one would be: nothing opens
    const std::string arg = argOf(items, object);
    doOnIdleOneTime([arg, toggle]() { showNow(arg, toggle); });
    return true;
}

bool ssNewUIIsItemProps(const SSNewUIWindow* w) { return w && w->kind == kKind; }

void ssNewUIOpenClassicItemProps(SSNewUIWindow* w)
{
    const ItemPropsWindow* props = dynamic_cast<const ItemPropsWindow*>(w);
    if (!props || props->ids().empty())
        return;
    const std::vector<LLUUID> ids    = props->ids();
    const LLUUID              object = props->object();
    auto keyOf = [&object](const LLUUID& id)
    {
        LLSD key = LLSD().with("id", id);
        if (object.notNull())
            key["object"] = object;
        return key;
    };
    if (!LLFloaterReg::canShowInstance("item_properties", keyOf(ids.front())))
        return;
    SSNewUIWindows::instance().close(w);
    SSNewUIClassicWindow classic; // (the routing table's bypass: the classic window opens, once)
    if (ids.size() == 1)
    {
        LLFloaterReg::showInstance("item_properties", keyOf(ids.front()), true);
        return;
    }
    // several: classic's window for several (LLInventoryAction::doToSelected's "properties")
    LLMultiItemProperties* host = new (std::nothrow) LLMultiItemProperties("item_properties");
    if (!host)
        return;
    gFloaterView->addChild(host);
    LLFloater::setFloaterHost(host);
    for (const LLUUID& id : ids)
        LLFloaterReg::showInstance("item_properties", keyOf(id));
    LLFloater::setFloaterHost(nullptr);
    host->openFloater(LLSD());
}

void ssNewUIRegisterItemProps(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Properties";
    k.place   = { -384.f, 56.f, 392.f, 604.f }; // beside Inventory (board 39)
    k.minW    = 320.f;
    k.minH    = 280.f;
    k.multi   = false; // one window: a new request shows its items in it
    k.restore = false; // not reopened at login (as the classic window); its place and size are kept
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<ItemPropsWindow>(arg); };
    windows.registerKind(k);
}
