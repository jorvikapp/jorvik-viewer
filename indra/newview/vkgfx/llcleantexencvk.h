/**
 * @file llcleantexencvk.h
 * @brief GPU block compression of sampled textures for the Vulkan clean renderer
 *        (RenderVKTextureCompression, #263).
 *
 * The texture streamer (LLCleanRendererVK::uploadRealMaterialTextures) decides per image
 * whether it is stored block-compressed; this class owns what the GPU encode needs:
 *
 *  - the encoder pipeline (clean_texenc.comp: one invocation per 4x4 block of one mip
 *    level, read through a sampled UNORM view, blocks written to a buffer);
 *  - a device-local BLOCK SCRATCH RING (bounded, RenderVKTexEncodeScratchMB) the blocks
 *    land in before vkCmdCopyBufferToImage puts them into the BC image. Space is
 *    reserved when the upload is QUEUED (an image already handed to a bindless slot must
 *    be recorded by the next frame, so nothing is decided at record time) and freed when
 *    the frame that recorded it has finished (per frame-slot marks, like the staging ring);
 *  - a bounded, reused pool of RGBA8 TRANSIENT images (RenderVKTexEncodePoolMB): a fresh
 *    upload goes staging -> transient (+ the usual blit mip cascade) -> encoder -> BC
 *    image; the transient returns to the pool when its frame slot comes round;
 *  - per-frame-slot descriptor pools (one set per encode part), the error-statistics records
 *    (PSNR log) and GPU timestamps (encode ms per frame).
 *
 * Every limit is checked when an encode is ADMITTED; a refused encode stays queued (its
 * ticket waits for a later frame).
 *
 * PER-FRAME TIME ALLOWANCE (#263 budget, 2026-12): an encode is admitted by its PREDICTED GPU
 * time against the frame's allowance (RenderVKTexEncodeTargetMs; RenderVKTexEncodeBurstMs
 * while the renderer reports a load burst: login / teleport / region change until the encode
 * backlog drains). The prediction is per format: a batch floor (the slowest block of the
 * batch: one dispatch waits on it) plus ms per megatexel, learned online from the frame's
 * GPU timestamps (normalized LMS over the frame's per-format megatexels), starting from the
 * RTX 5090 costs measured with scripts/texenc_test --timing. One expensive texture changes
 * the estimate a little; it no longer collapses the budget for every later frame.
 *
 * SPLIT ENCODES: a fresh upload whose predicted cost exceeds a whole frame's allowance is
 * encoded over several frames (mip levels, and row bands of a level when needed; each part
 * has its own scratch reservation and buffer-to-image copy). The destination stays in
 * TRANSFER_DST until the last part, and wasRecorded() reports it only in the frame of the
 * last part -- the streamer publishes the image only then (inProgress() meanwhile).
 */
#ifndef LL_LLCLEANTEXENCVK_H
#define LL_LLCLEANTEXENCVK_H

#include "vk_device.h"
#include "vk_descpool.h"
#include "vk_pipeline.h"   // PipelineJobSlot (the encoder pipeline compiles off the render thread)

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// How an image is stored (LLCleanRendererVK::SharedTex::enc).
enum LLTexEnc : uint8_t
{
    TEXENC_NONE = 0,   // R8G8B8A8 (uncompressed)
    TEXENC_BC1,        // BC1 RGB, 4 bpp (opaque colour, "Max savings")
    TEXENC_BC3,        // BC3, 8 bpp (alpha, "Max savings")
    TEXENC_BC4,        // BC4, 4 bpp (kernel present; no single-channel path uses it)
    TEXENC_BC5,        // BC5, 8 bpp (alpha-less tangent-space normal maps)
    TEXENC_BC7F,       // BC7 fast (mode 6 / 5), 8 bpp ("Balanced")
    TEXENC_BC7HQ,      // BC7 modes 6 / 5 / 1, 8 bpp ("High quality")
    TEXENC_COUNT
};

