#pragma once

#include "llvkmediadirect.h"
#include "llvktextureprep.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <memory>

class LLVKCpuLease;
class VkDeviceContext;

// Context-owned CPU-only preparation service shared by the world renderer and UI.
// Ticket state and all limits are fixed; callers retain a ticket until its submitted
// upload has retired. The service owns the main-thread CPU lease after acceptance.
class LLVKTexturePrepService
{
public:
    // Slots [0, kSharedSlots): pixel / UI / direct-stage jobs, in the priority ranges below.
    // Slots [kSharedSlots, kTicketCount): the COPY LANE (see kCopySlots).
    static constexpr uint32_t kSharedSlots = 128;
    static constexpr uint32_t kCopySlots = 32;
    static constexpr uint32_t kTicketCount = kSharedSlots + kCopySlots;
    static constexpr uint32_t kPriorityReserve = 8;
    static constexpr uint32_t kVisibleReserve = 24;
    static constexpr uint64_t kInputLimit = 192ull << 20;
    static constexpr uint64_t kPriorityInputReserve = 128ull << 20;
    static constexpr uint64_t kVisibleInputReserve = 32ull << 20;
    static constexpr uint64_t kStageLimit = 256ull << 20;
    static constexpr uint64_t kPriorityStageReserve = 128ull << 20;
    static constexpr uint64_t kVisibleStageReserve = 64ull << 20;
    static constexpr uint64_t kScratchLimit = 192ull << 20;
    static constexpr uint64_t kPriorityScratchReserve = 128ull << 20;
    static constexpr uint64_t kVisibleScratchReserve = 32ull << 20;
    // COPY LANE (warm-login plan, replaces the copy-chain shares of the shared lanes): world
    // GPU-ready cache chains (RecipeKind::CopyCompressed: already block-compressed, recorded the
    // frame they are ready, released ~3 frames later) have their own kCopySlots slots, their own
    // stage and input ledgers and their own fresh-stage budget. Pixel jobs waiting for the GPU
    // encoder hold their stage while Ready (2026-12-15 login: ~85 parked a frame, the stage
    // ledger at its ceiling, self / HUD pixel jobs up to 256 MiB) -- with shares of the same
    // ledgers a cache hit still waited behind them ("chain left waiting for prep room" 28,285 in
    // the first minute). Now nothing a pixel job holds closes the copy lane, and the reverse.
    // Priorities inside it: the last kCopyPriorityReserve slots are self / HUD's, the
    // kCopyVisibleReserve before them visible's (each borrows lower ranges); byte ceilings
    // (cumulative on the copy ledgers) Background kCopyBackgroundCeiling, Visible
    // kCopyVisibleCeiling, self / HUD kCopyStageLimit. Fixed bytes: kCopyStageLimit of staging on
    // top of kStageLimit (kPhysicalStageLimit), kCopyInputLimit of retained chain bytes.
    static constexpr uint32_t kCopyPriorityReserve = 4;
    static constexpr uint32_t kCopyVisibleReserve = 12;
    static constexpr uint64_t kCopyStageLimit = 96ull << 20;
    static constexpr uint64_t kCopyInputLimit = 96ull << 20;
    static constexpr uint64_t kCopyBackgroundCeiling = 48ull << 20;
    static constexpr uint64_t kCopyVisibleCeiling = 80ull << 20;
    static constexpr uint64_t kPhysicalStageLimit = kStageLimit + kCopyStageLimit;
    // FRESH STAGING PER FRAME (2026-11-08 micro-stutters: vk_texResUp / vk_texStagePrepare
    // 7-29 ms): a submit that no cached stage fits allocates and maps a new host-visible
    // buffer on the main thread (~0.5-1 ms each, "main-stage-allocation-cpu-ns"), and a
    // residency pass admitting a batch paid them all in one frame. At most this many fresh
    // stages per frame (beginFrame), the first one always; the others defer to the next
    // frame (cached stages are still reused without limit).
    static constexpr uint32_t kFreshStagesPerFrame = 2;
    static constexpr uint64_t kFreshStageBytesPerFrame = 16ull << 20;
    // Direct stages (live media, see leaseDirectStages): buffers per ring and the byte cap of
    // all rings. Their bytes are part of the physical kStageLimit ledger.
    static constexpr uint32_t kDirectRingEntries = llvkmediadirect::kRingEntries;
    static constexpr uint64_t kDirectStageLimit = llvkmediadirect::kBudgetBytes;

