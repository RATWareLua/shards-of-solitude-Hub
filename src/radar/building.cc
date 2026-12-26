#include "radar/building.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>

namespace sos::radar {
namespace {

using game::Point;

bool has_any(const std::string& name, std::span<const std::string_view> words) {
  return std::ranges::any_of(words, [&](std::string_view word) { return name.find(word) != std::string::npos; });
}

PieceKind kind_of(const std::string& name) {
  constexpr std::array<std::string_view, 2> kStairs{"stairsmetal", "_stairs"};
  constexpr std::array<std::string_view, 9> kWalls{"wall", "hall_", "column", "doorkit", "doorframe", "doorplate", "fence", "garagedoor", "gate_"};
  // Not a wall and not something one walks around: floors, roofs, and what hangs or lies.
  constexpr std::array<std::string_view, 27> kFlat{"floor", "ground", "roof", "ceiling", "pipe", "cable", "ventilation", "lamp", "beam", "construction", "cloth",
                                                   "trash", "spider", "rock", "catwalk", "plane", "light", "wire", "chain", "paper", "cube", "door", "frame",
                                                   "debris", "stairs", "water", "bracket"};
  if (has_any(name, kStairs)) return PieceKind::kStairs;
  if (name.find("spider") != std::string::npos) return PieceKind::kOther;
  if (name.find("handrail") != std::string::npos) return PieceKind::kRail;
  if (name.find("window") != std::string::npos) return PieceKind::kWindow;
  if (has_any(name, kWalls)) return PieceKind::kWall;
  return has_any(name, kFlat) ? PieceKind::kOther : PieceKind::kThing;
}

// As the engine turns a vector: roll, then pitch, then yaw.
Point turned(const Point& at, const Placement& placement) {
  constexpr double kDegree = 3.14159265358979323846 / 180;
  const double sp = std::sin(placement.pitch * kDegree);
  const double cp = std::cos(placement.pitch * kDegree);
  const double sy = std::sin(placement.yaw * kDegree);
  const double cy = std::cos(placement.yaw * kDegree);
  const double sr = std::sin(placement.roll * kDegree);
  const double cr = std::cos(placement.roll * kDegree);
  return {at.x * cp * cy + at.y * (sr * sp * cy - cr * sy) - at.z * (cr * sp * cy + sr * sy),
          at.x * cp * sy + at.y * (sr * sp * sy + cr * cy) + at.z * (cy * sr - cr * sp * sy), at.x * sp - at.y * sr * cp + at.z * cr * cp};
}

// The same name is given to panels, to whole rooms and to strips under the ceiling: the size tells them apart.
PieceKind checked(PieceKind kind, const Piece& piece) {
  constexpr double kThickest = 150;
  constexpr double kRoomSide = 300;
  constexpr double kTall = 150;
  const double height = piece.high - piece.low;
  switch (kind) {
    case PieceKind::kWall:
    case PieceKind::kWindow:
      if (piece.width > kRoomSide) return PieceKind::kRoom;
      return height < kTall || piece.width > kThickest ? PieceKind::kOther : kind;
    case PieceKind::kRail: return piece.width > 40 || piece.length < 30 ? PieceKind::kOther : kind;
    case PieceKind::kThing: return height < 45 || height > 420 || piece.width < 40 || piece.length > 800 ? PieceKind::kOther : kind;
    default: return kind;
  }
}

}  // namespace

Piece piece_of(std::string_view mesh, const Placement& placement) {
  std::string name(mesh);
  for (char& letter : name) letter = letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
  Piece piece{.kind = kind_of(name)};
  if (piece.kind == PieceKind::kOther) return piece;
  // The sides of the box on the plan go along the yaw of the piece.
  const Point along = turned({1, 0, 0}, {.yaw = placement.yaw});
  constexpr double kMost = std::numeric_limits<double>::max();
  Point least{kMost, kMost, kMost};
  Point most{-kMost, -kMost, -kMost};
  for (int corner = 0; corner < 8; ++corner) {
    const Point local{(placement.origin.x + ((corner & 1) != 0 ? 1 : -1) * placement.extent.x) * placement.scale.x,
                      (placement.origin.y + ((corner & 2) != 0 ? 1 : -1) * placement.extent.y) * placement.scale.y,
                      (placement.origin.z + ((corner & 4) != 0 ? 1 : -1) * placement.extent.z) * placement.scale.z};
    const Point at = turned(local, placement);
    const Point seen{at.x * along.x + at.y * along.y, at.y * along.x - at.x * along.y, at.z};
    least = {std::min(least.x, seen.x), std::min(least.y, seen.y), std::min(least.z, seen.z)};
    most = {std::max(most.x, seen.x), std::max(most.y, seen.y), std::max(most.z, seen.z)};
  }
  const double a = (least.x + most.x) / 2;
  const double b = (least.y + most.y) / 2;
  piece.low = placement.at.z + least.z;
  piece.high = placement.at.z + most.z;
  piece.middle = {placement.at.x + a * along.x - b * along.y, placement.at.y + a * along.y + b * along.x, (piece.low + piece.high) / 2};
  piece.length = most.x - least.x;
  piece.width = most.y - least.y;
  piece.x = along.x;
  piece.y = along.y;
  if (piece.width > piece.length) {
    std::swap(piece.width, piece.length);
    piece.x = -along.y;
    piece.y = along.x;
  }
  piece.kind = checked(piece.kind, piece);
  constexpr double kThinnest = 8;  // some walls are only a picture
  piece.width = std::max(piece.width, kThinnest);
  return piece;
}

}  // namespace sos::radar
