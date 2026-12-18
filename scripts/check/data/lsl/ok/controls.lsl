// An attachment taking the wearer's controls.
default
{
    attach(key avatar)
    {
        if (avatar != NULL_KEY)
            llRequestPermissions(avatar, PERMISSION_TAKE_CONTROLS);
    }

    run_time_permissions(integer perms)
    {
        if (perms & PERMISSION_TAKE_CONTROLS)
            llTakeControls(CONTROL_FWD | CONTROL_BACK | CONTROL_LBUTTON, TRUE, TRUE);
    }

    control(key avatar, integer level, integer edge)
    {
        integer pressed = level & edge;
        if (pressed & CONTROL_LBUTTON)
            llOwnerSay("click");
        else if (level & ~edge & CONTROL_FWD)
            llOwnerSay("holding forward");
    }
}
