// A chat-command listener on a private channel with a heartbeat timer.
integer CHANNEL = 42;
integer gBeats;
integer gListen;

default
{
    state_entry()
    {
        gListen = llListen(CHANNEL, "", llGetOwner(), "");
        llSetTimerEvent(5.0);
    }

    on_rez(integer start)
    {
        llResetScript();
    }

    listen(integer channel, string name, key id, string message)
    {
        list words = llParseString2List(llToLower(message), [" "], []);
        string command = llList2String(words, 0);
        if (command == "status")
            llOwnerSay("Beats: " + (string)gBeats);
        else if (command == "reset")
            gBeats = 0;
        else if (command == "off")
        {
            llListenControl(gListen, FALSE);
            llSetTimerEvent(0.0);
        }
        else
            llOwnerSay("Unknown command: " + command);
    }

    timer()
    {
        gBeats += 1;
        if (gBeats % 12 == 0)
            llSetText("Alive for " + (string)(gBeats * 5) + " s", <1, 1, 1>, 1.0);
    }
}
