#pragma once
#include <array>
#include <chrono>
#include <vector>

#include "engine/object.hh"
#include "game/door_reader.hh"
#include "game/state.hh"

namespace sos::game {

// Reads the game into a State. Game thread only.
class StateReader {
 public:
  [[nodiscard]] const State& read();

  // Objects of the current level for the cheats; 0: there is none. Valid until the end of the tick.
  [[nodiscard]] engine::Address world() const { return world_; }
  [[nodiscard]] engine::Address player() const { return player_; }
  [[nodiscard]] engine::Address ghost() const { return find(Thing::kGhost); }
  [[nodiscard]] std::vector<engine::Address> clones() const;

 private:
  struct Actor {
    engine::Handle handle;
    Thing thing = Thing::kGhost;
  };

  void change_level();
  void scan();
  [[nodiscard]] engine::Address find(Thing thing) const;
  void read_player();
  void read_story();
  void read_ghost();
  void read_objects();

  State state_;
  engine::Address world_ = 0;
  engine::Address player_ = 0;
  engine::Name world_name_;
  std::vector<Actor> actors_;
  DoorReader doors_;
  std::chrono::steady_clock::time_point last_scan_;
};

}  // namespace sos::game
