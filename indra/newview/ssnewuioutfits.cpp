// #703 The new interface's outfit windows (decision 22, the design owner's of 2026-11-29) on the window framework
// (ssnewuiwindow.h), the classic Appearance floater's two front ends in the kit:
//  - Appearance, the outfit chooser (kind "outfits"): small, docks and folds like every panel. Outfits (My Outfits
//    as the inventory holds it; one click on an outfit wears it in place of what is worn, the worn one marked) and
//    Wearing (what is worn, each thing but a body part taken off on its own); Save changes, Save as new…, Edit outfit.
//  - Edit outfit (kind "outfit_editor"): the temporary window for outfit work, every tool of the classic floater's
//    outfit list, Wearing tab and outfit editor in one pane of sections (Outfits, Selected outfit, This outfit, Add to
//    outfit). Choosing an outfit in its tree wears nothing: it opens the outfit in Selected outfit, whose pieces are
//    worn, added or taken off one at a time as from the inventory, or all at once by Wear outfit / Add items (the
//    owner, 2026-12-12: open an older outfit, see what is in it, move pieces into a new one).
// Every action is the classic panels' own call: LLAppearanceMgr (wear, add, take off, save, rename, undo, layer
// order), LLAgentWearables (edit, create), LLOutfitListBase's tree actions (folders, delete with its confirmation,
// group by prefix, save to this outfit), LLFloaterSaveOutfitAs (save as new), the inventory functions (favourites,
// show original, touch, edit) and, for a temporary attachment only, LLPanelWearing's LLSelectMgr detach. Nothing here
// writes the inventory itself, and nothing is retried (#1734: the managers admit or refuse, and say so). The rules
// are ssnewuioutfitsmodel.h's; the parity list is doc/newui-windows.md.
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuilayers.h"
#include "ssnewuifieldfocus.h"
#include "jvlocalbake.h"
#include "ssnewuimenus.h"
#include "ssnewuioutfitsmodel.h"
#include "ssnewuioutfitsview.h" // stage 2b: what the documents bind, their one event each
#include "ssnewuiwindowdocs.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiwinparts.h"

#include "llagent.h"
#include "llavatarappearance.h"
#include "llagentcamera.h"
#include "llagentwearables.h"
#include "llappearancemgr.h"
#include "llfloaterreg.h"
#include "llfloatersaveoutfitas.h"
#include "llfloatersidepanelcontainer.h"
#include "llinventoryfunctions.h"
#include "llinventoryicon.h"
#include "llinventorymodel.h"
#include "llinventorymodelbackgroundfetch.h"
#include "lllocaltextureobject.h"
#include "lloutfitslist.h"
#include "llselectmgr.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerfoldertype.h"
#include "llviewerinventory.h"
#include "llviewerjointattachment.h"
#include "llviewermenu.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewertexturelist.h"
#include "llviewerwearable.h"
#include "llvoavatarself.h"
#include "llwearableitemslist.h"
#include "llwearabletype.h"
#include "rlvactions.h"
#include "rlvcommon.h"
#include "rlvhandler.h"
#include "rlvlocks.h"
#include "ssrmluiatlas.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>
#include <vector>

void handle_rebake_textures(); // (llviewermenu.cpp: World > Rebake)

namespace
{
constexpr int   kIndentDp   = 14;   // a tree level (as Inventory)
constexpr char  kSortSetting[] = "OutfitListSortOrder"; // the classic list's order: 0 by name, 1 favourites first
using Action = SSNewUIMenus::Action;
using ssoutfits::Group;

using ssoutfits::Row;
using ssoutfits::ListView;
using ssoutfits::kPool;

LLUUID uuidOf(const std::string& s)
{
    LLUUID id;
    if (!id.set(s, false))
        id.setNull();
    return id;
}

std::string fold(const std::string& s) { return utf8str_tolower(s); }

std::string decoOf(const std::string& icon) { return icon.empty() ? std::string("none") : "llimage(" + icon + ")"; }

// A string of the string table, its [KEYS] filled.
std::string tr(const char* name, std::initializer_list<std::pair<const char*, std::string>> args = {})
{
    if (args.size() == 0)
        return LLTrans::getString(name);
    LLStringUtil::format_map_t map;
    for (const auto& a : args)
        map[a.first] = a.second;
    return LLTrans::getString(name, map);
}

// ---- reading the viewer's models ----

const LLUUID myOutfits() { return gInventory.findCategoryUUIDForType(LLFolderType::FT_MY_OUTFITS); }

bool isOutfit(const LLUUID& id)
{
    const LLViewerInventoryCategory* cat = gInventory.getCategory(id);
    return cat && LLOutfitListBase::isOutfitFolder(cat);
}

// The My Outfits tree as nodes, each folder's children sorted as the classic list sorts them (OutfitListSortOrder:
// favourites first, then by name). An unknown folder is fetched once (`fetched`), as the classic list fetches it.
void collectOutfits(std::vector<ssoutfits::Node>& out, std::set<LLUUID>& fetched)
{
    out.clear();
    const LLUUID root = myOutfits();
    if (root.isNull())
        return;
    const bool favFirst = gSavedSettings.controlExists(kSortSetting) && gSavedSettings.getS32(kSortSetting) == 1;
    struct Frame
    {
        LLUUID id;
        int    depth;
    };
    std::vector<Frame> todo{ { root, 0 } };
    while (!todo.empty() && out.size() < 8000)
    {
        const Frame f = todo.back();
        todo.pop_back();
        LLInventoryModel::cat_array_t*  cats  = nullptr;
        LLInventoryModel::item_array_t* items = nullptr;
        gInventory.getDirectDescendentsOf(f.id, cats, items);
        if (!cats)
            continue;
        std::vector<LLViewerInventoryCategory*> kids;
        for (const LLPointer<LLViewerInventoryCategory>& cat : *cats)
            if (cat)
                kids.push_back(cat);
        std::sort(kids.begin(), kids.end(), [favFirst](const LLViewerInventoryCategory* a, const LLViewerInventoryCategory* b)
                  {
                      if (favFirst && a->getIsFavorite() != b->getIsFavorite())
                          return a->getIsFavorite();
                      return LLStringUtil::compareDict(a->getName(), b->getName()) < 0;
                  });
        for (LLViewerInventoryCategory* cat : kids)
        {
            ssoutfits::Node n;
            n.id       = cat->getUUID().asString();
            n.parent   = f.id.asString();
            n.name     = cat->getName();
            n.folded   = fold(n.name);
            n.folder   = !LLOutfitListBase::isOutfitFolder(cat);
            n.favorite = cat->getIsFavorite();
            if (cat->getVersion() == LLViewerInventoryCategory::VERSION_UNKNOWN && fetched.insert(cat->getUUID()).second)
                cat->fetch(); // (a read, as the classic list asks for it)
            const bool folder = n.folder;
            out.push_back(std::move(n));
            if (folder && f.depth + 1 < ssoutfits::kMaxDepth)
                todo.push_back({ cat->getUUID(), f.depth + 1 });
        }
    }
}

// What is worn: body parts and clothing by type and layer, the attachments with their points, and (`temporary`) the
// temporary attachments. Removable as classic takes things off: never a body part, not what RLVa locks.
} // namespace

// A bake channel's name, as Wearing and the layer editor say it (decision 37), by EBakedTextureIndex.
const char* ssLayerChannelName(int baked)
{
    static const char* const kNames[] = { "Head", "Upper", "Lower", "Eyes", "Skirt", "Hair", "Left arm", "Left leg", "Aux 1", "Aux 2", "Aux 3" };
    return baked >= 0 && baked < int(LL_ARRAY_SIZE(kNames)) && baked < int(LLAvatarAppearanceDefines::BAKED_NUM_INDICES) ? kNames[baked] : "";
}

// The texture slot whose color params hold a layer's tint (the classic editor's Color/Tint swatch); -1 none (skin, alpha).
S32 ssLayerTintTe(LLWearableType::EType type)
{
    using namespace LLAvatarAppearanceDefines;
    switch (type)
    {
    case LLWearableType::WT_UNIVERSAL: return TEX_HEAD_UNIVERSAL_TATTOO;
    case LLWearableType::WT_TATTOO: return TEX_HEAD_TATTOO;
    case LLWearableType::WT_SHIRT: return TEX_UPPER_SHIRT;
    case LLWearableType::WT_PANTS: return TEX_LOWER_PANTS;
    case LLWearableType::WT_SHOES: return TEX_LOWER_SHOES;
    case LLWearableType::WT_SOCKS: return TEX_LOWER_SOCKS;
    case LLWearableType::WT_JACKET: return TEX_UPPER_JACKET;
    case LLWearableType::WT_SKIRT: return TEX_SKIRT;
    case LLWearableType::WT_GLOVES: return TEX_UPPER_GLOVES;
    case LLWearableType::WT_UNDERSHIRT: return TEX_UPPER_UNDERSHIRT;
    case LLWearableType::WT_UNDERPANTS: return TEX_LOWER_UNDERPANTS;
    default: return -1;
    }
}

// The worn body (decision 37's first line): the attachments whose faces show the server's bakes, the one showing the
// most named, and the channels they read, in bake order. A read of what is drawn: nothing is asked of the server.
void ssCollectBody(std::string& name, std::vector<std::string>& reads, std::vector<int>* baked)
{
    name.clear();
    reads.clear();
    if (baked)
        baked->clear();
    if (!isAgentAvatarValid())
        return;
    bool read[LLAvatarAppearanceDefines::BAKED_NUM_INDICES] = {};
    size_t most = 0;
    for (auto& point : gAgentAvatarp->mAttachmentPoints)
    {
        LLViewerJointAttachment* attachment = point.second;
        if (!attachment || attachment->getIsHUDAttachment())
            continue;
        for (auto& attached : attachment->mAttachedObjects)
        {
            LLViewerObject* root = attached.get();
            if (!root)
                continue;
            size_t faces = 0;
            std::vector<LLViewerObject*> prims = { root };
            for (LLViewerObject* child : root->getChildren())
                prims.push_back(child);
            for (LLViewerObject* prim : prims)
                for (U8 f = 0; prim && f < prim->getNumTEs(); ++f)
                    if (const LLTextureEntry* te = prim->getTE(f))
                    {
                        const auto baked = LLAvatarAppearanceDefines::LLAvatarAppearanceDictionary::assetIdToBakedTextureIndex(te->getID());
                        if (baked < LLAvatarAppearanceDefines::BAKED_NUM_INDICES)
                        {
                            read[baked] = true;
                            ++faces;
                        }
                    }
            if (faces > most)
            {
                most = faces;
                const LLViewerInventoryItem* item = gInventory.getItem(root->getAttachmentItemID());
                name = item ? item->getName() : LLTrans::getString(attachment->getName());
            }
        }
    }
    for (int b = 0; b < int(LLAvatarAppearanceDefines::BAKED_NUM_INDICES); ++b)
        if (read[b])
        {
            reads.emplace_back(ssLayerChannelName(b));
            if (baked)
                baked->push_back(b);
        }
}

