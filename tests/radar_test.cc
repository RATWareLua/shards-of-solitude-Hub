#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <utility>

#include "check.hh"
#include "radar/body_box.hh"
#include "radar/floor_map.hh"
#include "radar/door_leaf.hh"
#include "radar/doorways.hh"
#include "radar/floor_plan.hh"
#include "radar/photos.hh"
#include "radar/projection.hh"
#include "sample_view.hh"

using namespace sos::radar;
using sos::game::Point;

namespace {

bool near(double a, double b) { return std::abs(a - b) < 1e-6; }

void north_is_up() {
  const Area area{0, 0, 100, 200};
  const Spot corner = spot_of(area, {100, 0, 0});
  CHECK(near(corner.u, 0) && near(corner.v, 0));
  const Spot middle = spot_of(area, {50, 100, 0});
  CHECK(near(middle.u, 0.5) && near(middle.v, 0.5));
}

void far_rooms_do_not_stretch_the_map() {
  CHECK(area_around({}, 10).empty());
  const std::vector<Point> points{{0, 0, 0}, {100, 50, 0}, {200, 300, 0}, {26720, -29218, 0}};
  CHECK((area_around(points, 10) == Area{-10, -10, 210, 310}));
}

void tiles_cover_the_area() {
  CHECK(tiles_over({}).count() == 0);
  const Tiles tiles = tiles_over({0, 0, 3000, 4100});
  CHECK(tiles.columns == 3 && tiles.rows == 2);
  CHECK(near(tiles.area.max_x, 4000) && near(tiles.area.min_x, 0) && near(tiles.area.max_y, 6000));
  const Point first = middle_of(tiles, 0);
  const Point last = middle_of(tiles, 5);
  CHECK(near(first.x, 3000) && near(first.y, 1000));
  CHECK(near(last.x, 1000) && near(last.y, 5000));
  // The same square of the level has the same place on a map of another size.
  CHECK(place_of(Storey::kMain, tiles, 5) == place_of(Storey::kMain, tiles_over({500, 4100, 1500, 4200}), 0));
  CHECK((place_of(Storey::kHalls, tiles_over({-100, -100, -50, -50}), 0) == TilePlace{Storey::kHalls, -1, -1}));
}

void a_tile_lands_in_its_place() {
  const Tiles tiles = tiles_over({0, 0, 4000, 4000});
  constexpr std::size_t kSide = kTilePixels;
  std::vector<std::uint8_t> picture(4 * kSide * kSide);
  const std::vector<std::uint8_t> pixels(kSide * kSide, 7);
  put_tile(tiles, 3, pixels, picture);
  CHECK(picture.back() == 7 && picture.front() == 0);
  CHECK(picture[kSide * 2 * kSide + kSide] == 7 && picture[kSide * 2 * kSide + kSide - 1] == 0);
  put_tile(tiles, 4, pixels, picture);  // no such tile
  put_tile(tiles, 0, std::span(pixels).first(5), picture);
  CHECK(picture.front() == 0);
}

// Two rooms of the main floor with a door between them, stairs from the second one down to the halls, and a roof nobody
// can get to. All of it in squares of four metres.
NavMesh small_level() {
  const auto square = [](double x, double y, double near, double far) {
    NavMesh::Polygon polygon;
    polygon.corners = {{{x, y, near}, {x + 400, y, near}, {x + 400, y + 400, far}, {x, y + 400, far}}};
    polygon.count = 4;
    return polygon;
  };
  NavMesh mesh;
  mesh.polygons = {square(0, 0, 650, 650), square(0, 400, 650, 650), square(0, 800, 650, 350), square(0, 1200, 350, 50), square(0, 1600, 50, 50),
                   square(5000, 5000, 700, 700), square(400, 1600, 50, 50)};
  const auto join = [&](int a, int edge, int b, int back, double from, double to) {
    mesh.passages.push_back({a, edge, from, to, b});
    mesh.passages.push_back({b, back, 1 - to, 1 - from, a});
  };
  join(0, 2, 1, 0, 0.4, 0.6);  // the door
  join(1, 2, 2, 0, 0, 1);
  join(2, 2, 3, 0, 0, 1);
  join(3, 2, 4, 0, 0, 1);
  join(4, 1, 6, 3, 0, 1);
  return mesh;
}

bool on_floor(const FloorPlan& plan, double x, double y) {
  for (std::size_t i = 0; i + 2 < plan.triangles.size(); i += 3) {
    const Point& a = plan.vertices[plan.triangles[i]];
    const Point& b = plan.vertices[plan.triangles[i + 1]];
    const Point& c = plan.vertices[plan.triangles[i + 2]];
    const auto side = [&](const Point& p, const Point& q) { return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x); };
    const double one = side(a, b);
    const double two = side(b, c);
    const double three = side(c, a);
    if ((one >= 0 && two >= 0 && three >= 0) || (one <= 0 && two <= 0 && three <= 0)) return true;
  }
  return false;
}

