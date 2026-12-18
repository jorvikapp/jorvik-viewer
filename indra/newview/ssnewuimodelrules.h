/**
 * @file ssnewuimodelrules.h
 * @brief The model window's rules (decision 27, boards 31 to 31e): each link's distance track, the fee quote's
 *        timing, the settings carried between models, physics by what it does, the problems that stop an upload
 *        and the footer. No viewer types (host-tested by scripts/check/test_newui_model_window.cpp).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SS_NEWUIMODELRULES_H
#define SS_NEWUIMODELRULES_H

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

namespace ssmodel
{
// ---- Distance tracks (board 31) --------------------------------------------------------------------------------
// Each link switches level at its own distance, set by its own size at the default object detail (RenderVolumeLODFactor
// 1.0): full detail to radius / 0.24, medium to / 0.06, low to / 0.03, then lowest. The radius is half the scaled
// diagonal, as LLVOVolume takes a mesh's. The viewer's rounding of the angle (at most 2 %) is not mirrored.

struct Extent
{
    double x = 0, y = 0, z = 0;
};

// A link's size for its distances: its extent in its own frame times its own scale on each axis (the length of each
// row of its 3x3 transform, row vectors as LLMatrix4 takes them), as LLVOVolume takes an object's scale. Never the
// box of its rotated corners, which a rotation makes larger.
inline Extent ownExtent(const Extent& local, const double m[3][3])
{
    auto len = [&m](int r) { return std::sqrt(m[r][0] * m[r][0] + m[r][1] * m[r][1] + m[r][2] * m[r][2]); };
    return { local.x * len(0), local.y * len(1), local.z * len(2) };
}

inline double lodRadius(const Extent& scaled)
{
    return 0.5 * std::sqrt(scaled.x * scaled.x + scaled.y * scaled.y + scaled.z * scaled.z);
}

// Where full detail, medium and low end (metres from the camera).
struct Switches
{
    double high, medium, low;
};

inline Switches switchesFor(double radius)
{
    return { radius / 0.24, radius / 0.06, radius / 0.03 };
}

// The level a link of this radius shows at this distance: 3 High, 2 Medium, 1 Low, 0 Lowest.
inline int lodAt(double distance, double radius)
{
    if (distance <= 0)
    {
        return 3;
    }
    const Switches s = switchesFor(radius);
    if (distance <= s.high)
    {
        return 3;
    }
    if (distance <= s.medium)
    {
        return 2;
    }
    if (distance <= s.low)
    {
        return 1;
    }
    return 0;
}

// The track's far end: the first of 10, 32, 100, 320 and 1000 m that shows a quarter past every link's last switch.
inline double trackEnd(const std::vector<double>& radii)
{
    double farthest = 0;
    for (double r : radii)
    {
        farthest = std::max(farthest, switchesFor(r).low);
    }
    for (double end : { 10.0, 32.0, 100.0, 320.0 })
    {
        if (end >= 1.25 * farthest)
        {
            return end;
        }
    }
    return 1000.0;
}

// Where a distance sits on the track (0..1): closer at the near end, where the levels change fastest.
inline double trackPos(double d, double end)
{
    if (end <= 0)
    {
        return 0;
    }
    const double t = std::log1p(std::max(0.0, d)) / std::log1p(end);
    return std::min(1.0, std::max(0.0, t));
}

inline double trackDistance(double t, double end)
{
    t = std::min(1.0, std::max(0.0, t));
    return std::expm1(t * std::log1p(std::max(0.0, end)));
}

inline std::vector<double> trackTicks(double end)
{
    std::vector<double> ticks;
    for (double v : { 0.0, 1.0, 3.0, 10.0, 32.0, 100.0, 320.0, 1000.0 })
    {
        if (v <= end + 1e-9)
        {
            ticks.push_back(v);
        }
    }
    return ticks;
}

// ---- The fee quote's timing (decision 27, Answered 2026-12-06) -------------------------------------------------
// Asked once when the model is read, then about a second after the last change (the name included: the server
// refuses a name change after a quote), one request at a time. Upload waits for a quote of exactly the current
// settings: an answer for an older generation is never fresh. A failed answer is not asked again until Try again
// (retry) or a change, so nothing resends in a loop.
class QuoteClock
{
public:
    static constexpr double kQuiet = 1.0;

    void read(double now)
    {
        mRead = true;
        ++mGen;
        mDueAt = now;
        mFresh = mFailed = false;
        mHasKey = false; // (what it read is the content from now on: the first quote is not put off by it)
    }
    // What would be uploaded now (a key of the levels' triangles, the hulls, the physics ...): a different key than
    // the last one is a change like a setting's, so a quote of other content is never fresh.
    void content(uint64_t key, double now)
    {
        if (mHasKey && key != mKey)
            changed(now);
        mKey    = key;
        mHasKey = true;
    }
    // The model is let go (another one opens, or none): its quote is forgotten, an answer still out for it is never
    // taken, and the generations keep counting so no older answer matches a later model's request.
    void reset()
    {
        ++mGen;
        mRead = mInFlight = mFresh = mFailed = mHasKey = mHeld = false;
        mDueAt = 0;
    }
    // An upload was tried with the quote: its address is used up, so uploading again needs a new quote. After a
    // failure known not to have charged, it is asked now; after one that went, or may have been charged (`hold`),
    // nothing is asked by itself: only the person's Upload again (resume) or a change to the settings asks.
    void spent(double now, bool hold)
    {
        ++mGen;
        mDueAt = now;
        mFresh = mFailed = false;
        mHeld = hold;
    }
    void resume(double now)
    {
        mHeld = false;
        mDueAt = now;
    }
    bool held() const { return mHeld; }
    void changed(double now)
    {
        ++mGen;
        mDueAt = now + kQuiet;
        mFresh = mFailed = mHeld = false;
    }
    bool due(double now, bool settled) const
    {
        return mRead && settled && !mInFlight && !mFresh && !mFailed && !mHeld && now + 1e-9 >= mDueAt;
    }
    uint32_t send()
    {
        mInFlight = true;
        mSent = mGen;
        return mGen;
    }
    void answered(uint32_t gen, bool ok)
    {
        if (!mInFlight || gen != mSent)
        {
            return; // not the request out now (one forgotten with its model): it ends nothing
        }
        mInFlight = false;
        if (gen != mGen)
        {
            return; // an older generation's answer: the current settings still need theirs
        }
        mFresh = ok;
        mFailed = !ok;
    }
    void retry(double now)
    {
        mFailed = false;
        mDueAt = now;
    }
    bool fresh() const { return mFresh; }
    bool inFlight() const { return mInFlight; }
    bool failed() const { return mFailed; }
    uint32_t generation() const { return mGen; }
    uint32_t sent() const { return mSent; }

private:
    bool mRead = false, mInFlight = false, mFresh = false, mFailed = false, mHasKey = false, mHeld = false;
    uint32_t mGen = 0, mSent = 0;
    uint64_t mKey = 0;
    double mDueAt = 0;
};

// When the engine reads its facts again (the links' boxes, the joints, the problems): not every frame, but after a
// change (load, settings, analysis, a state the uploader reports, as a snapshot of cheap numbers) and until it has
// stayed settled for two pumps, as a level being generated settles.
class FactsGate
{
public:
    static constexpr double kUnsettledEvery = 0.5; // s: while it does not settle, read no more often than this

    void touch()
    {
        mDirty      = true;
        mSettledFor = 0;
        mNextAt     = 0;
    }
    bool want(uint64_t snapshot, double now)
    {
        if (!mHasSnap || snapshot != mSnap)
        {
            mSnap    = snapshot;
            mHasSnap = true;
            touch();
        }
        return mDirty && now + 1e-9 >= mNextAt;
    }
    void read(bool settled, double now)
    {
        if (!settled)
        {
            mSettledFor = 0;
            mNextAt     = now + kUnsettledEvery; // (a model that never settles is not read every frame)
            return;
        }
        mNextAt = 0;
        if (++mSettledFor >= 2)
            mDirty = false;
    }

private:
    bool     mDirty = true, mHasSnap = false;
    int      mSettledFor = 0;
    uint64_t mSnap = 0;
    double   mNextAt = 0;
};
// ---- Settings (board 31) and the ones carried to the other models (board 31d) ----------------------------------

// Collides as: physics chosen by what it does (board 31c).
enum class Collides
{
    LowestDetail,   // physics from the lowest level, the classic default
    Box,            // the cheapest
    ConvexHulls,    // analysed, the closest fit
    File            // a physics model of the builder's own
};

// Advanced (board 31c), in plain words; each row keeps its classic name on pointing (classicNameKey).
struct Advanced
{
    int  shapeFrom = 0;         // the level the hulls are made from (0 Lowest .. 3 High): "Step 1: Pick a physics model"
    int  fit = 1;               // Looser .. Closer, an index into the six Resolution steps (1: Normal)
    int  hullsAtMost = 8;       // "Hulls per Mesh"
    bool closeHoles = true;     // "Fill Mode": Flood (on), Surface Only (off)
    int  pointsPerHull = 32;    // "Vertices per hull" (Simplify: more simplify, fewer points)

    bool operator==(const Advanced& o) const
    {
        return shapeFrom == o.shapeFrom && fit == o.fit && hullsAtMost == o.hullsAtMost && closeHoles == o.closeHoles &&
               pointsPerHull == o.pointsPerHull;
    }
    bool operator!=(const Advanced& o) const { return !(*this == o); }
};

// Where one level of detail below High comes from. triangles 0: the generator's default.
struct LevelChoice
{
    enum Src
    {
        FromFile,       // the level in the model's own file
        Generated,
        SameAsAbove,
        OwnFile         // a file of its own (found beside the model by its name, or loaded)
    } src = Generated;
    int         triangles = 0;
    std::string file;

    bool operator==(const LevelChoice& o) const { return src == o.src && triangles == o.triangles && file == o.file; }
    bool operator!=(const LevelChoice& o) const { return !(*this == o); }
};

struct Settings
{
    std::string name;
    double      scale = 1.0;
    bool        textures = false, skin = true, joints = false, lockScale = false;
    LevelChoice levels[3];      // Medium, Low, Lowest
    Collides    collides = Collides::LowestDetail;
    std::string physicsFile;
    Advanced    adv;
    // #703 (stage 3): the link that goes up first and becomes the root (an index into the links; -1: none picked), the
    // materials that come with the model, and whether they go on at its first rez. Only root changes what is quoted.
    int         root = -1;
    bool        materials = true, putOnFirstRez = true;

    bool operator==(const Settings& o) const
    {
        if (root != o.root || name != o.name || scale != o.scale || textures != o.textures || skin != o.skin || joints != o.joints ||
            lockScale != o.lockScale || collides != o.collides || physicsFile != o.physicsFile || adv != o.adv)
        {
            return false;
        }
        for (int i = 0; i < 3; ++i)
        {
            if (levels[i] != o.levels[i])
            {
                return false;
            }
        }
        return true;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

// Same settings for the other models: the target keeps its name, the levels that come from its own files and its
// physics file; the rest is the first model's. A level that is file-bound in either keeps the target's own, since a
// file of one model is not another's; A file... with no physics file of the target's keeps the target's choice.
inline Settings carried(const Settings& from, const Settings& target)
{
    Settings c = from;
    c.name = target.name;
    c.root = target.root; // a link of one model is not another's
    for (int i = 0; i < 3; ++i)
    {
        const bool mine = target.levels[i].src == LevelChoice::OwnFile || target.levels[i].src == LevelChoice::FromFile;
        const bool theirs = from.levels[i].src == LevelChoice::OwnFile || from.levels[i].src == LevelChoice::FromFile;
        if (mine || theirs)
        {
            c.levels[i] = target.levels[i];
        }
    }
    c.physicsFile = target.physicsFile;
    if (from.collides == Collides::File && target.physicsFile.empty())
    {
        c.collides = target.collides;
    }
    return c;
}

// ---- Physics (board 31c) ---------------------------------------------------------------------------------------

// The classic physics_lod_combo: item n (1..4) is LOD 4 - n, then Cube, Hexagon, User Defined, Bounding Box, From file.
inline int classicPhysicsIndex(Collides c, int shapeFrom, int comboItems)
{
    switch (c)
    {
    case Collides::Box:
        return comboItems - 2;
    case Collides::File:
        return comboItems - 1;
    case Collides::ConvexHulls:
        return 4 - std::min(3, std::max(0, shapeFrom));
    case Collides::LowestDetail:
    default:
        return 4;
    }
}

// Convex hulls before Analyse: the physics is the triangles of the level the hulls would be made from, and the
// physics section says so (finding 9); nothing while analysing or once analysed, nor for the other choices.
inline const char* hullsNoteKey(Collides c, int hulls, bool analysing)
{
    return c == Collides::ConvexHulls && hulls <= 0 && !analysing ? "NewUIModelHullsNotAnalysed" : nullptr;
}

inline bool needsAnalyse(Collides c)
{
    return c == Collides::ConvexHulls;
}

struct DecompParam
{
    const char* name;
    double      value;
};

// The analysis's parameters, by the decomposition library's names.
inline std::vector<DecompParam> decompParams(const Advanced& a)
{
    static const double kResolution[6] = { 200000, 400000, 800000, 1200000, 1600000, 2000000 };
    const int fit = std::min(5, std::max(0, a.fit));
    return { { "Fill Mode", a.closeHoles ? 0.0 : 1.0 },
             { "Voxel Resolution", kResolution[fit] },
             { "Num Hulls", static_cast<double>(a.hullsAtMost) },
             { "Num Vertices", static_cast<double>(a.pointsPerHull) } };
}

// Simplify (board 31c): Less .. More in six steps, the points a hull keeps (fewer is simpler); step 3 is the classic 32.
inline int simplifyPoints(int step)
{
    static const int kPoints[6] = { 256, 128, 64, 32, 16, 8 };
    return kPoints[std::min(5, std::max(0, step))];
}

inline int simplifyStep(int points)
{
    int best = 0;
    for (int step = 1; step < 6; ++step)
    {
        if (std::abs(simplifyPoints(step) - points) < std::abs(simplifyPoints(best) - points))
        {
            best = step;
        }
    }
    return best;
}

// The strings key whose text is an Advanced row's classic name (0 Shape from, 1 Fit, 2 Hulls at most, 3 Close holes,
// 4 Simplify).
inline const char* classicNameKey(int advancedRow)
{
    switch (advancedRow)
    {
    case 0: return "NewUIModelClassicShapeFrom";
    case 1: return "NewUIModelClassicFit";
    case 2: return "NewUIModelClassicHulls";
    case 3: return "NewUIModelClassicCloseHoles";
    case 4: return "NewUIModelClassicSimplify";
    default: return nullptr;
    }
}

// ---- Problems (board 31b) --------------------------------------------------------------------------------------

enum class What
{
    Unreadable,             // the file could not be read
    LevelsDiffer,           // a level's file has faces High does not have
    TooManyVertices,        // a face over the vertex limit
    BadElement,             // an element the importer does not take
    UnknownBones,           // weighted to bones that are not in the skeleton
    TooManyBones,           // weighted to more bones than one mesh may use
    ThinPhysicsTriangles,   // the physics shape has triangles too thin to collide
    PhysicsTooManyVertices, // the physics shape has too many vertices
    NoPermission,           // this account may not upload models
    BadNumbers,             // positions or normals that are not numbers
    NegativeScale,          // a node scaled by a negative amount (the file's faces are turned)
    IncompleteUV,           // texture coordinates missing on some faces
    EmptyLevel,             // a level has no triangles where a lower one has some
    JointsInvalid,          // the file's joint positions cannot be used (switch Joint positions off)
    Other                   // anything else the loader says
};

enum class Section
{
    File,
    Detail,
    Rigging,
    Physics,
    Upload
};

// What the engine reads from LLModelLoader's load state.
enum class LoadState
{
    Ok,
    Parsing,        // ERROR_PARSING and the other load errors
    Materials,      // ERROR_MATERIALS
    VertexOverflow, // ERROR_MODEL + VERTEX_NUMBER_OVERFLOW
    BadElement,     // ERROR_MODEL + BAD_ELEMENT
    OtherError      // any other ERROR_MODEL
};

struct Problem
{
    What                     what = What::Other;
    int                      lod = -1;      // the level it is on (3 High), -1 the model
    int                      count = 0, most = 0;
    std::vector<std::string> names;         // bones, or the link it is on
    std::string              raw;           // Other: the loader's key
};

inline std::optional<Problem> fromLoadState(LoadState s, int lod)
{
    Problem p;
    p.lod = lod;
    switch (s)
    {
    case LoadState::Ok:
        return std::nullopt;
    case LoadState::Materials:
        p.what = What::LevelsDiffer;
        break;
    case LoadState::VertexOverflow:
        p.what = What::TooManyVertices;
        break;
    case LoadState::BadElement:
        p.what = What::BadElement;
        break;
    case LoadState::Parsing:
    case LoadState::OtherError:
    default:
        p.what = What::Unreadable;
        break;
    }
    return p;
}

inline bool startsWith(const std::string& s, const char* prefix)
{
    return s.rfind(prefix, 0) == 0;
}

// One of the loader's warnings (its "Message" key, with [NAME], [COUNT] or [JOINTS], and [MAX]).
inline Problem fromLoaderMessage(const std::string& message, int lod, const std::string& name, int count, int most)
{
    Problem p;
    p.lod = lod;
    p.count = count;
    p.most = most;
    if (startsWith(message, "ParsingError") || message == "UnknownException")
    {
        p.what = What::Unreadable;
    }
    else if (message == "TooManyJoint")
    {
        p.what = What::TooManyBones;
    }
    else if (message == "UnrecognizedJoint" || message == "UnknownJoints")
    {
        p.what = What::UnknownBones;
        if (!name.empty())
        {
            p.names.push_back(name);
        }
    }
    else if (message == "PositionNaN" || message == "NormalsNaN")
    {
        p.what = What::BadNumbers;
    }
    else if (startsWith(message, "NegativeScale"))
    {
        p.what = What::NegativeScale;
    }
    else if (message == "IncompleteTC")
    {
        p.what = What::IncompleteUV;
    }
    else
    {
        p.what = What::Other;
        p.raw = message;
        if (!name.empty())
        {
            p.names.push_back(name);
        }
    }
    return p;
}

// The unknown bones are one problem, with every name once in the order met; the others stay as they are.
inline std::vector<Problem> merged(std::vector<Problem> in)
{
    std::vector<Problem> out;
    int bones = -1;
    for (Problem& p : in)
    {
        if (p.what != What::UnknownBones)
        {
            out.push_back(std::move(p));
            continue;
        }
        if (bones < 0)
        {
            bones = static_cast<int>(out.size());
            Problem first = p;
            first.names.clear();
            out.push_back(first);
        }
        Problem& b = out[bones];
        for (const std::string& n : p.names)
        {
            if (std::find(b.names.begin(), b.names.end(), n) == b.names.end())
            {
                b.names.push_back(n);
            }
        }
        b.count = std::max(b.count, p.count);
    }
    if (bones >= 0)
    {
        out[bones].count = std::max(out[bones].count, static_cast<int>(out[bones].names.size()));
    }
    return out;
}

// Whether a problem stops the upload. The bones stop it only rigged: with Rigging off it uploads unrigged.
inline bool blocks(const Problem& p, bool rigging_on)
{
    switch (p.what)
    {
    case What::UnknownBones:
    case What::TooManyBones:
    case What::JointsInvalid:
        return rigging_on;
    case What::NegativeScale:
    case What::IncompleteUV:
    case What::Other:
        return false;
    default:
        return true;
    }
}

inline Section sectionOf(What w)
{
    switch (w)
    {
    case What::LevelsDiffer:
    case What::TooManyVertices:
    case What::EmptyLevel:
        return Section::Detail;
    case What::UnknownBones:
    case What::TooManyBones:
    case What::JointsInvalid:
        return Section::Rigging;
    case What::ThinPhysicsTriangles:
    case What::PhysicsTooManyVertices:
        return Section::Physics;
    case What::NoPermission:
        return Section::Upload;
    default:
        return Section::File;
    }
}

// What happened ([NAMES], [COUNT], [MOST], [LEVEL], [MODEL] and [RAW] filled by the window).
inline const char* problemKey(What w)
{
    switch (w)
    {
    case What::Unreadable: return "NewUIModelProblemUnreadable";
    case What::LevelsDiffer: return "NewUIModelProblemLevelsDiffer";
    case What::TooManyVertices: return "NewUIModelProblemTooManyVertices";
    case What::BadElement: return "NewUIModelProblemBadElement";
    case What::UnknownBones: return "NewUIModelProblemUnknownBones";
    case What::TooManyBones: return "NewUIModelProblemTooManyBones";
    case What::ThinPhysicsTriangles: return "NewUIModelProblemThinPhysicsTriangles";
    case What::PhysicsTooManyVertices: return "NewUIModelProblemPhysicsTooManyVertices";
    case What::NoPermission: return "NewUIModelProblemNoPermission";
    case What::BadNumbers: return "NewUIModelProblemBadNumbers";
    case What::NegativeScale: return "NewUIModelProblemNegativeScale";
    case What::IncompleteUV: return "NewUIModelProblemIncompleteUV";
    case What::EmptyLevel: return "NewUIModelProblemEmptyLevel";
    case What::JointsInvalid: return "NewUIModelProblemJointsInvalid";
    case What::Other:
    default: return "NewUIModelProblemOther";
    }
}

// What to change in the file; null for a problem that never stops the upload.
inline const char* fixKey(What w)
{
    switch (w)
    {
    case What::Unreadable: return "NewUIModelFixUnreadable";
    case What::LevelsDiffer: return "NewUIModelFixLevelsDiffer";
    case What::TooManyVertices: return "NewUIModelFixTooManyVertices";
    case What::BadElement: return "NewUIModelFixBadElement";
    case What::UnknownBones: return "NewUIModelFixUnknownBones";
    case What::TooManyBones: return "NewUIModelFixTooManyBones";
    case What::ThinPhysicsTriangles: return "NewUIModelFixThinPhysicsTriangles";
    case What::PhysicsTooManyVertices: return "NewUIModelFixPhysicsTooManyVertices";
    case What::NoPermission: return "NewUIModelFixNoPermission";
    case What::BadNumbers: return "NewUIModelFixBadNumbers";
    case What::EmptyLevel: return "NewUIModelFixEmptyLevel";
    case What::JointsInvalid: return "NewUIModelFixJointsInvalid";
    default: return nullptr;
    }
}

// ---- The footer (boards 31, 31b) -------------------------------------------------------------------------------

enum class Gate
{
    Reading,    // the file is still being read
    Working,    // levels, physics or the analysis still settling
    Asking,     // the fee is being worked out
    Blocked,    // a problem stops it
    NoFee,      // the fee could not be asked (Try again)
    MaybeCharged, // the last upload may have been charged: off until Upload again
    Short,      // the fee is more than the balance
    Ready,      // Upload for L$N
    Uploading,
    Done
};

struct GateIn
{
    bool read, settled, uploading, done, permissionKnown;
    int  blocking;
    bool fresh, failed;
    int  fee, balance;
    bool held = false; // the last upload may have been charged (QuoteClock::held, not after a success: done)
};

inline Gate gate(const GateIn& in)
{
    if (in.uploading)
    {
        return Gate::Uploading;
    }
    if (in.done)
    {
        return Gate::Done;
    }
    if (in.held)
    {
        return Gate::MaybeCharged;
    }
    if (!in.read)
    {
        return Gate::Reading;
    }
    if (in.blocking > 0)
    {
        return Gate::Blocked;
    }
    if (!in.settled)
    {
        return Gate::Working;
    }
    if (in.failed)
    {
        return Gate::NoFee;
    }
    if (!in.fresh || !in.permissionKnown || in.fee < 0)
    {
        return Gate::Asking;
    }
    if (in.balance >= 0 && in.fee > in.balance)
    {
        return Gate::Short;
    }
    return Gate::Ready;
}

inline int landImpactShown(double resource_cost)
{
    return static_cast<int>(std::lround(resource_cost));
}

// The part that sets the land impact: 0 Download, 1 Physics, 2 Server (the first on a tie).
inline int largestPart(double download, double physics, double server)
{
    if (download >= physics && download >= server)
    {
        return 0;
    }
    return physics >= server ? 1 : 2;
}

// A level's triangles as a share of High: one decimal below 2 %, else a whole number.
inline std::string share(int tris, int high)
{
    if (high <= 0 || tris <= 0)
    {
        return high > 0 ? "0%" : "";
    }
    const double pct = 100.0 * tris / high;
    char buf[32];
    if (pct < 2.0)
    {
        std::snprintf(buf, sizeof(buf), "%.1f%%", pct);
    }
    else
    {
        std::snprintf(buf, sizeof(buf), "%ld%%", std::lround(pct));
    }
    return buf;
}

// The model's name from its file: no folder, no extension, and no level-of-detail suffix (one, case ignored); never
// empty (a file named only by its suffix keeps it).
inline std::string nameFromFile(const std::string& path, const std::vector<std::string>& lod_suffixes)
{
    const size_t slash = path.find_last_of("/\\");
    std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos && dot > 0)
    {
        base = base.substr(0, dot);
    }
    auto lower = [](std::string s) {
        for (char& ch : s)
        {
            ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
        return s;
    };
    const std::string low = lower(base);
    for (const std::string& suffix : lod_suffixes)
    {
        if (suffix.empty() || suffix.size() >= base.size())
        {
            continue;
        }
        if (low.compare(low.size() - suffix.size(), suffix.size(), lower(suffix)) == 0)
        {
            return base.substr(0, base.size() - suffix.size());
        }
    }
    return base;
}

// The root link: the first name in byte order (capitals before small letters), as the links are uploaded.
inline size_t rootLink(const std::vector<std::string>& labels)
{
    size_t best = 0;
    for (size_t i = 1; i < labels.size(); ++i)
    {
        if (labels[i] < labels[best])
        {
            best = i;
        }
    }
    return best;
}
} // namespace ssmodel

#endif // SS_NEWUIMODELRULES_H
