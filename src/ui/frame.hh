#pragma once
#include <imgui.h>

#include "game/state.hh"
#include "ui/skin.hh"

// Borders of the menu. Every level has embroidery of its own.
namespace sos::ui {

enum class Motif { kArrows, kTiles, kKey, kScales, kFlames, kThorns, kStitches, kPulse };
[[nodiscard]] Motif motif_of(game::Level level);

// One row of the embroidery from one point to the other. It is as wide as `depth` and lies to the right of the line, if one looks
// along it. `fade`: how much weaker it is at the end.
void draw_band(ImDrawList& draw, ImVec2 from, ImVec2 to, float depth, Motif motif, ImU32 tint, float line, float fade = 0);
// The border around the whole menu.
void draw_menu_frame(const Skin& skin, ImDrawList& draw, ImVec2 from, ImVec2 to);
inline constexpr float kFrame = 34;  // how much of the menu it takes on every side
// The border of a card: piping, a thread and brackets in the corners. `lit`: from 0 to 1, a chosen one shines.
void draw_card_frame(const Skin& skin, ImDrawList& draw, ImVec2 from, ImVec2 to, float lit = 0);
// A picture of the game under glass: its edges are dark and it has a border.
void draw_still(const Skin& skin, ImDrawList& draw, art::Picture picture, ImVec2 from, ImVec2 to, float lit, float shift = 0);
// A cord with a tassel that hangs from a point.
void draw_tassel(const Skin& skin, ImDrawList& draw, ImVec2 at, float length, float sway);

}  // namespace sos::ui