Placement panel(double x, double y, double yaw, double z = 650) { return {.at = {x, y, z}, .yaw = yaw, .extent = {200, 10, 150}}; }

void pieces_become_rectangles() {
  const Piece wall = piece_of("SM_Wall_4x4m_01b", {.at = {100, 200, 50}, .yaw = 90, .origin = {200, 0, 200}, .extent = {200, 15, 200}});
  CHECK(wall.kind == PieceKind::kWall && near(wall.middle.x, 100) && near(wall.middle.y, 400));
  CHECK(near(wall.length, 400) && near(wall.width, 30) && near(std::abs(wall.y), 1) && near(wall.low, 50) && near(wall.high, 450));
  CHECK(piece_of("sm_Window_02_01", {.extent = {146, 6, 183}}).kind == PieceKind::kWindow);
  CHECK(piece_of("SM_Floor_6x6m_01a", {.extent = {300, 300, 5}}).kind == PieceKind::kOther);
  CHECK(piece_of("sm_SpiderWeb_01_05_Wall", {.extent = {50, 5, 80}}).kind == PieceKind::kOther);
  CHECK(piece_of("sm_Wall_02_01", {.extent = {550, 408, 236}}).kind == PieceKind::kRoom);
  CHECK(piece_of("SM_Wall_06_12", {.extent = {527, 11, 20}}).kind == PieceKind::kOther);  // a strip under the ceiling
  CHECK(piece_of("sm_Barrel_01_01", {.extent = {30, 30, 45}}).kind == PieceKind::kThing);
  // A panel that lies on its back is no wall any more.
  CHECK(piece_of("sm_Wall_01_02", {.roll = 90, .extent = {150, 10, 150}}).kind == PieceKind::kOther);
  CHECK(near(piece_of("sm_Wall_03_07", {.scale = {-2, 1, 1}, .extent = {150, 0, 175}}).length, 600));
}

// To the middle of the nearest wall.
double distance_to_walls(const FloorPlan& plan, const Point& at) {
  double nearest = 1e9;
  for (const Contour& wall : plan.rooms.walls) {
    const std::size_t count = wall.points.size();
    for (std::size_t i = 0; i + (wall.closed ? 0 : 1) < count; ++i) {
      const Point& a = wall.points[i];
      const Point& b = wall.points[(i + 1) % count];
      const double square = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
      const double share = square == 0 ? 0 : std::clamp(((at.x - a.x) * (b.x - a.x) + (at.y - a.y) * (b.y - a.y)) / square, 0.0, 1.0);
      nearest = std::min(nearest, std::hypot(a.x + (b.x - a.x) * share - at.x, a.y + (b.y - a.y) * share - at.y));
    }
  }
  return nearest;
}

