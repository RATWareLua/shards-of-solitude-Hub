#pragma once
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "game/state.hh"

// The level is put together from ready pieces: panels of walls, windows, flights of stairs. Here a piece becomes a
// rectangle on the plan.
namespace sos::radar {

enum class PieceKind : std::uint8_t {
  kOther,   // floors, roofs, pipes, lamps
  kWall,
  kWindow,
  kRail,
  kStairs,
  kRoom,    // a whole room in one piece: only the floor tells where its walls are
  kThing,   // stands on the floor: a machine, a rack, a crate
};

// How the engine keeps a static mesh in the level.
struct Placement {
  game::Point at;
  double pitch = 0;  // degrees
  double yaw = 0;
  double roll = 0;
  game::Point scale{1, 1, 1};
  game::Point origin;  // the middle of the mesh before it is moved, turned and scaled
  game::Point extent;  // half of its size
};

// A box that stands upright. Its long side goes along (x, y).
struct Piece {
  PieceKind kind = PieceKind::kOther;
  game::Point middle;
  double x = 1;
  double y = 0;
  double length = 0;
  double width = 0;
  double low = 0;  // heights of its bottom and top
  double high = 0;

  // A point on the plan: shares of half of the length and of the width, -1 to 1.
  [[nodiscard]] game::Point at(double along, double across) const {
    const double a = along * length / 2;
    const double b = across * width / 2;
    return {middle.x + x * a - y * b, middle.y + y * a + x * b, middle.z};
  }
};

// `mesh` is the name of the static mesh in the game.
[[nodiscard]] Piece piece_of(std::string_view mesh, const Placement& placement);

}  // namespace sos::radar
