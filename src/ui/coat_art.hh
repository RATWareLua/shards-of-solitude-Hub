#pragma once
#include <string_view>

#include "game/sight.hh"
#include "ui/skin.hh"

namespace sos::ui {

// Who wears the coats: Miyuki on her portrait, or the first aid kit for all items.
enum class Model { kMiyuki, kItem };

[[nodiscard]] ImU32 color_of(const game::Coat& coat, ImU32 own);
// The model stands half behind a wall and half in the open, each half in its own coat with its name under it.
struct HalfNames {
  std::string_view hidden;
  std::string_view visible;
};
void draw_coats(const Skin& skin, ImDrawList& draw, Model model, const game::Coats& coats, ImU32 own, const HalfNames& names, ImVec2 from, ImVec2 to);

}  // namespace sos::ui
