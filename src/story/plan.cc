#include "story/plan.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "util/contains.hh"

namespace sos::story {
namespace {

using game::Barrier;
using game::Level;
using game::Object;
using game::State;
using game::Thing;

class Planner {
 public:
  Planner(const State& state, const std::vector<Barrier>& barriers) : state_(state), barriers_(barriers) {}

  std::vector<Task> plan(Ending ending) {
    if (state_.level == Level::kFinalFight) {
      add(TaskId::kHeart, "task.heart", "task.heart_note", {part("thing.heart", !state_.heart.present, Thing::kHeart)});
      return finish();
    }
    switch (ending) {
      case Ending::kDespair: add(TaskId::kWait, "task.wait", "task.wait_note", {part("part.wait", false)}); break;
      case Ending::kResignation:
        add_exit_key("task.exit_key_stay_note");
        add(TaskId::kReturn, "task.return", "task.return_note", {part("part.return", false)}, {TaskId::kExitKey});
        break;
      case Ending::kTogether:
        add_exit("task.exit_key_leave_note");
        add_leave({TaskId::kPlanks, TaskId::kExitKey}, "task.leave_note");
        break;
      case Ending::kBelongToMe:
        add_exit("task.exit_key_note");
        add_leave({TaskId::kPlanks, TaskId::kExitKey}, "task.leave_alone_note");
        break;
      case Ending::kNoEscape:
        add_ritual();
        add_exit("task.exit_key_note");
        add_leave({TaskId::kCapture, TaskId::kPlanks, TaskId::kExitKey}, "task.leave_safe_note");
        break;
      case Ending::kReconciliation: add_ritual(); break;
      case Ending::kLiberation:
        add_ritual();
        add_cursed_thing();
        add(TaskId::kGive, "task.give", "task.give_note", {part("part.give", false, Thing::kCircle)}, {TaskId::kCapture, TaskId::kCursedThing});
        add(TaskId::kQuestions, "task.questions", "task.questions_note", {part("part.questions", state_.ritual.questions_done, Thing::kCircle)}, {TaskId::kCapture}, true);
        break;
    }
    add_doors();
    add_trial();
    return finish();
  }

 private:
  static Part part(i18n::Text text, bool done, std::optional<Thing> thing = std::nullopt, int detail = 0) {
    return {.text = text, .done = done, .thing = thing, .detail = detail};
  }
  static Part answer(i18n::Text text, bool done, i18n::Text value) { return {.text = text, .done = done, .thing = Thing::kCircle, .answer = value}; }

  void add(TaskId id, i18n::Text text, i18n::Text note, std::vector<Part> parts, std::vector<TaskId> after = {}, bool optional = false) {
    tasks_.push_back({.id = id, .text = text, .note = note, .parts = std::move(parts), .after = std::move(after), .optional = optional});
  }

  [[nodiscard]] bool offers(Thing thing, int detail = 0) const {
    return std::ranges::any_of(state_.objects, [&](const Object& object) {
      return object.thing == thing && !object.spent && (detail == 0 || object.detail == detail);
    });
  }

  // The answer to the circle and the trial it leads to, then the three offerings, then the ghost.
  void add_ritual() {
    const game::Ritual& ritual = state_.ritual;
    const bool over = ritual.offerings_placed();
    // One of the two letters is enough to wake the circle, and the hub knows both answers.
    const bool awake = over || ritual.awake || ritual.name_solved;
    const Thing letter = !offers(Thing::kNameLetter) && offers(Thing::kDateLetter) ? Thing::kDateLetter : Thing::kNameLetter;
    add(TaskId::kAnswers, "task.answers", "task.answers_note",
        {part("part.letter", awake, letter), answer("ritual.name", over || ritual.name_solved, name_of(ritual.name)),
         answer("ritual.date", over || ritual.date_solved, name_of(ritual.date))});

    constexpr std::array kOfferings{Thing::kOfferingFirst, Thing::kOfferingSecond, Thing::kOfferingThird};
    std::vector<Part> offerings;
    for (std::size_t i = 0; i < kOfferings.size(); ++i) offerings.push_back(part(game::info_of(kOfferings[i]).name, over || ritual.carried[i], kOfferings[i]));
    add(TaskId::kOfferings, "task.offerings", "task.offerings_note", std::move(offerings));

    std::vector<Part> capture{part("part.place", over, Thing::kCircle), part("part.lure", ritual.trapped, Thing::kCircle)};
    const std::vector<TaskId> after{TaskId::kAnswers, TaskId::kOfferings};
    if (ritual.banishes) {
      add(TaskId::kCapture, "task.banish", "task.banish_note", std::move(capture), after);
    } else {
      add(TaskId::kCapture, "task.capture", "task.capture_note", std::move(capture), after);
    }
  }

