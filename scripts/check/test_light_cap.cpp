// Fixture for THE 256-LIGHT CUT (scripts/check/checks/light_cap_hysteresis.py): the production light gather's cut
// (llappviewer.cpp, the local lights: its Cand / LightCache records, the sticky cut's state, the hysteresis bonus, the
// per-light loop head, the cached power (the refresh's) and scoring, the cut and its fade, the listed marks -- each cut out by the check and included
// here in production order) over a stand-in light set: per frame each light's key, importance (colour x radius^2 over
// distance^2, the camera still) and presence.
//   HYST    mode 0 (RenderVKLightCutSticky 0, the hard cut): 400 lights for 256 slots, +-5 % importance noise a frame:
//           no light swaps in or out after the first frame (the kept bonus).
//   FADE    mode 0 with RenderVKLightCutFade 0.4: 520 lights drifting +-3 % a frame (a camera flying over a sim): lights
//           do cross the cut, and no drawn light's colour scale moves more than one frame's step; with the fade 0
//           some light switches in one frame (the control: the fade is what bounds it).
//   STICKY  mode 1: 520 lights, a still camera with +-5 % importance noise, the light set churning (a light leaves for
//           1-60 frames at a time), one outsider spiking 3x for a single frame: no change of the cut's membership; a
//           newcomer 2x the weakest member takes a slot
//           after exactly kStickyFrames frames, displacing one member; mode 0 under the same churn does swap (the
//           control).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

typedef float F32;
typedef double F64;
typedef uint8_t U8;
typedef int32_t S32;
typedef uint32_t U32;
typedef uint64_t U64;
template <class T> static T llmax(T a, T b) { return a > b ? a : b; }
template <class T> static T llmin(T a, T b) { return a < b ? a : b; }
template <class T> static T llclamp(T v, T lo, T hi) { return llmin(llmax(v, lo), hi); }
struct LLVector3
{
    F32 mV[3] = {0.f, 0.f, 0.f};
    LLVector3() {}
    LLVector3(F32 x, F32 y, F32 z) { mV[0] = x; mV[1] = y; mV[2] = z; }
    LLVector3 operator-(const LLVector3& o) const { return LLVector3(mV[0] - o.mV[0], mV[1] - o.mV[1], mV[2] - o.mV[2]); }
    F32 magVecSquared() const { return mV[0] * mV[0] + mV[1] * mV[1] + mV[2] * mV[2]; }
    F32 magVec() const { return std::sqrt(magVecSquared()); }
    bool isFinite() const { return std::isfinite(mV[0]) && std::isfinite(mV[1]) && std::isfinite(mV[2]); }
};
struct LLColor3 { F32 mV[3] = {0.f, 0.f, 0.f}; };
struct LLQuaternion { F32 mQ[4] = {0.f, 0.f, 0.f, 1.f}; };
struct LLUUID {};
struct LLDrawable {};
static F64 g_now = 0.0;
struct LLFrameTimer { static F64 getElapsedSeconds() { return g_now; } };
struct FrameInterval { F32 v = 1.f / 60.f; F32 value() const { return v; } } gFrameIntervalSeconds;
struct Settings { std::map<std::string, F64> v; } gSavedSettings;
template <class T> struct LLCachedControl
{
    const char* name;
    T def;
    LLCachedControl(Settings&, const char* n, T d) : name(n), def(d) {}
    operator T() const
    {
        auto it = gSavedSettings.v.find(name);
        return it == gSavedSettings.v.end() ? def : (T)it->second;
    }
};

// ---- the stand-in light set (one entry per light; absent = not a candidate this frame) ----
struct LightIn { U64 key = 0; F32 imp = 1.f; bool present = true; };
static std::vector<LightIn> g_in;
static size_t g_cap = 256;
struct LightOut { bool kept = false, listed = false; F32 fade = 1.f; };
static std::vector<LightOut> g_out;
static std::set<U64> g_members;   // (sticky: the cut's membership, held slots included)
static U32 g_challenges = 0;
static bool g_reset = false;
static U32 g_sticky_frames = 0;   // (the production kStickyFrames, read from the cut's own constants)
static LLDrawable g_dr;

