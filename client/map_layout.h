// The game's own map screen (M, and the map of the pause menu): what a resource may hide of it, and where the name of a
// blip under the mouse is written.
//
// The game builds that screen from two layout documents (RBF0) it reads through one function, the one pausemenu.cpp
// hooks: `map_scripted/screens/map_scripted_main` and `map_scripted/screens/map_scripted_overlay`. We hand it each of
// them with small changes, built from the game's own bytes (nothing of the game is in this repository):
// - the Brief and Progress pages of the bar on top, the buttons beside them and the money counters follow values of
//   ours (kSource), so a resource can hide and show them, also with the map open;
// - the name of the blip under the cursor stands beside the cursor. The game writes it at the middle of the screen,
//   where the cursor of a controller always is; the mouse moves the cursor away from there.
//
// The game reads both once in a session, when the map opens for the first time. A document that is not the one we
// know is left as it is (one line in vimp.log).
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace map_layout {

inline constexpr uint32_t kBrief = 1, kProgress = 2, kCash = 4;  // what can be hidden

struct State {
    uint32_t hidden = 0;       // kBrief, kProgress, kCash
    bool captionLeft = false;  // the cursor is near the right edge: the name goes on its left
    bool operator==(const State& o) const { return hidden == o.hidden && captionLeft == o.captionLeft; }
};

// The values the documents follow, and the source that holds them: DATABINDING natives write them (map_layout_live.h).
inline constexpr const char* kSource = "VimpMapScreen";
inline constexpr const char* kValues[] = {"_brief", "_progress", "_pages", "_cash", "_captionLeft", "_captionRight"};
inline constexpr size_t kValueCount = sizeof(kValues) / sizeof(kValues[0]);
bool value(const State& s, size_t which);

// Where the caption changes sides, on the game's 3840 wide canvas.
inline constexpr float kCaptionFlip = 2750.0f;

enum class Screen { None, Main, Overlay };
Screen which(const uint8_t* data, size_t size);
// The document with our changes. False (and why) leaves the game's own.
bool build(const uint8_t* data, size_t size, const State& state, std::vector<uint8_t>& out, std::string* error);

// What the resources asked for. Each owner's own: an element is hidden while any of them hides it.
const char* setVisible(const void* owner, std::string_view element, bool visible);
void release(const void* owner);
void cursor(float x);  // the cursor's place when the game writes a name; any thread
State state();

}  // namespace map_layout
