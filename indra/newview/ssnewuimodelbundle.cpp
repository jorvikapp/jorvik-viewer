/**
 * @file ssnewuimodelbundle.cpp
 * @brief One file's upload with its materials: a folder of its own, the model, then its materials, in one batch.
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

#include "ssnewuimodelbundle.h"

#include "llinventorymodel.h"
#include "lluploadqueue.h"
#include "ssuploadmaterialrecord.h"

namespace
{
typedef LLBulkUpload::FileOutcome Outcome;

// One bundle (or one retry of its materials) while it runs. The engine, the job and the folder callback each hold it.
struct Run : std::enable_shared_from_this<Run>
{
    SSModelBundleIn         in;
    U32                     batch = 0;
    SSModelBundle::item_f   item;
    SSModelBundle::done_f   done;
    SSModelBundleOut        out;        // everything so far; a retry carries the last one on
    std::vector<int>        subset;     // the materials this run sends: positions in in.plan.mats
    std::set<ssmat::TexKey> reuse;      // textures already up (a retry): never sent again
    bool                    finished = false;
    std::string             engineFile; // the model the engine held, and who held it, when this began: the folder's wait must not change them
    const void*             engineOwner = nullptr;

    std::vector<ssmat::MatIn> allIns() const
    {
        std::vector<ssmat::MatIn> ins;
        for (const LLBulkUpload::MaterialScan& m : in.plan.mats) ins.push_back(LLBulkUpload::matIn(m));
        return ins;
    }

    void begin()
    {
        const size_t n = in.plan.mats.size();
        out = SSModelBundleOut();
        out.mats.mats.assign(n, ssmat::MatState::Waiting);
        out.mats.matAssets.assign(n, LLUUID::null);
        out.mats.matItems.assign(n, LLUUID::null);
        subset.clear();
        for (size_t i = 0; i < n; ++i) subset.push_back((int)i);
    }

    void tell(int which, const Outcome& o)
    {
        if (item) item(which, o);
    }

    // What became of everything, once, when this run has ended.
    void finish()
    {
        if (finished) return;
        finished = true;
        const ssmat::FeePlan plan = ssmat::planFees(in.fees.model, allIns());
        out.mats.tex.assign(plan.textures.size(), ssmat::TexState::Waiting);
        for (size_t t = 0; t < plan.textures.size(); ++t)
        {
            const ssmat::TexKey& key = plan.textures[t].key;
            const size_t payer = (size_t)plan.textures[t].payer;
            out.mats.tex[t] = out.mats.up.count(key) ? ssmat::TexState::Up
                              : out.unknownTex.count(key) ? ssmat::TexState::Unknown
                              : payer < out.mats.mats.size() && out.mats.mats[payer] == ssmat::MatState::Failed ? ssmat::TexState::Failed
                              : ssmat::TexState::Waiting;
        }
        out.charged = ssmat::charged(plan, out.modelUp, out.mats.tex);
        // Retry sends the materials only: with no model up there is none (the model's own retry is the window's)
        out.retry = out.modelUp ? ssmat::retryPlan(plan, out.mats.mats, out.mats.tex) : ssmat::RetryPlan();
        if (done) done(out);
    }

    // Stop, or no model: the materials that were not sent are cancelled, uncharged and retryable.
    void cancelMaterials()
    {
        LLUploadTracker::instance().cancelled(batch, (S32)subset.size());
        for (size_t i = 0; i < subset.size(); ++i)
        {
            out.mats.mats[subset[i]] = ssmat::MatState::Cancelled;
            Outcome o;
            o.state = Outcome::Cancelled;
            tell(subset[i], o);
        }
    }

    // Nothing was charged and the model never went: the whole bundle fails (the folder stays with what arrived).
    void failAll(const std::string& reason)
    {
        out.reason = reason;
        LLUploadTracker::Failure failure;
        failure.mName = in.name;
        failure.mReason = reason;
        LLUploadTracker::instance().failed(batch, failure);
        Outcome o;
        o.state = Outcome::Failed;
        o.reason = reason;
        tell(-1, o);
        cancelMaterials();
        finish();
    }

    void folderMade(const LLUUID& folder)
    {
        if (folder.isNull())
        {
            failAll("the folder could not be made, nothing was charged");
            return;
        }
        out.folder = folder;
        // the folder took a while: the engine must still hold this very model, for this very sender
        if (SSNewUIModelEngine::instance().file() != engineFile || SSNewUIModelEngine::instance().owner() != engineOwner)
        {
            failAll("the model changed while its folder was made, nothing was charged");
            return;
        }
        const auto self = shared_from_this();
        // only on a quote of exactly the settings: the engine says no otherwise, and nothing has been charged
        const bool sent = SSNewUIModelEngine::instance().upload(batch, folder, [self](const Outcome& o) { self->modelOutcome(o); });
        if (!sent) failAll("the model could not be sent, nothing was charged");
    }

    void modelOutcome(const Outcome& o)
    {
        tell(-1, o);
        if (o.state == Outcome::Sent) return;
        if (o.state != Outcome::Done)
        {
            // the model's outcome stands; none of the materials is sent, so none of theirs is charged
            out.reason = o.reason.empty() ? std::string("the model was not uploaded, so its materials were not sent") : o.reason;
            cancelMaterials();
            finish();
            return;
        }
        out.modelUp = true;
        out.modelItem = o.item;
        addRecord(); // (kept with the setting off too: Apply materials later; the setting only asks on the first rez)
        if (LLUploadTracker::instance().isCancelled(batch))
        {
            cancelMaterials(); // Stop between the model and the materials: they were not started
            finish();
            return;
        }
        if (!launch()) failMaterials("the materials could not be sent");
    }

    // The materials of this run's subset, into the folder; false when the queue refused them (nothing was sent).
    bool launch()
    {
        LLBulkUpload::MaterialPlan plan;
        for (int pos : subset) plan.mats.push_back(in.plan.mats[pos]);
        plan.reuseKeys = reuse;
        for (const ssmat::TexKey& key : reuse)
        {
            const auto up = out.mats.up.find(key);
            if (up != out.mats.up.end()) plan.reuseAssets[key] = up->second;
        }
        const auto self = shared_from_this();
        return LLBulkUpload::startMaterials(in.file, plan, out.folder, batch,
                                            [self](const Outcome& o) { self->materialOutcome(o); },
                                            [self](const LLBulkUpload::MaterialReport& r) { self->materialsDone(r); })
            .accepted();
    }

    // The queue refused the materials: each failed, not charged, and a Retry may send them.
    void failMaterials(const std::string& reason)
    {
        out.reason = reason;
        for (int pos : subset)
        {
            LLUploadTracker::Failure failure;
            failure.mName = in.plan.mats[pos].mName;
            failure.mReason = reason;
            LLUploadTracker::instance().failed(batch, failure);
            out.mats.mats[pos] = ssmat::MatState::Failed;
            Outcome o;
            o.state = Outcome::Failed;
            o.reason = reason;
            tell(pos, o);
        }
        finish();
    }

    void materialOutcome(const Outcome& o)
    {
        Outcome heard = o;
        heard.retry = nullptr; // a retry is the bundle's, built from what is up (SSModelBundle::retry)
        heard.retry_cost = 0;
        if (o.index >= 0 && o.index < (S32)subset.size()) tell(subset[o.index], heard);
    }

    void materialsDone(const LLBulkUpload::MaterialReport& r)
    {
        std::vector<ssmat::MatIn> ins;
        for (int pos : subset) ins.push_back(LLBulkUpload::matIn(in.plan.mats[pos]));
        const ssmat::FeePlan plan = ssmat::planFees(0, ins, reuse);
        for (size_t i = 0; i < subset.size() && i < r.mats.size(); ++i)
        {
            out.mats.mats[subset[i]] = r.mats[i];
            out.mats.matAssets[subset[i]] = r.matAssets[i];
            out.mats.matItems[subset[i]] = r.matItems[i];
        }
        for (const auto& up : r.up) out.mats.up[up.first] = up.second;
        for (size_t t = 0; t < plan.textures.size() && t < r.tex.size(); ++t)
        {
            const ssmat::TexKey& key = plan.textures[t].key;
            if (r.tex[t] == ssmat::TexState::Unknown) out.unknownTex.insert(key);
            else if (r.tex[t] == ssmat::TexState::Up) out.unknownTex.erase(key);
        }
        if (out.modelItem.notNull())
        {
            std::vector<std::string> assets;
            for (const LLUUID& asset : out.mats.matAssets) assets.push_back(asset.isNull() ? std::string() : asset.asString());
            SSUploadMaterialRecord::instance().setMaterialAssets(out.modelItem.asString(), assets);
        }
        finish();
    }

    // The session record: each link's faces by the material they carry (the importer's names back to the file's
    // materials), kept only for a model that went up.
    void addRecord()
    {
        ssmat::Record record;
        record.item = out.modelItem.asString();
        record.model = in.name;
        for (const LLBulkUpload::MaterialScan& m : in.plan.mats) record.materialNames.push_back(m.mName);
        record.materialAssets.assign(in.plan.mats.size(), std::string());
        const std::vector<std::vector<int>> faces = SSModelBundle::facePositions(in.plan.mats, in.links);
        for (size_t l = 0; l < in.links.size(); ++l)
        {
            ssmat::RecordLink link;
            link.name = in.links[l].name;
            link.faceMaterial = faces[l];
            record.links.push_back(link);
        }
        record.asked = !in.putOn; // (no card on its first rez with the setting off)
        SSUploadMaterialRecord::instance().add(record);
    }
};
} // namespace

std::vector<std::vector<int>> SSModelBundle::facePositions(const std::vector<LLBulkUpload::MaterialScan>& mats,
                                                           const std::vector<SSModelLink>& links)
{
    S32 most = -1;
    for (const LLBulkUpload::MaterialScan& m : mats) most = llmax(most, m.mIndex);
    std::vector<std::string> names((size_t)(most + 1));
    for (const LLBulkUpload::MaterialScan& m : mats) names[(size_t)m.mIndex] = m.mGltfName;
    std::vector<std::vector<int>> out;
    for (const SSModelLink& link : links)
    {
        std::vector<int> faces;
        for (const std::string& face : link.faceMaterials)
        {
            const int gltf = ssmat::faceMaterial(face, names);
            int at = -1;
            for (size_t p = 0; p < mats.size() && gltf >= 0; ++p)
            {
                if (mats[p].mIndex == gltf) at = (int)p;
            }
            faces.push_back(at);
        }
        out.push_back(faces);
    }
    return out;
}

bool SSModelBundle::start(const SSModelBundleIn& in, U32 batch, item_f perItem, done_f done)
{
    if (!in.materials || in.plan.mats.empty() || !batch)
    {
        return false;
    }
    const auto run = std::make_shared<Run>();
    run->in = in;
    run->batch = batch;
    run->item = std::move(perItem);
    run->done = std::move(done);
    run->engineFile  = SSNewUIModelEngine::instance().file();
    run->engineOwner = SSNewUIModelEngine::instance().owner();
    run->begin();
    // The folder first, under Into, before anything is charged: a file with its materials is one folder of its own.
    return gInventory.createNewCategory(in.into, LLFolderType::FT_NONE, in.name, [run](const LLUUID& folder) { run->folderMade(folder); },
                                        LLUUID::null, sizeof(Run) + in.file.capacity() + in.name.capacity() + 4096)
        .accepted();
}

bool SSModelBundle::retry(const SSModelBundleOut& last, const SSModelBundleIn& in, U32 batch, item_f perItem, done_f done)
{
    if (!last.modelUp || last.retry.materials.empty() || last.folder.isNull() || !batch)
    {
        return false;
    }
    const auto run = std::make_shared<Run>();
    run->in = in;
    run->batch = batch;
    run->item = std::move(perItem);
    run->done = std::move(done);
    run->out = last; // the model stays up; only the materials that did not finish go again, into the same folder
    run->out.reason.clear();
    run->subset = last.retry.materials;
    run->reuse = last.retry.reuse;
    return run->launch();
}
