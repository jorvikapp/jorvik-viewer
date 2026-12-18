/**
 * @file llcrossingkeep.cpp
 * @brief Deferred kills across region crossings (avatars keep their assets). See header. #607
 */

#include "llviewerprecompiledheaders.h"

#include "llcrossingkeep.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <unordered_map>
#include <vector>

#include "llagent.h"
#include "llagentcamera.h"
#include "llcircuit.h"
#include "llcontrolavatar.h"
#include "llcrossingtrace.h"
#include "llframetimer.h"
#include "llmemorygovernor.h"
#include "llselectmgr.h"
#include "llviewercontrol.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerregion.h"
#include "llvoavatarself.h"
#include "llworld.h"
#include "llworldclock.h"
#include "slarrivalkeep.h"
#include "slheldkills.h"
#include "vkgfx/llvulkancontext.h"

namespace
{
    // Hard cap on pending (deferred) kills. A crossing moves one avatar + its attachments
    // (dozens of prims at most) per crossing avatar; 512 covers a busy crowd. Overflow
    // applies the kill at once (counted), so nothing is ever held unbounded.
    constexpr size_t kMaxPending   = 512;
    // Our own crossing (slarrivalkeep.h): the region resets everything it sent us, every prim
    // an avatar wears included (a busy region: thousands). Entries are ~100 bytes.
    constexpr size_t kMaxPendingArrival = 4096;
    // A KillObject message is logged (with its sender) when it kills avatars this long after
    // our own CrossedRegion, or deferred any under the arrival rule.
    constexpr F64    kKillLogAfterCrossS = 15.0;
    // PRE (slarrivalkeep.h) needs our avatar moving within this long: region-cross
    // interpolation zeroes the velocity after 1 s of predicted crossing (llviewerobject.cpp).
    constexpr F64    kMovingLatchS = 2.0;
    // Kill -> re-create churn window and the time-to-rezzed watch. Bounded maps.
    constexpr F64    kChurnWindowS = 60.0;
    constexpr size_t kMaxRecent    = 4096;
    constexpr F64    kRezWatchS    = 180.0;
    constexpr size_t kMaxRezWatch  = 512;
    constexpr F64    kLookAheadS   = 1.0;    // velocity look-ahead for the edge test
    constexpr F64    kProbeAcrossM = 2.0;    // probe this far across an edge
    // #850 adaptive near-edge grace: observed handoff durations (re-key latency of edge
    // deferrals; kill -> re-create time of edge deferrals that expired) over the last
    // kGraceObsMax handoffs / kGraceObsAgeS seconds; grace = headroom x the longest.
    constexpr size_t kGraceObsMax   = 32;
    constexpr F64    kGraceObsAgeS  = 600.0;
    constexpr F64    kGraceHeadroom = 1.25;
    // #1172 kills held while the world is frozen: an entry per killed object (a prim each,
    // so a few hundred per avatar at worst). Overflow applies the kill at once. A worn
    // object's kill not joined by its wearer's within kWornWaitS was a plain detach.
    constexpr size_t kMaxHeld       = 4096;
    constexpr F64    kWornWaitS     = 1.0;

    // K_OBJECT: a plain object (no avatar, no animesh), deferred only under the arrival rule.
    enum Kind : U8 { K_SELF_ATTACH = 0, K_SELF_VEHICLE, K_AVATAR, K_ATTACH, K_ANIMESH, K_VEHICLE, K_OBJECT, K_COUNT };
    const char* kKindName[K_COUNT] = { "self_attach", "self_vehicle", "avatar", "attach", "animesh", "vehicle", "object" };
    // C_SELF_EDGE (#850): our own vehicle killed by the agent region near a connected edge
    // (the vehicle is handed over before its riders): short grace, promoted to C_SELF when
    // CrossedRegion arrives.
    // C_ARRIVAL_PRE / C_ARRIVAL: our own crossing's region-side reset (slarrivalkeep.h).
    enum Cls : U8 { C_NONE = 0, C_SELF, C_CERTAIN, C_EDGE, C_SELF_EDGE, C_ARRIVAL_PRE, C_ARRIVAL };

    // Snapshot slots (LLCrossingKeep::Snapshot::v)
    enum Ctr
    {
        S_DEF_SELF = 0, S_DEF_CERTAIN, S_DEF_EDGE, S_REKEYED, S_EXPIRED, S_GONE, S_OVERFLOW, S_PRESSURE,
        S_IMM_AVATAR, S_IMM_ATTACH, S_CHURN_AVATAR, S_CHURN_OTHER, S_REKEY_MS, S_REZ_N, S_REZ_MS, S_IMM_SELF,
        S_IMM_SELF_VEHICLE,     // #850 own vehicle (any prim) killed by the agent region, applied at once
        S_DEF_SELF_VEH_EDGE,    // #850 ... deferred on the edge rule
        S_DEF_ARRIVAL,          // deferred under the arrival rule (our own crossing)
        S_RESENT,               // deferred kill cancelled: the killing sim sent the object again
        S_ARR_EXPIRED,          // arrival-rule deferral applied at its deadline (not re-sent)
        S_COUNT
    };
    static_assert(S_COUNT <= 24, "LLCrossingKeep::Snapshot holds 24 counters");

    // The killing sim (host), the object's local id there and (#1172) the kill's packet id.
    // A deferred or held kill is applied only to an object still under (host, local id): one
    // the sim re-keyed meanwhile (another region or local id) is not that kill's object any more.
    using KillKey = SLKillKey;
    static_assert(SLHeldKills::PACKET_ID_RANGE == LL_MAX_OUT_PACKET_ID, "packet ids wrap at LL_MAX_OUT_PACKET_ID");

    bool keyMatches(const KillKey& key, const LLViewerObject* objectp)
    {
        const LLViewerRegion* r = objectp->getRegion();
        return r && objectp->mLocalID == key.local_id
               && r->getHost().getAddress() == key.ip && r->getHost().getPort() == key.port;
    }

