/**
 * @file llvrpacing.h
 * @brief #1137 / #1594 (epic #1072) VR pacing: the headset's NATIVE display period and whether the
 *        runtime throttles the app, decided once per waited frame by LLXrSession and read by the
 *        safety governor (LLVRSafety), the 10 s pacing line and space warp (LLVRSpaceWarp). One
 *        source of truth: no reader keeps its own native rate or its own throttle counter.
 *
 * Pure logic on plain numbers (nanoseconds, frame counts): no viewer or OpenXR state is read here,
 * so it is tested by scripts/check/test_vr_pacing.cpp (check vr-pacing).
 *
 * NATIVE RATE. The runtime predicts a display period every frame (xrWaitFrame). SteamVR raises it to
 * 2x / 3x the panel's period while it throttles the app, so the panel's own period is the shortest
 * one the runtime predicts. The first prediction is taken as provisional; a SHORTER period replaces
 * it once it was predicted kConfirmHits times within kConfirmWindow frames -- NOT in a row: a runtime
 * that flips between its throttled and native rate every other frame (the Quest-through-SteamVR log
 * of #1137: the governor judged "native 45 Hz" while the panel ran 90) confirms the native period
 * within a few frames, and one odd short prediction never confirms. The native period never grows
 * within a session, not even before the first one is confirmed: a session whose first frames are on
 * rate and which is then throttled for good looks exactly like a rate switch (the old shortest-ever
 * rule handled that; so does this). (XR_FB_display_refresh_rate is not enabled: a session throttled
 * from its very first frame that never shows the panel's period reads the throttled one as native.)
 * A new session relearns it (LLXrSession resets on running).
 *
 * THROTTLE. A frame is throttled when its period is over kThrottleFactor x native. held() is the
 * windowed verdict with hysteresis: on once at least kHoldCount of the last kWindow frames were
 * throttled (a throttle every other frame qualifies; a sustained one does after kHoldCount frames, as
 * the old 10-in-a-row counter did); off again only once at most kReleaseCount of the last kWindow
 * were. One stray hitch (SteamVR halves the rate at once on a single late frame) never holds.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 * $/LicenseInfo$
 */
#pragma once

#include <cstdint>

namespace llvrpace
{
constexpr double kThrottleFactor = 1.5;   // a period over this x native: the runtime throttles the app

inline bool throttledAt(int64_t periodNs, int64_t nativeNs)
{
    return nativeNs > 0 && periodNs > 0 && (double)periodNs > kThrottleFactor * (double)nativeNs;
}

// Native display slots missed between two predicted display times gapNs apart (a gap of n native
// periods = n - 1 missed).
inline uint32_t missedSlots(int64_t gapNs, int64_t periodNs)
{
    if (gapNs <= 0 || periodNs <= 0) return 0;
    const double n = (double)gapNs / (double)periodNs + 0.5;
    return n >= 2.0 ? (uint32_t)n - 1u : 0u;
}

class NativeRate
{
public:
    static constexpr uint32_t kConfirmHits = 3;      // predictions of a period before it is the native one ...
    static constexpr uint32_t kConfirmWindow = 240;  // ... within this many frames (else the candidate is dropped)
    static constexpr double kShorter = 0.97;         // a period under this x native is a shorter one
    static constexpr double kSame = 0.02;            // two periods within this fraction are the same

    enum class Change : uint8_t { None, First, Replaced };

    // Once per waited frame with the runtime's predicted display period.
    Change observe(int64_t periodNs)
    {
        if (periodNs <= 0) return Change::None;
        if (mNativeNs <= 0)
        {
            mNativeNs = periodNs;
            mNativeHits = 1;
            clearCandidate();
            return Change::First;
        }
        if (same(periodNs, mNativeNs))
        {
            if (mNativeHits < kConfirmHits) ++mNativeHits;
            ageCandidate();
            return Change::None;
        }
        // Only a shorter period competes (lower only: a throttle is never taken for the panel's rate).
        const bool shorter = (double)periodNs < kShorter * (double)mNativeNs;
        if (!shorter)
        {
            ageCandidate();
            return Change::None;
        }
        if (mCandNs > 0 && same(periodNs, mCandNs)) ++mCandHits;
        else if (mCandNs <= 0 || mCandHits <= 1)
        {
            // (a candidate seen once is no evidence: the next different period takes the slot, so
            // one odd prediction never blocks the real one)
            mCandNs = periodNs;
            mCandHits = 1;
            mCandAge = 0;
        }
        if (mCandHits >= kConfirmHits)
        {
            mPrevNs = mNativeNs;
            mNativeNs = mCandNs;
            mNativeHits = mCandHits;
            clearCandidate();
            return Change::Replaced;
        }
        ageCandidate();
        return Change::None;
    }

    void reset()
    {
        mNativeNs = mPrevNs = 0;
        mNativeHits = 0;
        clearCandidate();
    }

    int64_t periodNs() const { return mNativeNs; }
    int64_t previousNs() const { return mPrevNs; }   // before the last Replaced
    bool confirmed() const { return mNativeHits >= kConfirmHits; }

private:
    static bool same(int64_t a, int64_t b)
    {
        const double d = (double)(a > b ? a - b : b - a);
        return d <= kSame * (double)b;
    }
    void clearCandidate()
    {
        mCandNs = 0;
        mCandHits = 0;
        mCandAge = 0;
    }
    void ageCandidate()
    {
        if (mCandNs > 0 && ++mCandAge > kConfirmWindow) clearCandidate();
    }

    int64_t mNativeNs = 0, mPrevNs = 0, mCandNs = 0;
    uint32_t mNativeHits = 0, mCandHits = 0, mCandAge = 0;
};

class ThrottleWindow
{
public:
    static constexpr uint32_t kWindow = 20;        // the last this many waited frames
    static constexpr uint32_t kHoldCount = 10;     // throttled frames among them to hold (>= half of a full window)
    static constexpr uint32_t kReleaseCount = 4;   // ... and at most this many to release (hysteresis)

    // Once per waited frame. True when held() changed.
    bool push(bool throttled)
    {
        const uint32_t i = mPushed % kWindow;
        if (mPushed >= kWindow && mBits[i]) --mCount;
        mBits[i] = throttled;
        if (throttled) ++mCount;
        ++mPushed;
        const bool was = mHeld;
        if (!mHeld && mCount >= kHoldCount) mHeld = true;
        else if (mHeld && mCount <= kReleaseCount) mHeld = false;
        return mHeld != was;
    }

    void reset()
    {
        for (bool& b : mBits) b = false;
        mCount = 0;
        mPushed = 0;
        mHeld = false;
    }

    bool held() const { return mHeld; }
    uint32_t count() const { return mCount; }                                    // throttled frames in the window
    uint32_t frames() const { return mPushed < kWindow ? (uint32_t)mPushed : kWindow; }

private:
    bool mBits[kWindow] = {};
    uint32_t mCount = 0;
    uint64_t mPushed = 0;
    bool mHeld = false;
};
} // namespace llvrpace
