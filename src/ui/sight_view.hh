#pragma once
#include "game/sight.hh"
#include "ui/context.hh"

namespace sos::ui {

// While a level loads the camera can be anywhere, also at a place that is no number. Nothing is drawn from such a frame.
[[nodiscard]] bool is_sound(const game::SightFrame& frame);
// Makes every letter the marks may need, in all of its sizes: later a new one would hold up the game.
void prepare_sight(const Skin& skin, const i18n::Translator& tr);
// Marks over the picture of the game: Miyuki in a box, items with their names, and the way on the floor.
void draw_sight(const Context& ui, ImDrawList& draw, const game::SightFrame& frame);

}  // namespace sos::ui
