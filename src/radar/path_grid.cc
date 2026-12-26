#include "radar/path_grid.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <tuple>
#include <utility>

#include "radar/door_leaf.hh"

namespace sos::radar {
namespace {

using game::Point;

constexpr std::array<std::pair<int, int>, 8> kAround{{{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}}};
constexpr float kFar = std::numeric_limits<float>::max();

double length_to(std::size_t side) { return side % 2 == 0 ? PathGrid::kCell : PathGrid::kCell * 1.41421356; }
int square(double value) { return static_cast<int>(std::floor(value / PathGrid::kCell)); }
double middle(int square) { return (square + 0.5) * PathGrid::kCell; }
Point between(const Point& a, const Point& b, double share) { return {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share}; }

// A place of the polygon that is the nearest one to `at` on the plan, with its height.
struct Touch {
  double distance = std::numeric_limits<double>::max();
  double z = 0;
};
Touch touch(const NavMesh::Polygon& polygon, double x, double y) {
  Touch result;
  bool left = false;
  bool right = false;
  for (int i = 0; i < polygon.count; ++i) {
    const Point& a = polygon.corners[static_cast<std::size_t>(i)];
    const Point& b = polygon.corners[static_cast<std::size_t>((i + 1) % polygon.count)];
    const double along_x = b.x - a.x;
    const double along_y = b.y - a.y;
    const double turn = along_x * (y - a.y) - along_y * (x - a.x);
    left |= turn > 0;
    right |= turn < 0;
    const double whole = along_x * along_x + along_y * along_y;
    const double share = whole == 0 ? 0 : std::clamp(((x - a.x) * along_x + (y - a.y) * along_y) / whole, 0.0, 1.0);
    const Point near = between(a, b, share);
    if (const double distance = std::hypot(near.x - x, near.y - y); distance < result.distance) result = {distance, near.z};
  }
  if (left && right) return result;
  // Inside: the height on the triangle of the fan that holds the place.
  const Point& a = polygon.corners[0];
  for (int i = 1; i + 1 < polygon.count; ++i) {
    const Point& b = polygon.corners[static_cast<std::size_t>(i)];
    const Point& c = polygon.corners[static_cast<std::size_t>(i + 1)];
    const double turn = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (std::abs(turn) < 1e-6) continue;
    const double to_c = ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x)) / turn;
    const double to_b = ((x - a.x) * (c.y - a.y) - (y - a.y) * (c.x - a.x)) / turn;
    constexpr double kEdge = -1e-6;
    if (to_b >= kEdge && to_c >= kEdge && to_b + to_c <= 1 - kEdge) return {0, a.z + (b.z - a.z) * to_b + (c.z - a.z) * to_c};
  }
  return {0, result.z};
}

}  // namespace

PathGrid::PathGrid(const NavMesh& mesh) {
  lay(mesh);
  join();
  number_islands();
  measure();
  widen();
}

// Every square a polygon reaches into becomes a cell: this way narrow doorways are not lost between two middles.
void PathGrid::lay(const NavMesh& mesh) {
  constexpr double kReach = kCell * 0.71;  // half of the diagonal
  constexpr float kSameFloor = 45;
  constexpr std::size_t kMost = 1'500'000;
  std::vector<Cell> raw;
  for (const NavMesh::Polygon& polygon : mesh.polygons) {
    if (polygon.count < 3) continue;
    const std::span corners(polygon.corners.data(), static_cast<std::size_t>(polygon.count));
    const auto [low_x, high_x] = std::ranges::minmax(corners, {}, &Point::x);
    const auto [low_y, high_y] = std::ranges::minmax(corners, {}, &Point::y);
    for (int x = square(low_x.x - kReach); x <= square(high_x.x + kReach); ++x) {
      for (int y = square(low_y.y - kReach); y <= square(high_y.y + kReach); ++y) {
        const Touch near = touch(polygon, middle(x), middle(y));
        if (near.distance <= kReach && raw.size() < kMost) raw.push_back({.x = x, .y = y, .z = static_cast<float>(near.z)});
      }
    }
  }
  std::ranges::sort(raw, {}, [](const Cell& cell) { return std::tuple(cell.x, cell.y, cell.z); });
  for (std::size_t i = 0; i < raw.size();) {  // bound: every step takes at least one
    std::size_t end = i;
    float sum = 0;
    for (; end < raw.size() && raw[end].x == raw[i].x && raw[end].y == raw[i].y && raw[end].z - raw[i].z < kSameFloor; ++end) sum += raw[end].z;
    cells_.push_back({.x = raw[i].x, .y = raw[i].y, .z = sum / static_cast<float>(end - i)});
    i = end;
  }
}

