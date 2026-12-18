// #703 The General model: classic LLPanelPermissions' reads and sends, shared with the new Edit window (decision 29).
#include "llviewerprecompiledheaders.h"

#include "slobjectgeneral.h"

#include "llagent.h"
#include "llavatarnamecache.h"
#include "llcachename.h"
#include "llclickaction.h"
#include "llfloatergroups.h"
#include "llfloaterreg.h"
#include "llinventorymodel.h"
#include "llnotificationsutil.h"
#include "llpermissions.h"
#include "llsaleinfo.h"
#include "llselectmgr.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "roles_constants.h"
#include "rlvactions.h"
#include "rlvcommon.h"

U8          string_value_to_click_action(std::string p_value);
std::string click_action_to_string_value(U8 action);

namespace
{
std::string agentName(const LLUUID& id)
{
    if (id.isNull())
        return "";
    LLAvatarName av;
    if (!LLAvatarNameCache::get(id, &av))
        return "";
    if (RlvActions::isRlvEnabled() && !RlvActions::canShowName(RlvActions::SNC_DEFAULT, id))
        return RlvStrings::getAnonym(av);
    return av.getCompleteName();
}

std::string groupName(const LLUUID& id)
{
    std::string name;
    if (id.notNull() && gCacheName)
        gCacheName->getGroupName(id, name);
    return name;
}

int bits(U32 mask)
{
    return (int)(mask & (PERM_MOVE | PERM_COPY | PERM_MODIFY | PERM_TRANSFER));
}

// The attachment's inventory item follows its name and description (classic onCommitName / onCommitDesc).
LLViewerInventoryItem* attachmentItem()
{
    LLObjectSelectionHandle selection = LLSelectMgr::getInstance()->getSelection();
    if (!selection->isAttachment() || selection->getNumNodes() != 1 || !selection->getFirstObject())
        return nullptr;
    const LLUUID id = selection->getFirstObject()->getAttachmentItemID();
    return id.notNull() ? gInventory.getItem(id) : nullptr;
}

bool sendDeed(const LLSD& notification, const LLSD& response)
{
    if (LLNotificationsUtil::getSelectedOption(notification, response) == 0)
    {
        LLUUID group_id;
        const bool groups_identical = LLSelectMgr::getInstance()->selectGetGroup(group_id);
        if (group_id.notNull() && groups_identical && gAgent.hasPowerInGroup(group_id, GP_OBJECT_DEED))
            LLSelectMgr::getInstance()->sendOwner(LLUUID::null, group_id, false);
    }
    return false;
}
} // namespace

