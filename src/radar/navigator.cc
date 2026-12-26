#include "radar/navigator.hh"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <utility>

#include "util/contains.hh"

namespace sos::radar {
namespace {

using game::Point;

constexpr double kStep = 25;  // units between two points of a route

double distance(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

}  // namespace

void Navigator::clear() {
  background_.wait();
  grid_ = nullptr;
  known_.clear();
  last_ = {};
  routes_.clear();
  waiting_ = again_ = false;
  fields_.clear();
  heights_.clear();
  made_.clear();
  unsettled_.clear();
}

bool Navigator::step(const Query& query, const Look& look) {
  if (background_.busy()) return false;
  bool changed = false;
  if (std::exchange(waiting_, false)) {
    routes_ = std::move(made_);
    changed = true;
    again_ = unfinished_;
    settle(look);
  }
  if (query.grid != grid_) {
    clear();
    grid_ = query.grid;
    if (grid_ != nullptr) heights_.assign(grid_->size(), std::numeric_limits<float>::quiet_NaN());
  }
  if (grid_ == nullptr || query.goals.empty()) {
    last_ = {};
    changed |= !routes_.empty();
    routes_.clear();
    return changed;
  }
  Order order{.start = grid_->under(query.player), .targets = {}, .locked = {}};
  if (order.start == PathGrid::kNone) return changed;  // in the air or behind the walls: the old ways stay
  std::erase_if(known_, [&](const Target& target) { return std::ranges::find(query.goals, target.id, &Goal::id) == query.goals.end(); });
  for (const Goal& goal : query.goals) order.targets.push_back(target_for(goal, look));
  std::ranges::copy_if(query.doors, std::back_inserter(order.locked), [](const game::Door& door) { return door.lock != game::Lock::kNone; });
  if (!again_ && same(order, last_)) return changed;
  last_ = order;
  again_ = false;
  waiting_ = true;
  background_.start([this, order = std::move(order)] { find(order); });
  return changed;
}

// The floor next to a thing may be the one behind the wall. The right one is where nothing solid is between the eyes and the thing.
const Navigator::Target& Navigator::target_for(const Goal& goal, const Look& look) {
  constexpr double kMoved = 40;
  constexpr double kEyes = 110;  // over the floor
  constexpr double kWorse = 4;   // a unit behind something solid is as bad as so many units to walk
  auto known = std::ranges::find(known_, goal.id, &Target::id);
  if (known != known_.end() && distance(known->at, goal.at) < kMoved) return *known;
  if (known == known_.end()) known = known_.insert(known_.end(), Target{});
  *known = {goal.id, goal.at, grid_->around(goal.at)};
  std::vector<std::pair<double, int>> rated;
  for (const int cell : known->cells) {
    const Point floor = grid_->at(cell);
    const Point eyes{floor.x, floor.y, floor.z + kEyes};
    const Point thing{goal.at.x, goal.at.y, goal.at.z + 5};
    const double away = std::hypot(floor.x - goal.at.x, floor.y - goal.at.y);
    const auto stop = look ? look(eyes, thing) : std::nullopt;
    rated.emplace_back(away + (stop ? (1 - *stop) * distance(eyes, thing) * kWorse : 0), cell);
  }
  std::ranges::sort(rated);
  std::ranges::transform(rated, known->cells.begin(), &std::pair<double, int>::second);
  return *known;
}

// The mesh for walking is smoother than the floor: on the ways the real heights are used.
void Navigator::settle(const Look& look) {
  constexpr std::size_t kMost = 60;     // looks at once
  constexpr double kReach = 60;
  constexpr double kMostOff = 38;       // what is farther away is a table or another floor
  if (!look || unsettled_.empty()) return;
  if (unsettled_.size() > kMost) unsettled_.resize(kMost);
  for (const int cell : unsettled_) {
    const Point at = grid_->at(cell);
    const auto hit = look({at.x, at.y, at.z + kReach}, {at.x, at.y, at.z - kReach});
    const double height = hit ? at.z + kReach - *hit * 2 * kReach : at.z;
    heights_[static_cast<std::size_t>(cell)] = static_cast<float>(std::abs(height - at.z) < kMostOff ? height : at.z);
  }
  unsettled_.clear();
  again_ = true;
}

bool Navigator::same(const Order& a, const Order& b) {
  return a.start == b.start && std::ranges::equal(a.targets, b.targets, [](const Target& x, const Target& y) { return x.id == y.id && x.cells == y.cells; }) &&
         std::ranges::equal(a.locked, b.locked, {}, &game::Door::id, &game::Door::id);
}

const PathField* Navigator::field_to(int goal, const Order& order) {
  constexpr int kNewAtOnce = 3;  // the rest comes with the next order: the first ways are not to wait for the last ones
  const auto known = std::ranges::find(fields_, goal, &Field::goal);
  if (known != fields_.end()) return &known->ways;
  if (new_fields_ >= kNewAtOnce) {
    unfinished_ = true;
    return nullptr;
  }
  ++new_fields_;
  return &fields_.emplace_back(goal, PathField(*grid_, goal, order.locked)).ways;
}

void Navigator::find(const Order& order) {
  constexpr std::size_t kMostFields = 24;
  std::vector<std::uint64_t> locked;
  for (const game::Door& door : order.locked) locked.push_back(door.id);
  if (locked != fields_locked_ || fields_.size() > kMostFields) fields_.clear();
  fields_locked_ = std::move(locked);
  made_.clear();
  unsettled_.clear();
  new_fields_ = 0;
  unfinished_ = false;
  std::vector<std::vector<int>> cells;
  for (const Target& target : order.targets) {
    if (target.cells.empty()) continue;
    const auto reached = std::ranges::find_if(target.cells, [&](int cell) { return grid_->joined(order.start, cell); });
    const PathField* ways = field_to(reached != target.cells.end() ? *reached : grid_->nearest(order.start, target.at), order);
    if (ways == nullptr) continue;
    PathField::Path path = ways->from(*grid_, order.start, kStep, heights_);
    if (path.points.size() < 2) continue;
    made_.push_back({target.id, std::move(path.points), reached != target.cells.end() && path.open});
    cells.push_back(std::move(path.cells));
  }
  constexpr std::size_t kNear = 260;  // cells of a way: farther its heights are of no importance yet
  for (std::size_t i = 0; i < kNear; ++i) {
    for (const std::vector<int>& way : cells) {
      if (i < way.size() && std::isnan(heights_[static_cast<std::size_t>(way[i])]) && !util::contains(unsettled_, way[i])) unsettled_.push_back(way[i]);
    }
  }
  std::ranges::sort(made_, {}, length_of);
}

}  // namespace sos::radar
