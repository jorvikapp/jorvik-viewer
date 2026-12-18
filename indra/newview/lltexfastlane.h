/**
 * @file lltexfastlane.h
 * @brief Texture residency FAST LANE: the bounded set of rows to evaluate ahead of the lap.
 *
 * The residency scan (llcleanrenderervk.cpp) visits every live texture row once per lap under
 * a time slice; at a busy region a lap is seconds long, so a texture whose demand rose (the
 * camera came closer) or that just came on screen waited up to a full lap before its sharper
 * image was asked for. The renderer offers those rows here from the edge (the per-slot demand /
 * on-screen rebuild, a parked on-screen upgrade whose wait ended, an upgrade that published
 * short of its target) and each pass takes a few due rows to run through the lap's own per-row
 * evaluation.
 *
 * LLTexFastLane: deduplicated (a key is pending at most once), FIXED CAPACITY (kCap pending
 * keys; an offer past it is refused and counted -- the lap still reaches that row), each entry
 * due at a texture pass (0 = now). Retry offers (parks, publishes) may use only half the
 * capacity, so they never crowd out the edges. take() hands out due entries oldest first, at
 * most `max` per call.
 *
 * LLTexLatencyHist: fixed log-spaced buckets of "became wanted -> upgrade started" seconds for
 * the once-a-minute summary (median = the bucket's upper bound, max exact).
 *
 * Bounded and pure (no viewer dependencies): the scripts/check fixture test_tex_fast_lane.cpp
 * covers it.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLTEXFASTLANE_H
#define LL_LLTEXFASTLANE_H

#include <cstddef>
#include <cstdint>
#include <unordered_set>
#include <vector>

class LLTexFastLane
{
public:
    static constexpr size_t kCap = 2048;   // pending keys (edges); retries may fill half of it

    struct Entry { uint64_t key; uint32_t due; };
    // Running counters since the last takeCounters().
    struct Counters
    {
        uint64_t offered = 0;     // accepted offers (new pending keys)
        uint64_t deduped = 0;     // offers for a key already pending
        uint64_t overflow = 0;    // edge offers refused: queue full (the lap handles the row)
        uint64_t retry_overflow = 0;   // retry offers refused past half the capacity
        uint64_t taken = 0;       // entries handed to the evaluation
    };

    LLTexFastLane() { mKeys.reserve(kCap); mPending.reserve(kCap); }

    // Offer `key` due at texture pass `due` (0 or a past pass = due now). retry: a re-arm (a
    // park ended, a publish short of target), allowed only while the queue is under half full.
    // Returns true when the key is now pending because of this call.
    bool offer(uint64_t key, uint32_t due, bool retry = false)
    {
        if (mKeys.count(key)) { ++mCounters.deduped; return false; }
        if (mPending.size() >= (retry ? kCap / 2 : kCap))
        {
            if (retry) ++mCounters.retry_overflow; else ++mCounters.overflow;
            return false;
        }
        mKeys.insert(key);
        mPending.push_back({key, due});
        ++mCounters.offered;
        return true;
    }

    // Move up to `max` entries due at `pass` into `out` (cleared first), oldest offer first; the
    // others keep their order. Taken keys are no longer pending (they may be offered again).
    size_t take(uint32_t pass, size_t max, std::vector<Entry>& out)
    {
        out.clear();
        size_t w = 0;
        for (size_t i = 0; i < mPending.size(); ++i)
        {
            const Entry e = mPending[i];
            if (out.size() < max && (int32_t)(e.due - pass) <= 0)
            {
                out.push_back(e);
                mKeys.erase(e.key);
            }
            else mPending[w++] = e;
        }
        mPending.resize(w);
        mCounters.taken += out.size();
        return out.size();
    }

    bool pending(uint64_t key) const { return mKeys.count(key) != 0; }
    size_t size() const { return mPending.size(); }
    // Full for edge offers: a caller with many more edges may count them with noteOverflow()
    // instead of paying offer()'s dedupe lookup for each.
    bool full() const { return mPending.size() >= kCap; }
    void noteOverflow(uint64_t n = 1) { mCounters.overflow += n; }
    void clear() { mPending.clear(); mKeys.clear(); }
    Counters takeCounters() { const Counters c = mCounters; mCounters = Counters{}; return c; }

private:
    std::vector<Entry> mPending;            // offer order; <= kCap
    std::unordered_set<uint64_t> mKeys;     // the keys in mPending
    Counters mCounters;
};

class LLTexLatencyHist
{
public:
    static constexpr int kBuckets = 14;
    // Upper bounds (s); the last bucket is everything above the previous bound.
    static constexpr double kBound[kBuckets] = {0.02, 0.05, 0.1, 0.2, 0.35, 0.5, 1.0, 2.0, 3.0, 5.0,
                                                10.0, 30.0, 60.0, 1.0e30};

    void add(double sec)
    {
        if (!(sec >= 0.0)) sec = 0.0;   // (NaN / clock step: counted as instant)
        int b = 0;
        while (b < kBuckets - 1 && sec > kBound[b]) ++b;
        ++mN[b];
        ++mCount;
        if (sec > mMax) mMax = sec;
    }
    uint64_t count() const { return mCount; }
    double maxSec() const { return mMax; }
    // The upper bound of the bucket holding the median sample (the largest finite bound for
    // the open bucket: reported as "> that"); 0 when empty.
    double medianSec() const
    {
        if (!mCount) return 0.0;
        const uint64_t half = (mCount + 1) / 2;
        uint64_t acc = 0;
        for (int b = 0; b < kBuckets; ++b)
        {
            acc += mN[b];
            if (acc >= half) return b < kBuckets - 1 ? kBound[b] : kBound[kBuckets - 2];
        }
        return kBound[kBuckets - 2];
    }
    void reset() { *this = LLTexLatencyHist{}; }

private:
    uint64_t mN[kBuckets] = {};
    uint64_t mCount = 0;
    double mMax = 0.0;
};

#endif // LL_LLTEXFASTLANE_H
