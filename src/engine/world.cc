#include "engine/world.hh"

#include <algorithm>
#include <cmath>

#include "engine/call.hh"
#include "engine/layout.hh"
#include "engine/record.hh"

namespace sos::engine {
namespace {

// Functions of native classes live as long as the process, so the address may be remembered.
Address actor_function(std::string_view name) { return find_function(find_class("Actor"), name); }

}  // namespace

Vector location_of(Address actor) {
  static const Address function = actor_function("K2_GetActorLocation");
  Vector result;
  if (actor != 0 && function != 0) process_event(actor, function, &result);
  return result;
}

double yaw_of(Address actor) {
  static const Address function = actor_function("K2_GetActorRotation");
  Rotation result;
  if (actor != 0 && function != 0) process_event(actor, function, &result);
  return result.yaw;
}

Rotation view_of(Address pawn) {
  static const Address function = find_function(find_class("Pawn"), "GetControlRotation");
  Rotation result;
  if (pawn != 0 && function != 0) process_event(pawn, function, &result);
  return result;
}

void move_to(Address actor, const Vector& place) {
  Call(actor, "K2_SetActorLocation").with("NewLocation", place).with("bSweep", false).with("bTeleport", true).run();
}

bool teleport(Address actor, const Vector& place, double yaw) {
  Call call(actor, "K2_TeleportTo");
  call.with("DestLocation", place).with("DestRotation", Rotation{.pitch = 0, .yaw = yaw, .roll = 0});
  return call.run() && call.result<bool>();
}

void slide_to(Address actor, const Vector& place) {
  Call(actor, "K2_SetActorLocation").with("NewLocation", place).with("bSweep", true).with("bTeleport", true).run();
}

void turn_look(Address pawn, const Rotation& look) { Call(Record(pawn).object("Controller"), "SetControlRotation").with("NewRotation", look).run(); }

Address player_character(Address world) {
  Call call = Call::on_library("GameplayStatics", "GetPlayerCharacter");
  call.with("WorldContextObject", world).with("PlayerIndex", std::int32_t{0});
  return call.run() ? call.result<Address>() : 0;
}

bool is_paused(Address world) {
  Call call = Call::on_library("GameplayStatics", "IsGamePaused");
  call.with("WorldContextObject", world);
  return world != 0 && call.run() && call.result<bool>();
}

std::optional<CameraView> camera_of(Address world) {
  static const Address type = find_class("PlayerCameraManager");
  static const Address location = find_function(type, "GetCameraLocation");
  static const Address rotation = find_function(type, "GetCameraRotation");
  static const Address field = find_function(type, "GetFOVAngle");
  Call call = Call::on_library("GameplayStatics", "GetPlayerCameraManager");
  call.with("WorldContextObject", world).with("PlayerIndex", std::int32_t{0});
  const Address camera = world != 0 && call.run() ? call.result<Address>() : 0;
  if (camera == 0 || location == 0 || rotation == 0 || field == 0) return std::nullopt;
  CameraView view;
  float angle = 0;
  process_event(camera, location, &view.at);
  process_event(camera, rotation, &view.look);
  process_event(camera, field, &angle);
  view.field = static_cast<double>(angle);
  return view;
}

Vector socket_location(Address component, Name socket) {
  static const Address function = find_function(find_class("SceneComponent"), "GetSocketLocation");
  struct {
    Name socket;
    Vector result;
  } parameters{socket, {}};
  if (component != 0 && function != 0) process_event(component, function, &parameters);
  return parameters.result;
}

void open_level(Address world, std::string_view map) {
  Call call = Call::on_library("GameplayStatics", "OpenLevel");
  call.with("WorldContextObject", world).with("LevelName", make_name(map)).with("bAbsolute", true).run();
}

std::optional<double> trace(Address world, const Vector& from, const Vector& to, Address ignored) {
  constexpr std::uint8_t kVisibility = 0;
  struct Hit {  // the beginning of FHitResult
    std::int32_t face;
    float share;
  };
  Call call = Call::on_library("KismetSystemLibrary", "LineTraceSingle");
  const std::int32_t count = ignored == 0 ? 0 : 1;
  call.with("WorldContextObject", world).with("Start", from).with("End", to).with("TraceChannel", kVisibility).with("bTraceComplex", false);
  call.with("ActorsToIgnore", ArrayView{count == 0 ? 0 : reinterpret_cast<Address>(&ignored), count, count}).with("bIgnoreSelf", true);
  if (!call.run() || !call.result<bool>()) return std::nullopt;
  const float share = call.result<Hit>("OutHit").share;
  if (!std::isfinite(share)) return std::nullopt;
  return std::clamp(static_cast<double>(share), 0.0, 1.0);
}

}  // namespace sos::engine
