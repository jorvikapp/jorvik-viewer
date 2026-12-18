/**
 * @file slinventoryoutcome.h
 * @brief Decisions about inventory write outcomes: what a failed AIS answer
 *        proves, what a wear step does next, how long a receipt may wait.
 *
 * Dependency-free on purpose (only <cstdint>): scripts/check/checks/
 * inventory_outcome.py compiles this header into a standalone test.
 *
 * Safety contract (owner rule, inventory safety):
 *  - A write is resent automatically ONLY when the answer proves it was never
 *    submitted (SLAISOutcome::NotSent), and only a bounded number of times.
 *  - A write whose answer cannot prove the server state (Unknown) is never
 *    resent. It is settled only by reading the server state afterwards; when
 *    the read shows the goal was not reached it is reported, never retried.
 *  - A refusal that happens before anything was sent is not "uncertain".
 */
#ifndef SL_INVENTORY_OUTCOME_H
#define SL_INVENTORY_OUTCOME_H

#include <cstdint>

// What the answer to one AIS command proves.
enum class SLAISOutcome : std::uint8_t
{
    Applied,    // 2xx
    NotSent,    // local proof the request never left the viewer
    Refused,    // the server answered 4xx: it did not apply the write
    TargetGone, // 404/410 on a removal or item read: the target does not exist
    Unknown     // timeout, connection loss, 5xx, malformed reply: may or may not have applied
};

inline const char* sl_ais_outcome_name(SLAISOutcome outcome)
{
    switch (outcome)
    {
    case SLAISOutcome::Applied: return "applied";
    case SLAISOutcome::NotSent: return "not-sent";
    case SLAISOutcome::Refused: return "refused-by-server";
    case SLAISOutcome::TargetGone: return "target-already-gone";
    case SLAISOutcome::Unknown: return "unknown";
    }
    return "unknown";
}

// ok: the request succeeded. http_answer: http_code is a real HTTP status
// (100-999). not_submitted: positive local proof the request was never handed
// to the transport. may_have_been_sent: the transport may have sent bytes.
// target_existence: a 404/410 answer means the target does not exist (remove
// item / category, fetch item), which is the goal of a removal.
inline SLAISOutcome sl_classify_ais_result(bool ok, bool http_answer, int http_code,
                                           bool not_submitted, bool may_have_been_sent, bool target_existence)
{
    if (ok) return SLAISOutcome::Applied;
    if (not_submitted && !may_have_been_sent) return SLAISOutcome::NotSent;
    if (http_answer && http_code >= 400 && http_code <= 499)
    {
        // 408 Request Timeout and 499 (client closed, proxies) do not prove the
        // backend did nothing.
        if (http_code == 408 || http_code == 499) return SLAISOutcome::Unknown;
        if (target_existence && (http_code == 404 || http_code == 410)) return SLAISOutcome::TargetGone;
        return SLAISOutcome::Refused;
    }
    return SLAISOutcome::Unknown;
}

// One step of wearing an item.
enum class SLWearStep : std::uint8_t { Copy, Remove, Link };

// What a wear step does after its callback reported failure (null id).
enum class SLWearNext : std::uint8_t
{
    Advance,  // the goal state is already true; continue with the next step
    Resend,   // proven never sent; send again (bounded)
    Verify,   // read the outfit (COF) from the server, then decide with sl_wear_after_read
    NotDone,  // the step did not happen; report it, skip this item, never resend
    Uncertain // cannot be proven either way; report it, skip this item, never resend
};

inline const char* sl_wear_next_name(SLWearNext next)
{
    switch (next)
    {
    case SLWearNext::Advance: return "advance";
    case SLWearNext::Resend: return "resend";
    case SLWearNext::Verify: return "verify";
    case SLWearNext::NotDone: return "not-done";
    case SLWearNext::Uncertain: return "uncertain";
    }
    return "uncertain";
}

constexpr unsigned SL_WEAR_MAX_RESENDS = 3;

