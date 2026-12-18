// #703 The texture and material picker in the new interface (proposal 32, boards 38 and 38b): a workbench window on the
// window framework, opened in place of classic's picker (LLFloaterTexturePicker) by the Edit window for a map, the PBR
// material or a light's projected texture, by Profile for its photos and by About this place for the parcel's picture and
// media texture (a picture: set on Choose through the asking window's own call, never previewed).
//
// What it lists is the inventory as classic's picker filters it (the slot's asset type, the immediate permission filter,
// sstexpick::needsCopyTransfer), with Recent (the last 24 chosen, the NewUIPickerRecent setting), On this object (what
// the selected faces carry) and Favorites (the inventory's favorites) above the folders; On disk is classic's Local (the
// local bitmap and local material managers: Add, Remove, Upload, their live reload), Bake its Bake on Mesh channels,
// Pick from world its pipette (LLToolPipette). Thumbnails are the inventory's own (LLViewerInventoryItem::
// getThumbnailUUID: a texture's own picture, a material's thumbnail) drawn as resident viewer images through the
// atlas's lease pool (SSRmlUiAtlas::viewerImageSource), a page at a time. The faces are never touched here: the request's
// preview, revert and choose (the face model's calls, SLFaceEdit) do it, as classic's live preview and Cancel do.
// The rules are ssnewuitexpickerrules.h (host-tested), the document SSNewUITexPickerDocs::kTexPickerRml, its model
// ssnewuitexpickerview.h.
#include "llviewerprecompiledheaders.h"

#include "ssnewuitexpicker.h"
#include "ssnewuicolorpicker.h" // ssNewUIPipetteOwner
#include "ssnewuiwindow.h"
#include "ssnewuiwindowroute.h"
#include "ssnewuitexpickerdocs.h"
#include "ssnewuitexpickerview.h"
#include "ssrmluiatlas.h"

#include "llagent.h"
#include "llcallbacklist.h"
#include "llclipboard.h"
#include "llfilepicker.h"
#include "llfetchedgltfmaterial.h"
#include "llfloaterreg.h"
#include "llgltfmaterial.h"
#include "llgltfmateriallist.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llinventoryobserver.h"
#include "lllocalbitmaps.h"
#include "lllocalgltfmaterials.h"
#include "llmaterial.h"
#include "llmaterialeditor.h"
#include "llselectmgr.h"
#include "lltextureentry.h"
#include "lltimer.h"
#include "lltoolmgr.h"
#include "lltoolpipette.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewerinventory.h"
#include "llviewermenufile.h"
#include "llviewerobject.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>

#include <boost/signals2/connection.hpp>

#include <algorithm>
#include <map>
#include <memory>
#include <set>

namespace
{
using sstexpick::Slot;
using sstexpick::Source;

constexpr char kKind[]        = "texpicker";
constexpr char kRecentSetting[] = "NewUIPickerRecent";
constexpr char kGridSetting[]   = "NewUIPickerGrid";
constexpr F64  kThumbPeriod   = 0.5; // the shown thumbnails' leases touched (the atlas lets an unused one go after 30 s)
constexpr F64  kScanSettle    = 1.0; // inventory changes gathered at most once a second
constexpr float kTileDp = 82.f, kRowDp = 22.f, kNowDp = 26.f;

enum class Place
{
    Recent,
    Object,
    Favorites,
    Folder
};

// An inventory item the slot takes and may put on the faces.
struct Item
{
    LLUUID          item, asset, thumb;
    std::string     name;
    int             folder = -1;
    sstexpick::Perm perm;
    bool            favorite = false;
};

// What a tile stands for: an inventory item, a texture or material on the object, a local file, a Bake channel or one
// of Now's buttons.
struct Pick
{
    LLUUID          asset, item, thumb, tracking;
    std::string     name, path, tip, file;
    sstexpick::Perm perm;
    bool            inInventory = false, local = false, meshOwned = false;
    S32             index = -1;
    bool same(const Pick& o) const { return asset == o.asset && item == o.item && tracking == o.tracking && name == o.name; }
};

const LLUUID& bakeId(int i)
{
    static const LLUUID* const kIds[] = { &IMG_USE_BAKED_HEAD,    &IMG_USE_BAKED_UPPER,   &IMG_USE_BAKED_LOWER, &IMG_USE_BAKED_EYES,
                                          &IMG_USE_BAKED_SKIRT,   &IMG_USE_BAKED_HAIR,    &IMG_USE_BAKED_LEFTARM, &IMG_USE_BAKED_LEFTLEG,
                                          &IMG_USE_BAKED_AUX1,    &IMG_USE_BAKED_AUX2,    &IMG_USE_BAKED_AUX3 };
    return i >= 0 && i < int(std::size(kIds)) ? *kIds[i] : LLUUID::null;
}

bool settingOn(const char* name, bool fallback)
{
    return gSavedSettings.controlExists(name) ? bool(gSavedSettings.getBOOL(name)) : fallback;
}

class TexPickWindow;
TexPickWindow* findPicker();

// Inventory changes: the lists are gathered again (at most once a second) while the picker is open.
class InvWatch final : public LLInventoryObserver
{
public:
    bool dirty = false;
    void changed(U32 mask) override
    {
        if (mask & (ADD | REMOVE | STRUCTURE | LABEL | INTERNAL))
            dirty = true;
    }
};

class TexPickWindow final : public SSNewUIWindow
{
public:
    TexPickWindow()
    {
        mV.grid = settingOn(kGridSetting, true);
        gInventory.addObserver(&mWatch);
        mBitmaps = LLLocalBitmapMgr::getInstance()->setUnitsChangedCallback([]() { if (TexPickWindow* w = findPicker()) w->mDiskDirty = true; });
        mMaterials = LLLocalGLTFMaterialMgr::getInstance()->setUnitsChangedCallback([]() { if (TexPickWindow* w = findPicker()) w->mDiskDirty = true; });
    }
    ~TexPickWindow() override
    {
        if (!mClosed)
            leave(false);
        if (gInventory.containsObserver(&mWatch))
            gInventory.removeObserver(&mWatch);
    }

    const char* rml() const override { return SSNewUITexPickerDocs::kTexPickerRml; }
    const char* model() const override { return "texpick"; }
    const char* openField() const override { return "tp-find"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return sstexpickv::bind(m, mV, mEvents.dispatcher());
    }

    // A request: the one open before it is answered as a Cancel (its faces put back), then this one shows.
    void setRequest(SSTexPickRequest request)
    {
        if (mHasRequest)
        {
            revertPreview();
            if (mReq.asking)
                mReq.asking(false);
        }
        mReq        = std::move(request);
        mHasRequest = true;
        mClosed     = false; // (asked again before a Choose's close ran: it stays open for this one)
        mPreviewed  = false;
        mHasChosen  = false;
        mChosen     = Pick{};
        mPages      = 1;
        mSource     = sstexpick::startSource(mReq.slot, mReq.allBaked);
        mV.query.clear();
        mQuery.clear();
        mV.keyOn = false;
        mV.material = sstexpick::isMaterial(mReq.slot);
        if (mReq.asking)
            mReq.asking(true);
        loadRecent();
        scan();
        placeStart();
        rebuild();
        for (const char* v : { "material", "query", "keyOn" })
            dirty(v);
    }

