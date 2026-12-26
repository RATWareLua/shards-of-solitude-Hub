#pragma once
#include "game/state.hh"
#include "radar/building.hh"

// Where the leaf of a door is on the plan.
namespace sos::radar {

// `doorway` is the actor, its X goes along the wall. `leaf` is the mesh on it: it begins at the hinge and goes on along
// its longer side. Doors stand upright, so only their yaw counts.
[[nodiscard]] game::Door door_of(const Placement& doorway, const Placement& leaf);

// More than a door that shakes in its frame.
[[nodiscard]] bool is_open(const game::Door& door);

// The line one crosses to walk through the doorway, longer by `spare` on both ends.
struct Threshold {
  game::Point from;
  game::Point to;
};
[[nodiscard]] Threshold threshold_of(const game::Door& door, double spare);

}  // namespace sos::radar
