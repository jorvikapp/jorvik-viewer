/**
 * @file llbulkupload.cpp
 * @brief Bulk upload without stalls (#1443).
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

#include "llbulkupload.h"
#include "llmaterialnames.h"

#include "llbvhconsts.h"          // MAX_ANIM_DURATION
#include "lldbstrings.h"          // DB_INV_ITEM_NAME_STR_LEN

#include "llagent.h"
#include "llagentbenefits.h"
#include "llappviewer.h"          // gDisconnected
#include "llaudiofiledecode.h"
#include "llfilesystem.h"
#include "llfloaterperms.h"
#include "llgltfmaterial.h"
#include "llimage.h"
#include "llimagej2c.h"
#include "llinventorymodel.h"
#include "llj2cuploadoptions.h"
#include "llmaterialeditor.h"
#include "llnotecardtextupload.h"
#include "llpermissions.h"
#include "llscriptfileupload.h"
#include "llsdserialize.h"
#include "llsoundnotecardupload.h"
#include "llsoundsplitupload.h"
#include "lltimer.h"
#include "lltinygltfhelper.h"
#include "lltrans.h"
#include "lluploadqueue.h"
#include "lladmissionutil.h"
#include <limits>
#include <array>
#include "llviewerassetupload.h"
#include "llviewercontrol.h"
#include "llviewermenufile.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"
#include "llvorbisencode.h"       // check_for_invalid_wav_formats()
#include "sluploadalpha.h"
#include "ssnewuicodeedit.h"      // ssedit::fromUtf8

namespace
{
    const S32 MAX_DIM = LLViewerFetchedTexture::MAX_IMAGE_SIZE_DEFAULT;

    bool is_gltf(const std::string& ext)
    {
        return ext == "gltf" || ext == "glb";
    }

    // The size a material texture uploads at (convertToUploadFile: each side to a power of two).
    void material_size(const tinygltf::Image* image, S32& w, S32& h)
    {
        w = h = 0;
        // as LLTinyGLTFHelper::getTexture: 8 bits, at most 4 channels
        if (image && image->bits == 8 && image->component <= 4 && image->width > 0 && image->height > 0)
        {
            w = LLImageRaw::biasedDimToPowerOfTwo(image->width, MAX_DIM);
            h = LLImageRaw::biasedDimToPowerOfTwo(image->height, MAX_DIM);
        }
    }

    // #703: the glTF image a texture index reads (-1: none)
    S32 image_of(const tinygltf::Model& model, S32 texture_index)
    {
        return texture_index >= 0 && texture_index < (S32)model.textures.size() ? (S32)model.textures[texture_index].source : -1;
    }

    // #703: the images a material's four textures are made of (what ssmat::TexKey tells apart). ORM's own image is the
    // metallic-roughness one; the occlusion image packed into it is its second, when it is a different texture.
    void material_images(const tinygltf::Model& model, const tinygltf::Material& in, S32 (&image)[LLBulkUpload::MATERIAL_SLOTS], S32& occlusion)
    {
        image[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR] = image_of(model, in.pbrMetallicRoughness.baseColorTexture.index);
        image[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL] = image_of(model, in.normalTexture.index);
        image[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS] = image_of(model, in.pbrMetallicRoughness.metallicRoughnessTexture.index);
        image[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE] = image_of(model, in.emissiveTexture.index);
        occlusion = in.occlusionTexture.index != in.pbrMetallicRoughness.metallicRoughnessTexture.index
                        ? image_of(model, in.occlusionTexture.index) : -1;
    }

    void texture_limit(bool allow_2k, S32& max_w, S32& max_h)
    {
        max_w = allow_2k ? gSavedSettings.getS32("max_texture_dimension_X") : 1024;
        max_h = allow_2k ? gSavedSettings.getS32("max_texture_dimension_Y") : 1024;
    }

    typedef std::function<void(const LLBulkUpload::FileOutcome&)> outcome_f;
    typedef LLBulkUpload::FileOutcome Outcome;

    // Tells a row how one of its items went, when the row asked (the Upload window): with what it
    // cost (done, or charged before it failed) and what its retry would cost.
    void tell_outcome(const outcome_f& to, Outcome::State state, const LLUUID& item = LLUUID::null,
                      const std::string& reason = std::string(), bool charge_unknown = false,
                      std::function<bool()> retry = nullptr, S32 cost = 0, S32 retry_cost = 0, S32 index = -1)
    {
        if (!to) return;
        Outcome outcome;
        outcome.state = state;
        outcome.item = item;
        outcome.reason = reason;
        outcome.charge_unknown = charge_unknown;
        outcome.retry = std::move(retry);
        outcome.cost = cost;
        outcome.retry_cost = outcome.retry ? retry_cost : 0;
        outcome.index = index; // #703
        to(outcome);
    }

    // One item that ended before anything was sent: the batch counts it failed here.
    void fail_item(U32 batch, const std::string& name, const outcome_f& to, const std::string& reason,
                   std::function<bool()> retry = nullptr)
    {
        LLUploadTracker::Failure failure;
        failure.mName = name;
        failure.mReason = reason;
        LLUploadTracker::instance().failed(batch, failure);
        tell_outcome(to, Outcome::Failed, LLUUID::null, reason, false, std::move(retry));
    }

    // A text file's lines, as the script window holds them.
    std::vector<std::u32string> text_lines(const std::string& utf8)
    {
        std::vector<std::u32string> lines(1);
        for (const char32_t c : ssedit::fromUtf8(utf8))
        {
            if (c == U'\n')
                lines.emplace_back();
            else
                lines.back() += c;
        }
        return lines;
    }

    // The Upload window: what a glTF file holds, from its description.
    ssupload::GltfFacts gltf_facts(const tinygltf::Model& model)
    {
        ssupload::GltfFacts facts;
        facts.meshes = (int)model.meshes.size();
        facts.materials = (int)model.materials.size();
        for (const tinygltf::Material& m : model.materials)
        {
            facts.beyond_base |= m.normalTexture.index >= 0 || m.occlusionTexture.index >= 0 || m.emissiveTexture.index >= 0 ||
                                 m.pbrMetallicRoughness.metallicRoughnessTexture.index >= 0 || !m.extensions.empty();
        }
        return facts;
    }

    bool no_image(tinygltf::Image*, const int, std::string*, std::string*, int, int, const unsigned char*, int, void*)
    {
        return true;
    }

    // A glTF file with no materials (which the material reader refuses): its description only.
    bool load_gltf_description(const std::string& file, tinygltf::Model& model)
    {
        tinygltf::TinyGLTF loader;
        loader.SetImageLoader(&no_image, nullptr);
        std::string error, warning;
        return gDirUtilp->getExtension(file) == "glb" ? loader.LoadBinaryFromFile(&model, &error, &warning, file)
                                                      : loader.LoadASCIIFromFile(&model, &error, &warning, file);
    }

    //-------------------------------------------------------------------------
    // A picture, sound or animation of the Upload window's batch: tells its row how it went, and
    // is offered again (as an upload of its own) when nothing was charged.
    class LLBulkFileUploadInfo : public LLNewFileResourceUploadInfo
    {
    public:
        struct Source
        {
            std::string mFile;
            std::string mName;
            S32         mCost = 0;
            LLUUID      mDest;
            bool        mTexture = false;
            S32         mMaxW = 0;
            S32         mMaxH = 0;
            bool        mLossless = false;
            outcome_f   mOnOutcome;
        };

        explicit LLBulkFileUploadInfo(const Source& source)
        :   LLNewFileResourceUploadInfo(source.mFile, source.mName, source.mName, 0, LLFolderType::FT_NONE, LLInventoryType::IT_NONE,
                                        LLFloaterPerms::getNextOwnerPerms("Uploads"), LLFloaterPerms::getGroupPerms("Uploads"),
                                        LLFloaterPerms::getEveryonePerms("Uploads"), source.mCost, source.mDest),
            mSource(source)
        {
            if (mSource.mTexture)
            {
                setBulkImageLimit(mSource.mMaxW, mSource.mMaxH);
            }
            setLossless(mSource.mLossless);
            // the copy of the source and the row's callback
            setAdditionalRetainedBytes(sizeof(Source) + mSource.mFile.capacity() + mSource.mName.capacity() + 4096);
        }

        LLSD generatePostBody() override
        {
            LLSD body = LLNewFileResourceUploadInfo::generatePostBody();
            if (!mSent && !mTold)
            {
                mSent = true;
                tell_outcome(mSource.mOnOutcome, Outcome::Sent);
            }
            return body;
        }

        LLUUID finishUpload(LLSD& result) override
        {
            const LLUUID item = LLNewFileResourceUploadInfo::finishUpload(result);
            if (!mTold)
            {
                mTold = true;
                tell_outcome(mSource.mOnOutcome, Outcome::Done, getItemId().notNull() ? getItemId() : item, std::string(), false,
                             nullptr, mSource.mCost);
            }
            return item;
        }

        bool failedUpload(LLSD& result, std::string& reason) override
        {
            const bool unknown = result["charge_unknown"].asBoolean();
            if (!mTold)
            {
                mTold = true;
                tell_outcome(mSource.mOnOutcome, Outcome::Failed, LLUUID::null, reason, unknown, unknown ? nullptr : retry(), 0,
                             mSource.mCost);
            }
            return false;
        }

        void onCancelled() override
        {
            if (!mTold)
            {
                mTold = true;
                tell_outcome(mSource.mOnOutcome, Outcome::Cancelled);
            }
        }

        // The toast's retry: none when the row has its own (one retry per failed item, or the
        // file could be uploaded and charged twice).
        ptr_t makeRetry() const override
        {
            return mSource.mOnOutcome ? ptr_t() : fresh();
        }

    private:
        // A new transaction from the same file, on a bar of its own.
        ptr_t fresh() const
        {
            return std::make_shared<LLBulkFileUploadInfo>(mSource);
        }

        // The row's retry: once; it says whether it was admitted.
        std::function<bool()> retry() const
        {
            const Source source = mSource;
            auto used = std::make_shared<bool>(false);
            return [source, used]()
            {
                if (*used) return false;
                // used up only when admitted: a refused upload leaves the retry for later
                if (LLViewerAssetUpload::CheckAdmission(upload_new_resource(std::make_shared<LLBulkFileUploadInfo>(source)))) *used = true;
                return *used;
            };
        }

        Source mSource;
        bool   mSent = false;
        bool   mTold = false;
    };

    //-------------------------------------------------------------------------
    // A material's texture, already encoded into the asset cache by the worker: only sent.
    class LLMaterialTextureUploadInfo : public LLResourceUploadInfo
    {
    public:
        typedef std::function<void(const LLUUID& new_asset)> done_f;
        typedef std::function<void(const std::string& reason, bool charge_unknown)> failed_f;

        LLMaterialTextureUploadInfo(const LLTransactionID& tid, const std::string& name, S32 cost, const LLUUID& folder,
                                    done_f done, failed_f failed)
        :   LLResourceUploadInfo(tid, LLAssetType::AT_TEXTURE, name, name, 0, LLFolderType::FT_TEXTURE, LLInventoryType::IT_TEXTURE,
                                 LLFloaterPerms::getNextOwnerPerms("Uploads"), LLFloaterPerms::getGroupPerms("Uploads"),
                                 LLFloaterPerms::getEveryonePerms("Uploads"), cost, folder, false),
            mDone(done),
            mFailed(failed)
        {
        }

        LLUUID finishUpload(LLSD& result) override
        {
            LLUUID item = LLResourceUploadInfo::finishUpload(result);
            done_f done;
            done.swap(mDone);
            mFailed = nullptr;
            if (done)
            {
                done(result["new_asset"].asUUID());
            }
            return item;
        }

        bool failedUpload(LLSD& result, std::string& reason) override
        {
            failed_f failed;
            failed.swap(mFailed);
            mDone = nullptr;
            if (failed)
            {
                failed(reason, result["charge_unknown"].asBoolean());
            }
            return true; // the material reports it
        }

    private:
        done_f   mDone;
        failed_f mFailed;
    };

    //-------------------------------------------------------------------------
    // The materials of one glTF file. One pipeline job: the worker loads the file once and
    // encodes every texture into the asset cache; the main thread then sends one material at a
    // time (its textures, then the material item) and frees the slot when all have finished.
    class MaterialFileJob : public std::enable_shared_from_this<MaterialFileJob>
    {
    public:
        struct Tex
        {
            bool            mHas = false;
            std::string     mName;
            LLTransactionID mTid;
            LLAssetID       mAsset;
            S32             mW = 0;
            S32             mH = 0;
            LLUUID          mNewAsset;
            bool            mFailed = false;   // #703: its upload failed
            bool            mUnknown = false;  // #703: ...and may have been charged
        };
        struct Mat
        {
            S32         mIndex = 0;
            S32         mQuoted = 0;
            std::string mName;
            std::string mDesc;
            std::string mError;
            Tex         mTex[LLBulkUpload::MATERIAL_SLOTS];
            LLColor4    mBaseColor;
            LLColor3    mEmissive;
            F32         mMetallic = 1.f;
            F32         mRoughness = 1.f;
            std::string mAlphaMode;
            F32         mAlphaCutoff = 0.5f;
            // main thread, while it uploads
            S32         mPending = 0;
            S32         mUploaded = 0;
            bool        mFailed = false;
            bool        mChargeUnknown = false;
            std::string mFailReason;
            bool        mStarted = false, mCreateAdmitted = false, mFinished = false;
            unsigned    mSubmittedMask = 0, mCompletedMask = 0;
            std::array<LLResourceUploadInfo::ptr_t, LLBulkUpload::MATERIAL_SLOTS> mInfos{};
            // #703: a texture two materials share is sent once, by the first (file order) that uses it: the others
            // borrow it. A texture already up from an earlier try is reused: mReused, its asset in mTex[k].mNewAsset.
            LLBulkUpload::MaterialScan mScan;
            ssmat::TexKey mKey[LLBulkUpload::MATERIAL_SLOTS];
            S32         mBorrowMat[LLBulkUpload::MATERIAL_SLOTS] = {-1, -1, -1, -1};
            S32         mBorrowSlot[LLBulkUpload::MATERIAL_SLOTS] = {};
            bool        mReused[LLBulkUpload::MATERIAL_SLOTS] = {};
            ssmat::MatState mState = ssmat::MatState::Waiting;
            LLUUID      mItem, mItemAsset;
        };

        static LLAdmission submit(const std::string& file, const std::vector<LLBulkUpload::MaterialScan>& materials,
                           const std::vector<S32>& quotes, const LLUUID& dest, U32 batch, const outcome_f& on_outcome = outcome_f(),
                           const std::string& own_bar = std::string(),
                           const std::map<ssmat::TexKey, LLUUID>& reuse = std::map<ssmat::TexKey, LLUUID>(),
                           const std::function<void(const LLBulkUpload::MaterialReport&)>& finish = std::function<void(const LLBulkUpload::MaterialReport&)>())
        try
        {
            if (materials.empty() || materials.size() > 64 || file.capacity() > 65536)
                return LLAdmission::refused(LLAdmission::Code::TooLarge);
            for (const auto& material : materials)
                if (material.mName.capacity() > 4096) return LLAdmission::refused(LLAdmission::Code::TooLarge);
            std::shared_ptr<MaterialFileJob> job(new MaterialFileJob());
            job->mFile = file;
            job->mDest = dest;
            job->mBatch = batch;
            job->mOnOutcome = on_outcome;
            job->mReuse = reuse;
            job->mFinish = finish;
            job->mMats.resize(materials.size());
            for (size_t i = 0; i < materials.size(); ++i)
            {
                job->mMats[i].mScan = materials[i];
                job->mMats[i].mIndex = materials[i].mIndex;
                job->mMats[i].mName = materials[i].mName;
                job->mMats[i].mQuoted = i < quotes.size() ? quotes[i] : 0;
            }

            LLUploadQueue::Job q;
            q.mName = gDirUtilp->getBaseFileName(file, false);
            q.mBatch = batch;
            q.mBefore = [job]() { job->before(); };
            q.mWork = [job]() { job->work(); };
            // Reserve bounded post-worker names/errors/descriptions, as well as
            // the source graph pinned by child callbacks.
            job->mDeclaredBytes = sizeof(MaterialFileJob) + file.capacity() + job->mMats.capacity() * sizeof(Mat) + materials.size() * 65536 +
                                  (on_outcome ? 4096 : 0);
            q.mRetainedBytes = job->mDeclaredBytes;
            q.mAfter = [job](std::function<void()> release) { return job->after(std::move(release)); };
            q.mCancel = [job](bool prepared) { job->cancel(prepared); };
            const LLAdmission admission = LLUploadQueue::instance().submit(q);
            if (admission.accepted() && batch == 0 && !own_bar.empty())
            {
                // A retry: its bar only once the queue took it (a refusal leaves none behind).
                S32 quoted = 0;
                for (const S32 cost : quotes) quoted += cost;
                try { job->mBatch = LLUploadTracker::instance().begin(own_bar, (S32)materials.size(), quoted, materials.size() == 1); }
                catch (const std::bad_alloc&) { /* admitted source remains held without optional progress UI */ }
            }
            return admission;
        }
        catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }

    private:
        MaterialFileJob() = default;

        // main thread: what the worker must not look up
        void before()
        {
            mOpts = LLJ2CUploadOptions::fromSettings();
            mDescHeader = LLTrans::getString("Material Texture Name Header");
            mMaskMaxGradientPct = SLUploadAlpha::maskMaxGradientPct();
            mClassicNames = gSavedSettings.getString("UploadMaterialNames") == "file";
            mTextureNames = gSavedSettings.getString("UploadTextureNames");
            const LLUUID session = gAgent.getSecureSessionID();
            for (Mat& m : mMats)
            {
                for (Tex& t : m.mTex)
                {
                    t.mTid.generate();
                    t.mAsset = t.mTid.makeAssetID(session);
                }
            }
        }

        // worker thread: decode, pack and encode; files into the asset cache
        void work()
        {
            LLTimer timer;
            try
            {
                encode();
            }
            catch (const std::bad_alloc&)
            {
                mLoadError = "not enough memory to read it";
            }
            catch (...)
            {
                LOG_UNHANDLED_EXCEPTION("bulk material encode");
                mLoadError = "it could not be read";
            }
            mWorkerMs = timer.getElapsedTimeF64() * 1000.0;
        }

        void encode()
        {
            tinygltf::Model model;
            if (!LLTinyGLTFHelper::loadModel(mFile, model))
            {
                mLoadError = "it could not be read as a glTF material file";
                return;
            }
            const std::string folder = gDirUtilp->getDirName(mFile);
            std::map<ssmat::TexKey, std::pair<S32, S32>> shared; // #703: a texture already made here: its material and slot
            for (Mat& m : mMats)
            {
                const S32 mi = (S32)(&m - mMats.data());
                if (m.mIndex < 0 || m.mIndex >= (S32)model.materials.size())
                {
                    m.mError = "the material is no longer in the file";
                    continue;
                }
                const tinygltf::Material& in = model.materials[m.mIndex];
                LLMaterialEditor::ImportNames names;
                LLMaterialEditor::getImportNames(mFile, model, m.mIndex, names, mClassicNames);
                if (names.mMaterial.size() > 4096 || names.mBaseColor.size() > 4096 || names.mNormal.size() > 4096 ||
                    names.mMetallicRoughness.size() > 4096 || names.mEmissive.size() > 4096)
                { m.mError = "material metadata exceeds local capacity"; continue; }
                m.mName = names.mMaterial;

                // the material editor's import: the same images, packing and encoding
                std::string ignored;
                LLPointer<LLImageRaw> img[LLBulkUpload::MATERIAL_SLOTS];
                LLPointer<LLImageRaw> occlusion;
                img[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR] =
                    LLTinyGLTFHelper::getTexture(folder, model, in.pbrMetallicRoughness.baseColorTexture.index, ignored);
                img[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL] =
                    LLTinyGLTFHelper::getTexture(folder, model, in.normalTexture.index, ignored);
                img[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS] =
                    LLTinyGLTFHelper::getTexture(folder, model, in.pbrMetallicRoughness.metallicRoughnessTexture.index, ignored);
                img[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE] =
                    LLTinyGLTFHelper::getTexture(folder, model, in.emissiveTexture.index, ignored);
                if (in.occlusionTexture.index != in.pbrMetallicRoughness.metallicRoughnessTexture.index)
                {
                    occlusion = LLTinyGLTFHelper::getTexture(folder, model, in.occlusionTexture.index, ignored);
                }
                // Upload alpha rules (sluploadalpha.h), as the material editor's import defaults
                // them: the base color classified on its full-resolution pixels; a file BLEND
                // that is effectively opaque becomes OPAQUE, a cut-out MASK; an OPAQUE material's
                // base color uploads without its alpha channel (the mode ignores it).
                LLPointer<LLImageRaw>& base = img[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR];
                LLImageAlpha::Stats base_stats;
                LLImageAlpha::EClass base_class =
                    base.notNull() ? base->classifyAlpha(mMaskMaxGradientPct, &base_stats) : LLImageAlpha::EClass::AC_UNKNOWN;
                // No UI here and the material may be worn (rigged): only a strictly binary alpha
                // (LL's test) turns BLEND into MASK; a soft-edged one stays BLEND.
                if (base_class == LLImageAlpha::EClass::AC_MASK && !base_stats.llMask)
                {
                    base_class = LLImageAlpha::EClass::AC_BLEND;
                }
                const F32 factor_alpha = in.pbrMetallicRoughness.baseColorFactor.size() > 3
                                             ? (F32)in.pbrMetallicRoughness.baseColorFactor[3] : 1.f;
                const std::string alpha_mode = SLUploadAlpha::importGltfAlphaMode(in.alphaMode, factor_alpha, base_class);
                const bool strip_base_alpha = base.notNull() && base->getComponents() == 4 && !SLUploadAlpha::keepsAlpha(alpha_mode);
                if (strip_base_alpha)
                {
                    base->removeAlphaChannel();
                }
                if (alpha_mode != in.alphaMode || strip_base_alpha)
                {
                    LL_INFOS("UploadAlpha") << "Bulk material '" << m.mName << "': file alpha mode '" << in.alphaMode
                                            << "', base color " << LLImageAlpha::className(base_class) << " -> " << alpha_mode
                                            << (strip_base_alpha ? ", base color alpha channel removed" : "") << LL_ENDL;
                }

                LLTinyGLTFHelper::packImages(in, img[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR],
                                             img[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL],
                                             img[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS],
                                             img[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE], occlusion);
                occlusion = nullptr;

                const std::string tex_names[LLBulkUpload::MATERIAL_SLOTS] =
                    { names.mBaseColor, names.mNormal, names.mMetallicRoughness, names.mEmissive };
                bool has[LLBulkUpload::MATERIAL_SLOTS] = {};
                for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS && m.mError.empty(); ++k)
                {
                    if (img[k].isNull())
                    {
                        continue;
                    }
                    has[k] = true;
                    // #703: a texture already up (a retry), or one an earlier material of this file makes, is not made
                    // again: this material uses that one
                    {
                        // the scan's key, the one the quote, the plan and a retry's reuse use (not the decoded alpha)
                        ssmat::TexKey& key = m.mKey[k];
                        key = ssmat::sendKey(k, m.mScan.mImage[k], m.mScan.mOcclusion, m.mScan.mBaseAlpha);
                        const auto up = mReuse.find(key);
                        if (up != mReuse.end())
                        {
                            m.mReused[k] = true;
                            m.mTex[k].mNewAsset = up->second;
                            img[k] = nullptr;
                            continue;
                        }
                        const auto made = shared.find(key);
                        if (made != shared.end())
                        {
                            m.mBorrowMat[k] = made->second.first;
                            m.mBorrowSlot[k] = made->second.second;
                            img[k] = nullptr;
                            continue;
                        }
                    }
                    // a lossless normal map, as the material editor uploads it
                    std::string encode_error;
                    LLPointer<LLImageJ2C> j2c = LLViewerTextureList::convertToUploadFile(
                        img[k], MAX_DIM, false, k == LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL, mOpts, &encode_error);
                    img[k] = nullptr;
                    if (j2c.isNull() || j2c->getDataSize() <= 0)
                    {
                        // #1465: with the encoder's reason (nothing of this material is sent)
                        m.mError = tex_names[k] + " could not be encoded" + (encode_error.empty() ? std::string() : ": " + encode_error.substr(0, 4096));
                        break;
                    }
                    LLFileSystem file(m.mTex[k].mAsset, LLAssetType::AT_TEXTURE, LLFileSystem::WRITE);
                    if (!file.write(j2c->getData(), j2c->getDataSize()))
                    {
                        m.mError = tex_names[k] + " could not be written to the cache";
                        break;
                    }
                    Tex& t = m.mTex[k];
                    t.mHas = true;
                    t.mW = j2c->getWidth();
                    t.mH = j2c->getHeight();
                    // for ease of inventory management, the material's name comes first
                    if (m.mName.size() + tex_names[k].size() + 2 > 4096)
                    { m.mError = "material texture metadata exceeds local capacity"; break; }
                    // #703 UploadTextureNames: under own naming the image's name, or material and map (read in before())
                    t.mName = LLMaterialNames::texture(m.mName, k,
                                                       mClassicNames ? tex_names[k] : LLMaterialNames::textureKnownAs(tex_names[k], mTextureNames),
                                                       mClassicNames);
                    shared[m.mKey[k]] = std::make_pair(mi, k); // #703
                }

                std::string description = LLMaterialEditor::importDescription(mDescHeader, names,
                                                              has[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR],
                                                              has[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS],
                                                              has[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE],
                                                              has[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL]);
                if (description.size() > 4096) m.mError = "material description exceeds local capacity";
                else m.mDesc = std::move(description);
                // the editor's fields (LLMaterialEditor::getGLTFMaterial)
                m.mBaseColor = LLTinyGLTFHelper::getColor(in.pbrMetallicRoughness.baseColorFactor);
                const LLColor4 emissive = LLTinyGLTFHelper::getColor(in.emissiveFactor);
                m.mEmissive.setVec(emissive.mV[VRED], emissive.mV[VGREEN], emissive.mV[VBLUE]);
                m.mMetallic = llclamp((F32)in.pbrMetallicRoughness.metallicFactor, 0.f, 1.f);
                m.mRoughness = llclamp((F32)in.pbrMetallicRoughness.roughnessFactor, 0.f, 1.f);
                m.mAlphaMode = alpha_mode;
                m.mAlphaCutoff = llclamp((F32)in.alphaCutoff, 0.f, 1.f);
            }
        }

        // Main-thread admission checkpoint. Re-entry resumes only the unsent
        // child; prepared data and every accepted prefix remain owned.
        LLAdmission after(std::function<void()> release)
        {
            if (!mRelease) mRelease = std::move(release);
            return startNext();
        }

        void cancel(bool prepared)
        {
            for (Mat& material : mMats) if (prepared) removeCached(material);
            LLUploadTracker::instance().cancelled(mBatch, static_cast<S32>(mMats.size()));
            for (size_t i = 0; i < mMats.size(); ++i)
            {
                mMats[i].mState = ssmat::MatState::Cancelled;
                tell_outcome(mOnOutcome, Outcome::Cancelled, LLUUID::null, std::string(), false, nullptr, 0, 0, (S32)i);
            }
            finishAll();
        }

        LLAdmission startNext()
        {
            while (mNext < mMats.size())
            {
                Mat& material = mMats[mNext];
                if (!material.mError.empty() || !mLoadError.empty())
                {
                    if (!material.mFinished)
                    {
                        removeCached(material);
                        // #703: it paid for no texture, and a texture of its own that the others share goes unsent
                        failMaterial(material, material.mError.empty() ? mLoadError : material.mError, false);
                        material.mFinished = true;
                    }
                    ++mNext;
                    continue;
                }
                if (!material.mStarted && LLUploadTracker::instance().isCancelled(mBatch))
                {
                    removeCached(material);
                    LLUploadTracker::instance().cancelled(mBatch);
                    material.mState = ssmat::MatState::Cancelled; // #703
                    tell_outcome(mOnOutcome, Outcome::Cancelled, LLUUID::null, std::string(), false, nullptr, 0, 0, (S32)mNext);
                    ++mNext;
                    continue;
                }
                const auto url = gAgent.getRegionCapability("NewFileAgentInventory");
                if (url.empty() || !LLMaterialEditor::capabilitiesAvailable())
                    return LLAdmission::refused(LLAdmission::Code::Unavailable);
                const auto result = startMaterial(mNext, url);
                if (!result.accepted()) return result;
                ++mNext; // only after material-create source admission, never on Busy
            }
            if (mOpen == 0 && mRelease)
            {
                std::function<void()> release;
                release.swap(mRelease);
                finishAll(); // #703
                release();
                return LLAdmission::admitted();
            }
            return LLAdmission::refused(LLAdmission::Code::Busy);
        }

        LLAdmission startMaterial(size_t mi, const std::string& url)
        {
            Mat& material = mMats[mi];
            if (!material.mStarted)
            {
                // #703: a texture it borrows from an earlier material (which has ended, one at a time) that did not come up:
                // nothing of this one is sent. Not charged, unless that texture's outcome is unknown.
                for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS; ++k)
                {
                    if (material.mBorrowMat[k] < 0) continue;
                    const Mat& payer = mMats[material.mBorrowMat[k]];
                    const Tex& shared = payer.mTex[material.mBorrowSlot[k]];
                    if (shared.mNewAsset.notNull()) continue;
                    material.mFailed = true;
                    material.mChargeUnknown |= shared.mUnknown;
                    if (material.mFailReason.empty()) material.mFailReason = "its texture shared with " + payer.mName + " was not uploaded";
                }
                if (material.mFailed)
                {
                    for (Tex& texture : material.mTex) texture.mHas = false;
                }
                S32 cost = 0;
                for (const auto& texture : material.mTex)
                    cost += texture.mHas ? LLAgentBenefitsMgr::current().getTextureUploadCost(texture.mW, texture.mH) : 0;
                if (cost > material.mQuoted)
                {
                    material.mError = "texture cost exceeds the confirmed quote";
                    return LLAdmission::refused(LLAdmission::Code::Busy); // next tick reports derived preparation failure once
                }
                material.mStarted = true;
                tell_outcome(mOnOutcome, Outcome::Sent, LLUUID::null, std::string(), false, nullptr, 0, 0, (S32)mi);
                ++mOpen;
                material.mPending = 0;
                for (const auto& texture : material.mTex) material.mPending += texture.mHas ? 1 : 0;
            }
            const auto self = shared_from_this();
            for (S32 slot = 0; slot < LLBulkUpload::MATERIAL_SLOTS; ++slot)
            {
                const unsigned bit = 1u << slot;
                const auto& texture = material.mTex[slot];
                if (!texture.mHas || (material.mCompletedMask & bit)) continue;
                auto& info = material.mInfos[slot];
                if (material.mSubmittedMask & bit)
                {
                    if (info && info->admissionDeferred())
                    {
                        material.mSubmittedMask &= ~bit;
                        return LLAdmission::refused(info->deferredCode());
                    }
                    continue;
                }
                if (!info)
                {
                    info = std::make_shared<LLMaterialTextureUploadInfo>(texture.mTid, texture.mName,
                        LLAgentBenefitsMgr::current().getTextureUploadCost(texture.mW, texture.mH), mDest,
                        [self, mi, slot](const LLUUID& asset) { self->onTexture(mi, slot, true, asset, std::string(), false); },
                        [self, mi, slot](const std::string& reason, bool unknown) { self->onTexture(mi, slot, false, LLUUID::null, reason, unknown); });
                    info->setBatchId(mBatch);
                    info->setCountsAsBatchItem(false);
                    info->setAdditionalRetainedBytes(mDeclaredBytes);
                }
                // Already inside a bounded prepared parent: do not wait for a
                // second worker-pipeline slot owned by this same operation.
                const auto result = LLViewerAssetUpload::EnqueueUploadCoproc(url, info);
                if (!result.accepted()) return result;
                material.mSubmittedMask |= bit;
            }
            if (material.mPending != 0) return LLAdmission::refused(LLAdmission::Code::Busy);
            if (material.mFailed)
            {
                failMaterial(material, material.mFailReason, material.mChargeUnknown);
                material.mFinished = true;
                --mOpen;
                return LLAdmission::admitted();
            }
            return createMaterial(mi);
        }

        void onTexture(size_t mi, S32 slot, bool ok, const LLUUID& asset, const std::string& reason, bool unknown)
        {
            Mat& material = mMats[mi];
            const unsigned bit = 1u << slot;
            if (material.mCompletedMask & bit) return;
            material.mCompletedMask |= bit;
            --material.mPending;
            if (ok && asset.notNull()) { material.mTex[slot].mNewAsset = asset; ++material.mUploaded; }
            else
            {
                material.mTex[slot].mFailed = true; // #703
                material.mTex[slot].mUnknown = unknown;
                material.mFailed = true;
                material.mChargeUnknown |= unknown;
                if (material.mFailReason.empty()) material.mFailReason = reason.empty() ? "texture upload failed" : reason.substr(0, 4096);
            }
            material.mInfos[slot].reset();
            // No recursive dispatch from completion. The parent's bounded
            // source tick observes this checkpoint and continues its cursor.
        }

        LLAdmission createMaterial(size_t mi)
        {
            Mat& m = mMats[mi];
            LLGLTFMaterial mat;
            mat.mBaseColor = m.mBaseColor;
            mat.mEmissiveColor = m.mEmissive;
            mat.mMetallicFactor = m.mMetallic;
            mat.mRoughnessFactor = m.mRoughness;
            mat.setAlphaMode(m.mAlphaMode);
            mat.mAlphaCutoff = m.mAlphaCutoff;
            // SL-19392: imports default to single sided (as the material editor's)
            mat.mDoubleSided = false;
            for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS; ++k)
            {
                mat.mTextureId[k] = assetOf(m, k); // #703: its own, a reused one, or the one it shares
            }

            LLSD asset;
            asset["version"] = LLGLTFMaterial::ASSET_VERSION;
            asset["type"] = LLGLTFMaterial::ASSET_TYPE;
            asset["data"] = mat.asJSON();
            std::ostringstream str;
            LLSDSerialize::serialize(asset, str, LLSDSerialize::LLSD_BINARY);

            // Uploads use the Upload permissions, as the material editor's import does.
            LLPermissions perms;
            perms.init(gAgent.getID(), gAgent.getID(), LLUUID::null, LLUUID::null);
            perms.initMasks(PERM_ALL, PERM_ALL, LLFloaterPerms::getEveryonePerms("Uploads"),
                            LLFloaterPerms::getGroupPerms("Uploads"), LLFloaterPerms::getNextOwnerPerms("Uploads"));

            auto self = shared_from_this();
            if (m.mCreateAdmitted) return LLAdmission::admitted();
            const auto result = LLMaterialEditor::createInventoryItem(str.str(), m.mName, m.mDesc, perms, mDest, mBatch,
                [self, mi](bool ok, const LLUUID& item, const LLUUID& asset, bool unsure)
                {
                    if (self->mMats[mi].mFinished) return;
                    self->mMats[mi].mFinished = true;
                    self->mMats[mi].mState = ok ? ssmat::MatState::Done : unsure ? ssmat::MatState::Unsure : ssmat::MatState::Failed; // #703
                    self->mMats[mi].mItem = item;
                    self->mMats[mi].mItemAsset = asset;
                    // The material item is made after its textures were charged: never offered again, and a
                    // failure here is told as charged (its textures' L$ are spent).
                    tell_outcome(self->mOnOutcome, ok ? Outcome::Done : Outcome::Failed, item,
                                 ok ? std::string()
                                    : unsure ? std::string("no response from the server making the material item; check the folder before trying again")
                                             : std::string("the material item could not be made"),
                                 !ok, nullptr,
                                 self->charged(self->mMats[mi]), 0, (S32)mi);
                    self->materialFinished();
                },
                mDeclaredBytes);
            if (result.accepted()) m.mCreateAdmitted = true;
            return result;
        }

        void materialFinished()
        {
            mOpen = llmax(mOpen - 1, 0);
            if (mNext >= mMats.size() && mOpen == 0 && mRelease)
            {
                std::function<void()> release;
                release.swap(mRelease);
                finishAll(); // #703
                release();
            }
        }

        // #703: the texture a material's slot uses: its own, a reused one, or the one an earlier material uploaded
        LLUUID assetOf(const Mat& m, S32 k) const
        {
            if (m.mBorrowMat[k] >= 0) return mMats[m.mBorrowMat[k]].mTex[m.mBorrowSlot[k]].mNewAsset;
            return m.mTex[k].mHas || m.mReused[k] ? m.mTex[k].mNewAsset : LLUUID::null;
        }

        // #703: every material has ended: what became of them, once
        void finishAll()
        {
            if (mFinishedAll) return;
            mFinishedAll = true;
            std::function<void(const LLBulkUpload::MaterialReport&)> finish;
            finish.swap(mFinish);
            if (!finish) return;
            LLBulkUpload::MaterialReport report;
            std::vector<ssmat::MatIn> ins;
            for (const Mat& m : mMats)
            {
                report.mats.push_back(m.mState);
                report.matAssets.push_back(m.mItemAsset);
                report.matItems.push_back(m.mItem);
                ins.push_back(LLBulkUpload::matIn(m.mScan));
                for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS; ++k)
                {
                    if ((m.mTex[k].mHas || m.mReused[k]) && m.mTex[k].mNewAsset.notNull()) report.up[m.mKey[k]] = m.mTex[k].mNewAsset;
                }
            }
            std::set<ssmat::TexKey> reuse;
            for (const auto& up : mReuse) reuse.insert(up.first);
            const ssmat::FeePlan plan = ssmat::planFees(0, ins, reuse);
            for (const ssmat::TexUse& use : plan.textures)
            {
                const Tex& t = mMats[use.payer].mTex[use.slot];
                report.tex.push_back(t.mNewAsset.notNull() ? ssmat::TexState::Up : t.mUnknown ? ssmat::TexState::Unknown
                                     : t.mFailed ? ssmat::TexState::Failed : ssmat::TexState::Waiting);
            }
            finish(report);
        }

        // The L$ a material's uploaded textures cost (what a failure after them has charged).
        S32 charged(const Mat& m) const
        {
            S32 cost = 0;
            for (const Tex& t : m.mTex)
                cost += t.mHas && t.mNewAsset.notNull() ? LLAgentBenefitsMgr::current().getTextureUploadCost(t.mW, t.mH) : 0;
            return cost;
        }

        void failMaterial(Mat& m, const std::string& reason, bool charge_unknown)
        {
            m.mState = ssmat::MatState::Failed; // #703
            // Some of its textures were uploaded (and charged) before it failed: the row is told it was charged,
            // with their L$, and it is never retried. (The bar's toast says what it said before.)
            const bool charged_some = charge_unknown || m.mUploaded > 0;
            LLUploadTracker::Failure failure;
            failure.mName = m.mName.empty() ? gDirUtilp->getBaseFileName(mFile, false) : m.mName;
            failure.mReason = reason;
            failure.mChargeUnknown = charge_unknown;
            std::function<bool()> retry;
            S32 retry_quote = 0; // #703
            if (!charged_some)
            {
                // Nothing of it was charged: it may be offered again (as a new upload).
                LLBulkUpload::MaterialScan scan = m.mScan;
                scan.mIndex = m.mIndex;
                scan.mName = failure.mName;
                // #703: the textures already up in this file (it may have borrowed one) are not sent again; the retry
                // is quoted at what it would send
                const std::shared_ptr<RetryShared> shared = mRetryShared;
                for (const Mat& other : mMats)
                {
                    for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS; ++k)
                    {
                        if ((other.mTex[k].mHas || other.mReused[k]) && other.mTex[k].mNewAsset.notNull())
                        {
                            shared->assets[other.mKey[k]] = other.mTex[k].mNewAsset;
                            shared->rules.up.insert(other.mKey[k]);
                        }
                    }
                }
                const std::string file = mFile;
                const LLUUID dest = mDest;
                retry_quote = ssmat::planFees(0, { LLBulkUpload::matIn(scan) }, shared->rules.up).total;
                const outcome_f on_outcome = mOnOutcome;
                auto used = std::make_shared<bool>(false);
                retry = [file, scan, dest, on_outcome, used, shared]()
                {
                    if (*used) return false;
                    // a texture another retry of this file is sending now: this one waits until it is up (not used up)
                    const ssmat::MatIn in = LLBulkUpload::matIn(scan);
                    std::vector<ssmat::TexKey> keys;
                    for (S32 k = 0; k < LLBulkUpload::MATERIAL_SLOTS; ++k)
                        if (in.has[k]) keys.push_back(in.keys[k]);
                    if (!shared->rules.claim(keys)) return false;
                    std::map<ssmat::TexKey, LLUUID> reuse = shared->assets;
                    const S32 quoted = ssmat::planFees(0, { in }, shared->rules.up).total;
                    const auto ended = [shared, keys](const LLBulkUpload::MaterialReport& report)
                    {
                        std::set<ssmat::TexKey> now_up;
                        for (const auto& up : report.up)
                        {
                            shared->assets[up.first] = up.second;
                            now_up.insert(up.first);
                        }
                        shared->rules.end(keys, now_up);
                    };
                    // used up only when admitted; its bar begins only then (MaterialFileJob::submit)
                    if (LLViewerAssetUpload::CheckAdmission(MaterialFileJob::submit(file, { scan }, { quoted }, dest, 0, on_outcome, scan.mName, reuse, ended))) *used = true;
                    else shared->rules.end(keys, {});
                    return *used;
                };
                // One retry per failed item: the row's when it has one, else the toast's.
                if (!mOnOutcome) failure.mRetry = retry;
                if (!mOnOutcome) failure.mRetryBytes = sizeof(scan) + file.capacity() + scan.mName.capacity() + 4096 + shared->assets.size() * 64;
            }
            tell_outcome(mOnOutcome, Outcome::Failed, LLUUID::null, reason, charged_some, retry, charged(m), retry_quote, (S32)(&m - mMats.data()));
            LLUploadTracker::instance().failed(mBatch, failure);
        }

        void removeCached(const Mat& m)
        {
            for (const Tex& t : m.mTex)
            {
                if (t.mAsset.notNull())
                {
                    LLFileSystem::removeFile(t.mAsset, LLAssetType::AT_TEXTURE, ENOENT);
                }
            }
        }

        std::string         mFile;
        LLUUID              mDest;
        U32                 mBatch = 0;
        outcome_f           mOnOutcome;     // the Upload window's row, told per material
        std::vector<Mat>    mMats;
        // set on the main thread before the worker step
        LLJ2CUploadOptions  mOpts;
        std::string         mDescHeader;
        U32                 mMaskMaxGradientPct = LLImageAlpha::kDefaultMaskMaxGradientPct;
        bool                mClassicNames = false; // UploadMaterialNames = "file" (read in before())
        std::string         mTextureNames;         // UploadTextureNames (read in before())
        // set by the worker
        std::string         mLoadError;
        F64                 mWorkerMs = 0.0;
        // main thread, after the worker step
        std::function<void()> mRelease;
        size_t              mNext = 0;
        size_t              mDeclaredBytes = 0;
        S32                 mOpen = 0;
        // #703
        std::map<ssmat::TexKey, LLUUID> mReuse;                     // textures already up: never encoded or sent
        std::function<void(const LLBulkUpload::MaterialReport&)> mFinish;
        bool                mFinishedAll = false;
        // the failed materials' retries share what is up and what is on its way: a texture two of them use is sent once
        struct RetryShared
        {
            ssmat::RetryShare rules;
            std::map<ssmat::TexKey, LLUUID> assets;
        };
        std::shared_ptr<RetryShared> mRetryShared = std::make_shared<RetryShared>();
    };
}

