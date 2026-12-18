// Loops with empty bodies and parts left out, and a jump out of one.
default
{
    state_entry()
    {
        integer i = 0;
        for (; i < 3; )
            i++;
        for (i = 10; i > 0; i -= 3) ;
        while (FALSE) ;
        while (i < 100)
        {
            i *= 2;
            if (i > 50)
                jump out;
        }
        @out;
        do i--; while (i > 90);
        llOwnerSay((string)i);
    }
}
