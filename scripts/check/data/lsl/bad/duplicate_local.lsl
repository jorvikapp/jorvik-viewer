// expect: 7:17 Duplicate
default
{
    state_entry()
    {
        integer count = 1;
        integer count = 2;
        llOwnerSay((string)count);
    }
}
