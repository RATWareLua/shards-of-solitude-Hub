#pragma once
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/line.hh"

namespace sos::radar {

// The rooms are drawn after the walkable floor, and that ends anywhere beside a door. Here the walls are moved to where the closed
// leaf ends. `loops` are the outlines of the rooms, `doors` go from the hinge to the other edge of the closed leaf.
// Returns the parts of the outlines that are such a leaf themselves: a door in a wall that nobody can walk through.
std::vector<Line> fit_walls_to_doors(std::vector<std::vector<game::Point>>& loops, std::span<const Line> doors);

// The door as an axis of its own: `u` goes along the closed leaf from the hinge (0) to its edge (`wide`), `v` goes through the door.
// Buildings stand along the axes of the level, and so does a door that is hung a little askew.
struct DoorAxis {
  game::Point hinge;
  double x = 0;
  double y = 0;
  double wide = 0;  // 0: the door stands across the building and is left alone

  explicit DoorAxis(const Line& door);
  [[nodiscard]] double u(const game::Point& at) const { return (at.x - hinge.x) * x + (at.y - hinge.y) * y; }
  [[nodiscard]] double v(const game::Point& at) const { return (at.y - hinge.y) * x - (at.x - hinge.x) * y; }
  [[nodiscard]] game::Point at(double along, double through) const { return {hinge.x + x * along - y * through, hinge.y + y * along + x * through, 0}; }
};

}  // namespace sos::radar