  void add_cursed_thing() {
    const bool taken = state_.ritual.last_item;
    add(TaskId::kCursedThing, "task.cursed_thing", "task.cursed_thing_note",
        {part("part.picture", taken || !offers(Thing::kPicture, 1), Thing::kPicture, 1), part("part.cursed_thing", taken, Thing::kPictureChest)});
  }

  void add_exit(i18n::Text key_note) {
    const game::Exit& exit = state_.exit;
    const bool free = exit.present && exit.planks == 0;
    add(TaskId::kPlanks, "task.planks", "task.planks_note",
        {part("thing.crowbar", free || state_.player.crowbar, Thing::kCrowbar), part("part.planks", free, Thing::kExit)});
    add_exit_key(key_note);
  }

  void add_exit_key(i18n::Text note) {
    add(TaskId::kExitKey, "task.exit_key", note, {part("thing.exit_key", state_.player.exit_key || state_.player.staying, Thing::kExitKey)});
  }

  void add_leave(std::vector<TaskId> after, i18n::Text note) {
    add(TaskId::kLeave, "task.leave", note, {part("part.leave", false, Thing::kExit)}, std::move(after));
  }

  // Nothing else can be done until the player finds the way out.
  void add_trial() {
    const int trial = trial_of(state_);
    if (trial == 0) return;
    for (Task& task : tasks_) task.after.push_back(TaskId::kTrial);
    if (trial == 1) {
      add(TaskId::kTrial, "task.trial", "task.trial_first_note", {part("part.trial_exit", false, Thing::kFirstTrialExit, 1)});
    } else {
      add(TaskId::kTrial, "task.trial", "task.trial_second_note", {part("part.trial_exit", false, Thing::kSecondTrialExit, 1)});
    }
    std::ranges::rotate(tasks_, tasks_.end() - 1);
  }

  // The doors that stand between the player and what the tasks speak of. A key may lie behind another door.
  void add_doors() {
    for (std::size_t i = 0; i < tasks_.size(); ++i) {  // bound: at most three tasks of doors are added
      std::vector<const Object*> doors;
      for (Part& part : tasks_[i].parts) {
        if (part.done || !part.thing) continue;
        for (const Object* door : doors_to(part)) {
          part.behind = part.behind.value_or(door->thing);
          doors.push_back(door);
        }
      }
      for (const Object* door : doors) add_door(*door);
    }
    // Doors first: they lead to all the rest.
    std::ranges::stable_partition(tasks_, [](const Task& task) { return is_door(task.id); });
  }

  static bool is_door(TaskId id) { return id == TaskId::kPadlock || id == TaskId::kDoorA || id == TaskId::kDoorB; }

  [[nodiscard]] std::vector<const Object*> doors_to(const Part& part) const {
    std::vector<const Object*> doors;
    const auto goal = std::ranges::find_if(state_.objects, [&](const Object& object) { return is_meant(part, object); });
    if (goal == state_.objects.end()) return doors;
    for (const Barrier& barrier : barriers_) {
      if (barrier.object != goal->id) continue;
      const Object* door = state_.find(barrier.door);
      if (door != nullptr && !door->spent) doors.push_back(door);
    }
    return doors;
  }