//=============================================================================

std::string LLBulkUpload::itemName(std::string name)
{
    LLStringUtil::replaceNonstandardASCII(name, '?');
    LLStringUtil::replaceChar(name, '|', '?');
    LLStringUtil::stripNonprintable(name);
    LLStringUtil::trim(name);
    return ssupload::clipName(name, DB_INV_ITEM_NAME_STR_LEN); // as the classic name field clips it
}

bool LLBulkUpload::classify(FileScan& scan, bool every_kind)
{
    scan.mName = itemName(gDirUtilp->getBaseFileName(scan.mFile, true));
    scan.mClassicMaterialNames = gSavedSettings.getString("UploadMaterialNames") == "file"; // (the worker reads no setting)

    const std::string ext = gDirUtilp->getExtension(scan.mFile);
    if (is_gltf(ext))
    {
        // the Upload window reads its meshes too (KIND_MODEL until it is read)
        scan.mKind = every_kind ? KIND_MODEL : KIND_PENDING;
        return true;
    }
    if (every_kind)
    {
        switch (ssupload::kindFromExtension(ext))
        {
        case ssupload::Kind::Script:
        case ssupload::Kind::Notecard:
            // what it reads as until it is read (a .txt's kind comes from its text)
            scan.mKind = ssupload::kindFromExtension(ext) == ssupload::Kind::Script ? KIND_SCRIPT : KIND_NOTECARD;
            return true;
        case ssupload::Kind::Model:
            scan.mKind = KIND_MODEL;
            return false;
        case ssupload::Kind::Sound:
            scan.mKind = KIND_SOUND;
            return true; // its length sets the parts and the price
        case ssupload::Kind::Animation:
            scan.mKind = KIND_ANIMATION;
            return true; // its bytes, a .bvh's header and length (an empty or too long one is an error)
        default:
            break;
        }
    }
    LLAssetType::EType type = LLAssetType::AT_NONE;
    U32 codec = 0;
    if (!LLResourceUploadInfo::findAssetTypeAndCodecOfExtension(ext, type, codec))
    {
        scan.mKind = KIND_UNSUPPORTED;
        return false;
    }
    switch (type)
    {
    case LLAssetType::AT_TEXTURE:
        scan.mKind = KIND_PENDING;
        return true; // its size sets the price
    case LLAssetType::AT_SOUND:
        scan.mKind = KIND_SOUND;
        return false;
    case LLAssetType::AT_ANIMATION:
        scan.mKind = KIND_ANIMATION;
        return false;
    default:
        scan.mKind = KIND_UNSUPPORTED;
        return false;
    }
}

