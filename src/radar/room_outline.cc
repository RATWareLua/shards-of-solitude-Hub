#include "radar/room_outline.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <optional>
#include <utility>

#include "radar/doorway_fit.hh"

namespace sos::radar {
namespace {

using game::Point;

constexpr double kGrain = 10;  // units in a square of the raster
constexpr double kBody = 40;   // the walkable floor ends this far from a wall
constexpr double kSquareMeter = 10000;

double distance_to_line(const Point& at, const Line& line) {
  const double x = line.to.x - line.from.x;
  const double y = line.to.y - line.from.y;
  const double square = x * x + y * y;
  const double share = square == 0 ? 0 : std::clamp(((at.x - line.from.x) * x + (at.y - line.from.y) * y) / square, 0.0, 1.0);
  return std::hypot(line.from.x + x * share - at.x, line.from.y + y * share - at.y);
}

bool inside(const Piece& piece, const Point& at, double grown) {
  const double x = at.x - piece.middle.x;
  const double y = at.y - piece.middle.y;
  return std::abs(x * piece.x + y * piece.y) <= piece.length / 2 + grown && std::abs(y * piece.x - x * piece.y) <= piece.width / 2 + grown;
}

// The storey in small squares, each of them is a part of something or is not.
class Raster {
 public:
  using Mask = std::vector<std::uint8_t>;

  explicit Raster(const Area& area)
      : left_(area.min_y - kMargin), top_(area.min_x - kMargin), columns_(count_of(area.width())), rows_(count_of(area.height())) {}

  [[nodiscard]] int columns() const { return columns_; }
  [[nodiscard]] int rows() const { return rows_; }
  [[nodiscard]] std::size_t size() const { return static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_); }
  [[nodiscard]] std::size_t index(int row, int column) const { return static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_) + static_cast<std::size_t>(column); }
  [[nodiscard]] Point middle(int row, int column) const { return {top_ + (row + 0.5) * kGrain, left_ + (column + 0.5) * kGrain, 0}; }
  [[nodiscard]] Point middle(std::size_t index) const { return middle(static_cast<int>(index / static_cast<std::size_t>(columns_)), static_cast<int>(index % static_cast<std::size_t>(columns_))); }
  [[nodiscard]] bool has(const Mask& mask, const Point& at) const {
    const double row = std::floor((at.x - top_) / kGrain);
    const double column = std::floor((at.y - left_) / kGrain);
    return row >= 0 && column >= 0 && row < rows_ && column < columns_ && mask[index(static_cast<int>(row), static_cast<int>(column))] != 0;
  }
  // Where four squares meet.
  [[nodiscard]] Point corner(int row, int column) const { return {top_ + row * kGrain, left_ + column * kGrain, 0}; }

  template <typename Is>
  [[nodiscard]] Mask mask(Is&& is) const {
    Mask result(size());
    for (int row = 0; row < rows_; ++row) {
      for (int column = 0; column < columns_; ++column) result[index(row, column)] = is(middle(row, column)) ? 1 : 0;
    }
    return result;
  }
  void add(Mask& mask, const Piece& piece, double grown) const {
    const double reach = std::hypot(piece.length, piece.width) / 2 + grown;
    const int first_row = std::max(static_cast<int>((piece.middle.x - reach - top_) / kGrain), 0);
    const int last_row = std::min(static_cast<int>((piece.middle.x + reach - top_) / kGrain), rows_ - 1);
    const int first = std::max(static_cast<int>((piece.middle.y - reach - left_) / kGrain), 0);
    const int last = std::min(static_cast<int>((piece.middle.y + reach - left_) / kGrain), columns_ - 1);
    for (int row = first_row; row <= last_row; ++row) {
      for (int column = first; column <= last; ++column) {
        if (inside(piece, middle(row, column), grown)) mask[index(row, column)] = 1;
      }
    }
  }
  [[nodiscard]] Mask grown(const Mask& mask, double by) const { return within(mask, 1, by); }
  [[nodiscard]] Mask shrunk(const Mask& mask, double by) const {
    Mask result = within(mask, 0, by);
    for (std::uint8_t& cell : result) cell = cell == 0 ? 1 : 0;
    return result;
  }