// After a step's callback reported failure (null id). resends: how many
// proven-not-sent resends this step already had.
inline SLWearNext sl_wear_after_failure(SLWearStep step, SLAISOutcome outcome, unsigned resends)
{
    switch (step)
    {
    case SLWearStep::Remove:
        // Removing a COF link: 404/410 means it is already gone. Everything
        // else, even "never sent", is read first: an immediate removal already
        // dropped the link from the local model, so only the server can say.
        if (outcome == SLAISOutcome::TargetGone) return SLWearNext::Advance;
        return SLWearNext::Verify;
    case SLWearStep::Link:
        // Even a refusal is checked against the server outfit: another
        // operation may already have linked the same item.
        return SLWearNext::Verify;
    case SLWearStep::Copy:
        // A library copy is not cheaply verifiable; resend only if never sent.
        if (outcome == SLAISOutcome::NotSent)
            return resends < SL_WEAR_MAX_RESENDS ? SLWearNext::Resend : SLWearNext::NotDone;
        return outcome == SLAISOutcome::Refused ? SLWearNext::NotDone : SLWearNext::Uncertain;
    }
    return SLWearNext::Uncertain;
}

// After the server state was read (Remove: the link itself; Link: the outfit).
// outcome: what the failed write's answer proved. present: the server holds the
// step's target (Remove: the link to remove; Link: a link to the worn item).
inline SLWearNext sl_wear_after_read(SLWearStep step, SLAISOutcome outcome, bool read_ok, bool present,
                                     unsigned resends)
{
    const bool never_sent = outcome == SLAISOutcome::NotSent;
    if (step == SLWearStep::Copy) return SLWearNext::Uncertain;
    // Without a read only "never sent" is still proven (nothing changed).
    if (!read_ok) return never_sent ? SLWearNext::NotDone : SLWearNext::Uncertain;
    const bool goal = step == SLWearStep::Remove ? !present : present;
    if (goal) return SLWearNext::Advance;
    // The goal is not reached. Only a write that provably never left the
    // viewer is sent again (bounded). A server refusal proves it did nothing.
    // Anything else (timeout, 5xx, connection loss) may still land after the
    // read: it stays unconfirmed, never repeated.
    if (never_sent) return resends < SL_WEAR_MAX_RESENDS ? SLWearNext::Resend : SLWearNext::NotDone;
    if (outcome == SLAISOutcome::Refused) return SLWearNext::NotDone;
    return SLWearNext::Uncertain;
}

// A source that sent a write and waits for its receipt. elapsed: seconds since
// the write was admitted. owner_holds_work: the queue that runs the write (AIS
// pool, copy pacer) still holds queued or active work, so the receipt can still
// come. Slow is not uncertain: only a receipt that can no longer arrive is.
enum class SLReceiptWait : std::uint8_t { Keep, Uncertain };

constexpr double SL_RECEIPT_GRACE_SECONDS = 240.0;  // > AIS HTTP timeout (180 s)
constexpr double SL_RECEIPT_HELD_SECONDS = 1800.0;  // queue still owns the write

inline SLReceiptWait sl_receipt_wait(double elapsed, bool owner_holds_work)
{
    if (elapsed < SL_RECEIPT_GRACE_SECONDS) return SLReceiptWait::Keep;
    if (owner_holds_work && elapsed < SL_RECEIPT_HELD_SECONDS) return SLReceiptWait::Keep;
    return SLReceiptWait::Uncertain;
}

// Capability state of the agent's region for AIS.
enum class SLCapState : std::uint8_t { Ready, Pending, Missing };

inline SLCapState sl_ais_cap_state(bool has_region, bool disconnected, bool cap_present,
                                   bool caps_received, bool caps_error)
{
    if (!has_region || disconnected) return SLCapState::Missing;
    if (cap_present) return SLCapState::Ready;
    // Seed capabilities still on their way (right after a teleport or region
    // change): the command waits for them instead of being refused.
    if (!caps_received && !caps_error) return SLCapState::Pending;
    return SLCapState::Missing;
}

#endif // SL_INVENTORY_OUTCOME_H
