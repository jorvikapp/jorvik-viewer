// Rezzes an object from its inventory and hands it this script.
default
{
    on_rez(integer param)
    {
        if (param)
            llOwnerSay("Rezzed with " + (string)param);
    }

    touch_start(integer total)
    {
        llRezObject(llGetInventoryName(INVENTORY_OBJECT, 0), llGetPos() + <0, 0, 1>, ZERO_VECTOR, ZERO_ROTATION, 42);
    }

    object_rez(key id)
    {
        llGiveInventory(id, llGetScriptName());
    }
}