    struct Pending
    {
        KillKey key;
        F64  t0 = 0.0, deadline = 0.0;  // t0 = the kill
        LLUUID anchor;          // the avatar / linkset root this kill rides on
        Cls  cls = C_NONE;
        Kind kind = K_AVATAR;
    };
    // t = kill applied; t_first = the original kill (deferred t0, = t if immediate);
    // edge = an expired near-edge deferral (its re-create times a handoff, #850).
    struct Recent { F64 t; bool avatar; F64 t_first; bool edge; };
    struct RezWatch { F64 t_kill, t_create; };
    // Our own crossing's deferrals, from the first until none is pending (one INFO line).
    struct ArrivalTally
    {
        U32 deferred[K_COUNT] = {}, resent[K_COUNT] = {}, rekeyed[K_COUNT] = {}, expired[K_COUNT] = {};
        U32 pre = 0, promoted = 0, pre_lapsed = 0, gone = 0, pressure = 0, overflow = 0;
        F64 t_first = -1.0, t_last = -1.0, keep_ms_sum = 0.0, keep_ms_max = 0.0;
        U32 keep_n = 0;
        std::string senders;        // region labels, comma separated (a few)
    };
    // One KillObject message (process_kill_object brackets it).
    struct KillMsg
    {
        bool open = false;
        LLViewerRegion* sender = nullptr;   // only while the message is processed
        U32 ip = 0, port = 0;
        U32 applied[K_COUNT] = {}, deferred[K_COUNT] = {};
        U32 arrival = 0;
        // our avatar near an edge toward the sender / any connected edge (computed once)
        S8 edgeToSender = -1, edgeAny = -1;
    };
    struct State
    {
        std::unordered_map<LLUUID, Pending>  pending;
        SLHeldKills                          held;      // #1172 until the thaw
        std::unordered_map<LLUUID, Recent>   recent;    // killed (applied) avatar-class objects
        std::unordered_map<LLUUID, RezWatch> rez;       // re-created avatars waiting to rez
        U64 ctr[S_COUNT] = {};
        U64 kindDeferred[K_COUNT] = {};
        size_t peak = 0;
        F64 rekeyMaxMs = 0.0;
        F64 nextPrune = 0.0;
        F64 nextLog = 0.0;
        U64 loggedAt[S_COUNT] = {};
        std::deque<std::pair<F64, F64>> graceObs;   // #850 (observed at, handoff seconds)
        F64  ownVehKillT = -1.0;                     // #850 last own-vehicle root kill from the agent region
        bool ownVehKillDeferred = false;
        F64 graceLogged = -1.0;                      // last edge grace logged
        // Our own crossing (slarrivalkeep.h): the last CrossedRegion, its AgentMovementComplete,
        // the region we left and the one we entered (hosts).
        F64 crossT = -1.0, amcT = -1.0;
        U32 oldIp = 0, oldPort = 0, newIp = 0, newPort = 0;
        ArrivalTally arr;
        KillMsg msg;
        size_t arrivalLive = 0;     // pending entries of the arrival classes (their own cap)
        F64 agentMovingT = -1.0;    // last frame our avatar (or its vehicle) moved
    };
    State& S() { static State s; return s; }

    F64 now() { return LLFrameTimer::getElapsedSeconds(); }

    bool enabled()
    {
        static LLCachedControl<bool> on(gSavedSettings, "SLCrossingKeep", true);
        return on;
    }

    // An avatar seated on the linkset under root that accept(const LLVOAvatar*) takes.
    // Avatars are children of their seat prim: the root or one of its child prims.
    template <typename Accept>
    bool linksetSeats(LLViewerObject* root, Accept accept)
    {
        for (LLViewerObject* c : root->getChildren())
        {
            if (LLVOAvatar* av = c->asAvatar())
            {
                if (accept(av)) return true;
                continue;
            }
            for (LLViewerObject* g : c->getChildren())
            {
                LLVOAvatar* av = g->asAvatar();
                if (av && accept(av)) return true;
            }
        }
        return false;
    }

    bool linksetCarriesAvatar(LLViewerObject* root, bool& self)
    {
        self = false;
        if (isAgentAvatarValid() && gAgentAvatarp->getParent() && gAgentAvatarp->getRootEdit() == root)
        {
            self = true;
            return true;
        }
        // Another avatar seated on this linkset. Only moving linksets cross; a parked one
        // never needs this.
        if (root->getVelocity().magVecSquared() < 0.25f) return false;
        return linksetSeats(root, [](const LLVOAvatar*) { return true; });
    }

    // The object the keep decision is made on (avatar or linkset root) and its kind.
    LLViewerObject* anchorOf(LLViewerObject* o, Kind& kind)
    {
        if (LLVOAvatar* av = o->asAvatar())
        {
            if (av->isControlAvatar() || av->isSelf()) return nullptr;   // ours is never killed
            kind = K_AVATAR;
            return av;
        }
        if (LLVOAvatar* av = o->getAvatarAncestor())
        {
            if (av->isControlAvatar()) return nullptr;
            kind = av->isSelf() ? K_SELF_ATTACH : K_ATTACH;
            return av;
        }
        LLViewerObject* root = o->getRootEdit();
        if (!root) return nullptr;
        bool self = false;
        if (linksetCarriesAvatar(root, self))
        {
            kind = self ? K_SELF_VEHICLE : K_VEHICLE;
            return root;
        }
        if (root->getControlAvatar())
        {
            kind = K_ANIMESH;
            return root;
        }
        return nullptr;
    }

    // #1172: what the frozen picture keeps when the sim kills it: another avatar, anything it
    // wears (only along with its wearer's kill: expireDetaches), a linkset another avatar
    // sits on (parked too). Not plain objects: one the user derezzes or that expires leaves
    // the picture as usual (and arrivals still appear).
    bool keptByFreeze(LLViewerObject* o)
    {
        auto other_avatar = [](const LLVOAvatar* av) { return !av->isSelf() && !av->isControlAvatar(); };
        if (LLVOAvatar* av = o->asAvatar()) return other_avatar(av);
        if (LLVOAvatar* av = o->getAvatarAncestor()) return other_avatar(av);
        LLViewerObject* root = o->getRootEdit();
        return root && linksetSeats(root, other_avatar);
    }

    // Near an edge of `region` with a CONNECTED region across it (the one that would send
    // the re-keying update), looking ahead along the current horizontal velocity. target:
    // only that region counts as across (null: any connected one).
    bool nearEdgeTo(LLViewerObject* anchor, LLViewerRegion* region, const LLViewerRegion* target)
    {
        static LLCachedControl<F32> margin_m(gSavedSettings, "SLCrossingKeepEdgeMargin", 16.f);
        LLWorld* world = LLWorld::getInstance();
        const LLVector3d pos = anchor->getPositionGlobal();
        const LLVector3d org = region->getOriginGlobal();
        const F64 w = (F64)region->getWidth();
        LLViewerObject* mover = anchor->getParent() ? anchor->getRootEdit() : anchor;   // seated: the vehicle moves
        const LLVector3 vel = mover ? mover->getVelocity() : LLVector3::zero;
        const F64 speed = std::sqrt((F64)vel.mV[VX] * vel.mV[VX] + (F64)vel.mV[VY] * vel.mV[VY]);
        const F64 margin = (F64)llmax((F32)margin_m, 0.f) + speed * kLookAheadS;
        const F64 lx = pos.mdV[VX] - org.mdV[VX], ly = pos.mdV[VY] - org.mdV[VY];
        const F64 cx = llclamp(lx, 0.0, w), cy = llclamp(ly, 0.0, w);

        auto probe = [&](F64 x, F64 y) -> bool
        {
            LLViewerRegion* r = world->getRegionFromPosGlobal(LLVector3d(org.mdV[VX] + x, org.mdV[VY] + y, pos.mdV[VZ]));
            return r && r != region && (!target || r == target);
        };
        if (lx <= margin && probe(-kProbeAcrossM, cy)) return true;
        if (w - lx <= margin && probe(w + kProbeAcrossM, cy)) return true;
        if (ly <= margin && probe(cx, -kProbeAcrossM)) return true;
        if (w - ly <= margin && probe(cx, w + kProbeAcrossM)) return true;
        const F64 ax = lx + vel.mV[VX] * kLookAheadS, ay = ly + vel.mV[VY] * kLookAheadS;
        if ((ax < 0.0 || ax > w || ay < 0.0 || ay > w) && probe(ax, ay)) return true;
        return false;
    }

    bool nearEdgeToConnected(LLViewerObject* anchor, LLViewerRegion* region)
    {
        return nearEdgeTo(anchor, region, nullptr);
    }

