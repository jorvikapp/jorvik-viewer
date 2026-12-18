// A door that swings open on touch and closes itself after a while.
float    gOpenTime = 8.0;
integer  gOpen = FALSE;
rotation gClosed;

swing(integer open)
{
    rotation turn = llEuler2Rot(<0.0, 0.0, 90.0> * DEG_TO_RAD);
    if (open)
        llSetLocalRot(turn * gClosed);
    else
        llSetLocalRot(gClosed);
    gOpen = open;
}

default
{
    state_entry()
    {
        gClosed = llGetLocalRot();
    }

    touch_start(integer total)
    {
        swing(!gOpen);
        if (gOpen)
            llSetTimerEvent(gOpenTime);
        else
            llSetTimerEvent(0.0);
    }

    timer()
    {
        llSetTimerEvent(0.0);
        swing(FALSE);
    }
}
