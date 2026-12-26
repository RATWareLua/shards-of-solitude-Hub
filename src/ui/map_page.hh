#pragma once
#include <optional>

#include "ui/context.hh"
#include "ui/map_view.hh"

namespace sos::ui {

// The level from above with everything that lies in it.
class MapPage {
 public:
  void draw(const Context& ui);

 private:
  void draw_canvas(const Context& ui, ImVec2 size);
  void draw_tooltip(const Context& ui, const game::Object& object) const;
  void draw_tooltip(const Context& ui, const game::Door& door) const;
  void draw_panel(const Context& ui);
  void draw_goals(const Context& ui) const;
  void draw_kinds(const Context& ui) const;

  game::Point center_;
  float zoom_ = 0.13F;   // pixels per unit on a screen 1080 high
  bool follows_ = true;  // the player stays in the middle
  bool dragged_ = false;
  std::optional<radar::Storey> storey_;  // empty: the storey of the player
};

}  // namespace sos::ui
