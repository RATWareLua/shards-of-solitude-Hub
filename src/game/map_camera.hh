#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

#include "engine/object.hh"
#include "game/building_reader.hh"
#include "game/state.hh"
#include "radar/doorways.hh"
#include "radar/floor_map.hh"
#include "radar/floor_plan.hh"
#include "radar/path_grid.hh"
#include "radar/photos.hh"
#include "util/background.hh"

namespace sos::game {

// Draws the map of the level: the plan comes from the navigation mesh and the pieces of the building, and a camera of the engine photographs the floors
// from above. Game thread only, but the drawing itself is done on another one. A photo makes the game wait for the
// graphics card, so there is a long rest after each, and a level is photographed only on the first visit.
class MapCamera {
 public:
  using Floors = std::shared_ptr<const std::vector<radar::FloorMap>>;  // by Storey
  using Plan = std::shared_ptr<const radar::LevelPlan>;

  void change_level();
  // true: the plan or the pictures have changed.
  bool step(engine::Address world, const State& state);
  // Before unloading: takes the camera out of the level and waits for the other thread.
  void stop();
  [[nodiscard]] const Floors& floors() const { return work_.floors; }
  [[nodiscard]] const Plan& plan() const { return work_.plan; }
  // Which locked doors are in the way; nullptr: not known yet.
  [[nodiscard]] const radar::Doorways* doorways() const { return work_.doorways.get(); }
  // Where one can walk; nullptr: not known yet.
  [[nodiscard]] const std::shared_ptr<const radar::PathGrid>& grid() const { return work_.grid; }

 private:
  using Clock = std::chrono::steady_clock;
  enum class Stage { kWait, kRead, kPlan, kDraw, kPhotograph, kPaint, kDone };
  // What goes to the other thread and back.
  struct Drawing {
    std::filesystem::path file;
    Plan plan;
    std::shared_ptr<const radar::Doorways> doorways;
    std::shared_ptr<const radar::PathGrid> grid;
    std::vector<radar::FloorMap> floors;
    radar::Photos photos;
    std::vector<radar::Shot> shots;
  };
  // Everything about one level.
  struct Work {
    Stage stage = Stage::kWait;
    int ticks = 0;
    BuildingReader building;
    std::shared_ptr<Drawing> drawing;
    std::size_t next = 0;  // the shot to take
    Clock::time_point rest_until;
    engine::Handle camera;
    Plan plan;
    Floors floors;
    std::shared_ptr<const radar::Doorways> doorways;
    std::shared_ptr<const radar::PathGrid> grid;
  };

  [[nodiscard]] bool make_plan(engine::Address world, const State& state);
  // Takes over what the other thread has drawn.
  void publish();
  void photograph(engine::Address world);
  void paint();
  [[nodiscard]] bool set_up(engine::Address world, const State& state);
  [[nodiscard]] bool take(engine::Address world, const radar::Shot& shot);
  void remove_camera();

  Work work_;
  util::Background background_;
  // The engine fills this array and keeps its memory; giving the same one back every time avoids a leak per photo.
  engine::ArrayView pixels_;
};

}  // namespace sos::game
