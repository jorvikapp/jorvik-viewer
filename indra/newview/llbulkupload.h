/**
 * @file llbulkupload.h
 * @brief Bulk upload without stalls (#1443): files are read for the quote on the upload pool,
 *        and the confirmed uploads are encoded there, pipelined with the uploads.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef LL_LLBULKUPLOAD_H
#define LL_LLBULKUPLOAD_H
#include "lladmission.h"

#include "lluuid.h"
#include "ssnewuiuploadrules.h"
#include "ssuploadmaterialrules.h" // #703

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace LLBulkUpload
{
    enum EKind
    {
        KIND_PENDING,       // not read yet
        KIND_TEXTURE,
        KIND_SOUND,
        KIND_ANIMATION,
        KIND_MATERIAL,      // a glTF file: one item per material
        KIND_SCRIPT,        // a .lsl, or a .txt with a top-level default state (the Upload window)
        KIND_NOTECARD,      // any other .txt (the Upload window)
        KIND_MODEL,         // a .dae / .fbx: listed, uploaded by the model uploader (the Upload window)
        KIND_UNSUPPORTED,
        KIND_ERROR          // could not be read
    };

    constexpr S32 MATERIAL_SLOTS = 4;   // LLGLTFMaterial::TextureInfo order: base, normal, ORM, emissive

    // One material of a glTF file: the size each of its textures uploads at (0: it has none).
    struct MaterialScan
    {
        S32         mIndex = 0;
        std::string mName;
        S32         mW[MATERIAL_SLOTS] = {};
        S32         mH[MATERIAL_SLOTS] = {};
        std::string mGltfName;      // #703: the material's own name in the file ("": none), as a face of the model names it
        // #703: what each texture is made of, to tell the textures two materials share (ssmat::TexKey): the glTF image
        // per slot (-1: none), the occlusion image packed into ORM, and whether the base colour keeps its alpha
        // (as the file says it; the worker's own outcome is what decides at upload)
        S32         mImage[MATERIAL_SLOTS] = {-1, -1, -1, -1};
        S32         mOcclusion = -1;
        bool        mBaseAlpha = false;
    };

    // #703: one file's materials, sent apart from its model (the model window's bundle): the materials to send in file
    // order, the textures already up from an earlier try (never sent again), and what they were quoted at.
    struct MaterialPlan
    {
        std::vector<MaterialScan> mats;
        std::set<ssmat::TexKey> reuseKeys;
        std::map<ssmat::TexKey, LLUUID> reuseAssets;
        S32 quoted = 0;
    };

    // How the materials of one startMaterials ended: each material's state, each texture's (in the order of
    // ssmat::planFees(0, matIn of the mats, reuseKeys).textures), every texture up (by what it is), and the asset and
    // item each material made.
    struct MaterialReport
    {
        std::vector<ssmat::MatState> mats;
        std::vector<ssmat::TexState> tex;
        std::map<ssmat::TexKey, LLUUID> up;
        std::vector<LLUUID> matAssets, matItems;
    };

    // How one item of a file ended, or that it was sent (the Upload window's row). Called on the
    // main thread once per item: a material file's materials and a long sound's parts each report.
    struct FileOutcome
    {
        enum State { Sent, Done, Failed, Cancelled } state = Sent;
        LLUUID      item;                   // Done: the new inventory item, when known
        std::string reason;                 // Failed: why
        bool        charge_unknown = false; // Failed after it reached the server, or after some of it was charged: never retried
        S32         cost = 0;               // L$ it cost: Done, its fee; Failed, what was charged before it failed (a material's textures)
        S32         retry_cost = 0;         // Failed with a retry: the L$ that upload costs
        // Failed, not charged: uploads it again (empty: not safe). True when that upload was admitted (the retry is
        // used up; its item is told again); false when it was refused (nothing sent or told; it stays usable) or used.
        std::function<bool()> retry;
        S32         index = -1;             // #703: a material's place in its job (startMaterials); -1: not a material of one
    };

    // What the list knows about one picked file.
    struct FileScan
    {
        std::string mFile;
        std::string mName;          // the asset name (the sanitized base name)
        EKind       mKind = KIND_PENDING;
        std::string mError;
        std::string mErrorKey;      // the worker's error: a strings.xml name and its args, put in mError by scanDone
        std::vector<std::pair<std::string, std::string>> mErrorArgs;
        S32         mWidth = 0;     // an image's size in the file
        S32         mHeight = 0;
        std::vector<MaterialScan> mMaterials;
        F64         mWorkerMs = 0.0;
        bool        mClassicMaterialNames = false; // UploadMaterialNames = "file", read by classify for the worker
        // The Upload window (classify(scan, true)); the classic list leaves them as they are.
        std::vector<std::u32string> mLines;     // a text file's lines
        ssupload::GltfFacts mGltf;              // what a glTF file holds, from its description (never its images)
        double      mSeconds = 0;               // a sound's decoded length; a .bvh's, as its loader counts it
        bool        mFullSize = false, mLossless = false, mMusicNotecard = false;   // a picture's size and coding; a sound's notecard
        std::function<void(const FileOutcome&)> mOnOutcome;                         // the row, told how each item ended
    };

    // An item's name: non-ASCII and '|' made '?', unprintables dropped, trimmed, clipped to the inventory limit (63
    // bytes). A file's base name and a Name typed in the Upload window both.
    std::string itemName(std::string name);

    // Main thread: the kind from the extension. true: the file must be read (scanOnWorker) for
    // the quote; false: the scan is complete already. every_kind (the Upload window): text files,
    // models and sounds (their length) too; without it, only what the classic bulk list uploads.
    bool classify(FileScan& scan, bool every_kind = false);
    // Worker thread: reads an image's header, a glTF file without decoding its images, a text
    // file as UTF-8 (at most 64 KiB; a .lsl with no code is an error), an animation's bytes and
    // a .bvh's header and length (an empty one, or one too long, is an error), or decodes a sound
    // for its length.
    void scanOnWorker(FileScan& scan);
    // Main thread, after scanOnWorker: the worker's error in words (LLTrans is not thread-safe).
    void scanDone(FileScan& scan);

    // Main thread: the L$ and the items one scanned file adds to the batch.
    struct Quote
    {
        S32  mCost = 0;
        S32  mItems = 0;
        bool mHas2K = false;    // has an image that uploads at more than 1024 x 1024
    };
    // A script or notecard is free (one item); a sound over 30 s is its parts, each at the sound
    // fee. A picture uploads above 1024 x 1024 with allow_2k (the classic list's choice for all)
    // or its own mFullSize (the Upload window's, per file).
    Quote quote(const FileScan& scan, bool allow_2k);
    inline Quote quote(const FileScan& scan) { return quote(scan, false); }
    S32   materialCost(const MaterialScan& material);
    // #703: the material as the fee rules see it (its textures and their fees), and each material's share of the fee
    // when a texture two of them use is paid once, by the first (file order)
    ssmat::MatIn matIn(const MaterialScan& material);
    std::vector<S32> materialQuotes(const std::vector<MaterialScan>& materials);

    // #703: only the materials of a glTF file, as the bundle sends them: one batch item each, a texture two share
    // sent once, the textures in plan.reuseAssets not at all. perMaterial hears each material (as FileScan::mOnOutcome
    // does); done runs once, when every material has ended. Refused: nothing sent and neither callback runs.
    LLAdmission startMaterials(const std::string& file, const MaterialPlan& plan, const LLUUID& dest, U32 batch,
                               std::function<void(const FileOutcome&)> perMaterial,
                               std::function<void(const MaterialReport&)> done);

    // Main thread: the confirmed uploads, as one batch (one progress bar). They wait on the
    // upload pipeline (LLUploadQueue): nothing is read or encoded here. 0: nothing to upload.
    // Each file's mOnOutcome, when set, is told how each of its items ended.
    LLAdmission start(const std::vector<std::shared_ptr<FileScan>>& scans, bool allow_2k, const LLUUID& dest, U32* batch = nullptr);
}

#endif // LL_LLBULKUPLOAD_H
