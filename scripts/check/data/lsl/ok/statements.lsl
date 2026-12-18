// Every statement form.
integer gN;

integer count(integer limit)
{
    integer i;
    integer total = 0;
    for (i = 0; i < limit; ++i)
        total += i;
    for (i = 0, gN = 0; i < limit; i++, gN--)
    {
        if (i == 3)
            jump out;
    }
    @out;
    for (; i < limit; )
        i++;
    while (i > 0)
        --i;
    do
    {
        i++;
    } while (i < 3);
    if (total > 10)
    {
        ;
    }
    else if (total > 5)
        total = 5;
    else
        ;
    {
        integer inner = total;
        total = inner * 2;
    }
    return total;
}

stop()
{
    llSetTimerEvent(0.0);
    return;
}

default
{
    state_entry()
    {
        integer n = count(5);
        if (n)
            state busy;
        stop();
    }
}

state busy
{
    state_entry()
    {
        ;
        state default;
    }
}