    struct Ticket
    {
        uint32_t generation = 0;
        uint16_t slot = 0xffffu;
        uint16_t reserved = 0;
        bool valid() const noexcept { return slot < kTicketCount && generation != 0; }
    };

    enum class State : uint8_t
    {
        Invalid, Queued, Running, Ready, Recorded, Quarantined, Submitted, Failed, Cancelled
    };

    enum class FailureReason : uint8_t
    {
        None, UiInputRejected, PixelInputRejected, CompressedInputRejected,
        OutputLayoutRejected, Exception
    };

    enum class ClientDomain : uint8_t { World, Ui };

    struct ResultView
    {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0, byteCount = 0;
        LLVKTexturePrep::OutputLayout layout{};
        uint64_t key = 0, serial = 0;
        uint32_t generation = 0;
    };

    struct Usage
    {
        // stageBytes is the active-ticket charge used by admission callers. Retired cached
        // VkBuffers remain in the service's physical 256 MiB ledger but are reclaimable.
        uint64_t inputBytes = 0, stageBytes = 0, scratchBytes = 0;
        uint64_t copyStageBytes = 0, copyInputBytes = 0;   // the copy lane's own ledgers (not in the above)
        uint32_t liveTickets = 0, running = 0;
        // Leased direct-stage rings: in the physical ledger, not in stageBytes (they never
        // count against a ticket admission lane).
        uint64_t directStageBytes = 0;
        uint32_t directEntries = 0;
    };

    // A ring of direct stages leased to one live media texture. Each entry is a ticket slot
    // without a worker job; entries[] are registered and retired like prepared tickets.
    struct DirectLease
    {
        Ticket entries[kDirectRingEntries]{};
        uint64_t entryBytes = 0;
        bool valid() const noexcept { return entryBytes != 0; }
    };

    struct DirectView
    {
        VkBuffer buffer = VK_NULL_HANDLE;
        uint8_t* data = nullptr; // persistently mapped, host-visible
        VkDeviceSize capacity = 0;
    };

    // Why submit() did not accept a job (Deferred / AlreadyQueued; IntervalStats::refusals,
    // the "texture-prep-service" line). Warm-login plan phase 1: the 187k refusals a minute
    // at login had no breakdown.
    enum class Refusal : uint8_t
    {
        Closed,         // admissions closed (teardown)
        AlreadyQueued,  // the same job is queued already
        NoSlot,         // no free ticket slot in the priority's range
        CopySlot,       // copy lane: no free slot in the priority's range
        CopyInput,      // copy lane: the priority's input ceiling is reached
        CopyStage,      // copy lane: the priority's stage ceiling is reached
        InputLane,      // the priority's input ledger is full
        StageLane,      // the priority's stage ledger is full
        ScratchLane,    // the priority's scratch ledger is full
        FreshStage,     // no cached stage fits and this frame's fresh-stage budget is spent
        PhysicalStage,  // the physical stage ledger is full (cached stages included)
        Allocation,     // the stage buffer / worker state could not be allocated
        Count
    };
    static const char* refusalName(Refusal r) noexcept;