    // Our avatar (or the vehicle it sits on) moves horizontally (slarrivalkeep.h PRE).
    bool agentMoving()
    {
        if (!isAgentAvatarValid()) return false;
        LLViewerObject* mover = gAgentAvatarp->getParent() ? gAgentAvatarp->getRootEdit() : gAgentAvatarp.get();
        const LLVector3 vel = mover ? mover->getVelocity() : LLVector3::zero;
        const F64 speed = std::sqrt((F64)vel.mV[VX] * vel.mV[VX] + (F64)vel.mV[VY] * vel.mV[VY]);
        return speed >= SLArrivalKeep::kMovingMps;
    }

    bool withinNetworkDrawDistance(LLViewerObject* anchor)
    {
        const LLVector3d d = anchor->getPositionGlobal() - gAgent.getPositionGlobal();
        const F64 dd = (F64)gAgentCamera.getNetworkDrawDistance();
        return d.mdV[VX] * d.mdV[VX] + d.mdV[VY] * d.mdV[VY] <= dd * dd;
    }

    bool underPressure()
    {
        if (LLMemoryGovernor::isEnabled() && LLMemoryGovernor::getState() != LLMemoryGovernor::COMFORTABLE) return true;
        return LLVulkanContext::instance().vramSummary().mode >= 2u;   // VRAM ladder in its reserve
    }

    F64 graceMax()
    {
        static LLCachedControl<F32> max_s(gSavedSettings, "SLCrossingKeepGraceMaxSeconds", 12.f);
        return (F64)llmax((F32)max_s, 0.f);
    }

    // #850: near-edge grace. A region handoff freezes the object 0.5-10 s, ~1 s typical;
    // a fixed short grace killed (and later re-created) everything whose handoff took
    // longer. Base = SLCrossingKeepGraceSeconds; with SLCrossingKeepAdaptiveGrace it rises
    // to headroom x the longest recently observed handoff, up to SLCrossingKeepGraceMaxSeconds.
    F64 edgeGrace(State& s, F64 t)
    {
        static LLCachedControl<F32> edge_s(gSavedSettings, "SLCrossingKeepGraceSeconds", 6.f);
        static LLCachedControl<bool> adaptive(gSavedSettings, "SLCrossingKeepAdaptiveGrace", true);
        const F64 base = (F64)llmax((F32)edge_s, 0.f);
        while (!s.graceObs.empty() && (s.graceObs.size() > kGraceObsMax || t - s.graceObs.front().first > kGraceObsAgeS))
            s.graceObs.pop_front();
        if (!adaptive || s.graceObs.empty()) return base;
        F64 longest = 0.0;
        for (const auto& o : s.graceObs) longest = llmax(longest, o.second);
        return llclamp(longest * kGraceHeadroom, base, llmax(base, graceMax()));
    }

    F64 graceFor(State& s, Cls c, F64 t)
    {
        static LLCachedControl<F32> certain_s(gSavedSettings, "SLCrossingKeepCertainGraceSeconds", 20.f);
        static LLCachedControl<F32> self_edge_s(gSavedSettings, "SLCrossingKeepOwnVehicleEdgeSeconds", 3.f);
        if (c == C_EDGE) return edgeGrace(s, t);
        if (c == C_SELF_EDGE) return (F64)llclamp((F32)self_edge_s, 0.f, 10.f);
        return (F64)llmax((F32)certain_s, 0.f);
    }

    // Classes exempt from the RAM / VRAM pressure flush (our own avatar's things).
    bool isSelfClass(Cls c) { return c == C_SELF || c == C_SELF_EDGE; }
    bool isArrivalClass(Cls c) { return c == C_ARRIVAL_PRE || c == C_ARRIVAL; }

    // Every removal from pending goes through here (the arrival classes keep their own count).
    void erasePending(State& s, std::unordered_map<LLUUID, Pending>::iterator it)
    {
        if (isArrivalClass(it->second.cls) && s.arrivalLive) --s.arrivalLive;
        s.pending.erase(it);
    }

    SLArrivalKeep::Params arrivalParams()
    {
        static LLCachedControl<F32> grace_s(gSavedSettings, "SLCrossingKeepArrivalGraceSeconds", 6.f);
        SLArrivalKeep::Params p;
        p.grace_s = (F64)llclamp((F32)grace_s, 0.f, 30.f);
        return p;
    }

    SLArrivalKeep::Class toArrival(Cls c)
    {
        return c == C_ARRIVAL_PRE ? SLArrivalKeep::Class::Pre
                                  : (c == C_ARRIVAL ? SLArrivalKeep::Class::Arrival : SLArrivalKeep::Class::None);
    }

    bool hostIs(U32 ip, U32 port, U32 want_ip, U32 want_port)
    {
        return want_ip != 0 && ip == want_ip && port == want_port;
    }

    // The killing sim is the region we left or entered in our last crossing.
    bool inCrossing(const State& s, U32 ip, U32 port)
    {
        return hostIs(ip, port, s.oldIp, s.oldPort) || hostIs(ip, port, s.newIp, s.newPort);
    }

    void noteSender(ArrivalTally& a, const std::string& label)
    {
        if (label.empty() || a.senders.find(label) != std::string::npos || a.senders.size() > 160) return;
        if (!a.senders.empty()) a.senders += ", ";
        a.senders += label;
    }

    // "avatar=3 attach=120 object=4" for the non-zero kinds; "none" if all are zero.
    std::string kindCounts(const U32 (&v)[K_COUNT])
    {
        std::string o;
        for (int k = 0; k < K_COUNT; ++k)
        {
            if (!v[k]) continue;
            if (!o.empty()) o += ' ';
            o += llformat("%s=%u", kKindName[k], v[k]);
        }
        return o.empty() ? std::string("none") : o;
    }

    U32 sumKinds(const U32 (&v)[K_COUNT])
    {
        U32 n = 0;
        for (U32 x : v) n += x;
        return n;
    }

    // The anchor (avatar / root) of pending kills came back (re-sent or re-keyed): what it
    // wears / its other prims follow it, so they wait the certain grace for their own re-send.
    void anchorBack(State& s, const LLUUID& id, F64 t)
    {
        const F64 certain = graceFor(s, C_CERTAIN, t);
        for (auto& kv : s.pending)
        {
            if (kv.second.anchor != id || kv.first == id) continue;
            if (kv.second.cls == C_EDGE)
            {
                kv.second.cls = C_CERTAIN;
                kv.second.deadline = llmax(kv.second.deadline, kv.second.t0 + certain);
            }
            else if (isArrivalClass(kv.second.cls))
            {
                kv.second.cls = C_ARRIVAL;
                kv.second.deadline = llmax(kv.second.deadline, kv.second.t0 + certain);
            }
        }
    }

    // A pending kill ended because the object is kept (re-sent / re-keyed): counters.
    void noteKept(State& s, const Pending& p, F64 t, bool resent)
    {
        const F64 ms = (t - p.t0) * 1000.0;
        if (resent) ++s.ctr[S_RESENT];
        if (!isArrivalClass(p.cls)) return;
        ArrivalTally& a = s.arr;
        if (resent) ++a.resent[p.kind];
        else ++a.rekeyed[p.kind];
        a.keep_ms_sum += ms;
        a.keep_ms_max = llmax(a.keep_ms_max, ms);
        ++a.keep_n;
        a.t_last = t;
    }