void a_plan_has_walls_doors_and_stairs() {
  // Two panels between the rooms, the door is where they meet, a panel far away and one that hangs over the head.
  const std::vector<Piece> pieces{piece_of("wall", panel(200, 400, 0)), piece_of("wall", panel(200, -20, 0)), piece_of("wall", panel(9000, 0, 0)),
                                  piece_of("wall", panel(200, 400, 0, 1200)), piece_of("crate", {.at = {-20, 200, 650}, .extent = {30, 40, 50}}),
                                  piece_of("x_stairs", {.at = {200, 1000, 500}, .extent = {100, 200, 150}}),
                                  piece_of("x_stairs", {.at = {200, 1400, 200}, .extent = {100, 200, 150}})};
  const LevelPlan plan = make_plan(small_level(), {}, pieces);
  const FloorPlan& main = plan.of(Storey::kMain);
  const FloorPlan& halls = plan.of(Storey::kHalls);
  CHECK(on_floor(main, 200, 200) && on_floor(main, 200, 600) && !on_floor(main, 200, 1800));
  CHECK(on_floor(halls, 200, 1800) && on_floor(halls, 600, 1800) && !on_floor(halls, 200, 200));
  CHECK(!on_floor(main, 5200, 5200));  // the roof
  CHECK(plan.of(Storey::kBasement).triangles.empty());
  // The walls stand around the floor, also where there is no panel, and the way down the stairs stays open.
  for (const Point& at : {Point{200, -30, 0}, Point{450, 200, 0}, Point{450, 600, 0}, Point{-50, 600, 0}}) CHECK(distance_to_walls(main, at) < 25);
  CHECK(distance_to_walls(main, {200, 1200, 0}) > 150 && distance_to_walls(halls, {200, 1200, 0}) > 150);
  CHECK(distance_to_walls(main, {9000, 0, 0}) > 5000);
  CHECK(distance_to_walls(main, {-20, 200, 0}) > 20);  // the crate stands inside of the room
  // Both short flights are one long flight from the main floor down to the halls.
  CHECK(main.flights.size() == 1 && halls.flights.size() == 1);
  if (!main.flights.empty()) CHECK(main.flights[0].bottom.y > main.flights[0].top.y && near(main.flights[0].width, 200));
  CHECK(plan.stairs.size() == 1 && plan.stairs[0].lower == Storey::kHalls && plan.stairs[0].upper == Storey::kMain);
  CHECK(near(plan.stairs[0].at.y, 1200));
}

void a_doorway_is_cut_out_of_a_panel() {
  NavMesh mesh;
  const auto room = [](double x, double y, double wide, double long_) {
    NavMesh::Polygon polygon;
    polygon.corners = {{{x, y, 650}, {x + wide, y, 650}, {x + wide, y + long_, 650}, {x, y + long_, 650}}};
    polygon.count = 4;
    return polygon;
  };
  mesh.polygons = {room(0, 0, 400, 365), room(180, 365, 60, 70), room(0, 435, 400, 365)};
  mesh.passages = {{0, 2, 0.4, 0.55, 1}, {1, 0, 0, 1, 0}, {1, 2, 0, 1, 2}, {2, 0, 0.45, 0.6, 1}};
  const std::vector<Piece> pieces{piece_of("wall", panel(200, 400, 0))};
  const LevelPlan plan = make_plan(mesh, {}, pieces);
  const FloorPlan& main = plan.of(Storey::kMain);
  // Nobody can get out through a gap: every wall is a closed line. Both rooms with the doorway are one outline.
  CHECK(main.rooms.outlines.size() == 1 && std::ranges::all_of(main.rooms.walls, &Contour::closed));
  CHECK(distance_to_walls(main, {210, 400, 0}) > 45);  // the doorway
  for (const double x : {60.0, 120.0, 300.0, 360.0}) CHECK(distance_to_walls(main, {x, 400, 0}) < 25);
  // The same place with a locked door in it keeps the farther room closed.
  using sos::game::Lock;
  std::vector<sos::game::Door> doors{{{154, 400, 650}, {266, 400, 650}, {266, 400, 650}, Lock::kKey, 77}, {{154, 300, 650}, {266, 300, 650}, {266, 300, 650}, Lock::kNone, 78}};
  const std::vector<sos::game::Object> goals{{1, sos::game::Thing::kExitKey, {200, 700, 700}}, {2, sos::game::Thing::kCrowbar, {50, 50, 700}},
                                             {77, sos::game::Thing::kLockedDoor, {154, 420, 650}}};
  const auto barriers = Doorways(mesh).find({300, 200, 730}, doors, goals);
  CHECK((barriers == std::vector<sos::game::Barrier>{{1, 77}}));
  CHECK(Doorways(mesh).find({300, 200, 730}, {}, goals).empty() && Doorways({}).find({}, doors, goals).empty());
  doors[0].lock = Lock::kBroken;  // no key helps, so there is nothing to look for
  CHECK(Doorways(mesh).find({300, 200, 730}, doors, goals).empty());
}