  // The squares that are joined with each other side by side, `value` only.
  struct Region {
    std::vector<std::size_t> cells;
    bool at_edge = false;
  };
  [[nodiscard]] std::vector<Region> regions(const Mask& mask, std::uint8_t value) const {
    std::vector<Region> result;
    std::vector<bool> seen(size());
    for (std::size_t start = 0; start < size(); ++start) {
      if (seen[start] || mask[start] != value) continue;
      Region region{{start}};
      seen[start] = true;
      for (std::size_t next = 0; next < region.cells.size(); ++next) {  // bound: every square is added once
        const auto row = static_cast<int>(region.cells[next] / static_cast<std::size_t>(columns_));
        const auto column = static_cast<int>(region.cells[next] % static_cast<std::size_t>(columns_));
        region.at_edge |= row == 0 || column == 0 || row == rows_ - 1 || column == columns_ - 1;
        for (const auto& [down, right] : kSides) {
          if (row + down < 0 || column + right < 0 || row + down >= rows_ || column + right >= columns_) continue;
          const std::size_t beside = index(row + down, column + right);
          if (seen[beside] || mask[beside] != value) continue;
          seen[beside] = true;
          region.cells.push_back(beside);
        }
      }
      result.push_back(std::move(region));
    }
    return result;
  }

  static constexpr std::array<std::pair<int, int>, 4> kSides{{{0, 1}, {1, 0}, {0, -1}, {-1, 0}}};

 private:
  static constexpr double kMargin = 80;
  static int count_of(double size) {
    constexpr int kMost = 6000;
    return std::clamp(static_cast<int>((size + 2 * kMargin) / kGrain) + 1, 1, kMost);
  }
  [[nodiscard]] Mask within(const Mask& mask, std::uint8_t value, double by) const {
    constexpr float kFar = 1e6F;
    std::vector<float> away(size());
    std::ranges::transform(mask, away.begin(), [&](std::uint8_t cell) { return cell == value ? 0.0F : kFar; });
    spread_distance(away, columns_, rows_);
    const auto reach = static_cast<float>(by / kGrain);
    Mask result(size());
    std::ranges::transform(away, result.begin(), [&](float cell) { return cell <= reach ? std::uint8_t{1} : std::uint8_t{0}; });
    return result;
  }

  double left_;
  double top_;
  int columns_;  // along Y
  int rows_;     // along X
};

// Which squares belong to rooms, with everything that stands in them.
Raster::Mask rooms_of(const Raster& raster, const RoomParts& parts, const Raster::Mask& solid) {
  constexpr double kNiche = 45;     // half of the width of a gap that is no place to go to
  constexpr double kSliver = 20;
  constexpr double kBesideThing = 60;
  constexpr double kBesideWall = 70;
  const auto total = raster.size();
  Raster::Mask room = raster.mask([&](const Point& at) { return parts.floor.distance(at) <= kBody; });
  Raster::Mask things(total);
  for (const Piece& thing : parts.things) raster.add(things, thing, 0);
  Raster::Mask one_piece(total);  // rooms in one piece have walls that nobody knows of: there nothing is joined
  for (const Piece& whole : parts.whole_rooms) raster.add(one_piece, whole, 0);
  for (std::size_t i = 0; i < total; ++i) room[i] = (room[i] != 0 || things[i] != 0) && solid[i] == 0 ? 1 : 0;
  const Raster::Mask closed = raster.shrunk(raster.grown(room, kNiche), kNiche);
  const Raster::Mask beside = raster.grown(things, kBesideThing);
  for (std::size_t i = 0; i < total; ++i) {
    if (closed[i] != 0 && solid[i] == 0 && (one_piece[i] == 0 || beside[i] != 0)) room[i] = 1;
  }
  // Between the floor and a wall stands something: the room goes on up to the wall. Behind the wall it does not.
  Raster::Mask both(total);
  for (std::size_t i = 0; i < total; ++i) both[i] = room[i] != 0 || solid[i] != 0 ? 1 : 0;
  Raster::Mask gaps = raster.shrunk(raster.grown(both, kBesideWall), kBesideWall);
  for (std::size_t i = 0; i < total; ++i) gaps[i] = gaps[i] != 0 && solid[i] == 0 ? 1 : 0;
  for (const Raster::Region& region : raster.regions(gaps, 1)) {
    if (std::ranges::none_of(region.cells, [&](std::size_t cell) { return room[cell] != 0; })) continue;
    for (const std::size_t cell : region.cells) room[cell] = 1;
  }
  const Raster::Mask opened = raster.grown(raster.shrunk(room, kSliver), kSliver);
  for (std::size_t i = 0; i < total; ++i) room[i] = room[i] != 0 && opened[i] != 0 ? 1 : 0;
  // What nobody can get to is no room.
  for (const Raster::Region& region : raster.regions(room, 1)) {
    if (std::ranges::any_of(region.cells, [&](std::size_t cell) { return parts.floor.has(raster.middle(cell)); })) continue;
    for (const std::size_t cell : region.cells) room[cell] = 0;
  }
  return room;
}

