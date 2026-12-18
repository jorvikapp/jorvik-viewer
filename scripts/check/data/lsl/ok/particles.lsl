// A particle fountain toggled by touch, its colours cycling on a timer.
integer gOn;
vector  gColour = <1.0, 0.5, 0.0>;

fountain(vector colour)
{
    llParticleSystem([
        PSYS_PART_FLAGS, PSYS_PART_EMISSIVE_MASK | PSYS_PART_INTERP_COLOR_MASK | PSYS_PART_INTERP_SCALE_MASK | PSYS_PART_FOLLOW_VELOCITY_MASK,
        PSYS_SRC_PATTERN, PSYS_SRC_PATTERN_ANGLE_CONE,
        PSYS_SRC_BURST_RATE, 0.05,
        PSYS_SRC_BURST_PART_COUNT, 4,
        PSYS_SRC_ANGLE_BEGIN, 0.0,
        PSYS_SRC_ANGLE_END, PI / 8,
        PSYS_SRC_ACCEL, <0.0, 0.0, -1.5>,
        PSYS_SRC_BURST_SPEED_MIN, 2.0,
        PSYS_SRC_BURST_SPEED_MAX, 3.0,
        PSYS_PART_START_COLOR, colour,
        PSYS_PART_END_COLOR, <1.0, 1.0, 1.0>,
        PSYS_PART_START_ALPHA, 1.0,
        PSYS_PART_END_ALPHA, 0.0,
        PSYS_PART_START_SCALE, <0.1, 0.1, 0.0>,
        PSYS_PART_END_SCALE, <0.4, 0.4, 0.0>,
        PSYS_PART_MAX_AGE, 2.5
    ]);
}

default
{
    touch_start(integer total)
    {
        gOn = !gOn;
        if (gOn)
        {
            fountain(gColour);
            llSetTimerEvent(1.0);
        }
        else
        {
            llParticleSystem([]);
            llSetTimerEvent(0);
        }
    }

    timer()
    {
        gColour = <gColour.y, gColour.z, gColour.x>;
        fountain(gColour);
    }
}
