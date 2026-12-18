// expect: 6:22 Expected
default
{
    state_entry()
    {
        integer x = 1
        x = 2;
        llOwnerSay((string)x);
    }
}