void LLBulkUpload::scanOnWorker(FileScan& scan)
{
    LLTimer timer;
    try
    {
        const std::string ext = gDirUtilp->getExtension(scan.mFile);
        const ssupload::Kind by_extension = ssupload::kindFromExtension(ext);
        if (is_gltf(ext))
        {
            // classify(scan, true) left KIND_MODEL: the Upload window also takes a model without materials.
            const bool every_kind = scan.mKind == KIND_MODEL;
            tinygltf::Model model;
            if (!LLTinyGLTFHelper::loadModelImageSizes(scan.mFile, model))
            {
                tinygltf::Model description;
                if (every_kind && load_gltf_description(scan.mFile, description) && !description.meshes.empty())
                {
                    scan.mGltf = gltf_facts(description);
                    scan.mKind = KIND_MODEL;
                }
                else
                {
                    scan.mKind = KIND_ERROR;
                    scan.mError = "not a readable glTF file with materials";
                }
            }
            else
            {
                // its materials (what the classic list uploads); the Upload window decides by mGltf
                scan.mGltf = gltf_facts(model);
                scan.mKind = KIND_MATERIAL;
                for (S32 i = 0; i < (S32)model.materials.size(); ++i)
                {
                    const tinygltf::Material& in = model.materials[i];
                    MaterialScan m;
                    m.mIndex = i;
                    LLMaterialEditor::ImportNames names;
                    LLMaterialEditor::getImportNames(scan.mFile, model, i, names, scan.mClassicMaterialNames);
                    m.mName = names.mMaterial;
                    m.mGltfName = in.name; // #703
                    using namespace LLTinyGLTFHelper;
                    material_size(getImageFromTextureIndex(model, in.pbrMetallicRoughness.baseColorTexture.index),
                                  m.mW[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR], m.mH[LLGLTFMaterial::GLTF_TEXTURE_INFO_BASE_COLOR]);
                    material_size(getImageFromTextureIndex(model, in.normalTexture.index),
                                  m.mW[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL], m.mH[LLGLTFMaterial::GLTF_TEXTURE_INFO_NORMAL]);
                    S32& mr_w = m.mW[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS];
                    S32& mr_h = m.mH[LLGLTFMaterial::GLTF_TEXTURE_INFO_METALLIC_ROUGHNESS];
                    material_size(getImageFromTextureIndex(model, in.pbrMetallicRoughness.metallicRoughnessTexture.index), mr_w, mr_h);
                    if (!mr_w && in.occlusionTexture.index != in.pbrMetallicRoughness.metallicRoughnessTexture.index)
                    {
                        // occlusion alone becomes the ORM texture (LLTinyGLTFHelper::packImages)
                        material_size(getImageFromTextureIndex(model, in.occlusionTexture.index), mr_w, mr_h);
                    }
                    material_size(getImageFromTextureIndex(model, in.emissiveTexture.index),
                                  m.mW[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE], m.mH[LLGLTFMaterial::GLTF_TEXTURE_INFO_EMISSIVE]);
                    // #703: what the textures are made of, and whether the base colour is likely to keep its alpha
                    material_images(model, in, m.mImage, m.mOcclusion);
                    const tinygltf::Image* base_image = getImageFromTextureIndex(model, in.pbrMetallicRoughness.baseColorTexture.index);
                    m.mBaseAlpha = base_image && base_image->component == 4 && in.alphaMode != "OPAQUE";
                    scan.mMaterials.push_back(m);
                }
            }
        }
        else if (by_extension == ssupload::Kind::Script || by_extension == ssupload::Kind::Notecard)
        {
            // A text file: a script when it has a top-level default state (a .lsl always).
            std::string text, reason;
            if (!read_script_file_text(scan.mFile, text, reason))
            {
                scan.mKind = KIND_ERROR;
                scan.mErrorKey = reason;
            }
            else
            {
                scan.mLines = text_lines(text);
                scan.mKind = ssupload::kindOfText(ext, scan.mLines, "read") == ssupload::Kind::Script ? KIND_SCRIPT : KIND_NOTECARD;
                if (ssupload::scriptProblem(ext, scan.mLines) != ssupload::Problem::None)
                {
                    // a .lsl with no code (white space only): the script upload refuses it
                    scan.mKind = KIND_ERROR;
                    scan.mErrorKey = "NewUIUploadScriptEmpty";
                }
            }
        }
        else if (by_extension == ssupload::Kind::Animation)
        {
            // An animation: its bytes, and a .bvh's header and length as the classic BVH loader reads
            // them (an .anim is checked by the server).
            constexpr long long most_bvh_bytes = 64 * 1024 * 1024; // a .bvh read for its length: larger ones are not
            llifstream in(scan.mFile.c_str(), std::ios::binary);
            long long bytes = -1;
            if (in.is_open())
            {
                in.seekg(0, std::ios::end);
                bytes = (long long)in.tellg();
            }
            if (bytes < 0)
            {
                scan.mKind = KIND_ERROR;
                scan.mErrorKey = "NewUIUploadUnreadable";
            }
            else
            {
                std::string text;
                if (ext == "bvh" && bytes > most_bvh_bytes)
                {
                    bytes = -1; // too large to read
                }
                else if (ext == "bvh" && bytes > 0)
                {
                    in.seekg(0, std::ios::beg);
                    text.resize((size_t)bytes);
                    in.read(&text[0], bytes);
                    text.resize((size_t)std::max<std::streamsize>(in.gcount(), 0));
                }
                const ssupload::Problem problem = ssupload::animationProblem(ext, bytes, text, MAX_ANIM_DURATION);
                if (problem == ssupload::Problem::None)
                {
                    scan.mKind = KIND_ANIMATION;
                    scan.mSeconds = ext == "bvh" ? ssupload::bvhSeconds(text) : 0.0;
                }
                else
                {
                    scan.mKind = KIND_ERROR;
                    scan.mErrorKey = problem == ssupload::Problem::Empty      ? "NewUIUploadFileEmpty"
                                     : problem == ssupload::Problem::TooLong  ? "NewUIUploadAnimTooLong"
                                     : problem == ssupload::Problem::TooLarge ? "NewUIUploadAnimTooLarge"
                                                                              : "NewUIUploadAnimNotBvh";
                    scan.mErrorArgs.emplace_back("[SECONDS]", llformat("%.0f", MAX_ANIM_DURATION));
                }
            }
        }
        else if (by_extension == ssupload::Kind::Sound)
        {
            // A sound: decoded as the single sound upload decodes it, for its length.
            LLAudioClip clip;
            std::string error;
            if (ext == "wav" && check_for_invalid_wav_formats(scan.mFile, error, (F32)LLAUDIO_DECODE_MAX_SECONDS))
            {
                scan.mKind = KIND_ERROR;
                scan.mError = error == "SoundFileInvalidTooLong" ? "longer than 10 minutes" : "not a sound file this viewer reads";
            }
            else if (llaudio_decode_file(scan.mFile, clip, error) != LLAUDIO_DEC_OK || clip.getFrames() == 0)
            {
                scan.mKind = KIND_ERROR;
                scan.mError = "not a sound file this viewer reads";
            }
            else if (clip.mSamples.size() * sizeof(int16_t) > LLSoundSplitUpload::MAX_PCM_BYTES)
            {
                // the parts upload holds the whole sound
                scan.mKind = KIND_ERROR;
                scan.mError = "longer than " +
                              ssupload::lengthText((double)LLSoundSplitUpload::MAX_PCM_BYTES / sizeof(int16_t) / LLAUDIO_UPLOAD_SAMPLE_RATE) +
                              ", the longest sound uploaded in parts";
            }
            else
            {
                scan.mKind = KIND_SOUND;
                scan.mSeconds = clip.getDuration();
            }
        }
        else
        {
            // An image: its header (the file is read, not decoded).
            const U32 codec = LLImageBase::getCodecFromExtension(ext);
            LLPointer<LLImageFormatted> image = LLImageFormatted::createFromType((S8)codec);
            if (image.isNull() || !image->load(scan.mFile) || image->getWidth() <= 0 || image->getHeight() <= 0)
            {
                scan.mKind = KIND_ERROR;
                scan.mError = !LLImage::getLastThreadError().empty() ? LLImage::getLastThreadError()
                                                                     : std::string("not a readable image");
            }
            else
            {
                scan.mKind = KIND_TEXTURE;
                scan.mWidth = image->getWidth();
                scan.mHeight = image->getHeight();
            }
        }
    }
    catch (const std::bad_alloc&)
    {
        scan.mKind = KIND_ERROR;
        scan.mError = "not enough memory to read it";
    }
    catch (...)
    {
        LOG_UNHANDLED_EXCEPTION("bulk upload scan");
        scan.mKind = KIND_ERROR;
        scan.mError = "it could not be read";
    }
    scan.mWorkerMs = timer.getElapsedTimeF64() * 1000.0;
}