// Format helpers (shared by the streamer).
VkFormat texEncFormat(uint8_t enc, bool srgb);             // base format an encoding is stored in
VkFormat texViewFormat(VkFormat base, bool srgb);          // the sRGB / UNORM view of a base format
VkFormat texAltFormat(VkFormat base);                      // its mutable-format partner (or UNDEFINED)
VkFormat texUnormFormat(VkFormat base);                    // the UNORM variant (encoder input view)
bool     texFmtIsSrgb(VkFormat f);
bool     texFmtIsBC(VkFormat f);
uint64_t texLevelBytes(uint32_t w, uint32_t h, VkFormat f);
uint64_t texChainBytesFmt(uint32_t w, uint32_t h, VkFormat f, uint32_t levels = 32);
uint32_t texFmtCode(VkFormat f);                           // debug view code (clean_draw.frag)
const char* texEncName(uint8_t enc);
// The streamer's per-texture key from a texture UUID's 16 bytes (unsalted; the shared
// image key is key | 1). One definition: the persistent facts file stores UUIDs.
uint64_t texUuidKey(const uint8_t* id16);

class LLCleanTexEncVK
{
public:
    static constexpr uint32_t kSlots = 3;           // frame slots (= kTexDescSets)
    static constexpr uint32_t kMaxPerFrame = 192;   // encode parts recorded per frame (descriptor sets)
    static constexpr uint32_t kStatRecs = kMaxPerFrame;
    static constexpr uint32_t kMaxSplitJobs = 4;    // encodes split across frames at once (they hold transients)
    static constexpr uint32_t kMaxSegs = 16;        // level / band segments of one part (<= mip levels)

    // One queued encode (stored in LLCleanRendererVK::TexPendingItem).
    struct Job
    {
        uint8_t     enc = TEXENC_NONE;   // target encoding; with raw_decode: RGBA8 output
        bool        raw_decode = false;  // BC source -> RGBA8 (ENC_RAW)
        VkImageView src_view = VK_NULL_HANDLE;   // sampled UNORM view over the source
        bool        src_view_owned = false;      // a temporary view (retired after the frame)
        uint32_t    src_level = 0;       // source level feeding destination level 0
        uint64_t    scratch_off = 0;     // block scratch reservation
        uint64_t    scratch_bytes = 0;
        uint64_t    key = 0;             // shared-image key (stats attribution)
        // Adaptive format choice (#263): nonzero = deliver this encode's error measures as
        // a Result (takeResults) once its frame has finished. trial = the encode only
        // exists to measure a cheaper candidate (counted as the adaptive extra cost).
        uint32_t    tag = 0;
        bool        trial = false;
        // #840: an alpha-MASK image's 8-bit cutoff (the #804 mask variant's highest; 0 =
        // none): the encoder keeps every texel's alpha on its side of it (clean_texenc.comp,
        // ALPHA-MASK CUTOFF). Set when the encode is recorded.
        uint8_t     mask_cut = 0;
        // May be SPLIT ACROSS FRAMES (set before admit): a fresh upload whose source is a pooled
        // transient handed to queueRecord. Never a tagged / trial encode (its error measures
        // must cover the whole level in one frame's stats record) or a source the caller only
        // keeps alive for one frame.
        bool        splittable = false;
        // Set by admit(): the first part (end of the first part, exclusive; levels / 0 when the
        // whole encode fits this frame) and its predicted GPU ms.
        uint32_t    part_level = 0, part_row = 0;
        float       part_ms = 0.f;
    };
    // Error measures of one tagged encode (level 0, whole blocks only), harvested when the
    // frame that recorded it has finished -- no extra wait or readback.
    struct Result
    {
        uint32_t tag = 0;
        uint8_t  enc = TEXENC_NONE;
        float    psnr = 0.f;          // whole image (dB, 99 = exact)
        float    smooth_psnr = 99.f;  // over the smooth (gradient) blocks only
        float    smooth_frac = 0.f;   // share of blocks that are smooth
        float    bad_frac = 0.f;      // share of blocks with RMS error > 10 levels
    };

