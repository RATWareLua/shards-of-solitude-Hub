#pragma once
#include "game/state.hh"

namespace sos::radar {

struct Line {
  game::Point from;
  game::Point to;
};

inline constexpr double kWallThick = 24;  // of every wall on the plan, units

}  // namespace sos::radar
