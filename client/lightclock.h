// The traffic lights' clock (no game calls here: lightclock_test.cpp checks it).
//
// Each junction with lights works its colour out from the game's timer (GET_GAME_TIMER) and an offset of its own, over
// a cycle of 27 s (letilav0/VISE, docs/re-deep/vehicles-driving-traffic-1.0.2.1.md). That timer starts with each
// player's game and stands still in their pause, so two players saw different lights at one junction. Held at the same
// place of the cycle as the server's clock, it gives everyone the same ones.
#pragma once
#include <cstdint>

namespace lightclock {

constexpr int32_t kCycleMs = 27000;
constexpr int32_t kNearMs = 25;  // near enough: a frame moves the timer more than this below 40 fps

// How far the timer is behind the shared clock in the cycle: -13500 (ahead) to 13499.
inline int32_t behind(uint32_t timer, uint32_t shared) {
    const int32_t d = static_cast<int32_t>(shared % kCycleMs) - static_cast<int32_t>(timer % kCycleMs);
    return d >= kCycleMs / 2 ? d - kCycleMs : d < -kCycleMs / 2 ? d + kCycleMs : d;
}

// What to add to the timer this frame, which moved it by frameMs. At first, with nothing going on yet, all of it at
// once; later a fifth of the frame at most, so that nothing that waits on the timer sees a jump. It never goes back:
// slowed, it still moves by four fifths.
inline int32_t correction(uint32_t timer, uint32_t shared, uint32_t frameMs, bool atOnce) {
    const int32_t d = behind(timer, shared);
    if (d >= -kNearMs && d <= kNearMs) return 0;
    if (atOnce) return d < 0 ? d + kCycleMs : d;
    const int32_t most = static_cast<int32_t>(frameMs > 250 ? 250 : frameMs) / 5;
    return d < -most ? -most : d > most ? most : d;
}

}  // namespace lightclock
