#include "game/door_reader.hh"

#include <algorithm>
#include <array>

#include "engine/record.hh"
#include "radar/door_leaf.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Record;
using engine::Vector;

struct Kind {
  std::string_view class_name;
  std::string_view leaf;  // the field with the part that turns
};
constexpr std::array<Kind, 4> kKinds{{
    {"BP_DoorOpen_C", "Door_SM"},
    {"BP_DoorOpenGlass_C", "Door_SM"},
    {"BP_DoorOpenKey_C", "Door_SM"},
    {"BP_PadlockWithDoor_C", "Door"},
}};

Point point(const Vector& vector) { return {vector.x, vector.y, vector.z}; }

radar::Placement placement_of(const Record& component) {
  const Vector turn = component.vector("RelativeRotation");  // pitch, yaw, roll
  return {.at = point(component.vector("RelativeLocation")), .pitch = turn.x, .yaw = turn.y, .roll = turn.z, .scale = point(component.vector("RelativeScale3D"))};
}

// As the scripts of the doors decide when somebody wants to go through.
Lock lock_of(const Record& door, std::string_view class_name) {
  if (class_name == "BP_PadlockWithDoor_C") return door.boolean("IsPadlockUnlocked?") ? Lock::kNone : Lock::kKey;
  if (class_name != "BP_DoorOpenKey_C") return door.boolean("LockBroken?") ? Lock::kBroken : Lock::kNone;
  if (door.boolean("DoorOpen?") || door.boolean("ShouldBeOpen?")) return Lock::kNone;
  return key_of(door.address()) != 0 ? Lock::kKey : Lock::kBroken;
}

}  // namespace

void DoorReader::add(Address actor, std::string_view class_name) {
  const auto kind = std::ranges::find(kKinds, class_name, &Kind::class_name);
  if (kind == kKinds.end()) return;
  const Record door(actor);
  const Record root(door.object("RootComponent"));
  const Record leaf(door.object(kind->leaf));
  const Record mesh(leaf.object("StaticMesh"));
  if (!root.valid() || !mesh.valid()) return;
  const engine::Bounds bounds = mesh.bounds("ExtendedBounds");
  Hung hung{.leaf = engine::handle_of(leaf.address()), .doorway = placement_of(root), .mesh = placement_of(leaf), .lock = lock_of(door, class_name), .id = actor};
  hung.mesh.origin = point(bounds.origin);
  hung.mesh.extent = point(bounds.extent);
  doors_.push_back(hung);
}

void DoorReader::read(std::vector<Door>& doors) const {
  doors.clear();
  for (const Hung& hung : doors_) {
    if (!engine::is_alive(hung.leaf)) continue;
    radar::Placement mesh = hung.mesh;
    mesh.yaw = Record(hung.leaf.object).vector("RelativeRotation").y;
    Door door = radar::door_of(hung.doorway, mesh);
    door.lock = hung.lock;
    door.id = hung.id;
    doors.push_back(door);
  }
}

int key_of(Address key_door) {
  const Record door(key_door);
  if (door.boolean("ShouldBeOpen?")) return 0;
  return door.boolean("NeedKey01?") ? 1 : door.boolean("NeedKey02?") ? 2 : 0;
}

}  // namespace sos::game
