// expect: 15:7 Duplicate
default
{
    state_entry()
    {
        state other;
    }
}

state other
{
    state_entry() { }
}

state other
{
    touch_start(integer total) { }
}
