// The ways to the goals: over the walkable floor, through the search on another thread, up to the lines that are drawn.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>

#include "check.hh"
#include "radar/landing.hh"
#include "radar/navigator.hh"
#include "radar/path_grid.hh"
#include "radar/ways.hh"

using namespace sos::radar;
using sos::game::Door;
using sos::game::Lock;
using sos::game::Point;

namespace {

NavMesh::Polygon floor_of(double x, double y, double wide, double deep, double z, double far_z) {
  return {.corners = {{{x, y, z}, {x + wide, y, z}, {x + wide, y + deep, far_z}, {x, y + deep, far_z}}}, .count = 4};
}
NavMesh::Polygon floor_of(double x, double y, double wide, double deep, double z) { return floor_of(x, y, wide, deep, z, z); }

// Two rooms side by side, joined by a corridor in the north and by a doorway in the south; from the corridor stairs lead
// down to a cellar right under the first room. One more floor lies far away.
NavMesh small_house() {
  NavMesh mesh;
  mesh.polygons = {floor_of(0, 0, 600, 600, 100),        floor_of(800, 0, 600, 600, 100),    floor_of(600, 100, 200, 80, 100),
                   floor_of(200, 600, 160, 400, 100),    floor_of(200, 1000, 1200, 160, 100), floor_of(1000, 600, 160, 400, 100),
                   floor_of(1400, 1000, 160, 160, 100),  floor_of(1400, 1160, 160, 500, 100, -300), floor_of(0, 1660, 1560, 200, -300),
                   floor_of(0, 0, 160, 1660, -300),      floor_of(5000, 5000, 400, 400, 100)};
  return mesh;
}

bool on_floor(const PathGrid& grid, const Point& at) {
  const int cell = grid.under({at.x, at.y, at.z + 90});
  return cell != PathGrid::kNone && std::hypot(grid.at(cell).x - at.x, grid.at(cell).y - at.y) < 20 && std::abs(grid.at(cell).z - at.z) < 30;
}

double length(const std::vector<Point>& points) { return length_of({.object = 0, .points = points}); }

void a_way_keeps_to_the_middle() {
  const PathGrid grid(small_house());
  const int start = grid.under({280, 620, 190});
  const int goal = grid.under({1300, 1080, 190});
  const PathField field(grid, goal, {});
  const auto path = field.from(grid, start, 25);
  CHECK(path.open && path.points.size() > 40);
  for (const Point& at : path.points) {
    CHECK(on_floor(grid, at) && std::abs(at.z - 100) < 1);
    if (at.x > 480 && at.x < 1200) CHECK(std::abs(at.y - 1080) < 30);  // the middle of the corridor
    if (at.y > 650 && at.y < 900) CHECK(std::abs(at.x - 280) < 30);
  }
  for (std::size_t i = 1; i + 1 < path.points.size(); ++i) CHECK(std::hypot(path.points[i].x - path.points[i - 1].x, path.points[i].y - path.points[i - 1].y) < 26);
}

void a_way_goes_down_the_stairs() {
  const PathGrid grid(small_house());
  // The goal lies in the cellar, right below the player.
  const int start = grid.under({80, 80, 190});
  const int goal = grid.under({80, 80, -210});
  CHECK(start != goal && grid.joined(start, goal) && std::abs(grid.at(goal).z + 300) < 1);
  const auto path = PathField(grid, goal, {}).from(grid, start, 25);
  CHECK(length(path.points) > 3500);
  for (std::size_t i = 1; i < path.points.size(); ++i) {
    CHECK(on_floor(grid, path.points[i]));
    CHECK(std::abs(path.points[i].z - path.points[i - 1].z) < 45);  // it never jumps to another floor
  }
}

Door shut(const Point& hinge, const Point& sill, Lock lock, std::uint64_t id) { return {.hinge = hinge, .sill = sill, .edge = sill, .lock = lock, .id = id}; }

void a_locked_door_costs_a_detour() {
  const PathGrid grid(small_house());
  const int start = grid.under({300, 140, 190});
  const int goal = grid.under({1100, 140, 190});
  const auto straight = PathField(grid, goal, {}).from(grid, start, 25);
  CHECK(straight.open && length(straight.points) < 1000);
  std::vector<Door> doors{shut({700, 85, 100}, {700, 197, 100}, Lock::kKey, 1)};
  const auto around = PathField(grid, goal, doors).from(grid, start, 25);
  CHECK(around.open && length(around.points) > 2000);
  doors.push_back(shut({205, 800, 100}, {317, 800, 100}, Lock::kKey, 2));
  const auto through = PathField(grid, goal, doors).from(grid, start, 25);
  CHECK(!through.open && length(through.points) < 1000);  // there is no other way
  // Two keys are better than a door that nothing opens.
  doors[0].lock = Lock::kBroken;
  const auto two_keys = PathField(grid, goal, doors).from(grid, start, 25);
  CHECK(!two_keys.open && length(two_keys.points) > 2000);
  doors.pop_back();
  CHECK(PathField(grid, goal, doors).from(grid, start, 25).open);
}

// The other thread needs a moment.
bool settle(Navigator& navigator, const Navigator::Query& query, const Look& look) {
  bool changed = false;
  for (int i = 0; i < 60; ++i) {
    changed |= navigator.step(query, look);
    std::this_thread::sleep_for(std::chrono::milliseconds(3));
  }
  return changed;
}

void the_navigator_finds_every_goal() {
  const auto grid = std::make_shared<const PathGrid>(small_house());
  Navigator navigator;
  std::vector<Navigator::Goal> goals{{1, {1100, 300, 140}}, {2, {5200, 5200, 140}}, {3, {80, 80, -260}}, {4, {300, 400, 140}}};
  Navigator::Query query{.grid = nullptr, .player = {300, 140, 190}, .goals = goals};
  const Look nothing = [](const Point&, const Point&) -> std::optional<double> { return std::nullopt; };
  CHECK(!navigator.step(query, nothing) && navigator.routes().empty());  // the level is not known yet
  query.grid = grid;
  CHECK(settle(navigator, query, nothing) && navigator.routes().size() == 4);
  CHECK(std::ranges::is_sorted(navigator.routes(), {}, length_of) && navigator.routes().front().object == 4);
  for (const Route& route : navigator.routes()) CHECK(route.complete == (route.object != 2));  // one cannot get there
  CHECK(!settle(navigator, query, nothing));  // nothing has changed, nothing is searched for
  query.player = {900, 140, 190};
  CHECK(settle(navigator, query, nothing) && navigator.routes().front().object == 1);
  goals.resize(1);
  query.goals = goals;
  CHECK(settle(navigator, query, nothing) && navigator.routes().size() == 1);
  const std::vector<Door> doors{shut({700, 85, 100}, {700, 197, 100}, Lock::kKey, 1)};
  query.doors = doors;
  query.player = {300, 140, 190};
  CHECK(settle(navigator, query, nothing) && length_of(navigator.routes().front()) > 2000);
  query.goals = {};
  CHECK(settle(navigator, query, nothing) && navigator.routes().empty());
  navigator.clear();
}

// A thing at the wall between two rooms belongs to the room from which one sees it, and the way lies on the real floor.
void the_navigator_looks_around() {
  const auto grid = std::make_shared<const PathGrid>(small_house());
  const std::vector<Navigator::Goal> goals{{1, {705, 400, 140}}};
  constexpr double kRealFloor = 91;
  const Look look = [](const Point& from, const Point& to) -> std::optional<double> {
    if (from.x == to.x && from.y == to.y) return (from.z - kRealFloor) / (from.z - to.z);
    return from.x > 705 ? std::optional(0.4) : std::nullopt;  // the wall is to the right of the thing
  };
  Navigator navigator;
  CHECK(settle(navigator, {.grid = grid, .player = {300, 140, 190}, .goals = goals}, look));
  CHECK(navigator.routes().size() == 1 && navigator.routes().front().points.back().x < 620);
  CHECK(std::ranges::all_of(navigator.routes().front().points, [](const Point& at) { return std::abs(at.z - kRealFloor) < 2; }));
}

bool same_place(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z) < 1e-6; }
std::vector<Point> straight(const Point& from, const Point& to) { return {from, to}; }

