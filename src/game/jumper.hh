#pragma once
#include <optional>
#include <vector>

#include "engine/world.hh"
#include "game/state.hh"
#include "radar/path_grid.hh"
#include "radar/route.hh"

namespace sos::game {

// Puts the player beside a thing, so that the player takes it as usual, and back again. Game thread only.
class Jumper {
 public:
  enum class Result { kDone, kNoFloor, kNoRoom };

  struct Player {
    engine::Address world = 0;
    engine::Address pawn = 0;
  };
  Result jump(const Player& player, const State& state, const Object& object, const radar::PathGrid& grid, const radar::Look& look);
  // To where the last jump began.
  Result jump_back(const Player& player);
  [[nodiscard]] std::optional<Point> way_back() const;
  // Another level or another part of it: there is no way back.
  void forget() { left_.clear(); }

 private:
  struct Stand {
    engine::Vector at;
    engine::Rotation look;
  };
  std::vector<Stand> left_;  // the places the player jumped from, the last one at the end
};

}  // namespace sos::game
