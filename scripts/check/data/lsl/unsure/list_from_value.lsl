// unsure: does every compiler refuse a non-list assigned to a list? (not marked until compiled in world)
default
{
    state_entry()
    {
        list l = 5;
        llOwnerSay((string)l);
    }
}
