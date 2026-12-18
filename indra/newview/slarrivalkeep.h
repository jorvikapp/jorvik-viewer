/**
 * @file slarrivalkeep.h
 * @brief Our OWN region crossing (#607 follow-up): the regions on both sides of it kill and
 *        re-send objects we already have. The decision rule, with no viewer types, so it is
 *        unit-tested (scripts/check/test_arrival_keep.cpp).
 *
 * WHAT HAPPENS. We stand in region A, connected to B as a child agent, and walk into B. B
 * learns of it from A before we do (A's CrossedRegion reaches us later), turns our child agent
 * into the root agent, and kills what it had sent the child agent: in one observed crossing
 * into a busy region, ~30 avatars (with everything they wore) killed ~0.8 s BEFORE
 * CrossedRegion, then sent again (same UUIDs, all in B) 2.8-3.7 s after the kill.
 * Applied, each kill tears the avatar down and the re-send rebuilds it from a cloud.
 * The #607 rules never matched: those avatars stood in the killing region, away from its edges.
 *
 * THE RULE. A kill is deferred (the object keeps rendering; the re-send keeps it, see
 * llcrossingkeep.cpp) when it can be the region-side reset of our own crossing:
 *  - PRE: before CrossedRegion. Our avatar (or the vehicle it sits on) moves (at least
 *    kMovingMps horizontally: standing at a border, no crossing is coming) near an edge of its
 *    region (the #607 edge margin plus 1 s of its speed), and the kill comes from the connected
 *    region across that edge (any object), or from our own region (avatars, what they wear,
 *    animesh; not plain objects, which our own region removes all the time). Waits only
 *    pre_s: a crossing has to follow, or the kill applies (a neighbour who logs out while we
 *    move along the border disappears up to pre_s later).
 *    The sender is never proven by a log, only by the code: a kill resolves through the
 *    sender's (host, local id), so it can only kill objects that sim sent us.
 *  - ARRIVAL: CrossedRegion received. A PRE kill from the region we left or entered is
 *    promoted, and a kill from either of them while the crossing completes (until
 *    AgentMovementComplete, at most await_max_s, then post_amc_s more) is deferred directly.
 *    Waits grace_s for the re-send.
 * Never while teleporting (a teleport's kills are real departures; its regions go away).
 */
#ifndef SL_SLARRIVALKEEP_H
#define SL_SLARRIVALKEEP_H

namespace SLArrivalKeep
{
    enum class Class : unsigned char { None = 0, Pre, Arrival };

    // PRE needs our avatar (or its vehicle) to move at least this fast (m/s, horizontal).
    constexpr double kMovingMps = 0.5;

    struct Params
    {
        double pre_s       = 2.5;   // PRE: wait this long for CrossedRegion
        double grace_s     = 6.0;   // ARRIVAL: wait this long (from the kill) for the re-send
        double await_max_s = 10.0;  // CrossedRegion without AgentMovementComplete: window closes
        double post_amc_s  = 2.0;   // the window stays open this long after AgentMovementComplete
    };

    struct Inputs
    {
        bool teleporting = false;
        bool plain_object = false;              // not an avatar / attachment / animesh / vehicle
        bool sender_is_agent_region = false;
        bool agent_moving = false;              // horizontal speed >= kMovingMps
        bool agent_near_edge_to_sender = false; // our avatar near an edge with the sender across it
        bool agent_near_connected_edge = false; // ... with any connected region across it
        double since_crossed = -1.0;            // our last CrossedRegion; < 0: none
        double since_amc = -1.0;                // the AgentMovementComplete after it; < 0: not yet
        bool sender_in_crossing = false;        // the sender is that crossing's old or new region
    };

    // The crossing (CrossedRegion .. AgentMovementComplete + post_amc_s) is in progress.
    inline bool crossingWindowOpen(const Inputs& in, const Params& p)
    {
        if (in.since_crossed < 0.0) return false;
        if (in.since_amc < 0.0) return in.since_crossed <= p.await_max_s;
        return in.since_amc <= p.post_amc_s;
    }

    inline Class classify(const Inputs& in, const Params& p)
    {
        if (in.teleporting) return Class::None;
        if (in.sender_in_crossing && crossingWindowOpen(in, p)) return Class::Arrival;
        if (!in.agent_moving) return Class::None;
        if (in.sender_is_agent_region)
        {
            return (!in.plain_object && in.agent_near_connected_edge) ? Class::Pre : Class::None;
        }
        return in.agent_near_edge_to_sender ? Class::Pre : Class::None;
    }

    // CrossedRegion arrived: a PRE kill from the old or new region now waits for the re-send.
    inline Class promote(Class c, bool sender_in_crossing)
    {
        return (c == Class::Pre && sender_in_crossing) ? Class::Arrival : c;
    }

    // Seconds after the kill (t0) at which a deferral of class c is applied.
    inline double deadline(Class c, double t0, const Params& p)
    {
        return t0 + (c == Class::Pre ? p.pre_s : p.grace_s);
    }
}

#endif // SL_SLARRIVALKEEP_H
