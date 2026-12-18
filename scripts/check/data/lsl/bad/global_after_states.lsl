// confirmed in world (2026-12-06), fails: a global or function after the states
// expect: 10:1 Expected
default
{
    state_entry()
    {
        llOwnerSay("hi");
    }
}
integer gLate;
