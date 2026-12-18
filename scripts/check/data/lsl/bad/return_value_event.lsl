// confirmed in world (2026-12-06), fails: return with a value in an event
// expect: 7:9 ReturnValue
default
{
    state_entry()
    {
        return 1;
    }
}
