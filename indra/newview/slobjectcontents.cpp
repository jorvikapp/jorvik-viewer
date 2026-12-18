// #703 The Content model: classic Edit's Content tab's reads and sends (LLPanelContents, LLPanelObjectInventory and its
// task-inventory bridges), shared with the new Edit window (decision 29, board 33e).
#include "llviewerprecompiledheaders.h"

#include "slobjectcontents.h"

#include "llagent.h"
#include "llfloaterperms.h"
#include "llfloaterreg.h"
#include "llinventorydefines.h"
#include "lltimer.h"
#include "lltransactiontypes.h"
#include "llinventoryfunctions.h"
#include "llinventoryicon.h"
#include "llinventorymodel.h"
#include "llmaterialeditor.h"
#include "llnotifications.h"
#include "llnotificationsutil.h"
#include "llpreviewanim.h"
#include "llpreviewgesture.h"
#include "llpreviewnotecard.h"
#include "llpreviewscript.h"
#include "llpreviewsound.h"
#include "llpreviewtexture.h"
#include "llselectmgr.h"
#include "lltooldraganddrop.h"
#include "lltrans.h"
#include "llui.h"
#include "lluictrl.h"
#include "llviewerassettype.h"
#include "llviewerassetupload.h"
#include "llviewerinventory.h"
#include "llviewermessage.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llvoavatarself.h"
#include "slprimdefaults.h"
#include "ssnewuiwindowkinds.h" // #703 the item previews (ssNewUIShowPreview), their native windows closed on delete
// [RLVa:KB]
#include "rlvactions.h"
#include "rlvcommon.h"
#include "rlvhandler.h"
#include "rlvlocks.h"
// [/RLVa:KB]

#include <algorithm>

namespace
{
std::set<SLObjectContents*> gLive;      // the models open now (the running replies go to each)
U32                         gLocal = 0; // moves when an item was removed here (the object's own list changed, no reply comes)

// The classic inventory filter's type words (Inventory's Filters: Animations, Calling cards, ...), singular.
std::string kindWord(const LLInventoryObject* obj)
{
    const LLInventoryItem* item = dynamic_cast<const LLInventoryItem*>(obj);
    switch (obj->getType())
    {
    case LLAssetType::AT_TEXTURE:
        return item && item->getInventoryType() == LLInventoryType::IT_SNAPSHOT ? "snapshot" : "texture";
    case LLAssetType::AT_SOUND:       return "sound";
    case LLAssetType::AT_CALLINGCARD: return "calling card";
    case LLAssetType::AT_LANDMARK:    return "landmark";
    case LLAssetType::AT_CLOTHING:    return "clothing";
    case LLAssetType::AT_OBJECT:      return "object";
    case LLAssetType::AT_NOTECARD:    return "notecard";
    case LLAssetType::AT_CATEGORY:    return "folder";
    case LLAssetType::AT_LSL_TEXT:    return "script";
    case LLAssetType::AT_BODYPART:    return "body part";
    case LLAssetType::AT_ANIMATION:   return "animation";
    case LLAssetType::AT_GESTURE:     return "gesture";
    case LLAssetType::AT_SETTINGS:    return "settings";
    case LLAssetType::AT_MATERIAL:    return "material";
    default:                          return std::string(); // classic shows no row (createObjectBridge makes none)
    }
}

// LLTaskInvFVBridge::getIcon and its subclasses' (folders, wearables and settings carry their flags).
std::string iconName(const LLInventoryObject* obj)
{
    if (obj->getType() == LLAssetType::AT_CATEGORY)
        return "Inv_FolderClosed";
    const LLInventoryItem* item = dynamic_cast<const LLInventoryItem*>(obj);
    if (!item)
        return std::string();
    const U32  flags = item->getFlags();
    const bool own   = obj->getType() == LLAssetType::AT_CLOTHING || obj->getType() == LLAssetType::AT_BODYPART ||
                     obj->getType() == LLAssetType::AT_SETTINGS;
    return LLInventoryIcon::getIconName(item->getType(), item->getInventoryType(), own ? flags : 0,
                                        !own && (flags & LLInventoryItemFlags::II_FLAGS_OBJECT_HAS_MULTIPLE_ITEMS));
}

// LLTaskInvFVBridge::getDisplayName's name ("New Script" localized), without the permission words: the row shows them
// as Inventory's marks.
std::string displayName(const LLInventoryObject* obj)
{
    std::string name = obj->getName();
    if (obj->getType() == LLAssetType::AT_LSL_TEXT && LLStringUtil::startsWith(name, "New Script"))
        LLStringUtil::replaceString(name, "New Script", LLTrans::getString("PanelContentsNewScript"));
    return name;
}

// LLTaskInvFVBridge::isItemRemovable.
bool removable(const LLViewerObject* object)
{
    if (!object)
        return false;
    // [RLVa:KB]
    if (rlv_handler_t::isEnabled())
    {
        if (gRlvAttachmentLocks.isLockedAttachment(object->getRootEdit()))
            return false;
        if (gRlvHandler.hasBehaviour(RLV_BHVR_UNSIT) || gRlvHandler.hasBehaviour(RLV_BHVR_SITTP))
        {
            if (isAgentAvatarValid() && gAgentAvatarp->isSitting() && gAgentAvatarp->getRoot() == object->getRootEdit())
                return false;
        }
    }
    // [/RLVa:KB]
    return object->permModify() || object->permYouOwner();
}

// remove_task_inventory_callback (llpanelobjectinventory.cpp), without the classic panel to refresh: the list re-reads.
bool removeConfirmed(const LLSD& notification, const LLSD& response)
{
    if (LLNotificationsUtil::getSelectedOption(notification, response) != 0)
        return false;
    if (LLViewerObject* object = gObjectList.findObject(notification["payload"]["task_id"].asUUID()))
    {
        const LLSD& ids = notification["payload"]["inventory_ids"];
        for (LLSD::array_const_iterator it = ids.beginArray(); it != ids.endArray(); ++it)
            object->removeInventory(it->asUUID());
        ++gLocal;
    }
    return false;
}
} // namespace

