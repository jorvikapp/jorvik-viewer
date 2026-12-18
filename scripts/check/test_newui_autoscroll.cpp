// #703 Wheel-click scrolling (ssnewuiautoscroll.h): run by scripts/check/checks/newui_autoscroll.py.
#include "ssnewuiautoscroll.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace
{
int gFailures = 0;
void expect(bool ok, const std::string& what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what.c_str());
        ++gFailures;
    }
}
} // namespace

int main()
{
    using namespace ssauto;
    expect(speed(0.f) == 0.f && speed(kDead) == 0.f && speed(-kDead) == 0.f, "inside the dead zone: still");
    expect(speed(kDead + 10.f) > 0.f && speed(-kDead - 10.f) < 0.f, "below the anchor scrolls down, above it up");
    expect(speed(kDead + 40.f) > speed(kDead + 10.f), "farther is faster");
    expect(speed(5000.f) == kMaxSpeed && speed(-5000.f) == -kMaxSpeed, "capped");
    expect(!heldRelease(kDead) && heldRelease(kDead + 1.f), "released after moving away: it was held (stops); else it stays on");
    float acc = 0.f;
    expect(take(acc, 0.4f) == 0 && take(acc, 0.4f) == 0 && take(acc, 0.4f) == 1 && std::fabs(acc - 0.2f) < 1e-4f, "steps add up, the rest carries");
    acc = 0.f;
    expect(take(acc, -1.5f) == -1 && take(acc, -0.6f) == -1 && std::fabs(acc + 0.1f) < 1e-4f, "upward the same");
    expect(listSteps(kStepUnits) == 1.f && listSteps(-2.f * kStepUnits) == -2.f, "a list gets a wheel step per few units moved");
    if (gFailures)
        return 1;
    std::printf("newui autoscroll tests pass\n");
    return 0;
}
