// expect: 2:1 Expected
llOwnerSay("too early");

default
{
    state_entry()
    {
        llOwnerSay("ok");
    }
}
