// expect: 7:22 Expected
// expect: 12:9 UnknownFunction
default
{
    state_entry()
    {
        integer x = 1
    }

    touch_start(integer total)
    {
        llOwnerSya("b");
    }
}
