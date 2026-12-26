#pragma once
#include <array>
#include <chrono>
#include <optional>
#include <vector>

#include "engine/object.hh"
#include "engine/silence.hh"

namespace sos::game {

// Peaceful Miyuki: she never attacks, walks or runs beside the player, and neither a shot nor a trap makes her angry.
// She sets no traps and leaves the light and the generator alone.
// Resetting the flags of her anger is not enough, she would have time to strike. So the events that make her angry or
// kill the player are switched off, her behaviour tree is stopped, and the hub itself leads her to the player.
// Her eyes, hair and clothes stay as the level makes them.
// Game thread only.
class Peace {
 public:
  void keep(engine::Address world, engine::Address ghost, engine::Address player);
  // Her copies stand still and do not strike.
  void keep_clones(const std::vector<engine::Address>& clones);
  void undo();

 private:
  struct Mood {
    bool normal = false;
    bool mad = false;
    bool demon = false;
    bool one_shot = false;
    bool one_shot_and_demon = false;
    bool may_turn_demon = false;
    bool counts_madness = false;
    bool attacks = false;
    bool changes_looks = false;
  };

  void begin(engine::Address ghost);
  void calm(engine::Address ghost) const;
  void let_walk(engine::Address ghost);
  void follow(engine::Address ghost, engine::Address player);

  engine::Silence silence_;
  std::array<engine::Silence, 6> around_;  // her lines of the chase, her traps and the switches she pulls
  engine::Handle ghost_;
  std::vector<engine::Handle> clones_;
  Mood before_;
  engine::Address model_ = 0;  // what she looked like when it began; the wardrobe changes it
  std::chrono::steady_clock::time_point last_order_;
  std::optional<std::chrono::steady_clock::time_point> still_since_;  // she could walk but her movement is off
};

}  // namespace sos::game