SLObjectContents::SLObjectContents() { gLive.insert(this); }

SLObjectContents::~SLObjectContents()
{
    gLive.erase(this);
    removeVOInventoryListener();
}

LLViewerObject* SLObjectContents::object() const { return mTask.notNull() ? gObjectList.findObject(mTask) : nullptr; }

void SLObjectContents::clear()
{
    removeVOInventoryListener();
    mWatched = nullptr;
    mTask.setNull();
    mAttachment.setNull();
    // (mRunning and mAsked stay with the object they were asked for: leaving Content and coming back to the same
    // object doesn't ask every script again; a script still waiting for its reply is asked again then)
    for (auto it = mAsked.begin(); it != mAsked.end();)
        it = mRunning.count(*it) ? std::next(it) : mAsked.erase(it);
    // (watch() drops both for another object)
    mAskedSerial[0] = mAskedSerial[1] = -1;
    mKnown = false;
    if (!mRows.empty())
        mRows.clear();
    ++mVersion;
}

// LLPanelObjectInventory::refresh's checks, for the object the caller chose (classic: the selection's first root node,
// one root or one object selected).
void SLObjectContents::watch(LLViewerObject* object)
{
    if (!object)
    {
        if (mTask.notNull())
            clear();
        return;
    }
    bool request = false;
    if (mTask != object->getID() || mWatched != object) // (the same id on a new object: rezzed again, a region crossed)
    {
        clear();
        if (mAskedFor != object->getID())
        {
            mRunning.clear();
            mAsked.clear();
            mAskedFor = object->getID();
        }
        mWatched    = object;
        mTask       = object->getID();
        mAttachment = object->getAttachmentItemID();
        registerVOInventoryListener(object, nullptr);
        request = true;
    }
    else if (mAttachment != object->getAttachmentItemID())
    {
        mAttachment = object->getAttachmentItemID();
        if (mAttachment.notNull())
            LLSelectMgr::getInstance()->sendSelect(); // (the server stops property updates after ObjectAttach: classic resubscribes)
    }
    // Classic asks again when the selection node's serial or the object's dirty flag says the contents changed. Here a
    // request already on its way is not asked again, nor the same pair of serials twice (this runs on the window's
    // reads, not only on selection updates as classic's refresh does).
    LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->findNode(object);
    if (node && node->mValid &&
        (object->isInventoryDirty() ||
         (node->mInventorySerial != object->getInventorySerial() &&
          (mAskedSerial[0] != node->mInventorySerial || mAskedSerial[1] != object->getInventorySerial()))))
        request = true;
    if (request && !object->isInventoryPending())
    {
        if (node)
        {
            mAskedSerial[0] = node->mInventorySerial;
            mAskedSerial[1] = object->getInventorySerial();
        }
        requestVOInventory(); // (an inventory already here comes back at once, through inventoryChanged)
    }
    if (mSeenLocal != gLocal) // an item removed here: the object's own list already lacks it
    {
        mSeenLocal = gLocal;
        if (mKnown)
            read(object);
    }
}

void SLObjectContents::inventoryChanged(LLViewerObject* object, LLInventoryObject::object_list_t*, S32, void*)
{
    if (object && object->getID() == mTask)
        read(object);
}

