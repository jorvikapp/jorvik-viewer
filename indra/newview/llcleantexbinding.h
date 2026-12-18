/**
 * @file llcleantexbinding.h
 * @brief Faces that share a texture switch to it in the same frame (texture loading, phase 3).
 *
 * Owner report 2026-12-15: every body piece of the owner's avatar uses one Bakes-on-Mesh bake,
 * yet the pieces got textured one at a time. Two per-face gates caused it:
 *
 *  - (B) a material only got the texture's bindless slot once the texture had pixels (a
 *    decode or a GPU-ready chain); until then each material retried on its own 4-pass
 *    cadence under the walk budget. The image then reached the materials one retry at a time.
 *    Now the slot is reserved on first sight (an imageless "placeholder" row, white until its
 *    image lands), the image is built per texture (the renderer's await list), and the first
 *    image publishes to every material holding the slot in one frame.
 *  - (C, interim) a texture's alpha facts (strict mask, gradient class) or channel count
 *    landing re-routed each face on its own ingest visit (the FIFO changed queue, 96 objects
 *    / 1 ms a frame). Now every object showing the texture is re-ingested in one batch, self
 *    and HUD objects first (FaceBatchQueue).
 *
 * The pieces here are the policy, free of viewer types so the scripts/check fixture
 * test_tex_shared_binding.cpp runs them:
 *
 *  - SlotWaiters: materials whose normal / metallic-roughness / emissive handle names a slot
 *    whose image is not there yet (their has-texture flag stays clear: a white normal map or
 *    an emissive map shading the bare factor would be wrong). Taken when the slot's first
 *    image lands or the slot is freed; the renderer re-resolves those materials that pass.
 *  - AwaitList: placeholder rows waiting for their first image source, walked per texture on
 *    a cursor (priority rows each pass, the rest on a cadence), compacted as it walks.
 *  - FaceBatchQueue: textures whose faces are re-ingested together; one texture's batch is
 *    never split across frames unless it exceeds the per-texture cap (then the rest spills to
 *    the next frame, still at the front).
 *  - LogGate: the per-texture timeline log's rate limit (bake / self textures have their own
 *    allowance: the old shared cap hid every bake line).
 *
 * Every container is bounded (fixed caps; a refused add leaves the caller on its old path).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLCLEANTEXBINDING_H
#define LL_LLCLEANTEXBINDING_H

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LLCleanTexBinding
{

// ---------------------------------------------------------------------------------------------
// SLOT WAITERS
class SlotWaiters
{
public:
    // Materials x 3 handles bounds it in practice; the cap is the backstop.
    static constexpr std::size_t kCapacity = 262144;

    // Register material `mat` as waiting for `slot`'s first image. False when full (the caller
    // leaves the material unsettled: its retry walk picks it up as before).
    bool add(uint32_t slot, uint32_t mat)
    {
        if (mTotal >= kCapacity) return false;
        mBySlot[slot].push_back(mat);
        ++mTotal;
        return true;
    }
    // The slot's first image landed, or the slot was freed: its waiters are appended to out.
    void take(uint32_t slot, std::vector<uint32_t>& out)
    {
        auto it = mBySlot.find(slot);
        if (it == mBySlot.end()) return;
        out.insert(out.end(), it->second.begin(), it->second.end());
        mTotal -= std::min(mTotal, it->second.size());
        mBySlot.erase(it);
    }
    bool has(uint32_t slot) const { return mBySlot.find(slot) != mBySlot.end(); }
    std::size_t size() const { return mTotal; }
    std::size_t slots() const { return mBySlot.size(); }
    void clear() { mBySlot.clear(); mTotal = 0; }

private:
    std::unordered_map<uint32_t, std::vector<uint32_t>> mBySlot;
    std::size_t mTotal = 0;
};

// ---------------------------------------------------------------------------------------------
// AWAIT LIST: keys of rows waiting for their first image source. Duplicates are harmless (a
// visit validates the row); the list is compacted as the cursor passes and hard-capped.
class AwaitList
{
public:
    static constexpr std::size_t kCapacity = 131072;

    bool push(uint64_t key)
    {
        if (mKeys.size() >= kCapacity) return false;
        mKeys.push_back(key);
        return true;
    }
    // Visit up to `max_visits` keys from the cursor (wrapping once at most). fn(key) returns:
    // 0 = keep, 1 = drop (the row has its source / is gone), 2 = stop (budget: keep it, end the
    // walk here). Returns the number visited.
    template <class Fn>
    std::size_t walk(std::size_t max_visits, Fn&& fn)
    {
        std::size_t visited = 0;
        if (mKeys.empty()) { mCursor = 0; return 0; }
        if (mCursor >= mKeys.size()) mCursor = 0;
        const std::size_t n0 = mKeys.size();
        std::size_t steps = 0;
        while (visited < max_visits && steps < n0 && !mKeys.empty())
        {
            if (mCursor >= mKeys.size()) mCursor = 0;
            const uint64_t key = mKeys[mCursor];
            const int r = fn(key);
            if (r == 2) break;
            ++visited;
            ++steps;
            if (r == 1)
            {
                // swap-remove: the swapped-in key is visited next (order is not a contract)
                mKeys[mCursor] = mKeys.back();
                mKeys.pop_back();
            }
            else ++mCursor;
        }
        return visited;
    }
    std::size_t size() const { return mKeys.size(); }
    bool empty() const { return mKeys.empty(); }
    void clear() { mKeys.clear(); mCursor = 0; }

private:
    std::vector<uint64_t> mKeys;
    std::size_t mCursor = 0;
};

// ---------------------------------------------------------------------------------------------
// FACE BATCH QUEUE: textures whose faces' objects are re-ingested together.
template <class Id, class Hash = std::hash<Id>>
class FaceBatchQueue
{
public:
    static constexpr std::size_t kCapacity = 4096;   // textures queued at once

    // A texture's alpha / channel facts changed. prio: it shows on self / HUD objects (to the
    // front). False when full: the caller falls back to the per-object changed queue.
    bool note(const Id& tex, bool prio)
    {
        auto it = mQueued.find(tex);
        if (it != mQueued.end())
        {
            // (the batch being visited right now: its facts moved again -- queued anew after it)
            if (mInFlight && tex == mInFlightTex) { mInFlightRenote = true; mInFlightRenotePrio |= prio; return true; }
            if (prio && !it->second)
            {
                // promote: move it to the front (rare: one search of a bounded deque)
                for (auto b = mQ.begin(); b != mQ.end(); ++b)
                    if (b->tex == tex)
                    {
                        Batch moved = std::move(*b);
                        mQ.erase(b);
                        moved.prio = true;
                        mQ.push_front(std::move(moved));
                        break;
                    }
                it->second = true;
            }
            return true;
        }
        if (mQ.size() >= kCapacity) return false;
        mQueued.emplace(tex, prio);
        Batch b; b.tex = tex; b.prio = prio;
        if (prio) mQ.push_front(std::move(b));
        else mQ.push_back(std::move(b));
        return true;
    }

    struct Stats
    {
        std::size_t textures = 0;   // batches completed this frame
        std::size_t objects = 0;    // objects visited this frame
        std::size_t spilled = 0;    // batches that exceeded the per-texture cap (rest next frame)
        std::size_t left = 0;       // batches still queued
    };

    // One frame. collect(tex, prio_objs, other_objs) lists the objects showing tex now (each
    // object once); visit(obj) re-ingests one. obj_budget: no new batch starts once this many
    // objects were visited (the first batch always runs); per_tex_cap / prio_tex_cap: at most
    // this many objects of one world / self-HUD batch in one frame (self / HUD objects first),
    // the rest stays at the front. Self / HUD batches get the larger cap: they flip whole.
    // more(): false = out of time (checked between batches only).
    template <class Collect, class Visit, class More>
    Stats drain(Collect&& collect, Visit&& visit, std::size_t obj_budget, std::size_t per_tex_cap,
                std::size_t prio_tex_cap, More&& more)
    {
        Stats s;
        per_tex_cap = std::max<std::size_t>(per_tex_cap, 1);
        prio_tex_cap = std::max<std::size_t>(prio_tex_cap, 1);
        while (!mQ.empty())
        {
            if (s.textures + s.spilled > 0 && (s.objects >= obj_budget || !more())) break;
            // Taken out while visited: a visit may note() textures (deque references would not
            // survive a push_front).
            Batch b = std::move(mQ.front());
            mQ.pop_front();
            mInFlight = true; mInFlightTex = b.tex; mInFlightRenote = false; mInFlightRenotePrio = false;
            if (!b.collected)
            {
                std::vector<Id> pri, rest;
                collect(b.tex, pri, rest);
                if (!pri.empty()) b.prio = true;   // (it shows on self / HUD objects: flips whole)
                b.objs.clear();
                b.objs.reserve(pri.size() + rest.size());
                b.objs.insert(b.objs.end(), pri.begin(), pri.end());
                b.objs.insert(b.objs.end(), rest.begin(), rest.end());
                b.next = 0;
                b.collected = true;
            }
            const std::size_t end = std::min(b.objs.size(), b.next + (b.prio ? prio_tex_cap : per_tex_cap));
            for (; b.next < end; ++b.next) { visit(b.objs[b.next]); ++s.objects; }
            mInFlight = false;
            if (b.next < b.objs.size())
            {
                // the rest next frame, still first (a re-note re-collects it from the start)
                if (mInFlightRenote) { b.collected = false; b.prio = b.prio || mInFlightRenotePrio; }
                mQ.push_front(std::move(b));
                ++s.spilled;
                break;
            }
            const Id tex = b.tex;
            const bool renote = mInFlightRenote, renote_prio = b.prio || mInFlightRenotePrio;
            mQueued.erase(tex);
            ++s.textures;
            if (renote) { note(tex, renote_prio); break; }   // (next frame: never loops on one texture)
        }
        s.left = mQ.size();
        return s;
    }
    std::size_t size() const { return mQ.size(); }
    bool empty() const { return mQ.empty(); }

private:
    struct Batch
    {
        Id tex{};
        bool prio = false;
        bool collected = false;
        std::size_t next = 0;
        std::vector<Id> objs;
    };
    std::deque<Batch> mQ;
    std::unordered_map<Id, bool, Hash> mQueued;
    bool mInFlight = false, mInFlightRenote = false, mInFlightRenotePrio = false;
    Id mInFlightTex{};
};

// ---------------------------------------------------------------------------------------------
// LOG GATE: up to `per_window` lines a window, exempt lines (bakes / self) on their own budget.
class LogGate
{
public:
    LogGate(uint32_t per_window, uint32_t exempt_per_window, double window_sec)
        : mPer(per_window), mExemptPer(exempt_per_window), mWindow(window_sec) {}
    bool allow(double now, bool exempt)
    {
        if (now >= mWindowEnd) { mWindowEnd = now + mWindow; mN = 0; mExemptN = 0; }
        if (exempt) { if (mExemptN < mExemptPer) { ++mExemptN; return true; } ++mFolded; return false; }
        if (mN < mPer) { ++mN; return true; }
        ++mFolded;
        return false;
    }
    // Lines refused since the last call (reported in the summary line).
    uint32_t takeFolded() { const uint32_t f = mFolded; mFolded = 0; return f; }

private:
    uint32_t mPer, mExemptPer;
    double mWindow;
    double mWindowEnd = -1.0;
    uint32_t mN = 0, mExemptN = 0, mFolded = 0;
};

// Passes between the first image and the last material bind (0 = every material bound before
// or at the image: they all switched in that frame).
inline uint32_t bindStagger(uint32_t res_pass, uint32_t bind_last)
{
    return bind_last > res_pass ? bind_last - res_pass : 0u;
}

} // namespace LLCleanTexBinding

#endif // LL_LLCLEANTEXBINDING_H
