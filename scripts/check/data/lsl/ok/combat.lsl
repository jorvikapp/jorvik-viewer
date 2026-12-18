// Halves the damage taken, and says when it is all over.
default
{
    on_damage(integer count)
    {
        integer i;
        for (i = 0; i < count; ++i)
            llAdjustDamage(i, llList2Float(llDetectedDamage(i), 0) / 2);
    }

    final_damage(integer count)
    {
        llOwnerSay((string)count + " hits");
    }

    on_death()
    {
        llOwnerSay("down");
    }
}