// LLPanelObjectInventory::updateInventory / createFolderViews: the items under the object's inventory root, folders
// (rare in an object) as one row each, the types classic makes no bridge for left out; sorted by name, as the folder view.
void SLObjectContents::read(LLViewerObject* object)
{
    std::vector<Row>  rows;
    LLInventoryObject* root = object->getInventoryRoot();
    if (root)
    {
        LLInventoryObject::object_list_t contents;
        object->getInventoryContents(contents);
        for (const LLPointer<LLInventoryObject>& obj : contents)
        {
            if (obj.isNull() || obj->getParentUUID() != root->getUUID())
                continue;
            Row r;
            r.kind = kindWord(obj);
            if (r.kind.empty())
                continue;
            r.id     = obj->getUUID();
            r.name   = displayName(obj);
            r.icon   = iconName(obj);
            r.folder = obj->getType() == LLAssetType::AT_CATEGORY;
            r.script = obj->getType() == LLAssetType::AT_LSL_TEXT;
            if (const LLInventoryItem* item = dynamic_cast<const LLInventoryItem*>(obj.get()))
            {
                const LLPermissions& perm = item->getPermissions(); // (LLTaskInvFVBridge::getDisplayName's three)
                r.noCopy     = !gAgent.allowOperation(PERM_COPY, perm, GP_OBJECT_MANIPULATE);
                r.noModify   = !gAgent.allowOperation(PERM_MODIFY, perm, GP_OBJECT_MANIPULATE);
                r.noTransfer = !gAgent.allowOperation(PERM_TRANSFER, perm, GP_OBJECT_MANIPULATE);
            }
            if (r.script)
                if (auto it = mRunning.find(r.id); it != mRunning.end())
                {
                    r.known   = true;
                    r.running = it->second;
                }
            rows.push_back(std::move(r));
        }
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b)
        {
            if (a.folder != b.folder)
                return a.folder;
            return LLStringUtil::compareDict(a.name, b.name) < 0;
        });
    }
    // classic's mHaveInventory: a root, or a request that came back without one (an empty object)
    mKnown = root || !object->isInventoryDirty();
    // (dirty again while the request was out: classic asks again; here watch() does, after this callback, as the
    // object deletes its list on a request while listeners are being called)
    mRows = std::move(rows);
    ++mVersion;
    askRunning(object);
}

// A script's running state, as the script window asks it (LLLiveLSLEditor::loadAsset: GetScriptRunning), once per
// script of the watched object; the reply comes through LLLiveLSLEditor::processScriptRunningReply.
void SLObjectContents::askRunning(LLViewerObject* object)
{
    LLViewerRegion* region = object->getRegion();
    if (!region)
        return;
    for (const Row& r : mRows)
    {
        if (!r.script || !mAsked.insert(r.id).second)
            continue;
        LLMessageSystem* msg = gMessageSystem;
        msg->newMessageFast(_PREHASH_GetScriptRunning);
        msg->nextBlockFast(_PREHASH_Script);
        msg->addUUIDFast(_PREHASH_ObjectID, mTask);
        msg->addUUIDFast(_PREHASH_ItemID, r.id);
        msg->sendReliable(region->getHost());
    }
}

// static
void SLObjectContents::scriptRunningReply(const LLUUID& object, const LLUUID& item, bool running)
{
    for (SLObjectContents* c : gLive)
    {
        if (c->mTask != object && c->mAskedFor != object) // (a reply after leaving Content is kept for the return)
            continue;
        c->mRunning[item] = running;
        for (Row& r : c->mRows)
            if (r.id == item && (!r.known || r.running != running))
            {
                r.known   = true;
                r.running = running;
                ++c->mVersion;
            }
    }
}

int SLObjectContents::running() const
{
    int n = 0;
    for (const Row& r : mRows)
        n += r.script && r.known && r.running ? 1 : 0;
    return n;
}

// ---- classic's buttons ----

// static
bool SLObjectContents::canNewScript()
{
    // LLPanelContents::getState's rule for "button new script"
    LLViewerObject* objectp = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(true);
    if (!objectp)
        return false;
    LLUUID group_id; // used for SL-23488
    LLSelectMgr::getInstance()->selectGetGroup(group_id);
    bool editable = gAgent.isGodlike() || (objectp->permModify() && !objectp->isPermanentEnforced() &&
                                           (objectp->permYouOwner() || (!group_id.isNull() && gAgent.isInGroup(group_id))));
    const bool all_volume = LLSelectMgr::getInstance()->selectionAllPCode(LL_PCODE_VOLUME);
    // [RLVa:KB]
    if (rlv_handler_t::isEnabled() && editable)
    {
        if (objectp->isAttachment())
            editable = !gRlvAttachmentLocks.isLockedAttachment(objectp->getRootEdit());
        if (editable && (gRlvHandler.hasBehaviour(RLV_BHVR_UNSIT) || gRlvHandler.hasBehaviour(RLV_BHVR_SITTP)))
        {
            LLViewerObject* pObj = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(true);
            editable = pObj && isAgentAvatarValid() && (!gAgentAvatarp->isSitting() || gAgentAvatarp->getRoot() != pObj->getRootEdit());
        }
    }
    // [/RLVa:KB]
    return editable && all_volume &&
           (LLSelectMgr::getInstance()->getSelection()->getRootObjectCount() == 1 ||
            LLSelectMgr::getInstance()->getSelection()->getObjectCount() == 1);
}

