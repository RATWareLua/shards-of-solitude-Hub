#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game/state.hh"
#include "radar/floor_map.hh"
#include "radar/floor_plan.hh"
#include "radar/route.hh"
#include "ui/preferences.hh"

namespace sos::ui {

// Everything the interface needs for a frame. Put together by the game thread.
struct View {
  bool attached = false;
  game::State state;
  std::vector<game::Barrier> barriers;  // locked doors between the player and things
  std::vector<radar::Route> routes;
  // The plan of the level and pictures of its floors, by Storey. They never change, so the threads share them.
  std::shared_ptr<const radar::LevelPlan> plan;
  std::shared_ptr<const std::vector<radar::FloorMap>> floors;
  std::optional<game::Point> way_back;  // from where the player jumped to a thing
  std::string status;     // result of the last command, in the chosen language
  int status_number = 0;  // grows with every message: the same one twice in a row is news too
};

struct Command {
  enum class Kind { kPreferences, kSelection, kOpenLevel, kJump, kJumpBack };
  Kind kind = Kind::kPreferences;
  Preferences preferences{};
  std::vector<std::uint64_t> selection{};  // objects the player picked on the map
  game::Level level = game::Level::kOther;
  std::uint64_t object = 0;  // to jump to
};
using Send = std::function<void(Command)>;

}  // namespace sos::ui
