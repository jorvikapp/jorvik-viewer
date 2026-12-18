// Collisions with objects and with the ground.
default
{
    collision_start(integer total)
    {
        llOwnerSay("Hit by " + llDetectedName(0));
    }

    collision(integer total)
    {
        integer i;
        for (i = 0; i < total; ++i)
            llOwnerSay((string)llDetectedVel(i));
    }

    collision_end(integer total)
    {
        llOwnerSay("Clear");
    }

    land_collision_start(vector pos)
    {
        llOwnerSay("Landed at " + (string)pos);
    }

    land_collision(vector pos)
    {
        llSetText((string)pos, <1, 1, 1>, 1.0);
    }

    land_collision_end(vector pos)
    {
        llSetText("", ZERO_VECTOR, 0.0);
    }
}
