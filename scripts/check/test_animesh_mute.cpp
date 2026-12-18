// Fixture for indra/newview/llanimeshmute.h (check: animesh-mute, #1816), the pure decision behind
// LLControlAvatar::hiddenByMute: a worn animesh follows its wearer's mute state.
//   WORN     worn by another resident: blocked / orphaned / render-muted (jellydoll, Do Not Render,
//            over the limits) hides it, in that precedence; a normal wearer leaves the animesh's own
//            render-mute state to decide.
//   SELF     worn by our own avatar: no wearer reason ever hides it (the wearer flags are ignored).
//   REZZED   not worn: only its own render-mute state (a blocked owner does not derender world objects).
//   EDGE     the once-per-change log fires on a change into or out of a wearer reason only (block,
//            unblock, jellydoll on / off), never repeatedly while the state holds, and not for the
//            animesh's own render limit wobbling.
#include "llanimeshmute.h"

#include <cstdio>
#include <initializer_list>

using namespace LLAnimeshMute;

static int sFailures = 0;
static void require(bool ok, const char* what)
{
    if (!ok) { std::printf("FAIL: %s\n", what); ++sFailures; }
}

static State worn(bool blocked, bool orphaned, bool render_muted, bool own = false)
{
    State s;
    s.attached = true;
    s.wearer_blocked = blocked;
    s.wearer_orphaned = orphaned;
    s.wearer_render_muted = render_muted;
    s.own_render_muted = own;
    return s;
}

int main()
{
    // WORN by another resident.
    require(hideReason(worn(false, false, false)) == Reason::Drawn, "worn, normal wearer: drawn");
    require(hideReason(worn(true, false, false)) == Reason::WearerBlocked, "worn, blocked wearer: hidden (#1816)");
    require(hideReason(worn(false, true, false)) == Reason::WearerOrphaned, "worn, orphaned wearer: hidden");
    require(hideReason(worn(false, false, true)) == Reason::WearerRenderMuted, "worn, jellydolled wearer: hidden");
    require(hideReason(worn(true, true, true)) == Reason::WearerBlocked, "worn: blocked outranks the other reasons");
    require(hideReason(worn(false, true, true)) == Reason::WearerOrphaned, "worn: orphaned outranks render-muted");
    require(hideReason(worn(false, false, false, true)) == Reason::Own, "worn, normal wearer, own limit: hidden (own)");
    require(hideReason(worn(true, false, false, true)) == Reason::WearerBlocked, "worn: a wearer reason outranks own");

    // SELF: never a wearer reason.
    {
        State s = worn(true, true, true);
        s.wearer_self = true;
        require(hideReason(s) == Reason::Drawn, "worn by self: wearer flags ignored, drawn");
        s.own_render_muted = true;
        require(hideReason(s) == Reason::Own, "worn by self: own state still applies (unchanged)");
    }

    // REZZED in-world: wearer flags are meaningless without a wearer.
    {
        State s;
        s.wearer_blocked = s.wearer_orphaned = s.wearer_render_muted = true;
        require(hideReason(s) == Reason::Drawn, "rezzed: wearer flags ignored, drawn");
        s.own_render_muted = true;
        require(hideReason(s) == Reason::Own, "rezzed: own state decides");
    }

    require(isWearerReason(Reason::WearerBlocked) && isWearerReason(Reason::WearerOrphaned)
            && isWearerReason(Reason::WearerRenderMuted), "wearer reasons");
    require(!isWearerReason(Reason::Drawn) && !isWearerReason(Reason::Own), "None / Own are not wearer reasons");

    // EDGE: block -> held -> unblock -> own wobble -> jellydoll -> back.
    {
        Edge e;
        require(!e.update(Reason::Drawn), "edge: first frame drawn, no line");
        require(e.update(Reason::WearerBlocked), "edge: block logs once");
        require(!e.update(Reason::WearerBlocked), "edge: held block does not log again");
        require(!e.update(Reason::WearerBlocked), "edge: held block does not log again (2)");
        require(e.update(Reason::Drawn), "edge: unblock logs once");
        require(!e.update(Reason::Own), "edge: own limit on is not a mute line");
        require(!e.update(Reason::Drawn), "edge: own limit off is not a mute line");
        require(e.update(Reason::WearerRenderMuted), "edge: wearer jellydolled logs");
        require(e.update(Reason::WearerBlocked), "edge: jellydoll -> blocked logs (reason changed)");
        require(e.update(Reason::Own), "edge: blocked -> own logs (no longer hidden by the wearer)");
        require(!e.update(Reason::Own), "edge: own held, no line");
    }
    {
        Edge e;
        require(e.update(Reason::WearerBlocked), "edge: an animesh first seen on a blocked wearer logs once");
        require(!e.update(Reason::WearerBlocked), "edge: ... and only once");
    }

    for (Reason r : { Reason::Drawn, Reason::WearerBlocked, Reason::WearerOrphaned, Reason::WearerRenderMuted, Reason::Own })
        require(reasonText(r) && reasonText(r)[0] && reasonText(r)[0] != '?', "every reason has a text");

    if (sFailures)
    {
        std::printf("%d failure(s)\n", sFailures);
        return 1;
    }
    std::printf("animesh mute: all cases pass\n");
    return 0;
}
