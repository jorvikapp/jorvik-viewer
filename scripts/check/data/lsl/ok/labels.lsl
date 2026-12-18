// Labels and jumps: several jumps to one label, out of nested loops, backwards.
integer find(list haystack, string needle)
{
    integer i;
    integer n = llGetListLength(haystack);
    integer found = -1;
    for (i = 0; i < n; ++i)
    {
        integer j;
        for (j = 0; j < 2; ++j)
        {
            if (llList2String(haystack, i) == needle)
            {
                found = i;
                jump done;
            }
        }
    }
    @done;
    return found;
}

default
{
    touch_start(integer total)
    {
        integer tries = 0;
        @again;
        tries++;
        if (tries < 3)
            jump again;
        if (find(["a", "b"], "b") == 1)
            jump yes;
        llOwnerSay("no");
        jump end;
        @yes;
        llOwnerSay("yes");
        @end;
    }
}