// The player walks along a line that stays where it is, and the line begins only a little ahead.
void a_line_stays_while_one_walks_along_it() {
  Ways ways;
  std::vector<Route> found{{5, straight({0, 0, 0}, {3000, 0, 0}), true}};
  ways.advance(found, {0, 0, 90}, 0.1F);
  CHECK(ways.all().size() == 1 && ways.all()[0].strength < 0.5F);
  for (int i = 0; i < 20; ++i) ways.advance(found, {0, 0, 90}, 0.1F);
  const std::vector<Point> before = ways.all()[0].points;
  for (int i = 0; i < 40; ++i) {
    const double x = i * 25;
    const double y = 60 * std::sin(i * 0.7);  // nobody walks straight
    found[0].points = {{x, y, 0}, {x + 150, 0, 0}, {3000, 0, 0}};
    ways.advance(found, {x, y, 90}, 0.05F);
    CHECK(ways.all().size() == 1 && std::ranges::equal(ways.all()[0].points, before, same_place));
  }
  for (int i = 0; i < 20; ++i) ways.advance(found, {975, 0, 90}, 0.1F);
  const Way& way = ways.all()[0];
  CHECK(std::abs((way.along * Way::kStep) - (3000 - 975)) < 5);
  const auto seen = [&](double x) { return way.seen_at((3000 - x) / Way::kStep); };
  CHECK(seen(975) == 0 && seen(500) == 0 && seen(975 + 100) == 0 && seen(975 + 240) > 0.2F && seen(975 + 240) < 0.8F && seen(1500) == 1 && seen(3000) == 1);
}