namespace
{

// A layer's row (decision 37): its caption (the channels it paints, or for an alpha what it hides and whether that is
// everything the body shows), its tint, and the texture its thumb shows (only one you may modify, as the editors).
void layerDetail(ssoutfits::Worn& w, LLWearableType::EType type, U32 index, const LLViewerInventoryItem* item,
                 const std::vector<std::string>& bodyReads)
{
    using namespace LLAvatarAppearanceDefines;
    LLViewerWearable* wearable = gAgentWearables.getViewerWearable(type, index);
    w.type    = int(type);
    w.movable = w.removable && LLWearableType::getInstance()->getAssetType(type) == LLAssetType::AT_CLOTHING &&
                gAgentWearables.getWearableCount(type) > 1;
    if (!wearable)
        return;
    w.hidden = wearable->isLocallyHidden();
    const bool alpha = type == LLWearableType::WT_ALPHA;
    LLUUID     ids[BAKED_NUM_INDICES];
    bool       has[BAKED_NUM_INDICES] = {};
    size_t     channels = 0;
    for (const auto& entry : LLAvatarAppearance::getDictionary()->getTextures())
    {
        const LLAvatarAppearanceDictionary::TextureEntry* t = entry.second;
        if (!t || !t->mIsLocalTexture || t->mWearableType != type || t->mBakedTextureIndex >= BAKED_NUM_INDICES || has[t->mBakedTextureIndex])
            continue;
        const LLLocalTextureObject* lto = wearable->getLocalTextureObject(entry.first);
        const LLUUID id = lto ? lto->getID() : LLUUID::null;
        has[t->mBakedTextureIndex] = true;
        ids[t->mBakedTextureIndex] = id.notNull() && id != wearable->getDefaultTextureImageID(entry.first) ? id : LLUUID::null;
        ++channels;
    }
    std::vector<std::string> paints, all, part;
    LLUUID pic;
    for (int b = 0; b < int(BAKED_NUM_INDICES); ++b)
    {
        if (ids[b].isNull())
            continue;
        if (pic.isNull())
            pic = ids[b];
        paints.emplace_back(ssLayerChannelName(b));
        (ids[b] == IMG_INVISIBLE ? all : part).emplace_back(ssLayerChannelName(b));
    }
    if (alpha)
    {
        w.sub  = ssoutfits::alphaSub(all, part);
        w.warn = ssoutfits::alphaWarns(all, bodyReads);
    }
    else
        w.sub = ssoutfits::layerSub(LLWearableType::getInstance()->getTypeLabel(type), paints, channels);
    if (const S32 tintTe = ssLayerTintTe(type); tintTe >= 0)
    {
        const LLColor4 c = wearable->getClothesColor(tintTe);
        w.tint = llformat("#%02X%02X%02X", int(llclamp(c.mV[VRED], 0.f, 1.f) * 255.f + 0.5f), int(llclamp(c.mV[VGREEN], 0.f, 1.f) * 255.f + 0.5f),
                          int(llclamp(c.mV[VBLUE], 0.f, 1.f) * 255.f + 0.5f));
    }
    if (pic.notNull() && pic != IMG_INVISIBLE && item && item->getPermissions().allowModifyBy(gAgent.getID()))
        w.pic = pic.asString();
}

// What is worn. `layers` (Appearance's Wearing, decision 37): the skin and what paints over it go in the layer stack,
// in bake order, each with its caption, tint and thumb (`bodyReads`: the channels the worn body shows, for the alpha
// warning); otherwise clothing and body parts as classic groups them.
void collectWorn(std::vector<ssoutfits::Worn>& out, bool temporary, bool layers = false, const std::vector<std::string>& bodyReads = {})
{
    out.clear();
    LLWearableType* types = LLWearableType::getInstance();
    const bool      rlv   = rlv_handler_t::isEnabled();
    for (S32 t = LLWearableType::WT_SHAPE; t < LLWearableType::WT_COUNT; ++t)
    {
        const auto type = LLWearableType::EType(t);
        const bool body = types->getAssetType(type) == LLAssetType::AT_BODYPART;
        const int  rank = layers ? ssoutfits::layerRank(types->getTypeName(type)) : -1;
        const U32  n    = gAgentWearables.getWearableCount(type);
        for (U32 i = 0; i < n; ++i)
        {
            const LLUUID item_id = gAgentWearables.getWearableItemID(type, i);
            if (item_id.isNull())
                continue;
            const LLViewerInventoryItem* item = gInventory.getItem(item_id);
            ssoutfits::Worn w;
            w.id        = item_id.asString();
            w.name      = item ? item->getName() : types->getTypeLabel(type);
            w.folded    = fold(w.name);
            w.group     = rank >= 0 ? Group::Layers : body ? Group::BodyParts : Group::Clothing;
            w.order     = rank >= 0 ? rank * 100 + int(i) : t * 100 + int(i);
            w.where     = types->getTypeLabel(type);
            w.removable = !body && (!rlv || rlvPredCanRemoveItem(item_id));
            w.icon      = item ? LLInventoryIcon::getIconName(item->getType(), item->getInventoryType(), item->getFlags()) : std::string();
            if (rank >= 0)
                layerDetail(w, type, i, item, bodyReads);
            out.push_back(std::move(w));
        }
    }
    if (!isAgentAvatarValid())
        return;
    for (auto& point : gAgentAvatarp->mAttachmentPoints)
    {
        LLViewerJointAttachment* attachment = point.second;
        if (!attachment)
            continue;
        const std::string where = LLTrans::getString(attachment->getName());
        for (auto& attached : attachment->mAttachedObjects)
        {
            LLViewerObject* object = attached.get();
            if (!object)
                continue;
            ssoutfits::Worn w;
            w.where = where;
            w.icon  = LLInventoryIcon::getIconName(LLAssetType::AT_OBJECT, LLInventoryType::IT_OBJECT);
            if (object->isTempAttachment())
            {
                if (!temporary)
                    continue;
                w.id        = object->getID().asString();
                w.name      = where; // (no inventory item: its point names it)
                w.group     = Group::Temporary;
                w.removable = !rlv;
            }
            else
            {
                const LLUUID item_id = object->getAttachmentItemID();
                const LLViewerInventoryItem* item = gInventory.getItem(item_id);
                w.id        = item_id.asString();
                w.name      = item ? item->getName() : where;
                w.group     = Group::Attachments;
                w.removable = !rlv || rlvPredCanRemoveItem(item_id);
            }
            w.folded  = fold(w.name);
            w.sortKey = fold(w.where) + '\x1f' + w.folded;
            out.push_back(std::move(w));
        }
    }
}

// A signature of what is worn: the lists rebuild when it changes.
std::string wornSignature(const std::vector<ssoutfits::Worn>& worn)
{
    std::string s;
    for (const ssoutfits::Worn& w : worn)
        s += w.id + w.name + (w.removable ? "+" : "-") + w.sub + w.tint + w.pic + (w.warn ? "!" : "") + (w.hidden ? "h" : "") + (w.movable ? "m" : "");
    return s;
}

// ---- the classic actions (the calls the classic panels make) ----

// One click on an outfit: it is worn in place of what is worn (classic "Replace current outfit", the outfit
// gallery's click). Not while an outfit change is under way, nor where the classic rule refuses it (RLVa's folder
// lock, nothing wearable in it); an outfit whose contents are not loaded yet goes to the same call, which loads it
// first (getCanReplaceCOF only sees what is loaded). Never queued again after a refusal: the manager says so.
void wearOutfit(const LLUUID& id)
{
    if (id.isNull() || !isOutfit(id) || gAgentWearables.isCOFChangeInProgress())
        return;
    if (RlvActions::isRlvEnabled() && RlvFolderLocks::instance().isLockedFolder(id, RLV_LOCK_ADD))
        return;
    if (!gInventory.isCategoryComplete(id) || LLAppearanceMgr::instance().getCanReplaceCOF(id))
        LLAppearanceMgr::instance().replaceCurrentOutfit(id);
}

// Save changes (classic Save): what is worn into the worn outfit. Tested again at the click (the button's state
// is a frame old; updateBaseOutfit locks the outfit before it looks for the base).
void saveChanges(const LLUUID& folder)
{
    LLAppearanceMgr& mgr = LLAppearanceMgr::instance();
    if (mgr.isOutfitLocked() || !mgr.isOutfitDirty() || mgr.getBaseOutfitUUID().isNull())
        return;
    if (!mgr.updateBaseOutfit())
        LLFloaterSaveOutfitAs::show(folder); // (classic: when the save cannot go into the base outfit, ask for a name)
}

void saveAsNew(const LLUUID& folder)
{
    if (!LLAppearanceMgr::instance().isOutfitLocked())
        LLFloaterSaveOutfitAs::show(folder);
}

// The folder a new folder or "Save as new…" goes into: the selected folder, the selected outfit's folder, else
// the worn outfit's, else My Outfits (LLOutfitListBase::getCurrentFolderID's rule).
LLUUID folderFor(const LLUUID& selected)
{
    if (LLOutfitListBase::isTreeFolder(selected))
        return selected;
    for (const LLUUID& outfit : { selected, LLAppearanceMgr::instance().getBaseOutfitUUID() })
        if (const LLViewerInventoryCategory* cat = outfit.notNull() ? gInventory.getCategory(outfit) : nullptr)
            if (LLOutfitListBase::isTreeFolder(cat->getParentUUID()))
                return cat->getParentUUID();
    return myOutfits();
}

void takeOff(const ssoutfits::Worn& w)
{
    if (!w.removable)
        return;
    if (w.group == Group::Temporary)
    {
        // (not in the inventory: LLPanelWearing::onRemoveAttachment's detach of the object itself)
        if (LLViewerObject* object = gObjectList.findObject(uuidOf(w.id)))
        {
            LLSelectMgr::getInstance()->deselectAll();
            LLSelectMgr::getInstance()->selectObjectAndFamily(object);
            LLSelectMgr::getInstance()->sendDetach();
        }
        return;
    }
    if (w.group != Group::BodyParts)
        LLAppearanceMgr::instance().removeItemsFromAvatar(uuid_vec_t{ uuidOf(w.id) });
}

void editWorn(const ssoutfits::Worn& w)
{
    const LLUUID id = uuidOf(w.id);
    if (w.group == Group::Temporary)
    {
        if (LLViewerObject* object = gObjectList.findObject(id)) // (LLPanelWearing::onEditAttachment)
        {
            LLSelectMgr::getInstance()->deselectAll();
            LLSelectMgr::getInstance()->selectObjectAndFamily(object);
            handle_object_edit();
        }
        return;
    }
    if (w.group == Group::Attachments)
        handle_item_edit(id);
    else
        LLAgentWearables::editWearable(id); // (the classic appearance editor, for shape, skin and clothing)
}

LLWearableType::EType wornType(const ssoutfits::Worn& w)
{
    const LLViewerInventoryItem* item = gInventory.getItem(uuidOf(w.id));
    return item && item->isWearableType() ? item->getWearableType() : LLWearableType::WT_NONE;
}

// "New ›" for every wearable type (classic COF gear: New clothes, New body parts).
std::vector<Action> createMenu()
{
    Action clothes, body;
    clothes.label = "New clothes";
    body.label    = "New body parts";
    LLWearableType* types = LLWearableType::getInstance();
    for (S32 t = LLWearableType::WT_SHAPE; t < LLWearableType::WT_COUNT; ++t)
    {
        const auto type = LLWearableType::EType(t);
        Action     a;
        a.label = types->getTypeLabel(type);
        a.run   = [type]() { LLAgentWearables::createWearable(type, true); };
        (types->getAssetType(type) == LLAssetType::AT_BODYPART ? body : clothes).sub.push_back(std::move(a));
    }
    return { std::move(clothes), std::move(body) };
}

Action menuRow(const std::string& label, std::function<void()> run, bool off = false)
{
    Action a;
    a.label = label;
    a.run   = std::move(run);
    a.off   = off;
    return a;
}

// The classic outfit menu (menu_outfit_tab.xml), its entries that apply to an outfit here, harm last (rule 8.4).
std::vector<Action> outfitMenu(const LLUUID& id, const std::function<void()>& openEditor)
{
    LLAppearanceMgr&          mgr = LLAppearanceMgr::instance();
    const LLViewerInventoryCategory* cat = gInventory.getCategory(id);
    if (!cat)
        return {};
    const bool locked = mgr.isOutfitLocked();
    std::vector<Action> rows;
    rows.push_back(menuRow("Replace current outfit", [id]() { wearOutfit(id); },
                        gAgentWearables.isCOFChangeInProgress() || (gInventory.isCategoryComplete(id) && !mgr.getCanReplaceCOF(id))));
    rows.push_back(menuRow("Add outfit items", [id]() { LLAppearanceMgr::instance().addCategoryToCurrentOutfit(id); }, !LLAppearanceMgr::getCanAddToCOF(id)));
    rows.push_back(menuRow("Take off outfit items", [id]() { LLAppearanceMgr::instance().takeOffOutfit(id); }, !LLAppearanceMgr::getCanRemoveFromCOF(id)));
    if (openEditor && mgr.getBaseOutfitUUID() == id) // (classic shows it for the worn outfit only)
    {
        Action edit  = menuRow("Edit outfit", openEditor);
        edit.lineAbove = true;
        rows.push_back(std::move(edit));
    }
    Action save = menuRow("Save to this outfit", [id]() { LLOutfitListBase::confirmSaveToOutfit(id); }, locked);
    save.lineAbove = !openEditor || mgr.getBaseOutfitUUID() != id;
    rows.push_back(std::move(save));
    rows.push_back(menuRow(cat->getIsFavorite() ? "Remove from favorites" : "Add to favorites", [id]() { toggle_favorite(id); }));
    rows.push_back(menuRow("Image…", [id]() { LLFloaterReg::showInstance("change_item_thumbnail", LLSD(id)); }));
    rows.push_back(menuRow("Rename outfit", [id]() { LLAppearanceMgr::instance().renameOutfit(id); }, !get_is_category_renameable(&gInventory, id)));
    if (mgr.getCanRemoveOutfit(id)) // (absent for the worn outfit, as classic hides it, rule 2.10)
    {
        Action del   = menuRow("Delete outfit", [id]() { LLOutfitListBase::confirmRemoveOutfit(id); });
        del.lineAbove = true;
        del.bad       = true;
        rows.push_back(std::move(del));
    }
    return rows;
}

// The classic folder menu (menu_outfit_folder.xml).
std::vector<Action> folderMenu(const LLUUID& id)
{
    const LLViewerInventoryCategory* cat = gInventory.getCategory(id);
    if (!cat || !LLOutfitListBase::isTreeFolder(id))
        return {};
    std::vector<Action> rows;
    rows.push_back(menuRow("New folder…", [id]() { LLOutfitListBase::createFolderIn(id); }));
    rows.push_back(menuRow("Save current outfit here…", [id]() { saveAsNew(id); }, LLAppearanceMgr::instance().isOutfitLocked()));
    rows.push_back(menuRow(cat->getIsFavorite() ? "Remove from favorites" : "Add to favorites", [id]() { toggle_favorite(id); }));
    rows.push_back(menuRow("Rename folder", [id]() { LLOutfitListBase::renameFolder(id); }, !get_is_category_renameable(&gInventory, id)));
    if (get_is_category_removable(&gInventory, id))
    {
        Action del   = menuRow("Delete folder", [id]() { LLOutfitListBase::removeFolder(id); });
        del.lineAbove = true;
        del.bad       = true;
        rows.push_back(std::move(del));
    }
    return rows;
}

// A worn thing's menu (classic menu_cof_clothing / body_part / attachment and menu_wearing_tab): what it is for,
// then the way it goes, last. `replace`: show the wearables that could replace it (Edit outfit's add list).
std::vector<Action> wornMenu(const ssoutfits::Worn& w, const std::function<void(LLWearableType::EType)>& replace)
{
    std::vector<Action> rows;
    const LLUUID id   = uuidOf(w.id);
    const auto   type = wornType(w);
    if (w.group == Group::Attachments)
        rows.push_back(menuRow("Touch", [id]() { handle_attachment_touch(id); }, !enable_attachment_touch(id)));
    rows.push_back(menuRow("Edit", [w]() { editWorn(w); }));
    if ((w.group == Group::Clothing || w.group == Group::BodyParts || w.group == Group::Layers) && type != LLWearableType::WT_NONE)
    {
        if (replace)
            rows.push_back(menuRow("Replace", [replace, type]() { replace(type); }));
        rows.push_back(menuRow("Create new", [type]() { LLAgentWearables::createWearable(type, true); }));
    }
    if (w.group == Group::Clothing || (w.group == Group::Layers && w.removable))
    {
        rows.push_back(menuRow("Move closer to the body", [id]() { LLAppearanceMgr::instance().moveWearable(gInventory.getItem(id), true); },
                            !gAgentWearables.canMoveWearable(id, true)));
        rows.push_back(menuRow("Move further from the body", [id]() { LLAppearanceMgr::instance().moveWearable(gInventory.getItem(id), false); },
                            !gAgentWearables.canMoveWearable(id, false)));
    }
    if (w.group != Group::Temporary)
        rows.push_back(menuRow("Show original", [id]() { show_item_original(id); }));
    if (const char* word = ssoutfits::actionWord(w); *word)
    {
        Action off   = menuRow(word, [w]() { takeOff(w); });
        off.lineAbove = true;
        rows.push_back(std::move(off));
    }
    return rows;
}

// The tree's lines as rows: folders with their twist and icon, outfits with the worn outfit's word. `browse`: a click
// on an outfit opens it (Edit outfit's Selected outfit) rather than wearing it (the chooser), and its tip says so.
void treeRows(ListView& list, const std::vector<ssoutfits::Node>& nodes, const std::set<std::string>& closed, const std::string& filter,
              const LLUUID& base, bool dirty, bool browse = false)
{
    std::set<std::string> open;
    for (const ssoutfits::Node& n : nodes)
        if (n.folder && !closed.count(n.id))
            open.insert(n.id);
    const std::string baseId = base.asString();
    list.all.clear();
    for (const ssoutfits::Line& l : ssoutfits::lines(nodes, myOutfits().asString(), open, fold(filter)))
    {
        const ssoutfits::Node& n = nodes[l.node];
        Row r;
        r.id     = n.id;
        r.label  = n.name;
        r.tree   = true;
        r.indent = l.depth * kIndentDp;
        r.twist  = n.folder ? (l.open ? "open" : "closed") : "";
        r.deco   = decoOf(LLViewerFolderType::lookupIconName(n.folder ? LLFolderType::FT_NONE : LLFolderType::FT_OUTFIT, n.folder && l.open));
        r.word   = ssoutfits::wornWord(!n.folder && n.id == baseId, dirty);
        if (!n.folder)
            r.tip = browse ? tr("NewUIOutfitBrowseTip", { { "[OUTFIT]", n.name } })
                           : "Click to wear " + n.name + " in place of what you wear";
        list.all.push_back(std::move(r));
    }
}

// What is worn as rows: each group's line, then its things with their caption and controls.
// `folded` (Appearance's Wearing): the groups shown by their line only; a group's line is then named "g<group>", for
// its click to fold or unfold it. A layer (decision 37) shows its caption, tint and thumb; its control is Edit, or Take
// off on the alpha warning.
void wornRows(ListView& list, const std::vector<ssoutfits::Worn>& worn, const std::string& filter, bool withEdit,
              const std::set<Group>* folded = nullptr)
{
    list.all.clear();
    for (const ssoutfits::WornLine& l : ssoutfits::wornLines(worn, fold(filter), true, folded))
    {
        Row r;
        if (l.header)
        {
            r.header = true;
            r.open   = l.open;
            r.label  = ssoutfits::groupLabel(l.group);
            r.word   = *ssoutfits::groupNote(l.group) ? ssoutfits::groupNote(l.group) : std::to_string(l.count);
            if (folded)
            {
                r.id  = "g" + std::to_string(int(l.group));
                r.tip = l.open ? "Click to fold" : "Click to show";
            }
            list.all.push_back(std::move(r));
            continue;
        }
        const ssoutfits::Worn& w = worn[l.item];
        r.id    = w.id;
        r.label = w.name;
        r.meta  = w.where;
        r.act1  = ssoutfits::actionWord(w);
        r.act2  = withEdit ? "Edit" : "";
        if (withEdit && w.group == Group::Clothing)
        {
            const LLUUID item = uuidOf(w.id);
            r.layers  = true;
            r.closer  = gAgentWearables.canMoveWearable(item, true);
            r.further = gAgentWearables.canMoveWearable(item, false);
        }
        r.deco  = decoOf(w.icon);
        r.tip   = w.group == Group::Attachments || w.group == Group::Temporary ? "Worn on " + w.where : "Worn as " + w.where;
        if (l.tall)
        {
            r.tall = true;
            r.meta.clear();
            r.sub    = ssoutfits::layerCaption(w);
            r.tint   = w.tint.empty() ? std::string("transparent") : w.tint;
            r.warn   = w.warn && !w.hidden;
            r.hidden = w.hidden;
            r.grip   = w.movable;
            r.act1 = r.warn && w.removable ? "Take off" : "Edit";
            r.tip  = w.name + "\n" + w.sub;
        }
        list.all.push_back(std::move(r));
    }
}

const ssoutfits::Worn* wornOf(const std::vector<ssoutfits::Worn>& worn, const std::string& id)
{
    for (const ssoutfits::Worn& w : worn)
        if (w.id == id)
            return &w;
    return nullptr;
}

const ssoutfits::Node* nodeOf(const std::vector<ssoutfits::Node>& nodes, const std::string& id)
{
    for (const ssoutfits::Node& n : nodes)
        if (n.id == id)
            return &n;
    return nullptr;
}

// The inventory's own Wear and Add of one item (LLWearableBridge::wearOnAvatar / wearAddOnAvatar): Edit outfit's add
// list and its Selected outfit. Tested again at the click; never retried after a refusal (the manager says so).
void wearItem(const LLUUID& item_id, bool replace)
{
    if (item_id.isNull() || !get_can_item_be_worn(item_id))
        return;
    const auto retained = LLAppearanceMgr::instance().tryWearItemOnAvatar(item_id, true, replace);
    inventory_operation_admitted(retained);
}

// ---- Edit outfit's opened outfit (its Selected outfit section) ----

// One piece of the outfit opened in Edit outfit: its row's description (`thing.id` the outfit's entry: a link, or an
// item kept in the outfit's folder), the item it is (a link's target), and its state now.
struct Piece
{
    ssoutfits::Worn thing;
    LLUUID          target;
    bool            link = false, worn = false, wearable = false;
};

// The pieces of outfit `id` as the classic outfit list reads them (LLWearableItemsList::updateList: LLFindOutfitItems
// over the folder and any folder in it, not the Trash; an unresolved link has no type and is not shown, as there). A
// read only: nothing in the outfit or the Current Outfit folder is touched, and the folder's fetch is the tree's
// (collectOutfits asks once for an outfit whose contents are unknown). Worn: what is worn now (`worn`, by item id).
void collectPieces(const LLUUID& id, const std::vector<ssoutfits::Worn>& worn, std::vector<Piece>& out)
{
    out.clear();
    if (id.isNull())
        return;
    LLInventoryModel::cat_array_t  cats;
    LLInventoryModel::item_array_t items;
    LLFindOutfitItems              outfitItems;
    gInventory.collectDescendentsIf(id, cats, items, LLInventoryModel::EXCLUDE_TRASH, outfitItems);
    std::vector<const LLViewerInventoryItem*> sorted;
    for (const LLPointer<LLViewerInventoryItem>& it : items)
        if (it)
            sorted.push_back(it.get());
    std::stable_sort(sorted.begin(), sorted.end(), [](const LLViewerInventoryItem* a, const LLViewerInventoryItem* b)
                     { return LLStringUtil::compareDict(a->getName(), b->getName()) < 0; });
    LLWearableType* types = LLWearableType::getInstance();
    const bool      rlv   = rlv_handler_t::isEnabled();
    int             at    = 0;
    for (const LLViewerInventoryItem* i : sorted)
    {
        const LLViewerInventoryItem* t = i->getIsLinkType() ? i->getLinkedItem() : i;
        if (!t)
            continue;
        Piece p;
        p.link   = i->getIsLinkType();
        p.target = t->getUUID();
        ssoutfits::Worn& w = p.thing;
        w.id     = i->getUUID().asString();
        w.name   = t->getName();
        w.folded = fold(w.name);
        w.icon   = LLInventoryIcon::getIconName(t->getType(), t->getInventoryType(), t->getFlags());
        const ssoutfits::Worn* now = wornOf(worn, p.target.asString());
        p.worn = now != nullptr;
        switch (t->getType())
        {
            case LLAssetType::AT_OBJECT:
                w.group   = Group::Attachments;
                w.where   = now ? now->where : std::string("Object");
                w.sortKey = w.folded;
                break;
            case LLAssetType::AT_GESTURE:
                w.group = Group::Gestures;
                w.order = at;
                break;
            default:
            {
                const LLWearableType::EType type = t->getWearableType();
                w.group = t->getType() == LLAssetType::AT_BODYPART ? Group::BodyParts : Group::Clothing;
                w.order = int(type) * 100000 + at;
                w.where = types->getTypeLabel(type);
                break;
            }
        }
        w.removable = w.group != Group::BodyParts && w.group != Group::Gestures && (!rlv || rlvPredCanRemoveItem(p.target));
        p.wearable  = w.group != Group::Gestures && !p.worn && get_can_item_be_worn(p.target);
        ++at;
        out.push_back(std::move(p));
    }
}

// A signature of the opened outfit's pieces and their state: its rows rebuild when it changes.
std::string pieceSignature(const std::vector<Piece>& pieces)
{
    std::string s;
    for (const Piece& p : pieces)
        s += p.thing.id + p.thing.name + p.thing.where + (p.worn ? "w" : "-") + (p.wearable ? "+" : "-") + (p.thing.removable ? "r" : "-");
    return s;
}

// ---- what both windows share ----

class OutfitPanel : public SSNewUIWindow
{
protected:
    // the worn outfit and its state, polled (the outfit observer's signals have no disconnect: a window's callback
    // would outlive it)
    LLUUID      mBase;
    std::string mBaseName;
    bool        mDirty = false, mLocked = false;
    std::vector<ssoutfits::Node> mNodes;
    std::vector<ssoutfits::Worn> mWorn;
    std::string                  mWornSig;
    bool                         mLayers = false;  // Appearance's Wearing: the layer stack (decision 37)
    std::vector<std::string>     mBodyReads;       // the channels the worn body shows (the alpha warning)
    std::set<std::string>        mClosed;  // folders the person closed (a new one shows open)
    std::set<LLUUID>             mFetched; // folders asked for once
    F64 mStateNext = 0, mTreeNext = 0, mWornNext = 0;
    ssoutfits::Save mSave;