    // #1456: init makes the cheap objects and queues the encoder pipeline to a background compile
    // job (the shared scheduler: memory budget, #672 caps, out-of-memory requeue); beginCall
    // installs it when the job lands. Until then ready() is false and textures upload
    // uncompressed; a failed compile leaves compression off for the session.
    bool init(VkDeviceContext* ctx);
    void destroy();   // device idle
    bool ready() const { return mPipe != VK_NULL_HANDLE; }

    // ---- admission ----
    // Start of a streamer pass: refresh limits from settings (the frame allowance itself is
    // reset per recorded frame, in beginFrame).
    void beginCall();
    // LOAD BURST (the renderer, every frame before beginFrame): while on, the frame allowance
    // is RenderVKTexEncodeBurstMs instead of RenderVKTexEncodeTargetMs. `why` (static string)
    // is logged with the state.
    void setBurst(bool on, const char* why);
    bool burst() const { return mBurst; }
    // Queue-time feasibility (a prep about to be queued for this encode): the encoder is ready
    // and an encode of this size can be admitted at all. Never looks at, or counts against,
    // this frame's allowance (the encode is admitted when its ticket is recorded).
    bool accepts(uint32_t w, uint32_t h, uint32_t levels, VkFormat fmt) const;
    // Would admit() succeed now? (pending cap, this frame's predicted-time allowance, split
    // jobs cap, scratch space; a refusal is counted in the stats unless count = false: a
    // probe must not count.) `splittable` = the Job::splittable admit() will get. Nothing
    // changes the answer until admit().
    bool check(uint32_t w, uint32_t h, uint32_t levels, VkFormat fmt, uint8_t enc, uint64_t* pad_out = nullptr,
               bool count = true, bool splittable = false);
    // Plan the encode of a w x h, `levels`-mip destination of `fmt` (or RGBA8 for a raw
    // decode) against this frame's allowance -- the whole chain, or (job.splittable) its first
    // part -- and reserve block scratch for what is recorded this frame.
    bool admit(uint32_t w, uint32_t h, uint32_t levels, VkFormat fmt, uint8_t enc, Job& job);
    // Transient RGBA8 image (full chain, mutable sRGB/UNORM) from the pool or new; its
    // `view` member is the UNORM view the encoder samples. Empty on failure.
    GpuImage acquireTransient(uint32_t w, uint32_t h, bool srgb);
    // A transient handed out but not used (the upload was abandoned before queueing).
    void giveBackTransient(const GpuImage& img);
    uint32_t minDim() const { return mMinDim; }
    // RE-ENCODE PACING for the residency pass (RenderVKTexReencodePerPass is multiplied by
    // it): 1 while the encoder keeps up, down to 0.25 while frames keep refusing encodes for
    // the time allowance (fresh uploads go first).
    float budgetScale() const;
    // Compression off and nothing in flight: free the block scratch ring and the idle
    // transient pool (allocated again on the next encode). Returns the bytes freed (also the
    // VRAM pressure ladder's pool trim, #282: safe at any level while idle).
    uint64_t releaseIfIdle();
    // Free idle block scratch + transient pool once no encode/transient activity occurred for `idleSecs`.
    uint64_t releaseIfIdleFor(double idleSecs);

