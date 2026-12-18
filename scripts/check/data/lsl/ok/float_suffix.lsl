// confirmed in world (2026-12-06), compiles: a float written with an f suffix
default
{
    state_entry()
    {
        float f = 1.0f;
        float g = 2.5F;
        llOwnerSay((string)(f + g));
    }
}
