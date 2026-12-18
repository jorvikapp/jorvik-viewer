// A repeating sensor listing the avatars near.
default
{
    state_entry()
    {
        llSensorRepeat("", NULL_KEY, AGENT, 20.0, PI, 10.0);
    }

    sensor(integer found)
    {
        list names;
        integer i;
        for (i = 0; i < found; ++i)
            names += llDetectedName(i);
        llSetText(llDumpList2String(names, "\n"), <1, 1, 1>, 1.0);
    }

    no_sensor()
    {
        llSetText("nobody near", <1, 1, 1>, 1.0);
    }
}