// A hole in the floor of a room is a machine or a heap that is not among the pieces, if there are no walls around it and no
// deeper floor under it.
void fill_holes(const Raster& raster, const RoomParts& parts, const Raster::Mask& solid, Raster::Mask& room) {
  constexpr double kLargest = 45 * kSquareMeter;
  constexpr double kWalled = 0.3;  // the share of its edge
  constexpr double kDeep = 0.25;   // the share of its area
  const Raster::Mask near_solid = raster.grown(solid, 2 * kGrain);
  for (const Raster::Region& hole : raster.regions(room, 0)) {
    const auto size = static_cast<double>(hole.cells.size());
    if (hole.at_edge || size * kGrain * kGrain > kLargest) continue;
    int edge = 0;
    int walled = 0;
    int deep = 0;
    for (const std::size_t cell : hole.cells) {
      const Point at = raster.middle(cell);
      deep += std::ranges::any_of(parts.below, [&](const FloorGrid* floor) { return floor->distance(at) <= kBody; }) ? 1 : 0;
      const auto columns = static_cast<std::size_t>(raster.columns());
      if (room[cell - 1] == 0 && room[cell + 1] == 0 && room[cell - columns] == 0 && room[cell + columns] == 0) continue;
      ++edge;
      walled += near_solid[cell];
    }
    if (walled > kWalled * edge || deep > kDeep * size) continue;
    for (const std::size_t cell : hole.cells) room[cell] = 1;
  }
}

// A door hangs in a wall. Where nothing is known of that wall the floor has only a narrow gap there, and the two rooms became one.
// The wall goes from the door as far as it parts two floors or is known: along a heap there is a floor on one side only.
void add_walls_of_doors(const Raster& raster, const RoomParts& parts, Raster::Mask& room) {
  constexpr double kStep = kGrain / 2;
  constexpr double kLongest = 5000;
  constexpr double kFarFloor = 230;
  constexpr double kBarrels = 250;  // things by the wall hide the floor for so long
  constexpr double kLost = 130;  // a smaller piece is put right after the outline is made
  Raster::Mask wall(raster.size());
  for (const Line& line : parts.doors) {
    const DoorAxis door(line);
    if (door.wide == 0 || !raster.has(room, door.at(door.wide / 2, 0))) continue;
    for (const double way : {-1.0, 1.0}) {
      const double start = way < 0 ? 0 : door.wide;
      const auto beyond = [&](double reach) { return door.at(start + way * reach, 0); };
      const auto has_floor = [&](double reach, double side) {
        for (double away = kStep; away < kFarFloor; away += kGrain) {
          if (parts.floor.has(door.at(start + way * reach, side * away))) return true;
        }
        return false;
      };
      const auto is_known = [&](const Point& at) {
        const auto stands = [&](const Piece& piece) { return distance_to_line(at, {piece.at(-1, 0), piece.at(1, 0)}) < kWallThick; };
        return std::ranges::any_of(parts.walls, stands) || std::ranges::any_of(parts.windows, stands);
      };
      double reach = 0;
      double next = 0;
      for (; next < kLongest && next - reach < kBarrels && raster.has(room, beyond(next)) && !parts.floor.has(beyond(next)); next += kStep) {
        if ((has_floor(next, -1) && has_floor(next, 1)) || is_known(beyond(next))) reach = next;
      }
      if (parts.floor.has(beyond(next))) {
        reach = std::min(reach, next - kBody);
      } else if (!raster.has(room, beyond(next))) {
        reach = next + kGrain;  // it meets another wall
      }
      if (reach < kLost) continue;
      const Piece missing{.kind = PieceKind::kWall, .middle = beyond(reach / 2), .x = door.x, .y = door.y, .length = reach, .width = kWallThick};
      raster.add(wall, missing, 0);
    }
  }
  for (std::size_t i = 0; i < room.size(); ++i) {
    if (wall[i] != 0) room[i] = 0;
  }
}