    bool sync(F64 now) override
    {
        if (mClosed || !mHasRequest)
            return false;
        setTitle(mReq.title.empty() ? std::string(sstexpick::slotTitle(mReq.slot)) : mReq.title);
        setHeadStatus(mReq.subject);
        if (mReq.valid && !mReq.valid()) // (another selection: the choice and its preview were for the faces that went)
        {
            mPreviewed = false;
            leave(true);
            return false;
        }
        if (mWatch.dirty && now >= mNextScan)
        {
            mWatch.dirty = false;
            mNextScan    = now + kScanSettle;
            scan();
            rebuild();
        }
        if (mDiskDirty && mSource == Source::OnDisk)
        {
            mDiskDirty = false;
            rebuild();
        }
        if (mV.query != mQuery) // (typed: the search runs on every folder at once)
        {
            mQuery = mV.query;
            mPages = 1;
            rebuild();
        }
        set(mV.picking, piping(), "picking");
        if (now >= mNextThumbs)
        {
            mNextThumbs = now + kThumbPeriod;
            refreshThumbs();
        }
        return false;
    }

    bool onReturn(Rml::Element* field, MASK) override
    {
        if (field && field->GetId() == "tp-key")
        {
            useKey();
            return true;
        }
        return false;
    }

    void onClosed() override { leave(false); }

    // The ... menu's own rows (decision 32): the key, Show in Inventory.
    std::vector<WhereRow> whereRows() override
    {
        std::vector<WhereRow> rows;
        if (!mHasRequest)
            return rows;
        const bool item = mHasChosen && mChosen.inInventory;
        for (const sstexpick::MoreRow& m : sstexpick::moreRows(mReq.slot, mHasChosen && sstexpick::canCopyKey(mChosen.perm, mChosen.inInventory), item))
        {
            WhereRow r;
            r.label     = m.label;
            r.off       = !m.on;
            const sstexpick::MoreAct act = m.act;
            r.run = [act]()
            {
                if (TexPickWindow* w = findPicker())
                    w->more(act);
            };
            rows.push_back(std::move(r));
        }
        return rows;
    }

    // The asking window went: the faces put back, the picker closes.
    void dismiss()
    {
        if (mClosed)
            return;
        revertPreview();
        leave(true);
    }

    // A face clicked with Pick from world (classic's onTextureSelect): its texture, when you have it in your inventory with
    // copy (and what the filter asks), becomes the choice.
    void onPipette(const LLTextureEntry& te)
    {
        if (mClosed || !mHasRequest || sstexpick::isMaterial(mReq.slot) || ssNewUIPipetteOwner() != this)
            return;
        const int at = itemForAsset(te.getID(), true);
        if (at < 0)
        {
            LLToolPipette::getInstance()->setResult(false, LLTrans::getString("InventoryNoTexture"));
            return;
        }
        LLToolPipette::getInstance()->setResult(true, "");
        mSource = Source::Inventory;
        mV.query.clear();
        mQuery.clear();
        dirty("query");
        showFolder(mItems[size_t(at)].folder);
        choosePick(pickOf(mItems[size_t(at)]));
        rebuild();
    }

    bool mDiskDirty = false;

    // The eyedropper is on and this picker turned it on (the color picker shares classic's pipette).
    bool piping() const
    {
        return LLToolMgr::instanceExists() && LLToolMgr::getInstance()->getCurrentTool() == LLToolPipette::getInstance() && ssNewUIPipetteOwner() == this;
    }
    void stopPipette()
    {
        if (ssNewUIPipetteOwner() != this)
            return;
        ssNewUIPipetteOwner() = nullptr;
        if (LLToolMgr::instanceExists() && LLToolMgr::getInstance()->getCurrentTool() == LLToolPipette::getInstance())
            LLToolMgr::getInstance()->clearTransientTool();
    }
    bool leaving() const { return mClosed; }
    bool askedBy(const std::string& owner) const { return mHasRequest && mReq.owner == owner; }

private:
    template <typename T> void set(T& field, const T& value, const char* name)
    {
        if (field == value)
            return;
        field = value;
        dirty(name);
    }

    float ratio() const
    {
        const float r = doc && doc->GetContext() ? doc->GetContext()->GetDensityIndependentPixelRatio() : 1.f;
        return r > 0.f ? r : 1.f;
    }

    // The places above the folders, in the side's order (On this object only for faces).
    std::vector<Place> placeList() const
    {
        if (sstexpick::onObject(mReq.slot))
            return { Place::Recent, Place::Object, Place::Favorites };
        return { Place::Recent, Place::Favorites };
    }
    bool needsCT() const { return sstexpick::needsCopyTransfer(mReq.slot, mReq.attachment, gAgent.isGodlike()); }
    bool canPreviewNow() const { return sstexpick::canPreview(mReq.slot, mReq.currentSame) && bool(mReq.preview); }
    bool previewOn() const { return canPreviewNow() && settingOn("TextureLivePreview", true); }

    // ---- the inventory, as classic's picker filters it ----
    int rootFolder()
    {
        if (mRootFolder < 0)
        {
            sstexpick::Folder f;
            f.name = "My Inventory";
            mRootFolder = int(mFolders.size());
            mFolders.push_back(f);
        }
        return mRootFolder;
    }
    int folderOf(const LLUUID& id, int depth = 0)
    {
        const LLUUID& root = gInventory.getRootFolderID();
        const LLUUID& lib  = gInventory.getLibraryRootFolderID();
        if (id.isNull() || depth > 64)
            return -1;
        if (id == root)
            return rootFolder();
        const auto it = mFolderIndex.find(id);
        if (it != mFolderIndex.end())
            return it->second;
        LLViewerInventoryCategory* cat = gInventory.getCategory(id);
        if (!cat)
            return -1;
        const LLUUID parentId = cat->getParentUUID();
        const int parent = (id == lib || parentId == root || parentId.isNull()) ? -1 : folderOf(parentId, depth + 1);
        sstexpick::Folder f;
        f.name    = id == lib ? std::string("Library") : cat->getName();
        f.parent  = parent;
        f.library = mScanningLibrary;
        const int index = int(mFolders.size());
        mFolders.push_back(f);
        mFolderIndex[id] = index;
        mFolderIds.resize(mFolders.size());
        mFolderIds[size_t(index)] = id;
        return index;
    }

