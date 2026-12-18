// unsure: does every compiler refuse a non-list passed where a list is wanted? (not marked until compiled in world)
default
{
    state_entry()
    {
        llOwnerSay(llList2String("a", 0));
    }
}