// static: LLPanelContents::onClickNewScript's body, moved here unchanged (classic's button calls this).
void SLObjectContents::newScript()
{
    const bool children_ok = true;
    LLViewerObject* object = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(children_ok);
    if (object)
    {
// [RLVa:KB] - Checked: 2010-03-31 (RLVa-1.2.0c) | Modified: RLVa-1.0.5a
        if (rlv_handler_t::isEnabled()) // Fallback code [see LLPanelContents::getState()]
        {
            if (gRlvAttachmentLocks.isLockedAttachment(object->getRootEdit()))
            {
                return;                 // Disallow creating new scripts in a locked attachment
            }
            else if ( (gRlvHandler.hasBehaviour(RLV_BHVR_UNSIT)) || (gRlvHandler.hasBehaviour(RLV_BHVR_SITTP)) )
            {
                if ( (isAgentAvatarValid()) && (gAgentAvatarp->isSitting()) && (gAgentAvatarp->getRoot() == object->getRootEdit()) )
                    return;             // .. or in a linkset the avie is sitting on under @unsit=n/@sittp=n
            }
        }
// [/RLVa:KB]

        // Custom default new script (Preferences > Building, #466): RezScript
        // a copy of it, as dropping it from inventory would. The sim copies
        // the item as it is, so it keeps its inventory name.
        if (LLViewerInventoryItem* default_script = SLPrimDefaults::getDefaultScriptItem())
        {
            LLPointer<LLViewerInventoryItem> new_script = new LLViewerInventoryItem(default_script);
            object->saveScript(new_script, true, true);
            return;
        }

        LLPermissions perm;
        perm.init(gAgent.getID(), gAgent.getID(), LLUUID::null, LLUUID::null);

        // Parameters are base, owner, everyone, group, next
        perm.initMasks(
            PERM_ALL,
            PERM_ALL,
            LLFloaterPerms::getEveryonePerms("Scripts"),
            LLFloaterPerms::getGroupPerms("Scripts"),
            PERM_MOVE | LLFloaterPerms::getNextOwnerPerms("Scripts"));
        std::string desc;
        LLViewerAssetType::generateDescriptionFor(LLAssetType::AT_LSL_TEXT, desc);

        // --------------------------------------------------------------------------------------------------
        // Begin hack
        //
        // The current state of the server doesn't allow specifying a default script template,
        // so we have to update its code immediately after creation instead.
        //
        // Moreover, _PREHASH_RezScript has more complex server-side logic than _PREHASH_CreateInventoryItem,
        // which changes the item's attributes, such as its name and UUID. The simplest way to mitigate this
        // is to create a temporary item in the user's inventory, modify it as in create_inventory_item()'s
        // callback, and then call _PREHASH_RezScript to move it into the object's inventory.
        //
        // This temporary workaround should be removed after a server-side fix.
        // See https://github.com/secondlife/viewer/issues/3731 for more information.
        //
        LLViewerRegion* region = object->getRegion();
        if (region && region->simulatorFeaturesReceived())
        {
            LLSD simulatorFeatures;
            region->getSimulatorFeatures(simulatorFeatures);
            if (simulatorFeatures["LuaScriptsEnabled"].asBoolean())
            {
                if (std::string::size_type pos = desc.find("lsl2"); pos != std::string::npos)
                {
                    desc.replace(pos, 4, "SLua");
                }

                auto scriptCreationCallback = [object](const LLUUID& inv_item)
                    {
                        if (!inv_item.isNull())
                        {
                            LLViewerInventoryItem* item = gInventory.getItem(inv_item);
                            if (item)
                            {
                                const std::string hello_lua_script =
                                    "function state_entry()\n"
                                    "   ll.Say(0, \"Hello, Avatar!\")\n"
                                    "end\n"
                                    "\n"
                                    "function touch_start(total_number)\n"
                                    "   ll.Say(0, \"Touched.\")\n"
                                    "end\n"
                                    "\n"
                                    "-- Simulate the state_entry event\n"
                                    "state_entry()\n";

                                auto scriptUploadFinished = [object, item](LLUUID itemId, LLUUID newAssetId, LLUUID newItemId, LLSD response)
                                    {
                                        LLPointer<LLViewerInventoryItem> new_script = new LLViewerInventoryItem(item);
                                        object->saveScript(new_script, true, true);

                                        // Delete the temporary item from the user's inventory after rezzing it in the object's inventory
                                        ms_sleep(50);
                                        LLMessageSystem* msg = gMessageSystem;
                                        msg->newMessageFast(_PREHASH_RemoveInventoryItem);
                                        msg->nextBlockFast(_PREHASH_AgentData);
                                        msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
                                        msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
                                        msg->nextBlockFast(_PREHASH_InventoryData);
                                        msg->addUUIDFast(_PREHASH_ItemID, item->getUUID());
                                        gAgent.sendReliableMessage();

                                        gInventory.deleteObject(item->getUUID());
                                        gInventory.notifyObservers();
                                    };

                                std::string url = gAgent.getRegion()->getCapability("UpdateScriptAgent");
                                if (!url.empty())
                                {
                                    LLResourceUploadInfo::ptr_t uploadInfo(std::make_shared<LLScriptAssetUpload>(
                                        item->getUUID(),
                                        "luau",
                                        hello_lua_script,
                                        scriptUploadFinished,
                                        nullptr));

                                    LLViewerAssetUpload::CheckAdmission(
                                        LLViewerAssetUpload::EnqueueInventoryUpload(url, uploadInfo));
                                }
                            }
                        }
                    };
                LLPointer<LLBoostFuncInventoryCallback> cb = new LLBoostFuncInventoryCallback(scriptCreationCallback);

                LLMessageSystem* msg = gMessageSystem;
                msg->newMessageFast(_PREHASH_CreateInventoryItem);
                msg->nextBlock(_PREHASH_AgentData);
                msg->addUUIDFast(_PREHASH_AgentID, gAgent.getID());
                msg->addUUIDFast(_PREHASH_SessionID, gAgent.getSessionID());
                msg->nextBlock(_PREHASH_InventoryBlock);
                msg->addU32Fast(_PREHASH_CallbackID, gInventoryCallbacks.registerCB(cb));
                msg->addUUIDFast(_PREHASH_FolderID, gInventory.getRootFolderID());
                msg->addUUIDFast(_PREHASH_TransactionID, LLTransactionID::tnull);
                msg->addU32Fast(_PREHASH_NextOwnerMask, PERM_MOVE | PERM_TRANSFER);
                msg->addS8Fast(_PREHASH_Type, LLAssetType::AT_LSL_TEXT);
                msg->addS8Fast(_PREHASH_InvType, LLInventoryType::IT_LSL);
                msg->addU8Fast(_PREHASH_WearableType, NO_INV_SUBTYPE);
                msg->addStringFast(_PREHASH_Name, "New Script");
                msg->addStringFast(_PREHASH_Description, desc);

                gAgent.sendReliableMessage();
                return;
            }
        }
        //
        // End hack
        // --------------------------------------------------------------------------------------------------

        LLPointer<LLViewerInventoryItem> new_item =
            new LLViewerInventoryItem(
                LLUUID::null,
                LLUUID::null,
                perm,
                LLUUID::null,
                LLAssetType::AT_LSL_TEXT,
                LLInventoryType::IT_LSL,
                "New Script",
                desc,
                LLSaleInfo::DEFAULT,
                LLInventoryItemFlags::II_FLAGS_NONE,
                time_corrected());
        object->saveScript(new_item, true, true);

        std::string name = new_item->getName();

        // *NOTE: In order to resolve SL-22177, we needed to create
        // the script first, and then you have to click it in
        // inventory to edit it.
        // *TODO: The script creation should round-trip back to the
        // viewer so the viewer can auto-open the script and start
        // editing ASAP.
    }
}

