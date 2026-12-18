// An experience teleporter.
default
{
    touch_start(integer total)
    {
        llRequestExperiencePermissions(llDetectedKey(0), "");
    }

    experience_permissions(key agent)
    {
        llTeleportAgent(agent, "", <128, 128, 30>, ZERO_VECTOR);
    }

    experience_permissions_denied(key agent, integer reason)
    {
        llOwnerSay("Denied: " + llGetExperienceErrorMessage(reason));
    }
}
