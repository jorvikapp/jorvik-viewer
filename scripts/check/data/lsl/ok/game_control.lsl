// A game controller's buttons and sticks.
default
{
    game_control(key id, integer buttons, list axes)
    {
        if (buttons & 1)
            llOwnerSay("A pressed, left stick x " + (string)llList2Float(axes, 0));
    }
}
