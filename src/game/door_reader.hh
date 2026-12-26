#pragma once
#include <string_view>
#include <vector>

#include "engine/object.hh"
#include "game/state.hh"
#include "radar/building.hh"

namespace sos::game {

// The doors of the level. Game thread only.
class DoorReader {
 public:
  void clear() { doors_.clear(); }
  // Takes an actor in if its class is a door with a leaf.
  void add(engine::Address actor, std::string_view class_name);
  // How far the leaves are open now. The rest is as it was when the doors were added.
  void read(std::vector<Door>& doors) const;

 private:
  struct Hung {
    engine::Handle leaf;
    radar::Placement doorway;
    radar::Placement mesh;
    Lock lock = Lock::kNone;
    std::uint64_t id = 0;
  };
  std::vector<Hung> doors_;
};

// What the key door needs: 1 or 2, 0: no key. The level chooses at its start which of these doors are simply open.
[[nodiscard]] int key_of(engine::Address key_door);

}  // namespace sos::game