    void scan()
    {
        const LLUUID keepFolder = mFolder >= 0 && mFolder < int(mFolderIds.size()) ? mFolderIds[size_t(mFolder)] : LLUUID::null;
        std::set<LLUUID> keepOpen;
        for (int o : mOpen)
            if (o >= 0 && o < int(mFolderIds.size()))
                keepOpen.insert(mFolderIds[size_t(o)]);
        mItems.clear();
        mFolders.clear();
        mFolderIndex.clear();
        mFolderIds.clear();
        mNames.clear();
        mRootFolder = -1;
        mHidden     = 0;
        const bool needCT = needsCT();
        const bool material = sstexpick::isMaterial(mReq.slot);
        const LLAssetType::EType type = material ? LLAssetType::AT_MATERIAL : LLAssetType::AT_TEXTURE;
        for (const LLUUID& root : { gInventory.getRootFolderID(), gInventory.getLibraryRootFolderID() })
        {
            if (root.isNull())
                continue;
            mScanningLibrary = root == gInventory.getLibraryRootFolderID();
            LLInventoryModel::cat_array_t  cats;
            LLInventoryModel::item_array_t items;
            LLIsType is(type);
            gInventory.collectDescendentsIf(root, cats, items, LLInventoryModel::EXCLUDE_TRASH, is);
            for (const LLPointer<LLViewerInventoryItem>& it : items)
            {
                if (it.isNull())
                    continue;
                LLUUID asset = it->getAssetUUID();
                if (material && asset.isNull())
                    asset = BLANK_MATERIAL_ASSET_ID; // (classic: an item with no asset is a valid blank material)
                if (!mNames.count(asset))
                    mNames[asset] = it->getName();
                const U32 mask = it->getPermissions().getMaskOwner();
                sstexpick::Perm p;
                p.copy     = (mask & PERM_COPY) != 0;
                p.modify   = (mask & PERM_MODIFY) != 0;
                p.transfer = (mask & PERM_TRANSFER) != 0;
                if (!sstexpick::allowed(p, needCT))
                {
                    ++mHidden;
                    continue;
                }
                Item x;
                x.item     = it->getUUID();
                x.asset    = asset;
                x.thumb    = it->getThumbnailUUID();
                x.name     = it->getName();
                x.perm     = p;
                x.favorite = it->getIsFavorite();
                x.folder   = it->getParentUUID() == gInventory.getRootFolderID() ? rootFolder() : folderOf(it->getParentUUID());
                if (x.folder >= 0)
                    ++mFolders[size_t(x.folder)].direct;
                mItems.push_back(std::move(x));
            }
        }
        mScanningLibrary = false;
        mFolderIds.resize(mFolders.size());
        sstexpick::sumTotals(mFolders);
        std::sort(mItems.begin(), mItems.end(), [](const Item& a, const Item& b) { return sstexpick::nameLess(a.name, b.name); });
        mByItem.clear();
        for (size_t i = 0; i < mItems.size(); ++i)
            mByItem[mItems[i].item] = int(i);
        mOpen.clear();
        for (size_t i = 0; i < mFolderIds.size(); ++i)
            if (keepOpen.count(mFolderIds[i]))
                mOpen.insert(int(i));
        const auto kept = mFolderIndex.find(keepFolder);
        mFolder = kept != mFolderIndex.end() ? kept->second : (mFolder == mRootFolder ? mRootFolder : -1);
        if (mPlace == Place::Folder && mFolder < 0)
            mPlace = Place::Recent;
    }

    // The first item with this asset that may go on the faces (`copyOnly`: and with copy, as classic's pipette asks); -1 none.
    int itemForAsset(const LLUUID& asset, bool copyOnly) const
    {
        for (size_t i = 0; i < mItems.size(); ++i)
            if (mItems[i].asset == asset && (!copyOnly || mItems[i].perm.copy))
                return int(i);
        return -1;
    }

    Pick pickOf(const Item& x) const
    {
        Pick p;
        p.asset       = x.asset;
        p.item        = x.item;
        p.thumb       = x.thumb;
        p.name        = x.name;
        p.perm        = x.perm;
        p.inInventory = true;
        p.path        = sstexpick::pathText(mFolders, x.folder);
        p.tip         = p.path.empty() ? p.name : p.name + "\n" + p.path;
        return p;
    }

    // ---- where it opens: the folder of what the faces have, else Recent, else the first folder ----
    void showFolder(int folder)
    {
        mPlace  = Place::Folder;
        mFolder = folder;
        mPages  = 1;
        for (int at = folder; at >= 0 && at < int(mFolders.size()); at = mFolders[size_t(at)].parent)
            mOpen.insert(at);
    }
    void placeStart()
    {
        const int at = mReq.currentSame && mReq.current.notNull() ? itemForAsset(mReq.current, false) : -1;
        if (at >= 0 && mItems[size_t(at)].folder >= 0)
        {
            showFolder(mItems[size_t(at)].folder);
            return;
        }
        if (!recentPicks().empty())
        {
            mPlace = Place::Recent;
            return;
        }
        const std::vector<sstexpick::TreeRow> rows = sstexpick::treeRows(mFolders, mOpen);
        if (!rows.empty())
            showFolder(rows.front().folder);
        else
            mPlace = Place::Recent;
    }

    // ---- Recent (kept between sessions) ----
    const char* recentKey() const { return sstexpick::isMaterial(mReq.slot) ? "material" : "texture"; }
    void loadRecent()
    {
        mRecent.clear();
        if (!gSavedSettings.controlExists(kRecentSetting))
            return;
        const LLSD all = gSavedSettings.getLLSD(kRecentSetting);
        const LLSD list = all.has(recentKey()) ? all[recentKey()] : LLSD();
        for (LLSD::array_const_iterator it = list.beginArray(); it != list.endArray(); ++it)
            if (mRecent.size() < sstexpick::kRecentMax)
                mRecent.push_back(it->asString());
    }
    void saveRecent()
    {
        if (!gSavedSettings.controlExists(kRecentSetting))
            return;
        LLSD all = gSavedSettings.getLLSD(kRecentSetting);
        if (!all.isMap())
            all = LLSD::emptyMap();
        LLSD list = LLSD::emptyArray();
        for (const std::string& k : mRecent)
            list.append(k);
        all[recentKey()] = list;
        gSavedSettings.setLLSD(kRecentSetting, all);
    }
    std::vector<Pick> recentPicks() const
    {
        std::vector<Pick> out;
        for (const std::string& k : mRecent)
        {
            const auto at = mByItem.find(LLUUID(k));
            if (at != mByItem.end())
                out.push_back(pickOf(mItems[size_t(at->second)]));
        }
        return out;
    }

