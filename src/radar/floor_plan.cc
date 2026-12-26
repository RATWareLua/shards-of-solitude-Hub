#include "radar/floor_plan.hh"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

#include "radar/floor_grid.hh"

namespace sos::radar {
namespace {

using game::Point;

constexpr double kBody = 35;           // the engine keeps the middle of a walker this far from walls
constexpr double kSquareMeter = 10000;
constexpr double kAbove = 40;           // what is lower than this can be stepped over

double flat_distance(const Point& a, const Point& b) { return std::hypot(b.x - a.x, b.y - a.y); }
Point between(const Point& a, const Point& b, double share) {
  return {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share};
}
double cross(const Point& a, const Point& b, const Point& c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }

// Positive when the points go around counterclockwise.
double area_of(std::span<const Point> loop) {
  double doubled = 0;
  for (std::size_t i = 0; i < loop.size(); ++i) {
    const Point& a = loop[i];
    const Point& b = loop[(i + 1) % loop.size()];
    doubled += a.x * b.y - b.x * a.y;
  }
  return doubled / 2;
}

double distance_to_segment(const Point& at, const Point& a, const Point& b) {
  const double x = b.x - a.x;
  const double y = b.y - a.y;
  const double square = x * x + y * y;
  const double share = square == 0 ? 0 : std::clamp(((at.x - a.x) * x + (at.y - a.y) * y) / square, 0.0, 1.0);
  return std::hypot(a.x + x * share - at.x, a.y + y * share - at.y);
}

std::span<const Point> corners_of(const NavMesh::Polygon& polygon) { return {polygon.corners.data(), static_cast<std::size_t>(polygon.count)}; }

Point middle_of(const NavMesh::Polygon& polygon) {
  Point sum;
  for (const Point& corner : corners_of(polygon)) sum = {sum.x + corner.x, sum.y + corner.y, sum.z + corner.z};
  return {sum.x / polygon.count, sum.y / polygon.count, sum.z / polygon.count};
}

// How far the point is from the polygon, 0 above it. Very far when the floor is not right below the point.
double distance_to(const NavMesh::Polygon& polygon, const Point& at) {
  constexpr double kHeight = 220;
  constexpr double kLargest = 1700;  // a polygon stays in its tile of about ten metres
  const auto corners = corners_of(polygon);
  if (corners.empty() || std::abs(at.x - corners[0].x) > kLargest || std::abs(at.y - corners[0].y) > kLargest ||
      std::abs(at.z - middle_of(polygon).z) > kHeight) {
    return std::numeric_limits<double>::max();
  }
  bool left = false;
  bool right = false;
  double nearest = std::numeric_limits<double>::max();
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const Point& a = corners[i];
    const Point& b = corners[(i + 1) % corners.size()];
    (cross(a, b, at) >= 0 ? left : right) = true;
    nearest = std::min(nearest, distance_to_segment(at, a, b));
  }
  return left != right ? 0 : nearest;
}

class Builder {
 public:
  Builder(const NavMesh& mesh, std::span<const Point> landmarks) : mesh_(mesh), passages_(mesh.polygons.size()), kept_(mesh.polygons.size()), storeys_(mesh.polygons.size()) {
    const int count = static_cast<int>(mesh.polygons.size());
    for (const NavMesh::Passage& passage : mesh.passages) {
      if (passage.polygon >= 0 && passage.polygon < count && passage.target >= 0 && passage.target < count) {
        passages_[static_cast<std::size_t>(passage.polygon)].push_back(&passage);
      }
    }
    keep_reachable(landmarks);
    find_storeys();
  }

  LevelPlan build(std::span<const Piece> pieces, std::span<const game::Door> doors) {
    for (std::size_t i = 0; i < mesh_.polygons.size(); ++i) {
      if (kept_[i]) add_floor(i);
    }
    for (FloorPlan& floor : plan_.floors) {
      measure(floor);
      FloorGrid& grid = grids_.emplace_back(floor.area, kGrain);
      for (std::size_t i = 0; i + 2 < floor.triangles.size(); i += 3) {
        grid.add(floor.vertices[floor.triangles[i]], floor.vertices[floor.triangles[i + 1]], floor.vertices[floor.triangles[i + 2]]);
      }
      grid.measure();
    }
    add_stairs();
    add_pieces(pieces);
    for (const game::Door& door : doors) parts_[static_cast<std::size_t>(plan_.storey_at(door.hinge))].doors.push_back({door.hinge, door.sill});
    add_rooms();
    return std::move(plan_);
  }

