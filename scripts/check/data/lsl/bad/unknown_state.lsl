// expect: 6:15 UnknownState
default
{
    touch_start(integer total)
    {
        state runing;
    }
}

state running
{
    state_entry()
    {
        state default;
    }
}
