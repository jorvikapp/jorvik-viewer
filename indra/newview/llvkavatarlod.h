/**
 * @file llvkavatarlod.h
 * @brief PER-AVATAR RIGGED LOD OWNER (VK): the pure decisions, no viewer types.
 *
 * Other avatars' rigged mesh used to reach its LOD only through the world registration sweep
 * (LLCleanIngest::sweepIngestObject): one visit to set LLDrawable::RIGGED and request the
 * level, a second visit one lap later to adopt it -- seconds to tens of seconds (an idle lap
 * is ~17 s), while the attachment drew its creation LOD 0. LLCleanIngest::vkAvatarLODTick now
 * makes ONE rigged LOD decision per avatar per frame (LLVOAvatar::vkUpdateRiggedWantedLOD,
 * which LLVOVolume::calcLOD's rigged branch reads, so the sweep and the owner agree), drives
 * the avatar's attachments when it changes, and adopts a level the frame after it arrives.
 *
 * This header holds the parts with no viewer dependency, tested by
 * scripts/check/test_vk_avatar_lod.cpp (check: vk-avatar-lod):
 *   - riggedDetail: LL's rigged calcLOD formula with a FALLBACK radius while the avatar's
 *     animated extents are still empty (LL returned early and kept LOD 0; the old
 *     vkRiggedLODAtScale returned 3, which would fetch every far arrival at full detail);
 *   - WantLOD: a +-15% radius band, raise at once, lower only after kLowerHoldSec of agreement
 *     (the extents pulse on a dancing avatar: a band edge must not re-drive 60 outfits every frame);
 *   - outfitState: when "all rigged faces at the wanted LOD" holds;
 *   - WakeHold: the idle sweep woken for the rest of its lap plus one, re-armed at most every
 *     kWakeMinIntervalSec (a steady trickle of arrivals must not pin the sweep at full rate);
 *   - LagStats / SweepMinute: the once-a-minute metrics.
 */

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace LLVKAvatarLOD
{
// LL's rigged "radius" of a person is the animated extents' DIAGONAL (calcLOD: "preserve old
// BinRadius behavior - 2x off"); a standing avatar's is ~2 m. A control avatar (animesh) uses
// half its diagonal; its fallback diagonal is its root object's size, at least this.
constexpr float kFallbackDiagAvatar     = 2.0f;
constexpr float kFallbackDiagControlMin = 1.0f;
constexpr double kLowerHoldSec          = 0.5;    // WantLOD: sustained agreement before lowering
constexpr double kPendingDeadlineSec    = 20.0;   // an awaited level that never arrives goes back to the sweep
constexpr double kArrivalKeepSec        = 60.0;   // an arrival stamp nobody adopted (riggedAdoptLagFrames)
constexpr double kStuckLogSec           = 30.0;   // timeline not complete after this: one "stuck" line
constexpr double kWakeMinIntervalSec    = 5.0;    // WakeHold re-arm interval
constexpr uint32_t kWakeLaps            = 2;      // the current lap + one

struct Inputs
{
    float distance        = 0.f;   // camera -> avatar (m); the caller resolves <= 0 before calling
    float extents_diag    = 0.f;   // |animated extents max - min| (m); 0 / non-finite = empty
    float fallback_diag   = 0.f;   // control avatar: its root object's size (m); 0 = the minimum
    bool  control         = false; // animesh control avatar
    float scale           = 1.f;   // tier LOD scale (reduced tier: RenderVKReducedAvatarLODScale)
    float lod_factor      = 1.f;   // LLVOVolume::sLODFactor
    float distance_factor = 1.f;   // LLVOVolume::sDistanceFactor
    float fov_ratio       = 1.f;   // DEFAULT_FIELD_OF_VIEW / default FOV (1 with IgnoreFOVZoomForLODs)
    bool  dynamic_lod     = true;  // LLPipeline::sDynamicLOD
};

inline float round2(float v) { return std::floor(v * 100.f + 0.5f) / 100.f; }   // ll_round(v, 0.01f)

// LL's rigged radius, or the fallback while the extents are empty.
inline float riggedRadius(const Inputs& in, bool& used_fallback)
{
    float diag = in.extents_diag;
    used_fallback = !(diag > 0.f) || !std::isfinite(diag);
    if (used_fallback)
        diag = in.control ? std::max(in.fallback_diag, kFallbackDiagControlMin) : kFallbackDiagAvatar;
    return in.control ? diag * 0.5f : diag;
}

// LLVOVolume::calcLOD's rigged branch (and LLVOAvatar::vkRiggedLODAtScale), verbatim but for the
// fallback radius. detail_from_tan maps the tangent to a level (LLVolumeLODGroup::getDetailFromTan).
// radius_mul: the band edges of WantLOD (1 = LL's level; kBandMargin / 1 / kBandMargin = the level
// the avatar would get if its extents were that much larger / smaller).
template <class DetailFromTan>
inline int riggedDetail(const Inputs& in, bool& used_fallback, DetailFromTan detail_from_tan, float radius_mul = 1.f)
{
    float radius = riggedRadius(in, used_fallback) * radius_mul;
    float distance = std::max(in.distance, 0.01f) * in.distance_factor;
    const float ramp_dist = in.lod_factor * 2.f;
    if (ramp_dist > 0.f && distance < ramp_dist)
    {
        distance *= 1.0f / ramp_dist;
        distance *= distance;
        distance *= ramp_dist;
    }
    distance *= 3.14159265358979323846f / 3.f;
    const float lod_factor = in.lod_factor * std::min(std::max(in.scale, 0.05f), 1.f) * in.fov_ratio;
    distance = std::max(round2(distance), 0.01f);
    radius = round2(radius);
    int lod;
    if (in.dynamic_lod) lod = detail_from_tan(round2((lod_factor * radius) / distance));
    else lod = (int)(std::sqrt(radius) * lod_factor * 4.f);
    return std::min(std::max(lod, 0), 3);
}

// One avatar's committed rigged LOD, with a radius band and a time hold. The first decision is
// LL's level. Raises at once, but only when the avatar would want more even with extents
// kBandMargin smaller (`raise`); lowers only when it would want less even with extents
// kBandMargin larger (`lower`), continuously for kLowerHoldSec. A dancer's extents pulse by
// tens of percent: without the band its outfit re-drove (setVolume, re-registration) on every
// pulse across a band edge.
constexpr float kBandMargin = 1.15f;
struct WantLOD
{
    int    committed   = -1;     // -1 = never decided
    double lower_since = -1.0;
    int update(int raw, int raise, int lower, double now, double hold = kLowerHoldSec)
    {
        if (committed < 0) { committed = raw; lower_since = -1.0; return committed; }
        if (raise > committed) { committed = raise; lower_since = -1.0; return committed; }
        if (lower >= committed) { lower_since = -1.0; return committed; }
        if (lower_since < 0.0) lower_since = now;
        if (now - lower_since >= hold) { committed = lower; lower_since = -1.0; }
        return committed;
    }
    int update(int raw, double now, double hold = kLowerHoldSec) { return update(raw, raw, raw, now, hold); }
};

// One walk over an avatar's outfit (LLCleanIngest::vkAvatarLODScan).
struct OutfitScan
{
    uint32_t rigged_vols   = 0;   // rigged mesh volumes found
    uint32_t vols_at_want  = 0;   // asset loaded at getActualMeshLOD(wanted)
    uint32_t vols_skin_unknown = 0; // mesh whose skin state is not known yet (header / skin in flight)
    uint32_t vols_no_asset = 0;   // rigged, live volume's asset not loaded
    uint32_t vols_below    = 0;   // rigged, loaded at a level other than the wanted one
    uint32_t faces         = 0;   // faces of rigged volumes
    uint32_t faces_done    = 0;   // ingested, or deterministically absent
    uint32_t faces_geom    = 0;   // ingested (VKI_INGESTED / VKI_UP_TO_DATE)
    bool     outfit_stable = false; // the attachment set has not changed for a while
};

enum class Outfit { WAITING, AT_WANT, NO_RIGGED };

inline Outfit outfitState(const OutfitScan& s)
{
    if (!s.outfit_stable || s.vols_skin_unknown) return Outfit::WAITING;
    if (s.rigged_vols == 0) return Outfit::NO_RIGGED;
    if (s.vols_no_asset || s.vols_below || s.vols_at_want != s.rigged_vols) return Outfit::WAITING;
    return s.faces_done == s.faces ? Outfit::AT_WANT : Outfit::WAITING;
}

// The idle sweep woken by an arrival: active for the rest of the current lap plus one, and
// re-armed at most every kWakeMinIntervalSec.
struct WakeHold
{
    uint32_t laps_left = 0;
    double   last_arm  = -1.0e30;
    uint32_t arms = 0, refused = 0;
    bool arm(double now, double min_interval = kWakeMinIntervalSec)
    {
        if (now - last_arm < min_interval) { ++refused; return false; }
        last_arm = now;
        laps_left = kWakeLaps;
        ++arms;
        return true;
    }
    bool active() const { return laps_left > 0; }
    void lapDone() { if (laps_left) --laps_left; }
};

// riggedAdoptLagFrames: frames from a worn mesh's arrival (notifyMeshLoaded) to its adoption.
struct LagStats
{
    uint32_t n = 0, worst = 0, within1 = 0;
    uint64_t sum = 0;
    void add(uint32_t frames) { ++n; sum += frames; worst = std::max(worst, frames); if (frames <= 1) ++within1; }
    double avg() const { return n ? (double)sum / (double)n : 0.0; }
    void reset() { *this = LagStats(); }
};

// The registration sweep over one minute.
struct SweepMinute
{
    uint32_t frames = 0, idle_frames = 0, laps = 0;
    uint64_t objs = 0, lap_frames = 0;
    double   lap_sec = 0.0;
    void frame(bool idle, uint32_t objects) { ++frames; if (idle) ++idle_frames; objs += objects; }
    void lap(uint32_t frames_in_lap, double sec) { ++laps; lap_frames += frames_in_lap; lap_sec += sec; }
    double idleFraction() const { return frames ? (double)idle_frames / (double)frames : 0.0; }
    double objsPerFrame() const { return frames ? (double)objs / (double)frames : 0.0; }
    double lapSec() const { return laps ? lap_sec / laps : 0.0; }
    double lapFrames() const { return laps ? (double)lap_frames / laps : 0.0; }
    void reset() { *this = SweepMinute(); }
};
}