// static: classic's "Reset all scripts" button is Tools.SelectedScriptAction with "reset" (floater_tools.xml): the same
// registered handler, run as the button runs it.
void SLObjectContents::resetScripts()
{
    if (LLUICtrl::commit_callback_t* f = LLUICtrl::CommitCallbackRegistry::getValue("Tools.SelectedScriptAction"))
        (*f)(nullptr, LLSD("reset"));
}

// static: LLPanelContents::getState's rule for "button reset scripts" (the Tools menu's Reset Scripts gate)
bool SLObjectContents::canResetScripts() { return LLSelectMgr::getInstance()->getSelection()->getFirstEditableObject() != nullptr; }

// static: LLPanelContents::onClickPermissions (classic makes it a dependent of the build floater; this window is none)
void SLObjectContents::permissions() { LLFloaterReg::showInstance("bulk_perms"); }

// static: LLPanelContents::getState's rule for "button permissions"
bool SLObjectContents::canPermissions()
{
    LLViewerObject* objectp = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(true);
    return objectp && !objectp->isPermanentEnforced();
}

// ---- an item: the task-inventory bridges ----

bool SLObjectContents::offersOpen(const LLUUID& id) const
{
    LLViewerObject* obj  = object();
    LLInventoryItem* item = obj ? dynamic_cast<LLInventoryItem*>(obj->getInventoryObject(id)) : nullptr;
    if (!item)
        return false;
    // the bridges whose canOpenItem() is true and that list "Task Open" (LLTaskSoundBridge's menu leaves it out: Play)
    switch (item->getType())
    {
    case LLAssetType::AT_TEXTURE:
    case LLAssetType::AT_LSL_TEXT:
    case LLAssetType::AT_NOTECARD:
    case LLAssetType::AT_GESTURE:
    case LLAssetType::AT_ANIMATION:
    case LLAssetType::AT_MATERIAL:
        return true;
    default:
        return false;
    }
}