 private:
  static constexpr double kGrain = 10;  // of the grids

  // What the rooms of a storey are made from.
  struct Parts {
    std::vector<Piece> walls;
    std::vector<Piece> windows;
    std::vector<Piece> things;
    std::vector<Line> rails;
    std::vector<Line> openings;
    std::vector<Line> doors;
  };

  FloorPlan& floor(Storey storey) { return plan_.floors[static_cast<std::size_t>(storey)]; }

  // Polygons that can be walked between, starting from each one that `allowed` accepts.
  template <typename Allowed>
  std::vector<std::vector<std::size_t>> pieces(Allowed&& allowed) const {
    std::vector<std::vector<std::size_t>> result;
    std::vector<bool> seen(mesh_.polygons.size());
    for (std::size_t start = 0; start < mesh_.polygons.size(); ++start) {
      if (seen[start] || !allowed(start)) continue;
      std::vector<std::size_t> piece{start};
      seen[start] = true;
      for (std::size_t next = 0; next < piece.size(); ++next) {  // bound: every polygon is added once
        for (const NavMesh::Passage* passage : passages_[piece[next]]) {
          const auto target = static_cast<std::size_t>(passage->target);
          if (seen[target] || !allowed(target)) continue;
          seen[target] = true;
          piece.push_back(target);
        }
      }
      result.push_back(std::move(piece));
    }
    return result;
  }

  double area(const std::vector<std::size_t>& piece) const {
    double sum = 0;
    for (const std::size_t i : piece) sum += std::abs(area_of(corners_of(mesh_.polygons[i])));
    return sum;
  }

  void keep_reachable(std::span<const Point> landmarks) {
    constexpr double kSmall = 6 * kSquareMeter;
    constexpr double kReach = 150;
    std::vector<bool> marked(mesh_.polygons.size());
    for (const Point& at : landmarks) {
      std::size_t best = 0;
      double nearest = kReach;
      for (std::size_t i = 0; i < mesh_.polygons.size(); ++i) {
        const double distance = distance_to(mesh_.polygons[i], at);
        if (distance >= nearest) continue;
        nearest = distance;
        best = i;
      }
      if (nearest < kReach) marked[best] = true;
    }
    const auto all = pieces([](std::size_t) { return true; });
    const auto largest = std::ranges::max_element(all, {}, [&](const auto& piece) { return area(piece); });
    for (auto piece = all.begin(); piece != all.end(); ++piece) {
      const bool wanted = std::ranges::any_of(*piece, [&](std::size_t i) { return marked[i]; }) && area(*piece) >= kSmall;
      if (piece != largest && !wanted) continue;
      for (const std::size_t i : *piece) kept_[i] = true;
    }
  }

  // The heights of the basement are also those of the stairs in the halls, but a flight of stairs is small.
  void find_storeys() {
    constexpr double kFlight = 25 * kSquareMeter;
    constexpr double kHalfWay = (kBasementFrom + kMainFrom) / 2;
    const auto at_basement_height = [&](std::size_t i) { return kept_[i] && storey_of(middle_of(mesh_.polygons[i])) == Storey::kBasement; };
    for (std::size_t i = 0; i < mesh_.polygons.size(); ++i) storeys_[i] = storey_of(middle_of(mesh_.polygons[i]));
    for (const auto& piece : pieces(at_basement_height)) {
      if (area(piece) >= kFlight) continue;
      for (const std::size_t i : piece) storeys_[i] = middle_of(mesh_.polygons[i]).z < kHalfWay ? Storey::kHalls : Storey::kMain;
    }
  }

