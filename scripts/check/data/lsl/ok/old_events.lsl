// Email, the old remote data channel, and a pathfinding character's updates.
default
{
    state_entry()
    {
        llSetTimerEvent(60.0);
    }

    timer()
    {
        llGetNextEmail("", "");
    }

    email(string time, string address, string subject, string body, integer remaining)
    {
        llOwnerSay(subject + " from " + address);
        if (remaining > 0)
            llGetNextEmail("", "");
    }

    remote_data(integer type, key channel, key message, string sender, integer ival, string sval)
    {
        llOwnerSay(sval);
    }

    path_update(integer type, list reserved)
    {
        if (type == PU_GOAL_REACHED)
            llOwnerSay("arrived");
    }
}
