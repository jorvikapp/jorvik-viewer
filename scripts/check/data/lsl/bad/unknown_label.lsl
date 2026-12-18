// expect: 6:14 UnknownLabel
default
{
    state_entry()
    {
        jump finish;
        llOwnerSay("skipped");
        @end;
    }
}