bool SLObjectContents::canOpen(const LLUUID& id) const
{
    if (!offersOpen(id))
        return false;
    LLViewerObject* obj  = object();
    LLInventoryItem* item = dynamic_cast<LLInventoryItem*>(obj->getInventoryObject(id));
    // [RLVa:KB] LLTaskInvFVBridge::buildContextMenu greys Task Open
    if (rlv_handler_t::isEnabled())
    {
        const bool fLocked = gRlvAttachmentLocks.isLockedAttachment(obj->getRootEdit());
        if ((LLAssetType::AT_NOTECARD == item->getType() && (gRlvHandler.hasBehaviour(RLV_BHVR_VIEWNOTE) || fLocked)) ||
            (LLAssetType::AT_LSL_TEXT == item->getType() && (gRlvHandler.hasBehaviour(RLV_BHVR_VIEWSCRIPT) || fLocked)) ||
            (LLAssetType::AT_TEXTURE == item->getType() && !RlvActions::canPreviewTextures()))
            return false;
    }
    // [/RLVa:KB]
    return true;
}

// The bridge's openItem, by the item's type (a double click opens it, as classic's folder view does).
void SLObjectContents::open(const LLUUID& id)
{
    LLViewerObject* object = this->object();
    LLInventoryItem* item  = object ? dynamic_cast<LLInventoryItem*>(object->getInventoryObject(id)) : nullptr;
    if (!item)
        return;
    const LLUUID task = mTask;
    switch (item->getType())
    {
    case LLAssetType::AT_TEXTURE: // LLTaskTextureBridge::openItem
        if (LLPreviewTexture* preview = LLFloaterReg::showTypedInstance<LLPreviewTexture>("preview_texture", LLSD(id), TAKE_FOCUS_YES))
        {
            preview->setAuxItem(item);
            preview->setObjectID(task);
        }
        break;
    case LLAssetType::AT_SOUND: // LLTaskSoundBridge::openSoundPreview
        if (ssNewUIShowPreview("preview_sound", id, task))
            break;
        if (LLPreviewSound* preview = LLFloaterReg::showTypedInstance<LLPreviewSound>("preview_sound", LLSD(id), TAKE_FOCUS_YES))
            preview->setObjectID(task);
        break;
    case LLAssetType::AT_LSL_TEXT: // LLTaskLSLBridge::openItem
    {
        if (object->isInventoryPending())
            return;
        // [RLVa:KB]
        if (rlv_handler_t::isEnabled() && gRlvAttachmentLocks.isLockedAttachment(object->getRootEdit()))
        {
            RlvUtil::notifyBlockedViewXXX(LLAssetType::AT_SCRIPT);
            return;
        }
        // [/RLVa:KB]
        if (object->permModify() || gAgent.isGodlike())
        {
            LLSD floater_key;
            floater_key["taskid"] = task;
            floater_key["itemid"] = id;
            if (LLLiveLSLEditor* preview = LLFloaterReg::showTypedInstance<LLLiveLSLEditor>("preview_scriptedit", floater_key, TAKE_FOCUS_YES))
            {
                LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->getFirstRootNode(NULL, true);
                if (node && node->mValid)
                    preview->setObjectName(node->mName);
                preview->setObjectID(task);
            }
        }
        else
            LLNotificationsUtil::add("CannotOpenScriptObjectNoMod");
        break;
    }
    case LLAssetType::AT_NOTECARD: // LLTaskNotecardBridge::openItem
    {
        if (object->isInventoryPending())
            return;
        // [RLVa:KB]
        if (rlv_handler_t::isEnabled() && gRlvAttachmentLocks.isLockedAttachment(object->getRootEdit()))
        {
            RlvUtil::notifyBlockedViewXXX(LLAssetType::AT_NOTECARD);
            return;
        }
        // [/RLVa:KB]
        // (a copyable notecard can be read without modify)
        const bool item_copy = gAgent.allowOperation(PERM_COPY, item->getPermissions(), GP_OBJECT_MANIPULATE);
        if (item_copy || object->permModify() || gAgent.isGodlike())
        {
            LLSD floater_key;
            floater_key["taskid"] = task;
            floater_key["itemid"] = id;
            if (LLPreviewNotecard* preview = LLFloaterReg::showTypedInstance<LLPreviewNotecard>("preview_notecard", floater_key, TAKE_FOCUS_YES))
                preview->setObjectID(task);
        }
        break;
    }
    case LLAssetType::AT_GESTURE: // LLTaskGestureBridge::openItem
        if (object->isInventoryPending())
            return;
        LLPreviewGesture::show(id, task);
        break;
    case LLAssetType::AT_ANIMATION: // LLTaskAnimationBridge::openItem
    {
        if (object->isInventoryPending())
            return;
        const bool mod = object->permModify() || gAgent.isGodlike();
        if (ssNewUIShowPreview("preview_anim", id, mod ? task : LLUUID::null))
            break;
        LLPreviewAnim* preview = LLFloaterReg::showTypedInstance<LLPreviewAnim>("preview_anim", LLSD(id), TAKE_FOCUS_YES);
        if (preview && mod)
            preview->setObjectID(task);
        break;
    }
    case LLAssetType::AT_MATERIAL: // LLTaskMaterialBridge::openItem
    {
        if (object->isInventoryPending())
            return;
        const bool item_copy = gAgent.allowOperation(PERM_COPY, item->getPermissions(), GP_OBJECT_MANIPULATE);
        if (item_copy || object->permModify() || gAgent.isGodlike())
        {
            LLSD floater_key;
            floater_key["taskid"] = task;
            floater_key["itemid"] = id;
            if (LLMaterialEditor* mat = LLFloaterReg::getTypedInstance<LLMaterialEditor>("material_editor", floater_key))
            {
                mat->setObjectID(task);
                mat->openFloater(floater_key);
                mat->setFocus(true);
            }
        }
        break;
    }
    default: // LLTaskInvFVBridge::openItem: nothing
        break;
    }
}

