// A guard that patrols its waypoints, follows an avatar who comes too close, and goes back to its round.
list    gWaypoints = [<10, 10, 22>, <30, 10, 22>, <30, 30, 22>, <10, 30, 22>];
integer gNext;
key     gIntruder = NULL_KEY;
vector  gHome;
float   gRange = 12.0;
integer gWarnings;
integer gChannel = -7071;

vector waypoint(integer i)
{
    integer n = llGetListLength(gWaypoints);
    if (n == 0)
        return gHome;
    return gHome + llList2Vector(gWaypoints, i % n);
}

integer closeTo(vector a, vector b, float within)
{
    return llVecDist(a, b) <= within;
}

face(vector target)
{
    vector to = target - llGetPos();
    to.z = 0;
    if (llVecMag(to) > 0.01)
        llRotLookAt(llRotBetween(<1, 0, 0>, llVecNorm(to)), 1.0, 0.4);
}

say(string text)
{
    llRegionSayTo(gIntruder, 0, text);
    llRegionSay(gChannel, (string)gIntruder + "|" + text);
}

default
{
    state_entry()
    {
        gHome = llGetPos();
        llSetStatus(STATUS_PHYSICS | STATUS_ROTATE_X | STATUS_ROTATE_Y, FALSE);
        state patrol;
    }
}

state patrol
{
    state_entry()
    {
        gIntruder = NULL_KEY;
        gWarnings = 0;
        llSetText("on patrol", <0.6, 1.0, 0.6>, 1.0);
        llSensorRepeat("", NULL_KEY, AGENT, gRange, PI, 2.0);
        llSetTimerEvent(0.5);
    }

    timer()
    {
        vector target = waypoint(gNext);
        vector here = llGetPos();
        if (closeTo(here, target, 0.5))
        {
            gNext = (gNext + 1) % llGetListLength(gWaypoints);
            target = waypoint(gNext);
        }
        face(target);
        llSetRegionPos(here + llVecNorm(target - here) * 0.4);
    }

    sensor(integer found)
    {
        integer i;
        for (i = 0; i < found; ++i)
        {
            key who = llDetectedKey(i);
            if (who != llGetOwner() && llSameGroup(who) == FALSE)
            {
                gIntruder = who;
                state follow;
            }
        }
    }

    state_exit()
    {
        llSensorRemove();
        llSetTimerEvent(0.0);
    }
}

state follow
{
    state_entry()
    {
        llSetText("watching " + llKey2Name(gIntruder), <1.0, 0.6, 0.2>, 1.0);
        say("Please state your business.");
        llSetTimerEvent(1.0);
    }

    timer()
    {
        list details = llGetObjectDetails(gIntruder, [OBJECT_POS]);
        if (details == [])
            state patrol;
        vector them = llList2Vector(details, 0);
        if (!closeTo(them, llGetPos(), gRange * 1.5))
            state patrol;
        face(them);
        if (++gWarnings % 10 == 0)
            say("You have been here " + (string)gWarnings + " seconds.");
    }

    touch_start(integer total)
    {
        if (llDetectedKey(0) == llGetOwner())
            state patrol;
    }

    on_rez(integer param)
    {
        llResetScript();
    }
}