  void add_door(const Object& door) {
    const bool padlock = door.thing == Thing::kPadlock;
    const bool first = door.detail == 1;
    const TaskId id = padlock ? TaskId::kPadlock : first ? TaskId::kDoorA : TaskId::kDoorB;
    if (find_task(tasks_, id) != nullptr) return;
    if (padlock) {
      add(id, "task.padlock", "task.padlock_note", {part("part.padlock", false, Thing::kPadlock)});
    } else if (first) {
      add(id, "task.door_a", "task.door_note", {part("thing.key_a", state_.player.key_a, Thing::kKeyA), part("part.door", false, Thing::kLockedDoor, 1)});
    } else {
      add(id, "task.door_b", "task.door_note", {part("thing.key_b", state_.player.key_b, Thing::kKeyB), part("part.door", false, Thing::kLockedDoor, 2)});
    }
  }

  // Now it is known what waits for what.
  std::vector<Task> finish() {
    for (Task& task : tasks_) {
      if (task.parts_done() == static_cast<int>(task.parts.size())) task.state = TaskState::kDone;
    }
    for (Task& task : tasks_) {
      if (task.state == TaskState::kDone) continue;
      const bool waits = std::ranges::any_of(task.after, [&](TaskId id) {
        const Task* first = find_task(tasks_, id);
        return first != nullptr && first->state != TaskState::kDone;
      });
      if (!waits) mark_ready(task);
      task.state = std::ranges::any_of(task.parts, &Part::ready) ? TaskState::kOpen : TaskState::kWaiting;
    }
    return std::move(tasks_);
  }

  // The offerings lie in different places; the parts of the other tasks follow one after another.
  static void mark_ready(Task& task) {
    for (Part& part : task.parts) {
      if (part.done) continue;
      part.ready = !part.behind;
      if (task.id != TaskId::kOfferings) return;
    }
  }

  const State& state_;
  const std::vector<Barrier>& barriers_;
  std::vector<Task> tasks_;
};

}  // namespace

int Task::parts_done() const { return static_cast<int>(std::ranges::count_if(parts, &Part::done)); }

std::vector<Task> plan_for(Ending ending, const State& state, const std::vector<Barrier>& barriers) {
  if (!reachable_on(ending, state.level)) return {};
  return Planner(state, barriers).plan(ending);
}

const Task* find_task(const std::vector<Task>& tasks, TaskId id) {
  const auto found = std::ranges::find(tasks, id, &Task::id);
  return found == tasks.end() ? nullptr : &*found;
}

bool is_meant(const Part& part, const Object& object) {
  return part.thing == object.thing && !object.spent && (part.detail == 0 || part.detail == object.detail);
}

std::vector<std::uint64_t> wanted_objects(const std::vector<Task>& tasks, const State& state) {
  std::vector<std::uint64_t> result;
  for (const Task& task : tasks) {
    if (task.optional) continue;
    for (const Part& part : task.parts) {
      if (!part.ready) continue;
      for (const Object& object : state.objects) {
        if (is_meant(part, object) && !util::contains(result, object.id)) result.push_back(object.id);
      }
    }
  }
  return result;
}

int trial_of(const State& state) { return state.player.present ? trial_at(state, state.player.at) : 0; }

int trial_at(const State& state, const game::Point& place) {
  constexpr double kNear = 9500;  // the trials lie farther than that from the factory
  int trial = 0;
  double nearest = kNear;
  for (const Object& object : state.objects) {
    if (object.thing != Thing::kFirstTrialExit && object.thing != Thing::kSecondTrialExit) continue;
    const double distance = std::hypot(object.at.x - place.x, object.at.y - place.y);
    if (distance >= nearest) continue;
    nearest = distance;
    trial = object.thing == Thing::kFirstTrialExit ? 1 : 2;
  }
  return trial;
}

i18n::Text name_of(game::SpiritName name) {
  switch (name) {
    case game::SpiritName::kIzanami: return "name.izanami";
    case game::SpiritName::kRemi: return "name.remi";
    case game::SpiritName::kUnknown: break;
  }
  return "common.not_set";
}

i18n::Text name_of(game::SpiritDate date) {
  switch (date) {
    case game::SpiritDate::kApril8: return "date.april_8";
    case game::SpiritDate::kJune23: return "date.june_23";
    case game::SpiritDate::kDecember13: return "date.december_13";
    case game::SpiritDate::kUnknown: break;
  }
  return "common.not_set";
}

}  // namespace sos::story