    // The worn outfit's state now; true when it changed.
    bool pollState()
    {
        LLAppearanceMgr& mgr = LLAppearanceMgr::instance();
        const LLUUID base = mgr.getBaseOutfitUUID();
        std::string  name;
        if (base.notNull())
            mgr.getBaseOutfitName(name);
        const bool dirty = mgr.isOutfitDirty(), locked = mgr.isOutfitLocked() || gAgentWearables.isCOFChangeInProgress();
        if (base == mBase && name == mBaseName && dirty == mDirty && locked == mLocked)
            return false;
        mBase     = base;
        mBaseName = name;
        mDirty    = dirty;
        mLocked   = locked;
        mSave     = ssoutfits::saveState(base.notNull(), dirty, locked, name);
        return true;
    }
    // What is worn now; true when it changed.
    bool pollWorn(bool temporary)
    {
        std::vector<ssoutfits::Worn> worn;
        collectWorn(worn, temporary, mLayers, mBodyReads);
        std::string sig = wornSignature(worn);
        if (sig == mWornSig)
            return false;
        mWorn.swap(worn);
        mWornSig.swap(sig);
        return true;
    }
    float heightOf(const char* id, float fallback) const
    {
        Rml::Element* e = doc ? doc->GetElementById(id) : nullptr;
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        if (!e || !c || c->GetDensityIndependentPixelRatio() <= 0.f)
            return fallback;
        const float h = e->GetClientHeight() / c->GetDensityIndependentPixelRatio();
        return h > 0.f ? h : fallback;
    }
    // Where a menu opens (dp from the window's top left): at the pointer, or (the keyboard: its first row hot) at the
    // selected row of the list `id`.
    // True when the keys opened it.
    bool menuPlace(const Rml::Event* e, const char* id, const ListView& list, float& left, float& top) const
    {
        Rml::Context* c = doc ? doc->GetContext() : nullptr;
        const float   d = c ? c->GetDensityIndependentPixelRatio() : 1.f;
        const float   x0 = doc ? doc->GetAbsoluteLeft() : 0.f, y0 = doc ? doc->GetAbsoluteTop() : 0.f;
        left = 40.f;
        top  = 120.f;
        if (e && d > 0.f)
        {
            left = (e->GetParameter<float>("mouse_x", 0.f) - x0) / d;
            top  = std::max(0.f, (e->GetParameter<float>("mouse_y", 0.f) - y0) / d);
            return false;
        }
        Rml::Element* l = doc ? doc->GetElementById(id) : nullptr;
        if (!l || d <= 0.f)
            return e == nullptr;
        float off = 0.f;
        const int at = list.indexOf(list.selected);
        for (int i = list.scroll.first; i < at && i < int(list.all.size()); ++i)
            off += ssoutfits::lineHeight(list.all[size_t(i)]);
        left = (l->GetAbsoluteLeft() - x0) / d + 40.f;
        top  = (l->GetAbsoluteTop() - y0) / d + off + 11.f;
        return true;
    }
    // The window's menu (decision 26) with the classic-built rows, where menuPlace put it.
    void openActions(std::vector<Action> rows, float left, float top, bool byKeys)
    {
        mSectionMenu = -1;
        showMenu(SSNewUIMenus::rowsOf(std::move(rows)), left, top, {}, ssparts::kMenuWidthDp, byKeys);
    }
    int mSectionMenu = -1; // Edit outfit: the section whose More opened the menu (its More toggles it)
    static bool onRowPart(const Rml::Event& e)
    {
        for (Rml::Element* t = e.GetTargetElement(); t; t = t->GetParentNode())
            if (t->IsClassSet("vrow"))
                return true;
        return false;
    }
    // The list's empty space: New folder, group by prefix, sort, expand / collapse (classic gear and sort menus).
    std::vector<Action> treeMenu(const LLUUID& selected)
    {
        std::vector<Action> rows;
        const LLUUID into = folderFor(selected);
        rows.push_back(menuRow("New folder…", [into]() { LLOutfitListBase::createFolderIn(into); }));
        rows.push_back(menuRow("Group outfits into folders by prefix…", []() { LLOutfitListBase::groupOutfitsByPrefix(); }));
        Action fav = menuRow("Sort favorites to top", [this]()
                          {
                              if (gSavedSettings.controlExists(kSortSetting))
                                  gSavedSettings.setS32(kSortSetting, gSavedSettings.getS32(kSortSetting) ? 0 : 1);
                              mTreeNext = 0;
                          });
        fav.check     = true;
        fav.on        = gSavedSettings.controlExists(kSortSetting) && gSavedSettings.getS32(kSortSetting) == 1;
        fav.lineAbove = true;
        rows.push_back(std::move(fav));
        Action expand = menuRow("Expand all folders", [this]() { mClosed.clear(); mTreeNext = 0; });
        expand.lineAbove = true;
        rows.push_back(std::move(expand));
        rows.push_back(menuRow("Collapse all folders", [this]()
                            {
                                for (const ssoutfits::Node& n : mNodes)
                                    if (n.folder)
                                        mClosed.insert(n.id);
                                mTreeNext = 0;
                            }));
        return rows;
    }
    // A click on a tree row's twist or folder: fold it; on an outfit: chooseOutfit (the chooser wears it, Edit outfit
    // opens it in its Selected outfit section).
    void pickTree(const std::string& id)
    {
        const ssoutfits::Node* n = nodeOf(mNodes, id);
        if (!n)
            return;
        if (n->folder)
        {
            if (!mClosed.erase(id))
                mClosed.insert(id);
            mTreeNext = 0;
        }
        else
            chooseOutfit(uuidOf(id));
    }
    virtual void chooseOutfit(const LLUUID& id) { wearOutfit(id); }
    std::vector<Action> treeRowMenu(const std::string& id, const std::function<void()>& openEditor)
    {
        const ssoutfits::Node* n = nodeOf(mNodes, id);
        if (!n)
            return {};
        return n->folder ? folderMenu(uuidOf(id)) : outfitMenu(uuidOf(id), openEditor);
    }

public:
    void onClosed() override
    {
        closeMenu();
        mFetched.clear();
    }
};

// ---- Appearance, the outfit chooser ----

enum ChooserView
{
    OutfitsView,
    WearingView,
    ChooserViews
};
const char* const kChooserHints[ChooserViews] = { "Search outfits", "Search what you wear" };

class OutfitsWindow final : public OutfitPanel
{
public:
    OutfitsWindow()
    {
        mV.filterHint = kChooserHints[mV.view];
        mLayers       = true;
    }
    ~OutfitsWindow() override { forgetThumbs(); }
    void onClosed() override
    {
        OutfitPanel::onClosed();
        forgetThumbs();
        mHidden.clear(); // (a layer hidden in your own view shows again when Appearance closes)
        applyPeek(false);
        mMove = {};
    }