    struct IntervalStats
    {
        uint64_t refusals[(size_t)Refusal::Count] = {};
        uint64_t completedJobs = 0;
        uint64_t workerReadyJobs = 0, workerFailedJobs = 0, workerCancelledJobs = 0;
        uint64_t uiWorkerFailedJobs = 0, worldWorkerFailedJobs = 0;
        uint64_t uiPreflightRejectedJobs = 0, worldPreflightRejectedJobs = 0;
        uint64_t workerUiRejects = 0, workerPixelRejects = 0, workerCompressedRejects = 0;
        uint64_t workerOutputRejects = 0, workerExceptions = 0;
        uint64_t workerQueueWaitNs = 0, workerElapsedNs = 0, workerThreadCpuNs = 0;
        uint64_t workerCpuSamples = 0, workerCpuUnavailable = 0, workerTimingUnavailable = 0;
        uint64_t sourceCaptureCalls = 0, privateCopyBytes = 0, privateCopyThreadCpuNs = 0;
        uint64_t privateCopyCpuSamples = 0, privateCopyCpuUnavailable = 0;
        uint64_t uiSourceCaptureCalls = 0, uiPrivateCopyBytes = 0, uiPrivateCopyThreadCpuNs = 0;
        uint64_t uiPrivateCopyCpuSamples = 0, uiPrivateCopyCpuUnavailable = 0;
        uint64_t worldSourceCaptureCalls = 0, worldPrivateCopyBytes = 0;
        uint64_t worldPrivateCopyThreadCpuNs = 0, worldPrivateCopyCpuSamples = 0;
        uint64_t worldPrivateCopyCpuUnavailable = 0;
        uint64_t stageAllocationCalls = 0, stageAllocationThreadCpuNs = 0;
        uint64_t stageReuseCalls = 0;
        uint64_t stageAllocationCpuUnavailable = 0;
        uint64_t stageAllocationDeferred = 0;   // submits left for the next frame's fresh-stage budget
    };

    explicit LLVKTexturePrepService(VkDeviceContext* context) noexcept;
    ~LLVKTexturePrepService();
    LLVKTexturePrepService(const LLVKTexturePrepService&) = delete;
    LLVKTexturePrepService& operator=(const LLVKTexturePrepService&) = delete;

    // Admission priority, not worker ordering: the worker queue is FIFO. Background
    // may use slots [0,96); Visible prefers [96,120) then borrows [0,96); SelfOrHud
    // prefers [120,128) then borrows world slots. Shared input/stage/scratch ledgers
    // have cumulative ceilings (MiB): Background 32/64/32, Visible 64/128/64,
    // SelfOrHud 192/256/192. Higher-priority work can still fill shared capacity;
    // reserves prevent lower-priority-first floods, without preemption or eviction.
    LLVKTexturePrep::QueueResult submit(uint64_t key,
        LLVKTexturePrep::SourceSnapshot&& source,
        const LLVKTexturePrep::Recipe& recipe,
        LLVKTexturePrep::Priority priority,
        LLVKCpuLease&& mainLease,
        Ticket& ticket,
        ClientDomain domain = ClientDomain::World);
    State poll(Ticket ticket) const noexcept;
    FailureReason failureReason(Ticket ticket) const noexcept;
    bool viewReady(Ticket ticket, ResultView& view) const noexcept;
    // True only when a recorded upload is unsubmitted/no longer referenced by any
    // command buffer, or its submit serial has passed a proven fence.
    bool gpuUseRetired(Ticket ticket) const noexcept;

    // cancel() prevents publication but keeps the source and main-thread lease until the
    // worker has stopped reading. release() drops resources only after worker completion
    // and any recorded GPU use has retired. The ticket's GPU buffer is borrowed by the
    // command buffer until the context reports the matching graphics-submit fence complete.
    // If completion is unknown, quarantineRecorded pins the stage and budget charge; it
    // is never treated as an ordinary retryable dropped command.
    bool cancel(Ticket ticket) noexcept;
    bool cancelKey(uint64_t key, uint64_t serial, uint32_t generation,
                   ClientDomain domain = ClientDomain::World) noexcept;
    bool noteRecordedForFrame(Ticket ticket) noexcept;
    bool markRecorded(Ticket ticket, uint64_t graphicsSubmitSerial) noexcept;
    // Unknown completion (device loss or failed idle/fence proof) pins the mapped stage
    // and its aggregate charge. Only a later explicit quiescence proof may drop it.
    void quarantineRecorded(Ticket ticket) noexcept;
    void dropRecorded(Ticket ticket) noexcept;
    void retireGpuUse(uint64_t completedRetirementValue) noexcept;
    bool release(Ticket ticket) noexcept;
    void reapCompleted() noexcept; // call on main even when the world renderer is absent
    // Once per presented frame (main thread): a new fresh-stage budget (kFreshStagesPerFrame).
    void beginFrame() noexcept;