    // ---- recording (beginTextureFrame) ----
    // This frame slot's fence was waited: pooled transients / scratch / descriptor sets /
    // stats records of the frame that last used it are free; harvest its stats + timers
    // (cost model), reset the frame allowance and plan the next part of every split encode
    // (they go before new admissions).
    void beginFrame(uint32_t slot, uint64_t frame_no);
    // Queue the admitted encode of `job` into `dst` (a fresh image: UNDEFINED -> every level
    // SHADER_READ_ONLY once its last part is recorded); flush() records this frame's parts as
    // one batch: dispatches (one per mip chain run, EncPush.nlev) -> one barrier ->
    // buffer-to-image copies -> one barrier, bracketed by GPU timestamps (the encode ms in the
    // VKMem line). The sources must already be SHADER_READ_ONLY (transients: their upload +
    // mip cascade recorded before flush). `transient` (pooled, optional): the encoder returns
    // it to the pool once the frame of the encode's LAST part has finished.
    void queueRecord(const Job& job, VkImage dst, VkFormat dst_fmt, uint32_t w, uint32_t h, uint32_t levels,
                     const GpuImage& transient = GpuImage{});
    void flush(VkCommandBuffer cmd, uint32_t slot);
    // The encode into dst was completed (its last part recorded) in slot's last flush.
    bool wasRecorded(VkImage dst, uint32_t slot) const;
    // A split encode into dst has parts left (not to be published yet).
    bool inProgress(VkImage dst) const;
    // Drop a split encode (its recording frame was lost, or its image is going): no more
    // parts; its transient goes back to the pool when `slot` comes round.
    void cancelDst(VkImage dst, uint32_t slot);
    uint32_t activeSplits() const { return mSplitJobs; }
    // FRAME STATE (warm-login plan, phase 1: why the encoder idles while tickets wait). The
    // renderer reports, per recorded frame, how many encode-bound tickets were ready for it
    // (noteFrameQueue) and a refusal of its own between check() and admit() (noteBlocked);
    // endFrame classifies the frame once: a new encode, split continuations only, or idle and
    // why. Counted in Totals::fs[], logged by statsLine.
    enum FrameState : uint8_t
    {
        FS_NEW = 0,        // at least one new encode admitted
        FS_CONT_ONLY,      // only parts of split encodes (new ones refused or none offered)
        FS_IDLE_NONE,      // idle: no encode-bound ticket ready (still at the prep worker / none)
        FS_IDLE_UNOFFERED, // idle: ready tickets, none reached the encoder (record caps / frame bytes)
        FS_IDLE_SPLIT_CAP, // idle: too big for one frame and the split-job cap is full
        FS_IDLE_SCRATCH,   // idle: no block scratch ring room
        FS_IDLE_POOL,      // idle: no transient image (pool cap / allocation)
        FS_IDLE_RETIRE,    // idle: the renderer had no retirement record for the replaced image
        FS_IDLE_ALLOC,     // idle: the renderer could not allocate the destination image / views
        FS_IDLE_OTHER,     // idle: offered and nothing above (pending cap, context refusal)
        FS_COUNT
    };
    void noteFrameQueue(uint32_t readyEncodeTickets) { mFrameQueue = readyEncodeTickets; }
    void noteBlocked(FrameState why) { if (why < FS_COUNT) mFrameBlock |= 1u << why; }
    // After everything pending was recorded into slot's frame.
    void endFrame(uint32_t slot);
    uint32_t pendingEncodes() const { return mPending; }
    // Results of tagged encodes harvested since the last call (bounded; moved out).
    void takeResults(std::vector<Result>& out) { out.swap(mResults); mResults.clear(); }