int PathGrid::find(int x, int y, double z, double reach) const {
  const auto key = [](const Cell& cell) { return std::pair(cell.x, cell.y); };
  int best = kNone;
  double least = reach;
  for (auto at = std::ranges::lower_bound(cells_, std::pair(x, y), {}, key); at != cells_.end() && at->x == x && at->y == y; ++at) {
    if (const double away = std::abs(static_cast<double>(at->z) - z); away <= least) {
      least = away;
      best = static_cast<int>(at - cells_.begin());
    }
  }
  return best;
}

void PathGrid::join() {
  constexpr double kSteepest = 1.9;  // stairs, seen in single squares
  for (Cell& cell : cells_) {
    for (std::size_t side = 0; side < kSides; ++side) {
      cell.next[side] = find(cell.x + kAround[side].first, cell.y + kAround[side].second, static_cast<double>(cell.z), length_to(side) * kSteepest);
    }
  }
}

void PathGrid::number_islands() {
  int count = 0;
  std::vector<int> open;
  for (std::size_t start = 0; start < cells_.size(); ++start) {
    if (cells_[start].island != 0) continue;
    cells_[start].island = ++count;
    open.assign(1, static_cast<int>(start));
    while (!open.empty()) {  // bound: every cell gets its number once
      const Cell from = cell(open.back());
      open.pop_back();
      for (const int next : from.next) {
        if (next == kNone || cell(next).island != 0) continue;
        cells_[static_cast<std::size_t>(next)].island = count;
        open.push_back(next);
      }
    }
  }
}

// How far the edge of the floor is.
void PathGrid::measure() {
  using Entry = std::pair<float, int>;
  std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
  for (std::size_t i = 0; i < cells_.size(); ++i) {
    const bool on_edge = std::ranges::find(cells_[i].next, kNone) != cells_[i].next.end();
    cells_[i].edge = on_edge ? 0 : kFar;
    if (on_edge) open.push({0.0F, static_cast<int>(i)});
  }
  while (!open.empty()) {  // bound: a cell comes back only with a shorter distance
    const auto [edge, from] = open.top();
    open.pop();
    if (edge > cell(from).edge) continue;
    for (std::size_t side = 0; side < kSides; ++side) {
      const int next = cell(from).next[side];
      const float longer = edge + static_cast<float>(length_to(side));
      if (next == kNone || longer >= cell(next).edge) continue;
      cells_[static_cast<std::size_t>(next)].edge = longer;
      open.push({longer, next});
    }
  }
}

// How far it is from the middle of the passage the cell belongs to: the largest circle inside of the floor that covers it.
void PathGrid::widen() {
  struct Entry {
    float widest;
    int at;
    int middle;
    bool operator<(const Entry& other) const { return widest < other.widest; }
  };
  std::priority_queue<Entry> open;
  for (std::size_t i = 0; i < cells_.size(); ++i) open.push({cells_[i].edge, static_cast<int>(i), static_cast<int>(i)});
  while (!open.empty()) {  // bound: every cell is settled once and offers its neighbours once
    const Entry best = open.top();
    open.pop();
    Cell& at = cells_[static_cast<std::size_t>(best.at)];
    if (at.widest > 0) continue;
    at.widest = std::max(best.widest, 1.0F);
    const Cell& middle = cell(best.middle);
    for (const int next : at.next) {
      if (next == kNone || cell(next).widest > 0) continue;
      const double away = std::hypot(cell(next).x - middle.x, cell(next).y - middle.y) * kCell;
      if (away <= static_cast<double>(best.widest)) open.push({best.widest, next, best.middle});
    }
  }
}

Point PathGrid::at(int index) const { return {middle(cell(index).x), middle(cell(index).y), static_cast<double>(cell(index).z)}; }

int PathGrid::under(const Point& walker) const {
  constexpr int kRings = 12;
  constexpr double kReach = 190;  // the place of a person is in the middle of the body
  constexpr double kFeet = 90;
  int best = kNone;
  double least = std::numeric_limits<double>::max();
  const int x = square(walker.x);
  const int y = square(walker.y);
  for (int ring = 0; ring <= kRings && best == kNone; ++ring) {
    for (int dx = -ring; dx <= ring; ++dx) {
      for (int dy = -ring; dy <= ring; ++dy) {
        if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
        const int near = find(x + dx, y + dy, walker.z - kFeet, kReach);
        if (near == kNone) continue;
        const Point there = at(near);
        if (const double away = std::hypot(there.x - walker.x, there.y - walker.y); away < least) {
          least = away;
          best = near;
        }
      }
    }
  }
  return best;
}

