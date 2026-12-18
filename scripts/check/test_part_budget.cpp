// Fixture for indra/newview/llcleanpartbudget.h (scripts/check/checks/part_budget.py).
//
// The particle budget: each script source may keep up to share / distance particles alive (a quarter of
// that when it is out of view), so a 50-particle rope by the camera always runs at full rate while the
// 6000-particle effects across the square are thinned. The share is steered by the live count; at the cap
// it halves, it never drops to zero (the old burst rate did, and stalled every source for a minute).
#include "llcleanpartbudget.h"

#include <cmath>
#include <cstdio>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main()
{
    using namespace partbudget;
    const float rope = demand(1, 0.0195312f, 1.f);      // the sled rope: ~51 alive
    const float hog = demand(1, 0.0049800f, 30.f);      // a market effect: ~6000 alive
    CHECK(rope > 45.f && rope < 55.f);
    CHECK(hog > 5900.f && hog < 6100.f);
    CHECK(demand(2, 0.f, 1.f) == 120.f);                // rate 0 = one burst a frame (~60/s)
    CHECK(demand(0, 0.1f, 1.f) >= 1.f);                 // never a zero demand to divide by

    // Uncrowded (the share at its top): nothing is thinned, as before.
    CHECK(keep(kShareMax, 30.f, true, hog) == 1.f);
    CHECK(keep(kShareMax, 200.f, false, hog) == 1.f);

    // Crowded: the rope by the camera keeps its full rate, the far effect is thinned.
    const float crowded = 2000.f;
    CHECK(keep(crowded, 3.f, true, rope) == 1.f);
    CHECK(keep(crowded, 20.f, true, hog) < 0.05f);
    CHECK(keep(crowded, 20.f, true, hog) > 0.f);

    // Closer beats farther, in view beats out of view, a smaller demand keeps more.
    CHECK(keep(crowded, 10.f, true, hog) > keep(crowded, 20.f, true, hog));
    CHECK(keep(crowded, 10.f, true, hog) > keep(crowded, 10.f, false, hog));
    CHECK(keep(crowded, 10.f, true, rope) > keep(crowded, 10.f, true, hog));
    CHECK(keep(crowded, 0.f, true, hog) == keep(crowded, 1.f, true, hog));   // inside a metre = a metre

    // The controller: at the cap it halves -- never zero, however long the pool stays full.
    const unsigned cap = 8192;
    CHECK(step(1000.f, cap, cap) == 500.f);
    float s = kShareMax;
    for (int i = 0; i < 1000; ++i) s = step(s, cap, cap);
    CHECK(s == kShareMin);
    CHECK(keep(s, 3.f, true, rope) > 0.f);
    // Near the cap it eases down, comfortably below it holds, well below it climbs back.
    CHECK(step(1000.f, 7600, cap) < 1000.f && step(1000.f, 7600, cap) > 500.f);
    CHECK(step(1000.f, 6800, cap) == 1000.f);
    CHECK(step(1000.f, 5000, cap) > 1000.f);
    CHECK(step(1000.f, 100, cap) > step(1000.f, 5000, cap));
    CHECK(step(kShareMax, 0, cap) == kShareMax);
    // From the floor back to uncrowded within 40 controller steps (16 frames each: ~15 s at 40 fps).
    s = kShareMin;
    int n = 0;
    while (s < kShareMax && n < 1000) { s = step(s, 0, cap); ++n; }
    CHECK(n <= 40);
    // Particles off (cap 0): the share is left alone.
    CHECK(step(1000.f, 0, 0) == 1000.f);

    if (g_fail) return 1;
    std::printf("ok\n");
    return 0;
}
