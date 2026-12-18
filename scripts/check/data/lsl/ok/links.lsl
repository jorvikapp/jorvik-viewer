// Messages between the prims of a linkset, and its stored data.
default
{
    state_entry()
    {
        llMessageLinked(LINK_SET, 1, "hello", NULL_KEY);
        integer stored = llLinksetDataWrite("colour", "red");
        llOwnerSay((string)stored);
    }

    link_message(integer sender, integer number, string text, key id)
    {
        if (number == 1 && sender != llGetLinkNumber())
            llOwnerSay("From " + (string)sender + ": " + text);
    }

    linkset_data(integer action, string name, string value)
    {
        if (action == LINKSETDATA_UPDATE)
            llOwnerSay(name + " = " + value);
        else if (action == LINKSETDATA_RESET)
            llOwnerSay("cleared");
    }

    changed(integer change)
    {
        if (change & CHANGED_LINK)
            llOwnerSay((string)llGetNumberOfPrims() + " prims");
    }
}
