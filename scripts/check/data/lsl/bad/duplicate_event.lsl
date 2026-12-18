// expect: 9:5 DuplicateEvent
default
{
    state_entry()
    {
        llOwnerSay("one");
    }

    state_entry()
    {
        llOwnerSay("two");
    }
}
