#include "game/cheats_engine.hh"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "engine/call.hh"
#include "engine/record.hh"
#include "engine/world.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Call;
using engine::Record;

constexpr std::uint8_t kWalking = 1;
constexpr std::uint8_t kStill = 0;  // no movement of its own: neither gravity nor steps

void set_movement(Address player, std::uint8_t mode) {
  Call(Record(player).object("CharacterMovement"), "SetMovementMode").with("NewMovementMode", mode).run();
}

void set_collision(Address player, bool on) { Call(player, "SetActorEnableCollision").with("bNewActorEnableCollision", on).run(); }

}  // namespace

void CheatsEngine::step() {
  const Address player = reader_.player();
  if (settings_.peaceful) {
    peace_.keep(reader_.world(), reader_.ghost(), player);
    peace_.keep_clones(reader_.clones());
  } else if (peaceful_) {
    peace_.undo();
  }
  peaceful_ = settings_.peaceful;
  if (player == 0) return;
  const Record data(player);
  if (settings_.immortal) {
    data.set_boolean("bCanBeDamaged", false);
    data.set_real("Health", data.real("Max Health"));
    protected_ = engine::handle_of(player);
  } else if (protected_.object != 0) {
    if (engine::is_alive(protected_)) Record(protected_.object).set_boolean("bCanBeDamaged", true);
    protected_ = {};
  }
  if (settings_.endless_stamina) {
    if (!data.set_real("Stamina", data.real("Max Stamina"))) data.set_integer("Stamina", data.integer("Max Stamina"));
  }
  if (settings_.endless_ammo && data.boolean("HaveStunPistol?")) {
    data.set_integer("CurrentMag", std::max(data.integer("MaxAmmoInCurrentMag"), 1));
    data.set_boolean("HaveStunBullet?", true);
  }
  keep_speed(player);
  keep_flying(player);
}

// The game changes the speed itself: a step, a run, a crouch. Every value of its own is a new base for the multiplier.
void CheatsEngine::keep_speed(Address player) {
  const Record movement(Record(player).object("CharacterMovement"));
  if (!movement.valid()) return;
  if (hurried_.object != movement.address()) {
    if (settings_.speed <= kMinSpeed) return;
    hurried_ = engine::handle_of(movement.address());
    our_speed_ = -1;
  }
  constexpr double kSame = 0.01;
  const double now = movement.real("MaxWalkSpeed");
  if (std::abs(now - our_speed_) > kSame) game_speed_ = now;
  our_speed_ = game_speed_ * static_cast<double>(settings_.speed);
  movement.set_real("MaxWalkSpeed", our_speed_);
  if (settings_.speed <= kMinSpeed) hurried_ = {};
}

// While the player flies, the physics of the game is off and the hub alone moves the player.
void CheatsEngine::keep_flying(Address player) {
  const bool flies = flying_.object == player && engine::is_alive(flying_);
  if (settings_.noclip) {
    if (!flies) set_collision(player, false);
    set_movement(player, kStill);
    flying_ = engine::handle_of(player);
  } else if (flying_.object != 0) {
    if (flies) {
      set_collision(player, true);
      set_movement(player, kWalking);  // in the air it turns into a fall
    }
    flying_ = {};
  }
}

void CheatsEngine::fly(const platform::FlightKeys& keys, double seconds) {
  if (!settings_.noclip || !engine::is_alive(flying_)) return;
  constexpr double kSpeed = 700;  // units per second
  constexpr double kFast = 2.5;
  constexpr double kLongestStep = 0.1;  // after a hitch the player does not jump away
  constexpr double kDegree = std::numbers::pi / 180;
  const engine::Rotation look = engine::view_of(flying_.object);
  const double pitch = look.pitch * kDegree;
  const double yaw = look.yaw * kDegree;
  const engine::Vector way{std::cos(pitch) * std::cos(yaw) * keys.forward - std::sin(yaw) * keys.right,
                           std::cos(pitch) * std::sin(yaw) * keys.forward + std::cos(yaw) * keys.right, std::sin(pitch) * keys.forward + keys.up};
  const double length = std::hypot(way.x, way.y, way.z);
  constexpr double kNothing = 0.001;
  if (length < kNothing) return;
  const double step = kSpeed * static_cast<double>(settings_.speed) * (keys.fast ? kFast : 1) * std::min(seconds, kLongestStep) / length;
  const engine::Vector at = engine::location_of(flying_.object);
  engine::move_to(flying_.object, {at.x + way.x * step, at.y + way.y * step, at.z + way.z * step});
}

void CheatsEngine::undo() {
  settings_ = {};
  step();
}

}  // namespace sos::game
