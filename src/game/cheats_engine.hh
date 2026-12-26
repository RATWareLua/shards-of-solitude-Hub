#pragma once
#include "engine/object.hh"
#include "game/cheats.hh"
#include "game/peace.hh"
#include "game/state_reader.hh"
#include "platform/keyboard.hh"

namespace sos::game {

// Keeps the chosen cheats working. Game thread only.
class CheatsEngine {
 public:
  explicit CheatsEngine(const StateReader& reader) : reader_(reader) {}

  void set(const CheatSettings& settings) { settings_ = settings; }
  // The cheat needs every frame, not every tick.
  [[nodiscard]] bool needs_every_frame() const { return settings_.noclip; }
  void step();
  // Every frame while the player flies: moves the player along the look by the keys that are held.
  void fly(const platform::FlightKeys& keys, double seconds);
  void undo();

 private:
  void keep_speed(engine::Address player);
  void keep_flying(engine::Address player);

  const StateReader& reader_;
  CheatSettings settings_;
  Peace peace_;
  bool peaceful_ = false;
  engine::Handle flying_;
  engine::Handle protected_;
  engine::Handle hurried_;
  double game_speed_ = 0;  // what the game itself set
  double our_speed_ = 0;   // what the hub set instead
};

}  // namespace sos::game