void LLBulkUpload::scanDone(FileScan& scan)
{
    if (!scan.mErrorKey.empty())
    {
        LLStringUtil::format_map_t args;
        for (const auto& arg : scan.mErrorArgs)
            args[arg.first] = arg.second;
        scan.mError = LLTrans::getString(scan.mErrorKey, args);
        scan.mErrorKey.clear();
        scan.mErrorArgs.clear();
    }
}

S32 LLBulkUpload::materialCost(const MaterialScan& material)
{
    S32 cost = 0;
    for (S32 k = 0; k < MATERIAL_SLOTS; ++k)
    {
        if (material.mW[k] > 0 && material.mH[k] > 0)
        {
            cost += LLAgentBenefitsMgr::current().getTextureUploadCost(material.mW[k], material.mH[k]);
        }
    }
    return cost;
}

// #703: the material as the fee rules see it: each texture it has, what it is made of and what it costs
ssmat::MatIn LLBulkUpload::matIn(const MaterialScan& material)
{
    ssmat::MatIn in;
    in.name = material.mName;
    for (S32 k = 0; k < MATERIAL_SLOTS; ++k)
    {
        if (material.mW[k] > 0 && material.mH[k] > 0)
        {
            in.has[k] = true;
            in.cost[k] = LLAgentBenefitsMgr::current().getTextureUploadCost(material.mW[k], material.mH[k]);
            in.keys[k] = ssmat::sendKey(k, material.mImage[k], material.mOcclusion, material.mBaseAlpha);
        }
    }
    return in;
}

