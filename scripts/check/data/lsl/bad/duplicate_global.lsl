// expect: 3:8 Duplicate
string gName = "a";
string gName = "b";

default
{
    state_entry()
    {
        llOwnerSay(gName);
    }
}