    // ---- On this object: what the selected faces carry ----
    std::vector<Pick> objectPicks() const
    {
        std::set<LLUUID> ids;
        const bool material = sstexpick::isMaterial(mReq.slot);
        LLObjectSelectionHandle sel = LLSelectMgr::getInstance()->getSelection();
        for (LLObjectSelection::iterator it = sel->begin(); it != sel->end() && ids.size() < 256; ++it)
        {
            LLViewerObject* o = (*it)->getObject();
            if (!o)
                continue;
            for (S32 te = 0; te < (S32)o->getNumTEs(); ++te)
            {
                if (material)
                {
                    ids.insert(o->getRenderMaterialID(te));
                    continue;
                }
                const LLTextureEntry* tep = o->getTE(te);
                if (!tep)
                    continue;
                ids.insert(tep->getID());
                if (const LLMaterial* mp = tep->getMaterialParams().get())
                {
                    ids.insert(mp->getNormalID());
                    ids.insert(mp->getSpecularID());
                }
                if (const LLGLTFMaterial* gm = tep->getGLTFRenderMaterial())
                    for (const LLUUID& t : gm->mTextureId)
                        ids.insert(t);
            }
        }
        ids.erase(LLUUID::null);
        std::vector<Pick> out;
        const bool needCT = needsCT();
        for (const LLUUID& id : ids)
        {
            const int at = itemForAsset(id, false);
            if (at >= 0)
            {
                out.push_back(pickOf(mItems[size_t(at)]));
                continue;
            }
            if (needCT) // (not in your inventory: nothing says it may go on these faces)
                continue;
            Pick p;
            p.asset = id;
            p.thumb = material ? LLUUID::null : id;
            const auto n = mNames.find(id);
            p.name = n != mNames.end() ? n->second : std::string(material ? "Material on this object" : "Texture on this object");
            p.tip  = p.name;
            out.push_back(p);
        }
        std::sort(out.begin(), out.end(), [](const Pick& a, const Pick& b) { return sstexpick::nameLess(a.name, b.name); });
        return out;
    }

    // ---- On disk (classic's Local) ----
    std::vector<Pick> diskPicks() const
    {
        std::vector<Pick> out;
        std::set<LLUUID> seen;
        if (sstexpick::isMaterial(mReq.slot))
        {
            LLLocalGLTFMaterialMgr* mgr = LLLocalGLTFMaterialMgr::getInstance();
            for (const std::string& file : mgr->getFilenames())
                for (bool mesh : { false, true })
                {
                    std::vector<LLUUID> ids;
                    mgr->getTrackingIDs(file, ids, mesh);
                    for (const LLUUID& id : ids)
                    {
                        if (!seen.insert(id).second)
                            continue;
                        Pick p;
                        p.local     = true;
                        p.meshOwned = mesh;
                        p.tracking  = id;
                        p.asset     = mgr->getWorldID(id);
                        std::string fn;
                        S32 index = -1;
                        mgr->getFilenameAndIndex(id, fn, index);
                        p.file  = file;
                        p.index = index;
                        p.name  = sstexpick::fileName(file) + (ids.size() > 1 ? llformat(" #%d", index + 1) : std::string());
                        p.tip   = file;
                        out.push_back(p);
                    }
                }
        }
        else
        {
            LLLocalBitmapMgr* mgr = LLLocalBitmapMgr::getInstance();
            for (const std::string& file : mgr->getFilenames())
                for (bool mesh : { false, true })
                {
                    const LLUUID id = mgr->getUnitID(file, mesh);
                    if (id.isNull() || !seen.insert(id).second)
                        continue;
                    Pick p;
                    p.local     = true;
                    p.meshOwned = mesh;
                    p.tracking  = id;
                    p.asset     = mgr->getWorldID(id);
                    p.thumb     = p.asset;
                    p.file      = file;
                    p.name      = sstexpick::fileName(file);
                    p.tip       = file;
                    out.push_back(p);
                }
        }
        std::sort(out.begin(), out.end(), [](const Pick& a, const Pick& b) { return sstexpick::nameLess(a.name, b.name); });
        return out;
    }

    // ---- what the right column lists now ----
    void rebuild()
    {
        mList.clear();
        std::vector<std::string> crumbs;
        std::string where, empty;
        const Slot slot = mReq.slot;
        if (mSource == Source::Bake)
        {
            for (int i = 0; i < sstexpick::kBakeCount; ++i)
            {
                Pick p;
                p.asset = bakeId(i);
                p.name  = sstexpick::kBakes[i].label;
                p.tip   = sstexpick::kBakes[i].code;
                mList.push_back(p);
            }
            where = "Bake on Mesh: the wearer's baked appearance";
        }
        else if (mSource == Source::OnDisk)
        {
            mList = diskPicks();
            where = mList.empty() ? std::string() : sstexpick::countLine(int(mList.size()), slot) + " on this computer";
            empty = sstexpick::isMaterial(slot) ? "No material files yet. Add a .gltf or .glb file: it updates on the faces when the file changes."
                                                : "No image files yet. Add one: it updates on the faces when the file changes.";
        }
        else if (sstexpick::hasQuery(mQuery))
        {
            std::vector<int> folders;
            for (const Item& x : mItems)
                if (sstexpick::matches(x.name, mQuery))
                {
                    mList.push_back(pickOf(x));
                    folders.push_back(x.folder);
                }
            where = sstexpick::foundLine(int(mList.size()), sstexpick::folderCount(folders));
            empty = std::string("No ") + sstexpick::noun(slot, true) + " you can use here have that name.";
        }
        else
        {
            switch (mPlace)
            {
            case Place::Recent:
                mList = recentPicks();
                crumbs.push_back("Recent");
                empty = std::string("The ") + sstexpick::noun(slot, true) + " you choose show here, the last one first.";
                break;
            case Place::Object:
                mList = objectPicks();
                crumbs.push_back("On this object");
                empty = std::string("Nothing on the selected faces that can go here.");
                break;
            case Place::Favorites:
                for (const Item& x : mItems)
                    if (x.favorite)
                        mList.push_back(pickOf(x));
                crumbs.push_back("Favorites");
                empty = std::string("Your favorite ") + sstexpick::noun(slot, true) + " show here (Inventory: Add to Favorites).";
                break;
            case Place::Folder:
                if (mFolder >= 0 && mFolder < int(mFolders.size()))
                {
                    const bool below = sstexpick::listsBelow(mFolders[size_t(mFolder)]);
                    for (const Item& x : mItems)
                        if (below ? sstexpick::isUnder(mFolders, x.folder, mFolder) : x.folder == mFolder)
                            mList.push_back(pickOf(x));
                    crumbs = sstexpick::pathNames(mFolders, mFolder);
                }
                empty = std::string("No ") + sstexpick::noun(slot, true) + " here.";
                break;
            }
            where = sstexpick::countLine(int(mList.size()), slot);
        }
        set(mV.crumbs, crumbs, "crumbs");
        set(mV.where, where, "where");
        set(mV.empty, empty, "empty");
        showSides();
        showTiles();
        showNow();
    }

