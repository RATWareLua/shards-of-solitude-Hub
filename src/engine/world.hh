#pragma once
#include <optional>
#include <vector>

#include "engine/object.hh"

namespace sos::engine {

// FTransform: a quaternion, a place and a scale, each padded to 32 bytes.
struct alignas(16) Transform {
  double rotation[4]{0, 0, 0, 1};
  double place[4]{};
  double scale[4]{1, 1, 1, 0};
};
static_assert(sizeof(Transform) == 96);

// Calls of the engine library that the hub needs many times a second: the functions are looked up once.
[[nodiscard]] Vector location_of(Address actor);
struct Rotation {
  double pitch = 0;  // degrees
  double yaw = 0;
  double roll = 0;
};
// Where the player of this pawn looks.
[[nodiscard]] Rotation view_of(Address pawn);
// Puts an actor somewhere at once, through walls.
void move_to(Address actor, const Vector& place);
// The same as the scripts of the game do it: only where the body fits, or right beside. false: it does not fit.
bool teleport(Address actor, const Vector& place, double yaw);
// Straight to a place until something solid is in the way.
void slide_to(Address actor, const Vector& place);
// Turns the look of the player of this pawn.
void turn_look(Address pawn, const Rotation& look);
[[nodiscard]] double yaw_of(Address actor);
[[nodiscard]] Address player_character(Address world);
[[nodiscard]] bool is_paused(Address world);

struct CameraView {
  Vector at;
  Rotation look;
  double field = 0;  // of view, degrees from left to right
};
// The camera of the last frame. Empty: there is no player yet.
[[nodiscard]] std::optional<CameraView> camera_of(Address world);
// Where a bone of a mesh component is.
[[nodiscard]] Vector socket_location(Address component, Name socket);

void open_level(Address world, std::string_view map);

// From 0 to 1: where on the way from one place to another something solid stands. Empty: nothing does.
[[nodiscard]] std::optional<double> trace(Address world, const Vector& from, const Vector& to, Address ignored);

}  // namespace sos::engine
