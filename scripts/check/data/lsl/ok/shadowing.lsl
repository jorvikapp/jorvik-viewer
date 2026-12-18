// A local of a global's name, one name in sibling blocks, an event parameter of a global's name.
integer total = 10;
string  name = "global";

default
{
    state_entry()
    {
        integer total = 1;
        if (total)
        {
            string tmp = "a";
            llOwnerSay(tmp + name);
        }
        else
        {
            string tmp = "b";
            llOwnerSay(tmp);
        }
        llOwnerSay((string)total);
    }

    listen(integer channel, string name, key id, string message)
    {
        llOwnerSay(name + message);
    }

    touch_start(integer total)
    {
        llOwnerSay((string)total);
    }
}