// Where the outlines of the main floor cross the line of a door that hangs along x: the nearest place on both sides of its middle.
std::pair<double, double> jambs(const LevelPlan& plan, const Point& hinge, const Point& sill) {
  const double middle = (hinge.x + sill.x) / 2;
  std::pair<double, double> found{-1e9, 1e9};
  for (const std::vector<Point>& loop : plan.of(Storey::kMain).rooms.outlines) {
    for (std::size_t i = 0; i < loop.size(); ++i) {
      const Point& a = loop[i];
      const Point& b = loop[(i + 1) % loop.size()];
      if ((a.y < hinge.y) == (b.y < hinge.y)) continue;
      const double x = a.x + (b.x - a.x) * (hinge.y - a.y) / (b.y - a.y);
      if (x < middle) found.first = std::max(found.first, x);
      if (x > middle) found.second = std::min(found.second, x);
    }
  }
  return found;
}

// A line that goes back on itself is drawn as a stick in the middle of a room.
bool goes_on(const std::vector<Point>& loop) {
  for (std::size_t i = 0; i < loop.size(); ++i) {
    const Point& a = loop[i];
    const Point& b = loop[(i + 1) % loop.size()];
    const Point& c = loop[(i + 2) % loop.size()];
    const double before = std::hypot(b.x - a.x, b.y - a.y);
    const double after = std::hypot(c.x - b.x, c.y - b.y);
    if (before < 0.5 || (b.x - a.x) * (c.x - b.x) + (b.y - a.y) * (c.y - b.y) < -0.9 * before * after) return false;
  }
  return true;
}

// The floor ends anywhere beside a door, the walls have to end where its closed leaf does.
void walls_end_at_the_doors() {
  struct Rect {
    double x0, y0, x1, y1;
  };
  const auto mesh_of = [](std::initializer_list<Rect> rects) {
    NavMesh mesh;
    for (const Rect& r : rects) {
      NavMesh::Polygon polygon;
      polygon.corners = {{{r.x0, r.y0, 650}, {r.x1, r.y0, 650}, {r.x1, r.y1, 650}, {r.x0, r.y1, 650}}};
      polygon.count = 4;
      mesh.polygons.push_back(polygon);
    }
    return mesh;
  };
  struct Case {
    NavMesh mesh;
    double from;
    double to;
  };
  // Two rooms, and the floor that goes through the wall between them.
  const std::vector<Case> cases{
      {mesh_of({{0, 0, 400, 400}, {130, 400, 210, 500}, {0, 500, 400, 900}}), 120, 220},   // the walls do not reach the door
      {mesh_of({{0, 0, 400, 400}, {165, 400, 175, 500}, {0, 500, 400, 900}}), 115, 225},   // they run into it
      {mesh_of({{0, 0, 400, 400}, {150, 400, 230, 500}, {0, 500, 400, 900}}), 130, 230},   // the door is off the middle
      {mesh_of({{0, 0, 400, 400}, {300, 400, 400, 500}, {0, 500, 400, 900}}), 325, 425},   // one wall goes on past the door
      {mesh_of({{0, 0, 800, 400}, {0, 460, 800, 860}, {340, 400, 460, 460}}), 350, 450},   // a thin wall that is not seen in the floor
  };
  for (const Case& test : cases) {
    std::vector<Point> inside;  // somebody is on every piece of the floor
    for (const NavMesh::Polygon& polygon : test.mesh.polygons) inside.push_back({polygon.corners[0].x + 5, polygon.corners[0].y + 5, 650});
    const double y = test.mesh.polygons[0].corners[2].y + (test.to == 450 ? 30 : 50);
    for (const double aside : {0.0, 0.3137, -4.71}) {  // no door of the game stands at a round number
      for (const bool turned : {false, true}) {
        sos::game::Door door{.hinge = {test.from + aside, y + aside / 3, 650}, .sill = {test.to + aside, y + aside / 3, 650}};
        if (turned) std::swap(door.hinge, door.sill);
        const LevelPlan plan = make_plan(test.mesh, inside, {}, std::span(&door, 1));
        const auto [left, right] = jambs(plan, door.hinge, door.sill);
        constexpr double kClose = 0.5;  // half a centimetre in the game: a wall so near stays where it is
        CHECK(std::abs(left - test.from - aside) < kClose && std::abs(right - test.to - aside) < kClose);
        CHECK(std::ranges::all_of(plan.of(Storey::kMain).rooms.outlines, goes_on));
      }
    }
  }
}