  void add_stairs() {
    constexpr double kSameStairs = 420;
    struct Found {
      Point sum;
      int count = 0;
      Stairs stairs;
    };
    std::vector<Found> all;
    for (const NavMesh::Passage& passage : mesh_.passages) {
      const auto from = static_cast<std::size_t>(passage.polygon);
      const auto to = static_cast<std::size_t>(passage.target);
      if (from >= kept_.size() || to >= kept_.size() || !kept_[from] || !kept_[to] || storeys_[from] >= storeys_[to]) continue;
      const auto corners = corners_of(mesh_.polygons[from]);
      const auto edge = static_cast<std::size_t>(passage.edge);
      if (edge >= corners.size()) continue;
      const Point& corner = corners[edge];
      const Point& next = corners[(edge + 1) % corners.size()];
      const Point at = between(corner, next, (passage.from + passage.to) / 2);
      for (const std::size_t polygon : {from, to}) parts_[static_cast<std::size_t>(storeys_[polygon])].openings.push_back({between(corner, next, passage.from), between(corner, next, passage.to)});
      const auto same = std::ranges::find_if(all, [&](const Found& found) {
        return found.stairs.lower == storeys_[from] && found.stairs.upper == storeys_[to] && flat_distance(found.stairs.at, at) < kSameStairs;
      });
      Found& found = same != all.end() ? *same : all.emplace_back(Found{{}, 0, {at, storeys_[from], storeys_[to]}});
      found.sum = {found.sum.x + at.x, found.sum.y + at.y, found.sum.z + at.z};
      ++found.count;
    }
    for (Found& found : all) {
      found.stairs.at = {found.sum.x / found.count, found.sum.y / found.count, found.sum.z / found.count};
      plan_.stairs.push_back(found.stairs);
    }
  }

  void add_floor(std::size_t index) {
    const auto corners = corners_of(mesh_.polygons[index]);
    FloorPlan& to = floor(storeys_[index]);
    const auto first = static_cast<std::uint32_t>(to.vertices.size());
    to.vertices.insert(to.vertices.end(), corners.begin(), corners.end());
    for (std::uint32_t i = 2; i < corners.size(); ++i) to.triangles.insert(to.triangles.end(), {first, first + i - 1, first + i});
  }

  void add_pieces(std::span<const Piece> given) {
    std::vector<Flight> flights;
    for (const Piece& piece : closed_up(given)) {
      switch (piece.kind) {
        case PieceKind::kRoom: whole_rooms_.push_back(piece); break;
        case PieceKind::kStairs:
          if (const auto flight = flight_of(piece)) flights.push_back(*flight);
          break;
        case PieceKind::kOther: break;
        default:
          for (std::size_t i = 0; i < grids_.size(); ++i) add_piece(piece, grids_[i], parts_[i]);
      }
    }
    add_flights(std::move(flights));
  }

  void add_rooms() {
    std::vector<const FloorGrid*> below;
    for (std::size_t i = 0; i < grids_.size(); ++i) {
      const Parts& own = parts_[i];
      plan_.floors[i].rooms = outline_rooms({.area = plan_.floors[i].area, .floor = grids_[i], .below = below, .walls = own.walls, .windows = own.windows, .things = own.things,
                                             .whole_rooms = whole_rooms_, .rails = own.rails, .openings = own.openings, .doors = own.doors});
      below.push_back(&grids_[i]);
    }
  }

  // Panels of one wall leave narrow gaps that are hidden by pillars in the game. Each panel grows up to the middle of its gap.
  static std::vector<Piece> closed_up(std::span<const Piece> given) {
    constexpr double kGap = 80;
    constexpr double kAside = 60;
    constexpr double kSameWay = 0.99;
    std::vector<Piece> result(given.begin(), given.end());
    std::vector<std::size_t> panels;
    for (std::size_t i = 0; i < given.size(); ++i) {
      if (given[i].kind == PieceKind::kWall || given[i].kind == PieceKind::kWindow) panels.push_back(i);
    }
    for (const std::size_t i : panels) {
      const Piece& piece = given[i];
      double before = 0;  // how much it grows at both ends
      double after = 0;
      for (const std::size_t k : panels) {
        const Piece& other = given[k];
        if (k == i || std::abs(piece.x * other.x + piece.y * other.y) < kSameWay || other.high < piece.low + kAbove || other.low > piece.high - kAbove) continue;
        const double x = other.middle.x - piece.middle.x;
        const double y = other.middle.y - piece.middle.y;
        if (std::abs(y * piece.x - x * piece.y) > kAside) continue;
        const double along = x * piece.x + y * piece.y;
        const double gap = std::abs(along) - (piece.length + other.length) / 2;
        if (gap <= 0 || gap > kGap) continue;
        (along > 0 ? after : before) = std::max(along > 0 ? after : before, gap / 2 + 1);
      }
      Piece& grown = result[i];
      grown.length = piece.length + before + after;
      grown.middle = {piece.middle.x + piece.x * (after - before) / 2, piece.middle.y + piece.y * (after - before) / 2, piece.middle.z};
    }
    return result;
  }

