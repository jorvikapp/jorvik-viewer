// Fixture for indra/newview/lltexfastlane.h (the texture residency fast lane's bounded changed set).
#include "lltexfastlane.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

static void require(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

static bool approx(double a, double b) { return std::fabs(a - b) < 1e-9; }

int main()
{
    using L = LLTexFastLane;
    std::vector<L::Entry> out;
    // Dedupe: a key is pending once; taking it lets it be offered again.
    {
        L q;
        require(q.offer(7, 0), "first offer accepted");
        require(!q.offer(7, 0), "same key again: deduped");
        require(!q.offer(7, 0, true), "retry of a pending key: deduped");
        require(q.size() == 1 && q.pending(7), "one pending");
        require(q.take(10, 16, out) == 1 && out[0].key == 7, "taken");
        require(!q.pending(7) && q.size() == 0, "no longer pending");
        require(q.offer(7, 0), "offered again after take");
        const L::Counters c = q.takeCounters();
        require(c.offered == 2 && c.deduped == 2 && c.taken == 1 && c.overflow == 0, "counters");
        const L::Counters z = q.takeCounters();
        require(z.offered == 0 && z.deduped == 0 && z.taken == 0, "counters reset by takeCounters");
    }
    // Cap: edges fill kCap, the next one overflows (counted); retries stop at half.
    {
        L q;
        for (uint64_t k = 1; k <= L::kCap / 2; ++k) require(q.offer(k, 0, true), "retries up to half");
        require(!q.offer(100000, 0, true), "retry past half refused");
        for (uint64_t k = L::kCap / 2 + 1; k <= L::kCap; ++k) require(q.offer(k, 0), "edges fill the rest");
        require(q.size() == L::kCap && q.full(), "full");
        require(!q.offer(200000, 0), "edge past the cap refused");
        require(!q.offer(200001, 0), "another refused");
        require(!q.pending(200000), "a refused key is not pending");
        q.noteOverflow(3);   // (a caller counting refused edges without offering them)
        const L::Counters c = q.takeCounters();
        require(c.overflow == 5 && c.retry_overflow == 1 && c.offered == L::kCap, "overflow counts");
        // per-call max: only `max` leave, in offer order; room comes back
        require(q.take(5, 3, out) == 3 && out[0].key == 1 && out[1].key == 2 && out[2].key == 3, "max per take, oldest first");
        require(q.size() == L::kCap - 3 && !q.full(), "the rest stay");
        require(q.offer(200000, 0), "room after a take");
    }
    // Due passes: only due entries leave; the others keep their order (incl. pass wrap).
    {
        L q;
        q.offer(1, 130);   // parked until pass 130
        q.offer(2, 0);
        q.offer(3, 101);
        q.offer(4, 100);
        require(q.take(100, 16, out) == 2 && out[0].key == 2 && out[1].key == 4, "due at 100: 2 and 4");
        require(q.take(101, 16, out) == 1 && out[0].key == 3, "due at 101: 3");
        require(q.take(129, 16, out) == 0, "nothing due at 129");
        require(q.take(130, 16, out) == 1 && out[0].key == 1, "the park ends at 130");
        L w;
        w.offer(9, 0xFFFFFFF0u + 20u);   // wraps to 4
        require(w.take(0xFFFFFFF8u, 16, out) == 0, "not due before the wrap");
        require(w.take(5u, 16, out) == 1, "due after the wrap");
    }
    // Latency histogram: median is the bucket bound, max exact, empty is 0.
    {
        LLTexLatencyHist h;
        require(h.count() == 0 && h.medianSec() == 0.0, "empty");
        h.add(0.01); h.add(0.03); h.add(0.04); h.add(2.5); h.add(70.0);
        require(h.count() == 5, "count");
        require(approx(h.medianSec(), 0.05), "median in the 0.05 bucket");
        require(approx(h.maxSec(), 70.0), "max exact");
        LLTexLatencyHist g;
        g.add(100.0); g.add(200.0);
        require(approx(g.medianSec(), 60.0), "open bucket reports the last finite bound");
        g.add(-1.0);
        require(g.count() == 3, "negative counted as instant");
        h.reset();
        require(h.count() == 0 && h.maxSec() == 0.0, "reset");
    }
    std::printf("tex fast lane: ok\n");
    return 0;
}
