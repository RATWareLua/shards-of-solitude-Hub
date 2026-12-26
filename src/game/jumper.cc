#include "game/jumper.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numbers>

#include "engine/call.hh"
#include "engine/record.hh"
#include "radar/landing.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Call;
using engine::Record;
using engine::Rotation;
using engine::Vector;

// The pistol lies under a glass. The player breaks the glass, and the game hands the pistol over by itself.
Address glass_over_pistol(Address world) {
  const std::vector<Address> actors = engine::actors_of(engine::persistent_level(world));
  const auto glass = std::ranges::find(actors, "BP_StunPistolBox_C", engine::class_name);
  return glass == actors.end() ? 0 : *glass;
}

// Every thing one can use has such a box; the game listens to the key of the player only inside of it.
Address zone_of(Address world, const Object& object) {
  const Address glass = object.thing == Thing::kPistol ? glass_over_pistol(world) : 0;
  return Record(glass == 0 ? object.id : glass).object("InteractCollision");
}

std::optional<radar::Reach> reach_of(Address zone) {
  if (zone == 0 || engine::class_name(zone) != "BoxComponent") return std::nullopt;
  Call place(zone, "K2_GetComponentLocation");
  Call turn(zone, "K2_GetComponentRotation");
  Call size(zone, "GetScaledBoxExtent");
  if (!place.run() || !turn.run() || !size.run()) return std::nullopt;
  const auto at = place.result<Vector>();
  const auto half = size.result<Vector>();
  // Some boxes lie on their side: what is their height by name is their width.
  const auto turned = turn.result<Rotation>();
  const bool on_side = std::abs(std::sin(turned.roll * std::numbers::pi / 180)) > std::numbers::sqrt2 / 2;
  return radar::Reach{.middle = {at.x, at.y, at.z}, .yaw = turned.yaw, .along = std::abs(half.x), .across = std::abs(on_side ? half.z : half.y)};
}

// Doors and furniture begin at the floor, and a door at its hinge: there is nothing to look at.
Point face_of(const State& state, const Object& object) {
  constexpr std::array kTall{Thing::kExit, Thing::kLockedDoor, Thing::kPadlock, Thing::kLocker, Thing::kWardrobe, Thing::kGenerator, Thing::kFirstTrialExit, Thing::kSecondTrialExit};
  constexpr double kFace = 115;
  Point face = object.at;
  if (const auto door = std::ranges::find(state.doors, object.id, &Door::id); door != state.doors.end()) {
    face = {(door->hinge.x + door->sill.x) / 2, (door->hinge.y + door->sill.y) / 2, object.at.z};
  }
  if (std::ranges::find(kTall, object.thing) != kTall.end()) face.z += kFace;
  return face;
}

Rotation look_at(const Vector& eyes, const Point& thing) {
  constexpr double kDegrees = 180 / std::numbers::pi;
  constexpr double kLowest = -70;
  const double x = thing.x - eyes.x;
  const double y = thing.y - eyes.y;
  return {.pitch = std::max(std::atan2(thing.z - eyes.z, std::hypot(x, y)) * kDegrees, kLowest), .yaw = std::atan2(y, x) * kDegrees};
}

double half_height_of(Address pawn) {
  constexpr double kUsual = 90;
  Call height(Record(pawn).object("CapsuleComponent"), "GetScaledCapsuleHalfHeight");
  const double half = height.run() ? static_cast<double>(height.result<float>()) : 0;
  return half > 0 ? half : kUsual;
}

// From the middle of the body to the eyes: less while the player crouches.
double eyes_over(const Jumper::Player& player, const Vector& at) {
  constexpr double kUsual = 64;
  constexpr double kMost = 120;
  const auto camera = engine::camera_of(player.world);
  const double over = camera ? camera->at.z - at.z : kUsual;
  return std::abs(over) < kMost ? over : kUsual;
}

