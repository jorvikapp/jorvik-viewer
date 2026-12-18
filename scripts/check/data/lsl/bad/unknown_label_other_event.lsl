// expect: 6:14 UnknownLabel
default
{
    state_entry()
    {
        jump there;
    }

    touch_start(integer total)
    {
        @there;
    }
}