    void showSides()
    {
        const Slot slot = mReq.slot;
        std::vector<sstexpickv::Seg> sources;
        for (Source s : sstexpick::sources(slot))
        {
            sstexpickv::Seg g;
            g.label = sstexpick::sourceLabel(s);
            g.on    = s == mSource;
            g.tip   = s == Source::OnDisk ? (sstexpick::isMaterial(slot) ? "Material files on this computer (.gltf, .glb)" : "Image files on this computer")
                    : s == Source::Bake   ? "The wearer's baked appearance (Bake on Mesh)"
                                          : "Your inventory and the Library";
            sources.push_back(g);
        }
        set(mV.sources, sources, "sources");
        set(mV.pickShown, sstexpick::pickFromWorld(slot) && mSource == Source::Inventory, "pickShown");
        set(mV.restrict, mSource == Source::Inventory && needsCT() ? sstexpick::restrictionLine(slot, mReq.attachment, mHidden) : std::string(), "restrict");
        set(mV.side, mSource == Source::Inventory, "side");
        set(mV.disk, mSource == Source::OnDisk, "disk");
        set(mV.diskSel, mHasChosen && mChosen.local && !mChosen.meshOwned, "diskSel");
        set(mV.diskUpload, mHasChosen && mChosen.local, "diskUpload");

        const bool searching = sstexpick::hasQuery(mQuery);
        auto count = [](size_t n) { return n ? std::to_string(n) : std::string(); };
        size_t favorites = 0;
        for (const Item& x : mItems)
            favorites += x.favorite ? 1 : 0;
        std::vector<sstexpickv::Row> places;
        for (Place at : placeList())
        {
            const bool on = !searching && mPlace == at;
            if (at == Place::Recent)
                places.push_back({ "Recent", count(recentPicks().size()), "recent", 0, false, false, on });
            else if (at == Place::Object)
                places.push_back({ "On this object", count(objectPicks().size()), "object", 0, false, false, on });
            else if (at == Place::Favorites)
                places.push_back({ "Favorites", count(favorites), "fav", 0, false, false, on });
        }
        set(mV.places, places, "places");

        mTree = sstexpick::treeRows(mFolders, mOpen);
        std::vector<sstexpickv::Row> tree;
        for (const sstexpick::TreeRow& r : mTree)
        {
            const sstexpick::Folder& f = mFolders[size_t(r.folder)];
            sstexpickv::Row row;
            row.label  = f.name;
            row.count  = r.count > 0 ? std::to_string(r.count) : std::string();
            row.icon   = f.library && f.parent < 0 ? "library" : "folder";
            row.depth  = r.depth;
            row.twisty = r.twisty;
            row.open   = r.open;
            row.on     = !searching && mPlace == Place::Folder && mFolder == r.folder;
            tree.push_back(row);
        }
        set(mV.tree, tree, "tree");

        const bool canPrev = canPreviewNow();
        set(mV.preview, settingOn("TextureLivePreview", true), "preview");
        set(mV.previewOff, !canPrev, "previewOff");
        set(mV.faces, !sstexpick::isPicture(mReq.slot), "faces");
        set(mV.previewTip,
            canPrev ? std::string("Show the choice on the faces before you choose it; Cancel puts them back")
                    : std::string("These faces have different maps, so they show the choice once you choose it"),
            "previewTip");
        set(mV.canChoose, mHasChosen, "canChoose");
    }

    // The thumbnail's decorator for `id` ("none" until it is resident): a page's tiles only, their leases kept while
    // shown and let go once not.
    std::string thumb(const LLUUID& id) const
    {
        const auto it = id.isNull() ? mThumbs.end() : mThumbs.find(id);
        return it != mThumbs.end() && !it->second.empty() ? "llphoto('" + it->second + "')" : std::string("none");
    }
    // A material with no picture of its own shows its base color texture, tinted by its base color factor (classic's
    // material swatch without UIPreviewMaterial): the material is loaded through the GLTF material list for the shown
    // tiles and Now only, once, and what the picture needs kept by asset.
    struct MatPic
    {
        LLPointer<LLFetchedGLTFMaterial> mat; // (held while it loads)
        LLUUID                           tex;
        std::string                      tint = "#ffffff";
        bool                             done = false;
    };
    void wantMat(const LLUUID& asset, bool& changed)
    {
        if (asset.isNull() || asset == BLANK_MATERIAL_ASSET_ID)
            return;
        MatPic& m = mMats[asset];
        if (m.done)
            return;
        if (!m.mat)
            m.mat = gGLTFMaterialList.getMaterial(asset);
        if (m.mat && m.mat->isFetching())
            return;
        m.done = true;
        if (m.mat && m.mat->isLoaded())
        {
            m.tex = m.mat->mTextureId[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR];
            const LLColor4 c = srgbColor4(m.mat->mBaseColor);
            m.tint = sstexpick::tintText(c.mV[VRED], c.mV[VGREEN], c.mV[VBLUE]);
        }
        m.mat = nullptr;
        changed = true;
    }
    const MatPic* matOf(const Pick& p) const
    {
        if (p.thumb.notNull() || p.local || !sstexpick::isMaterial(mReq.slot))
            return nullptr;
        const auto it = mMats.find(p.asset);
        return it != mMats.end() && it->second.done && it->second.tex.notNull() ? &it->second : nullptr;
    }
    // A tile's picture: its own, else (a material) its base color texture once the material has loaded.
    LLUUID picOf(const Pick& p) const
    {
        const MatPic* m = matOf(p);
        return m ? m->tex : p.thumb;
    }
    std::string tintOf(const Pick& p) const
    {
        const MatPic* m = matOf(p);
        return m ? m->tint : std::string("#ffffff");
    }
    void refreshThumbs()
    {
        std::map<LLUUID, std::pair<float, bool>> want; // id -> (size, local)
        const size_t shown = size_t(sstexpick::shown(int(mList.size()), mPages));
        const float tileDp = mV.grid && mSource != Source::Bake ? kTileDp : kRowDp;
        bool matsChanged = false;
        if (sstexpick::isMaterial(mReq.slot))
        {
            for (size_t i = 0; i < shown && i < mList.size(); ++i)
                if (mList[i].thumb.isNull() && !mList[i].local)
                    wantMat(mList[i].asset, matsChanged);
            if (mReq.currentSame && mNowThumb.isNull())
                wantMat(mReq.current, matsChanged);
            if (matsChanged)
                showNow(); // (Now's picture: the material's texture from now on)
        }
        for (size_t i = 0; i < shown && i < mList.size(); ++i)
        {
            const LLUUID pic = picOf(mList[i]);
            if (pic.notNull())
                want[pic] = { tileDp, mList[i].local };
        }
        if (mNowThumb.notNull())
            want.emplace(mNowThumb, std::make_pair(kNowDp, false));
        bool changed = false;
        std::map<LLUUID, std::string> next;
        for (const auto& [id, how] : want)
        {
            LLViewerTexture* tex = nullptr;
            if (how.second)
                tex = gTextureList.findImage(id, TEX_LIST_STANDARD);
            else
                tex = LLViewerTextureManager::getFetchedTexture(id, FTT_DEFAULT, true, LLGLTexture::BOOST_THUMBNAIL);
            const F32 area = how.first * how.first * ratio() * ratio();
            std::string src = tex ? SSRmlUiAtlas::instance().viewerImageSource(tex, area) : std::string();
            const auto old = mThumbs.find(id);
            if (src.empty() && old != mThumbs.end() && !old->second.empty() && SSRmlUiAtlas::instance().touchViewerImageSource(old->second, area))
                src = old->second; // (the one shown stays while a sharper one loads)
            if (old == mThumbs.end() || old->second != src)
                changed = true;
            next[id] = src;
        }
        for (const auto& [id, src] : mThumbs)
            if (!next.count(id) && !src.empty())
            {
                SSRmlUiAtlas::instance().forgetViewerImageSource(src);
                changed = true;
            }
        mThumbs.swap(next);
        if (changed || matsChanged)
        {
            showTiles();
            showNow();
        }
    }
    void forgetThumbs()
    {
        for (const auto& [id, src] : mThumbs)
            if (!src.empty())
                SSRmlUiAtlas::instance().forgetViewerImageSource(src);
        mThumbs.clear();
    }

