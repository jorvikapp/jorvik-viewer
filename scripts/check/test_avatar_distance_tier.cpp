// Fixture for the per-avatar distance tier (#1617; scripts/check/checks/avatar_distance_tier.py): the production
// LLVOAvatar::vkUpdateReducedTier and LLVOAvatar::shouldImpostor (cut from llvoavatar.cpp) compiled over stand-ins
// for the avatar, its drawable, the settings, the camera and the startup state. Each case places one avatar at a
// camera distance with a pixel-area rank and runs the tier for 3 s of frames (the hysteresis settles), then reads it.
//   NEAR     "Simplify avatars beyond" 64 m on, no count cap: an avatar at 0 / 2 / 63.99 / 64 m keeps full detail
//            whatever its pixel-area rank (the #1617 report: a small nearby avatar ranked behind four large distant
//            ones went reduced -- the distance preference had become a count of avatars ranked by pixel area).
//   FAR      ... at 64.01 / 120 m: reduced.
//   GATES    the preference off, the friends-only render mode, or before STATE_STARTED: no distance reduction.
//   RANK     the user's own count cap (RenderAvatarMaxNonImpostors) still applies by rank.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>

typedef float F32;
typedef double F64;
typedef int32_t S32;
typedef uint32_t U32;
typedef int64_t S64;
template <class T> static T llmax(T a, T b) { return a > b ? a : b; }
template <class T> static T llmin(T a, T b) { return a < b ? a : b; }
template <class T> static T llclamp(T v, T lo, T hi) { return llmin(llmax(v, lo), hi); }

struct LLVector3d { F64 x = 0, y = 0, z = 0; };
static F64 dist_vec_squared(const LLVector3d& a, const LLVector3d& b)
{
    return (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z);
}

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

enum { AV_RENDER_NORMALLY = 0, AV_RENDER_ONLY_SHOW_FRIENDS = 2 };
enum EStartupState { STATE_LOGIN_WAIT = 1, STATE_STARTED = 20 };
static EStartupState gStartup = STATE_STARTED;
struct LLStartUp { static EStartupState getStartupState() { return gStartup; } };
struct AgentCamera { LLVector3d cam; LLVector3d getCameraPositionGlobal() const { return cam; } } gAgentCamera;

struct LLDrawable { F32 mDistanceWRTCamera = 0.f; };
struct DrawablePtr
{
    LLDrawable* p = nullptr;
    bool notNull() const { return p != nullptr; }
    bool isNull() const { return p == nullptr; }
    LLDrawable* operator->() const { return p; }
};

struct LLVOAvatar
{
    static U32 sMaxNonImpostors;
    static bool sLimitNonImpostors;
    LLDrawable drawable;
    DrawablePtr mDrawable;
    LLVector3d pos;
    U32 mVisibilityRank = 1;
    bool mVKReduced = false;
    F32 mVKReducedPending = 0.f;
    F64 mVKReducedLastT = -1.0;
    S64 mVKAnimBucket = -1;
    bool isDead() const { return false; }
    bool isSelf() const { return false; }
    bool isUIAvatar() const { return false; }
    bool isControlAvatar() const { return false; }
    bool isVisuallyMuted() const { return false; }
    LLVector3d getPositionGlobal() const { return pos; }
    bool shouldImpostor(const F32 rank_factor);
    void vkUpdateReducedTier(F64 now);
};
U32 LLVOAvatar::sMaxNonImpostors = 0;
bool LLVOAvatar::sLimitNonImpostors = false;

#include FN_FILE

static int fails = 0;

// The tier of an avatar `dist` metres from the camera at pixel-area rank `rank` after 3 s of frames.
static bool tier(F64 dist, U32 rank)
{
    LLVOAvatar a;
    a.mDrawable.p = &a.drawable;
    a.drawable.mDistanceWRTCamera = (F32)dist;
    gAgentCamera.cam = LLVector3d{1000.0, 2000.0, 30.0};
    a.pos = LLVector3d{1000.0 + dist, 2000.0, 30.0};
    a.mVisibilityRank = rank;
    for (int f = 0; f <= 300; ++f) a.vkUpdateReducedTier(10.0 + f * 0.01);
    return a.mVKReduced;
}

static void expect(const char* what, F64 dist, U32 rank, bool want)
{
    const bool got = tier(dist, rank);
    if (got != want)
    {
        std::printf("%s: an avatar at %.2f m, pixel-area rank %u is %s (want %s)\n", what, dist, rank,
                    got ? "REDUCED" : "full", want ? "reduced" : "full");
        ++fails;
    }
}

int main()
{
    gSavedSettings.v = {{"RenderVKReducedAvatars", 1}, {"RenderVKReducedAvatarDistance", 0},
                        {"AutoTuneImpostorByDistEnabled", 1}, {"AutoTuneImpostorFarAwayDistance", 64},
                        {"RenderAvatarComplexityMode", AV_RENDER_NORMALLY}};
    LLVOAvatar::sLimitNonImpostors = false;
    LLVOAvatar::sMaxNonImpostors = 0;
    // NEAR: within the radius, full whatever the rank (the #1617 wearer ranked 7th by area behind 4 large far avatars)
    for (F64 d : {0.0, 2.0, 63.99, 64.0})
        for (U32 rank : {1u, 7u, 40u}) expect("NEAR", d, rank, false);
    // FAR
    for (F64 d : {64.01, 120.0})
        for (U32 rank : {1u, 7u}) expect("FAR", d, rank, true);
    // GATES
    gSavedSettings.v["AutoTuneImpostorByDistEnabled"] = 0;
    expect("GATES (preference off)", 120.0, 1, false);
    gSavedSettings.v["AutoTuneImpostorByDistEnabled"] = 1;
    gSavedSettings.v["RenderAvatarComplexityMode"] = AV_RENDER_ONLY_SHOW_FRIENDS;
    expect("GATES (friends only)", 120.0, 1, false);
    gSavedSettings.v["RenderAvatarComplexityMode"] = AV_RENDER_NORMALLY;
    gStartup = STATE_LOGIN_WAIT;
    expect("GATES (before STATE_STARTED)", 120.0, 1, false);
    gStartup = STATE_STARTED;
    // RANK: the user's count cap (3 fully rendered) still reduces by rank, near or not
    LLVOAvatar::sLimitNonImpostors = true;
    LLVOAvatar::sMaxNonImpostors = 3;
    expect("RANK (inside the count cap)", 10.0, 2, false);
    expect("RANK (past the count cap)", 10.0, 9, true);
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