// A door nobody can go through hangs in a wall: there is no wall where its leaf is, and it is one on both sides.
void a_shut_wall_has_a_place_for_its_door() {
  NavMesh mesh;
  NavMesh::Polygon polygon;
  polygon.corners = {{{0, 0, 650}, {600, 0, 650}, {600, 400, 650}, {0, 400, 650}}};
  polygon.count = 4;
  mesh.polygons = {polygon};
  const Point inside{200, 200, 650};
  const sos::game::Door door{.hinge = {250, 460, 650}, .sill = {350, 460, 650}};
  const LevelPlan plan = make_plan(mesh, std::span(&inside, 1), {}, std::span(&door, 1));
  bool left = false;
  bool right = false;
  for (const auto& wall : plan.of(Storey::kMain).rooms.walls) {
    const std::size_t count = wall.points.size();
    for (std::size_t i = 0; i + (wall.closed ? 0 : 1) < count; ++i) {
      const Point& a = wall.points[i];
      const Point& b = wall.points[(i + 1) % count];
      if (std::abs(a.y - b.y) > 1 || a.y < 300) continue;
      const auto [low, high] = std::minmax(a.x, b.x);
      CHECK(high < 252 || low > 348);
      left = left || std::abs(high - 250) < 2;
      right = right || std::abs(low - 350) < 2;
    }
  }
  CHECK(left && right);
}

// Doors of the level "Factory_Silent" as they were in the running game: the place of the actor and of its leaf, and the mesh.
void a_leaf_hangs_on_its_hinge() {
  struct Case {
    Placement doorway;
    Placement leaf;
    Point hinge;
    Point sill;
    Point edge;
    bool open;
  };
  const Placement iron{.at = {-48.7, -3.4, -5}, .yaw = -90, .origin = {-4, 56, 111}, .extent = {9, 57, 105}};
  const Placement glass{.at = {-48.7, -3.4, -5}, .yaw = -270, .origin = {-4, -49, 111}, .extent = {7, 50, 106}};
  Placement open_glass = glass;
  open_glass.yaw = -175;
  Placement open_wood{.at = {-48.7, -3.4, -5}, .yaw = 5, .origin = {-3, 51, 109}, .extent = {7, 51, 106}};
  const Placement gate{.at = {99.5, 5.2, 117.3}, .origin = {-46, 0, 0}, .extent = {46, 4, 120}};
  const std::vector<Case> cases{
      {{.at = {-2046.6, -2968.7, 646.3}, .yaw = -90}, iron, {-2046, -2920, 641}, {-2046, -3033, 641}, {-2046, -3033, 641}, false},
      {{.at = {-463.4, -6631.8, 648.8}, .scale = {-1, 1, 1}}, iron, {-415, -6631, 644}, {-528, -6631, 644}, {-528, -6631, 644}, false},  // a mirrored one
      {{.at = {-471, 2137.5, 649.7}, .yaw = -180}, open_glass, {-426, 2141, 645}, {-525, 2141, 645}, {-418, 2042, 645}, true},
      {{.at = {3406.4, 2153.8, 652.1}, .yaw = -180}, open_wood, {3458, 2157, 647}, {3356, 2157, 647}, {3467, 2056, 647}, true},
      {{.at = {1534.9, -6622.6, 641}, .yaw = 180}, gate, {1435, -6628, 758}, {1527, -6628, 758}, {1527, -6628, 758}, false},
  };
  const auto close = [](const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y) < 2 && std::abs(a.z - b.z) < 1; };
  for (const Case& door : cases) {
    const sos::game::Door made = door_of(door.doorway, door.leaf);
    CHECK(close(made.hinge, door.hinge) && close(made.sill, door.sill) && close(made.edge, door.edge));
    CHECK(is_open(made) == door.open);
    const Threshold line = threshold_of(made, 10);
    CHECK(near(std::hypot(line.to.x - line.from.x, line.to.y - line.from.y), std::hypot(made.sill.x - made.hinge.x, made.sill.y - made.hinge.y) + 20));
  }
  const sos::game::Door nothing = door_of({}, {});  // no mesh: no leaf, and nobody divides by its length
  CHECK(!is_open(nothing) && near(threshold_of(nothing, 10).to.x, 0));
}