// Who leaves the line gets another one: only the part that differs comes and goes.
void a_new_line_grows_out_of_the_old_one() {
  Ways ways;
  std::vector<Route> found{{5, straight({0, 0, 0}, {3000, 0, 0}), true}};
  for (int i = 0; i < 20; ++i) ways.advance(found, {0, 0, 90}, 0.1F);
  found[0].points = {{500, 600, 0}, {2000, 600, 0}, {2000, 0, 0}, {3000, 0, 0}};
  ways.advance(found, {500, 600, 90}, 0.05F);
  CHECK(ways.all().size() == 2);
  const auto fresh = std::ranges::find(ways.all(), false, &Way::leaving);
  const auto old = std::ranges::find(ways.all(), true, &Way::leaving);
  CHECK(fresh != ways.all().end() && old != ways.all().end());
  CHECK(fresh->seen_at(20) == 1 && old->seen_at(20) == 0);  // the common part does not blink
  CHECK(fresh->seen_at(70) < 0.3F && old->seen_at(70) > 0.7F);
  for (int i = 0; i < 20; ++i) ways.advance(found, {500, 600, 90}, 0.05F);
  CHECK(ways.all().size() == 1 && ways.all()[0].seen_at(70) == 1);
  // A shorter way has opened, although the player has not moved.
  found[0].points = straight({500, 600, 0}, {3000, 0, 0});
  for (int i = 0; i < 20; ++i) ways.advance(found, {500, 600, 90}, 0.05F);
  CHECK(ways.all().size() == 1 && ways.all()[0].points.size() < 110);
  for (int i = 0; i < 20; ++i) ways.advance({}, {500, 600, 90}, 0.1F);
  CHECK(ways.all().empty());
  ways.advance(std::vector<Route>{{6, {}, true}, {7, {{1, 1, 1}}, true}}, {0, 0, 90}, 0.1F);
  CHECK(ways.all().empty());
}

// Two ways begin together: the common part is drawn once.
void a_common_part_is_drawn_once() {
  Ways ways;
  const std::vector<Route> found{{5, {{0, 0, 0}, {1000, 0, 0}, {1000, 1500, 0}}, true}, {6, {{0, 0, 0}, {1010, 4, 0}, {2600, 0, 0}}, true}, {7, {{0, 0, 0}, {0, -1500, 0}}, true}};
  for (int i = 0; i < 20; ++i) ways.advance(found, {0, 0, 90}, 0.1F);
  const auto seen = [&](std::size_t way, double walked) { return ways.all()[way].seen_at(ways.all()[way].along - walked / Way::kStep); };
  CHECK(seen(0, 700) == 1 && seen(1, 700) == 0 && seen(2, 700) == 1);
  CHECK(seen(0, 1500) == 1 && seen(1, 1500) == 1);
}

void a_line_behind_a_wall_is_faint() {
  Ways ways;
  const std::vector<Route> found{{5, straight({0, 0, 0}, {3000, 0, 0}), true}};
  const Projection project({.at = {0, 0, 160}}, 1.8);
  const Look wall = [](const Point&, const Point& to) -> std::optional<double> { return to.x > 1500 ? std::optional(0.5) : std::optional(0.99); };
  for (int i = 0; i < 60; ++i) {
    ways.advance(found, {0, 0, 90}, 0.05F);
    ways.watch(project, {0, 0, 160}, wall, 0.05F);
  }
  CHECK(ways.all()[0].open_at((3000 - 1000) / Way::kStep) == 1 && ways.all()[0].open_at((3000 - 2000) / Way::kStep) == 0);
}