std::vector<int> PathGrid::beside(const Point& thing, int rings) const {
  constexpr double kShelf = 85;  // a thing lies between the floor and the top of a shelf
  constexpr double kReach = 145;
  std::vector<int> result;
  const int x = square(thing.x);
  const int y = square(thing.y);
  for (int dx = -rings; dx <= rings; ++dx) {
    for (int dy = -rings; dy <= rings; ++dy) {
      if (const int near = find(x + dx, y + dy, thing.z - kShelf, kReach); near != kNone) result.push_back(near);
    }
  }
  return result;
}

std::vector<int> PathGrid::around(const Point& thing) const {
  constexpr int kRings = 13;
  constexpr std::size_t kDirections = 8;
  struct Found {
    double away = std::numeric_limits<double>::max();
    int cell = kNone;
  };
  std::array<Found, kDirections> best;
  for (const int near : beside(thing, kRings)) {
    const Point there = at(near);
    const double away = std::hypot(there.x - thing.x, there.y - thing.y);
    const double turn = (std::atan2(there.y - thing.y, there.x - thing.x) / (2 * 3.14159265358979) + 0.5) * kDirections;
    Found& found = best[static_cast<std::size_t>(turn) % kDirections];
    if (away < found.away) found = {away, near};
  }
  std::ranges::sort(best, {}, &Found::away);
  std::vector<int> result;
  for (const Found& found : best) {
    if (found.cell != kNone) result.push_back(found.cell);
  }
  return result;
}

int PathGrid::nearest(int from, const Point& to) const {
  int best = from;
  double least = std::numeric_limits<double>::max();
  for (std::size_t i = 0; i < cells_.size(); ++i) {
    if (cells_[i].island != cell(from).island) continue;
    const Point there = at(static_cast<int>(i));
    const double away = std::hypot(there.x - to.x, there.y - to.y, 2 * (there.z - to.z));
    if (away < least) {
      least = away;
      best = static_cast<int>(i);
    }
  }
  return best;
}

int PathGrid::follow(int from, const Point& to) const {
  const Cell& start = cell(from);
  const int dx = square(to.x) - start.x;
  const int dy = square(to.y) - start.y;
  if (dx == 0 && dy == 0) return from;
  for (std::size_t side = 0; side < kSides; ++side) {
    if (kAround[side] == std::pair(dx, dy)) return start.next[side];
  }
  return find(square(to.x), square(to.y), static_cast<double>(start.z), 3 * kCell);
}

double PathGrid::height(int index, const Point& to, std::span<const float> exact) const {
  double sum = 0;
  double weights = 0;
  const auto add = [&](int near, bool known_only) {
    const Cell& at = cell(near);
    const float real = exact.empty() ? std::numeric_limits<float>::quiet_NaN() : exact[static_cast<std::size_t>(near)];
    if (known_only && std::isnan(real)) return;
    const double away = std::hypot(middle(at.x) - to.x, middle(at.y) - to.y) / kCell;
    const double weight = std::max(1.6 - away, 0.02);
    sum += weight * static_cast<double>(std::isnan(real) ? at.z : real);
    weights += weight;
  };
  for (const bool known_only : {true, false}) {  // the real heights alone, or all of them when there are none
    if (weights > 0) break;
    add(index, known_only);
    for (const int next : cell(index).next) {
      if (next != kNone) add(next, known_only);
    }
  }
  return sum / weights;
}

