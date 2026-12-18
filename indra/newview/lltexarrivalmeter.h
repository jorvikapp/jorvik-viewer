/**
 * @file lltexarrivalmeter.h
 * @brief "Time to textured" after a login, teleport or region change (warm-login plan, phase 1).
 *
 * Started on an arrival (the renderer's arrival edge: the first texture frame with a region
 * after STATE_STARTED, a teleport finishing, a region crossing). Fed once per completed
 * residency lap with the lap's counts -- never per frame per texture:
 *  - IN VIEW: live textures a material on screen uses (the residency scan's `seen`), plus
 *    on-screen textures that have no registry row yet (resolve gave the face no slot: those
 *    are the white faces, so they count as in view and not textured);
 *  - AT WANTED: the resident image exists and is at least the residency target for the lap
 *    (the scan's want_up == false);
 *  - ALL LIVE: every live texture row (rows carry no region, so this is the whole scene the
 *    viewer holds, not one region's set).
 * For 50 / 90 / 99 / 100 % of each set it keeps the first lap that reached the fraction and
 * the last lap that was below it (the set grows while objects arrive: "stayed" is when it
 * last crossed for good). The report closes when both sets have been complete for kHoldSec,
 * or at kMaxSec with the missing counts. Source mix: images published since the arrival by
 * how they were made (GPU-ready chain copy / decode + GPU encode / uncompressed pixels), plus
 * the texture HTTP requests and GPU encodes in the same window (the caller passes totals).
 *
 * Bounded: fixed-size state, one report string per arrival. Pure (no viewer dependencies):
 * the scripts/check fixture test_tex_arrival_meter.cpp covers it.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLTEXARRIVALMETER_H
#define LL_LLTEXARRIVALMETER_H

#include <cstdint>
#include <cstdio>
#include <string>

class LLTexArrivalMeter
{
public:
    static constexpr double kHoldSec = 5.0;    // complete this long -> the report closes
    static constexpr double kMaxSec = 180.0;   // ... or at this age, with what is missing
    static constexpr int kPctCount = 4;
    static constexpr uint32_t kPct[kPctCount] = {50, 90, 99, 100};
    enum Source : uint8_t { SRC_CHAIN = 0, SRC_ENCODE, SRC_PIXELS, SRC_COUNT };

    struct Sample
    {
        uint32_t view = 0, view_ok = 0;   // live rows on screen / of those at wanted size
        uint32_t view_rowless = 0;        // on-screen textures with no row (counted in view, not ok)
        uint32_t all = 0, all_ok = 0;     // every live row / at wanted size
        uint64_t view_bytes = 0;          // resident bytes of the in-view rows
    };
    // Running totals the caller reads from elsewhere; the report shows the delta.
    struct Totals { uint64_t http = 0, encodes = 0; };

    bool open() const { return mOpen; }
    const char* why() const { return mWhy; }

    // An arrival: a report still open closes as "superseded" into `out` (returns true then).
    bool begin(double now, const char* why, const Totals& t, std::string& out)
    {
        bool closed = false;
        if (mOpen)
        {
            out = report(now, "superseded");
            closed = true;
        }
        *this = LLTexArrivalMeter{};
        mOpen = true;
        mWhy = why ? why : "";
        mT0 = now;
        mBase = t;
        mLast = t;
        return closed;
    }

    void noteSource(Source s)
    {
        if (mOpen && s < SRC_COUNT) ++mSrc[s];
    }

    // One completed residency lap. Returns true when the report closed (text in `out`).
    bool sample(double now, const Sample& s, const Totals& t, std::string& out)
    {
        if (!mOpen) return false;
        const double age = now - mT0;
        ++mLaps;
        mLast = t;
        mS = s;
        const uint32_t view_n = s.view + s.view_rowless;
        track(mView, age, s.view_ok, view_n);
        track(mAll, age, s.all_ok, s.all);
        mPeakView = mPeakView > view_n ? mPeakView : view_n;
        mPeakAll = mPeakAll > s.all ? mPeakAll : s.all;
        // complete = something in view and all of it at wanted, every live row too
        const bool complete = view_n > 0 && s.view_ok >= view_n && s.all_ok >= s.all;
        if (!complete) mCompleteSince = -1.0;
        else if (mCompleteSince < 0.0) mCompleteSince = age;
        if (complete && age - mCompleteSince >= kHoldSec)
        {
            out = report(now, "complete");
            mOpen = false;
            return true;
        }
        if (age >= kMaxSec)
        {
            out = report(now, "incomplete");
            mOpen = false;
            return true;
        }
        return false;
    }

    // The per-set times (tests): first reached / last below (-1 = never reached / never below).
    double firstReached(bool view, int pct_index) const { return (view ? mView : mAll).first[pct_index]; }
    double stayed(bool view, int pct_index) const
    {
        const Set& set = view ? mView : mAll;
        return set.first[pct_index] < 0.0 ? -1.0 : set.after_below[pct_index];
    }

private:
    struct Set
    {
        double first[kPctCount] = {-1.0, -1.0, -1.0, -1.0};        // first lap at/above
        double after_below[kPctCount] = {-1.0, -1.0, -1.0, -1.0};  // first lap at/above after the last one below
    };
    static void track(Set& set, double age, uint32_t ok, uint32_t n)
    {
        for (int i = 0; i < kPctCount; ++i)
        {
            const bool at = n > 0 && (uint64_t)ok * 100u >= (uint64_t)kPct[i] * n;
            if (at)
            {
                if (set.first[i] < 0.0) set.first[i] = age;
                if (set.after_below[i] < 0.0) set.after_below[i] = age;
            }
            else
                set.after_below[i] = -1.0;   // below again: "stayed" waits for the next crossing
        }
    }
    static void appendSet(std::string& s, const char* name, const Set& set, uint32_t ok, uint32_t n, uint32_t peak)
    {
        char buf[96];
        std::snprintf(buf, sizeof(buf), " | %s %u/%u (peak %u):", name, ok, n, peak);
        s += buf;
        for (int i = 0; i < kPctCount; ++i)
        {
            if (set.first[i] < 0.0)
                std::snprintf(buf, sizeof(buf), " %u%% -", kPct[i]);
            else if (set.after_below[i] < 0.0)
                std::snprintf(buf, sizeof(buf), " %u%% %.1fs (fell below)", kPct[i], set.first[i]);
            else if (set.after_below[i] > set.first[i] + 0.05)
                std::snprintf(buf, sizeof(buf), " %u%% %.1fs (stayed %.1fs)", kPct[i], set.first[i], set.after_below[i]);
            else
                std::snprintf(buf, sizeof(buf), " %u%% %.1fs", kPct[i], set.first[i]);
            s += buf;
        }
    }
    std::string report(double now, const char* state) const
    {
        const double age = now - mT0;
        char buf[256];
        std::snprintf(buf, sizeof(buf), "time to textured after %s: %s at %.1fs, %u laps (%.2fs/lap)", mWhy, state,
                      age, mLaps, mLaps ? age / mLaps : 0.0);
        std::string s = buf;
        appendSet(s, "in view", mView, mS.view_ok, mS.view + mS.view_rowless, mPeakView);
        std::snprintf(buf, sizeof(buf), " (no row %u, %.0f MB resident)", mS.view_rowless,
                      (double)mS.view_bytes / (1024.0 * 1024.0));
        s += buf;
        appendSet(s, "all live", mAll, mS.all_ok, mS.all, mPeakAll);
        std::snprintf(buf, sizeof(buf),
                      " | published: chain %u, decode+encode %u, pixels %u; texture HTTP %llu, GPU encodes %llu",
                      mSrc[SRC_CHAIN], mSrc[SRC_ENCODE], mSrc[SRC_PIXELS],
                      (unsigned long long)(mLast.http >= mBase.http ? mLast.http - mBase.http : 0),
                      (unsigned long long)(mLast.encodes >= mBase.encodes ? mLast.encodes - mBase.encodes : 0));
        s += buf;
        return s;
    }

    bool mOpen = false;
    const char* mWhy = "";
    double mT0 = 0.0, mCompleteSince = -1.0;
    uint32_t mLaps = 0, mPeakView = 0, mPeakAll = 0;
    uint32_t mSrc[SRC_COUNT] = {};
    Totals mBase, mLast;
    Sample mS;
    Set mView, mAll;
};

#endif // LL_LLTEXARRIVALMETER_H
