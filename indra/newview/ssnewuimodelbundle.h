/**
 * @file ssnewuimodelbundle.h
 * @brief One file's upload with its materials (decision 27, stage 3): a folder named after the file, the model through
 *        the engine, then its materials and their textures, in one progress batch. The model window and the Upload
 *        window both send through it. Each texture is paid once; a material that failed after the model went up is
 *        retried alone, reusing every texture already up and never sending the model again.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SS_NEWUIMODELBUNDLE_H
#define SS_NEWUIMODELBUNDLE_H

#include "llbulkupload.h"
#include "ssnewuimodelengine.h"
#include "ssuploadmaterialrules.h"

#include <functional>
#include <string>
#include <vector>

// What one bundle sends. The caller opens the progress batch with fees.items items (the model and each material) and
// the fee total; the bundle fills it.
struct SSModelBundleIn
{
    std::string file;
    LLUUID      into;                 // the folder the file's own folder is made in
    std::string name;                 // the folder's name and the model's (ssmodel::nameFromFile)
    bool        materials = true;     // (a bundle without them is the engine's own upload)
    bool        putOn = true;         // keep the session record, for the first-rez offer
    ssmat::FeePlan fees;              // the model's quoted fee and the textures, as the button was pressed for
    LLBulkUpload::MaterialPlan plan;  // every material of the file, in file order
    std::vector<SSModelLink> links;   // the model's links with their faces
};

// How it ended (and each time it changes hands again after a retry): everything is by the file's materials.
struct SSModelBundleOut
{
    bool        modelUp = false;
    LLUUID      modelItem, folder;
    LLBulkUpload::MaterialReport mats;       // one entry per material of the file; textures as in fees; accumulated
    std::set<ssmat::TexKey>      unknownTex; // textures whose outcome is unknown (may have been charged)
    int         charged = 0;                 // L$ spent so far: the model's fee and each texture that is up
    ssmat::RetryPlan retry;                  // what a Retry would send
    std::string reason;                      // why the model or the folder failed ("": none)
};

class SSModelBundle
{
public:
    // item: -1 is the model, 0.. a material in file order; each is told its Sent, then Done, Failed or Cancelled.
    typedef std::function<void(int item, const LLBulkUpload::FileOutcome&)> item_f;
    typedef std::function<void(const SSModelBundleOut&)> done_f;

    // Per link, per face: the material (a position in plan.mats) its face carries, or -1 (no material). The faces' names
    // are the importer's (the material's own name, else "mat<index>"), back to the file's materials.
    static std::vector<std::vector<int>> facePositions(const std::vector<LLBulkUpload::MaterialScan>& mats,
                                                       const std::vector<SSModelLink>& links);
    // The folder first, then the model, then the materials. false: nothing was begun (neither callback runs).
    static bool start(const SSModelBundleIn& in, U32 batch, item_f perItem, done_f done);
    // Only the materials that did not finish, into the same folder, reusing the textures already up; never the model.
    // false: nothing to retry, or nothing begun.
    static bool retry(const SSModelBundleOut& last, const SSModelBundleIn& in, U32 batch, item_f perItem, done_f done);
};

#endif // SS_NEWUIMODELBUNDLE_H