    // ---- stats ----
    struct Totals
    {
        uint64_t encodes[TEXENC_COUNT] = {};    // completed encodes per target (raw decodes in [0])
        double   gpu_ms_window = 0.0, gpu_ms_max = 0.0;   // since the last statsLine
        uint32_t frames_window = 0, timed_window = 0;   // frames / frames that recorded encodes
        uint32_t refused_budget = 0, refused_scratch = 0, refused_pool = 0, refused_cap = 0;
        // adaptive trial encodes (the extra cost of the per-texture choice): count and
        // cost-weighted texels, against all encodes' cost-weighted texels
        uint64_t trial_encodes = 0, trial_cost = 0, all_cost = 0;
        // since the last statsLine: encodes split across frames / their parts recorded, frames
        // in a load burst, and the cost model's predicted vs measured ms over timed frames
        uint32_t splits_window = 0, parts_window = 0, burst_frames_window = 0;
        double   pred_ms_window = 0.0, meas_ms_window = 0.0;
        uint32_t fs_window[FS_COUNT] = {};   // since the last statsLine: frames per FrameState
    };
    const Totals& totals() const { return mTot; }
    // VKMem fragment: encodes, GPU ms/frame, pool / scratch use, refusals.
    std::string statsLine();
    // VKTex PSNR distribution per target since the last call ("" when nothing new);
    // `name` maps a job key to a texture name for the worst-texture report.
    std::string psnrReport(const std::function<std::string(uint64_t)>& name);
    uint64_t poolBytes() const { return mPoolBytes; }
    uint64_t scratchBytes() const { return mScratch.size; }

private:
    struct PoolImg { GpuImage img; uint32_t w = 0, h = 0; bool srgb = true; uint64_t bytes = 0; };
    struct StatMeta { uint8_t enc = 0; uint32_t pixels = 0; uint64_t key = 0; uint32_t tag = 0; };
    std::vector<Result> mResults;
    static constexpr size_t kMaxResults = 4096;
    // One segment of a part: block rows [row0, row1) of mip level `level`.
    struct Seg { uint32_t level = 0, row0 = 0, row1 = 0; };
    // A planned part (this frame): its segments, scratch and predicted cost.
    struct Part
    {
        Seg seg[kMaxSegs];
        uint32_t nseg = 0;
        uint32_t end_level = 0, end_row = 0;   // progress after it
        uint64_t bytes = 0;                    // scratch bytes (256-aligned)
        double   ms = 0.0, mp = 0.0;           // predicted throughput ms (no floor), megatexels
    };
    // An admitted encode: whole (one part) or split (a part per frame until done).
    struct Queued
    {
        Job job; VkImage dst = VK_NULL_HANDLE; VkFormat fmt = VK_FORMAT_UNDEFINED; uint32_t w = 0, h = 0, levels = 0;
        GpuImage transient{};               // returned to the pool after the last part's frame
        uint32_t next_level = 0, next_row = 0;   // progress: the next block row to encode
        bool     started = false;           // a part was recorded (dst left in TRANSFER_DST)
        bool     planned = false;           // a part is planned for this frame
        bool     split = false;             // counted in mSplitJobs
        Part     part{};
        uint64_t part_off = 0;              // scratch offset of the planned part
    };
    std::vector<Queued> mJobs;              // bounded: kMaxPerFrame planned + kMaxSplitJobs carried
    std::vector<VkImage> mRecordedDst[kSlots];
    void readStats(uint32_t slot);
    bool ensureScratch();
    void destroyPoolImg(PoolImg& p);
    // ---- cost model / planning ----
    double   floorMs(uint8_t cls) const;    // learned batch floor of an encode class
    double   addFloorMs(uint8_t cls) const; // how much the batch floor rises if cls joins this frame
    double   allowanceMs() const;
    double   frameCapMP() const;
    // Plan a part of an encode from (level, row) within budget_ms (throughput ms); force = take
    // at least one segment / band. Returns false when nothing fits.
    bool     planPart(uint32_t w, uint32_t h, uint32_t levels, VkFormat fmt, uint8_t cls, uint32_t level,
                      uint32_t row, double budget_ms, bool force, Part& out) const;
    // An encode against this frame: the whole chain or (split) its first part in `plan`.
    enum class Decision : uint8_t { Ok, Budget, Cap };
    Decision decide(uint32_t w, uint32_t h, uint32_t levels, VkFormat fmt, uint8_t cls, bool splittable,
                    Part& plan) const;
    // Ring space for `bytes` now (the pad before it when the allocation must skip the wrap).
    bool     scratchFits(uint64_t bytes, uint64_t* pad_out) const;
    uint64_t reserveScratch(uint64_t bytes);
    void     notePlanned(uint8_t cls, const Part& p);
    void     learn(uint32_t slot, double measured_ms);
    void     planContinuations();
    // A transient the encoder held: back to the pool when `slot` comes round.
    void     releaseTransientSlot(uint32_t slot, const GpuImage& img);

    VkDeviceContext* mCtx = nullptr;
    VkDescriptorSetLayout mDsl = VK_NULL_HANDLE;
    VkPipelineLayout mLayout = VK_NULL_HANDLE;
    VkPipeline mPipe = VK_NULL_HANDLE;
    VkPipeline mPipeStage = VK_NULL_HANDLE;   // written by the compile job; moved to mPipe when it lands
    PipelineJobSlot mJob;
    void pollPipeline();
    VkDescPool mPool[kSlots];
    bool mInitFailed = false;