// The edges of the rooms along the squares. The room is always on the same side of the line.
std::vector<std::vector<Point>> trace(const Raster& raster, const Raster::Mask& room) {
  const int width = raster.columns() + 1;
  const auto corner_index = [&](int row, int column) { return static_cast<std::size_t>(row) * static_cast<std::size_t>(width) + static_cast<std::size_t>(column); };
  const auto is_room = [&](int row, int column) {
    return row >= 0 && column >= 0 && row < raster.rows() && column < raster.columns() && room[raster.index(row, column)] != 0;
  };
  // By corner: in which directions an edge starts there, one bit for each of kSides.
  std::vector<std::uint8_t> starts(corner_index(raster.rows(), raster.columns()) + 1);
  for (int row = 0; row < raster.rows(); ++row) {
    for (int column = 0; column < raster.columns(); ++column) {
      if (!is_room(row, column)) continue;
      if (!is_room(row - 1, column)) starts[corner_index(row, column)] |= 1;           // to the right
      if (!is_room(row, column + 1)) starts[corner_index(row, column + 1)] |= 2;       // down
      if (!is_room(row + 1, column)) starts[corner_index(row + 1, column + 1)] |= 4;   // to the left
      if (!is_room(row, column - 1)) starts[corner_index(row + 1, column)] |= 8;       // up
    }
  }
  std::vector<std::vector<Point>> result;
  for (std::size_t first = 0; first < starts.size(); ++first) {
    while (starts[first] != 0) {  // bound: every round takes at least one edge
      std::vector<Point> loop;
      int row = static_cast<int>(first / static_cast<std::size_t>(width));
      int column = static_cast<int>(first % static_cast<std::size_t>(width));
      int way = 0;
      while ((starts[first] >> way & 1) == 0) ++way;  // bound: one of the four bits is set
      int before = -1;
      for (std::size_t at = first; starts[at] != 0;) {  // bound: every step takes an edge
        // Where two rooms touch with their corners each line stays with its own room.
        for (const int turn : {1, 0, 3}) {
          if (before < 0) break;
          if ((starts[at] >> ((before + turn) % 4) & 1) == 0) continue;
          way = (before + turn) % 4;
          break;
        }
        if ((starts[at] >> way & 1) == 0) break;
        starts[at] = static_cast<std::uint8_t>(starts[at] & ~(1 << way));
        if (way != before) loop.push_back(raster.corner(row, column));
        before = way;
        row += Raster::kSides[static_cast<std::size_t>(way)].first;
        column += Raster::kSides[static_cast<std::size_t>(way)].second;
        at = corner_index(row, column);
      }
      if (loop.size() >= 4) result.push_back(std::move(loop));
    }
  }
  return result;
}

// Which points of a closed line matter (Douglas-Peucker).
std::vector<std::size_t> corners_that_matter(const std::vector<Point>& loop) {
  constexpr double kRough = 17;
  const std::size_t count = loop.size();
  std::size_t far = 0;
  for (std::size_t i = 1; i < count; ++i) {
    if (std::hypot(loop[i].x - loop[0].x, loop[i].y - loop[0].y) > std::hypot(loop[far].x - loop[0].x, loop[far].y - loop[0].y)) far = i;
  }
  std::vector<bool> matters(count + 1);
  matters[0] = matters[far] = matters[count] = true;
  std::vector<std::pair<std::size_t, std::size_t>> parts{{0, far}, {far, count}};
  while (!parts.empty()) {  // bound: every step either ends a part or marks a new point
    const auto [from, to] = parts.back();
    parts.pop_back();
    std::size_t worst = from;
    double off = kRough;
    for (std::size_t i = from + 1; i < to; ++i) {
      const double away = distance_to_line(loop[i], {loop[from], loop[to % count]});
      if (away <= off) continue;
      off = away;
      worst = i;
    }
    if (worst == from) continue;
    matters[worst] = true;
    parts.emplace_back(from, worst);
    parts.emplace_back(worst, to);
  }
  std::vector<std::size_t> result;
  for (std::size_t i = 0; i < count; ++i) {
    if (matters[i]) result.push_back(i);
  }
  return result;
}

