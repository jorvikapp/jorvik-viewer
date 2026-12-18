// Fixture for the own-crossing kill rule: indra/newview/slarrivalkeep.h. Built and run by
// scripts/check/checks/arrival_keep.py.
//
// Replays an observed crossing from A into a busy B (we fly into B at ~15 m/s; B kills its
// ~30 avatars 0.8 s before CrossedRegion and re-sends them
// 2.8-3.7 s after the kill; it kills them again ~3 s after the crossing) and the cases that
// must still apply at once or within the short PRE wait.
#include "slarrivalkeep.h"

#include <cstdio>

namespace
{
    using namespace SLArrivalKeep;
    int g_fail = 0;
    void check(bool ok, const char* what)
    {
        if (!ok)
        {
            std::printf("FAIL: %s\n", what);
            ++g_fail;
        }
    }

    // We are in A, moving towards B's edge; the kill comes from B (the region we enter).
    Inputs approaching()
    {
        Inputs in;
        in.agent_moving = true;
        in.sender_is_agent_region = false;
        in.agent_near_edge_to_sender = true;
        return in;
    }
}

int main()
{
    const Params p;

    // 1. The log: B kills its avatars 0.8 s before CrossedRegion -> PRE; CrossedRegion
    //    promotes it; the re-send 2.8-3.7 s after the kill comes inside the wait.
    {
        Inputs in = approaching();
        check(classify(in, p) == Class::Pre, "destination kill before CrossedRegion is PRE");
        in.plain_object = true;
        check(classify(in, p) == Class::Pre, "destination kill of a plain object before CrossedRegion is PRE");
        const double t0 = 100.0;
        check(deadline(Class::Pre, t0, p) == t0 + p.pre_s, "PRE waits pre_s");
        check(p.pre_s > 0.8, "PRE outlasts the observed kill -> CrossedRegion gap (0.8 s)");
        const Class c = promote(Class::Pre, /*sender_in_crossing*/ true);
        check(c == Class::Arrival, "CrossedRegion promotes a PRE kill from the region we enter");
        check(deadline(c, t0, p) >= t0 + 3.7, "the promoted wait covers the observed re-send (3.7 s)");
        check(deadline(c, t0, p) <= t0 + 10.0, "the promoted wait stays short (real departures)");
    }

    // 2. Standing still at the border: no crossing is coming, nothing is deferred.
    {
        Inputs in = approaching();
        in.agent_moving = false;
        check(classify(in, p) == Class::None, "standing still at the border: applied at once");
    }

    // 3. Moving along the border, a neighbour logs out, no crossing follows: PRE, and PRE
    //    is never promoted without CrossedRegion -- it applies after pre_s.
    {
        Inputs in = approaching();
        check(classify(in, p) == Class::Pre, "neighbour departure while moving near its edge is PRE");
        check(promote(Class::Pre, /*sender_in_crossing*/ false) == Class::Pre,
              "a PRE kill from a region outside the crossing is not promoted");
        check(p.pre_s <= 3.0, "an unpromoted PRE kill applies within 3 s");
    }

    // 4. Our own region near the edge: avatars / attachments PRE, plain objects never.
    {
        Inputs in;
        in.agent_moving = true;
        in.sender_is_agent_region = true;
        in.agent_near_connected_edge = true;
        check(classify(in, p) == Class::Pre, "own-region avatar kill near a connected edge is PRE");
        in.plain_object = true;
        check(classify(in, p) == Class::None, "own-region plain object kill is applied at once");
        in.plain_object = false;
        in.agent_near_connected_edge = false;
        check(classify(in, p) == Class::None, "own-region kill away from the edges is applied at once");
    }

    // 5. A region we are not heading for (not across our near edge): applied at once.
    {
        Inputs in = approaching();
        in.agent_near_edge_to_sender = false;
        check(classify(in, p) == Class::None, "kill from a region not across our edge: applied at once");
    }

    // 6. Teleporting: never deferred, even inside a crossing window.
    {
        Inputs in = approaching();
        in.teleporting = true;
        in.since_crossed = 1.0;
        in.sender_in_crossing = true;
        check(classify(in, p) == Class::None, "teleport kills apply at once");
    }

    // 7. After CrossedRegion: kills from the old or new region until AMC + post_amc_s are
    //    ARRIVAL (even standing still, even plain objects); later ones apply at once. The
    //    log's second wave (+3.1 s after CrossedRegion, AMC at +0.12 s) is outside it.
    {
        Inputs in;
        in.sender_in_crossing = true;
        in.sender_is_agent_region = true;
        in.plain_object = true;
        in.since_crossed = 0.05;
        in.since_amc = -1.0;
        check(classify(in, p) == Class::Arrival, "kill between CrossedRegion and AMC is ARRIVAL");
        in.since_crossed = 1.0;
        in.since_amc = 0.88;
        check(classify(in, p) == Class::Arrival, "kill shortly after AMC is ARRIVAL");
        in.since_crossed = 3.1;
        in.since_amc = 2.98;
        check(classify(in, p) == Class::None, "the second wave (+3 s after AMC) applies at once");
        in.since_crossed = p.await_max_s + 1.0;
        in.since_amc = -1.0;
        check(classify(in, p) == Class::None, "a crossing that never completes closes the window");
        in.since_crossed = 1.0;
        in.since_amc = 0.5;
        in.sender_in_crossing = false;
        in.sender_is_agent_region = false;
        check(classify(in, p) == Class::None, "a third region's kill after CrossedRegion applies at once");
    }

    // 8. No crossing ever: the window is closed.
    {
        Inputs in;
        in.sender_in_crossing = true;
        check(!crossingWindowOpen(in, p), "no CrossedRegion: no window");
        check(classify(in, p) == Class::None, "no crossing, not moving: applied at once");
    }

    if (g_fail)
    {
        std::printf("%d check(s) failed\n", g_fail);
        return 1;
    }
    std::printf("arrival keep: all checks passed\n");
    return 0;
}
