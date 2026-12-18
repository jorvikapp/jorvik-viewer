/**
 * @file ssuploadmaterialrecord.h
 * @brief The session's record of the models uploaded with their materials (decision 27, stage 3): what each link's faces
 *        were, the materials that went up, and the offer on the model's first rez. Kept for the account (ssuploadmaterialstore.h):
 *        each link learns its mesh when the materials first go on, so a copy rezzed later, after a relog too, is known
 *        by its meshes and offers Apply materials on the new interface's right-click menu.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SS_UPLOADMATERIALRECORD_H
#define SS_UPLOADMATERIALRECORD_H

#include "ssuploadmaterialrules.h"

#include "lluuid.h"

#include <string>
#include <utility>
#include <vector>

class LLViewerInventoryItem;
class LLViewerObject;

class SSUploadMaterialRecord
{
public:
    static SSUploadMaterialRecord& instance();

    // A model came up with its materials (the model's item id as its key).
    void add(const ssmat::Record& record);
    // Its materials' assets, as they arrive ("" for one that did not upload); one per material of the record.
    void setMaterialAssets(const std::string& item, const std::vector<std::string>& assets);

    // The person dropped an item from Inventory into the world: if it is a recorded model, its rez is watched for 30 s.
    void dropped(const LLViewerInventoryItem* item);
    // An object was created in the world: when nothing is pending this returns at once.
    void created(LLViewerObject* object);
    // Put each uploaded material on the face it had (the card's "Put them on"): the object and its links are selected, and
    // once their names are known they are paired with the record's; nothing is changed unless every link pairs.
    void putOn(const LLUUID& object, const std::string& key);
    // Again, from the Upload window's sent row: on the selected object (its root), any time in the session.
    bool canPutOn(const std::string& key) const;
    void putOnSelected(const std::string& key);
    // The record `object` (or a link of its linkset) was made from, by its meshes ("" when none): Apply materials.
    std::string keyFor(LLViewerObject* object) const;

private:
    void watch(const LLUUID& object, double since);
    bool poll(const LLUUID& object, double since);
    // Also set Blinn-Phong: copies each (face, material) to the face's Blinn-Phong side once the material is here.
    void copyToBlinnPhong(const LLUUID& link, const std::vector<std::pair<S32, LLUUID>>& faces);
    void ensureLoaded() const; // the account's records, read once logged in (before this session's are added)
    void save();
    mutable ssmat::Records mRecords; // this account's, on disk (ssuploadmaterialstore.h)
    mutable bool           mLoaded = false;
    ssmat::PendingRez mPending;
    int               mWatching = 0;
};

#endif // SS_UPLOADMATERIALRECORD_H
