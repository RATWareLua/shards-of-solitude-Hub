#pragma once
#include <optional>
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/path_grid.hh"
#include "radar/route.hh"

namespace sos::radar {

// From where the game lets the player use a thing: a box that stands upright. It lies in front of the thing, not around it.
struct Reach {
  game::Point middle;
  double yaw = 0;  // degrees
  double along = 0;  // half of its size: along the yaw and across it
  double across = 0;

  // `spare`: how much larger it is taken.
  [[nodiscard]] bool holds(const game::Point& at, double spare) const;
  // The place in the box that is the nearest one on the plan, in the height of `at`.
  [[nodiscard]] game::Point nearest(const game::Point& at) const;
};

struct Destination {
  game::Point thing;
  std::optional<Reach> reach{};
  std::span<const game::Point> dangers{};  // traps and broken glass: nobody is put into them
  const PathField* ways = nullptr;          // to the player: this side of a locked door is better than the other one
};

// Where on the floor somebody can be put to use a thing, the best place first. Empty: there is no floor near it.
[[nodiscard]] std::vector<game::Point> landings(const PathGrid& grid, const Destination& to, const Look& look);

}  // namespace sos::radar
