#pragma once
#include <array>
#include <chrono>
#include <cstddef>
#include <vector>

#include "engine/canvas.hh"
#include "engine/object.hh"
#include "game/coat_numbers.hh"
#include "game/sight.hh"
#include "game/state.hh"

namespace sos::game {

// Puts Miyuki and the items into coats. Every body gets a second mesh in the same place, its twin. The game draws the
// twins, and on the way to the graphics card they come into the layer of the hub (platform/coat_layer.hh). All that it
// changes in the game is put back by undo(). Game thread only.
class Glow {
 public:
  void step(engine::Address world, engine::Address ghost, const State& state, const SightSettings& settings);
  // Once per frame: lays the finished bodies over the picture of the game.
  void show(const engine::Canvas& canvas);
  void undo();
  // The level is gone together with everything that was changed in it.
  void change_level();

 private:
  // A mesh of the game and how it was before.
  struct Body {
    engine::Handle mesh;
    engine::Address owner = 0;
    Thing thing = Thing::kGhost;
    bool drawn = true;  // it is in the picture
    bool deep = true;   // and hides what is behind it
    double cloth = 1;  // how much of its clothes is moved by the wind
    engine::Handle twin;
    engine::Address shape = 0;  // the model the twin was made of
    bool wanted = true;
  };
  // Both coats of a thing in one material.
  struct Paint {
    engine::Handle material;
    Numbers numbers;
    bool has_key = false;
  };

  void choose_shapes(const State& state, const SightSettings& settings);
  [[nodiscard]] bool load_materials();
  void follow_layer(engine::Address world);
  [[nodiscard]] engine::Address paint(engine::Address world, Thing thing, const Numbers& numbers);
  void cover(engine::Address owner, engine::Address mesh, Thing thing);
  void cover_ghost(engine::Address ghost, Thing thing);
  void cover_actor(engine::Address actor, Thing thing);
  void dress(engine::Address world, Body& body, const Coats& coats, std::uint32_t own);
  [[nodiscard]] engine::Address make_twin(const Body& body, engine::Address paint) const;
  static void remove_twin(Body& body);
  static void strip(Body& body);

  std::vector<Body> bodies_;
  std::array<Paint, kThings> paints_{};  // by Thing
  engine::Handle coat_;                  // the material both coats are made of
  engine::Handle mark_;                  // the one that only marks what is in the open
  engine::Handle root_;                  // of both
  bool missing_ = false;                 // the game has no such materials
  engine::Handle key_;                   // the texture that stands for the layer
  bool shines_ = false;                  // a coat has light around it
  bool far_ = false;                     // the nearest of Miyuki and her clones is far away
  std::chrono::steady_clock::time_point shown_;  // when the layer was last on the picture
};

}  // namespace sos::game
