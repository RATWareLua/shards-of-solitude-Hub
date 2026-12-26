#pragma once
#include "ui/context.hh"

namespace sos::ui {

// The small map with its border and the name of the storey, as the player has set it up.
void draw_radar(const Context& ui, ImDrawList& draw, ImVec2 from, float side);

}  // namespace sos::ui
