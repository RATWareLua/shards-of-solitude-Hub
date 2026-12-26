#pragma once
#include <imgui.h>

#include <cstdint>

#include "ui/context.hh"

namespace sos::ui {

// Which part of the level is on the screen and where. North of the level is up unless the map is turned.
struct MapFrame {
  ImVec2 from;
  ImVec2 to;
  game::Point center;
  float scale = 0.1F;  // pixels per unit of the game
  double up = 0;       // what direction of the level is up, in degrees
  radar::Storey storey = radar::Storey::kMain;

  [[nodiscard]] ImVec2 to_screen(const game::Point& at) const;
  [[nodiscard]] game::Point to_level(ImVec2 at) const;
  [[nodiscard]] bool contains(ImVec2 at) const { return at.x >= from.x && at.x <= to.x && at.y >= from.y && at.y <= to.y; }
};

struct MapStyle {
  bool full = true;  // else: the small map over the game, without names
  bool round = false;  // its goals stay inside of a circle
  bool ways = true;
  float ground = 1;  // opacity of what is behind the floors
  ImVec2 rim{6, 6};  // units of the menu at the sides and at the top and bottom that belong to the frame: nothing of the level lies under it
};

// Draws the map; the same one for the page and for the radar. Returns the object or the door under the cursor, 0: none.
std::uint64_t draw_map(const Context& ui, ImDrawList& draw, const MapFrame& frame, const MapStyle& style);

// The colour of the thing the way leads to.
[[nodiscard]] ImU32 tint_of_way(const Context& ui, const radar::Way& way);
// A triangle that points up or down: another storey.
void draw_step_sign(ImDrawList& draw, ImVec2 center, float half, bool up, ImU32 tint);

}  // namespace sos::ui