// #703: what each material pays: a texture two of them use is paid by the first
std::vector<S32> LLBulkUpload::materialQuotes(const std::vector<MaterialScan>& materials)
{
    std::vector<ssmat::MatIn> ins;
    for (const MaterialScan& m : materials) ins.push_back(matIn(m));
    return ssmat::planFees(0, ins).materialFee;
}

LLAdmission LLBulkUpload::startMaterials(const std::string& file, const MaterialPlan& plan, const LLUUID& dest, U32 batch,
                                         std::function<void(const FileOutcome&)> perMaterial,
                                         std::function<void(const MaterialReport&)> done)
{
    std::vector<ssmat::MatIn> ins;
    for (const MaterialScan& m : plan.mats) ins.push_back(matIn(m));
    std::set<ssmat::TexKey> reuse;
    for (const auto& up : plan.reuseAssets) reuse.insert(up.first);
    // each material's share of the fee, with what is already up not counted: the job refuses to charge a material more
    return MaterialFileJob::submit(file, plan.mats, ssmat::planFees(0, ins, reuse).materialFee, dest, batch, perMaterial,
                                   std::string(), plan.reuseAssets, done);
}

LLBulkUpload::Quote LLBulkUpload::quote(const FileScan& scan, bool allow_2k)
{
    Quote q;
    S32 cost = 0;
    switch (scan.mKind)
    {
    case KIND_TEXTURE:
    {
        S32 max_w = 0, max_h = 0, w = 0, h = 0;
        texture_limit(allow_2k || scan.mFullSize, max_w, max_h);
        LLNewFileResourceUploadInfo::bulkImageSize(scan.mWidth, scan.mHeight, max_w, max_h, w, h);
        q.mCost = LLAgentBenefitsMgr::current().getTextureUploadCost(w, h);
        q.mItems = 1;
        q.mHas2K = w * h >= LLAgentBenefits::MIN_2K_TEXTURE_AREA;
        break;
    }
    case KIND_SOUND:
    case KIND_ANIMATION:
    {
        LLAssetType::EType type = scan.mKind == KIND_SOUND ? LLAssetType::AT_SOUND : LLAssetType::AT_ANIMATION;
        if (LLAgentBenefitsMgr::current().findUploadCost(type, cost))
        {
            // a sound over 30 s uploads as parts, each an item at the sound fee
            const S32 parts = scan.mKind == KIND_SOUND && scan.mSeconds > LLAUDIO_UPLOAD_LIMIT_SECONDS
                                  ? ssupload::soundParts(scan.mSeconds, LLSoundSplitUpload::getSegmentSeconds(), LLAUDIO_UPLOAD_SAMPLE_RATE)
                                  : 1;
            q.mCost = cost * parts;
            q.mItems = parts;
        }
        break;
    }
    case KIND_SCRIPT:
    case KIND_NOTECARD:
        q.mItems = 1; // free
        break;
    case KIND_MATERIAL:
        // #703: a texture two materials share is paid once
        for (const S32 share : materialQuotes(scan.mMaterials)) q.mCost += share;
        for (const MaterialScan& m : scan.mMaterials)
        {
            ++q.mItems;
            for (S32 k = 0; k < MATERIAL_SLOTS; ++k)
            {
                q.mHas2K |= m.mW[k] * m.mH[k] >= LLAgentBenefits::MIN_2K_TEXTURE_AREA;
            }
        }
        break;
    default:
        break;
    }
    return q;
}

