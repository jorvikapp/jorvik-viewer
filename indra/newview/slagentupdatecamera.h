/**
 * @file slagentupdatecamera.h
 * @brief The camera an AgentUpdate reports (CameraCenter / CameraAtAxis): the frame it is
 *        written in, and the "far" / "differs" log gates. No viewer types, so it is unit-tested
 *        (scripts/check/test_agent_update_camera.cpp).
 *
 * FRAME. CameraCenter is local to the region that RECEIVES the update. Normally that is our
 * agent region and the agent frame is that region's frame, so the agent-frame camera is sent
 * as is. On a region crossing (#1515) one update goes to the destination right behind
 * CompleteAgentMovement, before AgentMovementComplete moves the agent origin: the agent frame
 * is still the region we left, so the camera must be rebased into the destination's frame
 * (one region width off otherwise: the new root's first camera was ~256 m from the truth).
 *
 * EYE CAMERA. With CombatFX and the over-the-shoulder TPS camera, llviewermessage.cpp reports
 * the avatar's eye aimed at the crosshair instead of the shoulder camera (always, by the owner's
 * decision: campos weapons fire from the avatar, not from behind cover). The shoulder camera is
 * capped near the avatar, so the eye and the real camera differ by metres; the "differs" log
 * line says when.
 */
#ifndef SL_SLAGENTUPDATECAMERA_H
#define SL_SLAGENTUPDATECAMERA_H

#include <cmath>

namespace SLAgentUpdateCamera
{
    struct Vec3d
    {
        double x = 0.0, y = 0.0, z = 0.0;
    };

    // A point in the agent frame (origin agent_origin, global) re-expressed in the frame of a
    // region whose origin is region_origin (global). Identity when the origins match.
    inline Vec3d rebase(const Vec3d& agent_local, const Vec3d& agent_origin, const Vec3d& region_origin)
    {
        return { agent_local.x + (agent_origin.x - region_origin.x),
                 agent_local.y + (agent_origin.y - region_origin.y),
                 agent_local.z + (agent_origin.z - region_origin.z) };
    }

    inline double distance(const Vec3d& a, const Vec3d& b)
    {
        const double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    // Once-per-change gate with hysteresis: update() returns true when the state flips
    // (above `on` turns it on, below `off` turns it off; in between it holds).
    struct Gate
    {
        double on = 64.0;
        double off = 48.0;
        bool active = false;

        bool update(double value)
        {
            const bool next = active ? value > off : value > on;
            const bool changed = next != active;
            active = next;
            return changed;
        }
    };

    // The thresholds the viewer logs with.
    constexpr double kFarFromAgentOn = 64.0;    // reported camera vs our avatar
    constexpr double kFarFromAgentOff = 48.0;
    constexpr double kDiffersOn = 16.0;         // reported camera vs the real camera
    constexpr double kDiffersOff = 12.0;
}

#endif // SL_SLAGENTUPDATECAMERA_H
