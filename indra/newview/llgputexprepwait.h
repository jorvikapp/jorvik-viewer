/**
 * @file llgputexprepwait.h
 * @brief How long GPU-ready cache (tier 2) chains have waited for the texture prep service.
 *
 * A texture whose cached chain covers its demand tells LL the GPU will cover it, so LL does
 * not decode it any sharper. When the prep service has no room for the chain's copy, the
 * chain stays in the cache and the texture stays where it is -- and nothing else asks for
 * the sharper image (2026-12-15 log: 36-58 thousand refusals a minute, avatar textures blurry
 * for minutes). This ledger keeps, per texture key, when its chain first had to wait, so the
 * renderer can stop vouching for a chain that waited too long (LL's decode then makes the
 * image) and log the oldest wait.
 *
 * Bounded: at most kCapacity keys; a key not noted for kStaleSec is dropped (the texture left
 * the path: served, decoded, or no longer wanted). Pure (no viewer dependencies): the
 * scripts/check fixture test_t2_prep_wait.cpp covers it.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLGPUTEXPREPWAIT_H
#define LL_LLGPUTEXPREPWAIT_H

#include <cstdint>
#include <unordered_map>

class LLGpuTexPrepWait
{
public:
    static constexpr std::size_t kCapacity = 8192;
    // A key not noted (waiting, or held overdue) for this long has left the path.
    static constexpr double kStaleSec = 10.0;

    // A chain could not be queued this pass: its first wait starts now (kept if it already
    // waits). Returns false when the ledger is full of live waits (the key is not tracked:
    // it keeps waiting like before, and the log's count shows the cap).
    bool note(uint64_t key, double now)
    {
        auto it = mWaits.find(key);
        if (it != mWaits.end())
        {
            if (now - it->second.seen > kStaleSec)   // (an old, lapsed wait: a new one starts)
            {
                it->second.since = now;
                it->second.fell_back = false;
            }
            it->second.seen = now;
            return true;
        }
        if (mWaits.size() >= kCapacity)
        {
            prune(now);
            if (mWaits.size() >= kCapacity) return false;
        }
        mWaits.emplace(key, Wait{ now, now });
        return true;
    }

    // The chain was queued (or is no longer wanted): the wait ends.
    void clear(uint64_t key) { mWaits.erase(key); }

    // Seconds the key's chain has waited (0 = not waiting / lapsed).
    double age(uint64_t key, double now) const
    {
        auto it = mWaits.find(key);
        if (it == mWaits.end() || now - it->second.seen > kStaleSec || now < it->second.since) return 0.0;
        return now - it->second.since;
    }

    // Waited at least limit seconds: stop vouching for the chain (LL decodes). The caller
    // re-notes the key while it holds it overdue, so the decision stays until the texture
    // has its image (then the key lapses or is cleared).
    bool overdue(uint64_t key, double now, double limit) const
    {
        return limit > 0.0 && age(key, now) >= limit;
    }

    // True once per wait: the first call for an overdue key (the caller counts the fallback).
    bool takeFallback(uint64_t key)
    {
        auto it = mWaits.find(key);
        if (it == mWaits.end() || it->second.fell_back) return false;
        it->second.fell_back = true;
        return true;
    }

    // Drops keys not noted for kStaleSec. Returns the oldest live wait (seconds).
    double prune(double now)
    {
        double oldest = 0.0;
        for (auto it = mWaits.begin(); it != mWaits.end();)
        {
            if (now - it->second.seen > kStaleSec) { it = mWaits.erase(it); continue; }
            if (now > it->second.since && now - it->second.since > oldest) oldest = now - it->second.since;
            ++it;
        }
        return oldest;
    }

    // Live waits at least limit seconds old (after prune()).
    std::size_t countOverdue(double now, double limit) const
    {
        std::size_t n = 0;
        for (const auto& kv : mWaits)
            if (now - kv.second.seen <= kStaleSec && now >= kv.second.since && now - kv.second.since >= limit) ++n;
        return n;
    }

    std::size_t size() const { return mWaits.size(); }
    void reset() { mWaits.clear(); }

private:
    struct Wait { double since = 0.0, seen = 0.0; bool fell_back = false; };
    std::unordered_map<uint64_t, Wait> mWaits;
};

#endif // LL_LLGPUTEXPREPWAIT_H