    void showTiles()
    {
        const bool material = sstexpick::isMaterial(mReq.slot);
        const bool grid = mV.grid && mSource != Source::Bake;
        const int shown = sstexpick::shown(int(mList.size()), mPages);
        std::vector<sstexpickv::Tile> tiles;
        for (int i = 0; i < shown; ++i)
        {
            const Pick& p = mList[size_t(i)];
            sstexpickv::Tile t;
            t.name   = p.name;
            t.path   = sstexpick::hasQuery(mQuery) || !grid ? p.path : std::string();
            t.tip    = p.tip;
            t.now    = mReq.currentSame && p.asset.notNull() && p.asset == mReq.current;
            t.on     = mHasChosen && p.same(mChosen);
            t.pic    = thumb(picOf(p));
            t.tint   = tintOf(p);
            t.sphere = material && t.pic == "none";
            tiles.push_back(t);
        }
        set(mV.tiles, tiles, "tiles");
        const int left = sstexpick::moreLeft(int(mList.size()), mPages);
        set(mV.more, left > 0 ? llformat("Show %d more", std::min(left, sstexpick::kPage)) : std::string(), "more");
        std::string detail;
        if (mHasChosen)
        {
            int w = 0, h = 0;
            if (!material && mChosen.asset.notNull() && !mChosen.local)
                if (LLViewerFetchedTexture* tex = gTextureList.findImage(mChosen.asset, TEX_LIST_STANDARD))
                {
                    w = tex->getFullWidth();
                    h = tex->getFullHeight();
                }
            detail = sstexpick::detailLine(mChosen.name, w, h, mChosen.inInventory ? sstexpick::permWords(mChosen.perm) : mChosen.tip);
        }
        set(mV.detail, detail, "detail");
    }

    // Now: what the faces have and the slot's buttons (one already on the faces greys, as classic's).
    std::string nameOf(const LLUUID& id) const
    {
        if (!mReq.currentSame)
            return "mixed";
        if (id.isNull())
            return "None";
        if (id == mReq.blankId)
            return "Blank";
        if (id == mReq.transparentId)
            return "Transparent";
        for (int i = 0; i < sstexpick::kBakeCount; ++i)
            if (id == bakeId(i))
                return std::string("Bake: ") + sstexpick::kBakes[i].label;
        const auto n = mNames.find(id);
        if (n != mNames.end())
            return n->second;
        if (id == mReq.defaultId)
            return "Default";
        return sstexpick::isMaterial(mReq.slot) ? "Material" : "Texture";
    }
    void showNow()
    {
        const bool material = sstexpick::isMaterial(mReq.slot);
        const LLUUID cur = mReq.currentSame ? mReq.current : LLUUID::null;
        mNowThumb.setNull();
        std::string nowTint = "#ffffff";
        if (cur.notNull())
        {
            if (material)
            {
                const int at = itemForAsset(cur, false);
                if (at >= 0)
                    mNowThumb = mItems[size_t(at)].thumb;
                Pick p;
                p.asset = cur;
                p.thumb = mNowThumb;
                mNowThumb = picOf(p);
                nowTint   = tintOf(p);
            }
            else
                mNowThumb = cur;
        }
        set(mV.nowName, nameOf(mReq.current), "nowName");
        std::string size;
        if (!material && cur.notNull())
            if (LLViewerFetchedTexture* tex = gTextureList.findImage(cur, TEX_LIST_STANDARD))
                size = sstexpick::sizeText(tex->getFullWidth(), tex->getFullHeight());
        set(mV.nowSize, size, "nowSize");
        set(mV.nowPic, thumb(mNowThumb), "nowPic");
        set(mV.nowTint, nowTint, "nowTint");
        set(mV.nowEmpty, cur.isNull(), "nowEmpty");
        std::vector<sstexpickv::Seg> quick;
        for (sstexpick::Quick q : sstexpick::quickButtons(mReq.slot))
        {
            sstexpickv::Seg g;
            g.label = sstexpick::quickLabel(q);
            const LLUUID id = quickId(q);
            g.off = mReq.currentSame && mReq.current == id;
            g.tip = q == sstexpick::QuickNone ? std::string("No ") + sstexpick::noun(mReq.slot, false) : std::string();
            quick.push_back(g);
        }
        set(mV.quick, quick, "quick");
    }
    LLUUID quickId(sstexpick::Quick q) const
    {
        switch (q)
        {
        case sstexpick::QuickDefault: return mReq.defaultId;
        case sstexpick::QuickBlank: return mReq.blankId;
        case sstexpick::QuickTransparent: return mReq.transparentId;
        case sstexpick::QuickNone: return LLUUID::null;
        }
        return LLUUID::null;
    }

    // ---- choosing ----
    void choosePick(const Pick& p)
    {
        mChosen    = p;
        mHasChosen = true;
        // (classic: a no-copy item is not previewed; it would go into the object as it is applied)
        if (previewOn() && (!p.inInventory || p.perm.copy))
        {
            mReq.preview(p.asset, p.inInventory ? p.item : LLUUID::null);
            mPreviewed = true;
        }
        showSides();
        showTiles();
    }
    void revertPreview()
    {
        if (!mPreviewed)
            return;
        mPreviewed = false;
        if (mReq.revert && (!mReq.valid || mReq.valid()))
            mReq.revert();
    }
    void choose()
    {
        if (!mHasChosen || mClosed)
            return;
        if (mReq.valid && !mReq.valid())
            return;
        if (mReq.choose)
            mReq.choose(mChosen.asset, mChosen.inInventory ? mChosen.item : LLUUID::null);
        if (mChosen.inInventory)
        {
            sstexpick::remember(mRecent, mChosen.item.asString());
            saveRecent();
        }
        mPreviewed = false; // (chosen: nothing to put back)
        leave(true);
    }
    void cancel()
    {
        revertPreview();
        leave(true);
    }

