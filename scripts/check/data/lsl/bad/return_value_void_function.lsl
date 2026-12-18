// expect: 4:5 ReturnValue
reset()
{
    return 0;
}

default
{
    state_entry()
    {
        reset();
    }
}