SLObjectGeneral::State SLObjectGeneral::read()
{
    State s;
    LLSelectMgr* mgr   = LLSelectMgr::getInstance();
    auto         sel   = mgr->getSelection();
    LLSelectNode* node = sel->getFirstRootNode();
    s.count            = sel->getRootObjectCount();
    s.rootSelected     = true;
    if (!node || s.count == 0)
    {
        node         = sel->getFirstNode();
        s.count      = sel->getObjectCount();
        s.rootSelected = false;
    }
    LLViewerObject* object = node ? node->getObject() : nullptr;
    if (!node || !object)
        return s;
    s.any        = true;
    s.attachment = sel->isAttachment();

    const bool hasRoot  = sel->getFirstRootNode() != nullptr;
    const bool modify   = (hasRoot && mgr->selectGetRootsModify()) || mgr->selectGetModify();
    const bool nonPerm  = (hasRoot && mgr->selectGetRootsNonPermanentEnforced()) || mgr->selectGetNonPermanentEnforced();
    const bool allVolume = mgr->selectionAllPCode(LL_PCODE_VOLUME);

    if (s.count == 1)
    {
        s.name        = node->mName;
        s.description = node->mDescription;
    }
    s.canEditName = object->permModify() && !object->isPermanentEnforced();
    if (!s.canEditName)
        s.lockedWhy = "You can't modify this object";

    std::string link;
    s.creatorsSame = mgr->selectGetCreator(s.creator, link);
    s.ownersSame   = mgr->selectGetOwner(s.owner, link);
    s.groupOwned   = mgr->selectIsGroupOwned();
    s.publicOwned  = s.owner.isNull() && !s.groupOwned;
    s.isOwner      = s.ownersSame && s.owner == gAgent.getID();
    if (s.publicOwned)
        mgr->selectGetLastOwner(s.lastOwner, link);
    s.groupsSame = mgr->selectGetGroup(s.group);
    if (s.creatorsSame)
        s.creatorName = agentName(s.creator);
    if (s.ownersSame)
        s.ownerName = s.groupOwned ? groupName(s.owner) : agentName(s.publicOwned ? s.lastOwner : s.owner);
    if (s.groupsSame)
        s.groupName = groupName(s.group);
    s.canSetGroup = s.rootSelected && s.isOwner && nonPerm;

    U32 baseOn = 0, baseOff = 0, ownerOn = 0, ownerOff = 0, groupOn = 0, groupOff = 0, everyOn = 0, everyOff = 0, nextOn = 0,
        nextOff = 0;
    const bool validBase  = mgr->selectGetPerm(PERM_BASE, &baseOn, &baseOff);
    mgr->selectGetPerm(PERM_OWNER, &ownerOn, &ownerOff);
    const bool validGroup = mgr->selectGetPerm(PERM_GROUP, &groupOn, &groupOff);
    mgr->selectGetPerm(PERM_EVERYONE, &everyOn, &everyOff);
    mgr->selectGetPerm(PERM_NEXT_OWNER, &nextOn, &nextOff);

    slbuild::PermInput& p = s.perms;
    p.on.base       = bits(baseOn);
    p.on.owner      = bits(ownerOn);
    p.on.group      = bits(groupOn);
    p.on.everyone   = bits(everyOn);
    p.on.next       = bits(nextOn);
    p.mixed.base    = bits(~(baseOn | baseOff));
    p.mixed.owner   = bits(~(ownerOn | ownerOff));
    p.mixed.group   = bits(~(groupOn | groupOff));
    p.mixed.everyone = bits(~(everyOn | everyOff));
    p.mixed.next    = bits(~(nextOn | nextOff));
    p.you = (object->permMove() ? PERM_MOVE : 0) | (object->permCopy() ? PERM_COPY : 0) |
            (object->permModify() ? PERM_MODIFY : 0) | (object->permTransfer() ? PERM_TRANSFER : 0);
    p.groupOwned = s.groupOwned;
    p.isOwner    = s.isOwner;
    p.canEdit = validBase && nonPerm && (s.isOwner || (s.groupOwned && gAgent.hasPowerInGroup(s.group, GP_OBJECT_MANIPULATE)));
    p.canSell = validBase && nonPerm && (s.isOwner || (s.groupOwned && gAgent.hasPowerInGroup(s.group, GP_OBJECT_SET_SALE)));
    s.grid    = slbuild::permsGrid(p);

    const bool canTransfer = mgr->selectGetRootsTransfer();
    s.canDeed = validGroup && gAgent.hasPowerInGroup(s.group, GP_OBJECT_DEED) && (ownerOn & PERM_TRANSFER) &&
                (groupOn & PERM_MOVE) && !s.groupOwned && canTransfer;

    U32  numForSale = 0;
    S32  total = 0, individual = 0;
    mgr->selectGetAggregateSaleInfo(numForSale, s.forSaleMixed, s.priceMixed, total, individual);
    s.numForSale = (int)numForSale;
    s.forSale    = numForSale != 0;
    slbuild::PriceInput priceIn;
    priceIn.ownersSame   = s.ownersSame;
    priceIn.yours        = s.isOwner || (s.groupOwned && gAgent.hasPowerInGroup(s.group, GP_OBJECT_SET_SALE));
    priceIn.publicOwned  = s.publicOwned;
    priceIn.canTransfer  = mgr->selectGetRootsTransfer();
    priceIn.numForSale   = numForSale;
    priceIn.forSaleMixed = s.forSaleMixed;
    priceIn.priceMixed   = s.priceMixed;
    priceIn.total        = total;
    priceIn.individual   = individual;
    const slbuild::SalePrice price = slbuild::salePrice(priceIn);
    s.price     = price.send;
    s.priceText = price.text;
    LLSaleInfo info;
    if (mgr->selectGetSaleInfo(info) && info.getSaleType() != LLSaleInfo::FS_NOT)
        s.saleKind = (slbuild::SaleKind)info.getSaleType();
    slbuild::PermBits ownerBits;
    ownerBits.owner = p.on.owner;
    s.sale = slbuild::saleRules(ownerBits, p.canSell, s.forSale ? s.price : -1);

    const bool canCopy      = mgr->selectGetRootsCopy();
    const bool saleAbility  = p.canSell && (ownerOn & PERM_TRANSFER);
    const bool changeSale   = canTransfer || numForSale;
    s.canSetForSale = saleAbility && changeSale;
    const bool cannotSell = !canTransfer || (!canCopy && s.saleKind == slbuild::SaleKind::Copy);
    if (cannotSell && numForSale && p.canSell)
        s.canSetForSale = true;
    s.canSetPrice = saleAbility && changeSale && !s.forSaleMixed && numForSale && canTransfer;
    s.canSetKind  = saleAbility && numForSale && canTransfer && !s.priceMixed;
    if (s.attachment)
        s.canSetForSale = s.canSetPrice = s.canSetKind = false;

    U8 click = 0;
    s.clickMixed  = !mgr->selectionGetClickAction(&click);
    s.clickAction = clickValue(click);
    s.canSetClick = modify && nonPerm && allVolume;

    bool search    = false;
    s.searchMixed  = !mgr->selectionGetIncludeInSearch(&search);
    s.inSearch     = search;
    s.canSetSearch = p.canSell && allVolume;
    return s;
}

