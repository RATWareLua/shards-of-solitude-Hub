#include "radar/doorway_fit.hh"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace sos::radar {
namespace {

using game::Point;
using Loop = std::vector<Point>;

constexpr double kStraight = 1;  // units a side may lean

// A side of an outline that goes through the line of a door.
struct Jamb {
  std::size_t loop = 0;
  std::size_t side = 0;
  double u = 0;
  double low = 0;  // from where to where it goes, across the door
  double high = 0;
};

struct Jambs {
  std::optional<Jamb> before;  // the nearest ones to the middle of the door
  std::optional<Jamb> after;
  bool passable = false;  // the middle of the door is in a room
};

Jambs jambs_of(const std::vector<Loop>& loops, const DoorAxis& door) {
  Jambs result;
  for (std::size_t loop = 0; loop < loops.size(); ++loop) {
    const std::size_t count = loops[loop].size();
    for (std::size_t i = 0; i < count; ++i) {
      const Point& a = loops[loop][i];
      const Point& b = loops[loop][(i + 1) % count];
      const double from = door.v(a);
      const double to = door.v(b);
      if ((from < 0) == (to < 0)) continue;
      const double u = door.u(a) + (door.u(b) - door.u(a)) * from / (from - to);
      const Jamb jamb{loop, i, u, std::min(from, to), std::max(from, to)};
      if (u < door.wide / 2) {
        result.passable = !result.passable;
        if (!result.before || u > result.before->u) result.before = jamb;
      } else if (!result.after || u < result.after->u) {
        result.after = jamb;
      }
    }
  }
  return result;
}

// Leaves out the points that lie on the line of their neighbours, also where the line goes back, and the second of two at one place.
void simplify(Loop& loop) {
  constexpr double kSamePlace = 0.5;
  for (std::size_t i = 0; i < loop.size() && loop.size() > 3;) {  // bound: every step goes on or takes a point away
    const Point& a = loop[(i + loop.size() - 1) % loop.size()];
    const Point& b = loop[i];
    const Point& c = loop[(i + 1) % loop.size()];
    const double before = std::hypot(b.x - a.x, b.y - a.y);
    const double after = std::hypot(c.x - b.x, c.y - b.y);
    const double off = std::abs((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x));
    if (before > kSamePlace && after > kSamePlace && off > 0.01 * before * after) {
      ++i;
      continue;
    }
    loop.erase(loop.begin() + static_cast<std::ptrdiff_t>(i));
    i = i == 0 ? 0 : i - 1;
  }
}

// Moves the end of a wall to `edge` of the door. Where the wall is the long side of a room it gets a jutting piece, as deep as the
// wall on the other side of the door.
void move_jamb(Loop& loop, const Jamb& jamb, const std::optional<Jamb>& opposite, const DoorAxis& door, double edge) {
  constexpr double kFarthest = 135;
  constexpr double kDeepest = 135;  // of the wall around a door
  const std::size_t next = (jamb.side + 1) % loop.size();
  const Point a = loop[jamb.side];
  const Point b = loop[next];
  const double gap = std::abs(jamb.u - edge);
  if (gap < 0.5 || gap > kFarthest || std::abs(door.u(a) - door.u(b)) > kStraight) return;
  const auto end_at = [&](double v) {
    if (std::abs(v) <= kDeepest) return v;
    const double other = !opposite ? v : v < 0 ? opposite->low : opposite->high;
    return std::abs(other) <= kDeepest ? other : std::copysign(kWallThick / 2, v);
  };
  const double from = end_at(door.v(a));
  const double to = end_at(door.v(b));
  const Loop moved{door.at(jamb.u, from), door.at(edge, from), door.at(edge, to), door.at(jamb.u, to)};
  loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(jamb.side + 1), moved.begin(), moved.end());
  simplify(loop);
}

// The part of every wall right by the door that the leaf takes.
void cut_leaf(Loop& loop, const DoorAxis& door, std::vector<Line>& leaves) {
  constexpr double kBeside = 60;
  constexpr double kLeast = 0.6;  // of the leaf has to lie on the wall
  for (std::size_t i = 0; i < loop.size(); ++i) {
    const Point a = loop[i];
    const Point b = loop[(i + 1) % loop.size()];
    const double v = door.v(a);
    if (std::abs(door.v(b) - v) > kStraight || std::abs(v) > kBeside) continue;
    const auto [low, high] = std::minmax({door.u(a), door.u(b)});
    const double from = std::max(low, 0.0);
    const double to = std::min(high, door.wide);
    if (to - from < kLeast * door.wide) continue;
    Line leaf{door.at(from, v), door.at(to, v)};
    if (door.u(b) < door.u(a)) std::swap(leaf.from, leaf.to);
    leaves.push_back(leaf);
    const auto apart = [](const Point& p, const Point& q) { return std::hypot(p.x - q.x, p.y - q.y) > kStraight; };
    if (apart(leaf.to, b)) loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(i + 1), leaf.to);
    if (apart(leaf.from, a)) loop.insert(loop.begin() + static_cast<std::ptrdiff_t>(i + 1), leaf.from);
    i += 2;  // the new sides need no second look
  }
}

}  // namespace

DoorAxis::DoorAxis(const Line& door) : hinge(door.from) {
  constexpr double kAskew = 0.27;  // 15 degrees
  const double along_x = door.to.x - door.from.x;
  const double along_y = door.to.y - door.from.y;
  if (std::min(std::abs(along_x), std::abs(along_y)) > kAskew * std::max(std::abs(along_x), std::abs(along_y))) return;
  const bool is_x = std::abs(along_x) > std::abs(along_y);
  wide = std::abs(is_x ? along_x : along_y);
  (is_x ? x : y) = std::copysign(1.0, is_x ? along_x : along_y);
}

std::vector<Line> fit_walls_to_doors(std::vector<Loop>& loops, std::span<const Line> doors) {
  std::vector<DoorAxis> closed;
  for (const Line& line : doors) {
    const DoorAxis door(line);
    if (door.wide == 0) continue;
    const Jambs jambs = jambs_of(loops, door);
    if (!jambs.passable) {
      closed.push_back(door);
      continue;
    }
    if (jambs.before) move_jamb(loops[jambs.before->loop], *jambs.before, jambs.after, door, 0);
    const Jambs now = jambs_of(loops, door);  // the sides have other numbers after that
    if (now.after) move_jamb(loops[now.after->loop], *now.after, jambs.before, door, door.wide);
  }
  std::vector<Line> leaves;
  for (const DoorAxis& door : closed) {
    for (Loop& loop : loops) cut_leaf(loop, door, leaves);
  }
  return leaves;
}

}  // namespace sos::radar