void SLObjectContents::properties(const LLUUID& id)
{
    if (object() && object()->getInventoryObject(id))
        show_task_item_profile(id, mTask);
}

bool SLObjectContents::canPlay(const LLUUID& id) const
{
    LLViewerObject* obj = object();
    LLInventoryObject* inv = obj ? obj->getInventoryObject(id) : nullptr;
    return inv && inv->getType() == LLAssetType::AT_SOUND;
}

void SLObjectContents::play(const LLUUID& id) // LLTaskSoundBridge::performAction("task_play")
{
    LLViewerObject* obj = object();
    if (LLInventoryItem* item = obj ? dynamic_cast<LLInventoryItem*>(obj->getInventoryObject(id)) : nullptr)
        send_sound_trigger(item->getAssetUUID(), 1.0);
}

bool SLObjectContents::canRemove(const LLUUID& id) const
{
    LLViewerObject* obj = object();
    return obj && obj->getInventoryObject(id) && obj->getInventoryObject(id)->getType() != LLAssetType::AT_CATEGORY && removable(obj);
}

// LLTaskInvFVBridge::isItemRenameable: not in a locked attachment (RLVa); the item modifiable by you (or a god).
bool SLObjectContents::canRename(const LLUUID& id) const
{
    LLViewerObject* obj = object();
    LLInventoryObject* inv = obj ? obj->getInventoryObject(id) : nullptr;
    if (!inv || inv->getType() == LLAssetType::AT_CATEGORY)
        return false;
    if (rlv_handler_t::isEnabled() && gRlvAttachmentLocks.isLockedAttachment(obj->getRootEdit()))
        return false;
    if (gAgent.isGodlike())
        return true;
    const LLInventoryItem* item = dynamic_cast<const LLInventoryItem*>(inv);
    return item && gAgent.allowOperation(PERM_MODIFY, item->getPermissions(), GP_OBJECT_MANIPULATE, GOD_LIKE);
}

// LLTaskInvFVBridge::renameItem: a copy of the item with the new name, sent as the object's inventory update.
void SLObjectContents::rename(const LLUUID& id, const std::string& name)
{
    LLViewerObject* obj = object();
    if (!obj || name.empty() || !canRename(id))
        return;
    LLViewerInventoryItem* item = dynamic_cast<LLViewerInventoryItem*>(obj->getInventoryObject(id));
    if (!item)
        return;
    LLPointer<LLViewerInventoryItem> renamed = new LLViewerInventoryItem(item);
    renamed->rename(name);
    obj->updateInventory(renamed, TASK_INVENTORY_ITEM_KEY, false);
}

// The classic menu's Delete (LLPanelObjectInventory::doToSelected "delete", then LLInventoryAction::doToSelected's
// DeleteItems question): refused on an object without modify, as classic; the confirmation's callback finds the object
// again by its id and needs no window.
void SLObjectContents::remove(const LLUUID& id)
{
    remove(std::vector<LLUUID>{ id });
}

