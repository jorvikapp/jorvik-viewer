/**
 * @file ssnewuimodelengine.cpp
 * @brief The new interface's model engine: the hidden classic model uploader, driven for the model window and the
 *        Upload window's model rows (decision 27, boards 31 to 31e).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "ssnewuimodelengine.h"

#include "llcombobox.h"
#include "lldir.h"
#include "llfloaterreg.h"
#include "lljoint.h"
#include "llmeshbulkupload.h"
#include "llmodelloader.h"
#include "llmodelpreview.h"
#include "llskinningutil.h"
#include "lltimer.h"
#include "ssuploadnaming.h" // #703 the level order (MeshLodNaming)

#include <algorithm>
#include <set>

namespace
{
const char* const UPLOADER = "upload_model";
constexpr int SETTLE_FRAMES = 2; // as the classic bulk list: settled for two pumps in a row

LLFloaterModelPreview* find_uploader()
{
    return LLFloaterReg::findTypedInstance<LLFloaterModelPreview>(UPLOADER);
}

bool same_name(const std::string& a, const std::string& b)
{
    return LLStringUtil::compareInsensitive(gDirUtilp->getBaseFileName(a), gDirUtilp->getBaseFileName(b)) == 0;
}

// The files of `file`'s model in its folder (#703: its levels and physics by their names, with the level order read
// from that model's own files, ssUploadSuffixesByModel under MeshLodNaming); an empty group when none.
LLMeshBulk::Group model_group(const std::string& file)
{
    for (const LLMeshBulk::Group& g : LLMeshBulk::groupFiles(LLMeshBulk::listModelFiles(gDirUtilp->getDirName(file))))
    {
        if (!g.mVisual.empty() && same_name(g.mVisual, file))
        {
            return g;
        }
    }
    return LLMeshBulk::Group();
}

// The level order `file` loads with: its group's, read from that model's own files; else read for the file alone.
ssuploadnames::Suffixes model_order(const std::string& file, const LLMeshBulk::Group& group)
{
    return !group.mVisual.empty() ? group.mSuffixes : ssUploadSuffixes(file, {});
}

// The level of Settings::levels[i] (0 Medium, 1 Low, 2 Lowest).
S32 level_lod(int i)
{
    return LLModel::LOD_MEDIUM - i;
}

int face_tris(const LLModel* model)
{
    if (!model)
    {
        return 0;
    }
    int tris = 0;
    for (S32 f = 0; f < model->getNumVolumeFaces(); ++f)
    {
        tris += model->getVolumeFace(f).mNumIndices / 3;
    }
    return tris;
}
}

//static
SSNewUIModelEngine& SSNewUIModelEngine::instance()
{
    static SSNewUIModelEngine engine;
    return engine;
}

LLFloaterModelPreview* SSNewUIModelEngine::uploader() const
{
    if ((!mOwner && !mReleaseAfterUpload) || LLFloaterModelPreview::uploadDriver() != this)
    {
        return nullptr;
    }
    return find_uploader();
}

bool SSNewUIModelEngine::claim(const void* owner, bool priority)
{
    if (!owner)
    {
        return false;
    }
    if (mOwner == owner)
    {
        return true;
    }
    if (mUploading || mReleaseAfterUpload)
    {
        return false; // an upload is still reporting into the hidden uploader
    }
    LLFloaterModelPreview* fmp = find_uploader();
    if (fmp && fmp->getVisible())
    {
        return false; // the classic uploader is shown
    }
    if (fmp && fmp->isBulkMode() && LLFloaterModelPreview::uploadDriver() != this)
    {
        return false; // the classic bulk list is running in it
    }
    if (mOwner)
    {
        if (!priority || mOwnerPriority)
        {
            return false; // an Upload-window claim waits
        }
        // The model window takes it from an Upload-window row that was only quoting; that row asks again later.
        if (fmp)
        {
            fmp->cancelAnalyse();
        }
        mStep = Step::Idle;
    }
    mOwner = owner;
    mOwnerPriority = priority;
    mUploaded = false; // (the last model's upload is not this holder's)
    LLFloaterModelPreview::setUploadDriver(this);
    return true;
}

void SSNewUIModelEngine::release(const void* owner)
{
    // A release held back by an upload in flight finishes with release(nullptr) once that upload has reported.
    const bool deferred = !owner && mReleaseAfterUpload && !mUploading;
    if (!deferred && (!owner || owner != mOwner))
    {
        return;
    }
    mOwner = nullptr;
    mOwnerPriority = false;
    const bool driving = LLFloaterModelPreview::uploadDriver() == this;
    LLFloaterModelPreview* fmp = driving ? find_uploader() : nullptr;
    if (fmp)
    {
        fmp->cancelAnalyse(); // an analysis stops with the window
    }
    if (mUploading)
    {
        mReleaseAfterUpload = true; // the upload carries on under the progress bar
        return;
    }
    mReleaseAfterUpload = false;
    mUploaded = false; // (no later reader sees this model's upload)
    mStep = Step::Idle;
    mDone = nullptr;
    mCompanions.clear();
    forgetQuote(fmp); // (a quote still out is dropped: the next open() is not held up by it)
    mGate.touch();
    if (fmp)
    {
        fmp->setBulkMode(false);
        if (!fmp->getVisible())
        {
            fmp->closeFloater(false);
        }
    }
    if (driving)
    {
        LLFloaterModelPreview::setUploadDriver(nullptr); // the classic uploader and bulk list work as before
    }
}

void SSNewUIModelEngine::finishRelease()
{
    release(nullptr);
}

bool SSNewUIModelEngine::open(const std::string& file, const ssmodel::Settings& s)
{
    // a quote still out belongs to the model before (its answer sets the uploader's address); one let go with its
    // holder is answered to nobody, so after a while it is taken as lost
    if (!mOwner || mUploading || file.empty())
    {
        return false;
    }
    LLFloaterModelPreview* fmp = LLFloaterReg::getTypedInstance<LLFloaterModelPreview>(UPLOADER);
    if (!fmp || fmp->getVisible() || fmp->isModelLoading())
    {
        return false;
    }
    LLFloaterModelPreview::setUploadDriver(this);
    mFile = file;
    mSettings = s;
    mLeftOut.clear(); // (the next model's own: its owner sets them after this)
    mCompanions.clear();
    std::fill(std::begin(mLodFromFile), std::end(mLodFromFile), false);
    std::fill(std::begin(mFoundByName), std::end(mFoundByName), false);
    mLodFromFile[LLModel::LOD_HIGH] = true;
    mPhysicsFromFile = false;
    mHullsStale = false;
    mFacts = SSModelFacts();
    mQuote = SSModelQuote();
    forgetQuote(fmp); // (the model before's quote, and an answer still out for it, are dropped)
    mGate.touch();
    mPicked = -1;
    mUploaded = false;
    mSettleFrames = 0;
    mStep = Step::WaitModel;
    // the model's level order (stage 4's Automatic, as the classic bulk list gives each model), for its High load
    mGroup = model_group(file);
    LLMeshBulk::setLoadSuffixes(model_order(file, mGroup));
    fmp->loadBulkModel(file, LLUUID::null, gDirUtilp->getBaseFileName(file));
    return true;
}

void SSNewUIModelEngine::reload()
{
    if (mFile.empty() || !mOwner)
    {
        return;
    }
    const std::string file = mFile;
    ssmodel::Settings s = mSettings;
    for (ssmodel::LevelChoice& level : s.levels)
    {
        if (level.src == ssmodel::LevelChoice::FromFile)
        {
            level.src = ssmodel::LevelChoice::Generated; // found again in the file if it is still there
        }
    }
    open(file, s);
}

void SSNewUIModelEngine::pump(double now)
{
    mNow = now;
    LLFloaterModelPreview* fmp = uploader();
    if (!fmp)
    {
        return;
    }
    fmp->pumpBulk();

    if (mStep == Step::WaitModel || mStep == Step::Companions || mStep == Step::Apply)
    {
        if (!fmp->isBulkSettled())
        {
            mSettleFrames = 0;
        }
        else if (++mSettleFrames >= SETTLE_FRAMES)
        {
            mSettleFrames = 0;
            switch (mStep)
            {
            case Step::WaitModel:
                if (fmp->hasBulkLoadError())
                {
                    mStep = Step::Ready; // read, with its problem shown
                    mClock.read(now);
                    break;
                }
                {
                    // The levels and physics found beside it by their names, else objects named for them in its own
                    // file; a level the caller gave a file of its own keeps it.
                    const LLMeshBulk::Group& group = mGroup; // (read when it was opened)
                    const U32 in_file = fmp->getBulkInFileRoles();
                    for (int i = 0; i < 3; ++i)
                    {
                        const S32 lod = level_lod(i);
                        ssmodel::LevelChoice& level = mSettings.levels[i];
                        if (level.src == ssmodel::LevelChoice::OwnFile && !level.file.empty())
                        {
                            mCompanions.push_back({ lod, level.file, false });
                            mLodFromFile[lod] = true;
                            mFoundByName[lod] = !group.mLODFile[lod].empty() && same_name(group.mLODFile[lod], level.file);
                        }
                        else if (!group.mLODFile[lod].empty())
                        {
                            mCompanions.push_back({ lod, group.mLODFile[lod], false });
                            level.src = ssmodel::LevelChoice::OwnFile;
                            level.file = group.mLODFile[lod];
                            mLodFromFile[lod] = mFoundByName[lod] = true;
                        }
                        else if (in_file & (1u << lod))
                        {
                            mCompanions.push_back({ lod, mFile, true });
                            level.src = ssmodel::LevelChoice::FromFile;
                            level.file.clear();
                            mLodFromFile[lod] = true;
                        }
                        else if (level.src == ssmodel::LevelChoice::OwnFile || level.src == ssmodel::LevelChoice::FromFile)
                        {
                            level.src = ssmodel::LevelChoice::Generated; // no such level for this model
                            level.file.clear();
                        }
                    }
                    if (mSettings.physicsFile.empty() && !group.mPhysicsFile.empty())
                    {
                        mSettings.physicsFile = group.mPhysicsFile;
                        mSettings.collides = ssmodel::Collides::File;
                    }
                    else if (mSettings.physicsFile.empty() && (in_file & (1u << LLMeshBulk::ROLE_PHYSICS)))
                    {
                        mSettings.physicsFile = mFile;
                        mSettings.collides = ssmodel::Collides::File;
                    }
                    if (mSettings.collides == ssmodel::Collides::File && mSettings.physicsFile.empty())
                    {
                        mSettings.collides = ssmodel::Collides::LowestDetail;
                    }
                    if (mSettings.collides == ssmodel::Collides::File)
                    {
                        mCompanions.push_back({ LLModel::LOD_PHYSICS, mSettings.physicsFile, mSettings.physicsFile == mFile });
                        mPhysicsFromFile = true;
                    }
                    mStep = Step::Companions;
                }
                break;
            case Step::Companions:
                if (!mCompanions.empty())
                {
                    const Companion next = mCompanions.front();
                    mCompanions.erase(mCompanions.begin());
                    fmp->loadBulkCompanion(next.lod, next.file, next.sameFile);
                    break;
                }
                mStep = Step::Apply;
                break;
            case Step::Apply:
                applyAll();
                mStep = Step::Ready;
                mClock.read(now);
                break;
            default:
                break;
            }
        }
    }

    // The facts: read again after a change, not every frame (FactsGate); then what would be uploaded, for the quote.
    if (mGate.want(stateSnapshot(fmp), now))
    {
        refreshFacts();
        mGate.read(mFacts.settled, now);
        mContentKey = contentKey();
    }
    mClock.content(mContentKey, now);

    // Each link at the level it shows from the distance (no-op unless it changed).
    if (LLModelPreview* mp = fmp->modelPreview())
    {
        std::vector<S32> per_link;
        if (mDistance > 0)
        {
            for (const SSModelLink& link : mFacts.links)
            {
                per_link.push_back(ssmodel::lodAt(mDistance, ssmodel::lodRadius(link.extent)));
            }
        }
        mp->setLinkLODs(per_link);
    }

    // The quote: once when read, then about a second after the last change, one request at a time.
    if (mStep == Step::Ready && !mUploading && !mClock.inFlight() && mClock.due(now, mFacts.settled) && blocking() == 0 &&
        fmp->canBulkQuote())
    {
        mQuoteGen = mClock.send();
        mQuote.error.clear();
        pushExtras(fmp);
        fmp->requestBulkFeeQuote();
    }
}

void SSNewUIModelEngine::applyAll()
{
    LLFloaterModelPreview* fmp = uploader();
    if (!fmp)
    {
        return;
    }
    LLSD options;
    options["scale"] = mSettings.scale;
    options["upload_textures"] = mSettings.textures;
    options["upload_skin"] = mSettings.skin;
    options["upload_joints"] = mSettings.joints;
    options["lock_scale_if_joint_position"] = mSettings.lockScale;
    // The levels and physics are set below (the classic fallback is not used: Collides as decides).
    fmp->applyBulkSettings(options, mLodFromFile, true, 0);
    for (int i = 0; i < 3; ++i)
    {
        if (!mLodFromFile[level_lod(i)])
        {
            loadLevel(fmp, i);
        }
    }
    applyPhysics(fmp);
    applyAdvanced(fmp);
    fmp->setModelName(mSettings.name);
}

void SSNewUIModelEngine::loadLevel(LLFloaterModelPreview* fmp, int i)
{
    const S32 lod = level_lod(i);
    const ssmodel::LevelChoice& level = mSettings.levels[i];
    switch (level.src)
    {
    case ssmodel::LevelChoice::OwnFile:
        if (!level.file.empty())
        {
            fmp->loadBulkCompanion(lod, level.file, false);
        }
        break;
    case ssmodel::LevelChoice::FromFile:
        fmp->loadBulkCompanion(lod, mFile, true);
        break;
    case ssmodel::LevelChoice::SameAsAbove:
        fmp->setLevel(lod, LLModelPreview::USE_LOD_ABOVE, 0);
        break;
    case ssmodel::LevelChoice::Generated:
    default:
        fmp->setLevel(lod, LLModelPreview::MESH_OPTIMIZER_AUTO, level.triangles);
        break;
    }
}

void SSNewUIModelEngine::applyPhysics(LLFloaterModelPreview* fmp)
{
    if (mSettings.collides == ssmodel::Collides::File)
    {
        if (!mPhysicsFromFile && !mSettings.physicsFile.empty())
        {
            fmp->loadBulkCompanion(LLModel::LOD_PHYSICS, mSettings.physicsFile, mSettings.physicsFile == mFile);
            mPhysicsFromFile = true;
        }
        return;
    }
    mPhysicsFromFile = false;
    const S32 items = fmp->getChild<LLComboBox>("physics_lod_combo")->getItemCount();
    fmp->applyPhysicsChoice(ssmodel::classicPhysicsIndex(mSettings.collides, mSettings.adv.shapeFrom, items));
}

void SSNewUIModelEngine::applyAdvanced(LLFloaterModelPreview* fmp)
{
    for (const ssmodel::DecompParam& p : ssmodel::decompParams(mSettings.adv))
    {
        const std::string name(p.name);
        const bool choice = name == "Fill Mode" || name == "Voxel Resolution"; // enums take their value
        fmp->setDecompParam(name, choice ? LLSD((S32)p.value) : LLSD((F64)p.value));
    }
}

void SSNewUIModelEngine::apply(const ssmodel::Settings& s, double now)
{
    if (s == mSettings || mUploading)
    {
        return;
    }
    const ssmodel::Settings was = mSettings;
    mSettings = s;
    LLFloaterModelPreview* fmp = uploader();
    if (!fmp || mStep != Step::Ready)
    {
        return; // applied with the rest once the model is in
    }
    if (s.name != was.name)
    {
        fmp->setModelName(s.name);
    }
    if (s.scale != was.scale)
    {
        fmp->setImportScale((F32)s.scale);
    }
    if (s.textures != was.textures)
    {
        fmp->setUploadOption("upload_textures", s.textures);
    }
    if (s.skin != was.skin)
    {
        fmp->setUploadOption("upload_skin", s.skin);
    }
    if (s.joints != was.joints)
    {
        fmp->setUploadOption("upload_joints", s.joints);
    }
    if (s.lockScale != was.lockScale)
    {
        fmp->setUploadOption("lock_scale_if_joint_position", s.lockScale);
    }
    for (int i = 0; i < 3; ++i)
    {
        if (s.levels[i] == was.levels[i])
        {
            continue;
        }
        const S32 lod = level_lod(i);
        const bool file = s.levels[i].src == ssmodel::LevelChoice::OwnFile || s.levels[i].src == ssmodel::LevelChoice::FromFile;
        mLodFromFile[lod] = file;
        if (s.levels[i].src != ssmodel::LevelChoice::OwnFile || s.levels[i].file != was.levels[i].file)
        {
            mFoundByName[lod] = false; // loaded by hand, not found beside the model
        }
        loadLevel(fmp, i);
    }
    const bool physics = s.collides != was.collides || s.physicsFile != was.physicsFile ||
                         (s.collides == ssmodel::Collides::ConvexHulls && s.adv.shapeFrom != was.adv.shapeFrom);
    if (physics)
    {
        if (s.physicsFile != was.physicsFile || s.collides != ssmodel::Collides::File)
        {
            mPhysicsFromFile = false;
        }
        applyPhysics(fmp);
        mHullsStale = true;
    }
    if (s.adv != was.adv)
    {
        applyAdvanced(fmp);
        mHullsStale = true; // Analyse again after a change here
    }
    mClock.changed(now);
    mGate.touch();
}

// #703: the root link goes up first (by its label), and a flat texture a material uploads is left out of the model
void SSNewUIModelEngine::pushExtras(LLFloaterModelPreview* fmp)
{
    const int root = mSettings.root;
    fmp->setUploadRoot(root >= 0 && root < (int)mFacts.links.size() ? mFacts.links[root].name : std::string());
    fmp->setLeftOutImages(mLeftOut);
}

void SSNewUIModelEngine::setLeftOutImages(const std::vector<int>& images)
{
    const std::set<S32> now(images.begin(), images.end());
    if (now != mLeftOut)
    {
        mLeftOut = now;
        mClock.changed(mNow); // (a quote of the model with those textures in it is never used)
        mGate.touch();
    }
}

int SSNewUIModelEngine::blocking() const
{
    int n = 0;
    for (const ssmodel::Problem& p : mFacts.problems)
    {
        n += ssmodel::blocks(p, mSettings.skin) ? 1 : 0;
    }
    return n;
}

void SSNewUIModelEngine::refreshFacts()
{
    SSModelFacts f;
    LLFloaterModelPreview* fmp = uploader();
    LLModelPreview* mp = fmp ? fmp->modelPreview() : nullptr;
    if (!mp)
    {
        mFacts = f;
        return;
    }
    f.read = mStep == Step::Ready;
    f.analysing = fmp->analysingCount() > 0;
    f.settled = f.read && fmp->isBulkSettled() && !f.analysing && (!mSettings.textures || mp->areTexturesReady());
    f.permissionKnown = fmp->isUploadPermissionKnown();
    f.permitted = fmp->hasUploadPermission();

    LLVector3 lo(F32_MAX, F32_MAX, F32_MAX), hi(-F32_MAX, -F32_MAX, -F32_MAX);
    std::set<std::string> textures, moved;
    for (const LLModelInstance& instance : mp->uploadData())
    {
        SSModelLink link;
        link.name = instance.mLabel.empty() && instance.mModel ? instance.mModel->mLabel : instance.mLabel;
        LLVector3 llo(F32_MAX, F32_MAX, F32_MAX), lhi(-F32_MAX, -F32_MAX, -F32_MAX);
        LLVector3 olo(F32_MAX, F32_MAX, F32_MAX), ohi(-F32_MAX, -F32_MAX, -F32_MAX); // in its own frame
        if (const LLModel* model = instance.mModel)
        {
            for (S32 face = 0; face < model->getNumVolumeFaces(); ++face)
            {
                const LLVolumeFace& vf = model->getVolumeFace(face);
                if (!vf.mNumVertices || !vf.mExtents)
                {
                    continue;
                }
                const F32* e0 = vf.mExtents[0].getF32ptr();
                const F32* e1 = vf.mExtents[1].getF32ptr();
                olo.set(llmin(olo.mV[0], e0[0]), llmin(olo.mV[1], e0[1]), llmin(olo.mV[2], e0[2]));
                ohi.set(llmax(ohi.mV[0], e1[0]), llmax(ohi.mV[1], e1[1]), llmax(ohi.mV[2], e1[2]));
                for (int c = 0; c < 8; ++c)
                {
                    const LLVector3 corner(c & 1 ? e1[0] : e0[0], c & 2 ? e1[1] : e0[1], c & 4 ? e1[2] : e0[2]);
                    const LLVector3 p = corner * instance.mTransform;
                    llo.set(llmin(llo.mV[0], p.mV[0]), llmin(llo.mV[1], p.mV[1]), llmin(llo.mV[2], p.mV[2]));
                    lhi.set(llmax(lhi.mV[0], p.mV[0]), llmax(lhi.mV[1], p.mV[1]), llmax(lhi.mV[2], p.mV[2]));
                }
            }
            // skin: bones, and the joints the file moves (as the classic rigging tab counts them)
            const LLMeshSkinInfo& skin = model->mSkinInfo;
            f.bones = llmax(f.bones, (int)skin.mJointNames.size());
            const U32 joints = LLSkinningUtil::getMeshJointCount(&skin);
            if (skin.mAlternateBindMatrix.size() == joints)
            {
                for (U32 j = 0; j < joints && j < skin.mJointNames.size(); ++j)
                {
                    LLJoint* joint = LLModelPreview::lookupJointByName(skin.mJointNames[j], mp);
                    if (joint && joint->aboveJointPosThreshold(LLVector3(skin.mAlternateBindMatrix[j].getTranslation())))
                    {
                        moved.insert(skin.mJointNames[j]);
                    }
                }
            }
        }
        if (lhi.mV[0] >= llo.mV[0])
        {
            // its distances from its own size and scale (as LLVOVolume takes them), never the rotated box (ownExtent)
            double m[3][3];
            for (int r = 0; r < 3; ++r)
            {
                for (int c = 0; c < 3; ++c)
                {
                    m[r][c] = instance.mTransform.mMatrix[r][c];
                }
            }
            link.extent = ssmodel::ownExtent({ ohi.mV[0] - olo.mV[0], ohi.mV[1] - olo.mV[1], ohi.mV[2] - olo.mV[2] }, m);
            link.lo = llo;
            link.hi = lhi;
            lo.set(llmin(lo.mV[0], llo.mV[0]), llmin(lo.mV[1], llo.mV[1]), llmin(lo.mV[2], llo.mV[2]));
            hi.set(llmax(hi.mV[0], lhi.mV[0]), llmax(hi.mV[1], lhi.mV[1]), llmax(hi.mV[2], lhi.mV[2]));
        }
        for (S32 lod = 0; lod <= LLModel::LOD_HIGH; ++lod)
        {
            link.tris[lod] = face_tris(instance.mLOD[lod]);
        }
        // #703: each face's material name, as the importer stored them
        if (const LLModel* high = instance.mLOD[LLModel::LOD_HIGH].notNull() ? instance.mLOD[LLModel::LOD_HIGH].get() : instance.mModel.get())
        {
            link.faceMaterials = high->mMaterialList;
        }
        for (const auto& material : instance.mMaterial)
        {
            if (!material.second.mDiffuseMapFilename.empty())
            {
                textures.insert(material.second.mDiffuseMapFilename);
            }
        }
        f.links.push_back(link);
    }
    if (hi.mV[0] >= lo.mV[0])
    {
        f.size = { hi.mV[0] - lo.mV[0], hi.mV[1] - lo.mV[1], hi.mV[2] - lo.mV[2] };
    }
    f.rigged = f.bones > 0;
    f.jointsMoved = (int)moved.size();
    f.texturesInFile = (int)textures.size();

    const U32 in_file = fmp->getBulkInFileRoles();
    for (S32 lod = 0; lod <= LLModel::LOD_HIGH; ++lod)
    {
        f.inFile[lod] = lod == LLModel::LOD_HIGH || (in_file & (1u << lod));
    }
    for (S32 lod = 0; lod <= LLModel::LOD_HIGH; ++lod)
    {
        SSModelLevel& level = f.levels[lod];
        if (lod == LLModel::LOD_HIGH)
        {
            level.source = LLModelPreview::LOD_FROM_FILE;
        }
        else if (LLComboBox* combo = fmp->findChild<LLComboBox>("lod_source_" + lod_name[lod]))
        {
            level.source = combo->getCurrentIndex();
        }
        level.file = mp->mLODFile[lod];
        level.foundByName = mFoundByName[lod];
        for (const SSModelLink& link : f.links)
        {
            level.tris += link.tris[lod];
        }
    }

    if (!mHullsStale)
    {
        for (const LLPointer<LLModel>& mdl : mp->mModel[LLModel::LOD_PHYSICS])
        {
            if (mdl.notNull())
            {
                f.hulls += (int)mdl->mPhysics.mHull.size();
                for (const LLModel::hull& hull : mdl->mPhysics.mHull)
                {
                    f.hullPoints += (int)hull.size();
                }
            }
        }
    }

    mFacts = f;
    if (mStep == Step::Ready)
    {
        refreshProblems(fmp);
    }
}

void SSNewUIModelEngine::refreshProblems(LLFloaterModelPreview* fmp)
{
    LLModelPreview* mp = fmp->modelPreview();
    std::vector<ssmodel::Problem> found;
    auto add = [&found](const ssmodel::Problem& p)
    {
        for (const ssmodel::Problem& q : found)
        {
            if (q.what == p.what && q.lod == p.lod)
            {
                return; // once per level
            }
        }
        found.push_back(p);
    };

    // The load: the state the loader ended in, and the files that could not be read.
    const U32 state = mp->getLoadState();
    ssmodel::LoadState load = ssmodel::LoadState::Ok;
    if (state == LLModelLoader::ERROR_MATERIALS)
    {
        load = ssmodel::LoadState::Materials;
    }
    else if (state > LLModelLoader::ERROR_MODEL)
    {
        const U32 code = state - LLModelLoader::ERROR_MODEL;
        load = code == LLModel::VERTEX_NUMBER_OVERFLOW ? ssmodel::LoadState::VertexOverflow
             : code == LLModel::BAD_ELEMENT            ? ssmodel::LoadState::BadElement
                                                       : ssmodel::LoadState::OtherError;
    }
    else if (state >= LLModelLoader::ERROR_PARSING)
    {
        load = ssmodel::LoadState::Parsing;
    }
    if (load != ssmodel::LoadState::Ok)
    {
        // Levels that do not match are on the level with a file of its own (else Medium).
        S32 lod = LLModel::LOD_HIGH;
        if (load == ssmodel::LoadState::Materials)
        {
            lod = LLModel::LOD_MEDIUM;
            for (S32 l = LLModel::LOD_MEDIUM; l >= 0; --l)
            {
                if (mp->lodUploadStatus(l) >= 2 || !mp->mLODFile[l].empty())
                {
                    lod = l;
                    break;
                }
            }
        }
        if (std::optional<ssmodel::Problem> p = ssmodel::fromLoadState(load, lod))
        {
            add(*p);
        }
    }
    for (S32 lod : mp->mLodsWithParsingError)
    {
        ssmodel::Problem p;
        p.what = ssmodel::What::Unreadable;
        p.lod = lod;
        add(p);
    }
    if (mp->mBaseModel.empty())
    {
        ssmodel::Problem p;
        p.what = ssmodel::What::Unreadable;
        p.lod = LLModel::LOD_HIGH;
        add(p);
    }
    // Each level as the classic status found it.
    for (S32 lod = 0; lod < LLModel::LOD_HIGH; ++lod)
    {
        if (mp->lodUploadStatus(lod) < 2)
        {
            continue;
        }
        ssmodel::Problem p;
        p.lod = lod;
        p.what = mp->lodStatusKey(lod) == "mesh_status_missing_lod" ? ssmodel::What::EmptyLevel : ssmodel::What::LevelsDiffer;
        add(p);
    }

    // The loader's warnings, the unknown bones folded into one.
    std::vector<ssmodel::Problem> warnings;
    const LLSD& logged = mp->loadWarnings();
    for (LLSD::array_const_iterator it = logged.beginArray(); it != logged.endArray(); ++it)
    {
        const LLSD& w = *it;
        const int count = w.has("[COUNT]") ? w["[COUNT]"].asInteger() : w["[JOINTS]"].asInteger();
        warnings.push_back(ssmodel::fromLoaderMessage(w["Message"].asString(), w["lod"].asInteger(), w["[NAME]"].asString(),
                                                      count, w["[MAX]"].asInteger()));
    }
    for (const ssmodel::Problem& p : ssmodel::merged(warnings))
    {
        if (p.what == ssmodel::What::Unreadable || p.what == ssmodel::What::Other)
        {
            found.push_back(p); // each its own line
        }
        else
        {
            add(p);
        }
    }

    if (mp->mHasDegenerate)
    {
        ssmodel::Problem p;
        p.what = ssmodel::What::ThinPhysicsTriangles;
        add(p);
    }
    if (mp->physicsOverVertexLimit())
    {
        ssmodel::Problem p;
        p.what = ssmodel::What::PhysicsTooManyVertices;
        add(p);
    }
    if (mSettings.skin && mSettings.joints && !mp->isRigValidForJointPositionUpload())
    {
        ssmodel::Problem p;
        p.what = ssmodel::What::JointsInvalid;
        add(p);
    }
    if (fmp->isUploadPermissionKnown() && !fmp->hasUploadPermission())
    {
        ssmodel::Problem p;
        p.what = ssmodel::What::NoPermission;
        add(p);
    }
    mFacts.problems = found;
}

void SSNewUIModelEngine::analyse()
{
    if (LLFloaterModelPreview* fmp = uploader())
    {
        mHullsStale = false;
        fmp->startAnalyse();
        mClock.changed(mNow); // (new hulls: a quote of the old physics is never used)
        mGate.touch();
    }
}

void SSNewUIModelEngine::forgetQuote(LLFloaterModelPreview* fmp)
{
    mClock.reset();
    mQuote = SSModelQuote();
    mQuoteGen = 0;
    if (fmp)
    {
        fmp->forgetBulkFeeQuote();
    }
}

namespace
{
uint64_t mix(uint64_t h, uint64_t v)
{
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    return h;
}
}

uint64_t SSNewUIModelEngine::contentKey() const
{
    uint64_t h = 1469598103934665603ull;
    h = mix(h, mFacts.read);
    h = mix(h, mFacts.analysing);
    h = mix(h, (uint64_t)mFacts.hulls);
    h = mix(h, (uint64_t)mFacts.hullPoints);
    h = mix(h, (uint64_t)mFacts.links.size());
    h = mix(h, (uint64_t)(mSettings.root + 1)); // #703: the root link goes up first
    for (const S32 image : mLeftOut)
    {
        h = mix(h, (uint64_t)(image + 2)); // #703: images a material uploads are not in the model
    }
    for (const SSModelLevel& level : mFacts.levels)
    {
        h = mix(h, (uint64_t)level.tris);
        h = mix(h, (uint64_t)(level.source + 1));
    }
    if (LLFloaterModelPreview* fmp = uploader())
    {
        if (LLModelPreview* mp = fmp->modelPreview())
        {
            for (const LLPointer<LLModel>& mdl : mp->mModel[LLModel::LOD_PHYSICS])
            {
                h = mix(h, mdl.notNull() ? (uint64_t)face_tris(mdl) : 0);
            }
        }
    }
    return h;
}

uint64_t SSNewUIModelEngine::stateSnapshot(LLFloaterModelPreview* fmp) const
{
    LLModelPreview* mp = fmp ? fmp->modelPreview() : nullptr;
    uint64_t h = 1469598103934665603ull;
    h = mix(h, (uint64_t)mStep);
    h = mix(h, mp != nullptr);
    if (mp)
    {
        h = mix(h, (uint64_t)fmp->analysingCount());
        h = mix(h, fmp->isBulkSettled());
        h = mix(h, fmp->isUploadPermissionKnown());
        h = mix(h, fmp->hasUploadPermission());
        h = mix(h, mp->areTexturesReady());
        h = mix(h, (uint64_t)mp->uploadData().size());
        h = mix(h, (uint64_t)mp->getLoadState());
    }
    return h;
}

void SSNewUIModelEngine::cancelAnalyse()
{
    if (LLFloaterModelPreview* fmp = uploader())
    {
        fmp->cancelAnalyse();
    }
}

void SSNewUIModelEngine::setDistance(double d)
{
    mDistance = d > 0 ? d : 0;
}

void SSNewUIModelEngine::pick(S32 link)
{
    mPicked = link;
    if (LLFloaterModelPreview* fmp = uploader())
    {
        if (LLModelPreview* mp = fmp->modelPreview())
        {
            mp->setPickedLink(link);
        }
    }
}

bool SSNewUIModelEngine::pickAt(float u, float v)
{
    LLFloaterModelPreview* fmp = uploader();
    LLModelPreview*        mp  = fmp ? fmp->modelPreview() : nullptr;
    LLVector3              origin, dir;
    if (!mp || !mp->pickRay(u, v, origin, dir))
    {
        return false;
    }
    S32 best = -1;
    F32 smallest = F32_MAX;
    for (size_t i = 0; i < mFacts.links.size(); ++i)
    {
        const SSModelLink& link = mFacts.links[i];
        if (link.hi.mV[0] < link.lo.mV[0])
        {
            continue; // (nothing in it)
        }
        // the slab test: where the ray is inside the box on every axis
        F32  near_t = 0.f, far_t = F32_MAX;
        bool hit = true;
        for (int a = 0; a < 3 && hit; ++a)
        {
            if (fabsf(dir.mV[a]) < 1e-6f)
            {
                hit = origin.mV[a] >= link.lo.mV[a] && origin.mV[a] <= link.hi.mV[a];
                continue;
            }
            F32 t0 = (link.lo.mV[a] - origin.mV[a]) / dir.mV[a];
            F32 t1 = (link.hi.mV[a] - origin.mV[a]) / dir.mV[a];
            if (t0 > t1)
            {
                std::swap(t0, t1);
            }
            near_t = llmax(near_t, t0);
            far_t  = llmin(far_t, t1);
            hit    = near_t <= far_t;
        }
        const F32 volume = (link.hi.mV[0] - link.lo.mV[0]) * (link.hi.mV[1] - link.lo.mV[1]) * (link.hi.mV[2] - link.lo.mV[2]);
        if (hit && volume < smallest)
        {
            smallest = volume;
            best     = (S32)i;
        }
    }
    pick(best);
    return best >= 0;
}

void SSNewUIModelEngine::view(const std::string& option, bool on)
{
    if (LLFloaterModelPreview* fmp = uploader())
    {
        fmp->setViewOption(option, on);
    }
}

bool SSNewUIModelEngine::viewing(const std::string& option) const
{
    LLFloaterModelPreview* fmp = uploader();
    LLModelPreview*        mp  = fmp ? fmp->modelPreview() : nullptr;
    if (!mp)
    {
        return false;
    }
    const auto it = mp->mViewOption.find(option);
    return it != mp->mViewOption.end() && it->second;
}

void SSNewUIModelEngine::orbit(S32 dx, S32 dy)
{
    if (LLFloaterModelPreview* fmp = uploader())
    {
        fmp->orbit(dx, dy);
    }
}

void SSNewUIModelEngine::zoom(S32 clicks)
{
    if (LLFloaterModelPreview* fmp = uploader())
    {
        fmp->zoomBy(clicks);
    }
}

void SSNewUIModelEngine::frame()
{
    if (LLFloaterModelPreview* fmp = uploader())
        if (LLModelPreview* mp = fmp->modelPreview())
            mp->resetPreviewTarget();
}

LLViewerTexture* SSNewUIModelEngine::preview() const
{
    LLFloaterModelPreview* fmp = uploader();
    return fmp ? fmp->modelPreview() : nullptr;
}

bool SSNewUIModelEngine::upload(U32 batch, const LLUUID& into, std::function<void(const LLBulkUpload::FileOutcome&)> done)
{
    // Only on a quote of exactly these settings: the server's upload address belongs to its quote.
    if (!mClock.fresh() || mUploading || mStep != Step::Ready || !mFacts.settled || blocking() > 0)
    {
        return false;
    }
    LLFloaterModelPreview* fmp = uploader();
    if (!fmp || !fmp->isUploadPermissionKnown() || !fmp->hasUploadPermission() || fmp->getQuotedFee() < 0)
    {
        return false;
    }
    mDone = std::move(done);
    mUploading = true;
    mGate.touch();
    fmp->setUploadDestination(into);
    fmp->setBulkProgressBatch(batch);
    pushExtras(fmp);
    fmp->uploadNow();
    return true;
}

void SSNewUIModelEngine::showClassic()
{
    LLFloaterModelPreview* fmp = uploader();
    if (!fmp || mUploading)
    {
        return;
    }
    fmp->cancelAnalyse();
    forgetQuote(fmp); // (an answer still out never sets the classic uploader's address)
    mOwner = nullptr;
    mOwnerPriority = false;
    mStep = Step::Idle;
    fmp->setBulkMode(false);
    LLFloaterModelPreview::setUploadDriver(nullptr);
    fmp->openFloater(); // the same model with its settings
}

bool SSNewUIModelEngine::onPreviewUploadRequested(LLFloaterModelPreview*)
{
    if (!mUploading)
    {
        return false; // only the engine's own upload() sends
    }
    LLBulkUpload::FileOutcome sent;
    sent.state = LLBulkUpload::FileOutcome::Sent;
    sent.cost = llmax(mQuote.fee, 0); // (the one Sent the row hears: with what it costs)
    if (mDone)
    {
        mDone(sent);
    }
    return true;
}

void SSNewUIModelEngine::onPreviewFeeReceived(LLFloaterModelPreview* fmp)
{
    if (!mClock.inFlight() || mQuoteGen != mClock.sent())
    {
        return; // not the request out now (one forgotten with its model)
    }
    const LLSD& result = fmp->quoteResult();
    mQuote.fee = result["upload_price"].asInteger();
    mQuote.landImpact = result["resource_cost"].asReal();
    mQuote.download = result["model_streaming_cost"].asReal();
    mQuote.physics = result["physics_cost"].asReal();
    mQuote.server = result["simulation_cost"].asReal();
    mQuote.textureFee = result["upload_price_breakdown"]["texture"].asInteger();
    mQuote.error.clear();
    // No upload address with the answer: Upload cannot use it (getQuotedFee() is -1).
    mClock.answered(mQuoteGen, fmp->getQuotedFee() >= 0);
}

void SSNewUIModelEngine::onPreviewFeeError(LLFloaterModelPreview*, S32 status, const std::string& reason)
{
    if (!mClock.inFlight() || mQuoteGen != mClock.sent())
    {
        return;
    }
    mQuote.error = reason.empty() ? llformat("%d", status) : reason;
    mClock.answered(mQuoteGen, false);
}

void SSNewUIModelEngine::onPreviewUploadDone(LLFloaterModelPreview*, bool success, bool charge_unknown, const std::string& reason,
                                             const LLUUID& item)
{
    mUploading = false;
    mUploaded = success;
    // Any attempt spends the quote: its address is used, so uploading again needs a new quote. One that went, or may
    // have been charged, asks none by itself (the person's Upload again or a change does); a known-uncharged
    // failure asks again at once.
    mClock.spent(mNow, success || charge_unknown);
    if (LLFloaterModelPreview* fmp = uploader())
    {
        fmp->forgetBulkFeeQuote();
    }
    mGate.touch();
    LLBulkUpload::FileOutcome outcome;
    if (success)
    {
        outcome.state = LLBulkUpload::FileOutcome::Done;
        outcome.item = item;
        outcome.cost = llmax(mQuote.fee, 0);
    }
    else
    {
        outcome.state = LLBulkUpload::FileOutcome::Failed;
        outcome.reason = reason;
        outcome.charge_unknown = charge_unknown;
    }
    std::function<void(const LLBulkUpload::FileOutcome&)> done = std::move(mDone);
    mDone = nullptr;
    if (done)
    {
        done(outcome);
    }
    if (mReleaseAfterUpload)
    {
        finishRelease();
    }
}

void SSNewUIModelEngine::onPreviewClosed(LLFloaterModelPreview* fmp)
{
    // The classic uploader took the hidden one over (a single model opened in it): the engine lets go.
    mOwner = nullptr;
    mOwnerPriority = false;
    mReleaseAfterUpload = false;
    mUploading = false;
    mDone = nullptr;
    mStep = Step::Idle;
    mCompanions.clear();
    forgetQuote(fmp); // (an answer still out never sets the classic uploader's address)
    fmp->setBulkMode(false);
    LLFloaterModelPreview::setUploadDriver(nullptr);
}

std::string ssNewUIModelNameFromFile(const std::string& file)
{
    const ssuploadnames::Suffixes order = model_order(file, model_group(file));
    return ssmodel::nameFromFile(file, { order[LLModel::LOD_HIGH] });
}