  // The height of the floor by this piece, if it stands by one.
  static std::optional<double> floor_by(const Piece& piece, const FloorGrid& grid) {
    constexpr double kReach = 75;
    constexpr double kStep = 40;
    const double share = 1 + 2 * kReach / std::max(piece.width, 1.0);
    const int samples = std::max(static_cast<int>(piece.length / kStep), 1);
    for (int i = 0; i <= samples; ++i) {
      const double along = 2.0 * i / samples - 1;
      for (const double across : {0.0, share, -share, share / 2, -share / 2}) {
        const auto height = grid.height(piece.at(along, across));
        if (height && *height > piece.low - kAbove && *height + kAbove < piece.high) return height;
      }
    }
    return std::nullopt;
  }

  void add_piece(const Piece& piece, const FloorGrid& grid, Parts& to) {
    if (piece.kind == PieceKind::kRail) {
      if (grid.distance(piece.middle) < 2 * kBody + kGrain && rail_height(piece, grid)) to.rails.push_back({piece.at(-1, 0), piece.at(1, 0)});
      return;
    }
    const auto floor = floor_by(piece, grid);
    if (!floor) return;
    if (piece.kind == PieceKind::kThing) {
      constexpr double kLies = 70;  // on the floor and not on a shelf
      if (piece.low < *floor + kLies && !grid.has(piece.middle)) to.things.push_back(piece);
      return;
    }
    cut_doorways(piece, grid, piece.kind == PieceKind::kWindow ? to.windows : to.walls);
  }

  static bool rail_height(const Piece& piece, const FloorGrid& grid) {
    constexpr double kReach = 60;
    for (const double side : {-1.0, 1.0}) {
      const double share = 2 * kReach * side / std::max(piece.width, 1.0);
      const auto height = grid.height(piece.at(0, share));
      if (height && std::abs(*height - piece.low) < kReach) return true;
    }
    return false;
  }

  // One can walk right through some panels: they have a doorway in them.
  static void cut_doorways(const Piece& piece, const FloorGrid& grid, std::vector<Piece>& to) {
    constexpr double kShortest = 8;
    const int samples = std::max(static_cast<int>(piece.length / kGrain), 1);
    const auto open = [&](int i) {
      const Point at = piece.at(2.0 * i / samples - 1, 0);
      const auto height = grid.height(at);
      return height && *height > piece.low - kAbove && *height + kAbove < piece.high;
    };
    const auto keep = [&](double from, double end) {  // units from the beginning of the piece
      if (end - from < kShortest) return;
      Piece part = piece;
      part.middle = piece.at((from + end) / piece.length - 1, 0);
      part.length = end - from;
      to.push_back(part);
    };
    double done = 0;
    for (int i = 0; i <= samples; ++i) {
      if (!open(i)) continue;
      const double from = piece.length * i / samples;
      while (i < samples && open(i + 1)) ++i;  // bound: the samples of the piece
      keep(done, from - kBody);
      done = piece.length * i / samples + kBody;
    }
    keep(done, piece.length);
  }

  std::optional<double> height_at(const Point& at, double low, double high) const {
    constexpr double kSpare = 60;
    for (const FloorGrid& grid : grids_) {
      const auto height = grid.height(at);
      if (height && *height > low - kSpare && *height < high + kSpare) return height;
    }
    return std::nullopt;
  }

  // Which way the steps go up is seen from the floor over them.
  std::optional<Flight> flight_of(const Piece& piece) const {
    constexpr double kEnd = 0.7;
    constexpr double kSlope = 0.35;
    double best = 0;
    Flight flight;
    for (const bool along : {true, false}) {
      const auto from = height_at(along ? piece.at(-kEnd, 0) : piece.at(0, -kEnd), piece.low, piece.high);
      const auto to = height_at(along ? piece.at(kEnd, 0) : piece.at(0, kEnd), piece.low, piece.high);
      const double run = (along ? piece.length : piece.width) * kEnd;
      if (!from || !to || std::abs(*to - *from) / run <= std::max(best, kSlope)) continue;
      best = std::abs(*to - *from) / run;
      flight = {along ? piece.at(-1, 0) : piece.at(0, -1), along ? piece.at(1, 0) : piece.at(0, 1), along ? piece.width : piece.length};
      flight.bottom.z = *from;
      flight.top.z = *to;
      if (*from > *to) std::swap(flight.bottom, flight.top);
    }
    return best > 0 ? std::optional(flight) : std::nullopt;
  }