namespace
{
// A picture, sound or animation: the classic list's upload, or one that tells its row.
LLResourceUploadInfo::ptr_t file_info(const LLBulkUpload::FileScan& scan, S32 cost, const LLUUID& destination, bool allow_2k)
{
    S32 max_w = 0, max_h = 0;
    texture_limit(allow_2k || scan.mFullSize, max_w, max_h);
    if (!scan.mOnOutcome && !scan.mLossless)
    {
        auto info = std::make_shared<LLNewFileResourceUploadInfo>(scan.mFile, scan.mName, scan.mName, 0,
            LLFolderType::FT_NONE, LLInventoryType::IT_NONE, LLFloaterPerms::getNextOwnerPerms("Uploads"),
            LLFloaterPerms::getGroupPerms("Uploads"), LLFloaterPerms::getEveryonePerms("Uploads"), cost, destination);
        if (scan.mKind == LLBulkUpload::KIND_TEXTURE) info->setBulkImageLimit(max_w, max_h);
        return info;
    }
    LLBulkFileUploadInfo::Source source;
    source.mFile = scan.mFile;
    source.mName = scan.mName;
    source.mCost = cost;
    source.mDest = destination;
    source.mTexture = scan.mKind == LLBulkUpload::KIND_TEXTURE;
    source.mMaxW = max_w;
    source.mMaxH = max_h;
    source.mLossless = scan.mLossless && source.mTexture;
    source.mOnOutcome = scan.mOnOutcome;
    return std::make_shared<LLBulkFileUploadInfo>(source);
}

// The kinds that go by their own uploaders: scripts, notecards and sounds over 30 s.
bool own_path(const LLBulkUpload::FileScan& scan, const LLBulkUpload::Quote& quote)
{
    return scan.mKind == LLBulkUpload::KIND_SCRIPT || scan.mKind == LLBulkUpload::KIND_NOTECARD ||
           (scan.mKind == LLBulkUpload::KIND_SOUND && quote.mItems > 1);
}

// A notecard of the batch: read as the classic notecard upload reads it, then made (free), named
// `item_name` (the row's Name; empty: the file's, as the classic upload names it).
LLAdmission send_notecard(const std::string& file, const LLUUID& dest, U32 batch, const outcome_f& on_outcome,
                          const std::string& item_name = std::string())
{
    const std::string base = gDirUtilp->getBaseFileName(file, false);
    // Offered again only while no item was made: as an upload of its own (no batch).
    const std::function<bool()> retry = [file, dest, on_outcome, item_name]()
    { return send_notecard(file, dest, 0, on_outcome, item_name).accepted(); };
    if (gDisconnected)
    {
        fail_item(batch, base, on_outcome, LLTrans::getString("SoundSplitDisconnected"), retry);
        return LLAdmission::admitted();
    }
    std::string name, text, reason;
    if (!read_text_notecard(file, name, text, reason))
    {
        fail_item(batch, base, on_outcome, reason, retry);
        return LLAdmission::admitted();
    }
    if (!item_name.empty())
    {
        name = item_name;
    }
    const LLUUID folder = dest.notNull() ? dest : gInventory.findCategoryUUIDForType(LLFolderType::FT_NOTECARD);
    tell_outcome(on_outcome, Outcome::Sent);
    auto item = std::make_shared<LLUUID>();
    create_notecard_with_text(name, text, folder,
        [batch, base, item, on_outcome, retry](bool ok, const std::string& why)
        {
            if (ok)
            {
                LLUploadTracker::instance().succeeded(batch, *item);
                tell_outcome(on_outcome, Outcome::Done, *item);
                return;
            }
            LLUploadTracker::Failure failure;
            failure.mName = base;
            failure.mReason = why;
            LLUploadTracker::instance().failed(batch, failure);
            tell_outcome(on_outcome, Outcome::Failed, *item, why, false, item->isNull() ? retry : nullptr);
        }, base.capacity() + file.capacity() + 8192, batch, [item](const LLUUID& id) { *item = id; });
    return LLAdmission::admitted();
}

// Long sounds decoding for their parts upload: one at a time, so a decoded sound and the parts
// upload it becomes always fit the pipeline together.
S32 sLongSoundsDecoding = 0;

// A sound over 30 s: decoded on the upload pool as the single sound upload decodes it, then sent
// as parts by LLSoundSplitUpload in the batch, each part told to the row.
LLAdmission send_long_sound(const LLBulkUpload::FileScan& scan, const LLBulkUpload::Quote& quote, const LLUUID& dest, U32 batch)
{
    if (sLongSoundsDecoding > 0)
    {
        return LLAdmission::refused(LLAdmission::Code::Busy);
    }
    struct Decode
    {
        std::string file, ext, name;
        LLUUID      dest;
        U32         batch = 0;
        S32         parts = 0;
        S32         cost = 0;     // each part
        outcome_f   on_outcome;
        std::shared_ptr<LLAudioClip> clip;
        std::string error;
        std::shared_ptr<LLSoundSplitUpload> split;
        bool        ended = false;

        // Every part ends before anything was sent.
        void failAll(const std::string& reason)
        {
            for (S32 i = 0; i < parts; ++i) fail_item(batch, name, on_outcome, reason);
        }
        void cancelAll()
        {
            LLUploadTracker::instance().cancelled(batch, parts);
            for (S32 i = 0; i < parts; ++i) tell_outcome(on_outcome, Outcome::Cancelled);
        }
        void end(const std::function<void()>& release)
        {
            if (!ended)
            {
                ended = true;
                --sLongSoundsDecoding;
            }
            clip.reset();
            if (release) release();
        }
    };
    auto d = std::make_shared<Decode>();
    d->file = scan.mFile;
    d->ext = gDirUtilp->getExtension(scan.mFile);
    d->name = scan.mName;
    d->dest = dest;
    d->batch = batch;
    d->parts = quote.mItems;
    d->cost = quote.mItems > 0 ? quote.mCost / quote.mItems : 0;
    d->on_outcome = scan.mOnOutcome;

    LLUploadQueue::Job job;
    job.mName = scan.mName;
    job.mBatch = batch;
    // the decoded sound, at most what the parts upload takes, and the row's callback
    job.mRetainedBytes = LLSoundSplitUpload::MAX_PCM_BYTES + sizeof(Decode) + 3 * scan.mFile.capacity() + 8192;
    job.mWork = [d]()
    {
        auto clip = std::make_shared<LLAudioClip>();
        std::string error;
        if (d->ext == "wav" && check_for_invalid_wav_formats(d->file, error, (F32)LLAUDIO_DECODE_MAX_SECONDS))
        {
            d->error = "not a sound file this viewer reads";
            return;
        }
        if (llaudio_decode_file(d->file, *clip, error) != LLAUDIO_DEC_OK || clip->getFrames() == 0)
        {
            d->error = "not a sound file this viewer reads";
            return;
        }
        if (clip->mSamples.size() * sizeof(int16_t) > LLSoundSplitUpload::MAX_PCM_BYTES)
        {
            d->error = "longer than the longest sound uploaded in parts";
            return;
        }
        d->clip = clip;
    };
    job.mAfter = [d](std::function<void()> release) -> LLAdmission
    {
        if (!d->split)
        {
            if (LLUploadTracker::instance().isCancelled(d->batch))
            {
                d->cancelAll();
                d->end(release);
                return LLAdmission::admitted();
            }
            if (!d->clip)
            {
                d->failAll(d->error.empty() ? std::string("not a sound file this viewer reads") : d->error);
                d->end(release);
                return LLAdmission::admitted();
            }
            LLSoundSplitUpload::Params p;
            p.mClip = d->clip;
            p.mSourceFile = d->file;
            p.mBaseName = d->name;
            p.mDescription = d->name;
            p.mDestFolder = d->dest;
            p.mCostPerClip = d->cost;
            p.mNextOwnerPerms = LLFloaterPerms::getNextOwnerPerms("Uploads");
            p.mGroupPerms = LLFloaterPerms::getGroupPerms("Uploads");
            p.mEveryonePerms = LLFloaterPerms::getEveryonePerms("Uploads");
            p.mBatch = d->batch;
            const outcome_f on_outcome = d->on_outcome;
            const S32 part_cost = d->cost;
            p.mOnPart = [on_outcome, part_cost](size_t, LLSoundSplitUpload::PartEnd end, const LLUUID& item, const std::string& reason,
                                                bool charge_unknown)
            {
                const Outcome::State state = end == LLSoundSplitUpload::PartEnd::Sent   ? Outcome::Sent
                                           : end == LLSoundSplitUpload::PartEnd::Done   ? Outcome::Done
                                           : end == LLSoundSplitUpload::PartEnd::Failed ? Outcome::Failed
                                                                                        : Outcome::Cancelled;
                tell_outcome(on_outcome, state, item, reason, charge_unknown, nullptr, state == Outcome::Done ? part_cost : 0);
            };
            LLAdmission refusal = LLAdmission::refused(LLAdmission::Code::TooLarge);
            auto split = LLSoundSplitUpload::create(p, &refusal);
            if (!split || (S32)split->getPartCount() != d->parts)
            {
                // The Upload button showed the parts read before: never more (or fewer) are sent.
                d->failAll(split ? std::string("the file changed since it was read")
                                 : std::string("longer than the longest sound uploaded in parts"));
                d->end(release);
                return LLAdmission::admitted();
            }
            d->split = split;
        }
        const LLAdmission admission = d->split->start();
        if (!admission.accepted())
        {
            if (admission.code() == LLAdmission::Code::TooLarge)
            {
                d->failAll("longer than the longest sound uploaded in parts");
                d->end(release);
                return LLAdmission::admitted();
            }
            return admission; // the slot is kept; the queue calls again
        }
        d->end(release);
        return LLAdmission::admitted();
    };
    job.mCancel = [d](bool)
    {
        d->cancelAll();
        d->end(nullptr);
    };
    const LLAdmission admission = LLUploadQueue::instance().submit(job);
    if (admission.accepted())
    {
        ++sLongSoundsDecoding;
    }
    return admission;
}

// Scripts, notecards and long sounds, each by its own uploader, in the batch.
LLAdmission send_file(const LLBulkUpload::FileScan& scan, const LLBulkUpload::Quote& quote, const LLUUID& dest, U32 batch)
{
    // the batch counted it: its end is always told (a row that did not ask gets nothing)
    const outcome_f on_outcome = scan.mOnOutcome ? scan.mOnOutcome : outcome_f([](const Outcome&) {});
    switch (scan.mKind)
    {
    case LLBulkUpload::KIND_SCRIPT:
        return upload_script_file(scan.mFile, dest, batch, on_outcome, scan.mName);
    case LLBulkUpload::KIND_NOTECARD:
        return send_notecard(scan.mFile, dest, batch, on_outcome, scan.mName);
    default:
        return send_long_sound(scan, quote, dest, batch);
    }
}

// The sounds of one music notecard (every row that asked for it), sent by the sound-notecard
// path once the rest of the batch has gone.
LLAdmission send_music(const std::vector<std::shared_ptr<LLBulkUpload::FileScan>>& music, const LLUUID& dest, U32 batch)
{
    std::vector<std::string> files, names;
    std::vector<S32> parts;
    std::vector<outcome_f> rows;
    for (const auto& scan : music)
    {
        files.push_back(scan->mFile);
        names.push_back(scan->mName); // the row's Name: its clips' stem
        parts.push_back(LLBulkUpload::quote(*scan).mItems);
        rows.push_back(scan->mOnOutcome);
    }
    upload_sound_notecard(files, parts, dest, batch, [rows](size_t file, const Outcome& o)
    {
        if (file < rows.size()) tell_outcome(rows[file], o.state, o.item, o.reason, o.charge_unknown, o.retry, o.cost, o.retry_cost);
    }, names);
    return LLAdmission::admitted();
}

// Why a row the batch does not send (no items) is not sent.
std::string unsendable(const LLBulkUpload::FileScan& scan)
{
    return scan.mError.empty() ? std::string("it is not something this upload sends") : scan.mError;
}

class BulkUploadSource
{
public:
    std::vector<std::shared_ptr<LLBulkUpload::FileScan>> scans;
    std::vector<std::shared_ptr<LLBulkUpload::FileScan>> music;   // one music notecard's sounds, sent last
    size_t cursor = 0;
    bool allow2k = false;
    LLUUID destination;
    U32 batch = 0;
    LLResourceUploadInfo::ptr_t pendingInfo;
    LLAdmission advance(std::function<void()> release)
    {
        if (batch && LLUploadTracker::instance().isCancelled(batch))
        {
            S32 cancelled = 0;
            for (; cursor < scans.size(); ++cursor)
            {
                if (scans[cursor])
                {
                    const S32 items = LLBulkUpload::quote(*scans[cursor], allow2k).mItems;
                    cancelled += items;
                    for (S32 i = 0; i < items; ++i) tell_outcome(scans[cursor]->mOnOutcome, Outcome::Cancelled);
                    // nothing the batch would send: told why, as when the cursor reaches it
                    if (items <= 0) tell_outcome(scans[cursor]->mOnOutcome, Outcome::Failed, LLUUID::null, unsendable(*scans[cursor]));
                }
                scans[cursor].reset();
            }
            for (const auto& scan : music)
            {
                const S32 items = LLBulkUpload::quote(*scan, allow2k).mItems;
                cancelled += items;
                for (S32 i = 0; i < items; ++i) tell_outcome(scan->mOnOutcome, Outcome::Cancelled);
            }
            music.clear();
            pendingInfo.reset(); // only the unsent suffix; no original file deletion
            LLUploadTracker::instance().cancelled(batch, cancelled);
            release();
            return LLAdmission::admitted();
        }
        for (unsigned turn = 0; cursor < scans.size() && turn < 8; ++turn)
        {
            const auto& scan = scans[cursor];
            const auto quote = LLBulkUpload::quote(*scan, allow2k);
            if (quote.mItems <= 0)
            {
                // nothing the batch sends (and counts): the row still hears why
                tell_outcome(scan->mOnOutcome, Outcome::Failed, LLUUID::null, unsendable(*scan));
                ++cursor;
                continue;
            }
            LLAdmission admission = LLAdmission::refused(LLAdmission::Code::Unavailable);
            if (scan->mKind == LLBulkUpload::KIND_MATERIAL)
            {
                const std::vector<S32> quotes = LLBulkUpload::materialQuotes(scan->mMaterials); // #703
                admission = MaterialFileJob::submit(scan->mFile, scan->mMaterials, quotes, destination, batch, scan->mOnOutcome);
            }
            else if (own_path(*scan, quote))
            {
                admission = send_file(*scan, quote, destination, batch);
            }
            else
            {
                if (!pendingInfo)
                {
                    pendingInfo = file_info(*scan, quote.mCost, destination, allow2k);
                    pendingInfo->setBatchId(batch);
                }
                admission = upload_new_resource(pendingInfo);
            }
            if (!admission.accepted()) return admission;
            pendingInfo.reset();
            scans[cursor].reset(); // accepted child now owns its source; no prefix replay
            ++cursor;
        }
        if (cursor != scans.size()) return LLAdmission::refused(LLAdmission::Code::Busy);
        if (!music.empty())
        {
            const auto admission = send_music(music, destination, batch);
            if (!admission.accepted()) return admission;
            music.clear();
        }
        release();
        return LLAdmission::admitted();
    }
};
}

