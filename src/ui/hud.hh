#pragma once
#include "ui/context.hh"

namespace sos::ui {

// What stays on the screen while the menu is closed: the radar and the open tasks, in the corner the player has chosen.
void draw_hud(const Context& ui, ImDrawList& draw, float alpha);

}  // namespace sos::ui
