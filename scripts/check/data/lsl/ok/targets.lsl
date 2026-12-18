// A physical object moving to a target and turning to a rotation.
integer gTarget;
integer gRotTarget;

default
{
    state_entry()
    {
        vector goal = llGetPos() + <0, 0, 2>;
        llSetStatus(STATUS_PHYSICS, TRUE);
        gTarget = llTarget(goal, 0.5);
        gRotTarget = llRotTarget(ZERO_ROTATION, 0.1);
        llMoveToTarget(goal, 1.0);
    }

    at_target(integer number, vector target, vector now)
    {
        llTargetRemove(number);
        llStopMoveToTarget();
    }

    not_at_target()
    {
    }

    at_rot_target(integer number, rotation target, rotation now)
    {
        llRotTargetRemove(number);
    }

    not_at_rot_target()
    {
    }

    moving_start()
    {
        llOwnerSay("moving");
    }

    moving_end()
    {
        llOwnerSay("stopped");
    }
}
