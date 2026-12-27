// lightclock_test: the traffic lights' clock (lightclock.h), no game.
#include "lightclock.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

static int g_failed = 0, g_checks = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        std::printf("FAILED: %s\n", what);
    }
}

int main() {
    using namespace lightclock;
    check(behind(1000, 1000) == 0 && behind(1000, 28000) == 0, "the same place of the cycle, whatever the cycle");
    check(behind(1000, 3000) == 2000 && behind(3000, 1000) == -2000, "behind and ahead");
    check(behind(26000, 1000) == 2000 && behind(1000, 26000) == -2000, "the short way over the cycle's end");
    check(behind(0, 13500) == -13500 && behind(13500, 0) == -13500, "half a cycle off");

    // At once: only forward, and right.
    for (uint32_t shared = 0; shared < 27000; shared += 777) {
        const int32_t add = correction(5000, shared, 16, true);
        check(add >= 0 && add < kCycleMs && std::abs(behind(5000u + static_cast<uint32_t>(add), shared)) <= kNearMs, "at once");
    }

    // A little at a time, from anywhere, at any frame rate: the timer always moves on, and gets there.
    for (uint32_t frame : {4u, 7u, 16u, 33u, 100u}) {
        for (uint32_t start = 0; start < 27000; start += 1999) {
            uint32_t timer = start, shared = 4000000000u;
            uint32_t ms = 0;
            bool moves = true;
            while (std::abs(behind(timer, shared)) > kNearMs && ms < 200000) {
                timer += frame, shared += frame, ms += frame;
                const int32_t add = correction(timer, shared, frame, false);
                moves = moves && std::abs(add) <= static_cast<int32_t>(frame) / 5;
                timer = static_cast<uint32_t>(static_cast<int64_t>(timer) + add);
            }
            check(moves && (frame < 5 || ms <= 130000), "slowly");
        }
    }
    check(correction(1000, 1020, 16, false) == 0, "near enough is left alone");
    check(correction(0, 13000, 5000, false) == 50, "a long frame counts as a quarter of a second");
    std::printf("lightclock_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