// A side of a room. Almost all of them go along one of the two axes of the building.
struct Side {
  enum class Way : std::uint8_t { kAlongX, kAlongY, kSlanting };
  Way way = Way::kSlanting;
  double at = 0;       // the other coordinate of a side along an axis
  bool ahead = false;  // the coordinate grows on the way
  double length = 0;
  Point from;
  Point to;
};
Side::Way across(Side::Way way) { return way == Side::Way::kAlongX ? Side::Way::kAlongY : Side::Way::kAlongX; }

// Where most of the rough line between two of its points lies.
double middle_line(const std::vector<Point>& loop, std::size_t from, std::size_t to, bool along_x) {
  std::vector<std::pair<double, double>> runs;  // coordinate, length
  double whole = 0;
  for (std::size_t i = from; i < to; ++i) {
    const Point& a = loop[i % loop.size()];
    const Point& b = loop[(i + 1) % loop.size()];
    const double length = along_x ? std::abs(b.x - a.x) : std::abs(b.y - a.y);
    if (length == 0) continue;
    runs.emplace_back(along_x ? a.y : a.x, length);
    whole += length;
  }
  if (runs.empty()) return along_x ? loop[from % loop.size()].y : loop[from % loop.size()].x;
  std::ranges::sort(runs);
  double so_far = 0;
  for (const auto& [at, length] : runs) {
    so_far += length;
    if (so_far >= whole / 2) return at;
  }
  return runs.back().first;
}

std::vector<Side> sides_of(const std::vector<Point>& loop) {
  constexpr double kSlant = 0.27;  // 15 degrees
  constexpr double kShort = 300;
  const std::vector<std::size_t> corners = corners_that_matter(loop);
  std::vector<Side> result;
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const std::size_t from = corners[i];
    const std::size_t to = i + 1 < corners.size() ? corners[i + 1] : corners[0] + loop.size();
    const Point& a = loop[from];
    const Point& b = loop[to % loop.size()];
    const double x = std::abs(b.x - a.x);
    const double y = std::abs(b.y - a.y);
    Side side{.length = std::hypot(x, y), .from = a, .to = b};
    const bool slanting = std::min(x, y) > kSlant * std::max(x, y);
    if (slanting && side.length < kShort) continue;  // a rounded corner: its neighbours meet
    if (!slanting) {
      side.way = x > y ? Side::Way::kAlongX : Side::Way::kAlongY;
      side.at = middle_line(loop, from, to, x > y);
      side.ahead = x > y ? b.x > a.x : b.y > a.y;
    }
    result.push_back(side);
  }
  return result;
}

// Leaves out the small steps of a wall: niches, pilasters and the roughness of the squares.
void straighten(std::vector<Side>& sides) {
  constexpr double kStep = 45;
  constexpr double kNiche = 110;  // the width and the depth of what is left out as a whole
  bool changed = true;
  while (changed && sides.size() > 4) {  // bound: every round takes one side away
    changed = false;
    for (std::size_t i = 0; i < sides.size() && !changed; ++i) {
      const std::size_t next = (i + 1) % sides.size();
      const std::size_t after = (i + 2) % sides.size();
      Side& a = sides[i];
      const auto same_way = [&](const Side& b) { return a.way != Side::Way::kSlanting && a.way == b.way && a.ahead == b.ahead && std::abs(a.at - b.at) < kStep; };
      std::size_t gone = 0;
      if (same_way(sides[next])) {
        gone = 1;
      } else if (sides.size() > 5 && same_way(sides[after]) && sides[next].way == across(a.way)) {
        gone = 2;
      } else if (sides.size() > 7 && same_way(sides[(i + 4) % sides.size()]) && sides[next].way == across(a.way) && sides[after].way == a.way && sides[after].ahead == a.ahead &&
                 sides[after].length < kNiche && std::abs(sides[after].at - a.at) < kNiche) {
        gone = 4;
      } else {
        continue;
      }
      const Side b = sides[(i + gone) % sides.size()];
      a.at = a.length >= b.length ? a.at : b.at;
      a.length += b.length;
      a.to = b.to;
      for (std::size_t k = 0; k < gone; ++k) {
        const std::size_t drop = (i + 1) % sides.size();
        sides.erase(sides.begin() + static_cast<std::ptrdiff_t>(drop));
        if (drop <= i) --i;
      }
      changed = true;
    }
  }
}