    // A deferred kill (#607 / own crossing) whose object the killing sim sent again under the
    // same (host, local id), in a packet sent after the kill: the sim reset what it had sent us
    // and re-sent it. Keep the object; without this the deadline applies the kill to the
    // object just refreshed (onRekey only sees a new local id or region). True = cancelled.
    bool voidPending(State& s, std::unordered_map<LLUUID, Pending>::iterator it, const SLObjectUpdateStamp& update)
    {
        if (!SLHeldKills::voids(it->second.key, update)) return false;
        const F64 t = now();
        const Pending p = it->second;
        const LLUUID id = it->first;
        erasePending(s, it);
        noteKept(s, p, t, true);
        anchorBack(s, id, t);
        LL_DEBUGS("CrossingKeep") << "deferred kill of " << kKindName[p.kind] << " " << id << " cancelled: sent again after "
                                  << llformat("%.0f", (t - p.t0) * 1000.0) << " ms" << LL_ENDL;
        return true;
    }

    // Logs and resets the arrival tally once no arrival deferral is pending.
    void maybeLogArrival(State& s, F64 t)
    {
        ArrivalTally& a = s.arr;
        if (a.t_first < 0.0 || t - a.t_last < 1.0) return;
        if (s.arrivalLive) return;
        const U32 deferred = sumKinds(a.deferred), resent = sumKinds(a.resent), rekeyed = sumKinds(a.rekeyed);
        std::string rel = "no crossing";
        const bool crossing = s.crossT >= 0.0 && std::fabs(a.t_first - s.crossT) <= 30.0;
        if (crossing)
        {
            rel = llformat("first kill %+.1f s rel CrossedRegion", a.t_first - s.crossT);
        }
        else if (!a.deferred[K_AVATAR] && deferred < 10 && !a.pressure && !a.overflow)
        {
            a = ArrivalTally();   // a few objects deferred while moving along a border: not worth a line
            return;
        }
        LL_INFOS("CrossingKeep") << "own crossing (" << rel << ", from " << (a.senders.empty() ? std::string("?") : a.senders)
                                 << "): deferred " << deferred << " [" << kindCounts(a.deferred) << "] (" << a.pre
                                 << " before CrossedRegion, " << a.promoted << " promoted at it) -> kept "
                                 << (resent + rekeyed) << " (re-sent same local id " << resent << " [" << kindCounts(a.resent)
                                 << "], new local id / region " << rekeyed << " [" << kindCounts(a.rekeyed) << "]; after avg "
                                 << llformat("%.0f", a.keep_n ? a.keep_ms_sum / a.keep_n : 0.0) << " max "
                                 << llformat("%.0f", a.keep_ms_max) << " ms), expired " << sumKinds(a.expired) << " ["
                                 << kindCounts(a.expired) << "] (" << a.pre_lapsed << " with no crossing), gone " << a.gone
                                 << ", applied at once: pressure " << a.pressure << " overflow " << a.overflow << LL_ENDL;
        a = ArrivalTally();
    }

    void observeHandoff(State& s, F64 t, F64 seconds, const char* what)
    {
        if (seconds <= 0.0) return;
        s.graceObs.emplace_back(t, llmin(seconds, llmax(graceMax(), 0.1)));
        const F64 g = edgeGrace(s, t);
        if (s.graceLogged < 0.0 || std::fabs(g - s.graceLogged) >= 1.0)
        {
            LL_INFOS("CrossingKeep") << "near-edge grace " << llformat("%.1f", s.graceLogged < 0.0 ? 0.0 : s.graceLogged)
                                     << " -> " << llformat("%.1f", g) << " s (" << what << " " << llformat("%.1f", seconds)
                                     << " s; " << s.graceObs.size() << " handoffs observed)" << LL_ENDL;
            s.graceLogged = g;
        }
    }

    void prune(State& s, F64 t);

    // Applied kill bookkeeping (churn watch). t_first = the original kill time; edge = an
    // expired near-edge deferral.
    void noteKilledAt(LLViewerObject* objectp, F64 t_first, bool edge)
    {
        if (!objectp) return;
        Kind kind = K_AVATAR;
        if (!anchorOf(objectp, kind)) return;
        State& s = S();
        const bool avatar = objectp->asAvatar() != nullptr;
        if (avatar) ++s.ctr[S_IMM_AVATAR];
        else if (kind == K_ATTACH || kind == K_SELF_ATTACH) ++s.ctr[S_IMM_ATTACH];
        if (s.recent.size() >= kMaxRecent) prune(s, now());
        if (s.recent.size() < kMaxRecent) s.recent[objectp->getID()] = Recent{ now(), avatar, t_first, edge };
    }

    // The deferred kill is applied now: the same tail as process_kill_object.
    void applyKill(LLViewerObject* objectp, F64 t_first, bool edge)
    {
        const LLUUID id = objectp->getID();
        noteKilledAt(objectp, t_first, edge);
        gObjectList.killObject(objectp);
        LLObjectSignaledAnimationMap::instance().erase(id);
        LLSelectMgr::getInstance()->removeObjectFromSelections(id);
    }

    void prune(State& s, F64 t)
    {
        for (auto it = s.recent.begin(); it != s.recent.end();)
            it = (t - it->second.t > kChurnWindowS) ? s.recent.erase(it) : std::next(it);
        for (auto it = s.rez.begin(); it != s.rez.end();)
            it = (t - it->second.t_create > kRezWatchS) ? s.rez.erase(it) : std::next(it);
        // #1172: held kills of objects already gone (their region dropped, their avatar or
        // root killed with them) -- a long freeze through teleports must not fill the cap.
        s.held.eraseIf([](const LLUUID& id)
            {
                LLViewerObject* o = gObjectList.findObject(id);
                return !o || o->isDead();
            });
    }

    // #1172: a held kill applies as process_kill_object would have, to an object still under
    // the killing key.
    bool applyHeldKill(const LLUUID& id, const SLHeldKills::Held& h)
    {
        LLViewerObject* objectp = gObjectList.findObject(id);
        if (!objectp || objectp->isDead()) return false;   // gone, or died with its avatar / root
        if (!keyMatches(h.key, objectp)) return false;      // re-keyed meanwhile
        applyKill(objectp, h.t_first, false);
        return true;
    }

    // #1172, while frozen: a worn object's kill stays held only along with its wearer's (the
    // sim kills both when the wearer leaves). One whose wearer's kill does not join it within
    // kWornWaitS was a plain detach: it applies now.
    void expireDetaches(State& s)
    {
        for (const auto& d : s.held.takeDetaches(now(), kWornWaitS))
        {
            applyHeldKill(d.first, d.second);
        }
    }

    // #1172: every held kill applies once the world thaws, or at once under RAM / VRAM
    // pressure while frozen (the picture gives way before memory does).
    void applyAllHeld(State& s, const char* why)
    {
        const SLHeldKills::list_t due = s.held.takeAll();
        size_t applied = 0;
        for (const auto& d : due)
        {
            if (applyHeldKill(d.first, d.second)) ++applied;
        }
        LL_INFOS("WorldClock") << why << ": applied " << applied << " of " << due.size() << " held kill(s)" << LL_ENDL;
    }

    // #1172: hold objectp's kill (key; t_first = the original kill) until the thaw. False = not
    // held, the caller applies it: the world runs, the frozen picture does not keep objectp
    // (keptByFreeze), or the cap / RAM / VRAM pressure refuses a new hold.
    bool holdKill(State& s, LLViewerObject* objectp, const KillKey& key, F64 t_first)
    {
        if (!objectp || objectp->isDead() || !LLWorldClock::isFrozen() || !keptByFreeze(objectp)) return false;
        const LLUUID& id = objectp->getID();
        // killed again while held: the hold stays, with the kill the sim sent last
        const bool fresh = !s.held.contains(id);
        if (fresh && underPressure()) return false;
        LLVOAvatar* wearer = objectp->asAvatar() ? nullptr : objectp->getAvatarAncestor();
        if (!s.held.hold(id, key, t_first, wearer ? wearer->getID() : LLUUID::null, kMaxHeld)) return false;
        if (fresh && objectp->asAvatar())
        {
            LL_INFOS("WorldClock") << "frozen: holding the kill of avatar " << id << " until the thaw" << LL_ENDL;
        }
        return true;
    }