  // The game builds a long flight from short ones.
  void add_flights(std::vector<Flight> parts) {
    constexpr double kLowest = 90;
    constexpr double kGap = 70;
    constexpr double kSameWay = 0.95;
    std::vector<Flight> whole;
    std::ranges::sort(parts, {}, [](const Flight& flight) { return flight.bottom.z; });
    for (const Flight& part : parts) {
      const auto way = [](const Flight& flight) {
        const double length = std::max(flat_distance(flight.bottom, flight.top), 1e-6);
        return Point{(flight.top.x - flight.bottom.x) / length, (flight.top.y - flight.bottom.y) / length, 0};
      };
      const auto before = std::ranges::find_if(whole, [&](const Flight& flight) {
        const Point a = way(flight);
        const Point b = way(part);
        return flat_distance(flight.top, part.bottom) < kGap && std::abs(flight.top.z - part.bottom.z) < kGap && a.x * b.x + a.y * b.y > kSameWay;
      });
      if (before == whole.end()) {
        whole.push_back(part);
      } else {
        before->top = part.top;
      }
    }
    for (const Flight& flight : whole) {
      if (flight.top.z - flight.bottom.z < kLowest) continue;  // a step or two
      const Storey bottom = plan_.storey_at(flight.bottom);
      const Storey top = plan_.storey_at(flight.top);
      floor(bottom).flights.push_back(flight);
      if (top != bottom) floor(top).flights.push_back(flight);
    }
  }

  static void measure(FloorPlan& floor) {
    constexpr double kMargin = 60;
    if (floor.vertices.empty()) return;
    Area& area = floor.area;
    area = {floor.vertices[0].x, floor.vertices[0].y, floor.vertices[0].x, floor.vertices[0].y};
    for (const Point& at : floor.vertices) {
      area = {std::min(area.min_x, at.x), std::min(area.min_y, at.y), std::max(area.max_x, at.x), std::max(area.max_y, at.y)};
    }
    area = {area.min_x - kMargin, area.min_y - kMargin, area.max_x + kMargin, area.max_y + kMargin};
  }

  const NavMesh& mesh_;
  std::vector<std::vector<const NavMesh::Passage*>> passages_;  // by polygon
  std::vector<bool> kept_;
  std::vector<Storey> storeys_;
  LevelPlan plan_;
  std::vector<FloorGrid> grids_;  // by Storey
  std::array<Parts, kStoreys> parts_;
  std::vector<Piece> whole_rooms_;
};

}  // namespace

Storey LevelPlan::storey_at(const game::Point& at) const {
  constexpr double kHalfWay = (kBasementFrom + kMainFrom) / 2;
  const Storey storey = storey_of(at);
  if (storey != Storey::kBasement) return storey;
  const Area& basement = of(Storey::kBasement).area;
  if (at.x >= basement.min_x && at.x <= basement.max_x && at.y >= basement.min_y && at.y <= basement.max_y) return storey;
  return at.z < kHalfWay ? Storey::kHalls : Storey::kMain;
}

LevelPlan make_plan(const NavMesh& mesh, std::span<const game::Point> landmarks, std::span<const Piece> pieces, std::span<const game::Door> doors) {
  return Builder(mesh, landmarks).build(pieces, doors);
}

namespace {

// `value` for every pixel inside of the outlines, 0 for the others.
std::vector<float> fill_rooms(const std::vector<std::vector<Point>>& outlines, const FloorMap& map, float value) {
  std::vector<float> result(static_cast<std::size_t>(map.width) * static_cast<std::size_t>(map.height));
  std::vector<std::vector<double>> crossings(static_cast<std::size_t>(map.height));  // by row
  for (const std::vector<Point>& outline : outlines) {
    for (std::size_t i = 0; i < outline.size(); ++i) {
      const Spot a = spot_of(map.area, outline[i]);
      const Spot b = spot_of(map.area, outline[(i + 1) % outline.size()]);
      const double from = a.v * map.height - 0.5;
      const double to = b.v * map.height - 0.5;
      const int first = std::max(static_cast<int>(std::ceil(std::min(from, to))), 0);
      for (int y = first; y < std::max(from, to) && y < map.height; ++y) {
        crossings[static_cast<std::size_t>(y)].push_back((a.u + (b.u - a.u) * (y - from) / (to - from)) * map.width);
      }
    }
  }
  for (std::size_t y = 0; y < crossings.size(); ++y) {
    std::ranges::sort(crossings[y]);
    for (std::size_t i = 0; i + 1 < crossings[y].size(); i += 2) {
      const int last = std::min(static_cast<int>(std::ceil(crossings[y][i + 1] - 0.5)), map.width);
      for (int x = std::max(static_cast<int>(std::ceil(crossings[y][i] - 0.5)), 0); x < last; ++x) result[y * static_cast<std::size_t>(map.width) + static_cast<std::size_t>(x)] = value;
    }
  }
  return result;
}

}  // namespace

