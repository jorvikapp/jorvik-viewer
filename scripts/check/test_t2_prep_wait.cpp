// Fixture for indra/newview/llgputexprepwait.h (check: t2-prep-wait). A tier-2 (GPU-ready
// cache) chain that waits for prep room must become "overdue" after the fallback time so the
// renderer stops vouching for it and LL decodes the texture; the ledger stays bounded.
#include "llgputexprepwait.h"

#include <cstdio>
#include <cstdlib>

static int sFailures = 0;
static void require(bool ok, const char* what)
{
    if (!ok) { std::printf("FAIL: %s\n", what); ++sFailures; }
}

int main()
{
    constexpr double kLimit = 5.0;
    {
        LLGpuTexPrepWait w;
        require(!w.overdue(1, 0.0, kLimit) && w.age(1, 0.0) == 0.0, "an unknown key is not waiting");
        // Noted every pass (60 Hz) from t = 100: overdue only once the limit has passed.
        double t = 100.0;
        for (; t < 104.9; t += 1.0 / 60.0) { w.note(1, t); require(!w.overdue(1, t, kLimit), "not overdue before the limit"); }
        for (; t < 105.2; t += 1.0 / 60.0) w.note(1, t);
        require(w.overdue(1, t, kLimit), "overdue after the limit");
        require(w.age(1, t) >= kLimit && w.age(1, t) < kLimit + 0.5, "age is measured from the first wait");
        require(w.takeFallback(1) && !w.takeFallback(1), "the fallback counts once per wait");
        // Held overdue while re-noted (the texture waits for its decode).
        for (double u = t; u < t + 20.0; u += 1.0) { w.note(1, u); require(w.overdue(1, u, kLimit), "held overdue while noted"); }
        // Queued: the wait ends.
        w.clear(1);
        require(!w.overdue(1, t + 20.0, kLimit) && w.size() == 0, "clear ends the wait");
    }
    {
        // A key no longer noted lapses (the texture left the path), and a new wait starts fresh.
        LLGpuTexPrepWait w;
        w.note(7, 0.0); w.note(7, 6.0);
        require(w.overdue(7, 6.0, kLimit), "overdue at 6 s");
        require(!w.overdue(7, 6.0 + LLGpuTexPrepWait::kStaleSec + 0.1, kLimit), "lapsed after kStaleSec unnoted");
        w.note(7, 30.0);
        require(w.age(7, 30.0) == 0.0 && !w.overdue(7, 34.0, kLimit), "a lapsed key starts a new wait");
        require(w.takeFallback(7), "a new wait may fall back again");
        require(w.prune(100.0) == 0.0 && w.size() == 0, "prune drops lapsed keys");
    }
    {
        // The oldest live wait and the overdue count (the log line).
        LLGpuTexPrepWait w;
        w.note(1, 10.0); w.note(2, 12.0); w.note(3, 19.0);
        w.note(1, 20.0); w.note(2, 20.0); w.note(3, 20.0);
        require(w.prune(20.0) == 10.0, "oldest wait");
        require(w.countOverdue(20.0, kLimit) == 2, "two waits over the limit");
        require(!w.overdue(1, 20.0, 0.0), "a zero limit never falls back");
    }
    {
        // Bounded: a full ledger of live waits refuses new keys; lapsed keys make room.
        LLGpuTexPrepWait w;
        for (uint64_t k = 0; k < LLGpuTexPrepWait::kCapacity; ++k) require(w.note(k + 1, 0.0), "fill");
        require(!w.note(999999, 1.0) && w.size() == LLGpuTexPrepWait::kCapacity, "capacity holds");
        require(w.note(999999, 0.0 + LLGpuTexPrepWait::kStaleSec + 1.0), "lapsed keys are pruned for a new one");
        require(w.size() == 1, "the stale keys went");
    }
    if (sFailures) return 1;
    std::printf("t2 prep wait: overdue after the limit, held while noted, cleared on queue, lapses unnoted, bounded\n");
    return 0;
}