    // DIRECT STAGES. A producer with new pixels about every frame (live media) leases a ring
    // of kDirectRingEntries persistently mapped stage buffers of entryBytes each instead of
    // one ticket per frame. The service stays the owner: the buffers are charged to the
    // physical stage ledger, capped by kDirectStageLimit, cached for reuse when returned and
    // destroyed by shutdown(). All-or-nothing; false leaves `lease` invalid (budget, no free
    // ticket slot, allocation failure, admissions closed) and the caller uses tickets.
    //
    // Per frame, on main: directStage() reports an entry Free only while no recorded or
    // submitted command buffer reads it; the caller then registers it with
    // LLVulkanContext::recordTexturePrepTicket() exactly like a prepared ticket, writes its
    // bytes and records the copy. The same submit-serial fence that retires a ticket's
    // stage makes the entry Free again; a dropped recording frees it at once; an unknown
    // completion pins it. No call waits.
    bool leaseDirectStages(uint64_t entryBytes, DirectLease& lease) noexcept;
    llvkmediadirect::Entry directStage(Ticket entry, DirectView& view) const noexcept;
    // Entries still read by the GPU are freed when their fence passes. Clears `lease`.
    void returnDirectStages(DirectLease& lease) noexcept;
    Usage usage() const noexcept;
    // Would submit() accept a job of this priority and size now: a free slot, room in the
    // priority's input / stage / scratch lanes and, when no cached stage fits, in this
    // frame's fresh-stage budget. Lets a caller leave work it would have to give back
    // where it is (e.g. a ready GPU-ready cache chain, or a source not captured yet) instead
    // of building and refusing it. copyChain: a world CopyCompressed job (the copy lane).
    bool wouldAdmit(LLVKTexturePrep::Priority priority, uint64_t inputBytes,
                    uint64_t outputBytes, uint64_t scratchBytes = 0, bool copyChain = false) const noexcept;
    // The stage ceiling of a shared-lane (pixel / UI) job of this priority -- for callers'
    // own pre-checks against Usage::stageBytes.
    static uint64_t stageLaneLimit(LLVKTexturePrep::Priority priority) noexcept;
    // CAPACITY EPOCH (event-driven admission): bumped whenever capacity frees (a slot freed, a
    // job's input released, a frame's fresh-stage budget renewed after it was used). A caller
    // refused at epoch E need not ask again before the epoch moves. Any thread; no lock.
    uint64_t capacityEpoch() const noexcept;
    // Main-thread interval consumption. Worker completions are harvested once by reap /
    // input release; source-capture measurements are reported once by the caller after
    // each capture attempt, including refusal. SourceSnapshot copy fields are not also
    // aggregated during submit. CPU fields use per-thread clocks and report unavailable.
    IntervalStats consumeIntervalStats() noexcept;
    void noteSourceCapture(ClientDomain domain, uint64_t privateCopyBytes,
                           uint64_t privateCopyThreadCpuNs, bool cpuValid) noexcept;
    // Close new admissions without releasing CPU leases, staging, or ticket state. The
    // context calls this as soon as teardown starts, before testing device/fence status.
    void stopAdmissions() noexcept;
    // Final destruction is valid only after the owning context has proven device idle
    // and is about to destroy this VkDeviceContext.
    void shutdown() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};