// Where two sides that follow each other meet: one or two points.
void add_corner(const Side& a, const Side& b, std::vector<Point>& to) {
  constexpr double kFarthest = 90;
  using enum Side::Way;
  if (a.way == kSlanting && b.way == kSlanting) {
    to.push_back(a.to);
  } else if (a.way != kSlanting && b.way != kSlanting) {
    if (a.way != b.way) {
      to.push_back(a.way == kAlongX ? Point{b.at, a.at, 0} : Point{a.at, b.at, 0});
    } else {  // a step
      const double middle = a.way == kAlongX ? (a.to.x + b.from.x) / 2 : (a.to.y + b.from.y) / 2;
      to.push_back(a.way == kAlongX ? Point{middle, a.at, 0} : Point{a.at, middle, 0});
      to.push_back(a.way == kAlongX ? Point{middle, b.at, 0} : Point{b.at, middle, 0});
    }
  } else {
    const Side& straight = a.way == kSlanting ? b : a;
    const Side& slanting = a.way == kSlanting ? a : b;
    const Point& near = a.way == kSlanting ? a.to : b.from;
    const double x = slanting.to.x - slanting.from.x;
    const double y = slanting.to.y - slanting.from.y;
    const bool along_x = straight.way == kAlongX;
    Point meeting = along_x ? Point{near.x, straight.at, 0} : Point{straight.at, near.y, 0};
    if (std::abs(along_x ? y : x) > 1) {
      const double share = along_x ? (straight.at - slanting.from.y) / y : (straight.at - slanting.from.x) / x;
      const Point crossing{slanting.from.x + x * share, slanting.from.y + y * share, 0};
      if (std::hypot(crossing.x - near.x, crossing.y - near.y) < kFarthest) meeting = crossing;
    }
    to.push_back(meeting);
  }
}

double area_of(const std::vector<Point>& loop) {
  double doubled = 0;
  for (std::size_t i = 0; i < loop.size(); ++i) {
    const Point& a = loop[i];
    const Point& b = loop[(i + 1) % loop.size()];
    doubled += a.x * b.y - b.x * a.y;
  }
  return doubled / 2;
}

std::vector<Point> squared(const std::vector<Point>& rough) {
  constexpr double kSame = 1;
  std::vector<Side> sides = sides_of(rough);
  straighten(sides);
  std::vector<Point> corners;
  if (sides.size() < 3) return corners;
  for (std::size_t i = 0; i < sides.size(); ++i) add_corner(sides[i], sides[(i + 1) % sides.size()], corners);
  std::vector<Point> result;
  for (const Point& at : corners) {
    if (result.empty() || std::hypot(at.x - result.back().x, at.y - result.back().y) > kSame) result.push_back(at);
  }
  return result;
}

// Tells what stands at the edge of the rooms, and joins equal parts to lines.
class Edges {
 public:
  Edges(const RoomParts& parts, std::span<const Line> leaves, Rooms& rooms) : parts_(parts), leaves_(leaves), rooms_(rooms) {}

  void add(const std::vector<Point>& loop) {
    constexpr double kStep = 20;
    std::vector<Sample> samples;
    const std::size_t count = loop.size();
    for (std::size_t i = 0; i < count; ++i) {
      const Point& a = loop[i];
      const Point& b = loop[(i + 1) % count];
      const double length = std::hypot(b.x - a.x, b.y - a.y);
      const Point out = outward(a, b);
      const Point before = outward(loop[(i + count - 1) % count], a);
      samples.push_back({joint(a, before, out), {}, true});
      const int steps = std::max(static_cast<int>(length / kStep), 1);
      for (int k = 0; k < steps; ++k) {
        const double share = (k + 0.5) / steps;
        const Point at{a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, 0};
        samples.push_back({{at.x + out.x * kWallThick / 2, at.y + out.y * kWallThick / 2, 0}, kind_at(at, out), false});
      }
      if (length > kWallThick && !is_leaf(between(a, b))) long_sides_.push_back({a, b, out});
    }
    // A corner belongs to what comes after it.
    for (std::size_t i = samples.size(); i-- > 0;) {
      if (samples[i].corner) samples[i].kind = samples[(i + 1) % samples.size()].kind;
    }
    calm(samples);
    collect(samples, rooms_.walls, [](Kind kind) { return kind == Kind::kWall || kind == Kind::kWindow; });
    collect(samples, rooms_.windows, [](Kind kind) { return kind == Kind::kWindow; });
    collect(samples, rooms_.rails, [](Kind kind) { return kind == Kind::kRail; });
  }