void SLObjectContents::remove(const std::vector<LLUUID>& ids)
{
    LLViewerObject* obj = object();
    if (!obj || ids.empty())
        return;
    for (const LLUUID& id : ids)
        if (!canRemove(id))
            return;
    if (!obj->permModify())
    {
        LLNotificationsUtil::add("CantModifyContentInNoModTask");
        return;
    }
    if (!LLInventoryAction::sDeleteConfirmationDisplayed) // ask for the confirmation at least once per session
    {
        LLNotifications::instance().setIgnored("DeleteItems", false);
        LLInventoryAction::sDeleteConfirmationDisplayed = true;
    }
    LLSD args;
    args["QUESTION"] = LLTrans::getString(ids.size() > 1 ? "DeleteItems" : "DeleteItem");
    const LLUUID task = mTask;
    LLNotificationsUtil::add("DeleteItems", args, LLSD(), [task, ids](const LLSD& notification, const LLSD& response)
    {
        if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
            for (const LLUUID& id : ids)
                removeFrom(task, id);
    });
}

// static: the bridge's removeItem (its preview closed first, classic's and the native one), then
// LLTaskInvFVBridge::removeItem.
void SLObjectContents::removeFrom(const LLUUID& task, const LLUUID& id)
{
    LLViewerObject* object = gObjectList.findObject(task);
    LLInventoryObject* inv = object ? object->getInventoryObject(id) : nullptr;
    if (!inv)
        return;
    switch (inv->getType())
    {
    case LLAssetType::AT_LSL_TEXT:
        LLFloaterReg::hideInstance("preview_scriptedit", LLSD(id));
        ssNewUIHideScript(id);
        break;
    case LLAssetType::AT_NOTECARD:
        LLFloaterReg::hideInstance("preview_notecard", LLSD(id));
        ssNewUIHideNotecard(id);
        break;
    case LLAssetType::AT_GESTURE:
        LLFloaterReg::hideInstance("preview_gesture", LLSD(id));
        ssNewUIHidePreview(id);
        break;
    case LLAssetType::AT_ANIMATION:
        LLFloaterReg::hideInstance("preview_anim", LLSD(id));
        ssNewUIHidePreview(id);
        break;
    case LLAssetType::AT_MATERIAL:
        LLFloaterReg::hideInstance("material_editor", LLSD(id));
        break;
    default:
        break;
    }
    object = gObjectList.findObject(task); // (a closed preview may have run its own code)
    if (!object || !removable(object))
        return;
    if (object->permModify())
    {
        object->removeInventory(id); // just do it
        ++gLocal;
        return;
    }
    LLSD payload;
    payload["task_id"] = task;
    payload["inventory_ids"].append(id);
    LLNotificationsUtil::add("RemoveItemWarn", LLSD(), payload, &removeConfirmed);
}

// LLPanelObjectInventory::handleDragAndDrop lands on the task root's bridge: LLTaskCategoryBridge::dragOrDrop.
bool SLObjectContents::drop(EDragAndDropType cargo_type, void* cargo_data, MASK mask, bool drop)
{
    LLViewerObject* object = this->object();
    if (!object || !cargo_data)
        return false;
    bool accept = false;
    switch (cargo_type)
    {
    case DAD_CATEGORY:
        accept = LLToolDragAndDrop::getInstance()->dadUpdateInventoryCategory(object, drop);
        break;
    case DAD_TEXTURE:
    case DAD_SOUND:
    case DAD_LANDMARK:
    case DAD_OBJECT:
    case DAD_NOTECARD:
    case DAD_CLOTHING:
    case DAD_BODYPART:
    case DAD_ANIMATION:
    case DAD_GESTURE:
    case DAD_CALLINGCARD:
    case DAD_MESH:
    case DAD_SETTINGS:
    case DAD_MATERIAL:
        accept = LLToolDragAndDrop::isInventoryDropAcceptable(object, (LLViewerInventoryItem*)cargo_data);
        if (accept && drop)
        {
            LLToolDragAndDrop::dropInventory(object, (LLViewerInventoryItem*)cargo_data, LLToolDragAndDrop::getInstance()->getSource(),
                                             LLToolDragAndDrop::getInstance()->getSourceID());
        }
        break;
    case DAD_SCRIPT:
        // *HACK: In order to resolve SL-22177, we need to block drags from notecards and objects onto other objects.
        if (LLToolDragAndDrop::isInventoryDropAcceptable(object, (LLViewerInventoryItem*)cargo_data) &&
            (LLToolDragAndDrop::SOURCE_WORLD != LLToolDragAndDrop::getInstance()->getSource()) &&
            (LLToolDragAndDrop::SOURCE_NOTECARD != LLToolDragAndDrop::getInstance()->getSource()))
        {
            accept = true;
        }
        if (accept && drop)
        {
            LLViewerInventoryItem* item = (LLViewerInventoryItem*)cargo_data;
            // rez in the script active by default, rez in inactive if the control key is being held down.
            bool active = ((mask & MASK_CONTROL) == 0);
            LLToolDragAndDrop::dropScript(object, item, active, LLToolDragAndDrop::getInstance()->getSource(),
                                          LLToolDragAndDrop::getInstance()->getSourceID());
        }
        break;
    default:
        break;
    }
    return accept;
}
