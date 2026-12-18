// Fixture for indra/newview/llvkavatarlod.h (check: vk-avatar-lod), the pure decisions of the
// per-avatar rigged LOD owner (LLCleanIngest::vkAvatarLODTick, LLVOAvatar::vkUpdateRiggedWantedLOD):
//   * riggedDetail is LL's rigged calcLOD formula whenever the animated extents are known, and uses
//     a fallback radius while they are empty -- LL returned early (the mesh kept its creation LOD 0)
//     and the old vkRiggedLODAtScale returned 3 (every far arrival fetched at full detail);
//   * the reduced tier's LOD scale lowers the level (AutoTuneImpostorByDist avatars past 64 m);
//   * WantLOD: a dancer's pulsing extents never flip the level; a real approach raises at once, a
//     real retreat lowers after the hold, never before;
//   * outfitState: "all rigged faces at the wanted LOD" only for a complete, stable outfit;
//   * WakeHold: the idle sweep stays awake for the interrupted lap plus one, re-armed at most every
//     few seconds; LagStats / SweepMinute arithmetic.
#include "llvkavatarlod.h"

#include <cmath>
#include <cstdio>

using namespace LLVKAvatarLOD;

static int sFailures = 0;
static void require(bool ok, const char* what)
{
    if (!ok) { std::printf("FAIL: %s\n", what); ++sFailures; }
}

// LLVolumeLODGroup::getDetailFromTan (llvolumemgr.cpp: thresholds 0.03 / 0.06 / 0.24 / 3.0).
static int detailFromTan(float t)
{
    const float th[3] = { 0.03f, 0.06f, 0.24f };
    for (int i = 0; i < 3; ++i) if (t <= th[i]) return i;
    return 3;
}

// LL's rigged branch (LLVOVolume::calcLOD / LLVOAvatar::vkRiggedLODAtScale), written out
// independently: the reference riggedDetail must match whenever the extents are known.
static int llRigged(float distance, float diag, bool control, float scale, float lod_factor)
{
    float radius = control ? diag * 0.5f : diag;
    distance *= 1.f;   // sDistanceFactor
    const float ramp = lod_factor * 2.f;
    if (distance < ramp) { distance /= ramp; distance *= distance; distance *= ramp; }
    distance *= 3.14159265358979323846f / 3.f;
    const float lf = lod_factor * std::fmin(std::fmax(scale, 0.05f), 1.f);
    distance = std::floor(distance * 100.f + 0.5f) / 100.f;
    radius = std::floor(radius * 100.f + 0.5f) / 100.f;
    return detailFromTan(std::floor((lf * radius) / distance * 100.f + 0.5f) / 100.f);
}

static Inputs at(float distance, float diag, bool control = false, float scale = 1.f)
{
    Inputs in;
    in.distance = distance;
    in.extents_diag = diag;
    in.control = control;
    in.scale = scale;
    in.lod_factor = 2.f;
    return in;
}