  // Two walls with a little room between them are one thick wall.
  void join_walls() {
    constexpr double kThickest = 110;
    for (std::size_t i = 0; i < long_sides_.size(); ++i) {
      for (std::size_t k = i + 1; k < long_sides_.size(); ++k) {
        const LongSide& a = long_sides_[i];
        const LongSide& b = long_sides_[k];
        if (a.out.x * b.out.x + a.out.y * b.out.y > -0.999) continue;
        const double gap = (b.from.x - a.from.x) * a.out.x + (b.from.y - a.from.y) * a.out.y;
        if (gap < kWallThick || gap > kThickest) continue;
        const double length = std::hypot(a.to.x - a.from.x, a.to.y - a.from.y);
        const Point along{(a.to.x - a.from.x) / length, (a.to.y - a.from.y) / length, 0};
        const auto share = [&](const Point& at) { return (at.x - a.from.x) * along.x + (at.y - a.from.y) * along.y; };
        const double from = std::max(std::min(share(b.from), share(b.to)), 0.0);
        const double to = std::min(std::max(share(b.from), share(b.to)), length);
        if (to - from < kWallThick) continue;
        const double middle = (from + to) / 2;
        const Point at{a.from.x + along.x * middle + a.out.x * gap / 2, a.from.y + along.y * middle + a.out.y * gap / 2, 0};
        if (kind_at(at, a.out) != Kind::kWall) continue;
        rooms_.solid.push_back({PieceKind::kWall, at, along.x, along.y, to - from, gap, 0, 0});
      }
    }
  }

 private:
  enum class Kind : std::uint8_t { kWall, kWindow, kRail, kOpen };
  struct Sample {
    Point at;
    Kind kind = Kind::kWall;
    bool corner = false;
  };
  struct LongSide {
    Point from;
    Point to;
    Point out;
  };

  // The lines go around the rooms so that the outside is always on the same hand.
  static Point outward(const Point& a, const Point& b) {
    const double length = std::max(std::hypot(b.x - a.x, b.y - a.y), 1e-9);
    return {-(b.y - a.y) / length, (b.x - a.x) / length, 0};
  }
  static Point joint(const Point& at, const Point& before, const Point& after) {
    const double both = std::max(1 + before.x * after.x + before.y * after.y, 0.4);
    return {at.x + (before.x + after.x) / both * kWallThick / 2, at.y + (before.y + after.y) / both * kWallThick / 2, 0};
  }

  static Point between(const Point& a, const Point& b) { return {(a.x + b.x) / 2, (a.y + b.y) / 2, 0}; }
  [[nodiscard]] bool is_leaf(const Point& at) const {
    return std::ranges::any_of(leaves_, [&](const Line& leaf) { return distance_to_line(at, leaf) < 1; });
  }

  [[nodiscard]] Kind kind_at(const Point& at, const Point& out) const {
    constexpr double kOpening = 65;
    constexpr double kByWall = 45;
    constexpr double kByRail = 60;
    if (is_leaf(at)) return Kind::kOpen;
    if (std::ranges::any_of(parts_.openings, [&](const Line& line) { return distance_to_line(at, line) < kOpening; })) return Kind::kOpen;
    if (std::ranges::any_of(parts_.windows, [&](const Piece& window) { return inside(window, at, kByWall - 10); })) return Kind::kWindow;
    if (std::ranges::any_of(parts_.walls, [&](const Piece& wall) { return inside(wall, at, kByWall); })) return Kind::kWall;
    if (std::ranges::any_of(parts_.rails, [&](const Line& rail) { return distance_to_line(at, rail) < kByRail; })) return Kind::kRail;
    for (const double ahead : {60.0, 110.0, 160.0}) {
      const Point there{at.x + out.x * ahead, at.y + out.y * ahead, 0};
      if (std::ranges::any_of(parts_.below, [&](const FloorGrid* floor) { return floor->has(there); })) return Kind::kRail;
    }
    return Kind::kWall;
  }

