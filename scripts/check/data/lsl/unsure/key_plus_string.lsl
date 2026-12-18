// unsure: does every compiler refuse a key added to a string? (not marked until compiled in world)
default
{
    state_entry()
    {
        string s = llGetOwner() + "x";
        llOwnerSay(s);
    }
}
