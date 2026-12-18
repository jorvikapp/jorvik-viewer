// confirmed in world (2026-12-06), compiles: ++ and -- on a vector's or rotation's member
default
{
    state_entry()
    {
        vector v = <1, 2, 3>;
        rotation r = ZERO_ROTATION;
        v.z++;
        --v.y;
        r.s--;
        llOwnerSay((string)v + (string)r);
    }
}