  // A part that is too short for a thing of its own takes the kind of what is before it.
  static void calm(std::vector<Sample>& samples) {
    constexpr std::size_t kShortest = 4;
    const std::size_t count = samples.size();
    const auto change = [&](std::size_t i) { return samples[i % count].kind != samples[(i + count - 1) % count].kind; };
    std::size_t start = 0;
    while (start < count && !change(start)) ++start;  // bound: the samples of the line
    if (start == count) return;
    for (std::size_t i = start; i < start + count;) {  // bound: every step takes a part of at least one sample
      std::size_t end = i + 1;
      while (end < start + count && !change(end)) ++end;  // bound: the samples of the line
      const Kind kind = samples[i % count].kind;
      if (end - i < kShortest && kind != Kind::kOpen) {
        const Kind before = samples[(i + count - 1) % count].kind;
        for (std::size_t k = i; k < end; ++k) samples[k % count].kind = before == Kind::kOpen ? Kind::kWall : before;
      }
      i = end;
    }
  }

  template <typename Wanted>
  static void collect(const std::vector<Sample>& samples, std::vector<Contour>& to, Wanted&& wanted) {
    const std::size_t count = samples.size();
    const auto first = std::ranges::find_if(samples, [&](const Sample& sample) { return !wanted(sample.kind); });
    if (first == samples.end()) {
      Contour whole{{}, true};
      for (const Sample& sample : samples) {
        if (sample.corner) whole.points.push_back(sample.at);
      }
      to.push_back(std::move(whole));
      return;
    }
    const auto start = static_cast<std::size_t>(first - samples.begin());
    Contour part;
    const auto finish = [&] {
      constexpr double kShortest = 70;
      double length = 0;
      for (std::size_t i = 1; i < part.points.size(); ++i) length += std::hypot(part.points[i].x - part.points[i - 1].x, part.points[i].y - part.points[i - 1].y);
      if (length > kShortest) to.push_back(std::move(part));
      part = {};
    };
    for (std::size_t i = start; i <= start + count; ++i) {
      const Sample& sample = samples[i % count];
      if (!wanted(sample.kind)) {
        if (!part.points.empty()) {
          const Sample& last = samples[(i + count - 1) % count];
          if (sample.corner) {
            part.points.push_back(sample.at);
          } else if (!last.corner) {
            part.points.push_back(last.at);
          }
          finish();
        }
        continue;
      }
      if (part.points.empty() || sample.corner) part.points.push_back(sample.at);
    }
  }

  const RoomParts& parts_;
  std::span<const Line> leaves_;  // parts of the outlines that are doors nobody can go through
  Rooms& rooms_;
  std::vector<LongSide> long_sides_;
};

}  // namespace

Rooms outline_rooms(const RoomParts& parts) {
  constexpr double kSmallest = 0.12 * kSquareMeter;
  Rooms result;
  if (parts.area.empty()) return result;
  const Raster raster(parts.area);
  Raster::Mask solid(raster.size());
  for (const std::span<const Piece> pieces : {parts.walls, parts.windows}) {
    for (const Piece& piece : pieces) raster.add(solid, piece, kGrain / 2);
  }
  for (std::size_t i = 0; i < solid.size(); ++i) {
    if (solid[i] != 0 && parts.floor.has(raster.middle(i))) solid[i] = 0;
  }
  Raster::Mask room = rooms_of(raster, parts, solid);
  fill_holes(raster, parts, solid, room);
  add_walls_of_doors(raster, parts, room);
  for (const std::vector<Point>& rough : trace(raster, room)) {
    std::vector<Point> loop = squared(rough);
    if (loop.size() < 3 || std::abs(area_of(loop)) < kSmallest) continue;
    result.outlines.push_back(std::move(loop));
  }
  const std::vector<Line> leaves = fit_walls_to_doors(result.outlines, parts.doors);
  // Beside a door there is a wall, whatever lies under it.
  std::vector<Piece> walls(parts.walls.begin(), parts.walls.end());
  for (const Line& line : parts.doors) {
    constexpr double kBeside = 60;
    const DoorAxis door(line);
    for (const double middle : {-kBeside / 2, door.wide + kBeside / 2}) {
      if (door.wide > 0) walls.push_back({.kind = PieceKind::kWall, .middle = door.at(middle, 0), .x = door.x, .y = door.y, .length = kBeside, .width = kWallThick});
    }
  }
  RoomParts known = parts;
  known.walls = walls;
  Edges edges(known, leaves, result);
  for (const std::vector<Point>& loop : result.outlines) edges.add(loop);
  edges.join_walls();
  return result;
}

}  // namespace sos::radar