    // A layer's grip (stage 1b): dragged up or down among the layers of its own type, one row a layer.
    bool wantsDrag(Rml::Element* hover) override
    {
        for (Rml::Element* e = hover; e; e = e->GetParentNode())
            if (e->IsClassSet("grp"))
            {
                if (!e->IsClassSet("on") || mV.view != WearingView || !mV.filter.empty() || mMove.item.notNull())
                    return false;
                mDragId    = e->GetAttribute<Rml::String>("rid", "");
                mDragLines = ssoutfits::wornLines(mWorn, std::string(), true, &mFolded);
                mDragFrom = mDragTo = mDragLines.size();
                for (size_t i = 0; i < mDragLines.size(); ++i)
                    if (!mDragLines[i].header && mWorn[mDragLines[i].item].id == mDragId)
                        mDragFrom = mDragTo = i;
                if (mDragFrom >= mDragLines.size())
                {
                    mDragId.clear();
                    return false;
                }
                markDrag();
                return true;
            }
        return false;
    }
    void dragMove(S32, S32 dy) override
    {
        if (mDragId.empty())
            return;
        const int    rows = int(std::lround(-float(dy) / ssoutfits::kLayerDp)); // (UI units, y up: down is a later row)
        const size_t to   = ssoutfits::dragTarget(mDragLines, mWorn, mDragFrom, rows);
        if (to != mDragTo)
        {
            mDragTo = to;
            markDrag();
        }
    }
    void dragEnd() override
    {
        if (mDragId.empty())
            return;
        if (mDragTo != mDragFrom)
        {
            // up the stack is later in the bake: further from the body; one moveWearable step at a time
            mMove.item     = uuidOf(mDragId);
            mMove.closer   = mDragTo > mDragFrom;
            mMove.steps    = int(mDragTo > mDragFrom ? mDragTo - mDragFrom : mDragFrom - mDragTo);
            mMove.issuedAt = -1;
        }
        mDragId.clear();
        markDrag();
    }
    const char* rml() const override { return SSNewUIWindowDocs::kOutfitsRml; }
    const char* model() const override { return "outfits"; }
    const char* openField() const override { return "ofind"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssoutfits::bind(m, mV, mEvents.dispatcher());
    }

    // ---- the document's one event (an event table, ssparts::Events), ofev('name', ...) ----
    // Rows are named by the id they showed (the second argument, r.id), never by their slot: the list may have moved since.
    void addEvents()
    {
        mEvents.on("setView", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (a.size())
                setView(a.num(0));
        });
        mEvents.on("scroll", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (!a.size())
                return;
            closeMenu();
            mV.list.scroll.first += a.real(0) > 0 ? 3 : -3;
            fill();
        });
        mEvents.on("press", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const std::string id = a.str(1);
            if (mV.view == WearingView && id.size() > 1 && id[0] == 'g' && buttonOf(e) == 0)
            {
                // a group's line: folds or shows its things (Body parts and Attachments start folded)
                const Group g = Group(std::atoi(id.c_str() + 1));
                if (!mFolded.erase(g))
                    mFolded.insert(g);
                mRebuild = true;
                return;
            }
            if (id.empty() || mV.list.indexOf(id) < 0)
                return; // (a group's line)
            leaveField();
            select(id);
            if (buttonOf(e) == 1)
                openRowMenu(&e);
            else
                closeMenu();
        });
        mEvents.on("pick", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            // A click (a press and its release on the row): an outfit is worn, a folder folds. Selecting never wears.
            const std::string id = a.str(1);
            if (id.empty() || buttonOf(e) != 0 || mV.view != OutfitsView)
                return;
            pickTree(id);
        });
        mEvents.on("act", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation(); // (not the row's click too)
            const std::string id = a.str(1);
            if (mV.view != WearingView)
                return;
            if (const ssoutfits::Worn* w = wornOf(mWorn, id))
            {
                if (w->group == Group::Layers && !(w->warn && w->removable))
                    editWorn(*w); // (a layer's control is Edit; the alpha warning's is Take off)
                else
                    takeOff(*w);
            }
            mWornNext = 0;
        });
        mEvents.on("eye", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            // hides the layer in your own view only (nothing saved or sent), or shows it again
            e.StopPropagation();
            const LLUUID item = uuidOf(a.str(1));
            if (item.isNull())
                return;
            if (!mHidden.erase(item))
                mHidden.insert(item);
            applyPeek(true);
            mWornNext = 0;
        });
        mEvents.on("rebake", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            handle_rebake_textures(); // (World > Rebake: asks again even for an outfit version asked for already)
            mBakeNext = 0;
        });
        mEvents.on("listDown", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            if (buttonOf(e) != 1 || onRowPart(e) || mV.view != OutfitsView)
                return;
            float      left = 0.f, top = 0.f;
            const bool keys = menuPlace(&e, "olist", mV.list, left, top);
            openActions(treeMenu(uuidOf(mV.list.selected)), left, top, keys);
        });
        mEvents.on("openEditor", [](Rml::Event&, const ssparts::EvArgs&)
        {
            openEditor();
        });
        mEvents.on("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            saveChanges(folderFor(uuidOf(mSel[OutfitsView])));
            mStateNext = 0;
        });
        mEvents.on("saveAsNew", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            saveAsNew(folderFor(uuidOf(mSel[OutfitsView])));
        });
    }

    bool sync(F64 now) override
    {
        const float height = heightOf("olist", 360.f);
        bool again = height != mV.list.heightDp || mV.filter != mLastFilter;
        if (mV.filter != mLastFilter)
        {
            // (a search starts with nothing chosen: Enter in it chooses the first match before anything is worn)
            mLastFilter         = mV.filter;
            mV.list.scroll.first = 0;
            mV.list.selected.clear();
            mSel[mV.view].clear();
            mRebuild            = true;
        }
        if (now >= mStateNext)
        {
            mStateNext = now + 0.25;
            if (pollState())
            {
                footer();
                mRebuild = true; // (the worn outfit's word)
            }
        }
        if (mV.view == OutfitsView && now >= mTreeNext)
        {
            mTreeNext = now + 1.0;
            collectOutfits(mNodes, mFetched);
            mRebuild = true;
        }
        if (mV.view == WearingView && now >= mWornNext)
        {
            mWornNext = now + 0.5;
            if (now >= mBodyNext)
            {
                mBodyNext = now + 1.0; // (a body's own HUD may switch the channels it reads at any time)
                pollBody();
            }
            if (!mHidden.empty() || mPeeking)
                applyPeek(false); // (a saved or re-worn layer is a new wearable: hide it again)
            if (pollWorn(false))
                mRebuild = true;
            if (thumbs())
                mRebuild = true;
        }
        if (mMove.item.notNull())
            pumpMove(now);
        if (mV.view == WearingView && now >= mBakeNext)
        {
            mBakeNext = now + 0.5;
            pollBake();
        }
        if (mRebuild)
        {
            mRebuild = false;
            rebuild();
            again = true;
        }
        if (again)
            fill();
        return false;
    }

    bool onKey(KEY key, MASK mask) override
    {
        if (mask == MASK_CONTROL && (key == KEY_PAGE_UP || key == KEY_PAGE_DOWN))
        {
            setView(mV.view == OutfitsView ? WearingView : OutfitsView);
            return true;
        }
        if (mask == MASK_SHIFT && key == KEY_F10)
            return openRowMenu(nullptr);
        if (mask != MASK_NONE)
            return false;
        switch (key)
        {
            case KEY_UP: return move(-1);
            case KEY_DOWN: return move(1);
            case KEY_PAGE_UP: return move(-std::max(1, mV.list.scroll.fit));
            case KEY_PAGE_DOWN: return move(std::max(1, mV.list.scroll.fit));
            case KEY_HOME: return move(-int(mV.list.all.size()));
            case KEY_END: return move(int(mV.list.all.size()));
            case KEY_LEFT:
            case KEY_RIGHT:
                if (mV.view == OutfitsView)
                    if (const ssoutfits::Node* n = nodeOf(mNodes, mV.list.selected); n && n->folder && (mClosed.count(n->id) == 0) == (key == KEY_LEFT))
                        pickTree(n->id);
                return mV.list.selectedRow() != nullptr;
            case KEY_RETURN:
                if (mV.view == OutfitsView && mV.list.selectedRow())
                    pickTree(mV.list.selected); // (Enter: the highlighted row's action, rule 7.3)
                return mV.list.selectedRow() != nullptr;
            case KEY_DELETE:
                return removeSelected();
            case KEY_F2:
                if (mV.view == OutfitsView)
                    if (const ssoutfits::Node* n = nodeOf(mNodes, mV.list.selected))
                    {
                        if (n->folder) LLOutfitListBase::renameFolder(uuidOf(n->id));
                        else if (get_is_category_renameable(&gInventory, uuidOf(n->id))) LLAppearanceMgr::instance().renameOutfit(uuidOf(n->id));
                        return true;
                    }
                return false;
            default: return false;
        }
    }
    bool onFieldKey(Rml::Element*, KEY key, MASK mask) override
    {
        if (key == KEY_DOWN || key == KEY_UP || (mask == MASK_CONTROL && (key == KEY_PAGE_UP || key == KEY_PAGE_DOWN)))
            return onKey(key, mask); // (from the search straight into the list)
        return false;
    }
    bool onReturn(Rml::Element*, MASK) override
    {
        // Enter in the search with nothing chosen yet chooses the first match: it wears nothing until a second Enter.
        if (!mV.list.selectedRow())
            return move(1);
        return onKey(KEY_RETURN, MASK_NONE);
    }

    bool showing(const std::string& arg) const override
    {
        return (arg == "outfits" && mV.view == OutfitsView) || (arg == "wearing" && mV.view == WearingView);
    }
    void reveal(const std::string& arg) override
    {
        if (arg == "outfits")
            setView(OutfitsView);
        else if (arg == "wearing")
            setView(WearingView);
    }

    bool onTest(const LLSD& args) override
    {
        if (args.has("view"))
            setView(args["view"].asInteger());
        if (args.has("filter"))
        {
            mV.filter = args["filter"].asString();
            dirty("filter");
        }
        if (mV.view == OutfitsView)
            collectOutfits(mNodes, mFetched);
        else
            pollWorn(false);
        pollState();
        footer();
        rebuild();
        if (args.has("select"))
        {
            // the n-th line that is not a group's: selected, never worn
            int n = args["select"].asInteger();
            for (const Row& r : mV.list.all)
                if (!r.header && n-- == 0)
                {
                    select(r.id);
                    break;
                }
        }
        if (args["wear"].asBoolean() && mV.view == OutfitsView && mV.list.selectedRow())
            pickTree(mV.list.selected);
        if (args["menu"].asBoolean())
            openRowMenu(nullptr);
        fill();
        return true;
    }

