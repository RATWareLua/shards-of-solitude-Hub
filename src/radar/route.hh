#pragma once
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "game/state.hh"

namespace sos::radar {

// The way from the player to one object.
struct Route {
  std::uint64_t object = 0;
  std::vector<game::Point> points;  // they lie on the floor
  bool complete = false;            // false: it ends before the object, or a locked door stands on it
};

// Looks from one place to another in the game: from 0 to 1, where something solid stands in the way. Empty: nothing does.
using Look = std::function<std::optional<double>(const game::Point& from, const game::Point& to)>;

[[nodiscard]] double length_of(const Route& route);

}  // namespace sos::radar