void SLObjectGeneral::setName(const std::string& value)
{
    if (LLViewerInventoryItem* item = value.empty() ? nullptr : attachmentItem())
    {
        LLPointer<LLViewerInventoryItem> renamed = new LLViewerInventoryItem(item);
        renamed->rename(value);
        renamed->setComplete(true);
        if (!inventory_operation_admitted(renamed->updateServer(false)))
            return;
        gInventory.updateItem(renamed);
        gInventory.notifyObservers();
    }
    LLSelectMgr::getInstance()->selectionSetObjectName(value);
}

void SLObjectGeneral::setDescription(const std::string& value)
{
    if (LLViewerInventoryItem* item = attachmentItem())
    {
        LLPointer<LLViewerInventoryItem> changed = new LLViewerInventoryItem(item);
        changed->setDescription(value);
        if (!inventory_operation_admitted(changed->updateServer(false)))
            return;
        gInventory.updateItem(changed);
        gInventory.notifyObservers();
    }
    LLSelectMgr::getInstance()->selectionSetObjectDescription(value);
}

void SLObjectGeneral::setPerm(PermField field, bool on)
{
    if (!LLSelectMgr::getInstance()->getSelection()->getFirstRootObject())
        return;
    U8  which = PERM_EVERYONE;
    U32 mask  = PERM_MOVE;
    switch (field)
    {
    case PermField::GroupShare:
        which = PERM_GROUP;
        mask  = PERM_MODIFY | PERM_MOVE | PERM_COPY;
        break;
    case PermField::AnyoneMove:
        break;
    case PermField::AnyoneCopy:
        mask = PERM_COPY;
        break;
    case PermField::NextCopy:
        which = PERM_NEXT_OWNER;
        mask  = PERM_COPY;
        break;
    case PermField::NextModify:
        which = PERM_NEXT_OWNER;
        mask  = PERM_MODIFY;
        break;
    case PermField::NextTransfer:
        which = PERM_NEXT_OWNER;
        mask  = PERM_TRANSFER;
        break;
    }
    LLSelectMgr::getInstance()->selectionSetObjectPermissions(which, on, mask);
}