void paint_floor(const FloorPlan& plan, std::span<const std::uint8_t> photo, FloorMap& map) {
  constexpr double kShadow = 70;  // units from the edge
  constexpr double kDark = 0.68;  // where something stands
  const auto total = static_cast<std::size_t>(map.width) * static_cast<std::size_t>(map.height);
  map.pixels.assign(total, 0);
  if (total == 0 || map.area.empty()) return;
  constexpr float kFar = 1e6F;
  const double unit = map.area.width() / map.width;  // units in a pixel
  std::vector<float> outside(total, kFar);           // pixels to the walkable floor
  for (std::size_t i = 0; i + 2 < plan.triangles.size(); i += 3) {
    std::array<std::pair<double, double>, 3> corners;
    for (std::size_t k = 0; k < 3; ++k) {
      const Spot spot = spot_of(map.area, plan.vertices[plan.triangles[i + k]]);
      corners[k] = {spot.u * map.width, spot.v * map.height};
    }
    const auto [top, bottom] = std::minmax({corners[0].second, corners[1].second, corners[2].second});
    for (int y = std::max(static_cast<int>(std::floor(top)), 0); y < std::min(static_cast<int>(std::ceil(bottom)), map.height); ++y) {
      const double middle = y + 0.5;
      double from = map.width;
      double to = 0;
      for (std::size_t k = 0; k < 3; ++k) {
        const auto& [px, py] = corners[k];
        const auto& [qx, qy] = corners[(k + 1) % 3];
        if ((py < middle) == (qy < middle)) continue;
        const double x = px + (qx - px) * (middle - py) / (qy - py);
        from = std::min(from, x);
        to = std::max(to, x);
      }
      const int last = std::min(static_cast<int>(std::ceil(to - 0.5)), map.width);
      for (int x = std::max(static_cast<int>(std::ceil(from - 0.5)), 0); x < last; ++x) {
        outside[static_cast<std::size_t>(y) * static_cast<std::size_t>(map.width) + static_cast<std::size_t>(x)] = 0;
      }
    }
  }
  spread_distance(outside, map.width, map.height);
  std::vector<float> inside = fill_rooms(plan.rooms.outlines, map, kFar);  // pixels to the walls
  spread_distance(inside, map.width, map.height);
  std::vector<std::uint8_t> light(total, 0);  // 0: no floor here
  for (std::size_t i = 0; i < total; ++i) {
    if (inside[i] <= 0) continue;
    const double share = std::min(inside[i] * unit / kShadow, 1.0);
    // The engine keeps a walker away from walls and things, so the floor goes on a little.
    const double taken = std::clamp((outside[i] * unit - kBody) / 20, 0.0, 1.0);
    light[i] = static_cast<std::uint8_t>((140 + 115 * share * (2 - share)) * (1 - (1 - kDark) * taken));
  }

  // The brightness of the photo is brought to one level: levels are lit and painted differently.
  constexpr std::uint8_t kEmpty = 3;
  constexpr double kMiddle = 150;
  double gain = 0;
  if (photo.size() == total) {
    std::uint64_t sum = 0;
    std::uint64_t count = 0;
    for (std::size_t i = 0; i < total; ++i) {
      if (light[i] == 0 || photo[i] <= kEmpty) continue;
      sum += photo[i];
      ++count;
    }
    gain = sum == 0 ? 0 : kMiddle * static_cast<double>(count) / static_cast<double>(sum);
  }
  for (std::size_t i = 0; i < total; ++i) {
    if (light[i] == 0) continue;
    const double level = gain == 0 ? kMiddle : std::clamp(photo[i] * gain, 45.0, 240.0);
    const auto grey = static_cast<std::uint32_t>(level * light[i] / 255);
    map.pixels[i] = 0xFF000000U | grey << 16 | grey << 8 | grey;
  }
}

}  // namespace sos::radar
