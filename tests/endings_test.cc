#include "story/endings.hh"

#include <algorithm>
#include <set>
#include <string_view>

#include "check.hh"
#include "story/jump.hh"
#include "story/plan.hh"
#include "util/contains.hh"

using namespace sos::story;
using sos::game::Barrier;
using sos::game::Level;
using sos::game::Object;
using sos::game::State;
using sos::game::Thing;
using sos::util::contains;

namespace {

State level_with(Level level, std::vector<Object> objects) {
  State state;
  state.level = level;
  state.player.present = true;
  state.objects = std::move(objects);
  return state;
}

TaskState state_of(const std::vector<Task>& tasks, TaskId id) {
  const Task* task = find_task(tasks, id);
  CHECK(task != nullptr);
  return task == nullptr ? TaskState::kDone : task->state;
}

void every_ending_is_in_its_place() {
  std::set<std::string_view> ids;
  for (std::size_t i = 0; i < kEndings; ++i) {
    const EndingInfo& info = endings()[i];
    CHECK(static_cast<std::size_t>(info.ending) == i);
    CHECK(ids.insert(info.id).second);
    CHECK(find_ending(info.id) == &info);
    CHECK(!info.levels().empty());
    // Only the normal level counts the minutes in the first room.
    if (info.ending == Ending::kDespair) CHECK(info.levels() == std::vector{Level::kNormal});
    CHECK(!reachable_on(info.ending, Level::kEasy));  // the training
    for (const Level level : info.levels()) CHECK(!plan_for(info.ending, level_with(level, {})).empty());
    CHECK(plan_for(info.ending, level_with(Level::kMenu, {})).empty());
  }
  CHECK(find_ending("nothing") == nullptr);
}

void hard_levels_end_differently() {
  CHECK(reachable_on(Ending::kTogether, Level::kNormal) && !reachable_on(Ending::kTogether, Level::kHell));
  CHECK(reachable_on(Ending::kNoEscape, Level::kHell) && !reachable_on(Ending::kNoEscape, Level::kNormal));
}

void what_does_not_depend_on_each_other_is_open_together() {
  State state = level_with(Level::kUltraHell, {});
  state.exit = {.present = true, .planks = 4};
  const auto tasks = plan_for(Ending::kNoEscape, state);
  for (const TaskId id : {TaskId::kAnswers, TaskId::kOfferings, TaskId::kPlanks, TaskId::kExitKey}) CHECK(state_of(tasks, id) == TaskState::kOpen);
  CHECK(state_of(tasks, TaskId::kCapture) == TaskState::kWaiting && state_of(tasks, TaskId::kLeave) == TaskState::kWaiting);
  CHECK(find_task(tasks, TaskId::kLeave)->after.size() == 3);
  CHECK(find_task(tasks, TaskId::kPadlock) == nullptr);  // nothing is known to be behind it
}

void only_what_can_be_done_now_is_wanted() {
  State state = level_with(Level::kUltraHell, {{1, Thing::kOfferingFirst, {}},
                                               {2, Thing::kOfferingSecond, {}},
                                               {3, Thing::kCrowbar, {}},
                                               {4, Thing::kExitKey, {}},
                                               {5, Thing::kExit, {}},
                                               {6, Thing::kLocker, {}},
                                               {7, Thing::kCircle, {}},
                                               {8, Thing::kNameLetter, {}}});
  state.exit = {.present = true, .planks = 4};
  auto wanted = wanted_objects(plan_for(Ending::kNoEscape, state), state);
  std::ranges::sort(wanted);
  CHECK((wanted == std::vector<std::uint64_t>{1, 2, 3, 4, 8}));  // the planks need the crowbar, the circle needs a letter

  state.ritual.carried[0] = state.ritual.awake = true;
  state.player.crowbar = true;
  wanted = wanted_objects(plan_for(Ending::kNoEscape, state), state);
  std::ranges::sort(wanted);
  CHECK((wanted == std::vector<std::uint64_t>{2, 4, 5, 7}));
}

void offerings_are_one_task() {
  State state = level_with(Level::kNormal, {{2, Thing::kOfferingSecond, {}}});
  state.ritual.carried[0] = true;
  const auto tasks = plan_for(Ending::kReconciliation, state);
  const Task* offerings = find_task(tasks, TaskId::kOfferings);
  CHECK(offerings != nullptr && offerings->parts.size() == 3 && offerings->parts_done() == 1 && offerings->state == TaskState::kOpen);
}

// Offerings in the pockets are not in the circle: that is known only when the circle has started.
void carried_offerings_are_not_laid_down() {
  State state = level_with(Level::kNormal, {{1, Thing::kCircle, {}}});
  state.ritual.present = state.ritual.awake = state.ritual.name_solved = state.ritual.date_solved = true;
  state.ritual.carried = {true, true, true};
  CHECK(state.ritual.carried_count() == 3 && state.ritual.answered() && !state.ritual.offerings_placed());
  const auto tasks = plan_for(Ending::kReconciliation, state);
  const Task* capture = find_task(tasks, TaskId::kCapture);
  CHECK(state_of(tasks, TaskId::kOfferings) == TaskState::kDone);
  CHECK(capture != nullptr && capture->state == TaskState::kOpen && !capture->parts[0].done && capture->parts[0].ready && !capture->parts[1].ready);
  state.ritual.started = true;
  CHECK(state.ritual.offerings_placed());
}

void only_one_way_leads_out_of_the_second_trial() {
  CHECK(!sos::game::is_decoy({.thing = Thing::kSecondTrialExit, .detail = 1}) && sos::game::is_decoy({.thing = Thing::kSecondTrialExit}));
  CHECK(!sos::game::is_decoy({.thing = Thing::kFirstTrialExit}) && !sos::game::is_decoy({.thing = Thing::kMedkit}));
}

void the_game_may_do_a_part_of_the_plan_itself() {
  State state = level_with(Level::kHell, {});
  state.exit = {.present = true, .planks = 1};
  CHECK(state_of(plan_for(Ending::kNoEscape, state), TaskId::kPlanks) == TaskState::kOpen);
  state.exit.planks = 0;
  state.player.exit_key = state.ritual.trapped = true;
  const auto tasks = plan_for(Ending::kNoEscape, state);
  for (const TaskId id : {TaskId::kPlanks, TaskId::kExitKey, TaskId::kCapture, TaskId::kAnswers, TaskId::kOfferings}) CHECK(state_of(tasks, id) == TaskState::kDone);
  CHECK(state_of(tasks, TaskId::kLeave) == TaskState::kOpen);
}

void a_started_circle_needs_nothing_but_her() {
  State state = level_with(Level::kNormal, {});
  state.ritual.present = state.ritual.started = state.ritual.banishes = true;
  const auto tasks = plan_for(Ending::kReconciliation, state);
  CHECK(state_of(tasks, TaskId::kOfferings) == TaskState::kDone && state_of(tasks, TaskId::kAnswers) == TaskState::kDone);
  const Task* capture = find_task(tasks, TaskId::kCapture);
  CHECK(capture != nullptr && capture->state == TaskState::kOpen && capture->parts[0].done && capture->parts[1].ready);
}

void questions_are_not_in_the_way() {
  State state = level_with(Level::kHell, {{1, Thing::kPicture, {}, false, 0}, {2, Thing::kPicture, {}, false, 1}, {3, Thing::kPictureChest, {}}, {4, Thing::kCircle, {}}});
  auto tasks = plan_for(Ending::kLiberation, state);
  const auto wanted = wanted_objects(tasks, state);
  CHECK(!contains(wanted, 1U) && contains(wanted, 2U) && !contains(wanted, 3U));  // the chest opens after the right picture
  CHECK(find_task(tasks, TaskId::kQuestions)->optional && !contains(find_task(tasks, TaskId::kGive)->after, TaskId::kQuestions));
  state.ritual.trapped = state.ritual.last_item = true;
  tasks = plan_for(Ending::kLiberation, state);
  CHECK(state_of(tasks, TaskId::kGive) == TaskState::kOpen && state_of(tasks, TaskId::kQuestions) == TaskState::kOpen);
  CHECK(find_task(tasks, TaskId::kExitKey) == nullptr);  // this ending does not need the exit
}

void locked_doors_come_before_what_is_behind_them() {
  State state = level_with(Level::kHell, {{1, Thing::kExitKey, {}}, {2, Thing::kPadlock, {}}, {3, Thing::kKeyA, {}}, {4, Thing::kLockedDoor, {}, false, 1},
                                          {5, Thing::kLockedDoor, {}, false, 2}, {6, Thing::kCrowbar, {}}, {7, Thing::kKeyB, {}}});
  // The key of the exit is behind the padlock and the door 2A, whose key is behind the door 1A.
  const std::vector<Barrier> barriers{{1, 2}, {1, 5}, {7, 4}};
  auto tasks = plan_for(Ending::kBelongToMe, state, barriers);
  CHECK(state_of(tasks, TaskId::kPadlock) == TaskState::kOpen && state_of(tasks, TaskId::kDoorA) == TaskState::kOpen);
  CHECK(state_of(tasks, TaskId::kDoorB) == TaskState::kWaiting && state_of(tasks, TaskId::kExitKey) == TaskState::kWaiting);
  CHECK(find_task(tasks, TaskId::kExitKey)->parts[0].behind == Thing::kPadlock);
  auto wanted = wanted_objects(tasks, state);
  std::ranges::sort(wanted);
  CHECK((wanted == std::vector<std::uint64_t>{2, 3, 6}));
  // An open door is not a task any more.
  for (Object& object : state.objects) object.spent = object.thing == Thing::kPadlock || object.thing == Thing::kLockedDoor;
  tasks = plan_for(Ending::kBelongToMe, state, barriers);
  CHECK(find_task(tasks, TaskId::kPadlock) == nullptr && find_task(tasks, TaskId::kDoorA) == nullptr && state_of(tasks, TaskId::kExitKey) == TaskState::kOpen);
}

void a_trial_stops_everything_else() {
  State state = level_with(Level::kHell, {{1, Thing::kFirstTrialExit, {20000, 0, 0}, false, 1}, {2, Thing::kSecondTrialExit, {0, 40000, 0}, false, 0},
                                          {3, Thing::kSecondTrialExit, {300, 40000, 0}, false, 1}, {4, Thing::kCrowbar, {}}});
  CHECK(trial_of(state) == 0 && find_task(plan_for(Ending::kNoEscape, state), TaskId::kTrial) == nullptr);
  state.player.at = {0, 39000, 0};
  CHECK(trial_of(state) == 2);
  const auto tasks = plan_for(Ending::kNoEscape, state);
  CHECK(tasks.front().id == TaskId::kTrial && std::ranges::count(tasks, TaskState::kOpen, &Task::state) == 1);
  CHECK(wanted_objects(tasks, state) == std::vector<std::uint64_t>{3});  // only one way out is right
  state.player.at = {19000, 0, 0};
  CHECK(trial_of(state) == 1);
}

void the_heart_is_the_only_goal_of_the_last_fight() {
  State state = level_with(Level::kFinalFight, {{1, Thing::kHeart, {}}, {3, Thing::kMedkit, {}}});
  state.heart.present = true;
  CHECK(wanted_objects(plan_for(Ending::kLiberation, state), state) == std::vector<std::uint64_t>{1});
}

// The hub does not put the player beside Miyuki, into a trap, or past a trial.
void one_can_jump_only_to_what_is_of_use() {
  State state = level_with(Level::kHell, {{1, Thing::kKeyA, {}}, {2, Thing::kGhost, {}}, {3, Thing::kTrapForPlayer, {}}, {4, Thing::kFirstTrialExit, {19000, 0, 0}},
                                          {5, Thing::kSecondTrialExit, {-19000, 0, 0}}, {6, Thing::kCrowbar, {}, true}, {7, Thing::kLocker, {}}, {8, Thing::kCandle, {21000, 3000, 0}}, {9, Thing::kHeart, {}}});
  state.player.present = true;
  const auto open = [&] {
    std::set<std::uint64_t> ids;
    for (const Object& object : state.objects) {
      if (can_jump_to(state, object)) ids.insert(object.id);
    }
    return ids;
  };
  CHECK(open() == std::set<std::uint64_t>({1, 7}));
  state.player.at = {18000, 0, 0};
  CHECK(open() == std::set<std::uint64_t>({4, 8}));  // a candle lies in the first trial
  state.player.at = {-18000, 0, 0};
  CHECK(open() == std::set<std::uint64_t>{5});
  state.player.at = {};
  state.player.hidden = true;  // one just leaves the locker
  CHECK(can_jump(state) && open().size() == 2);
  state.player.held = true;
  CHECK(!can_jump(state) && open().empty());
  state.player = {.present = true, .dead = true};
  CHECK(open().empty());
  state.player = {};
  CHECK(!can_jump(state));
}

}  // namespace

void test_endings() {
  one_can_jump_only_to_what_is_of_use();
  every_ending_is_in_its_place();
  hard_levels_end_differently();
  what_does_not_depend_on_each_other_is_open_together();
  only_what_can_be_done_now_is_wanted();
  offerings_are_one_task();
  carried_offerings_are_not_laid_down();
  only_one_way_leads_out_of_the_second_trial();
  the_game_may_do_a_part_of_the_plan_itself();
  a_started_circle_needs_nothing_but_her();
  questions_are_not_in_the_way();
  locked_doors_come_before_what_is_behind_them();
  a_trial_stops_everything_else();
  the_heart_is_the_only_goal_of_the_last_fight();
}
