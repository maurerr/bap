// Host test for Waveshare 3.49 V2 AXS15231B touch frame decoding and idle-report filtering:
//   g++ -std=c++17 -Wall -Wextra -I firmware/src/assistant firmware/tests/test_waveshare_touch.cc
#include <cstdio>
#include <cstring>

#include "axs15231b_touch.h"

using assistant::Axs15231bSample;
using assistant::Axs15231bTouchTracker;

static int failures = 0;
#define CHECK(cond)                                         \
    do {                                                    \
        if (!(cond)) {                                      \
            printf("FAIL line %d: %s\n", __LINE__, #cond);  \
            ++failures;                                     \
        }                                                   \
    } while (0)

static void MakeFrame(uint8_t out[32], uint8_t points, uint8_t event_bits, int raw_x, int raw_y) {
    std::memset(out, 0, 32);
    out[1] = points;
    out[2] = static_cast<uint8_t>(((event_bits & 0x03) << 6) | ((raw_x >> 8) & 0x0F));
    out[3] = static_cast<uint8_t>(raw_x & 0xFF);
    out[4] = static_cast<uint8_t>((raw_y >> 8) & 0x0F);
    out[5] = static_cast<uint8_t>(raw_y & 0xFF);
}

static void MakeIdle(uint8_t out[32]) { std::memset(out, 0xD3, 32); }

int main() {
    uint8_t buf[32];
    using T = Axs15231bSample::Transition;

    {  // Coordinate rotation and clamping: raw_x in [0..639] maps inverted to y, raw_y in [0..171] -> x.
        Axs15231bTouchTracker tracker(172, 640);
        MakeFrame(buf, 1, 0, 0, 0);
        auto s = tracker.Update(true, buf, 10000);
        CHECK(s.pressed && s.transition == T::kDown);
        CHECK(s.x == 0 && s.y == 639);

        MakeFrame(buf, 1, 2, 639, 171);
        s = tracker.Update(true, buf, 40000);
        CHECK(s.pressed && s.transition == T::kMove);
        CHECK(s.x == 171 && s.y == 0);

        MakeFrame(buf, 1, 2, 999, 500);
        s = tracker.Update(true, buf, 70000);
        CHECK(s.pressed && s.x == 171 && s.y == 0);
    }

    {  // 0xD3 "nothing new" frames between 30 ms reports must keep finger held (so 700 ms hold works).
        Axs15231bTouchTracker tracker(172, 640);
        MakeFrame(buf, 1, 0, 320, 86);
        auto s = tracker.Update(true, buf, 100000);
        CHECK(s.pressed && s.transition == T::kDown);
        CHECK(s.x == 86 && s.y == 319);

        // Poll every 5 ms with 0xD3 for 25 ms: stays pressed, throttles kMove, never fires bogus kUp.
        MakeIdle(buf);
        int move_count = 0;
        for (int dt = 5000; dt <= 25000; dt += 5000) {
            s = tracker.Update(true, buf, 100000 + dt);
            CHECK(s.pressed);
            CHECK(s.transition != T::kUp);
            if (s.transition == T::kMove)
                ++move_count;
        }
        CHECK(move_count == 1);  // throttled to 25 ms interval

        // Fresh report every 30 ms keeps hold alive for > 700 ms across 0xD3 gaps.
        for (int t = 150000; t <= 870000; t += 30000) {
            MakeFrame(buf, 1, 2, 320, 86);
            s = tracker.Update(true, buf, t);
            CHECK(s.pressed && s.transition == T::kMove);
            MakeIdle(buf);
            s = tracker.Update(true, buf, t + 10000);
            CHECK(s.pressed && s.transition != T::kUp);
        }

        // Explicit lift event (event_bits == 1) with points == 1 must release immediately.
        MakeFrame(buf, 1, 1, 320, 86);
        s = tracker.Update(true, buf, 880000);
        CHECK(!s.pressed && s.transition == T::kUp);
        CHECK(s.x == 86 && s.y == 319);
    }

    {  // Stale hold timeout (>80 ms of 0xD3 or I2C read errors) releases cleanly.
        Axs15231bTouchTracker tracker(172, 640);
        MakeFrame(buf, 1, 0, 100, 50);
        auto s = tracker.Update(true, buf, 10000);
        CHECK(s.pressed && s.transition == T::kDown);

        MakeIdle(buf);
        s = tracker.Update(true, buf, 85000);  // 75 ms elapsed: still held
        CHECK(s.pressed);

        s = tracker.Update(true, buf, 95000);  // 85 ms elapsed: released
        CHECK(!s.pressed && s.transition == T::kUp);
    }

    {  // I2C failure never fabricates a press from zeroed buffer.
        Axs15231bTouchTracker tracker(172, 640);
        MakeFrame(buf, 1, 0, 100, 50);
        auto s = tracker.Update(false, buf, 10000);
        CHECK(!s.pressed && s.transition == T::kNone);
    }

    printf(failures ? "%d FAILED\n" : "waveshare touch: all passed\n", failures);
    return failures ? 1 : 0;
}
