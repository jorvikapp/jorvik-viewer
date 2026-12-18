// expect: 7:15 Expected
default
{
    state_entry()
    {
        integer i;
        for (;;)
        {
            if (++i > 3)
                jump out;
        }
        @out;
        llOwnerSay((string)i);
    }
}
