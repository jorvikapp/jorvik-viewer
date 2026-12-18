/**
 * @file llcleanpartbudget.h
 * @brief The particle budget: which script particle sources get to spawn when the pool is crowded.
 *
 * LL throttled every source by one shared burst rate. In a busy place it fell toward zero for all of
 * them alike, and when the live count touched the cap it was set to exactly zero, so for about a
 * minute nothing spawned at all -- a worn rope by the camera included.
 *
 * Here each source may keep up to share / distance particles alive (distance to the camera, a metre
 * at least; a quarter of that while the source is out of view). A source whose whole demand fits is
 * not thinned: small and near ones (ropes, leashes) run at full rate, the big far effects take the
 * cut. The share is steered by the live count read back from the GPU; at the cap it halves.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * $/LicenseInfo$
 */

#ifndef LL_LLCLEANPARTBUDGET_H
#define LL_LLCLEANPARTBUDGET_H

#include <algorithm>

namespace partbudget
{
// The share, in particle-metres: a source at 1 m may keep this many alive, at 10 m a tenth.
constexpr float kShareMax = 8192.f * 1024.f;  // uncrowded: a cap-sized source 256 m off, out of view, keeps all
constexpr float kShareMin = 1.f;              // the floor: crowded as can be, never zero
constexpr float kOutOfView = 0.25f;           // a source out of view gets a quarter

// Particles a source keeps alive at full rate: its spawn rate times their life. A burst rate of 0
// means a burst every frame (LL), taken as 60 a second.
inline float demand(int count, float burstRate, float maxAge)
{
    const float perSecond = burstRate > 0.f ? (float)count / burstRate : (float)count * 60.f;
    return std::max(1.f, perSecond * std::max(maxAge, 0.f));
}

// The fraction of a source's particles to spawn this frame.
inline float keep(float share, float dist, bool inView, float sourceDemand)
{
    const float allowed = share / std::max(dist, 1.f) * (inView ? 1.f : kOutOfView);
    return std::min(1.f, allowed / std::max(sourceDemand, 1.f));
}

// One controller step (every 16 frames) from the GPU's live count against the cap.
inline float step(float share, unsigned live, unsigned cap)
{
    if (cap == 0) return share;                      // particles off
    const float f = (float)live / (float)cap;
    float m = 1.f;
    if (f >= 1.f) m = 0.5f;                          // full: halve, never zero
    else if (f > 0.9f) m = 0.8f;
    else if (f < 0.5f) m = 1.5f;
    else if (f < 0.75f) m = 1.25f;
    return std::clamp(share * m, kShareMin, kShareMax);
}
} // namespace partbudget

#endif // LL_LLCLEANPARTBUDGET_H