static void gatherFrame()
{
    const size_t light_cap = g_cap;
    const LLVector3 lorigin(0.f, 0.f, 0.f);
    const bool origin_moved = false;
    struct LightCache;
#include R_CAND
    static std::vector<Cand> cands;
    cands.clear();
#include R_CACHE
    static std::vector<LightCache> lflat;
    static U32 lframe = 0;
    ++lframe;
#include R_STICKY
#include R_DIAG
    g_sticky_frames = kStickyFrames;
#include R_BONUS
    if (g_reset) { lflat.clear(); s_sticky.clear(); ++s_sticky_gen; g_reset = false; }
    while (lflat.size() < g_in.size()) { lflat.emplace_back(); lflat.back().dr = &g_dr; lflat.back().born = lframe; }
    U32 prev_kept = 0;
    for (size_t i = 0; i < lflat.size(); ++i)
    {
        LightCache& lc = lflat[i];
#include R_LOOP_HEAD
        (void)returned;
        if (!g_in[i].present) continue;   // (not a candidate: left the set / switched off this frame)
        // the light: radius 1, at 1 m from the camera, its colour carrying the importance (raw = sqrt(c2) s^2 / d2)
        lc.key = g_in[i].key;
        lc.light = true;
        lc.s = 1.f;
        lc.c2 = g_in[i].imp * g_in[i].imp;
#include R_POWER
        lc.pos = LLVector3(1.f, 0.f, 0.f);
        const F32 s = lc.s;
        LLDrawable* dr = lc.dr;
#include R_SCORE
    }
#include R_ORDER
#include R_CUT
#include R_LIST
    g_out.assign(lflat.size(), LightOut());
    for (size_t i = 0; i < lflat.size(); ++i) g_out[i] = LightOut{lflat[i].kept, lflat[i].listed, lflat[i].fade};
    g_members.clear();
    for (const auto& kv : s_sticky) g_members.insert(kv.first);
    g_challenges = s_lcd.st_challenge;
    (void)prev_kept; (void)sticky_out; (void)n_fade_cut; (void)stayed; (void)swapped_in;
}

static int fails = 0;
#define FAIL(...) do { std::printf(__VA_ARGS__); std::printf("\n"); ++fails; } while (0)

static void begin(size_t n, U32 sticky, F64 fade_secs)
{
    gSavedSettings.v["RenderVKLightCutSticky"] = sticky;
    gSavedSettings.v["RenderVKLightCutFade"] = fade_secs;
    g_in.assign(n, LightIn());
    for (size_t i = 0; i < n; ++i) g_in[i].key = 1000 + i;
    g_reset = true;
    g_now = 0.0;
}
static void step() { gatherFrame(); g_now += 1.0 / 60.0; }

// HYST: mode 0, +-5 % noise: swaps into the kept set after the first frame
static int hysteresis()
{
    std::mt19937 rng(1113);
    std::lognormal_distribution<F32> ln(0.f, 0.3f);
    std::uniform_real_distribution<F32> noise(-0.05f, 0.05f);
    begin(400, 0, 0.0);
    std::vector<F32> base(400);
    for (F32& b : base) b = ln(rng);
    int swaps = 0;
    for (int f = 0; f < 200; ++f)
    {
        std::vector<bool> was(g_out.size());
        for (size_t i = 0; i < g_out.size(); ++i) was[i] = g_out[i].kept;
        for (size_t i = 0; i < 400; ++i) g_in[i].imp = base[i] * (1.f + noise(rng));
        step();
        if (f > 0)
            for (size_t i = 0; i < 400; ++i) swaps += g_out[i].kept && !was[i];
    }
    return swaps;
}

// FADE: mode 0, the importance drifting: (swaps after the first frame, the largest one-frame change of a drawn scale)
static std::pair<int, F32> fadeRun(F64 fade_secs)
{
    std::mt19937 rng(1115);
    std::lognormal_distribution<F32> ln(0.f, 0.5f);
    std::uniform_real_distribution<F32> drift(-0.03f, 0.03f);
    begin(520, 0, fade_secs);
    std::vector<F32> imp(520);
    for (F32& v : imp) v = ln(rng);
    int swaps = 0;
    F32 jump = 0.f;
    std::vector<F32> drawn(520, 0.f);
    for (int f = 0; f < 600; ++f)
    {
        std::vector<bool> was(520, false);
        for (size_t i = 0; i < g_out.size(); ++i) was[i] = g_out[i].kept;
        for (size_t i = 0; i < 520; ++i) { imp[i] *= 1.f + drift(rng); g_in[i].imp = imp[i]; }
        step();
        for (size_t i = 0; i < 520; ++i)
        {
            const F32 now = g_out[i].listed ? g_out[i].fade : 0.f;
            if (f > 0)
            {
                swaps += g_out[i].kept && !was[i];
                jump = std::max(jump, std::fabs(now - drawn[i]));
            }
            drawn[i] = now;
        }
    }
    return {swaps, jump};
}

