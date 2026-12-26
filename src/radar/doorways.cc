#include "radar/doorways.hh"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>

#include "radar/door_leaf.hh"

namespace sos::radar {
namespace {

using game::Point;

double cross(const Point& a, const Point& b, const Point& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

// A shut door as a line on the floor.
struct Leaf {
  Threshold line;
  game::Lock lock = game::Lock::kNone;
  std::uint64_t id = 0;
};

bool crosses(const Leaf& leaf, const Point& a, const Point& b) {
  constexpr double kStorey = 150;
  if (std::abs((a.z + b.z) / 2 - leaf.line.from.z) > kStorey) return false;
  const auto& [from, to] = leaf.line;
  return cross(from, to, a) * cross(from, to, b) < 0 && cross(a, b, from) * cross(a, b, to) < 0;
}

// Flat distance to the polygon, 0 inside of it.
double distance_to(const NavMesh::Polygon& polygon, const Point& at) {
  bool left = false;
  bool right = false;
  double least = std::numeric_limits<double>::max();
  for (int i = 0; i < polygon.count; ++i) {
    const Point& a = polygon.corners[static_cast<std::size_t>(i)];
    const Point& b = polygon.corners[static_cast<std::size_t>((i + 1) % polygon.count)];
    (cross(a, b, at) >= 0 ? left : right) = true;
    const double x = b.x - a.x;
    const double y = b.y - a.y;
    const double square = x * x + y * y;
    const double share = square == 0 ? 0 : std::clamp(((at.x - a.x) * x + (at.y - a.y) * y) / square, 0.0, 1.0);
    least = std::min(least, std::hypot(a.x + x * share - at.x, a.y + y * share - at.y));
  }
  return left && right ? least : 0;
}

}  // namespace

Doorways::Doorways(const NavMesh& mesh) : polygons_(mesh.polygons), main_(mesh.polygons.size()), gates_of_(mesh.polygons.size()) {
  for (const NavMesh::Passage& passage : mesh.passages) {
    const NavMesh::Polygon& polygon = polygons_[static_cast<std::size_t>(passage.polygon)];
    const Point& a = polygon.corners[static_cast<std::size_t>(passage.edge)];
    const Point& b = polygon.corners[static_cast<std::size_t>((passage.edge + 1) % polygon.count)];
    const double share = (passage.from + passage.to) / 2;
    gates_of_[static_cast<std::size_t>(passage.polygon)].push_back(static_cast<int>(gates_.size()));
    gates_.push_back({{a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share}, passage.polygon, passage.target});
  }
  std::vector<int> largest;
  std::vector<bool> seen(polygons_.size());
  for (std::size_t start = 0; start < polygons_.size(); ++start) {
    if (seen[start]) continue;
    std::vector<int> piece{static_cast<int>(start)};
    seen[start] = true;
    for (std::size_t i = 0; i < piece.size(); ++i) {  // bound: every polygon is added once
      for (const int gate : gates_of_[static_cast<std::size_t>(piece[i])]) {
        const int next = gates_[static_cast<std::size_t>(gate)].to;
        if (seen[static_cast<std::size_t>(next)]) continue;
        seen[static_cast<std::size_t>(next)] = true;
        piece.push_back(next);
      }
    }
    if (piece.size() > largest.size()) largest = std::move(piece);
  }
  for (const int polygon : largest) main_[static_cast<std::size_t>(polygon)] = true;
}

int Doorways::polygon_at(const Point& at) const {
  constexpr double kFar = 260;    // from a shelf by the wall to the floor in front of it
  constexpr double kAbove = 230;  // from the floor to the top of a shelf
  constexpr double kBelow = 60;
  int best = -1;
  double least = kFar;
  for (std::size_t i = 0; i < polygons_.size(); ++i) {
    const NavMesh::Polygon& polygon = polygons_[i];
    if (!main_[i] || polygon.count == 0 || at.z - polygon.corners[0].z > kAbove || polygon.corners[0].z - at.z > kBelow) continue;
    if (const double distance = distance_to(polygon, at); distance < least) {
      least = distance;
      best = static_cast<int>(i);
    }
  }
  return best;
}

std::vector<game::Barrier> Doorways::find(const Point& from, std::span<const game::Door> doors, std::span<const game::Object> goals) const {
  constexpr double kSpare = 45;  // a passage may go through the very edge of the frame
  std::vector<Leaf> leaves;
  for (const game::Door& door : doors) {
    if (door.lock != game::Lock::kNone) leaves.push_back({threshold_of(door, kSpare), door.lock, door.id});
  }
  const int start = polygon_at(from);
  if (leaves.empty() || start < 0) return {};

  // The state of the search is the gate one has just walked through; the last one stands for the player.
  const auto none = gates_.size();
  constexpr int kUnknown = std::numeric_limits<int>::max();
  std::vector<int> locks(gates_.size() + 1, kUnknown);
  std::vector<std::size_t> before(gates_.size() + 1, none);
  std::vector<int> door_before(gates_.size() + 1, -1);  // the locked door between this gate and the one before
  const auto door_between = [&](const Point& a, const Point& b) {
    const auto found = std::ranges::find_if(leaves, [&](const Leaf& leaf) { return crosses(leaf, a, b); });
    return found == leaves.end() ? -1 : static_cast<int>(found - leaves.begin());
  };
  const auto place_of = [&](std::size_t gate) -> const Point& { return gate == none ? from : gates_[gate].middle; };
  const auto polygon_of = [&](std::size_t gate) { return gate == none ? start : gates_[gate].to; };
  std::deque<std::size_t> open{none};
  locks[none] = 0;
  while (!open.empty()) {  // bound: a gate comes back only with fewer doors on the way to it
    const std::size_t at = open.front();
    open.pop_front();
    for (const int next : gates_of_[static_cast<std::size_t>(polygon_of(at))]) {
      const auto gate = static_cast<std::size_t>(next);
      const int door = door_between(place_of(at), gates_[gate].middle);
      if (door >= 0 && leaves[static_cast<std::size_t>(door)].lock == game::Lock::kBroken) continue;  // as good as a wall
      const int count = locks[at] + (door < 0 ? 0 : 1);
      if (count >= locks[gate]) continue;
      locks[gate] = count;
      before[gate] = at;
      door_before[gate] = door;
      if (door < 0) {
        open.push_front(gate);
      } else {
        open.push_back(gate);
      }
    }
  }

  // The best way into each polygon.
  std::vector<std::size_t> entry(polygons_.size(), none);
  for (std::size_t gate = 0; gate < gates_.size(); ++gate) {
    std::size_t& best = entry[static_cast<std::size_t>(gates_[gate].to)];
    if (locks[gate] != kUnknown && (best == none || locks[gate] < locks[best])) best = gate;
  }
  std::vector<game::Barrier> result;
  for (const game::Object& goal : goals) {
    const int polygon = polygon_at(goal.at);
    if (polygon < 0 || polygon == start) continue;
    std::vector<std::uint64_t> on_way;
    std::size_t gate = entry[static_cast<std::size_t>(polygon)];
    if (gate == none) continue;
    if (const int door = door_between(gates_[gate].middle, goal.at); door >= 0) on_way.push_back(leaves[static_cast<std::size_t>(door)].id);
    for (std::size_t steps = 0; gate != none && steps < gates_.size(); ++steps) {
      if (door_before[gate] >= 0) on_way.push_back(leaves[static_cast<std::size_t>(door_before[gate])].id);
      gate = before[gate];
    }
    for (std::size_t i = on_way.size(); i > 0; --i) {
      if (on_way[i - 1] != goal.id) result.push_back({goal.id, on_way[i - 1]});  // a door is not in its own way
    }
  }
  return result;
}

}  // namespace sos::radar