// The box from which a thing is used lies in front of it: there the player is put, not on the thing itself.
void a_player_lands_where_the_thing_can_be_used() {
  const PathGrid grid(small_house());
  const Point thing{300, 300, 104};
  const Reach reach{.middle = {300, 345, 110}, .yaw = 0, .along = 60, .across = 57};
  const auto places = landings(grid, {.thing = thing, .reach = reach}, {});
  CHECK(!places.empty() && places.size() <= 6);
  for (const Point& at : places) CHECK(on_floor(grid, at));
  CHECK(reach.holds(places.front(), 15) && std::hypot(places.front().x - thing.x, places.front().y - thing.y) > 45);
  for (std::size_t i = 1; i < places.size(); ++i) CHECK(std::hypot(places[i].x - places[0].x, places[i].y - places[0].y) >= 40);  // another try is another place
  // The box turns together with the thing.
  const Reach turned{.middle = {0, 0, 0}, .yaw = 90, .along = 100, .across = 10};
  CHECK(turned.holds({0, 90, 0}, 0) && !turned.holds({90, 0, 0}, 0) && turned.holds({14, 0, 0}, 5));
  const Point corner = turned.nearest({50, 300, 7});
  CHECK(std::abs(corner.x - 10) < 0.01 && std::abs(corner.y - 100) < 0.01 && corner.z == 7);
  const Point same = turned.nearest({-3, 20, 7});
  CHECK(std::abs(same.x + 3) < 0.01 && std::abs(same.y - 20) < 0.01);
  // The real floor is a little lower than the mesh.
  const Look floor = [](const Point& from, const Point& to) -> std::optional<double> {
    return from.x == to.x && from.y == to.y ? std::optional((from.z - 91) / (from.z - to.z)) : std::nullopt;
  };
  CHECK(std::abs(landings(grid, {.thing = thing, .reach = reach}, floor).front().z - 91) < 0.1);
}

void a_player_does_not_land_behind_a_wall_or_in_a_trap() {
  const PathGrid grid(small_house());
  const Point thing{700, 400, 140};  // in the wall between two rooms, as far from the one as from the other
  for (const bool from_the_right : {false, true}) {
    const Look wall = [&](const Point& from, const Point& to) -> std::optional<double> {
      if (from.x == to.x && from.y == to.y) return std::nullopt;
      return from.x > 700 == from_the_right ? std::nullopt : std::optional(0.4);
    };
    const auto places = landings(grid, {.thing = thing}, wall);
    CHECK(!places.empty() && places.front().x > 700 == from_the_right);
  }
  const Point open{300, 300, 104};
  const Point trap = landings(grid, {.thing = open}, {}).front();
  const std::vector<Point> dangers{trap, {trap.x, trap.y, trap.z - 400}};  // the second one lies a storey lower
  const Point safe = landings(grid, {.thing = open, .dangers = dangers}, {}).front();
  CHECK(std::hypot(safe.x - trap.x, safe.y - trap.y) >= 85);
  CHECK(std::hypot(safe.x - open.x, safe.y - open.y) < 200);
}

// Behind a locked door there is no way out for one who has only come to open it.
void a_player_lands_on_this_side_of_a_locked_door() {
  const PathGrid grid(small_house());
  const std::vector<Door> doors{shut({700, 85, 100}, {700, 197, 100}, Lock::kKey, 1), shut({205, 800, 100}, {317, 800, 100}, Lock::kKey, 2)};
  const Reach reach{.middle = {700, 140, 170}, .yaw = 90, .along = 55, .across = 48};
  for (const double x : {300.0, 1100.0}) {
    const PathField ways(grid, grid.under({x, 140, 190}), doors);
    const auto places = landings(grid, {.thing = {700, 140, 100}, .reach = reach, .ways = &ways}, {});
    CHECK(!places.empty() && places.front().x > 700 == x > 700);
  }
}

void a_place_without_a_mesh_has_only_its_floor() {
  const PathGrid grid(small_house());
  const Point thing{-9000, 0, 100};
  const Reach reach{.middle = {-9000, 50, 210}, .yaw = 0, .along = 100, .across = 100};
  const Look floor = [](const Point& from, const Point& to) -> std::optional<double> { return (from.z - 92) / (from.z - to.z); };
  const Look nothing = [](const Point&, const Point&) -> std::optional<double> { return std::nullopt; };
  const auto places = landings(grid, {.thing = thing, .reach = reach}, floor);
  CHECK(places.size() == 1 && places[0].x == -9000 && places[0].y == 50 && std::abs(places[0].z - 92) < 0.1);
  CHECK(landings(grid, {.thing = thing, .reach = reach}, nothing).empty());  // over an abyss
  CHECK(landings(grid, {.thing = thing}, floor).empty());
}

}  // namespace

void test_paths() {
  a_player_lands_where_the_thing_can_be_used();
  a_player_does_not_land_behind_a_wall_or_in_a_trap();
  a_player_lands_on_this_side_of_a_locked_door();
  a_place_without_a_mesh_has_only_its_floor();
  a_way_keeps_to_the_middle();
  a_way_goes_down_the_stairs();
  a_locked_door_costs_a_detour();
  the_navigator_finds_every_goal();
  the_navigator_looks_around();
  a_line_stays_while_one_walks_along_it();
  a_new_line_grows_out_of_the_old_one();
  a_common_part_is_drawn_once();
  a_line_behind_a_wall_is_faint();
}
