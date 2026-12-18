// A paged dialog menu, a listener that times out, and a second state for settings.
integer gChannel;
integer gHandle;
list    gItems = ["Red", "Green", "Blue", "White", "Black", "Pink", "Orange", "Purple", "Grey", "Brown", "Gold", "Silver", "Teal"];
integer gPage;

list page(integer n)
{
    list buttons = llList2List(gItems, n * 9, n * 9 + 8);
    if (n > 0)
        buttons += ["<< Prev"];
    if ((n + 1) * 9 < llGetListLength(gItems))
        buttons += ["Next >>"];
    return buttons + ["Settings"];
}

open(key who)
{
    llListenRemove(gHandle);
    gHandle = llListen(gChannel, "", who, "");
    llDialog(who, "Pick a colour (page " + (string)(gPage + 1) + ")", page(gPage), gChannel);
    llSetTimerEvent(60.0);
}

default
{
    state_entry()
    {
        gChannel = -1 - (integer)llFrand(1000000.0);
    }

    touch_start(integer total)
    {
        gPage = 0;
        open(llDetectedKey(0));
    }

    listen(integer channel, string name, key id, string message)
    {
        if (message == "Next >>")
        {
            ++gPage;
            open(id);
        }
        else if (message == "<< Prev")
        {
            --gPage;
            open(id);
        }
        else if (message == "Settings")
        {
            llListenRemove(gHandle);
            state settings;
        }
        else
        {
            integer i = llListFindList(gItems, [message]);
            if (i != -1)
                llOwnerSay(name + " picked " + llList2String(gItems, i));
        }
    }

    timer()
    {
        llSetTimerEvent(0.0);
        llListenRemove(gHandle);
    }
}

state settings
{
    state_entry()
    {
        llOwnerSay("Settings: touch to go back.");
    }

    touch_start(integer total)
    {
        state default;
    }

    state_exit()
    {
        llOwnerSay("Back to the menu.");
    }
}
