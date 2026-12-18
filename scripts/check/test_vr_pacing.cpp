// Tests for indra/newview/vkgfx/llvrpacing.h: the headset's native rate (one source for the safety
// governor, the pacing line and space warp) and the windowed throttle verdict (#1137, #1594).
// Built and run by scripts/check/checks/vr_pacing.py.
#include "vkgfx/llvrpacing.h"

#include <cstdio>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static const int64_t k90 = 11111111;    // 90 Hz
static const int64_t k45 = 22222222;    // 45 Hz (SteamVR halving a 90 Hz panel)
static const int64_t k120 = 8333333;

int main()
{
    using llvrpace::NativeRate;
    using llvrpace::ThrottleWindow;

    // ---- the #1137 Quest-through-SteamVR log: the session starts throttled and the runtime then
    // flips between 45 and 90 Hz every frame. The native rate is 90 Hz within a few frames (the old
    // governor needed 8 short periods IN A ROW and judged "native 45 Hz" for the whole session).
    {
        NativeRate n;
        CHECK(n.observe(k45) == NativeRate::Change::First);
        int frame = 0;
        for (; frame < 400 && n.periodNs() != k90; ++frame) n.observe(frame % 2 ? k45 : k90);
        CHECK(n.periodNs() == k90);
        CHECK(frame <= 6);
        for (int i = 0; i < 1000; ++i) n.observe(i % 2 ? k45 : k90);
        CHECK(n.periodNs() == k90);
        CHECK(n.confirmed());
    }
    // ---- a session that starts throttled for a long time, then gets the native rate back
    {
        NativeRate n;
        for (int i = 0; i < 500; ++i) n.observe(k45);
        CHECK(n.periodNs() == k45 && n.confirmed());
        n.observe(k90);
        n.observe(k90);
        CHECK(n.periodNs() == k45);   // two sightings are not yet the native rate
        CHECK(n.observe(k90) == NativeRate::Change::Replaced);
        CHECK(n.periodNs() == k90 && n.previousNs() == k45);
    }
    // ---- one odd short prediction never becomes the native rate ...
    {
        NativeRate n;
        for (int i = 0; i < 100; ++i) n.observe(k90);
        n.observe(k120);
        for (int i = 0; i < 1000; ++i) n.observe(k90);
        CHECK(n.periodNs() == k90);
        // ... nor do a few spread wider than the confirm window
        for (int i = 0; i < 5; ++i)
        {
            n.observe(k120);
            for (uint32_t j = 0; j <= NativeRate::kConfirmWindow + 1; ++j) n.observe(k90);
        }
        CHECK(n.periodNs() == k90);
        // ... nor block the real native rate from confirming behind it
        NativeRate m;
        for (int i = 0; i < 100; ++i) m.observe(k45);
        m.observe(5000000);   // a bogus 200 Hz once
        for (int i = 0; i < 6; ++i) m.observe(i % 2 ? k45 : k90);
        CHECK(m.periodNs() == k90);
    }
    // ---- a session on rate for its first frame or two, then throttled for good: native stays 90 Hz
    // (a longer period never replaces the native one, confirmed or not)
    {
        NativeRate a;
        a.observe(k90);
        for (int i = 0; i < 5000; ++i) a.observe(k45);
        CHECK(a.periodNs() == k90);
        NativeRate b;
        b.observe(k90);
        b.observe(k90);
        for (int i = 0; i < 5000; ++i) b.observe(k45);
        CHECK(b.periodNs() == k90);
    }
    // ---- the native rate never grows from frame periods: a long throttle is not a rate switch
    {
        NativeRate n;
        for (int i = 0; i < 10; ++i) n.observe(k90);
        for (int i = 0; i < 20000; ++i) n.observe(k45);
        CHECK(n.periodNs() == k90);
        n.reset();
        CHECK(n.periodNs() == 0 && !n.confirmed());
    }
    // ---- throttledAt / missedSlots
    CHECK(llvrpace::throttledAt(k45, k90));
    CHECK(!llvrpace::throttledAt(k90, k90));
    CHECK(!llvrpace::throttledAt(k45, 0));
    CHECK(llvrpace::missedSlots(k45, k90) == 1);
    CHECK(llvrpace::missedSlots(k90, k90) == 0);
    CHECK(llvrpace::missedSlots(3 * k90 + 1000, k90) == 2);
    CHECK(llvrpace::missedSlots(k90, 0) == 0);

    // ---- the windowed throttle: a sustained throttle holds after kHoldCount frames (as the old
    // 10-in-a-row counter did) ...
    {
        ThrottleWindow w;
        uint32_t i = 0;
        for (; i < 100 && !w.held(); ++i) w.push(true);
        CHECK(i == ThrottleWindow::kHoldCount);
    }
    // ... a throttle that flips every other frame holds too (the old counter reset every frame) ...
    {
        ThrottleWindow w;
        for (int i = 0; i < 40; ++i) w.push(i % 2 == 0);
        CHECK(w.held());
        for (int i = 0; i < 40; ++i) w.push(i % 2 == 1);
        CHECK(w.held());   // and it stays held while the flipping goes on (no flap per frame)
    }
    // ... one throttled frame in three, or a single hitch, does not ...
    {
        ThrottleWindow w;
        for (int i = 0; i < 300; ++i) w.push(i % 3 == 0);
        CHECK(!w.held());
        ThrottleWindow h;
        for (int i = 0; i < 3; ++i) h.push(true);
        for (int i = 0; i < 100; ++i) h.push(false);
        CHECK(!h.held());
    }
    // ... and a hold releases only once the throttle is (nearly) gone: hysteresis.
    {
        ThrottleWindow w;
        for (int i = 0; i < 20; ++i) w.push(true);
        CHECK(w.held());
        for (int i = 0; i < 300; ++i) w.push(i % 3 == 0);   // a third throttled: still held
        CHECK(w.held());
        int i = 0;
        for (; i < 100 && w.held(); ++i) w.push(false);
        CHECK(!w.held());
        CHECK(w.count() <= ThrottleWindow::kReleaseCount);
        w.reset();
        CHECK(!w.held() && w.count() == 0 && w.frames() == 0);
    }

    if (failures) std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
