#include "radar/door_leaf.hh"

#include <cmath>

namespace sos::radar {
namespace {

using game::Point;

constexpr double kDegree = 3.14159265358979323846 / 180;

double length(const Point& a, const Point& b) { return std::hypot(b.x - a.x, b.y - a.y); }

// A point of a part of the door as the whole sees it.
Point placed(const Point& local, const Placement& part) {
  const double x = local.x * part.scale.x;
  const double y = local.y * part.scale.y;
  const double sine = std::sin(part.yaw * kDegree);
  const double cosine = std::cos(part.yaw * kDegree);
  return {part.at.x + x * cosine - y * sine, part.at.y + x * sine + y * cosine, part.at.z + local.z * part.scale.z};
}

}  // namespace

game::Door door_of(const Placement& doorway, const Placement& leaf) {
  const bool along_x = leaf.extent.x > leaf.extent.y;
  const double middle = along_x ? leaf.origin.x : leaf.origin.y;
  const double end = middle + std::copysign(along_x ? leaf.extent.x : leaf.extent.y, middle);
  const auto on_leaf = [&](double along) {
    const Point local = along_x ? Point{along, leaf.origin.y, 0} : Point{leaf.origin.x, along, 0};
    return placed(placed(local, leaf), doorway);
  };
  game::Door door{.hinge = on_leaf(0), .edge = on_leaf(end)};
  // The hinge is at one side of the doorway, so the closed leaf reaches from it over the middle.
  const double x = std::cos(doorway.yaw * kDegree);
  const double y = std::sin(doorway.yaw * kDegree);
  const double to_middle = (doorway.at.x - door.hinge.x) * x + (doorway.at.y - door.hinge.y) * y;
  const double reach = std::copysign(length(door.hinge, door.edge), to_middle);
  door.sill = {door.hinge.x + x * reach, door.hinge.y + y * reach, door.hinge.z};
  return door;
}

bool is_open(const game::Door& door) {
  constexpr double kShakes = 0.2;  // of its length
  return length(door.sill, door.edge) > kShakes * length(door.hinge, door.sill);
}

Threshold threshold_of(const game::Door& door, double spare) {
  const double wide = length(door.hinge, door.sill);
  if (wide == 0) return {door.hinge, door.sill};
  const double x = (door.sill.x - door.hinge.x) / wide * spare;
  const double y = (door.sill.y - door.hinge.y) / wide * spare;
  return {{door.hinge.x - x, door.hinge.y - y, door.hinge.z}, {door.sill.x + x, door.sill.y + y, door.sill.z}};
}

}  // namespace sos::radar