    // The picker goes: the slot no longer outlined, the eyedropper put down, the leases let go; `close` closes the window
    // (at the next idle: the request may come from a click in its own document).
    void leave(bool close)
    {
        if (!mClosed)
        {
            if (!close)
                revertPreview();
            mClosed = true;
            if (mHasRequest && mReq.asking)
                mReq.asking(false);
            stopPipette();
            forgetThumbs();
        }
        if (close)
            doOnIdleOneTime([]()
            {
                if (TexPickWindow* w = findPicker())
                    if (w->leaving())
                        SSNewUIWindows::instance().close(w);
            });
    }

    void more(sstexpick::MoreAct act)
    {
        if (mClosed)
            return;
        switch (act)
        {
        case sstexpick::MoreAct::UseKey:
            mV.keyOn = true;
            mV.keyText.clear();
            mV.keyWhy.clear();
            for (const char* v : { "keyOn", "keyText", "keyWhy" })
                dirty(v);
            break;
        case sstexpick::MoreAct::CopyKey:
            if (mHasChosen && sstexpick::canCopyKey(mChosen.perm, mChosen.inInventory))
            {
                const LLWString text = utf8str_to_wstring(mChosen.asset.asString());
                LLClipboard::instance().copyToClipboard(text, 0, S32(text.size()));
            }
            break;
        case sstexpick::MoreAct::ShowInInventory:
            if (mHasChosen && mChosen.inInventory)
                show_item_original(mChosen.item);
            break;
        }
    }

    void useKey()
    {
        const std::string key = sstexpick::parseKey(mV.keyText);
        if (key.empty())
        {
            set(mV.keyWhy, std::string("Not a key"), "keyWhy");
            return;
        }
        const LLUUID id(key);
        const int at = itemForAsset(id, false);
        if (at < 0 && needsCT())
        {
            set(mV.keyWhy, std::string("Not in your inventory with copy and transfer"), "keyWhy");
            return;
        }
        Pick p;
        if (at >= 0)
            p = pickOf(mItems[size_t(at)]);
        else
        {
            p.asset = id;
            p.thumb = sstexpick::isMaterial(mReq.slot) ? LLUUID::null : id;
            const auto n = mNames.find(id);
            p.name = n != mNames.end() ? n->second : std::string(sstexpick::isMaterial(mReq.slot) ? "Material key" : "Texture key");
            p.tip   = key;
        }
        set(mV.keyOn, false, "keyOn");
        set(mV.keyWhy, std::string(), "keyWhy");
        choosePick(p);
    }

    void addEvents()
    {
        mEvents.guard([this](Rml::Event&) { return !mClosed && mHasRequest; });
        mEvents.on("body", [](Rml::Event&, const ssparts::EvArgs&) {});
        mEvents.onLeft("source", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::vector<Source> s = sstexpick::sources(mReq.slot);
            const int i = a.num(0);
            if (i < 0 || i >= int(s.size()) || s[size_t(i)] == mSource)
                return;
            mSource = s[size_t(i)];
            mPages  = 1;
            stopPipette();
            rebuild();
        });
        mEvents.onLeft("pick", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (piping())
            {
                stopPipette();
                return;
            }
            ssNewUIPipetteOwner() = this; // (the color picker's eyedropper, if on, is this one's now)
            LLToolMgr::getInstance()->setTransientTool(LLToolPipette::getInstance());
        });
        mEvents.onLeft("quick", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::vector<sstexpick::Quick> q = sstexpick::quickButtons(mReq.slot);
            const int i = a.num(0);
            if (i < 0 || i >= int(q.size()))
                return;
            const LLUUID id = quickId(q[size_t(i)]);
            if (mReq.currentSame && mReq.current == id)
                return;
            Pick p;
            p.asset = id;
            p.thumb = sstexpick::isMaterial(mReq.slot) ? LLUUID::null : id;
            p.name  = sstexpick::quickLabel(q[size_t(i)]);
            p.tip   = p.name;
            choosePick(p);
        });
        mEvents.onLeft("view", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const bool grid = a.num(0) == 0;
            if (grid == mV.grid)
                return;
            mV.grid = grid;
            dirty("grid");
            if (gSavedSettings.controlExists(kGridSetting))
                gSavedSettings.setBOOL(kGridSetting, grid);
            showTiles();
            mNextThumbs = 0.0;
        });
        mEvents.onLeft("place", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const std::vector<Place> places = placeList();
            const int i = a.num(0);
            if (i < 0 || i >= int(places.size()))
                return;
            mPlace = places[size_t(i)];
            mPages = 1;
            clearQuery();
            rebuild();
        });
        mEvents.onLeft("twist", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(mTree.size()) || !mTree[size_t(i)].twisty)
                return;
            const int f = mTree[size_t(i)].folder;
            if (mOpen.count(f))
                mOpen.erase(f);
            else
                mOpen.insert(f);
            mTwisted = true; // (the row's own click follows: it does not choose the folder too)
            showSides();
        });
        mEvents.onLeft("folder", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (mTwisted)
            {
                mTwisted = false;
                return;
            }
            const int i = a.num(0);
            if (i < 0 || i >= int(mTree.size()))
                return;
            showFolder(mTree[size_t(i)].folder);
            clearQuery();
            rebuild();
        });
        mEvents.onLeft("crumb", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            if (mPlace != Place::Folder || mFolder < 0 || sstexpick::hasQuery(mQuery))
                return;
            std::vector<int> chain;
            for (int at = mFolder; at >= 0 && at < int(mFolders.size()) && chain.size() < 256; at = mFolders[size_t(at)].parent)
                chain.insert(chain.begin(), at);
            const int i = a.num(0);
            if (i < 0 || i >= int(chain.size()) || chain[size_t(i)] == mFolder)
                return;
            showFolder(chain[size_t(i)]);
            rebuild();
        });
        mEvents.onLeft("tile", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(mList.size()))
                return;
            choosePick(mList[size_t(i)]);
        });
        mEvents.onLeft("tileTwice", [this](Rml::Event&, const ssparts::EvArgs& a)
        {
            const int i = a.num(0);
            if (i < 0 || i >= int(mList.size()))
                return;
            if (!mHasChosen || !mList[size_t(i)].same(mChosen))
                choosePick(mList[size_t(i)]);
            choose();
        });
        mEvents.onLeft("more", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (sstexpick::moreLeft(int(mList.size()), mPages) <= 0)
                return;
            ++mPages;
            showTiles();
            mNextThumbs = 0.0;
        });
        mEvents.onLeft("preview", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!canPreviewNow())
                return;
            const bool on = !settingOn("TextureLivePreview", true);
            gSavedSettings.setBOOL("TextureLivePreview", on); // (classic's own setting: both pickers keep it)
            if (on && mHasChosen && (!mChosen.inInventory || mChosen.perm.copy))
            {
                mReq.preview(mChosen.asset, mChosen.inInventory ? mChosen.item : LLUUID::null);
                mPreviewed = true;
            }
            else if (!on)
                revertPreview();
            showSides();
        });
        mEvents.onLeft("cancel", [this](Rml::Event&, const ssparts::EvArgs&) { cancel(); });
        mEvents.onLeft("choose", [this](Rml::Event&, const ssparts::EvArgs&) { choose(); });
        mEvents.onLeft("add", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            const bool material = sstexpick::isMaterial(mReq.slot);
            LLFilePickerReplyThread::startPicker(
                [](const std::vector<std::string>& files, LLFilePicker::ELoadFilter, LLFilePicker::ESaveFilter)
                {
                    for (const std::string& f : files)
                    {
                        if (f.empty())
                            continue;
                        const std::string ext = sstexpick::extension(f);
                        if (ext == "gltf" || ext == "glb")
                            LLLocalGLTFMaterialMgr::getInstance()->addUnit(f);
                        else
                            LLLocalBitmapMgr::getInstance()->addUnit(f);
                    }
                },
                material ? LLFilePicker::FFLOAD_MATERIAL : LLFilePicker::FFLOAD_IMAGE, true);
        });
        mEvents.onLeft("remove", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mHasChosen || !mChosen.local || mChosen.meshOwned)
                return;
            const LLUUID tracking = mChosen.tracking;
            revertPreview();
            mHasChosen = false;
            mChosen    = Pick{};
            if (sstexpick::isMaterial(mReq.slot))
                LLLocalGLTFMaterialMgr::getInstance()->delUnit(tracking);
            else
                LLLocalBitmapMgr::getInstance()->delUnit(tracking);
            rebuild();
        });
        mEvents.onLeft("upload", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (!mHasChosen || !mChosen.local || mChosen.file.empty())
                return;
            if (sstexpick::isMaterial(mReq.slot))
                LLMaterialEditor::loadMaterialFromFile(mChosen.file, mChosen.index);
            else
                LLFloaterReg::showInstance("upload_image", LLSD(mChosen.file));
        });
        mEvents.onLeft("keyUse", [this](Rml::Event&, const ssparts::EvArgs&) { useKey(); });
        mEvents.onLeft("keyClose", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            set(mV.keyOn, false, "keyOn");
            set(mV.keyWhy, std::string(), "keyWhy");
        });
    }

    void clearQuery()
    {
        if (mV.query.empty() && mQuery.empty())
            return;
        mV.query.clear();
        mQuery.clear();
        dirty("query");
    }

    sstexpickv::View                 mV;
    ssparts::Events                  mEvents;
    SSTexPickRequest                 mReq;
    bool                             mHasRequest = false, mClosed = false, mPreviewed = false, mHasChosen = false, mTwisted = false;
    Pick                             mChosen;
    Source                           mSource = Source::Inventory;
    Place                            mPlace  = Place::Recent;
    int                              mFolder = -1, mPages = 1, mHidden = 0, mRootFolder = -1;
    bool                             mScanningLibrary = false;
    std::string                      mQuery;
    std::vector<Item>                mItems;
    std::vector<sstexpick::Folder>   mFolders;
    std::map<LLUUID, int>            mFolderIndex, mByItem;
    std::vector<LLUUID>              mFolderIds;
    std::map<LLUUID, std::string>    mNames; // every item's name by its asset (hidden ones too): Now's and the object's names
    std::set<int>                    mOpen;
    std::vector<sstexpick::TreeRow>  mTree;
    std::vector<Pick>                mList;
    std::vector<std::string>         mRecent;
    std::map<LLUUID, std::string>    mThumbs; // a shown thumbnail's lease (its atlas source), by texture
    std::map<LLUUID, MatPic>         mMats;   // a shown material's picture, by its asset
    LLUUID                           mNowThumb;
    F64                              mNextThumbs = 0.0, mNextScan = 0.0;
    InvWatch                         mWatch;
    boost::signals2::scoped_connection mBitmaps, mMaterials;
};

