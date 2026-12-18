// Fixture for the AgentUpdate camera rules: indra/newview/slagentupdatecamera.h. Built and run by
// scripts/check/checks/agent_update_camera.py.
//
// Replays the observed crossing: we fly west from Baltimare (origin x 208128) into Horse Heights
// (origin x 207872). The #1515 AgentUpdate to Horse Heights goes out before AgentMovementComplete,
// while the agent frame is still Baltimare's; its CameraCenter must be in Horse Heights' frame.
#include "slagentupdatecamera.h"

#include <cmath>
#include <cstdio>

namespace
{
    using namespace SLAgentUpdateCamera;
    int g_fail = 0;
    void check(bool ok, const char* what)
    {
        if (!ok)
        {
            std::printf("FAIL: %s\n", what);
            ++g_fail;
        }
    }
    bool near(const Vec3d& a, const Vec3d& b) { return distance(a, b) < 1e-9; }
}

int main()
{
    const Vec3d baltimare{ 208128.0, 295168.0, 0.0 };
    const Vec3d horse_heights{ 207872.0, 295168.0, 0.0 };

    // 1. The crossing update: the camera 8 m east of the border, on Baltimare's side, in
    //    Baltimare's (agent) frame is x 8; in Horse Heights' frame it is x 264.
    {
        const Vec3d cam_agent{ 8.0, 136.0, 76.0 };
        const Vec3d wire = rebase(cam_agent, baltimare, horse_heights);
        check(near(wire, Vec3d{ 264.0, 136.0, 76.0 }), "crossing update: camera rebased into the destination frame");
        // Unrebased, the destination would have placed the camera a region width away.
        check(std::fabs(distance(cam_agent, wire) - 256.0) < 1e-9, "unrebased camera is one region width off");
        // Global position is preserved.
        const Vec3d g_agent{ cam_agent.x + baltimare.x, cam_agent.y + baltimare.y, cam_agent.z };
        const Vec3d g_wire{ wire.x + horse_heights.x, wire.y + horse_heights.y, wire.z };
        check(near(g_agent, g_wire), "rebase keeps the global camera position");
    }

    // 2. After AgentMovementComplete the agent frame is the destination's: identity.
    {
        const Vec3d cam{ 228.18, 135.81, 75.90 };
        check(near(rebase(cam, horse_heights, horse_heights), cam), "same origin: no change");
    }

    // 3. A diagonal crossing (north-east neighbour) and back again round-trips.
    {
        const Vec3d ne{ baltimare.x + 256.0, baltimare.y + 256.0, 0.0 };
        const Vec3d cam{ 250.0, 251.0, 30.0 };
        const Vec3d there = rebase(cam, baltimare, ne);
        check(near(there, Vec3d{ -6.0, -5.0, 30.0 }), "diagonal neighbour: both axes rebased");
        check(near(rebase(there, ne, baltimare), cam), "rebase round-trips");
    }

    // 4. Once-per-change log gates with hysteresis.
    {
        Gate g{ kFarFromAgentOn, kFarFromAgentOff };
        check(!g.update(5.0), "near: no line");
        check(!g.update(60.0), "between the thresholds while near: no line");
        check(g.update(1000.0), "far: one line");
        check(!g.update(900.0), "still far: no line");
        check(!g.update(50.0), "between the thresholds while far: still far");
        check(g.active, "held far in the band");
        check(g.update(10.0), "back near: one line");
        check(!g.active, "near again");
    }
    {
        Gate g{ kDiffersOn, kDiffersOff };
        check(!g.update(3.0), "eye 3 m from the shoulder camera: no line");
        check(g.update(20.0), "reported 20 m from the real camera: one line");
        check(g.update(0.0), "matches again: one line");
    }

    if (g_fail)
    {
        std::printf("%d failure(s)\n", g_fail);
        return 1;
    }
    return 0;
}