    // block scratch ring (device-local)
    GpuBuffer mScratch{};
    uint64_t  mHeadV = 0, mTailV = 0, mMark[kSlots] = {};
    uint64_t  mScratchCap = 0;

    // transient pool
    std::vector<PoolImg> mFree;
    std::vector<PoolImg> mInFlight[kSlots];
    uint64_t mPoolBytes = 0;       // every pooled transient alive (free + handed out + in flight)
    uint64_t mPoolCap = 0;

    // stats + timers
    static constexpr uint32_t kStatWords = 8;   // uints per stats record (clean_texenc.comp)
    GpuBuffer mStats{};            // kSlots x kStatRecs x kStatWords uints, host-visible
    uint32_t  mStatUsed[kSlots] = {};
    std::vector<StatMeta> mStatMeta[kSlots];
    VkQueryPool mQuery = VK_NULL_HANDLE;
    bool mTimed[kSlots] = {};
    // #715 cache metrics (BC_ENCODE stage): jobs recorded into a slot's frame and their
    // RGBA source / block output bytes, reported with that frame's GPU time.
    uint32_t mSlotEncN[kSlots] = {};
    uint64_t mSlotEncIn[kSlots] = {}, mSlotEncOut[kSlots] = {};
    float mTsPeriod = 1.f;
    struct PsnrAcc { uint32_t hist[7] = {}; uint32_t n = 0; double worst = 1e9; uint64_t worst_key = 0; double sum = 0; };
    PsnrAcc mPsnr[TEXENC_COUNT];

    // limits / budget
    uint32_t mMinDim = 32;
    float    mBudgetMP = 4.f;      // megatexels per frame at most outside a burst (RenderVKTexEncodeBudgetMP)
    float    mTargetMs = 0.5f;     // the frame allowance (RenderVKTexEncodeTargetMs; 0 = no time limit)
    float    mBurstMs = 2.5f;      // ... during a load burst (RenderVKTexEncodeBurstMs)
    bool     mBurst = false;
    const char* mBurstWhy = "";
    // COST MODEL (per encode class: [0] = raw decode, else LLTexEnc): ms per megatexel of
    // blocks encoded, and a scale on the prior batch floors (the slowest single block).
    double   mRate[TEXENC_COUNT] = {};
    double   mFloorScale = 1.0;
    uint32_t mLearnFrames = 0;     // timed frames learned from (the log's model age)
    // this frame's admissions: predicted ms (floor included), megatexels, parts, highest floor
    double   mFrameMs = 0.0, mFrameMP = 0.0, mFrameFloor = 0.0;
    uint32_t mFrameParts = 0;
    uint32_t mFrameNew = 0;        // new encodes admitted this frame (mFrameParts less continuations)
    uint32_t mFrameOffered = 0;    // check() calls that counted (tickets that reached the encoder)
    uint32_t mFrameQueue = 0;      // encode-bound tickets ready this frame (noteFrameQueue)
    uint32_t mFrameBlock = 0;      // FrameState bits of this frame's refusals
    bool     mFrameRefused = false;
    uint32_t mRefuseHist = 0;      // frames (bit per frame, newest bit 0) that refused for time
    // per slot: what the recorded batch held (cost model features) and its prediction
    double   mSlotMP[kSlots][TEXENC_COUNT] = {};
    double   mSlotFloorPrior[kSlots] = {};
    double   mSlotPred[kSlots] = {};
    uint32_t mSplitJobs = 0;
    uint32_t mPending = 0;         // planned parts, not yet recorded
    double   mLastActiveSec = 0.0; // steady_clock seconds of last encode/transient activity
    Totals mTot;
};

