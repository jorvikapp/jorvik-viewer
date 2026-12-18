// confirmed in world (2026-12-06), compiles: a cast of a negative number with no parentheses
default
{
    state_entry()
    {
        string s = (string)-1;
        float f = (float)-2;
        llOwnerSay(s + (string)f);
    }
}
