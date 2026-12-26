#pragma once
#include "game/state.hh"
#include "ui/skin.hh"

namespace sos::ui {

// The ritual circle as it lies on the floor of the game: its slabs and candles have their real places, and the candles light
// up in the same order. `half`: from the middle to the left or right edge.
void draw_ritual_scene(const Skin& skin, ImDrawList& draw, ImVec2 center, float half, const game::Ritual& ritual, float drawn);
inline constexpr float kSceneFlatness = 0.891F;  // the circle is seen from the side a little: its height by its width

// The padlock of the game with the code on its wheels: they stand one under another, and the digits of the code are on the line
// that goes down over all of them. The wheels roll when the code changes.
void draw_padlock(const Skin& skin, ImDrawList& draw, ImVec2 center, float height, const game::Padlock& padlock);

}  // namespace sos::ui
