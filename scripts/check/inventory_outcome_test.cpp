// Standalone test for indra/newview/slinventoryoutcome.h (inventory-outcome check).
#include "slinventoryoutcome.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

static int failures = 0;

#define EXPECT(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
    using O = SLAISOutcome;
    using N = SLWearNext;
    using S = SLWearStep;

    // --- classification of one AIS answer
    EXPECT(sl_classify_ais_result(true, true, 200, false, true, false) == O::Applied);
    // Local proof of no submission wins, even with a synthetic 503.
    EXPECT(sl_classify_ais_result(false, true, 503, true, false, false) == O::NotSent);
    // ...but never when the transport may have sent bytes.
    EXPECT(sl_classify_ais_result(false, true, 503, true, true, false) == O::Unknown);
    EXPECT(sl_classify_ais_result(false, false, 0, true, true, true) == O::Unknown);
    // Server refusals.
    EXPECT(sl_classify_ais_result(false, true, 400, false, true, false) == O::Refused);
    EXPECT(sl_classify_ais_result(false, true, 403, false, true, true) == O::Refused);
    EXPECT(sl_classify_ais_result(false, true, 404, false, true, false) == O::Refused);
    EXPECT(sl_classify_ais_result(false, true, 410, false, true, true) == O::TargetGone);
    EXPECT(sl_classify_ais_result(false, true, 404, false, true, true) == O::TargetGone);
    // Ambiguous 4xx and every 5xx stay unknown.
    EXPECT(sl_classify_ais_result(false, true, 408, false, true, true) == O::Unknown);
    EXPECT(sl_classify_ais_result(false, true, 499, false, true, false) == O::Unknown);
    EXPECT(sl_classify_ais_result(false, true, 500, false, true, false) == O::Unknown);
    EXPECT(sl_classify_ais_result(false, true, 503, false, true, false) == O::Unknown);
    EXPECT(sl_classify_ais_result(false, true, 502, false, false, true) == O::Unknown);
    // Transport error without proof is unknown, with or without the marker.
    EXPECT(sl_classify_ais_result(false, false, 7, false, false, false) == O::Unknown);
    EXPECT(sl_classify_ais_result(false, false, 28, false, true, false) == O::Unknown);

    // --- wear step after a failed receipt
    // A failed step is never resent directly, except a library copy that
    // provably never left the viewer (bounded).
    for (S step : {S::Remove, S::Link})
        for (O outcome : {O::Applied, O::NotSent, O::Refused, O::TargetGone, O::Unknown})
            for (unsigned resends = 0; resends < 5; ++resends)
                EXPECT(sl_wear_after_failure(step, outcome, resends) != N::Resend);
    EXPECT(sl_wear_after_failure(S::Copy, O::NotSent, 0) == N::Resend);
    EXPECT(sl_wear_after_failure(S::Copy, O::NotSent, SL_WEAR_MAX_RESENDS) == N::NotDone);
    for (O outcome : {O::Applied, O::Refused, O::TargetGone, O::Unknown})
        EXPECT(sl_wear_after_failure(S::Copy, outcome, 0) != N::Resend);
    EXPECT(sl_wear_after_failure(S::Remove, O::TargetGone, 0) == N::Advance);
    EXPECT(sl_wear_after_failure(S::Remove, O::NotSent, 0) == N::Verify);
    EXPECT(sl_wear_after_failure(S::Remove, O::Unknown, 0) == N::Verify);
    EXPECT(sl_wear_after_failure(S::Remove, O::Refused, 0) == N::Verify);
    EXPECT(sl_wear_after_failure(S::Link, O::NotSent, 0) == N::Verify);
    EXPECT(sl_wear_after_failure(S::Link, O::Unknown, 0) == N::Verify);
    EXPECT(sl_wear_after_failure(S::Link, O::Refused, 0) == N::Verify);
    // A link is never "done" without reading it.
    EXPECT(sl_wear_after_failure(S::Link, O::TargetGone, 0) == N::Verify);
    EXPECT(sl_wear_after_failure(S::Copy, O::Unknown, 0) == N::Uncertain);
    EXPECT(sl_wear_after_failure(S::Copy, O::Refused, 0) == N::NotDone);

    // --- after reading the server state
    // Goal reached: advance, whatever the write's answer was.
    for (O outcome : {O::NotSent, O::Refused, O::Unknown})
    {
        EXPECT(sl_wear_after_read(S::Remove, outcome, true, false, 0) == N::Advance);
        EXPECT(sl_wear_after_read(S::Link, outcome, true, true, 0) == N::Advance);
    }
    // Goal not reached: only a never-sent write is sent again, bounded.
    EXPECT(sl_wear_after_read(S::Remove, O::NotSent, true, true, 0) == N::Resend);
    EXPECT(sl_wear_after_read(S::Link, O::NotSent, true, false, 0) == N::Resend);
    EXPECT(sl_wear_after_read(S::Link, O::NotSent, true, false, SL_WEAR_MAX_RESENDS) == N::NotDone);
    EXPECT(sl_wear_after_read(S::Remove, O::NotSent, true, true, SL_WEAR_MAX_RESENDS) == N::NotDone);
    // A server refusal proves nothing changed; an unknown answer may still land later.
    EXPECT(sl_wear_after_read(S::Remove, O::Refused, true, true, 0) == N::NotDone);
    EXPECT(sl_wear_after_read(S::Link, O::Refused, true, false, 0) == N::NotDone);
    EXPECT(sl_wear_after_read(S::Remove, O::Unknown, true, true, 0) == N::Uncertain);
    EXPECT(sl_wear_after_read(S::Link, O::Unknown, true, false, 0) == N::Uncertain);
    EXPECT(sl_wear_after_read(S::Link, O::Applied, true, false, 0) == N::Uncertain);
    for (O outcome : {O::Applied, O::Refused, O::TargetGone, O::Unknown})
    {
        // Nothing that may have reached the server is resent after any read.
        for (S step : {S::Copy, S::Remove, S::Link})
            for (bool ok : {false, true})
                for (bool present : {false, true})
                    for (unsigned resends = 0; resends < 5; ++resends)
                    {
                        EXPECT(sl_wear_after_read(step, outcome, ok, present, resends) != N::Resend);
                        EXPECT(sl_wear_after_read(step, outcome, ok, present, resends) != N::Verify);
                    }
    }
    // A failed read proves nothing about a sent write.
    EXPECT(sl_wear_after_read(S::Link, O::Unknown, false, true, 0) == N::Uncertain);
    EXPECT(sl_wear_after_read(S::Remove, O::Refused, false, false, 0) == N::Uncertain);
    // ...but a never-sent write changed nothing.
    EXPECT(sl_wear_after_read(S::Link, O::NotSent, false, false, 0) == N::NotDone);
    EXPECT(sl_wear_after_read(S::Copy, O::Unknown, true, true, 0) == N::Uncertain);

    // --- target existence classification for item reads
    EXPECT(sl_classify_ais_result(false, true, 404, false, true, true) == O::TargetGone);

    // --- receipt waiting: slow is not uncertain
    EXPECT(sl_receipt_wait(30.0, false) == SLReceiptWait::Keep);
    EXPECT(sl_receipt_wait(200.0, false) == SLReceiptWait::Keep);
    EXPECT(sl_receipt_wait(SL_RECEIPT_GRACE_SECONDS + 1.0, false) == SLReceiptWait::Uncertain);
    EXPECT(sl_receipt_wait(SL_RECEIPT_GRACE_SECONDS + 1.0, true) == SLReceiptWait::Keep);
    EXPECT(sl_receipt_wait(SL_RECEIPT_HELD_SECONDS + 1.0, true) == SLReceiptWait::Uncertain);

    // --- capability state
    EXPECT(sl_ais_cap_state(true, false, true, true, false) == SLCapState::Ready);
    EXPECT(sl_ais_cap_state(true, false, false, false, false) == SLCapState::Pending);
    EXPECT(sl_ais_cap_state(true, false, false, true, false) == SLCapState::Missing);
    EXPECT(sl_ais_cap_state(true, false, false, false, true) == SLCapState::Missing);
    EXPECT(sl_ais_cap_state(false, false, false, false, false) == SLCapState::Missing);
    EXPECT(sl_ais_cap_state(true, true, true, true, false) == SLCapState::Missing);

    if (failures)
    {
        std::printf("%d failures\n", failures);
        return EXIT_FAILURE;
    }
    std::printf("inventory outcome decisions: all cases pass\n");
    return EXIT_SUCCESS;
}