void a_landmark_keeps_its_island() {
  const Point on_roof{5200, 5200, 750};
  CHECK(on_floor(make_plan(small_level(), std::span(&on_roof, 1), {}).of(Storey::kMain), 5200, 5200));
  CHECK(make_plan({}, std::span(&on_roof, 1), {}).stairs.empty());
}

void stairs_are_not_the_basement() {
  LevelPlan plan;
  plan.floors[static_cast<std::size_t>(Storey::kBasement)].area = {0, 0, 1000, 1000};
  CHECK(plan.storey_at({500, 500, 300}) == Storey::kBasement);
  CHECK(plan.storey_at({5000, 500, 300}) == Storey::kHalls && plan.storey_at({5000, 500, 450}) == Storey::kMain);
  CHECK(plan.storey_at({500, 500, 50}) == Storey::kHalls && plan.storey_at({500, 500, 650}) == Storey::kMain);
}

void the_floor_is_painted() {
  const LevelPlan plan = make_plan(small_level(), {}, {});
  const FloorPlan& main = plan.of(Storey::kMain);
  const Tiles tiles = tiles_over(main.area);
  FloorMap map{tiles.area, tiles.columns * kTilePixels, tiles.rows * kTilePixels, {}};
  paint_floor(main, {}, map);
  const auto pixel = [&](double x, double y) {
    const Spot spot = spot_of(map.area, {x, y, 0});
    return map.pixels[static_cast<std::size_t>(spot.v * map.height) * static_cast<std::size_t>(map.width) + static_cast<std::size_t>(spot.u * map.width)];
  };
  CHECK(pixel(200, 200) >> 24 == 0xFF && pixel(200, 1800) == 0);
  CHECK((pixel(200, 200) & 0xFF) > (pixel(10, 200) & 0xFF));  // darker by the wall
  CHECK(has_floor(map, tiles, 0));
  std::vector<std::uint8_t> photo(map.pixels.size(), 0x20);
  photo[0] = 0xFF;
  paint_floor(main, photo, map);
  CHECK(pixel(200, 200) >> 24 == 0xFF && map.pixels[0] == 0);  // the photo is seen only where there is a floor
}

