// Several states and the changes between them, one from inside a function's if.
integer gCount;

finish()
{
    if (gCount >= 5)
        state finished;
}

default
{
    state_entry()
    {
        gCount = 0;
        llSetText("idle", <1, 1, 1>, 1);
    }

    touch_start(integer total)
    {
        state running;
    }
}

state running
{
    state_entry()
    {
        llSetTimerEvent(1.0);
    }

    timer()
    {
        ++gCount;
        finish();
        llSetText((string)gCount, <0, 1, 0>, 1);
    }

    touch_start(integer total)
    {
        state default;
    }

    state_exit()
    {
        llSetTimerEvent(0);
    }
}

state finished
{
    state_entry()
    {
        llSetText("done", <1, 0, 0>, 1);
    }

    touch(integer total)
    {
        state default;
    }
}