// STICKY: a still camera, +-5 % noise, the light set churning; a 2x newcomer at frame 300
struct StickyResult { int swaps = 0; int entrant_frame = -1; U32 challenges = 0; };
static StickyResult stickyRun(U32 mode)
{
    std::mt19937 rng(1116);
    std::lognormal_distribution<F32> ln(0.f, 0.5f);
    std::uniform_real_distribution<F32> noise(-0.05f, 0.05f), u01(0.f, 1.f);
    std::uniform_int_distribution<int> away_len(1, 60);
    const size_t n = 520;
    begin(n + 1, mode, 0.4);
    std::vector<F32> base(n + 1);
    for (F32& b : base) b = ln(rng);
    std::vector<int> away(n + 1, 0);
    const size_t entrant = n;
    g_in[entrant].present = false;
    StickyResult r;
    const U32 challenges0 = g_challenges;
    std::set<U64> before;
    std::vector<bool> was(n + 1, false);
    for (int f = 0; f < 600; ++f)
    {
        if (f == 300)
        {
            // 2x the weakest light of the cut
            F32 weakest = 1e30f;
            for (size_t i = 0; i < n; ++i)
                if (g_out[i].kept) weakest = std::min(weakest, base[i]);
            base[entrant] = 2.f * weakest;
        }
        for (size_t i = 0; i < n + 1; ++i)
        {
            if (i == entrant) { g_in[i].present = f >= 300; }
            else if (away[i] > 0) { --away[i]; g_in[i].present = false; }
            else if (u01(rng) < 0.004f) { away[i] = away_len(rng); g_in[i].present = false; }
            else g_in[i].present = true;
            g_in[i].imp = base[i] * (1.f + noise(rng));
        }
        // a ONE-frame spike: the strongest outsider at 3x for frame 200 only (a single-frame swap must not happen)
        if (f == 200)
        {
            size_t best = n;
            for (size_t i = 0; i < n; ++i)
                if (g_in[i].present && !g_out[i].kept && !g_members.count(g_in[i].key) && (best == n || base[i] > base[best]))
                    best = i;
            if (best < n) g_in[best].imp *= 3.f;
        }
        for (size_t i = 0; i < g_out.size(); ++i) was[i] = g_out[i].kept;
        step();
        const U64 ekey = g_in[entrant].key;
        if (mode != 0)
        {
            if (f > 0)
                for (U64 k : g_members)
                    if (!before.count(k))
                    {
                        if (k == ekey) { if (r.entrant_frame < 0) r.entrant_frame = f; }
                        else ++r.swaps;
                    }
            before = g_members;
        }
        else if (f > 0)
        {
            for (size_t i = 0; i < n; ++i) r.swaps += g_out[i].kept && !was[i] && g_in[i].present;
        }
    }
    r.challenges = g_challenges - challenges0;
    return r;
}

int main()
{
    const int h = hysteresis();
    if (h != 0) FAIL("HYST: mode 0 swapped %d lights over 199 frames of +-5%% importance noise (want 0)", h);
    const auto fade = fadeRun(0.4);
    const F32 step_max = (1.f / 60.f) / 0.4f;
    if (fade.first == 0) FAIL("FADE: no light crossed the cut -- the case no longer exercises the fade");
    if (fade.second > step_max + 1e-5f)
        FAIL("FADE: a drawn light's colour scale jumped %.3f in one frame (want <= %.3f)", fade.second, step_max);
    const auto hard = fadeRun(0.0);
    if (hard.second < 1.f) FAIL("FADE: with the fade off no light switched in one frame -- the control is not the cut");
    const StickyResult st = stickyRun(1);
    const U32 sticky_frames = g_sticky_frames;
    if (st.swaps != 0)
        FAIL("STICKY: %d changes of the cut's membership on a still camera with +-5%% noise and the set churning "
             "(want 0)", st.swaps);
    if (st.entrant_frame != int(300 + sticky_frames - 1))
        FAIL("STICKY: a 2x brighter newcomer took a slot at frame %d (want %u: after kStickyFrames %u frames)",
             st.entrant_frame, 300 + sticky_frames - 1, sticky_frames);
    if (st.challenges != 1) FAIL("STICKY: the newcomer displaced %u members (want 1)", st.challenges);
    const StickyResult legacy = stickyRun(0);
    if (legacy.swaps == 0) FAIL("STICKY: mode 0 does not churn under the same set churn -- the control is blind");
    std::printf("hyst %d, fade swaps %d jump %.4f (hard %.2f), sticky swaps %d entrant %d, mode 0 swaps %d\n", h,
                fade.first, fade.second, hard.second, st.swaps, st.entrant_frame, legacy.swaps);
    return fails ? 1 : 0;
}
