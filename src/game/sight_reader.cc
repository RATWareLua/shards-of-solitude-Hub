#include "game/sight_reader.hh"

#include <array>
#include <cmath>

#include "engine/call.hh"
#include "engine/record.hh"
#include "engine/world.hh"

namespace sos::game {
namespace {

Point point(const engine::Vector& vector) { return {vector.x, vector.y, vector.z}; }

// The hat has no bone of its own: it goes on where the neck leads.
Point hat_over(const Point& neck, const Point& head) {
  constexpr double kHeight = 17;
  const double length = std::hypot(head.x - neck.x, head.y - neck.y, head.z - neck.z);
  if (length < 1) return {head.x, head.y, head.z + kHeight};
  const double share = kHeight / length;
  return {head.x + (head.x - neck.x) * share, head.y + (head.y - neck.y) * share, head.z + (head.z - neck.z) * share};
}

}  // namespace

SightFrame read_sight(engine::Address world, engine::Handle player, engine::Handle ghost) {
  SightFrame frame;
  const auto camera = engine::camera_of(world);
  if (!camera) return frame;
  frame.present = true;
  frame.camera = {point(camera->at), camera->look.pitch, camera->look.yaw, camera->look.roll, camera->field};
  if (engine::is_alive(player)) frame.player = point(engine::location_of(player.object));
  if (!engine::is_alive(ghost)) return frame;
  const engine::Address mesh = engine::Record(ghost.object).object("Mesh");
  if (mesh == 0) return frame;
  static const std::array<engine::Name, kBones> names = [] {
    std::array<engine::Name, kBones> made{};
    for (std::size_t i = 0; i < kBones; ++i) {
      if (!kBoneList[i].name.empty()) made[i] = engine::make_name(kBoneList[i].name);
    }
    return made;
  }();
  frame.ghost = true;
  for (std::size_t i = 0; i < kBones; ++i) {
    if (!kBoneList[i].name.empty()) frame.body[i] = point(engine::socket_location(mesh, names[i]));
  }
  frame.body[static_cast<std::size_t>(Bone::kHat)] = hat_over(frame.bone(Bone::kNeck), frame.bone(Bone::kHead));
  return frame;
}

}  // namespace sos::game
