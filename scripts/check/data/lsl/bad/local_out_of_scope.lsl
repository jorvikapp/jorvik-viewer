// expect: 10:28 UnknownName
default
{
    state_entry()
    {
        if (TRUE)
        {
            integer inside = 1;
        }
        llOwnerSay((string)inside);
    }
}
