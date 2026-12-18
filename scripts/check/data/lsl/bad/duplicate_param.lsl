// confirmed in world (2026-12-06), fails: two parameters of one name
// expect: 3:24 Duplicate
add(integer a, integer a)
{
    llOwnerSay((string)a);
}

default
{
    state_entry()
    {
        add(1, 2);
    }
}
