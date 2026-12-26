#pragma once
#include <string>

#include "story/endings.hh"
#include "ui/context.hh"

// Where an ending can be reached: its levels, each with its character in its own colours.
namespace sos::ui {

void open_level(const Context& ui, game::Level level);
// "Hard, Hell, Ultra Hell"
[[nodiscard]] std::string level_names(const Context& ui, story::Ending ending);
// Signs one after another in as many lines as they need; the level that is open stands out. Returns the height, and
// without a list it only measures.
float level_signs(const Context& ui, ImDrawList* draw, ImVec2 at, float width, story::Ending ending);
// The same as buttons in the flow of the page: a click opens the level.
void level_buttons(const Context& ui, story::Ending ending);

}  // namespace sos::ui