private:
    static void openEditor() { SSNewUIWindows::instance().open("outfit_editor"); }

    void setView(int v)
    {
        v = std::clamp(v, 0, int(ChooserViews) - 1);
        if (v == mV.view)
            return;
        mSel[mV.view] = mV.list.selected;
        mV.view       = v;
        mV.list.selected     = mSel[mV.view];
        mV.list.scroll.first = 0;
        mV.filterHint        = kChooserHints[mV.view];
        closeMenu();
        dirty("view");
        dirty("filterHint");
        mTreeNext = mWornNext = 0;
        mWornSig.clear();
        mRebuild = true;
    }
    void leaveField()
    {
        if (!doc || !doc->GetContext())
            return;
        Rml::Element* field = doc->GetContext()->GetFocusElement();
        if (field && field->GetTagName() == "input")
            ssnewui::leaveField(field);
    }
    void select(const std::string& id)
    {
        mV.list.selected = id;
        mSel[mV.view]    = id;
        const int at   = mV.list.indexOf(id);
        if (at >= 0)
            mV.list.reveal(at);
        fill();
    }
    bool move(int delta)
    {
        const int at = mV.list.step(delta);
        if (at < 0)
            return false;
        closeMenu();
        select(mV.list.all[size_t(at)].id);
        return true;
    }
    bool openRowMenu(const Rml::Event* e)
    {
        const Row* r = mV.list.selectedRow();
        if (!r)
            return false;
        float left = 0.f, top = 0.f;
        const bool keys = menuPlace(e, "olist", mV.list, left, top);
        if (mV.view == OutfitsView)
            openActions(treeRowMenu(r->id, []() { openEditor(); }), left, top, keys);
        else if (const ssoutfits::Worn* w = wornOf(mWorn, r->id))
            openActions(wornMenu(*w, [](LLWearableType::EType type)
                              {
                                  // (the replacements are Edit outfit's add list, on that type)
                                  if (SSNewUIWindow* editor = SSNewUIWindows::instance().open("outfit_editor"))
                                      editor->reveal("add:" + LLWearableType::getInstance()->getTypeName(type));
                              }),
                     left, top, keys);
        return true;
    }
    bool removeSelected()
    {
        const Row* r = mV.list.selectedRow();
        if (!r)
            return false;
        if (mV.view == WearingView)
        {
            if (const ssoutfits::Worn* w = wornOf(mWorn, r->id))
                takeOff(*w);
            mWornNext = 0;
            return true;
        }
        const LLUUID id = uuidOf(r->id);
        if (const ssoutfits::Node* n = nodeOf(mNodes, r->id); n && n->folder)
            LLOutfitListBase::removeFolder(id); // (asks first, as classic)
        else
            LLOutfitListBase::confirmRemoveOutfit(id); // (asks first; not the worn outfit)
        return true;
    }
    void rebuild()
    {
        if (mV.view == OutfitsView)
        {
            treeRows(mV.list, mNodes, mClosed, mV.filter, mBase, mDirty);
            mV.emptyText = !mV.filter.empty() ? "No matches." : myOutfits().isNull() ? "Loading..." : "No outfits yet. Save what you wear as a new outfit.";
        }
        else
        {
            wornRows(mV.list, mWorn, mV.filter, false, &mFolded);
            for (Row& r : mV.list.all)
                if (r.tall)
                    if (const ssoutfits::Worn* w = wornOf(mWorn, r.id); w && !w->pic.empty())
                        if (auto t = mThumbs.find(w->pic); t != mThumbs.end() && !t->second.empty())
                            r.pic = "llphoto('" + t->second + "')";
            if (!mDragId.empty())
                markRows();
            mV.emptyText = !mV.filter.empty() ? "No matches." : "Nothing worn.";
        }
        dirty("emptyText");
    }
    void fill()
    {
        if (mV.list.fill(heightOf("olist", 360.f)))
        {
            dirty("thumbTop");
            dirty("thumbH");
        }
        dirty("rows");
        dirty("count");
    }
    void footer()
    {
        mV.saveOn   = mSave.on;
        mV.saveTip  = mSave.why;
        mV.asNewOn  = mSave.asNewOn;
        mV.asNewTip = mSave.asNewWhy;
        for (const char* v : { "saveOn", "saveTip", "asNewOn", "asNewTip" })
            dirty(v);
    }

    // The eye: the worn layers hidden in your own view are left out of the local composite, which shows while any is
    // (LLVOAvatarSelf::setLocalPeek); one taken off is forgotten. `changed`: composite again now.
    void applyPeek(bool changed)
    {
        bool             any = false;
        std::set<LLUUID> still;
        for (S32 t = LLWearableType::WT_SHAPE; t < LLWearableType::WT_COUNT; ++t)
            for (U32 i = 0, n = gAgentWearables.getWearableCount(LLWearableType::EType(t)); i < n; ++i)
            {
                LLViewerWearable* w    = gAgentWearables.getViewerWearable(LLWearableType::EType(t), i);
                const LLUUID      item = gAgentWearables.getWearableItemID(LLWearableType::EType(t), i);
                const bool        hide = item.notNull() && mHidden.count(item) > 0;
                if (hide)
                {
                    any = true;
                    still.insert(item);
                }
                if (w && w->isLocallyHidden() != hide)
                {
                    w->setLocallyHidden(hide);
                    changed = true;
                }
            }
        mHidden.swap(still);
        if (isAgentAvatarValid() && (changed || any != mPeeking))
            gAgentAvatarp->setLocalPeek(any || JVLocalBake::active(), changed); // (OpenSim: your own skin is always drawn locally)
        mPeeking = any;
    }
    // The grip's move: one step, then the next once the last has landed (the layer's place changed); given up after
    // 10 s without a step landing, or when a step is refused.
    void pumpMove(F64 now)
    {
        const LLViewerWearable* w = gAgentWearables.getWearableFromItemID(mMove.item);
        U32 at = 0;
        if (!w || !gAgentWearables.getWearableIndex(w, at))
        {
            mMove = {};
            return;
        }
        if (mMove.issuedAt >= 0 && int(at) == mMove.issuedAt)
        {
            if (now > mMove.deadline)
                mMove = {};
            return;
        }
        if (mMove.steps <= 0)
        {
            mMove = {};
            return;
        }
        if (gAgentWearables.isCOFChangeInProgress())
            return;
        if (!gAgentWearables.canMoveWearable(mMove.item, mMove.closer) ||
            !LLAppearanceMgr::instance().moveWearable(gInventory.getItem(mMove.item), mMove.closer))
        {
            mMove = {};
            return;
        }
        mMove.issuedAt = int(at);
        mMove.deadline = now + 10.0;
        --mMove.steps;
        mWornNext = 0;
    }
    void markRows()
    {
        for (size_t i = 0; i < mV.list.all.size(); ++i)
        {
            Row& r   = mV.list.all[i];
            r.lifted = !mDragId.empty() && !r.header && r.id == mDragId;
            r.drop   = !mDragId.empty() && i == mDragTo && mDragTo != mDragFrom;
        }
    }
    void markDrag()
    {
        markRows();
        fill();
    }

    // The worn body and the channels it reads (the body line, and the alpha warning's measure).
    void pollBody()
    {
        std::string              name;
        std::vector<std::string> reads;
        ssCollectBody(name, reads, nullptr);
        const std::string caption = name.empty() ? std::string("No worn mesh shows your bakes") : ssoutfits::bodyCaption(reads);
        if (name != mV.bodyName || caption != mV.bodyReads)
        {
            mV.bodyName  = name;
            mV.bodyReads = caption;
            dirty("bodyName");
            dirty("bodyReads");
        }
        mBodyReads.swap(reads);
    }
    // The bake line: where the server's bake of what is worn stands, and whether a worn layer has changes only you see.
    void pollBake()
    {
        bool local = false;
        for (S32 t = LLWearableType::WT_SHAPE; t < LLWearableType::WT_COUNT && !local; ++t)
            for (U32 i = 0, n = gAgentWearables.getWearableCount(LLWearableType::EType(t)); i < n && !local; ++i)
                if (const LLViewerWearable* w = gAgentWearables.getViewerWearable(LLWearableType::EType(t), i))
                    local = w->isDirty();
        const ssoutfits::BakeLine b = ssoutfits::bakeLine(int(LLAppearanceMgr::instance().bakeState()), local);
        if (b.text == mV.bakeText && b.button == mV.bakeBtn)
            return;
        mV.bakeText   = b.text;
        mV.bakeBtn    = b.button;
        mV.bakeTip    = b.tip;
        mV.bakeFailed = b.failed;
        for (const char* v : { "bakeText", "bakeBtn", "bakeTip", "bakeFailed" })
            dirty(v);
    }
    // The layers' thumbs from the atlas's lease pool (as the texture picker's): true when one changed.
    bool thumbs()
    {
        Rml::Context* c     = doc ? doc->GetContext() : nullptr;
        const F32     ratio = c ? c->GetDensityIndependentPixelRatio() : 1.f;
        const F32     area  = 28.f * 28.f * ratio * ratio;
        bool          changed = false;
        std::map<std::string, std::string> next;
        for (const ssoutfits::Worn& w : mWorn)
        {
            if (w.pic.empty() || next.count(w.pic))
                continue;
            LLViewerTexture* tex = LLViewerTextureManager::getFetchedTexture(LLUUID(w.pic), FTT_DEFAULT, true, LLGLTexture::BOOST_THUMBNAIL);
            std::string src = tex ? SSRmlUiAtlas::instance().viewerImageSource(tex, area) : std::string();
            const auto old = mThumbs.find(w.pic);
            if (src.empty() && old != mThumbs.end() && !old->second.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(old->second, area))
                src = old->second; // (the one shown stays while a sharper one loads)
            if (old == mThumbs.end() || old->second != src)
                changed = true;
            next[w.pic] = src;
        }
        for (const auto& [id, src] : mThumbs)
            if (!next.count(id))
            {
                changed = true;
                if (!src.empty())
                    SSRmlUiAtlas::instance().forgetViewerImageSource(src);
            }
        mThumbs.swap(next);
        return changed;
    }
    void forgetThumbs()
    {
        for (const auto& [id, src] : mThumbs)
            if (!src.empty())
                SSRmlUiAtlas::instance().forgetViewerImageSource(src);
        mThumbs.clear();
    }

    ssoutfits::View          mV; // what the document binds (ssnewuioutfitsview.h)

    ssparts::Events mEvents; // its document's events (addEvents)
    std::set<Group>          mFolded = { Group::BodyParts, Group::Attachments }; // Wearing's groups shown by their line only
    std::map<std::string, std::string> mThumbs; // a layer's texture id -> its atlas source ("" loading)
    F64                      mBodyNext = 0, mBakeNext = 0;
    std::set<LLUUID>         mHidden;          // layers hidden in your own view (the eye), by item
    bool                     mPeeking = false; // the local composite shows for them
    std::string              mDragId;          // the layer its grip drags ("" none)
    std::vector<ssoutfits::WornLine> mDragLines;
    size_t                   mDragFrom = 0, mDragTo = 0;
    struct Move
    {
        LLUUID item;
        bool   closer   = false;
        int    steps    = 0, issuedAt = -1;
        F64    deadline = 0;
    } mMove; // the grip's move under way
    std::string              mLastFilter;
    std::string              mSel[ChooserViews];
    bool                     mRebuild = true;
};

