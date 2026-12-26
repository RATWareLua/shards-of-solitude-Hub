#pragma once
#include <cstdint>
#include <optional>
#include <vector>

#include "game/state.hh"
#include "i18n/text.hh"
#include "story/endings.hh"

// What is left to do for an ending. The tasks have no order of their own: each one only names what must be done before it,
// everything else can be done in any order. Pure logic without Windows and the engine.
namespace sos::story {

enum class TaskId : std::uint8_t {
  kTrial, kPadlock, kDoorA, kDoorB, kAnswers, kOfferings, kCursedThing, kPlanks, kExitKey, kWait, kCapture, kLeave, kReturn, kGive, kQuestions, kHeart,
};

// One thing or action of a task.
struct Part {
  i18n::Text text;
  bool done = false;
  std::optional<game::Thing> thing{};
  int detail = 0;                         // which of these things: see Object::detail; 0: any
  std::optional<i18n::Text> answer{};     // what to choose in the game
  std::optional<game::Thing> behind{};    // a locked door or the padlock is in the way
  bool ready = false;                     // it can be done right now
};

enum class TaskState : std::uint8_t { kDone, kOpen, kWaiting };

struct Task {
  TaskId id;
  i18n::Text text;
  i18n::Text note;  // how it works in the game
  std::vector<Part> parts;
  std::vector<TaskId> after{};  // what has to be done before it
  bool optional = false;        // only for an achievement
  TaskState state = TaskState::kOpen;

  [[nodiscard]] int parts_done() const;
};

// `barriers`: the locked doors on the way to each object. Empty: this ending cannot be reached from the current level.
[[nodiscard]] std::vector<Task> plan_for(Ending ending, const game::State& state, const std::vector<game::Barrier>& barriers = {});

[[nodiscard]] const Task* find_task(const std::vector<Task>& tasks, TaskId id);
// Is it the thing this part speaks of, and is it still of use?
[[nodiscard]] bool is_meant(const Part& part, const game::Object& object);
// Where one can go right now: the objects of all parts that are ready.
[[nodiscard]] std::vector<std::uint64_t> wanted_objects(const std::vector<Task>& tasks, const game::State& state);

// After a right answer the circle throws the player into a trial. 0: the player is in the factory, 1 or 2: in which one.
[[nodiscard]] int trial_of(const game::State& state);
// The same for any place of the level: things lie in the trials too.
[[nodiscard]] int trial_at(const game::State& state, const game::Point& place);

[[nodiscard]] i18n::Text name_of(game::SpiritName name);
[[nodiscard]] i18n::Text name_of(game::SpiritDate date);

}  // namespace sos::story