void SLObjectGeneral::setGroup(const LLUUID& group)
{
    LLSelectMgr::getInstance()->sendGroup(group);
}

void SLObjectGeneral::chooseGroup()
{
    LLUUID      owner;
    std::string name;
    if (!LLSelectMgr::getInstance()->selectGetOwner(owner, name) || owner != gAgent.getID())
        return;
    if (LLFloaterGroupPicker* picker = LLFloaterReg::showTypedInstance<LLFloaterGroupPicker>("group_picker", LLSD(gAgent.getID())))
        picker->setSelectGroupCallback([](LLUUID id) { SLObjectGeneral::setGroup(id); });
}

void SLObjectGeneral::deed()
{
    LLNotificationsUtil::add("DeedObjectToGroup", LLSD(), LLSD(), sendDeed);
}

void SLObjectGeneral::setSale(bool forSale, slbuild::SaleKind kind, S32 price)
{
    LLSelectMgr* mgr = LLSelectMgr::getInstance();
    LLSaleInfo::EForSale type = forSale ? (LLSaleInfo::EForSale)kind : LLSaleInfo::FS_NOT;
    if (price < 0)
        type = LLSaleInfo::FS_NOT;

    LLSaleInfo old_info;
    mgr->selectGetSaleInfo(old_info);
    LLSaleInfo new_info(type, price);
    mgr->selectionSetObjectSaleInfo(new_info);

    const bool modify  = (mgr->getSelection()->getFirstRootNode() && mgr->selectGetRootsModify()) || mgr->selectGetModify();
    const bool nonPerm = (mgr->getSelection()->getFirstRootNode() && mgr->selectGetRootsNonPermanentEnforced()) ||
                         mgr->selectGetNonPermanentEnforced();
    if (modify && nonPerm)
    {
        struct DefaultAction : public LLSelectedObjectFunctor
        {
            bool apply(LLViewerObject* object) override
            {
                return object->getClickAction() == CLICK_ACTION_BUY || object->getClickAction() == CLICK_ACTION_TOUCH;
            }
        } defaults;
        if (mgr->getSelection()->applyToObjects(&defaults) && old_info.isForSale() != new_info.isForSale())
            mgr->selectionSetClickAction(new_info.isForSale() ? CLICK_ACTION_BUY : CLICK_ACTION_TOUCH);
    }
}

bool SLObjectGeneral::setClickAction(const std::string& value)
{
    LLSelectMgr* mgr   = LLSelectMgr::getInstance();
    const U8     click = string_value_to_click_action(value);
    if (click == CLICK_ACTION_BUY)
    {
        LLSaleInfo info;
        mgr->selectGetSaleInfo(info);
        if (!info.isForSale())
        {
            LLNotificationsUtil::add("CantSetBuyObject");
            return false;
        }
    }
    else if (click == CLICK_ACTION_PAY)
    {
        struct Payable : public LLSelectedObjectFunctor
        {
            bool apply(LLViewerObject* obj) override
            {
                LLViewerObject* parent = (LLViewerObject*)obj->getParent();
                return obj->flagTakesMoney() || (parent && parent->flagTakesMoney());
            }
        } payable;
        if (!mgr->getSelection()->applyToObjects(&payable))
            LLNotificationsUtil::add("ClickActionNotPayable");
    }
    mgr->selectionSetClickAction(click);
    return true;
}

void SLObjectGeneral::setIncludeInSearch(bool on)
{
    LLSelectMgr::getInstance()->selectionSetIncludeInSearch(on);
}

std::string SLObjectGeneral::clickValue(U8 action)
{
    return click_action_to_string_value(action);
}
