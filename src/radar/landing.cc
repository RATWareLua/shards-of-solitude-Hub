#include "radar/landing.hh"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace sos::radar {
namespace {

using game::Point;

constexpr double kEyes = 150;  // over the floor

double on_plan(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y); }

// The lower, the better: about as many units as it is worth to stand farther away for it.
double price_of(const PathGrid& grid, int cell, const Destination& to) {
  constexpr double kBody = 15;      // the zone of the thing only has to touch the body
  constexpr double kOutside = 400;
  constexpr double kComfort = 55;   // closer than that one stands on the thing and does not see it
  constexpr double kDanger = 85;    // from the middle of a trap to its corner, and the body
  constexpr double kHurt = 1000;
  constexpr double kSameFloor = 200;
  constexpr double kOtherSide = 2000;
  constexpr double kNarrow = 20;
  const Point at = grid.at(cell);
  double price = on_plan(at, to.reach ? to.reach->middle : to.thing);
  if (to.reach && !to.reach->holds(at, kBody)) price += kOutside;
  price += 3 * std::max(kComfort - on_plan(at, to.thing), 0.0);
  if (grid.clearance(cell) < kNarrow) price += kNarrow;
  const bool hurts = std::ranges::any_of(to.dangers, [&](const Point& danger) { return on_plan(at, danger) < kDanger && std::abs(at.z - danger.z) < kSameFloor; });
  if (hurts) price += kHurt;
  if (to.ways != nullptr && !to.ways->is_open_from(cell)) price += kOtherSide;
  return price;
}

}  // namespace

bool Reach::holds(const Point& at, double spare) const {
  const Point inside = Reach{middle, yaw, along + spare, across + spare}.nearest(at);
  constexpr double kSame = 0.001;
  return on_plan(inside, at) < kSame;
}

Point Reach::nearest(const Point& at) const {
  const double turn = yaw * std::numbers::pi / 180;
  const double x = at.x - middle.x;
  const double y = at.y - middle.y;
  const double a = std::clamp(x * std::cos(turn) + y * std::sin(turn), -along, along);
  const double b = std::clamp(y * std::cos(turn) - x * std::sin(turn), -across, across);
  return {middle.x + a * std::cos(turn) - b * std::sin(turn), middle.y + a * std::sin(turn) + b * std::cos(turn), at.z};
}

std::vector<Point> landings(const PathGrid& grid, const Destination& to, const Look& look) {
  constexpr int kRings = 11;
  constexpr std::size_t kMostLooks = 48;  // each asks the engine
  constexpr std::size_t kMost = 6;
  constexpr double kWorse = 4;  // a unit behind something solid is as bad as so many units aside
  std::vector<std::pair<double, int>> rated;
  for (const int cell : grid.beside(to.reach ? Point{to.reach->middle.x, to.reach->middle.y, to.thing.z} : to.thing, kRings)) rated.emplace_back(price_of(grid, cell, to), cell);
  std::ranges::sort(rated);
  if (rated.size() > kMostLooks) rated.resize(kMostLooks);
  for (auto& [price, cell] : rated) {
    const Point floor = grid.at(cell);
    const Point eyes{floor.x, floor.y, floor.z + kEyes};
    const Point thing{to.thing.x, to.thing.y, to.thing.z + 5};
    if (const auto stop = look ? look(eyes, thing) : std::nullopt) price += (1 - *stop) * std::hypot(on_plan(eyes, thing), eyes.z - thing.z) * kWorse;
  }
  std::ranges::sort(rated);
  std::vector<Point> result;
  for (const auto& [price, cell] : rated) {
    constexpr double kApart = 40;  // what is in the way of one place is in the way of its neighbours too
    if (result.size() == kMost) break;
    Point floor = grid.at(cell);
    if (std::ranges::any_of(result, [&](const Point& other) { return on_plan(floor, other) < kApart; })) continue;
    // The mesh for walking is smoother than the floor.
    constexpr double kSearch = 60;
    const auto hit = look ? look({floor.x, floor.y, floor.z + kSearch}, {floor.x, floor.y, floor.z - kSearch}) : std::nullopt;
    if (hit) floor.z += kSearch - *hit * 2 * kSearch;
    result.push_back(floor);
  }
  if (!result.empty() || !to.reach || !look) return result;
  // The rooms of the trials have no mesh for walking: there the zone itself tells where the player stands.
  constexpr double kDeep = 400;
  const Point& middle = to.reach->middle;
  if (const auto hit = look(middle, {middle.x, middle.y, middle.z - kDeep})) result.push_back({middle.x, middle.y, middle.z - *hit * kDeep});
  return result;
}

}  // namespace sos::radar