// ---- Edit outfit ----

enum EditorList
{
    LibList,
    WornList,
    AddList,
    SelList, // the Selected outfit (shown second, after the tree; last here so the document's list numbers stay)
    EditorLists
};
static_assert(int(EditorLists) == ssoutfits::kEditorLists, "Edit outfit's lists are its view's");
const char* const kListIds[EditorLists] = { "llist", "wlist", "alist", "slist" };
// The sections as they stand left to right (Ctrl+PageUp / PageDown steps through them in this order).
const int kSectionOrder[EditorLists] = { LibList, SelList, WornList, AddList };

// A wearable the add list can show.
struct AddEntry
{
    LLUUID              id;
    std::string         name, folded, where, icon;
    ssoutfits::AddKind  kind = ssoutfits::AddKind::Clothing;
    int                 type = -1;
    time_t              made = 0;
};

class OutfitEditorWindow final : public OutfitPanel
{
public:
    const char* rml() const override { return SSNewUIWindowDocs::kOutfitEditorRml; }
    const char* model() const override { return "outfitedit"; }

    bool bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssoutfits::bind(m, mV, mEvents.dispatcher());
    }

    // ---- the document's one event (an event table, ssparts::Events), oeev('name', list, ...) ----
    void addEvents()
    {
        mEvents.on("scroll", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int l = std::clamp(a.num(0, 0), 0, int(EditorLists) - 1); // (the list)
            if (a.size() < 2)
                return;
            closeMenu();
            mV.lists[l].scroll.first += a.real(1) > 0 ? 3 : -3;
            fill(l);
        });
        mEvents.on("press", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            const int l = std::clamp(a.num(0, 0), 0, int(EditorLists) - 1); // (the list)
            if (a.size() < 3)
                return;
            const std::string id = a.str(2);
            if (id.empty() || mV.lists[l].indexOf(id) < 0)
                return;
            mActive = l;
            select(l, id);
            if (buttonOf(e) == 1)
                openRowMenu(l, &e);
            else
                closeMenu();
        });
        mEvents.on("pick", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (a.size() < 3 || buttonOf(e) != 0 || a.num(0) != LibList)
                return;
            pickTree(a.str(2)); // (an outfit opens in Selected outfit, a folder folds; the other lists select)
        });
        mEvents.on("act", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            e.StopPropagation();
            if (a.size() < 4)
                return;
            act(a.num(0), a.str(2), a.num(3));
        });
        mEvents.on("listDown", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (!a.size() || buttonOf(e) != 1 || onRowPart(e))
                return;
            sectionMenu(a.num(0), &e);
        });
        mEvents.on("sectionMenu", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            if (a.size())
                sectionMenu(a.num(0), &e);
        });
        mEvents.on("newFolder", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            LLOutfitListBase::createFolderIn(folderFor(uuidOf(mV.lists[LibList].selected)));
        });
        mEvents.on("newWearable", [this](Rml::Event& e, const ssparts::EvArgs&)
        {
            float      left = 0.f, top = 0.f;
            const bool keys = menuPlace(&e, "alist", mV.lists[AddList], left, top);
            openActions(createMenu(), left, top, keys);
        });
        mEvents.on("addKind", [this](Rml::Event& e, const ssparts::EvArgs& a)
        {
            // (the select's options are fixed in the document; its change for the first option when a document is
            // built is no choice: mSelectGuard, and a document sync has not seen yet, a theme switch's, is guarded too)
            if (!a.size() || mSelectGuard > 0)
                return;
            const Rml::Element* t = e.GetTargetElement();
            if (!t || t->GetOwnerDocument() != mDocSeen)
                return;
            setAddChoice(a.str(0), false);
        });
        mEvents.on("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            saveChanges(folderFor(uuidOf(mV.lists[LibList].selected)));
            mStateNext = 0;
        });
        mEvents.on("saveAsNew", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            saveAsNew(folderFor(uuidOf(mV.lists[LibList].selected)));
        });
        // the Selected outfit's two buttons: the whole outfit, by choice only (the outfit menu's Replace current outfit
        // and Add outfit items, the same calls and gates)
        mEvents.on("wearOutfit", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mBrowse.notNull() && !mLocked)
                wearOutfit(mBrowse);
            mStateNext = 0;
        });
        mEvents.on("addOutfit", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mBrowse.notNull() && !mLocked && isOutfit(mBrowse) && LLAppearanceMgr::getCanAddToCOF(mBrowse))
                LLAppearanceMgr::instance().addCategoryToCurrentOutfit(mBrowse);
            mStateNext = 0;
        });
        mEvents.on("undo", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            // classic Undo changes (REVERT_BTN): the worn outfit as saved, tested again at the click; asked
            // in the window first (owner, 2026-11-30), and tested once more at the answer
            LLAppearanceMgr& mgr = LLAppearanceMgr::instance();
            if (!mgr.isOutfitDirty() || mgr.getBaseOutfitUUID().isNull() || gAgentWearables.isCOFChangeInProgress() || asking())
                return;
            ask(ssoutfits::undoQuestion(LLTrans::getString("NewUIUndoOutfitTitle"), LLTrans::getString("NewUIUndoOutfitMessage"),
                                        LLTrans::getString("NewUIUndoOutfitUndo"), LLTrans::getString("NewUIDiscardKeep"),
                                        [this](bool yes)
                                        {
                                            LLAppearanceMgr& mgr = LLAppearanceMgr::instance();
                                            if (yes && mgr.isOutfitDirty() && mgr.getBaseOutfitUUID().notNull() &&
                                                !gAgentWearables.isCOFChangeInProgress())
                                                mgr.wearBaseOutfit();
                                            mStateNext = 0;
                                        }));
        });
    }

    bool sync(F64 now) override
    {
        if (doc != mDocSeen) // (a document built or rebuilt: its select's first change is no choice)
        {
            mDocSeen     = doc;
            mSelectGuard = 3;
        }
        if (mSelectGuard > 0 && --mSelectGuard == 1)
            if (auto* sel = doc ? dynamic_cast<Rml::ElementFormControlSelect*>(doc->GetElementById("addKind")) : nullptr)
                sel->SetValue(mAddChoice); // (the choice kept across the rebuild)
        bool again[EditorLists] = {};
        for (int l = 0; l < EditorLists; ++l)
            again[l] = heightOf(kListIds[l], 300.f) != mV.lists[l].heightDp;
        // (a search starts with nothing chosen: Enter in it chooses the first match before anything is worn)
        if (mV.libFilter != mLibLast)
        {
            mLibLast                      = mV.libFilter;
            mV.lists[LibList].scroll.first = 0;
            mV.lists[LibList].selected.clear();
            mTreeNext                     = 0;
        }
        if (mV.addFilter != mAddLast)
        {
            mAddLast                      = mV.addFilter;
            mV.lists[AddList].scroll.first = 0;
            mV.lists[AddList].selected.clear();
            addRows();
            again[AddList] = true;
        }
        if (now >= mStateNext)
        {
            mStateNext = now + 0.25;
            if (pollState())
            {
                header();
                mTreeNext = 0; // (the worn outfit's word; the Selected outfit's buttons with it)
            }
        }
        if (now >= mTreeNext)
        {
            mTreeNext = now + 1.0;
            collectOutfits(mNodes, mFetched);
            treeRows(mV.lists[LibList], mNodes, mClosed, mV.libFilter, mBase, mDirty, true);
            mV.libEmpty = !mV.libFilter.empty() ? "No matches." : "No outfits yet.";
            dirty("libEmpty");
            again[LibList] = true;
            // the opened outfit follows the inventory: renamed, changed, deleted or moved out of My Outfits
            again[SelList] |= refreshBrowse(false);
        }
        if (now >= mWornNext)
        {
            mWornNext = now + 0.5;
            counts();
            if (pollWorn(true))
            {
                wornRows(mV.lists[WornList], mWorn, std::string(), true);
                again[WornList] = true;
                mAddNext = 0; // (what is not worn changed)
                again[SelList] |= refreshBrowse(false); // (which of its pieces are worn)
            }
        }
        // the add list reads the whole inventory: when its choice or what is worn changes, and while the
        // inventory is still loading, every 5 s
        if (now >= mAddNext)
        {
            const bool loading = !LLInventoryModelBackgroundFetch::instance().isEverythingFetched();
            mAddNext = loading ? now + 5.0 : now + 3600.0;
            collectAdd();
            addRows();
            again[AddList] = true;
        }
        for (int l = 0; l < EditorLists; ++l)
            if (again[l])
                fill(l);
        return false;
    }

    bool onKey(KEY key, MASK mask) override
    {
        if (mask == MASK_SHIFT && key == KEY_F10)
            return openRowMenu(mActive, nullptr);
        // (the sections, as tabs)
        if (mask == MASK_CONTROL && (key == KEY_PAGE_UP || key == KEY_PAGE_DOWN))
        {
            int at = 0;
            while (at < EditorLists && kSectionOrder[at] != mActive)
                ++at;
            mActive = kSectionOrder[(at + (key == KEY_PAGE_DOWN ? 1 : EditorLists - 1)) % EditorLists];
            return true;
        }
        if (mask != MASK_NONE)
            return false;
        ListView& list = mV.lists[mActive];
        switch (key)
        {
            case KEY_UP: return move(-1);
            case KEY_DOWN: return move(1);
            case KEY_PAGE_UP: return move(-std::max(1, list.scroll.fit));
            case KEY_PAGE_DOWN: return move(std::max(1, list.scroll.fit));
            case KEY_LEFT:
            case KEY_RIGHT:
                if (mActive == LibList)
                    if (const ssoutfits::Node* n = nodeOf(mNodes, list.selected); n && n->folder && (mClosed.count(n->id) == 0) == (key == KEY_LEFT))
                        pickTree(n->id);
                return list.selectedRow() != nullptr;
            case KEY_RETURN:
                if (!list.selectedRow())
                    return false;
                if (mActive == LibList)
                {
                    // (an outfit opens in Selected outfit and the keys move there; a folder folds; nothing is worn)
                    const ssoutfits::Node* n = nodeOf(mNodes, list.selected);
                    pickTree(list.selected);
                    if (n && !n->folder && mBrowse.notNull())
                        mActive = SelList;
                }
                else if (mActive == AddList)
                    act(AddList, list.selected, 1); // (Wear)
                else if (mActive == SelList)
                {
                    // (Wear, for a piece not worn that can be; never a take off from Enter)
                    if (const Piece* p = pieceOf(list.selected); p && !p->worn && p->wearable)
                        act(SelList, list.selected, 1);
                }
                else if (const ssoutfits::Worn* w = wornOf(mWorn, list.selected))
                    editWorn(*w);
                return true;
            case KEY_DELETE:
                if (!list.selectedRow() || mActive == SelList) // (the opened outfit is never changed from here)
                    return false;
                if (mActive == WornList)
                    act(WornList, list.selected, 1);
                else if (mActive == LibList)
                {
                    const ssoutfits::Node* n = nodeOf(mNodes, list.selected);
                    if (n && n->folder) LLOutfitListBase::removeFolder(uuidOf(n->id));
                    else if (n) LLOutfitListBase::confirmRemoveOutfit(uuidOf(n->id));
                }
                return true;
            default: return false;
        }
    }
    bool onFieldKey(Rml::Element* field, KEY key, MASK mask) override
    {
        if (field)
            mActive = field->GetId() == "afind" ? AddList : LibList;
        if (key == KEY_DOWN || key == KEY_UP)
            return onKey(key, mask);
        return false;
    }
    bool onReturn(Rml::Element* field, MASK) override
    {
        if (field)
            mActive = field->GetId() == "afind" ? AddList : LibList;
        if (!mV.lists[mActive].selectedRow())
            return move(1); // (Enter in a search first chooses the first match; a second Enter acts)
        return onKey(KEY_RETURN, MASK_NONE);
    }

    // "add:<wearable type>": the add list on that type (a worn thing's Replace, from the outfit chooser).
    void reveal(const std::string& arg) override
    {
        if (arg.rfind("add:", 0) == 0)
            setAddChoice(arg.substr(4), true);
    }

    bool onTest(const LLSD& args) override
    {
        if (args.has("list"))
            mActive = std::clamp(int(args["list"].asInteger()), 0, int(EditorLists) - 1);
        if (args.has("kind"))
            setAddChoice(args["kind"].asString(), true);
        if (args.has("filter"))
        {
            (mActive == AddList ? mV.addFilter : mV.libFilter) = args["filter"].asString();
            dirty(mActive == AddList ? "addFilter" : "libFilter");
        }
        pollState();
        header();
        collectOutfits(mNodes, mFetched);
        treeRows(mV.lists[LibList], mNodes, mClosed, mV.libFilter, mBase, mDirty, true);
        pollWorn(true);
        wornRows(mV.lists[WornList], mWorn, std::string(), true);
        collectAdd();
        addRows();
        refreshBrowse(true);
        if (args.has("select"))
        {
            int n = args["select"].asInteger();
            for (const Row& r : mV.lists[mActive].all)
                if (!r.header && n-- == 0)
                {
                    select(mActive, r.id);
                    break;
                }
        }
        if (args["menu"].asBoolean())
            openRowMenu(mActive, nullptr);
        for (int l = 0; l < EditorLists; ++l)
            fill(l);
        return true;
    }

