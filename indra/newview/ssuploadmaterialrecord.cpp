/**
 * @file ssuploadmaterialrecord.cpp
 * @brief The session's record of uploaded models' materials (decision 27, stage 3).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "ssuploadmaterialrecord.h"

#include "llagent.h"
#include "llcallbacklist.h"
#include "llgltfmateriallist.h"
#include "llnotificationsutil.h"
#include "llselectmgr.h"
#include "lltimer.h"
#include "lltrans.h"
#include "llviewerinventory.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "ssnewuinotices.h"
#include "slpbrtoblinn.h"
#include "llfetchedgltfmaterial.h"
#include "llviewercontrol.h"
#include "ssuploadmaterialstore.h"

SSUploadMaterialRecord& SSUploadMaterialRecord::instance()
{
    static SSUploadMaterialRecord record;
    return record;
}

void SSUploadMaterialRecord::ensureLoaded() const
{
    if (mLoaded || !ssmatstore::ready())
        return;
    mLoaded = true;
    ssmat::Records session;
    session.swap(mRecords); // (any from before the account was known come after the account's)
    ssmatstore::load(mRecords);
    for (const ssmat::Record& r : session.all())
        mRecords.add(r);
}

void SSUploadMaterialRecord::save()
{
    ensureLoaded();
    ssmatstore::save(mRecords);
}

void SSUploadMaterialRecord::add(const ssmat::Record& record)
{
    ensureLoaded();
    mRecords.add(record);
    save();
}

void SSUploadMaterialRecord::setMaterialAssets(const std::string& item, const std::vector<std::string>& assets)
{
    ensureLoaded();
    if (ssmat::Record* record = mRecords.find(item))
    {
        record->materialAssets = assets;
        record->materialAssets.resize(record->materialNames.size());
        save();
    }
}

namespace
{
std::string meshOf(const LLViewerObject* o)
{
    const LLVolume* volume = o && o->isMesh() ? o->getVolume() : nullptr;
    return volume && volume->getParams().getSculptID().notNull() ? volume->getParams().getSculptID().asString() : std::string();
}
} // namespace

std::string SSUploadMaterialRecord::keyFor(LLViewerObject* object) const
{
    ensureLoaded();
    LLViewerObject* root = object ? object->getRootEdit() : nullptr;
    if (!root)
        return std::string();
    if (const ssmat::Record* r = mRecords.findByMesh(meshOf(root)))
        return r->item;
    for (const LLPointer<LLViewerObject>& child : root->getChildren())
        if (const ssmat::Record* r = mRecords.findByMesh(meshOf(child)))
            return r->item;
    return std::string();
}

namespace
{
std::string regionOf(const LLViewerObject* o)
{
    const LLViewerRegion* region = o ? o->getRegion() : nullptr;
    return region ? region->getName() : std::string();
}
// What the object looks like now: its links (it, then its children) and the faces of each that is a mesh.
ssmat::RezShape shapeOf(LLViewerObject* o)
{
    ssmat::RezShape shape;
    shape.root        = o->getParent() == nullptr;
    shape.mine        = o->permYouOwner();
    shape.justCreated = true;
    shape.region      = regionOf(o);
    shape.faces.push_back(o->isMesh() ? o->getNumTEs() : -1);
    for (const LLPointer<LLViewerObject>& child : o->getChildren())
        shape.faces.push_back(child && child->isMesh() ? child->getNumTEs() : -1);
    return shape;
}
} // namespace

void SSUploadMaterialRecord::dropped(const LLViewerInventoryItem* item)
{
    if (!item)
        return;
    ensureLoaded();
    const std::string key = item->getUUID().asString();
    if (!mRecords.find(key))
        return; // (not one of ours: nothing is watched)
    const LLViewerRegion* region = gAgent.getRegion();
    mPending.dropped(key, region ? region->getName() : std::string(), LLTimer::getElapsedSeconds());
}

void SSUploadMaterialRecord::created(LLViewerObject* object)
{
    if (mPending.empty() || !object)
        return; // (nothing recorded was dropped lately: no cost per object)
    mPending.expire(LLTimer::getElapsedSeconds());
    if (mPending.empty() || object->getParent() || !object->permYouOwner())
        return; // (another object, a child, or somebody else's: nothing to offer)
    watch(object->getID(), LLTimer::getElapsedSeconds());
}

// The object's links arrive after it: looked at again until they have, for a few seconds.
void SSUploadMaterialRecord::watch(const LLUUID& id, double since)
{
    ++mWatching;
    doPeriodically([this, id, since]() { return poll(id, since); }, 0.5f);
}

bool SSUploadMaterialRecord::poll(const LLUUID& id, double since)
{
    const double now = LLTimer::getElapsedSeconds();
    LLViewerObject* object = gObjectList.findObject(id);
    if (!object || object->isDead() || now - since > 10.0 || mPending.empty())
    {
        --mWatching;
        return true;
    }
    const std::optional<std::string> key = mPending.arrived(shapeOf(object), mRecords, now);
    if (!key)
        return false; // (its links may still be coming)
    --mWatching;
    ssmat::Record* record = mRecords.find(*key);
    if (!record)
        return true;
    // its meshes that pair by face count alone, learnt now: its copies are known by them (Apply materials), card or not
    std::vector<LLViewerObject*> links{ object };
    for (const LLPointer<LLViewerObject>& child : object->getChildren())
        links.push_back(child.get());
    std::vector<int> want;
    for (const ssmat::RecordLink& l : record->links)
        want.push_back(int(l.faceMaterial.size()));
    const std::vector<int> pairs = ssmat::uniqueFacePairs(want, shapeOf(object).faces);
    bool learnt = false;
    for (size_t l = 0; l < pairs.size(); ++l)
        if (pairs[l] >= 0 && size_t(pairs[l]) < links.size() && record->links[l].mesh.empty())
        {
            record->links[l].mesh = meshOf(links[size_t(pairs[l])]);
            learnt |= !record->links[l].mesh.empty();
        }
    if (!mRecords.offerable(*record) || !SSNewUINotices::instance().active())
    {
        if (learnt)
            save();
        return true; // (offered once; and the card is the new interface's: nothing is offered without it)
    }
    record->asked = true; // once for each uploaded model
    save();
    const std::vector<ssmat::OfferLine> lines = ssmat::offerLines(*record);
    LLStringUtil::format_map_t args;
    args["[MODEL]"] = record->model;
    std::string message = LLTrans::getString("NewUIMatOfferTitle", args) + "\n";
    args["[COUNT]"] = std::to_string(record->materialNames.size());
    message += LLTrans::getString("NewUIMatOfferBody", args);
    for (const ssmat::OfferLine& line : lines)
    {
        LLStringUtil::format_map_t one;
        one["[MATERIAL]"] = line.material;
        one["[LINK]"]     = record->links[size_t(line.link)].name;
        one["[FACE]"]     = std::to_string(line.face + 1);
        message += "\n" + LLTrans::getString("NewUIMatOfferLine", one);
    }
    message += "\n" + LLTrans::getString("NewUIMatOfferOnce");
    LLSD substitutions;
    substitutions["MESSAGE"] = message;
    LLSD payload;
    payload["object"] = id;
    payload["key"]    = *key;
    LLNotificationsUtil::add("SSUploadMaterialsOffer", substitutions, payload, [this](const LLSD& n, const LLSD& r)
    {
        if (LLNotificationsUtil::getSelectedOption(n, r) == 0)
            putOn(n["payload"]["object"].asUUID(), n["payload"]["key"].asString());
        return false;
    });
    return true;
}

bool SSUploadMaterialRecord::canPutOn(const std::string& key) const
{
    ensureLoaded();
    const ssmat::Record* record = mRecords.find(key);
    return record && std::any_of(record->materialAssets.begin(), record->materialAssets.end(),
                                 [](const std::string& a) { return !a.empty(); });
}

void SSUploadMaterialRecord::putOnSelected(const std::string& key)
{
    const ssmat::Record* record = mRecords.find(key);
    if (!record)
        return;
    LLViewerObject* root = LLSelectMgr::getInstance()->getSelection()->getFirstRootObject(true);
    if (!root)
    {
        LLStringUtil::format_map_t args;
        args["[MODEL]"] = record->model;
        SSNewUINotices::instance().note("materials-no-match", LLTrans::getString("NewUIMatSelectFirst", args));
        return;
    }
    LL_INFOS("UploadMaterials") << "Put them on again, from the Upload window: " << record->model << LL_ENDL;
    putOn(root->getID(), key);
}

void SSUploadMaterialRecord::putOn(const LLUUID& id, const std::string& key)
{
    ensureLoaded();
    const ssmat::Record* record = mRecords.find(key);
    LLViewerObject*      object = gObjectList.findObject(id);
    const std::string    model  = record ? record->model : std::string(); // (a copy: the records may move meanwhile)
    auto                 gone   = [model](const std::string& why)
    {
        LLStringUtil::format_map_t args;
        args["[MODEL]"] = model;
        SSNewUINotices::instance().note("materials-no-match", LLTrans::getString(why, args));
    };
    if (!record || !object || object->isDead())
    {
        gone("NewUIMatOfferGone");
        return;
    }
    if (!object->permYouOwner())
        return; // (somebody else's now: nothing is changed)
    LLSelectMgr::getInstance()->deselectAll(); // (a selection from before would add its names to the pairing)
    // held by the wait below: an unheld selection is dropped each frame (LLSelectMgr::deselectUnused)
    const LLObjectSelectionHandle kept = LLSelectMgr::getInstance()->selectObjectAndFamily(object);
    const double since = LLTimer::getElapsedSeconds();
    doPeriodically([this, id, key, since, gone, kept]() -> bool
    {
        ssmat::Record*  rec = mRecords.find(key);
        LLViewerObject* obj = gObjectList.findObject(id);
        if (!rec || !obj || obj->isDead())
        {
            gone("NewUIMatOfferGone");
            return true;
        }
        LLObjectSelectionHandle selection = kept;
        // every link's properties (its name) are in, at most 10 s
        size_t all = 0, valid = 0;
        for (auto it = selection->begin(); it != selection->end(); ++it)
            ++all;
        for (auto it = selection->valid_begin(); it != selection->valid_end(); ++it)
            ++valid;
        if (all == 0 || valid < all)
        {
            if (LLTimer::getElapsedSeconds() - since <= 10.0)
                return false;
            gone("NewUIMatOfferGone");
            return true;
        }
        std::vector<LLViewerObject*> links;
        std::vector<ssmat::LinkShape> rezzed;
        for (auto it = selection->begin(); it != selection->end(); ++it)
        {
            LLViewerObject* link = (*it)->getObject();
            links.push_back(link);
            rezzed.push_back({ (*it)->mName, link && link->isMesh() ? int(link->getNumTEs()) : -1 });
        }
        std::vector<ssmat::LinkShape> recorded;
        for (const ssmat::RecordLink& l : rec->links)
            recorded.push_back({ l.name, int(l.faceMaterial.size()) });
        const std::vector<int> map = ssmat::linkMap(recorded, rezzed);
        if (map.empty() || !obj->permYouOwner())
        {
            std::string seen;
            for (const ssmat::LinkShape& l : rezzed)
                seen += " '" + l.name + "'/" + std::to_string(l.faces);
            std::string want;
            for (const ssmat::LinkShape& l : recorded)
                want += " '" + l.name + "'/" + std::to_string(l.faces);
            LL_WARNS("UploadMaterials") << "Put them on: " << rec->model << " not paired (owner " << obj->permYouOwner()
                                        << "); the object's links (name/faces):" << seen << "; the upload's:" << want << LL_ENDL;
            gone("NewUIMatOfferGone"); // (it no longer matches: nothing was changed)
            return true;
        }
        // only now, with every link paired and the object still ours, is anything sent
        const bool blinn = gSavedSettings.getBOOL("UploadMaterialsBlinnFallback");
        size_t     faces = 0;
        for (size_t l = 0; l < rec->links.size(); ++l)
        {
            const LLViewerObject* link = links[size_t(map[l])];
            std::vector<std::pair<S32, LLUUID>> applied;
            for (size_t face = 0; face < rec->links[l].faceMaterial.size(); ++face)
            {
                const int m = rec->links[l].faceMaterial[face];
                if (m < 0 || size_t(m) >= rec->materialAssets.size() || rec->materialAssets[size_t(m)].empty())
                    continue;
                LLUUID asset;
                if (asset.set(rec->materialAssets[size_t(m)]))
                {
                    LLGLTFMaterialList::queueApply(link, S32(face), asset);
                    applied.emplace_back(S32(face), asset);
                }
            }
            if (blinn && !applied.empty())
                copyToBlinnPhong(link->getID(), applied);
            faces += applied.size();
            rec->links[l].mesh = meshOf(link); // (its copies are known by it from now on, after a relog too)
        }
        save();
        size_t assets = 0;
        for (const std::string& a : rec->materialAssets)
            assets += !a.empty();
        LL_INFOS("UploadMaterials") << "Put them on: " << rec->model << ": " << faces << " faces on " << rec->links.size()
                                    << " links get their material (" << assets << " of " << rec->materialAssets.size()
                                    << " materials uploaded; Blinn-Phong " << blinn << ")" << LL_ENDL;
        LLGLTFMaterialList::flushUpdates([](bool ok)
        {
            if (ok)
                return;
            LL_WARNS("UploadMaterials") << "Put them on: the region refused the materials" << LL_ENDL;
            SSNewUINotices::instance().note("materials-no-match", LLTrans::getString("NewUIMatRefused"));
        });
        if (faces == 0)
            gone("NewUIMatOfferNothing"); // (no material of it went up: nothing to put on)
        return true;
    }, 0.25f);
}

// Also set Blinn-Phong: each face's Blinn-Phong side gets its material once the material has arrived (its textures
// are only known from the material itself), as Copy to Blinn-Phong does; the link's faces go out together at the end.
void SSUploadMaterialRecord::copyToBlinnPhong(const LLUUID& link, const std::vector<std::pair<S32, LLUUID>>& faces)
{
    std::vector<std::pair<S32, LLPointer<LLFetchedGLTFMaterial>>> mats;
    for (const auto& [face, asset] : faces)
        if (LLFetchedGLTFMaterial* mat = gGLTFMaterialList.getMaterial(asset))
            mats.emplace_back(face, mat);
    // (counted before any callback: one whose material is already here runs at once)
    auto left = std::make_shared<size_t>(mats.size());
    auto sent = std::make_shared<bool>(false);
    for (const auto& entry : mats)
    {
        const S32                        te  = entry.first;
        LLPointer<LLFetchedGLTFMaterial> mat = entry.second;
        mat->onMaterialComplete([link, te, mat, left, sent]()
        {
            LLViewerObject* object = gObjectList.findObject(link);
            const bool alive = object && !object->isDead() && object->permModify();
            if (alive && mat->isLoaded() && slpbr::copyToBlinnPhong(object, te, mat.get()))
                *sent = true;
            if (--*left == 0 && *sent && alive)
                object->sendTEUpdate();
        });
    }
}