// ---------------------------------------------------------------------------
// PERSISTENT TEXTURE FACTS (#263): what the streamer learned about a texture's pixels,
// kept across sessions by texture UUID (SL assets are immutable, so a UUID's content
// never changes):
//  - the Adaptive level's error MEASURES of the BC1 / BC3 candidate (not the verdict:
//    the threshold settings are applied when the measures are used, so tuning them never
//    invalidates the file) -- a texture measured once skips the dual encode for good;
//  - avatar texture (adaptive keeps BC7 HQ);
//  - constant colour verified at the asset's full size (stored as one texel at once);
//  - alpha channel present but unused at full size (encoded as opaque from the first
//    upload instead of after a re-encode).
// File: <cache>/vk_texcomp_decisions.bin. Header (magic, format + encoder versions,
// record size, count, CRC); anything that doesn't match is discarded and rewritten, never
// half-used. Loaded on a worker thread, saved every few minutes when changed (worker,
// write-temp-then-rename) and at shutdown. Bounded: kMaxEntries, least-recently-used out.
// Clear Cache deletes the file (LLAppViewer::purgeCache).
class LLCleanTexFacts
{
public:
    enum : uint8_t
    {
        F_MEAS = 1,           // the adaptive measures below are set
        F_MEAS_ALPHA = 2,     // ... measured as BC3 (the texture had alpha) / else BC1
        F_MEAS_VS_BC7 = 4,    // ... measured against BC7 HQ pixels (needs +1 dB)
        F_AVATAR = 8,
        F_CONST_FULL = 16,    // one colour (const_rgba) at full_w x full_h
        F_ALPHA_UNUSED = 32,  // 4 channels, alpha 255 everywhere at full size
    };
    struct Rec
    {
        uint8_t  id[16] = {};                         // texture UUID
        uint16_t psnr = 0, smooth_psnr = 0, ref_psnr = 0;   // dB x 100
        uint16_t smooth_frac = 0, bad_frac = 0;       // x 65535
        uint8_t  flags = 0, pad = 0;
        uint32_t const_rgba = 0;
        uint16_t full_w = 0, full_h = 0;
        uint32_t stamp = 0;                           // last use (LRU order, across sessions)
    };
    static constexpr size_t   kMaxEntries = 262144;   // ~11 MB file / ~20 MB in memory at the cap
    // Bump when clean_texenc.comp's encoders or error measures change: old measures go.
    static constexpr uint32_t kEncoderVersion = 1;

    ~LLCleanTexFacts();
    // Start reading `path` on a worker thread ("" = persistence off: memory only).
    void startLoad(const std::string& path);
    // Main thread, each texture pass: merge a finished load; start a periodic save.
    void poll(double now_s);
    // Shutdown: wait for workers, write the file if anything changed.
    void shutdown();
    const Rec* find(uint64_t key) const;
    // Find-or-insert (bounded); stamps it as used and marks the store changed.
    Rec& edit(uint64_t key, const uint8_t* id16);
    void touch(uint64_t key);
    size_t size() const { return mMap.size(); }
    bool loaded() const { return mMerged; }
    size_t loadedCount() const { return mLoadedCount; }
    const std::string& state() const { return mState; }

    static uint16_t qdb(float db) { return (uint16_t)std::min(65535.f, std::max(0.f, db * 100.f + 0.5f)); }
    static float    dqdb(uint16_t q) { return (float)q / 100.f; }
    static uint16_t qfr(float f) { return (uint16_t)std::min(65535.f, std::max(0.f, f * 65535.f + 0.5f)); }
    static float    dqfr(uint16_t q) { return (float)q / 65535.f; }

private:
    void evict();
    bool writeFile(const std::vector<Rec>& recs) const;   // any thread
    std::unordered_map<uint64_t, Rec> mMap;
    uint32_t mClock = 1;
    bool     mDirty = false;
    double   mNextSave = 0.0;
    std::string mPath;
    std::string mState = "off";
    bool     mMerged = false;
    size_t   mLoadedCount = 0;
    // worker load
    std::thread mLoadThread;
    std::atomic<bool> mLoadDone{false};
    std::unordered_map<uint64_t, Rec> mLoadMap;   // built on the worker (no main-thread rehash of 262k)
    uint32_t mLoadMaxStamp = 0;
    std::string mLoadState;
    // worker save
    std::thread mSaveThread;
    std::atomic<bool> mSaveBusy{false};
};

#endif