double between(const Vector& a, const Vector& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// The engine moves the body aside when something is in its way. Too far aside is another room.
bool stand_at(Address pawn, const Vector& place, double yaw) {
  constexpr double kAside = 90;
  return engine::teleport(pawn, place, yaw) && between(engine::location_of(pawn), place) < kAside;
}

// The way out of the first trial moves the player on as soon as the player is there. From then on the game knows better.
bool is_led_away(Address pawn, const Vector& from, const Vector& place) {
  constexpr double kFar = 2000;
  const Vector now = engine::location_of(pawn);
  return between(now, from) > kFar && between(now, place) > kFar;
}

// The mesh for walking keeps farther from the walls than the player does: the last step to the thing is made here.
// true: the game lets the player use the thing now.
bool step_closer(Address pawn, Address zone, const radar::Reach& reach) {
  const Vector now = engine::location_of(pawn);
  const Point inside = reach.nearest({now.x, now.y, now.z});
  constexpr double kLongest = 80;
  const double step = std::hypot(inside.x - now.x, inside.y - now.y);
  if (step > 0 && step < kLongest) engine::slide_to(pawn, {inside.x, inside.y, now.z});
  Call touch(zone, "IsOverlappingActor");
  return touch.with("Other", pawn).run() && touch.result<bool>();
}

}  // namespace

Jumper::Result Jumper::jump(const Player& player, const State& state, const Object& object, const radar::PathGrid& grid, const radar::Look& look) {
  constexpr std::size_t kMostPlaces = 16;
  constexpr double kOverFloor = 3;
  const Stand from{engine::location_of(player.pawn), engine::view_of(player.pawn)};
  std::vector<Point> dangers;
  for (const Object& other : state.objects) {
    const bool hurts = other.thing == Thing::kTrapForPlayer || other.thing == Thing::kGhostTrap || other.thing == Thing::kBrokenGlass;
    if (hurts && !other.spent) dangers.push_back(other.at);
  }
  const Address zone = zone_of(player.world, object);
  radar::Destination to{.thing = object.at, .reach = reach_of(zone), .dangers = dangers};
  std::optional<radar::PathField> ways;
  if (object.thing == Thing::kLockedDoor || object.thing == Thing::kPadlock) {
    const int here = grid.under({from.at.x, from.at.y, from.at.z});
    if (here != radar::PathGrid::kNone) to.ways = &ways.emplace(grid, here, state.doors);
  }
  const std::vector<Point> places = radar::landings(grid, to, look);
  if (places.empty()) return Result::kNoFloor;
  const double middle = half_height_of(player.pawn) + kOverFloor;
  const double eyes = eyes_over(player, from.at);
  const Point face = face_of(state, object);
  std::optional<Vector> chosen;
  for (const Point& floor : places) {
    const Vector place{floor.x, floor.y, floor.z + middle};
    const bool stands = stand_at(player.pawn, place, from.look.yaw);
    const bool useful = stands && (!to.reach || step_closer(player.pawn, zone, *to.reach));
    if (is_led_away(player.pawn, from.at, place)) return Result::kDone;
    if (!stands) continue;
    if (useful || !chosen) chosen = engine::location_of(player.pawn);  // the first place is the best one of those that are of no use
    if (useful) break;
  }
  engine::move_to(player.pawn, chosen.value_or(from.at));
  if (!chosen) return Result::kNoRoom;
  engine::turn_look(player.pawn, look_at({chosen->x, chosen->y, chosen->z + eyes}, face));
  if (left_.size() == kMostPlaces) left_.erase(left_.begin());
  left_.push_back(from);
  return Result::kDone;
}

Jumper::Result Jumper::jump_back(const Player& player) {
  if (left_.empty()) return Result::kNoFloor;
  const Stand to = left_.back();
  left_.pop_back();
  // The player has stood there, so the body fits, whatever the engine thinks of a chair beside it.
  engine::move_to(player.pawn, to.at);
  engine::turn_look(player.pawn, to.look);
  return Result::kDone;
}

std::optional<Point> Jumper::way_back() const {
  if (left_.empty()) return std::nullopt;
  const Vector& at = left_.back().at;
  return Point{at.x, at.y, at.z};
}

}  // namespace sos::game