    void maybeLog(State& s, F64 t)
    {
        if (t < s.nextLog) return;
        s.nextLog = t + 30.0;
        if (std::equal(std::begin(s.ctr), std::end(s.ctr), std::begin(s.loggedAt))) return;
        std::copy(std::begin(s.ctr), std::end(s.ctr), std::begin(s.loggedAt));
        LL_INFOS("CrossingKeep") << LLCrossingKeep::statsLine() << LL_ENDL;
    }
}

namespace LLCrossingKeep
{

bool deferKill(LLViewerObject* objectp, LLViewerRegion* sender_region, U32 local_id, U32 sender_ip, U32 sender_port,
               U32 packet_id)
{
    if (!objectp || objectp->isDead() || !sender_region || !enabled()) return false;
    State& s = S();
    if (s.pending.count(objectp->getID())) return true;   // duplicate kill: already deferred

    Kind kind = K_AVATAR;
    LLViewerObject* anchor = anchorOf(objectp, kind);
    if (!anchor)
    {
        // our avatar, an animesh's avatar, what an animesh wears: never deferred
        if (objectp->asAvatar() || objectp->getAvatarAncestor()) return false;
        anchor = objectp->getRootEdit();   // a plain object: only the arrival rule below
        if (!anchor) return false;
        kind = K_OBJECT;
    }

    Cls cls = C_NONE;
    if (kind == K_SELF_ATTACH || kind == K_SELF_VEHICLE)
    {
        // A real detach / derez comes from the region we are in. A kill from the region we
        // left (after AgentMovementComplete moved us), from the old region mid-handoff, or
        // during a teleport is the losing side of the re-key race. Temp attachments really
        // do go away on teleport.
        const bool handoff = LLCrossingTrace::awaitingMovementComplete();
        const bool tp = gAgent.getTeleportState() != LLAgent::TELEPORT_NONE;
        const bool temp = objectp->isTempAttachment() && !LLCrossingTrace::active();
        if (!temp && (sender_region != gAgent.getRegion() || handoff || tp)) cls = C_SELF;
        if (cls == C_NONE && kind == K_SELF_VEHICLE)
        {
            // #850: the vehicle is handed to the next region before its riders, so the agent
            // region kills our vehicle a moment BEFORE CrossedRegion: applied at once, that
            // unseats us and re-seats us when the new region re-sends it. Defer it briefly,
            // but only near an edge with a connected region across it (an ejection / derez
            // mid-region must still apply promptly), and only for the vehicle (never our
            // attachments). CrossedRegion or the new region's update ends the wait.
            static LLCachedControl<bool> own_vehicle_edge(gSavedSettings, "SLCrossingKeepOwnVehicleEdge", true);
            const bool root = objectp == anchor;
            const bool near_edge = own_vehicle_edge && nearEdgeToConnected(anchor, sender_region);
            if (near_edge) cls = C_SELF_EDGE;
            if (root)
            {
                s.ownVehKillT = now();
                s.ownVehKillDeferred = near_edge;
                LL_INFOS("CrossingKeep") << "own vehicle " << anchor->getID() << " killed by the agent region "
                                         << LLCrossingTrace::regionLabel(sender_region) << ": "
                                         << (near_edge ? "deferred (near a connected edge, waiting for the crossing)"
                                                       : (own_vehicle_edge ? "applied now (not near a connected edge)"
                                                                           : "applied now (SLCrossingKeepOwnVehicleEdge off)"))
                                         << LL_ENDL;
            }
            if (!near_edge) ++s.ctr[S_IMM_SELF_VEHICLE];
        }
        if (cls == C_NONE) { ++s.ctr[S_IMM_SELF]; return false; }
    }
    else if (kind == K_OBJECT)
    {
        // a plain object: the #607 rules (another object's crossing) do not apply
    }
    else if (anchor->getRegion() && anchor->getRegion() != sender_region)
    {
        cls = C_CERTAIN;   // its avatar / root already re-keyed to the new region
    }
    else if (withinNetworkDrawDistance(anchor) && nearEdgeToConnected(anchor, sender_region))
    {
        cls = C_EDGE;
    }

    const F64 t = now();
    if (cls == C_NONE)
    {
        // Our own crossing: the region-side reset of what it sent us (slarrivalkeep.h).
        SLArrivalKeep::Inputs in;
        in.teleporting = gAgent.getTeleportState() != LLAgent::TELEPORT_NONE;
        in.plain_object = kind == K_OBJECT;
        LLViewerRegion* agent_region = gAgent.getRegion();
        in.sender_is_agent_region = sender_region == agent_region;
        KillMsg& m = s.msg;
        const bool same_msg = m.open && m.sender == sender_region;
        if (isAgentAvatarValid() && agent_region && !in.teleporting)
        {
            // computed once per KillObject message (the agent and the sender are the same)
            in.agent_moving = s.agentMovingT >= 0.0 && t - s.agentMovingT <= kMovingLatchS;
            if (in.sender_is_agent_region)
            {
                if (!same_msg || m.edgeAny < 0) m.edgeAny = nearEdgeToConnected(gAgentAvatarp, agent_region) ? 1 : 0;
                in.agent_near_connected_edge = m.edgeAny > 0;
            }
            else
            {
                if (!same_msg || m.edgeToSender < 0) m.edgeToSender = nearEdgeTo(gAgentAvatarp, agent_region, sender_region) ? 1 : 0;
                in.agent_near_edge_to_sender = m.edgeToSender > 0;
            }
        }
        in.since_crossed = s.crossT >= 0.0 ? t - s.crossT : -1.0;
        in.since_amc = (s.crossT >= 0.0 && s.amcT >= s.crossT) ? t - s.amcT : -1.0;
        in.sender_in_crossing = inCrossing(s, sender_ip, sender_port);
        const SLArrivalKeep::Class ac = SLArrivalKeep::classify(in, arrivalParams());
        if (ac == SLArrivalKeep::Class::Pre) cls = C_ARRIVAL_PRE;
        else if (ac == SLArrivalKeep::Class::Arrival) cls = C_ARRIVAL;
    }
    const bool arrival = isArrivalClass(cls);

    if (cls == C_NONE || (!isSelfClass(cls) && underPressure()))
    {
        if (cls != C_NONE) ++s.ctr[S_PRESSURE];
        if (arrival) { ++s.arr.pressure; s.arr.t_last = t; if (s.arr.t_first < 0.0) s.arr.t_first = t; }
        return false;
    }
    // Separate caps: a crossing's reset (thousands of worn prims) must not starve the #607 /
    // #850 deferrals of our own attachments and vehicle, nor they it.
    if (arrival ? s.arrivalLive >= kMaxPendingArrival : s.pending.size() - s.arrivalLive >= kMaxPending)
    {
        ++s.ctr[S_OVERFLOW];
        if (arrival) { ++s.arr.overflow; s.arr.t_last = t; if (s.arr.t_first < 0.0) s.arr.t_first = t; }
        return false;
    }

    Pending& p = s.pending[objectp->getID()];
    p.key = KillKey{ local_id, sender_ip, sender_port, packet_id };
    p.t0 = t;
    p.deadline = arrival ? SLArrivalKeep::deadline(toArrival(cls), t, arrivalParams()) : t + graceFor(s, cls, t);
    p.anchor = anchor->getID(); p.cls = cls; p.kind = kind;
    if (arrival) ++s.arrivalLive;
    s.peak = llmax(s.peak, s.pending.size());
    ++s.ctr[arrival ? S_DEF_ARRIVAL : (cls == C_SELF ? S_DEF_SELF : (cls == C_SELF_EDGE ? S_DEF_SELF_VEH_EDGE
                                          : (cls == C_CERTAIN ? S_DEF_CERTAIN : S_DEF_EDGE)))];
    ++s.kindDeferred[kind];
    if (s.msg.open) ++s.msg.deferred[kind];
    if (arrival)
    {
        ArrivalTally& a = s.arr;
        if (a.t_first < 0.0) a.t_first = t;
        a.t_last = t;
        ++a.deferred[kind];
        if (cls == C_ARRIVAL_PRE) ++a.pre;
        noteSender(a, LLCrossingTrace::regionLabel(sender_region));
        if (s.msg.open) ++s.msg.arrival;
    }
    LL_DEBUGS("CrossingKeep") << "deferred kill of " << kKindName[kind] << " " << objectp->getID()
                              << " local " << local_id << " from " << LLCrossingTrace::regionLabel(sender_region)
                              << (cls == C_EDGE ? " (edge)" : (cls == C_CERTAIN ? " (anchor re-keyed)"
                                          : (cls == C_SELF_EDGE ? " (own vehicle, edge)"
                                          : (cls == C_ARRIVAL_PRE ? " (own crossing, before CrossedRegion)"
                                          : (cls == C_ARRIVAL ? " (own crossing)" : " (self)"))))) << LL_ENDL;
    return true;
}

void noteKilled(LLViewerObject* objectp)
{
    State& s = S();
    if (s.msg.open && objectp)
    {
        Kind kind = K_OBJECT;
        if (!anchorOf(objectp, kind)) kind = K_OBJECT;   // plain, or an animesh's parts
        ++s.msg.applied[kind];
    }
    noteKilledAt(objectp, now(), false);
}

void onRekey(LLViewerObject* objectp)
{
    State& s = S();
    if (s.pending.empty() || !objectp) return;
    auto it = s.pending.find(objectp->getID());
    if (it == s.pending.end()) return;
    const F64 t = now();
    const F64 ms = (t - it->second.t0) * 1000.0;
    // #850: one observation per handoff: the anchor itself (avatar / linkset root), not each
    // of its attachments or prims.
    if (it->second.cls == C_EDGE && it->second.anchor == it->first) observeHandoff(s, t, ms / 1000.0, "re-keyed after");
    s.ctr[S_REKEYED]++;
    s.ctr[S_REKEY_MS] += (U64)ms;
    s.rekeyMaxMs = llmax(s.rekeyMaxMs, ms);
    const LLUUID id = it->first;
    noteKept(s, it->second, t, false);
    erasePending(s, it);
    // The anchor moved: its attachments / children still pending are now certain to follow.
    anchorBack(s, id, t);
}

void onCreated(LLViewerObject* objectp)
{
    State& s = S();
    if (s.recent.empty() || !objectp) return;
    auto it = s.recent.find(objectp->getID());
    if (it == s.recent.end()) return;
    const F64 t = now();
    if (it->second.edge && it->second.avatar)   // one per handoff: the avatar, not its parts
    {
        // #850: an expired near-edge deferral came back: the handoff took this long from
        // the original kill. Implausibly long gaps (logout + relog) are not handoffs.
        const F64 handoff = t - it->second.t_first;
        if (handoff <= 1.5 * graceMax()) observeHandoff(s, t, handoff, "re-created after kill, handoff");
    }
    if (it->second.avatar)
    {
        ++s.ctr[S_CHURN_AVATAR];
        if (s.rez.size() < kMaxRezWatch) s.rez[objectp->getID()] = RezWatch{ it->second.t, t };
        LL_INFOS("CrossingKeep") << "avatar " << objectp->getID() << " re-created "
                                 << llformat("%.0f", (t - it->second.t) * 1000.0) << " ms after its kill" << LL_ENDL;
    }
    else
    {
        ++s.ctr[S_CHURN_OTHER];
    }
    s.recent.erase(it);
}

void onAvatarFullyLoaded(LLVOAvatar* avatarp)
{
    State& s = S();
    if (s.rez.empty() || !avatarp) return;
    auto it = s.rez.find(avatarp->getID());
    if (it == s.rez.end()) return;
    const F64 t = now();
    const F64 ms = (t - it->second.t_create) * 1000.0;
    ++s.ctr[S_REZ_N];
    s.ctr[S_REZ_MS] += (U64)ms;
    LL_INFOS("CrossingKeep") << "re-created avatar " << avatarp->getID() << " fully rezzed "
                             << llformat("%.1f", ms / 1000.0) << " s after re-create ("
                             << llformat("%.1f", (t - it->second.t_kill)) << " s after its kill)" << LL_ENDL;
    s.rez.erase(it);
}

void tick()
{
    State& s = S();
    const F64 t = now();
    if (t >= s.nextPrune)
    {
        s.nextPrune = t + 5.0;
        prune(s, t);
    }
    maybeLog(s, t);
    maybeLogArrival(s, t);
    if (agentMoving()) s.agentMovingT = t;
    if (!s.held.empty())   // #1172
    {
        if (!LLWorldClock::isFrozen()) applyAllHeld(s, "thawed");
        else if (underPressure()) applyAllHeld(s, "memory pressure while frozen");
        else expireDetaches(s);
    }
    if (s.pending.empty()) return;

    bool any_other = false;
    for (const auto& kv : s.pending) if (!isSelfClass(kv.second.cls)) { any_other = true; break; }
    const bool pressure = any_other && underPressure();
    const bool off = !enabled();

    // #850: near-edge deadlines follow the grace in force now (it can rise while pending).
    const F64 edge_grace = edgeGrace(s, t);
    std::vector<std::pair<LLUUID, Pending>> due;
    for (auto& kv : s.pending)
    {
        if (kv.second.cls == C_EDGE) kv.second.deadline = llmax(kv.second.deadline, kv.second.t0 + edge_grace);
        if (off || t >= kv.second.deadline || (pressure && !isSelfClass(kv.second.cls))) due.push_back(kv);
    }
    for (const auto& d : due) erasePending(s, s.pending.find(d.first));

    for (const auto& d : due)
    {
        const Pending& p = d.second;
        LLViewerObject* objectp = gObjectList.findObject(d.first);
        const bool arrival = isArrivalClass(p.cls);
        if (!objectp || objectp->isDead())
        {
            ++s.ctr[S_GONE];   // its region went, or its avatar / root was killed with it
            if (arrival) { ++s.arr.gone; s.arr.t_last = t; }
            continue;
        }
        if (!keyMatches(p.key, objectp))
        {
            ++s.ctr[S_REKEYED];   // re-keyed by a path that did not report it
            if (arrival) noteKept(s, p, t, false);
            continue;
        }
        // #1172: frozen, a deferral that ran out waits for the thaw like any other kill
        if (holdKill(s, objectp, p.key, p.t0))
        {
            continue;
        }
        ++s.ctr[(t >= p.deadline) ? S_EXPIRED : S_PRESSURE];
        if (arrival)
        {
            s.arr.t_last = t;
            if (t >= p.deadline)
            {
                ++s.ctr[S_ARR_EXPIRED];
                ++s.arr.expired[p.kind];
                if (p.cls == C_ARRIVAL_PRE) ++s.arr.pre_lapsed;
            }
            else
            {
                ++s.arr.pressure;
            }
        }
        if (p.cls == C_SELF_EDGE && p.anchor == d.first)
        {
            LL_INFOS("CrossingKeep") << "own vehicle " << d.first << " kill applied after "
                                     << llformat("%.1f", t - p.t0) << " s: no crossing followed" << LL_ENDL;
        }
        LL_DEBUGS("CrossingKeep") << "applying deferred kill of " << kKindName[p.kind] << " " << d.first
                                  << " after " << llformat("%.0f", (t - p.t0) * 1000.0) << " ms" << LL_ENDL;
        applyKill(objectp, p.t0, p.cls == C_EDGE && t >= p.deadline);
    }
}

void onCrossedRegion(U32 dest_ip, U32 dest_port)
{
    State& s = S();
    const F64 t = now();
    const F64 kill_t = s.ownVehKillT;
    s.ownVehKillT = -1.0;   // reported once (LLCrossingTrace::onCrossedRegion ran first)
    // Our own crossing: the region we leave (still the agent region here) and the one we enter.
    s.crossT = t;
    s.amcT = -1.0;
    const LLViewerRegion* from = gAgent.getRegion();
    s.oldIp = from ? from->getHost().getAddress() : 0;
    s.oldPort = from ? from->getHost().getPort() : 0;
    s.newIp = dest_ip;
    s.newPort = dest_port;
    if (s.pending.empty()) return;
    const F64 certain = graceFor(s, C_SELF, t);
    const SLArrivalKeep::Params ap = arrivalParams();
    U32 n = 0, promoted = 0;
    F64 first_pre = t;
    for (auto& kv : s.pending)
    {
        Pending& p = kv.second;
        if (p.cls == C_ARRIVAL_PRE)
        {
            const bool in = inCrossing(s, p.key.ip, p.key.port);
            if (SLArrivalKeep::promote(SLArrivalKeep::Class::Pre, in) == SLArrivalKeep::Class::Arrival)
            {
                p.cls = C_ARRIVAL;
                p.deadline = llmax(p.deadline, SLArrivalKeep::deadline(SLArrivalKeep::Class::Arrival, p.t0, ap));
                first_pre = llmin(first_pre, p.t0);
                ++promoted;
            }
            continue;
        }
        if (p.cls != C_SELF_EDGE) continue;
        p.cls = C_SELF;
        p.deadline = llmax(p.deadline, p.t0 + certain);
        ++n;
    }
    if (promoted)
    {
        s.arr.promoted += promoted;
        LL_INFOS("CrossingKeep") << "CrossedRegion: " << promoted << " kill(s) deferred before it (from "
                                 << s.arr.senders << ", first " << llformat("%.1f", t - first_pre)
                                 << " s before) now wait up to " << llformat("%.1f", ap.grace_s)
                                 << " s from the kill for the region to send them again" << LL_ENDL;
    }
    if (n)
    {
        LL_INFOS("CrossingKeep") << "CrossedRegion: " << n << " deferred own-vehicle kill(s) now wait for the new region"
                                 << " (deferred " << llformat("%.1f", kill_t >= 0.0 ? t - kill_t : 0.0)
                                 << " s before the crossing)" << LL_ENDL;
    }
}

bool anyPending()
{
    return !S().pending.empty();
}

void onResent(const LLUUID& id, U32 sender_ip, U32 sender_port, U32 packet_id)
{
    State& s = S();
    if (s.pending.empty()) return;
    const auto it = s.pending.find(id);
    if (it == s.pending.end()) return;
    // Not applied to the object yet (it goes through the object cache), so no older-packet
    // drop to check: the packet order against the kill is the proof.
    SLObjectUpdateStamp update;
    update.accepted = true;
    update.ip = sender_ip;
    update.port = sender_port;
    update.packet = packet_id;
    voidPending(s, it, update);
}

void onAgentMovementComplete()
{
    State& s = S();
    if (s.crossT >= 0.0 && s.amcT < s.crossT) s.amcT = now();
}

void beginKillMessage(LLViewerRegion* sender_region, U32 sender_ip, U32 sender_port)
{
    State& s = S();
    s.msg = KillMsg();
    s.msg.open = true;
    s.msg.sender = sender_region;
    s.msg.ip = sender_ip;
    s.msg.port = sender_port;
}

void endKillMessage(U32 unknown_local_ids)
{
    State& s = S();
    KillMsg m = s.msg;
    s.msg = KillMsg();
    if (!m.open) return;
    const U32 avatars = m.applied[K_AVATAR] + m.deferred[K_AVATAR];
    const U32 total = sumKinds(m.applied) + sumKinds(m.deferred);
    const F64 t = now();
    const bool after_cross = s.crossT >= 0.0 && t - s.crossT <= kKillLogAfterCrossS;
    // Kills that matter for our own crossing (and any mass avatar kill), with the sender:
    // whether the region we enter or the one we leave resets what it sent us.
    const bool worth = avatars >= 3 || (after_cross && (avatars > 0 || total + unknown_local_ids >= 10))
                     || (m.arrival > 0 && (avatars > 0 || m.arrival >= 10));
    if (!worth) return;
    const LLViewerRegion* agent_region = gAgent.getRegion();
    std::string role = (m.sender && m.sender == agent_region) ? "agent region" : "neighbour";
    if (hostIs(m.ip, m.port, s.newIp, s.newPort)) role += ", entered in our last crossing";
    else if (hostIs(m.ip, m.port, s.oldIp, s.oldPort)) role += ", left in our last crossing";
    const std::string when = s.crossT >= 0.0 ? llformat("%+.1f s rel our last CrossedRegion", t - s.crossT)
                                             : std::string("no crossing yet");
    LL_INFOS("CrossingKeep") << "KillObject from " << LLCrossingTrace::regionLabel(m.sender) << " (" << role << "; "
                             << when << "): applied [" << kindCounts(m.applied) << "] deferred ["
                             << kindCounts(m.deferred) << "] (" << m.arrival << " under the own-crossing rule), unknown local ids "
                             << unknown_local_ids << LL_ENDL;
}

std::string ownVehicleKillBefore(F64 window_s)
{
    const State& s = S();
    if (s.ownVehKillT < 0.0) return std::string();
    const F64 dt = now() - s.ownVehKillT;
    if (dt > window_s) return std::string();
    char b[96];
    std::snprintf(b, sizeof(b), "own_vehicle_kill=%+.0fms(%s)", -dt * 1000.0,
                  s.ownVehKillDeferred ? "deferred, edge" : "applied now");
    return b;
}

bool holdForFreeze(LLViewerObject* objectp, U32 local_id, U32 sender_ip, U32 sender_port, U32 packet_id)
{
    return holdKill(S(), objectp, KillKey{ local_id, sender_ip, sender_port, packet_id }, now());
}

void onFullUpdate(LLViewerObject* objectp, LLMessageSystem* msg)
{
    State& s = S();
    if (!objectp || (s.pending.empty() && s.held.empty())) return;
    const auto pit = s.pending.find(objectp->getID());
    const bool pending = pit != s.pending.end();
    if (!pending && !s.held.contains(objectp->getID())) return;
    // What voids a deferred or held kill: a live update the object accepted
    // (processUpdateMessage drops an older packet before it records the packet id), sent by
    // the killing sim after the kill (slheldkills.h). A cache load (no msg) never does.
    SLObjectUpdateStamp update;
    update.from_cache = !msg;
    if (msg)
    {
        update.ip = msg->getSenderIP();
        update.port = msg->getSenderPort();
        update.packet = msg->getCurrentRecvPacketID();
        update.accepted = !objectp->isDead() && objectp->getLatestRecvPacketID() == update.packet;
    }
    // A deferred kill (#607 / own crossing) whose object the killing sim sent again under the
    // same (host, local id): the sim reset what it had sent us and re-sent it. Keep it; without
    // this the deadline applies the kill to the object just refreshed (onRekey only sees a new
    // local id or region).
    if (pending) voidPending(s, pit, update);
    if (s.held.empty() || !s.held.contains(objectp->getID())) return;
    // Voided for an avatar, what it wore waits for it again: what the sim sends again comes
    // back (its own update), and what it does not (re-rezzed under new ids, as after a
    // teleport) applies as a detach once kWornWaitS has passed (expireDetaches).
    if (!s.held.onUpdate(objectp->getID(), update, now()))
    {
        LL_DEBUGS("WorldClock") << "frozen: update of " << objectp->getID() << " keeps its held kill ("
                                << (update.from_cache ? "from the cache" : (!update.accepted ? "dropped as older"
                                    : "not sent after the kill by the killing sim")) << ")" << LL_ENDL;
        return;
    }
    if (objectp->asAvatar())
    {
        LL_INFOS("WorldClock") << "frozen: avatar " << objectp->getID() << " sent again after its kill, the held kill is dropped" << LL_ENDL;
    }
}

void clear()
{
    State& s = S();
    s.pending.clear();
    s.held.clear();
    s.recent.clear();
    s.rez.clear();
    s.arr = ArrivalTally();
    s.msg = KillMsg();
    s.crossT = s.amcT = -1.0;
    s.oldIp = s.oldPort = s.newIp = s.newPort = 0;
    s.arrivalLive = 0;
    s.agentMovingT = -1.0;
}

Snapshot snapshot()
{
    Snapshot sn;
    const State& s = S();
    for (int i = 0; i < S_COUNT && i < 24; ++i) sn.v[i] = s.ctr[i];
    return sn;
}

std::string deltaLine(const Snapshot& since)
{
    State& s = S();
    U64 d[S_COUNT];
    for (int i = 0; i < S_COUNT; ++i) d[i] = s.ctr[i] - since.v[i];
    const F64 grace = edgeGrace(s, now());
    char b[1024];
    std::snprintf(b, sizeof(b),
        "deferred self=%llu other_certain=%llu other_edge=%llu own_crossing=%llu -> rekeyed=%llu (avg %.0f ms)"
        " re-sent=%llu expired=%llu (own_crossing %llu) gone=%llu"
        " | own_vehicle: edge_deferred=%llu applied_now=%llu"
        " | applied_now: self=%llu pressure=%llu overflow=%llu"
        " | killed avatars=%llu attachments=%llu | re-created avatars=%llu objects=%llu | pending=%zu"
        " | edge_grace=%.1fs(handoffs observed=%zu)",
        (unsigned long long)d[S_DEF_SELF], (unsigned long long)d[S_DEF_CERTAIN], (unsigned long long)d[S_DEF_EDGE],
        (unsigned long long)d[S_DEF_ARRIVAL],
        (unsigned long long)d[S_REKEYED], d[S_REKEYED] ? (double)d[S_REKEY_MS] / (double)d[S_REKEYED] : 0.0,
        (unsigned long long)d[S_RESENT], (unsigned long long)d[S_EXPIRED], (unsigned long long)d[S_ARR_EXPIRED],
        (unsigned long long)d[S_GONE],
        (unsigned long long)d[S_DEF_SELF_VEH_EDGE], (unsigned long long)d[S_IMM_SELF_VEHICLE],
        (unsigned long long)d[S_IMM_SELF], (unsigned long long)d[S_PRESSURE], (unsigned long long)d[S_OVERFLOW],
        (unsigned long long)d[S_IMM_AVATAR], (unsigned long long)d[S_IMM_ATTACH],
        (unsigned long long)d[S_CHURN_AVATAR], (unsigned long long)d[S_CHURN_OTHER], s.pending.size(),
        grace, s.graceObs.size());
    return b;
}

std::string statsLine()
{
    const State& s = S();
    char b[896];
    std::snprintf(b, sizeof(b),
        "pending live=%zu cap=%zu/%zu peak=%zu | session: deferred self=%llu certain=%llu edge=%llu own_crossing=%llu"
        " [self_attach=%llu self_vehicle=%llu avatar=%llu attach=%llu animesh=%llu vehicle=%llu object=%llu]"
        " rekeyed=%llu (avg %.0f max %.0f ms) re-sent=%llu expired=%llu (own_crossing %llu) gone=%llu pressure=%llu overflow=%llu"
        " | killed avatars=%llu attachments=%llu re-created avatars=%llu objects=%llu"
        " | re-created avatars rezzed=%llu (avg %.1f s) | churn watch=%zu rez watch=%zu",
        s.pending.size(), kMaxPending, kMaxPendingArrival, s.peak,
        (unsigned long long)s.ctr[S_DEF_SELF], (unsigned long long)s.ctr[S_DEF_CERTAIN], (unsigned long long)s.ctr[S_DEF_EDGE],
        (unsigned long long)s.ctr[S_DEF_ARRIVAL],
        (unsigned long long)s.kindDeferred[K_SELF_ATTACH], (unsigned long long)s.kindDeferred[K_SELF_VEHICLE],
        (unsigned long long)s.kindDeferred[K_AVATAR], (unsigned long long)s.kindDeferred[K_ATTACH],
        (unsigned long long)s.kindDeferred[K_ANIMESH], (unsigned long long)s.kindDeferred[K_VEHICLE],
        (unsigned long long)s.kindDeferred[K_OBJECT],
        (unsigned long long)s.ctr[S_REKEYED],
        s.ctr[S_REKEYED] ? (double)s.ctr[S_REKEY_MS] / (double)s.ctr[S_REKEYED] : 0.0, s.rekeyMaxMs,
        (unsigned long long)s.ctr[S_RESENT], (unsigned long long)s.ctr[S_EXPIRED], (unsigned long long)s.ctr[S_ARR_EXPIRED],
        (unsigned long long)s.ctr[S_GONE],
        (unsigned long long)s.ctr[S_PRESSURE], (unsigned long long)s.ctr[S_OVERFLOW],
        (unsigned long long)s.ctr[S_IMM_AVATAR], (unsigned long long)s.ctr[S_IMM_ATTACH],
        (unsigned long long)s.ctr[S_CHURN_AVATAR], (unsigned long long)s.ctr[S_CHURN_OTHER],
        (unsigned long long)s.ctr[S_REZ_N], s.ctr[S_REZ_N] ? (double)s.ctr[S_REZ_MS] / 1000.0 / (double)s.ctr[S_REZ_N] : 0.0,
        s.recent.size(), s.rez.size());
    return b;
}

} // namespace LLCrossingKeep
