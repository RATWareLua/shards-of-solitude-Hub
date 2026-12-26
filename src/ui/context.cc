#include "ui/context.hh"

#include <algorithm>
#include <cmath>

namespace sos::ui {

const radar::Route* Context::route_to(std::uint64_t object) const {
  const auto found = std::ranges::find(view.routes, object, &radar::Route::object);
  return found == view.routes.end() ? nullptr : &*found;
}

double Context::meters_to(const game::Object& object) const {
  constexpr double kUnits = 100;
  const radar::Route* route = route_to(object.id);
  return route != nullptr ? radar::length_of(*route) / kUnits : meters_between(player.at, object.at);
}

Place free_place() { return {ImGui::GetCursorScreenPos(), ImGui::GetContentRegionAvail()}; }

double meters_between(const game::Point& a, const game::Point& b) {
  constexpr double kUnits = 100;
  return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z) / kUnits;
}

i18n::Text name_of(radar::Storey storey) {
  switch (storey) {
    case radar::Storey::kHalls: return "storey.halls";
    case radar::Storey::kBasement: return "storey.basement";
    case radar::Storey::kMain: return "storey.main";
  }
  return "storey.main";
}

const game::Object* nearest_for(const Context& ui, const story::Part& part) {
  const game::Object* nearest = nullptr;
  double least = 0;
  for (const game::Object& object : ui.view.state.objects) {
    if (!story::is_meant(part, object)) continue;
    const double meters = ui.meters_to(object);
    if (nearest != nullptr && meters >= least) continue;
    nearest = &object;
    least = meters;
  }
  return nearest;
}

Progress progress_of(const std::vector<story::Task>& tasks) {
  Progress progress;
  for (const story::Task& task : tasks) {
    if (task.optional) continue;
    ++progress.all;
    progress.done += task.state == story::TaskState::kDone ? 1 : 0;
  }
  return progress;
}

art::Picture still_of(story::Ending ending) {
  using art::Picture;
  switch (ending) {
    case story::Ending::kDespair: return Picture::kEndingDespair;
    case story::Ending::kResignation: return Picture::kEndingResignation;
    case story::Ending::kTogether: return Picture::kEndingTogether;
    case story::Ending::kNoEscape: return Picture::kEndingNoEscape;
    case story::Ending::kBelongToMe: return Picture::kEndingBelongToMe;
    case story::Ending::kReconciliation: return Picture::kEndingReconciliation;
    case story::Ending::kLiberation: return Picture::kEndingLiberation;
  }
  return Picture::kLevelOther;
}

art::Picture still_of(game::Level level) {
  using art::Picture;
  switch (level) {
    case game::Level::kOther:
    case game::Level::kMenu:
    case game::Level::kPrologue: return Picture::kLevelOther;
    case game::Level::kEasy: return Picture::kLevelEasy;
    case game::Level::kNormal: return Picture::kLevelNormal;
    case game::Level::kHard: return Picture::kLevelHard;
    case game::Level::kHell: return Picture::kLevelHell;
    case game::Level::kUltraHell: return Picture::kLevelUltraHell;
    case game::Level::kSilent: return Picture::kLevelSilent;
    case game::Level::kFinalFight: return Picture::kLevelFinalFight;
  }
  return Picture::kLevelOther;
}

}  // namespace sos::ui
