// confirmed in world (2026-12-06), fails: return without a value in a function with a type
// expect: 6:9 ReturnNoValue
integer check(integer x)
{
    if (x)
        return;
    return 1;
}

default
{
    state_entry()
    {
        check(1);
    }
}
