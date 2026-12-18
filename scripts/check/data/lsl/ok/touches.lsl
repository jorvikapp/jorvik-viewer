// How long a touch is held, and where.
integer gHeld;

default
{
    touch_start(integer total)
    {
        gHeld = 0;
    }

    touch(integer total)
    {
        ++gHeld;
        vector st = llDetectedTouchST(0);
        llSetText((string)st, <1, 1, 1>, 1.0);
    }

    touch_end(integer total)
    {
        llOwnerSay("Held for " + (string)gHeld + " ticks");
    }

    state_exit()
    {
        llSetText("", ZERO_VECTOR, 0);
    }
}