private:
    void select(int l, const std::string& id)
    {
        ListView& list = mV.lists[l];
        list.selected  = id;
        const int at   = list.indexOf(id);
        if (at >= 0)
            list.reveal(at);
        fill(l);
        // selecting an outfit in the tree (a press, the arrows) opens it; a folder leaves the opened outfit as it is
        if (l == LibList)
            if (const ssoutfits::Node* n = nodeOf(mNodes, id); n && !n->folder)
                browse(uuidOf(id));
    }

    // ---- the Selected outfit: the outfit chosen in the tree, read and never written ----

    void chooseOutfit(const LLUUID& id) override { browse(id); }

    void browse(const LLUUID& id)
    {
        if (id == mBrowse)
            return;
        mBrowse = id;
        mPieceSig.clear();
        mV.lists[SelList].scroll.first = 0;
        mV.lists[SelList].selected.clear();
        refreshBrowse(true);
        fill(SelList);
    }

    const Piece* pieceOf(const std::string& id) const
    {
        for (const Piece& p : mPieces)
            if (p.thing.id == id)
                return &p;
        return nullptr;
    }

    // The opened outfit read again (a read of the inventory only): closed when it is no longer an outfit of the tree
    // (deleted, moved to the Trash or out of My Outfits, made a folder), renamed, its pieces and which of them are worn
    // followed. Its header always; its rows when they changed (`force`: always). True when the rows changed.
    bool refreshBrowse(bool force)
    {
        if (mBrowse.notNull() && (!isOutfit(mBrowse) || !gInventory.isObjectDescendentOf(mBrowse, myOutfits())))
        {
            mBrowse.setNull();
            mV.lists[SelList].selected.clear();
            mV.lists[SelList].scroll.first = 0;
            force = true;
        }
        std::vector<Piece> pieces;
        collectPieces(mBrowse, mWorn, pieces);
        const bool  complete = mBrowse.notNull() && gInventory.isCategoryComplete(mBrowse);
        std::string sig      = mBrowse.asString() + (complete ? "c" : "-") + pieceSignature(pieces);
        selHeader(pieces, complete);
        if (!force && sig == mPieceSig)
            return false;
        mPieces.swap(pieces);
        mPieceSig.swap(sig);
        pieceRows();
        return true;
    }

    // The Selected outfit's name, state, buttons and caption.
    void selHeader(const std::vector<Piece>& pieces, bool complete)
    {
        const LLViewerInventoryCategory* cat  = mBrowse.notNull() ? gInventory.getCategory(mBrowse) : nullptr;
        const std::string                name = cat ? cat->getName() : std::string();
        int count = 0, worn = 0, links = 0;
        for (const Piece& p : pieces)
        {
            links += p.link ? 1 : 0;
            if (p.thing.group == Group::Gestures)
                continue;
            ++count;
            worn += p.worn ? 1 : 0;
        }
        mV.selHead  = tr("NewUIOutfitSelHead");
        mV.selWear  = tr("NewUIOutfitSelWear");
        mV.selAdd   = tr("NewUIOutfitSelAdd");
        if (mBrowse.isNull())
        {
            mV.selName   = tr("NewUIOutfitSelNone");
            mV.selState.clear();
            mV.selStatus.clear();
            mV.selWearOn = mV.selAddOn = false;
            mV.selWearTip = mV.selAddTip = tr("NewUIOutfitSelPickFirst");
        }
        else
        {
            LLAppearanceMgr& mgr = LLAppearanceMgr::instance();
            mV.selName   = name;
            mV.selState  = complete ? tr("NewUIOutfitSelCount", { { "[WORN]", std::to_string(worn) }, { "[COUNT]", std::to_string(count) } })
                                    : tr("NewUIOutfitSelStateLoading");
            mV.selStatus = tr("NewUIOutfitSelLinks", { { "[LINKS]", std::to_string(links) }, { "[ITEMS]", std::to_string(int(pieces.size()) - links) } });
            // (the outfit menu's gates: Replace current outfit, Add outfit items; RLVa's folder lock as wearOutfit)
            const bool rlvLocked = RlvActions::isRlvEnabled() && RlvFolderLocks::instance().isLockedFolder(mBrowse, RLV_LOCK_ADD);
            const bool canWear   = !rlvLocked && (!gInventory.isCategoryComplete(mBrowse) || mgr.getCanReplaceCOF(mBrowse));
            const bool canAdd    = LLAppearanceMgr::getCanAddToCOF(mBrowse);
            mV.selWearOn  = !mLocked && canWear;
            mV.selAddOn   = !mLocked && canAdd;
            mV.selWearTip = mLocked ? tr("NewUIOutfitSelBusy") : tr(canWear ? "NewUIOutfitSelWearTip" : "NewUIOutfitSelCannotWear", { { "[OUTFIT]", name } });
            mV.selAddTip  = mLocked ? tr("NewUIOutfitSelBusy") : tr(canAdd ? "NewUIOutfitSelAddTip" : "NewUIOutfitSelCannotAdd", { { "[OUTFIT]", name } });
        }
        mV.selEmpty = mBrowse.isNull() ? tr("NewUIOutfitSelChoose") : !complete ? tr("NewUIOutfitSelLoading") : tr("NewUIOutfitSelEmpty");
        for (const char* v : { "selHead", "selName", "selState", "selStatus", "selEmpty", "selWear", "selWearTip", "selWearOn", "selAdd",
                               "selAddTip", "selAddOn" })
            dirty(v);
    }

    // The opened outfit's pieces as rows: grouped as Wearing, each piece's word and controls (ssoutfits::pieceActs).
    void pieceRows()
    {
        ListView& list = mV.lists[SelList];
        list.all.clear();
        std::vector<ssoutfits::Worn> things;
        things.reserve(mPieces.size());
        for (const Piece& p : mPieces)
            things.push_back(p.thing);
        for (const ssoutfits::WornLine& l : ssoutfits::wornLines(things))
        {
            Row r;
            if (l.header)
            {
                r.header = true;
                r.label  = ssoutfits::groupLabel(l.group);
                r.word   = std::to_string(l.count);
                list.all.push_back(std::move(r));
                continue;
            }
            const Piece&                p = mPieces[l.item];
            const ssoutfits::PieceActs a = ssoutfits::pieceActs(p.thing, p.worn, p.wearable);
            r.id    = p.thing.id;
            r.label = p.thing.name;
            r.meta  = p.thing.where;
            r.word  = a.word;
            r.act1  = a.act1;
            r.act2  = a.act2;
            r.deco  = decoOf(p.thing.icon);
            const std::string where = p.thing.where.empty() ? std::string(ssoutfits::groupLabel(p.thing.group)) : p.thing.where;
            r.tip   = tr(p.link ? "NewUIOutfitPieceLink" : "NewUIOutfitPieceItem", { { "[WHERE]", where } });
            list.all.push_back(std::move(r));
        }
        if (list.indexOf(list.selected) < 0)
            list.selected.clear();
    }
    bool move(int delta)
    {
        ListView& list = mV.lists[mActive];
        const int at   = list.step(delta);
        if (at < 0)
            return false;
        closeMenu();
        select(mActive, list.all[size_t(at)].id);
        return true;
    }
    void fill(int l)
    {
        static const char* const rows[EditorLists]   = { "libRows", "wornRows", "addRows", "selRows" };
        static const char* const counts[EditorLists] = { "libCount", "wornCount", "addCount", "selCount" };
        static const char* const tops[EditorLists]   = { "libThumbTop", "wornThumbTop", "addThumbTop", "selThumbTop" };
        static const char* const hs[EditorLists]     = { "libThumbH", "wornThumbH", "addThumbH", "selThumbH" };
        if (mV.lists[l].fill(heightOf(kListIds[l], 300.f)))
        {
            dirty(tops[l]);
            dirty(hs[l]);
        }
        dirty(rows[l]);
        dirty(counts[l]);
    }
    void header()
    {
        mV.curName  = ssoutfits::currentName(mBase.notNull(), mBaseName);
        mV.curState = mLocked ? "changing…" : mBase.isNull() ? "not saved" : mDirty ? "changed" : "saved";
        mV.saveOn   = mSave.on;
        mV.saveTip  = mSave.why;
        mV.asNewOn  = mSave.asNewOn;
        mV.asNewTip = mSave.asNewWhy;
        mV.undoOn   = mDirty && mBase.notNull() && !mLocked;
        for (const char* v : { "curName", "curState", "saveOn", "saveTip", "asNewOn", "asNewTip", "undoOn" })
            dirty(v);
    }
    void counts()
    {
        std::string c = llformat("Clothing layers %u of %u", gAgentWearables.getClothingLayerCount(), (U32)LLAgentWearables::MAX_CLOTHING_LAYERS);
        if (isAgentAvatarValid())
            c += llformat("  ·  Attachments %u of %d", gAgentAvatarp->getNumAttachments(), gAgentAvatarp->getMaxAttachments());
        if (c != mV.counts)
        {
            mV.counts = c;
            dirty("counts");
        }
    }

    // The add list's choice: "all", "clothing", "bodyparts", "attachments" or a wearable type's name.
    void setAddChoice(const std::string& choice, bool showSelect)
    {
        ssoutfits::AddKind kind = ssoutfits::AddKind::All;
        int                type = -1;
        if (choice == "clothing") kind = ssoutfits::AddKind::Clothing;
        else if (choice == "bodyparts") kind = ssoutfits::AddKind::BodyParts;
        else if (choice == "attachments") kind = ssoutfits::AddKind::Attachments;
        else if (choice != "all")
        {
            const LLWearableType::EType t = LLWearableType::getInstance()->typeNameToType(choice);
            if (t == LLWearableType::WT_INVALID || t == LLWearableType::WT_NONE)
                return;
            kind = ssoutfits::AddKind::Type;
            type = int(t);
        }
        if (choice == mAddChoice)
            return;
        mAddChoice = choice;
        mAddKind   = kind;
        mAddType   = type;
        mV.lists[AddList].scroll.first = 0;
        if (showSelect)
            if (auto* sel = doc ? dynamic_cast<Rml::ElementFormControlSelect*>(doc->GetElementById("addKind")) : nullptr)
            {
                mSelectGuard = std::max(mSelectGuard, 2); // (setting it fires its change)
                sel->SetValue(choice);
            }
        addRows();
        fill(AddList);
    }

    // The wearables not worn, in the person's inventory (not the Library, the Trash or links), as the classic
    // outfit editor's list finds them (LLFindWearablesEx).
    void collectAdd()
    {
        mAdd.clear();
        LLInventoryModel::cat_array_t  cats;
        LLInventoryModel::item_array_t items;
        LLFindWearablesEx              notWorn(/*is_worn=*/false, /*include_body_parts=*/true);
        gInventory.collectDescendentsIf(gInventory.getRootFolderID(), cats, items, LLInventoryModel::EXCLUDE_TRASH, notWorn);
        LLWearableType* types = LLWearableType::getInstance();
        for (const LLPointer<LLViewerInventoryItem>& it : items)
        {
            const LLViewerInventoryItem* i = it;
            if (!i || i->getIsLinkType() || i->getType() == LLAssetType::AT_GESTURE)
                continue;
            AddEntry e;
            e.id     = i->getUUID();
            e.name   = i->getName();
            e.folded = fold(e.name);
            e.made   = i->getCreationDate();
            e.icon   = LLInventoryIcon::getIconName(i->getType(), i->getInventoryType(), i->getFlags());
            if (i->getType() == LLAssetType::AT_OBJECT)
            {
                e.kind  = ssoutfits::AddKind::Attachments;
                e.where = "Object";
            }
            else
            {
                e.kind  = i->getType() == LLAssetType::AT_BODYPART ? ssoutfits::AddKind::BodyParts : ssoutfits::AddKind::Clothing;
                e.type  = int(i->getWearableType());
                e.where = types->getTypeLabel(i->getWearableType());
            }
            mAdd.push_back(std::move(e));
        }
        sortAdd();
    }
    void sortAdd()
    {
        std::stable_sort(mAdd.begin(), mAdd.end(), [this](const AddEntry& a, const AddEntry& b)
                         {
                             if (mAddSort == 1 && a.made != b.made) return a.made > b.made; // most recent first
                             if (mAddSort == 2 && (a.kind != b.kind || a.type != b.type))
                                 return a.kind != b.kind ? int(a.kind) < int(b.kind) : a.type < b.type;
                             return LLStringUtil::compareDict(a.name, b.name) < 0;
                         });
    }
    void addRows()
    {
        ListView&         list   = mV.lists[AddList];
        const std::string filter = fold(mV.addFilter);
        list.all.clear();
        size_t matches = 0;
        for (const AddEntry& e : mAdd)
        {
            if (!ssoutfits::addMatches(mAddKind, mAddType, e.kind, e.type) || (!filter.empty() && e.folded.find(filter) == std::string::npos))
                continue;
            if (++matches > ssoutfits::kAddMost)
                continue;
            Row r;
            r.id    = e.id.asString();
            r.label = e.name;
            r.meta  = e.where;
            r.deco  = decoOf(e.icon);
            r.act1  = "Wear";
            r.act2  = e.kind == ssoutfits::AddKind::BodyParts ? "" : "Add"; // (a body part only replaces)
            r.tip   = e.kind == ssoutfits::AddKind::BodyParts ? "Wear it in place of your " + e.where : "Wear it, or add it to what you wear";
            list.all.push_back(std::move(r));
        }
        mV.addEmpty  = !filter.empty() || mAddKind != ssoutfits::AddKind::All ? "No matches." : "Nothing to add: every wearable you have is worn.";
        mV.addStatus = matches > ssoutfits::kAddMost ? llformat("%u of %u shown: search to narrow them", U32(ssoutfits::kAddMost), U32(matches))
                                                   : llformat("%u found", U32(matches));
        if (!LLInventoryModelBackgroundFetch::instance().isEverythingFetched())
            mV.addStatus += "  ·  Fetching items...";
        dirty("addEmpty");
        dirty("addStatus");
    }

    // A row's control: Worn: 1 take off / detach, 2 edit. Add: 1 wear, 2 add. Selected outfit: what pieceActs offered
    // (1 wear, 2 add for a piece not worn; 1 take off / detach for a worn one), tested again at the click.
    void act(int l, const std::string& id, int which)
    {
        if (l == SelList)
        {
            const Piece* p = pieceOf(id);
            if (!p)
                return;
            const ssoutfits::PieceActs a = ssoutfits::pieceActs(p->thing, p->worn, p->wearable);
            if (!*(which == 2 ? a.act2 : a.act1))
                return;
            if (p->worn)
            {
                // (what is worn now, as This outfit takes it off: its own record, RLVa's lock read there)
                if (const ssoutfits::Worn* w = wornOf(mWorn, p->target.asString()))
                    takeOff(*w);
            }
            else
                wearItem(p->target, which != 2);
            mWornNext = 0;
            return;
        }
        if (l == WornList)
        {
            if (const ssoutfits::Worn* w = wornOf(mWorn, id))
            {
                if (which == 3 || which == 4) // a layer closer (3) or further (4): classic's arrows
                {
                    const LLUUID item = uuidOf(w->id);
                    if (w->group == Group::Clothing && gAgentWearables.canMoveWearable(item, which == 3))
                        LLAppearanceMgr::instance().moveWearable(gInventory.getItem(item), which == 3);
                }
                else
                    which == 2 ? editWorn(*w) : takeOff(*w);
            }
            mWornNext = 0;
        }
        else if (l == AddList)
        {
            wearItem(uuidOf(id), which != 2); // (the inventory's own Wear and Add)
            mWornNext = 0;
        }
    }

    bool openRowMenu(int l, const Rml::Event* e)
    {
        ListView&  list = mV.lists[l];
        const Row* r    = list.selectedRow();
        if (!r)
            return false;
        float left = 0.f, top = 0.f;
        const bool keys = menuPlace(e, kListIds[l], list, left, top);
        if (l == LibList)
            openActions(treeRowMenu(r->id, std::function<void()>()), left, top, keys); // (Edit outfit is this window)
        else if (l == WornList)
        {
            if (const ssoutfits::Worn* w = wornOf(mWorn, r->id))
                openActions(wornMenu(*w, [this](LLWearableType::EType type)
                                  { setAddChoice(LLWearableType::getInstance()->getTypeName(type), true); }),
                         left, top, keys);
        }
        else if (l == SelList)
        {
            const Piece* p = pieceOf(r->id);
            if (!p)
                return false;
            // a worn piece: This outfit's own menu for it; one not worn: the inventory's Wear and Add, Show original
            if (const ssoutfits::Worn* w = p->worn ? wornOf(mWorn, p->target.asString()) : nullptr)
            {
                openActions(wornMenu(*w, [this](LLWearableType::EType type)
                                  { setAddChoice(LLWearableType::getInstance()->getTypeName(type), true); }),
                         left, top, keys);
                return true;
            }
            const ssoutfits::PieceActs a = ssoutfits::pieceActs(p->thing, p->worn, p->wearable);
            std::vector<Action> rows;
            if (p->thing.group != Group::Gestures && !p->worn)
            {
                rows.push_back(menuRow("Wear", [this, rid = r->id]() { act(SelList, rid, 1); }, !*a.act1));
                if (p->thing.group != Group::BodyParts)
                    rows.push_back(menuRow("Add", [this, rid = r->id]() { act(SelList, rid, 2); }, !*a.act2));
            }
            rows.push_back(menuRow("Show original", [target = p->target]() { show_item_original(target); }));
            openActions(std::move(rows), left, top, keys);
        }
        else
        {
            const LLUUID id    = uuidOf(r->id);
            const bool   wear  = get_can_item_be_worn(id);
            std::vector<Action> rows;
            rows.push_back(menuRow("Wear", [this, rid = r->id]() { act(AddList, rid, 1); }, !wear));
            if (!r->act2.empty())
                rows.push_back(menuRow("Add", [this, rid = r->id]() { act(AddList, rid, 2); }, !wear));
            rows.push_back(menuRow("Show in inventory", [id]() { show_item_original(id); }));
            openActions(std::move(rows), left, top, keys);
        }
        return true;
    }

    // A section's more button (and a right click on its list's empty space).
    void sectionMenu(int l, const Rml::Event* e)
    {
        l = std::clamp(l, 0, int(EditorLists) - 1);
        if (menuOpen() && mSectionMenu == l) // (.wmenukeep: a section's More toggles its menu)
        {
            closeMenu();
            return;
        }
        float left = 0.f, top = 0.f;
        const bool keys = menuPlace(e, kListIds[l], mV.lists[l], left, top);
        if (l == LibList)
        {
            openActions(treeMenu(uuidOf(mV.lists[LibList].selected)), left, top, keys);
            mSectionMenu = l;
            return;
        }
        std::vector<Action> rows;
        if (l == SelList)
        {
            // the whole opened outfit, by choice: the classic outfit menu's own three (menu_outfit_tab.xml), greyed
            // while no outfit is open
            const LLUUID     id   = mBrowse;
            const bool       none = id.isNull() || !isOutfit(id);
            LLAppearanceMgr& mgr  = LLAppearanceMgr::instance();
            rows.push_back(menuRow("Replace current outfit", [id]() { wearOutfit(id); },
                                none || gAgentWearables.isCOFChangeInProgress() || (gInventory.isCategoryComplete(id) && !mgr.getCanReplaceCOF(id))));
            rows.push_back(menuRow("Add outfit items", [id]() { LLAppearanceMgr::instance().addCategoryToCurrentOutfit(id); },
                                none || !LLAppearanceMgr::getCanAddToCOF(id)));
            rows.push_back(menuRow("Take off outfit items", [id]() { LLAppearanceMgr::instance().takeOffOutfit(id); },
                                none || !LLAppearanceMgr::getCanRemoveFromCOF(id)));
        }
        else if (l == WornList)
        {
            // the classic Appearance floater's own: the wearable editor on the shape, on the worn physics (the classic
            // floater has no page of its own for physics: its wearable is edited, greyed while none is worn), hover height
            rows.push_back(menuRow("Edit shape", []() { LLFloaterSidePanelContainer::showPanel("appearance", LLSD().with("type", "edit_shape")); }));
            const LLUUID physics = gAgentWearables.getWearableCount(LLWearableType::WT_PHYSICS)
                                   ? gAgentWearables.getWearableItemID(LLWearableType::WT_PHYSICS, 0) : LLUUID::null;
            rows.push_back(menuRow("Edit physics", [physics]() { LLAgentWearables::editWearable(physics); }, physics.isNull()));
            rows.push_back(menuRow("Hover height", []() { LLFloaterReg::showInstance("edit_hover_height"); }));
            Action create = menuRow("Create new", std::function<void()>());
            create.sub       = createMenu();
            create.lineAbove = true;
            rows.push_back(std::move(create));
        }
        else
        {
            static const char* const labels[] = { "Sort by name", "Sort by most recent", "Sort by type" };
            for (int s = 0; s < 3; ++s)
            {
                Action a = menuRow(labels[s], [this, s]()
                                {
                                    mAddSort = s;
                                    sortAdd();
                                    addRows();
                                    fill(AddList);
                                });
                a.check = true;
                a.on    = mAddSort == s;
                rows.push_back(std::move(a));
            }
        }
        openActions(std::move(rows), left, top, keys);
        mSectionMenu = l;
    }

    ssoutfits::EditView mV; // what the document binds (ssnewuioutfitsview.h)

    ssparts::Events mEvents; // its document's events (addEvents)
    int         mActive = WornList; // the list the keys move in (the last pressed)
    std::string mLibLast, mAddLast;
    std::string mAddChoice = "all";
    ssoutfits::AddKind mAddKind = ssoutfits::AddKind::All;
    int         mAddType = -1, mAddSort = 0;
    std::vector<AddEntry> mAdd;
    F64         mAddNext = 0;
    int         mSelectGuard = 0;
    const Rml::ElementDocument* mDocSeen = nullptr;
    // the Selected outfit: the outfit open there (kept apart from the tree's selection, which a search clears and a
    // folder takes), its pieces and their signature
    LLUUID             mBrowse;
    std::vector<Piece> mPieces;
    std::string        mPieceSig;
};
} // namespace