LLAdmission LLBulkUpload::start(const std::vector<std::shared_ptr<FileScan>>& scans, bool allow_2k,
    const LLUUID& dest, U32* batch) try
{
    if (batch) *batch = 0;
    if (scans.empty() || scans.size() > 256) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    if (scans.capacity() > LL_ADMISSION_BYTE_LIMIT / sizeof(scans[0])) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    size_t bytes = sizeof(BulkUploadSource) + scans.capacity() * sizeof(scans[0]) + 65536;
    S64 items = 0, cost = 0;
    const auto add = [&](size_t amount) { if (bytes > LL_ADMISSION_BYTE_LIMIT || amount > LL_ADMISSION_BYTE_LIMIT - bytes) return false; bytes += amount; return true; };
    for (const auto& scan : scans)
    {
        // a text's lines stay with the list (the upload reads the file again): not counted
        if (!scan || scan->mMaterials.size() > 64 || scan->mMaterials.capacity() > LL_ADMISSION_BYTE_LIMIT / sizeof(MaterialScan) || !add(sizeof(FileScan)) || !add(scan->mFile.capacity()) ||
            !add(scan->mName.capacity()) || !add(scan->mError.capacity()) ||
            !add(scan->mMaterials.capacity() * sizeof(MaterialScan))) return LLAdmission::refused(LLAdmission::Code::TooLarge);
        for (const auto& material : scan->mMaterials) if (!add(material.mName.capacity())) return LLAdmission::refused(LLAdmission::Code::TooLarge);
        const auto quote = LLBulkUpload::quote(*scan, allow_2k);
        items += quote.mItems; cost += quote.mCost;
    }
    if (items <= 0) return LLAdmission::refused(LLAdmission::Code::Unavailable);
    if (items > (std::numeric_limits<S32>::max)() || cost > (std::numeric_limits<S32>::max)()) return LLAdmission::refused(LLAdmission::Code::TooLarge);
    auto source = std::make_shared<BulkUploadSource>();
    source->scans.reserve(scans.size()); // within the reservation above
    for (const auto& scan : scans)
    {
        auto lean = scan;
        if (!scan->mLines.empty())
        {
            lean = std::make_shared<FileScan>(*scan);
            lean->mLines = std::vector<std::u32string>();
        }
        // a music notecard's sound with no items is never sent with it: the cursor tells its row why
        (scan->mKind == KIND_SOUND && scan->mMusicNotecard && LLBulkUpload::quote(*scan, allow_2k).mItems > 0 ? source->music
                                                                                                               : source->scans)
            .push_back(lean);
    }
    source->allow2k = allow_2k;
    source->destination = dest;
    LLUploadQueue::Job job;
    job.mName = "Bulk upload";
    job.mRetainedBytes = bytes;
    job.mAfter = [source](std::function<void()> release) { return source->advance(std::move(release)); };
    const auto admission = LLUploadQueue::instance().submit(job);
    if (!admission.accepted()) return admission;
    try { source->batch = LLUploadTracker::instance().begin("Bulk upload", static_cast<S32>(items), static_cast<S32>(cost), false); }
    catch (const std::bad_alloc&) { /* admitted source remains held without optional progress UI */ }
    if (batch) *batch = source->batch;
    return admission;
}
catch (const std::bad_alloc&) { return LLAdmission::refused(LLAdmission::Code::AllocationDeferred); }
