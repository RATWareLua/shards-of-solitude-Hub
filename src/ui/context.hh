#pragma once
#include <cstdint>
#include <functional>
#include <vector>

#include "i18n/translator.hh"
#include "radar/ways.hh"
#include "story/jump.hh"
#include "story/plan.hh"
#include "ui/floor_pictures.hh"
#include "ui/page.hh"
#include "ui/skin.hh"
#include "ui/view.hh"

namespace sos::ui {

// Where the player is in the picture on the screen, and where the player looks. It is fresher than the state of the game.
struct Stand {
  bool present = false;
  game::Point at;
  double yaw = 0;  // degrees
};

// What every page gets for one frame.
struct Context {
  const Skin& skin;
  const i18n::Translator& tr;
  const View& view;
  const Send& send;
  Preferences& preferences;
  std::vector<std::uint64_t>& selection;     // objects the player picked on the map
  const std::vector<story::Task>& tasks;     // the plan for the chosen ending
  const std::vector<std::uint64_t>& wanted;  // where one can go for it right now
  const std::vector<radar::Way>& ways;       // the lines to all of these
  const Stand& player;
  const FloorPictures& floors;
  Page& page;  // changed by a page that sends the player to another one

  [[nodiscard]] radar::Storey storey_of(const game::Point& at) const { return view.plan != nullptr ? view.plan->storey_at(at) : radar::storey_of(at); }
  [[nodiscard]] double meters_to(const game::Object& object) const;  // along the way if there is one
  [[nodiscard]] const radar::Route* route_to(std::uint64_t object) const;
  void save_preferences() const { send({.kind = Command::Kind::kPreferences, .preferences = preferences}); }
  void save_selection() const { send({.kind = Command::Kind::kSelection, .selection = selection}); }
  // The hub can put the player beside this object.
  [[nodiscard]] bool can_jump_to(const game::Object& object) const { return view.plan != nullptr && story::can_jump_to(view.state, object); }
  void jump_to(const game::Object& object) const { send({.kind = Command::Kind::kJump, .object = object.id}); }
  void jump_back() const { send({.kind = Command::Kind::kJumpBack}); }
};

void draw_tasks(const Context& ui);
void draw_circle(const Context& ui);
void draw_radar_page(const Context& ui);
void draw_ghost_sight(const Context& ui);
void draw_item_sight(const Context& ui);
void draw_marks_page(const Context& ui);
void draw_cheats(const Context& ui);
void draw_endings(const Context& ui);
void draw_levels(const Context& ui);
void draw_menu_page(const Context& ui, bool& choosing_key, const std::function<void()>& unload);
void draw_signs(const Context& ui);

// Shared by the pages.
[[nodiscard]] Place free_place();  // what is left of the page
[[nodiscard]] double meters_between(const game::Point& a, const game::Point& b);
[[nodiscard]] i18n::Text name_of(radar::Storey storey);
// The nearest object the part of a task speaks of; nullptr: there is none.
[[nodiscard]] const game::Object* nearest_for(const Context& ui, const story::Part& part);
// How much of the plan is done, without what is only for an achievement.
struct Progress {
  int done = 0;
  int all = 0;
};
[[nodiscard]] Progress progress_of(const std::vector<story::Task>& tasks);
// The picture the game itself has for an ending and for a level.
[[nodiscard]] art::Picture still_of(story::Ending ending);
[[nodiscard]] art::Picture still_of(game::Level level);

}  // namespace sos::ui