PathField::PathField(const PathGrid& grid, int goal, std::span<const game::Door> doors) : next_(grid.size(), PathGrid::kNone), locked_(grid.size()), goal_(goal) {
  constexpr double kPull = 4;         // how much a step at the wall costs more than one in the middle
  constexpr float kWide = 200;        // farther from the walls it is all the same
  constexpr float kLock = 30'000;     // a locked door is worth a detour of this length
  constexpr float kNever = 1'000'000;  // a door that nothing opens is worth any detour
  std::vector<float> toll(grid.size());
  for (const game::Door& door : doors) {
    if (door.lock == game::Lock::kNone) continue;
    constexpr double kSpare = 45;
    constexpr double kThick = 24;
    constexpr double kStorey = 150;
    const auto [from, to] = threshold_of(door, kSpare);
    const double wide = std::hypot(to.x - from.x, to.y - from.y);
    if (wide == 0) continue;
    const double x = (to.x - from.x) / wide;
    const double y = (to.y - from.y) / wide;
    for (int along = 0; along <= square(wide) + 1; ++along) {
      for (int across = -2; across <= 2; ++across) {
        const double a = along * PathGrid::kCell;
        const double b = across * kThick / 2;
        const int cell = grid.find(square(from.x + x * a - y * b), square(from.y + y * a + x * b), from.z, kStorey);
        if (cell == PathGrid::kNone) continue;
        locked_[static_cast<std::size_t>(cell)] = true;
        float& price = toll[static_cast<std::size_t>(cell)];
        price = std::max(price, door.lock == game::Lock::kBroken ? kNever : kLock);
      }
    }
  }
  if (goal == PathGrid::kNone) return;
  std::vector<float> cost(grid.size(), kFar);
  using Entry = std::pair<float, int>;
  std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
  cost[static_cast<std::size_t>(goal)] = 0;
  open.push({0.0F, goal});
  while (!open.empty()) {  // bound: a cell comes back only with a shorter way
    const auto [so_far, from] = open.top();
    open.pop();
    if (so_far > cost[static_cast<std::size_t>(from)]) continue;
    const PathGrid::Cell& cell = grid.cell(from);
    const float aside = 1 - std::min(cell.edge, kWide) / std::min(std::max(cell.widest, cell.edge), kWide);
    const double price = 1 + kPull * static_cast<double>(aside * aside);
    for (std::size_t side = 0; side < PathGrid::kSides; ++side) {
      const int next = cell.next[side];
      if (next == PathGrid::kNone) continue;
      const auto index = static_cast<std::size_t>(next);
      const float longer = so_far + static_cast<float>(length_to(side) * price) + toll[index];
      if (longer >= cost[index]) continue;
      cost[index] = longer;
      next_[index] = from;
      open.push({longer, next});
    }
  }
}

PathField::Path PathField::from(const PathGrid& grid, int start, double step, std::span<const float> exact) const {
  constexpr std::size_t kMost = 4000;
  constexpr int kRounds = 200;
  constexpr double kKeep = 0.6;    // of the distance to the wall: the corners are rounded and the line does not follow every niche
  constexpr double kEnough = 60;  // units to the wall
  struct Bead {
    Point at;
    int cell;
    double least;  // the clearance it has to keep
  };
  Path path;
  if (start == PathGrid::kNone || goal_ == PathGrid::kNone) return path;
  std::vector<Bead> beads;
  for (int cell = start; cell != PathGrid::kNone && beads.size() < kMost; cell = next_[static_cast<std::size_t>(cell)]) {
    beads.push_back({grid.at(cell), cell, std::min(grid.clearance(cell) * kKeep, kEnough)});
    path.open &= !locked_[static_cast<std::size_t>(cell)];
    if (cell == goal_) break;
  }
  if (beads.back().cell != goal_) return {};
  // The way goes along eight directions only. It is pulled straight like a thread, but not out of the middle.
  for (int round = 0; round < kRounds; ++round) {
    for (std::size_t i = 1; i + 1 < beads.size(); ++i) {
      const Point wanted = between(beads[i].at, between(beads[i - 1].at, beads[i + 1].at, 0.5), 0.7);
      const int cell = grid.follow(beads[i].cell, wanted);
      if (cell == PathGrid::kNone || grid.clearance(cell) < beads[i].least) continue;
      beads[i].at = wanted;
      beads[i].cell = cell;
    }
  }
  for (Bead& bead : beads) {
    bead.at.z = grid.height(bead.cell, bead.at, exact);
    path.cells.push_back(bead.cell);
  }

  path.points.push_back(beads.front().at);
  double left = step;
  for (std::size_t i = 1; i < beads.size(); ++i) {
    const Point& a = beads[i - 1].at;
    const Point& b = beads[i].at;
    const double length = std::hypot(b.x - a.x, b.y - a.y);
    double done = 0;
    while (length - done >= left && path.points.size() < kMost) {
      done += left;
      path.points.push_back(between(a, b, done / length));
      left = step;
    }
    left -= length - done;
  }
  path.points.push_back(beads.back().at);
  return path;
}

bool PathField::is_open_from(int start) const {
  int cell = start;
  for (std::size_t i = 0; i < next_.size() && cell != PathGrid::kNone; ++i) {
    if (locked_[static_cast<std::size_t>(cell)]) return false;
    if (cell == goal_) return true;
    cell = next_[static_cast<std::size_t>(cell)];
  }
  return false;
}

}  // namespace sos::radar
