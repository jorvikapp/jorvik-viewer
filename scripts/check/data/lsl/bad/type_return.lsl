// expect: 4:12 WrongType
vector place()
{
    return 5;
}

default
{
    state_entry()
    {
        llSetPos(place());
    }
}