TexPickWindow* findPicker()
{
    for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
        if (w && w->kind == kKind)
            if (TexPickWindow* p = dynamic_cast<TexPickWindow*>(w))
                return p;
    return nullptr;
}

void registerKind()
{
    static bool sDone = false;
    if (sDone)
        return;
    sDone = true;
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = "Texture";
    k.place   = { -460.f, 160.f, 600.f, 580.f };
    k.minW    = 520.f;
    k.minH    = 440.f;
    k.multi   = false;
    k.restore = false; // (asked for by a slot: never reopened at login)
    k.make    = [](const std::string&) -> std::unique_ptr<SSNewUIWindow> { return std::make_unique<TexPickWindow>(); };
    SSNewUIWindows::instance().registerKind(k);
    // Pick from world: classic's pipette tells every listener; the open picker takes it.
    LLToolPipette::getInstance()->setToolSelectCallback([](const LLTextureEntry& te)
    {
        if (TexPickWindow* w = findPicker())
            w->onPipette(te);
    });
}

std::unique_ptr<SSTexPickRequest> gPending; // asked inside a click: opened at the next idle

void openNow()
{
    if (!gPending)
        return;
    SSTexPickRequest request = std::move(*gPending);
    gPending.reset();
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssNewUITexPickerOn() || (request.valid && !request.valid()))
        return;
    TexPickWindow* open = findPicker();
    const bool fresh = open == nullptr;
    if (!open)
        open = dynamic_cast<TexPickWindow*>(windows.open(kKind));
    else
        windows.bringToView(open);
    if (!open)
    {
        if (request.fallback) // (the window could not open: classic's picker, as before)
            request.fallback();
        return;
    }
    const std::string owner = request.owner;
    open->setRequest(std::move(request));
    if (fresh) // against the asking window's left edge, level with Edit's tabs (decision 32), not kept as its place
        if (SSNewUIWindow* asking = owner.empty() ? nullptr : windows.find(owner))
        {
            const sswin::Rect e = windows.rectOf(asking);
            sswin::Rect r       = windows.rectOf(open);
            r.x = e.x - r.w - 8.f;
            if (r.x < 0.f) // (no room on its left: its right)
                r.x = e.x + e.w + 8.f;
            r.y = e.y + 120.f;
            windows.place(open, r, false);
        }
}
} // namespace

bool ssNewUITexPickerOn()
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    return windows.active() && ssroute::nativeOn(kKind, windows.routeState());
}

bool ssNewUIOpenTexPicker(SSTexPickRequest request)
{
    if (!ssNewUITexPickerOn())
        return false;
    registerKind();
    gPending = std::make_unique<SSTexPickRequest>(std::move(request));
    doOnIdleOneTime([]() { openNow(); });
    return true;
}

void ssNewUICloseTexPicker(const std::string& owner)
{
    if (gPending && gPending->owner == owner)
        gPending.reset();
    if (TexPickWindow* w = findPicker())
        if (w->askedBy(owner))
            w->dismiss();
}
