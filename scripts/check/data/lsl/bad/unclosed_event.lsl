// expect: 9:10 Expected
default
{
    state_entry()
    {
        if (TRUE)
        {
            llOwnerSay("a");
        }

    touch_start(integer total)
    {
        llOwnerSay("b");
    }
}