bool ssNewUIClassicAppearanceBusy()
{
    const LLFloater* classic = LLFloaterReg::findInstance("appearance");
    return (classic && classic->getVisible()) || gAgentCamera.cameraCustomizeAvatar();
}

void ssNewUIRegisterOutfits(SSNewUIWindows& windows)
{
    {
        // Appearance, the outfit chooser: top right under the bar, small (its default home is Inventory's, rule 8.1)
        SSNewUIWindows::Kind k;
        k.kind  = "outfits";
        k.title = "Appearance";
        k.place = { -12.f, 56.f, 320.f, 480.f };
        k.minW  = 280.f;
        k.minH  = 260.f;
        k.make  = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<OutfitsWindow>(); };
        windows.registerKind(k);
    }
    {
        // Edit outfit: temporary, floating at the left under the bar, beside the chooser; not reopened at login. Four
        // sections side by side (the Selected outfit since 2026-12-12): wide enough that each keeps the width the
        // three had at 720 dp, and inside the narrowest interface (1280 dp: 1080p at 1.5).
        SSNewUIWindows::Kind k;
        k.kind    = "outfit_editor";
        k.title   = "Edit outfit";
        k.place   = { 16.f, 56.f, 1200.f, 620.f };
        k.minW    = 900.f;
        k.minH    = 380.f;
        k.restore = false;
        k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<OutfitEditorWindow>(); };
        windows.registerKind(k);
    }
}