int main()
{
    bool fb = false;
    // ---- known extents: LL's formula ----
    {
        int mismatches = 0;
        for (float d : { 0.5f, 2.f, 3.9f, 5.f, 12.f, 20.f, 40.f, 64.f, 90.f, 130.f, 250.f })
            for (float diag : { 0.4f, 1.f, 2.f, 2.5f, 4.f, 9.f })
                for (bool control : { false, true })
                    for (float scale : { 1.f, 0.5f })
                    {
                        const int got = riggedDetail(at(d, diag, control, scale), fb, detailFromTan);
                        if (fb || got != llRigged(d, diag, control, scale, 2.f)) ++mismatches;
                    }
        require(mismatches == 0, "known extents: the owner's level is LL's rigged calcLOD level everywhere");
    }
    // ---- empty extents: fallback radius, never the old 'return 3' ----
    {
        require(riggedDetail(at(5.f, 0.f), fb, detailFromTan) == 3 && fb, "empty extents near: full detail, fallback flagged");
        require(riggedDetail(at(20.f, 0.f), fb, detailFromTan) == 2, "empty extents at 20 m: LOD 2 (a 2 m avatar)");
        require(riggedDetail(at(130.f, 0.f), fb, detailFromTan) == 0,
                "empty extents at 130 m: LOD 0 (the old vkRiggedLODAtScale fetched LOD 3 here)");
        require(riggedDetail(at(130.f, NAN), fb, detailFromTan) == 0 && fb, "non-finite extents count as empty");
        require(riggedDetail(at(20.f, 0.f), fb, detailFromTan) == riggedDetail(at(20.f, kFallbackDiagAvatar), fb, detailFromTan),
                "the fallback is a standing avatar's diagonal");
        Inputs c = at(10.f, 0.f, true);
        c.fallback_diag = 0.1f;
        bool fb2 = false;
        require(riggedDetail(c, fb2, detailFromTan) == riggedDetail(at(10.f, kFallbackDiagControlMin, true), fb, detailFromTan) && fb2,
                "a tiny animesh root falls back to the control minimum");
        c.fallback_diag = 6.f;
        require(riggedDetail(c, fb2, detailFromTan) == riggedDetail(at(10.f, 6.f, true), fb, detailFromTan),
                "a large animesh root's size is its fallback diagonal");
        require(riggedDetail(at(0.f, 2.f), fb, detailFromTan) == 3, "distance 0 (mouselook self) is near, not a division by zero");
    }
    // ---- reduced tier (AutoTuneImpostorByDist: avatars past 64 m) ----
    {
        require(riggedDetail(at(40.f, 2.f, false, 0.5f), fb, detailFromTan) < riggedDetail(at(40.f, 2.f), fb, detailFromTan),
                "the reduced tier's LOD scale lowers the level");
        require(riggedDetail(at(5.f, 2.f, false, 0.01f), fb, detailFromTan) == riggedDetail(at(5.f, 2.f, false, 0.05f), fb, detailFromTan),
                "the tier scale is clamped at 0.05 (as calcLOD)");
    }
    // ---- WantLOD band + hold ----
    {
        // An avatar at 20 m whose radius sits on the LOD 2 / 3 edge, pulsing +-10% every frame.
        const float edge = 0.24f * 20.94f / 2.f;   // tan = lod_factor * r / (d * pi/3)
        WantLOD w;
        int changes = 0, last = -1;
        for (int f = 0; f < 600; ++f)
        {
            const float diag = edge * ((f & 1) ? 1.1f : 0.9f);
            const Inputs in = at(20.f, diag);
            const int raw = riggedDetail(in, fb, detailFromTan);
            const int raise = riggedDetail(in, fb, detailFromTan, 1.f / kBandMargin);
            const int lower = riggedDetail(in, fb, detailFromTan, kBandMargin);
            const int c = w.update(raw, raise, lower, f / 60.0);
            if (last >= 0 && c != last) ++changes;
            last = c;
        }
        require(changes == 0, "a dancer pulsing +-10% across a band edge never changes level (10 s)");
        // Approach: a 30% larger radius (or nearer) raises at once.
        {
            const Inputs in = at(20.f, edge * 1.3f);
            const int c = w.update(riggedDetail(in, fb, detailFromTan), riggedDetail(in, fb, detailFromTan, 1.f / kBandMargin),
                                   riggedDetail(in, fb, detailFromTan, kBandMargin), 10.0);
            require(c == 3, "a real approach raises the level in the same frame");
        }
        // Retreat: 30% smaller: not before the hold, then lowered.
        {
            const Inputs in = at(20.f, edge * 0.7f);
            const int raw = riggedDetail(in, fb, detailFromTan);
            const int raise = riggedDetail(in, fb, detailFromTan, 1.f / kBandMargin);
            const int lower = riggedDetail(in, fb, detailFromTan, kBandMargin);
            require(w.update(raw, raise, lower, 10.1) == 3, "a retreat does not lower at once");
            require(w.update(raw, raise, lower, 10.1 + kLowerHoldSec * 0.9) == 3, "nor before the hold");
            require(w.update(raw, raise, lower, 10.1 + kLowerHoldSec + 0.01) == 2, "it lowers after the hold");
        }
        // One agreeing frame restarts the hold.
        WantLOD h;
        h.update(3, 0.0);
        h.update(1, 1.0);
        h.update(3, 1.3);
        require(h.update(1, 1.6) == 3, "an agreeing frame restarts the lowering hold");
        require(h.update(1, 1.6 + kLowerHoldSec) == 1, "then it lowers after a full hold");
        WantLOD first;
        require(first.update(1, 3, 0, 0.0) == 1, "the first decision is LL's level, not a band edge");
    }
    // ---- outfitState ----
    {
        OutfitScan s;
        s.outfit_stable = true; s.rigged_vols = 3; s.vols_at_want = 3; s.faces = 12; s.faces_done = 12;
        require(outfitState(s) == Outfit::AT_WANT, "complete stable outfit at the level: done");
        OutfitScan t = s; t.outfit_stable = false;
        require(outfitState(t) == Outfit::WAITING, "an outfit still changing is not done");
        t = s; t.vols_skin_unknown = 1;
        require(outfitState(t) == Outfit::WAITING, "a mesh whose skin is unknown is not done");
        t = s; t.vols_at_want = 2; t.vols_below = 1;
        require(outfitState(t) == Outfit::WAITING, "a mesh at another level is not done");
        t = s; t.vols_at_want = 2; t.vols_no_asset = 1;
        require(outfitState(t) == Outfit::WAITING, "a mesh without its asset is not done");
        t = s; t.faces_done = 11;
        require(outfitState(t) == Outfit::WAITING, "a face still waiting is not done");
        t = OutfitScan(); t.outfit_stable = true;
        require(outfitState(t) == Outfit::NO_RIGGED, "no rigged mesh: nothing to wait for");
    }
    // ---- WakeHold ----
    {
        WakeHold w;
        require(!w.active(), "idle sweep not held at start");
        require(w.arm(100.0) && w.active(), "an arrival arms it");
        w.lapDone();
        require(w.active(), "still held for the lap after the interrupted one");
        w.lapDone();
        require(!w.active(), "released after that lap");
        require(!w.arm(100.0 + kWakeMinIntervalSec * 0.5) && w.refused == 1, "re-arming is rate-limited");
        require(w.arm(100.0 + kWakeMinIntervalSec + 0.1) && w.arms == 2, "re-armed after the interval");
    }
    // ---- LagStats / SweepMinute ----
    {
        LagStats l;
        l.add(0); l.add(1); l.add(7);
        require(l.n == 3 && l.worst == 7 && l.within1 == 2 && std::fabs(l.avg() - 8.0 / 3.0) < 1e-9, "lag stats");
        SweepMinute m;
        m.frame(true, 32); m.frame(false, 256); m.frame(true, 32); m.frame(true, 32);
        m.lap(536, 17.0); m.lap(100, 3.0);
        require(std::fabs(m.idleFraction() - 0.75) < 1e-9 && std::fabs(m.objsPerFrame() - 88.0) < 1e-9,
                "sweep idle fraction / objects per frame");
        require(std::fabs(m.lapSec() - 10.0) < 1e-9 && std::fabs(m.lapFrames() - 318.0) < 1e-9, "sweep lap averages");
    }
    if (sFailures) { std::printf("%d failure(s)\n", sFailures); return 1; }
    std::printf("ok\n");
    return 0;
}