// The second visit of a level needs no photos: they come from the file.
void photos_are_taken_once() {
  constexpr std::uint32_t kBuild = 77;
  const std::filesystem::path file = std::filesystem::temp_directory_path() / "sos_hub_test" / "level.photos";
  std::filesystem::remove_all(file.parent_path());
  const LevelPlan plan = make_plan(small_level(), {}, {});
  Photos photos;
  CHECK(!photos.load(file, kBuild) && !photos.save(file, kBuild));  // there is nothing yet
  const auto before = paint_level(plan, photos);
  const auto shots = missing_shots(plan, before, photos);
  CHECK(before.size() == kStoreys && !shots.empty());
  constexpr std::size_t kPixels = static_cast<std::size_t>(kTilePixels) * kTilePixels;
  for (const Shot& shot : shots) {
    Photos::Tile tile(kPixels, 90);
    std::fill_n(tile.begin(), kPixels / 2, std::uint8_t{180});
    photos.put(shot.place, std::move(tile));
  }
  CHECK(photos.size() == shots.size() && missing_shots(plan, before, photos).empty());
  photos.put({Storey::kMain, 99, 99}, Photos::Tile(kPixels, 0));  // black
  photos.put({Storey::kMain, 98, 99}, Photos::Tile(5, 200));      // of a wrong size
  CHECK(photos.size() == shots.size());
  CHECK(photos.save(file, kBuild));
  Photos again;
  CHECK(!again.load(file, kBuild + 1) && again.size() == 0);  // another version of the game
  CHECK(again.load(file, kBuild) && again.size() == shots.size());
  CHECK(*again.find(shots.front().place) == *photos.find(shots.front().place));
  const auto after = paint_level(plan, again);
  const auto main = static_cast<std::size_t>(Storey::kMain);
  CHECK(after[main].pixels != before[main].pixels && after[main].pixels.size() == before[main].pixels.size());
  std::filesystem::resize_file(file, std::filesystem::file_size(file) - 1);
  Photos broken;
  CHECK(!broken.load(file, kBuild) && broken.size() == 0);
  std::filesystem::remove_all(file.parent_path());
}

void the_camera_sees_what_is_in_front() {
  const sos::game::Camera camera{.at = {100, 200, 300}, .pitch = 0, .yaw = 90, .roll = 0, .field = 90};  // looks along Y
  const Projection project(camera, 2);
  const Projected ahead = project({100, 1200, 300});
  CHECK(ahead.on_screen() && std::abs(ahead.x) < 1e-4 && std::abs(ahead.y) < 1e-4 && near(ahead.depth, 1000));
  CHECK(std::abs(project({-900, 1200, 300}).x - 1) < 1e-4);  // to the right of Y is -X
  CHECK(std::abs(project({100, 1200, 800}).y + 1) < 1e-4);   // a wide screen shows half of it upwards
  CHECK(!project({100, 0, 300}).in_front() && project({-900, 0, 300}).x > 0);
  const Projection down({.pitch = -90, .field = 90}, 1);
  CHECK(down({0, 0, -100}).on_screen() && down({100, 0, -100}).y < -0.99F);
}

// Miyuki stands in front of the player, who looks straight at her, up, down and from very near: the box is never much larger
// than she is.
void her_box_follows_her_body() {
  const auto box = [](double pitch, double far) {
    const sos::game::SightFrame frame = sight_at({.at = {0, 0, 160}, .pitch = pitch}, {far, 0, 0});
    return box_around(frame, Projection(frame.camera, 16.0 / 9));
  };
  const auto level = box(0, 500);
  CHECK(level && level->right - level->left < 0.3F && std::abs(level->left + level->right) < 0.1F && level->bottom - level->top > 0.4F);
  for (const double pitch : {-35.0, -20.0, 15.0, 30.0}) {
    const auto tilted = box(pitch, 500);
    CHECK(tilted && tilted->right - tilted->left < (level->right - level->left) * 1.4F);
  }
  for (const double pitch : {-80.0, -60.0, -30.0, 0.0, 30.0}) {
    const auto close = box(pitch, 90);
    CHECK(!close || (std::isfinite(close->left) && std::isfinite(close->bottom) && close->right > close->left && close->bottom > close->top));
  }
  CHECK(!box(0, -500));  // behind the player
}

}  // namespace

void test_radar() {
  north_is_up();
  far_rooms_do_not_stretch_the_map();
  tiles_cover_the_area();
  a_tile_lands_in_its_place();
  pieces_become_rectangles();
  a_plan_has_walls_doors_and_stairs();
  a_landmark_keeps_its_island();
  a_doorway_is_cut_out_of_a_panel();
  walls_end_at_the_doors();
  a_shut_wall_has_a_place_for_its_door();
  a_leaf_hangs_on_its_hinge();
  stairs_are_not_the_basement();
  the_floor_is_painted();
  photos_are_taken_once();
  the_camera_sees_what_is_in_front();
  her_box_follows_her_body();
}
