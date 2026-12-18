// expect: 3:1 Duplicate
hello() { llOwnerSay("one"); }
hello() { llOwnerSay("two"); }

default
{
    state_entry()
    {
        hello();
    }
}
