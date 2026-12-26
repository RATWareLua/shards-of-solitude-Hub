#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/building.hh"
#include "radar/floor_map.hh"
#include "radar/nav_mesh.hh"
#include "radar/room_outline.hh"

namespace sos::radar {

// A flight of stairs, from its lowest step to the highest.
struct Flight {
  game::Point bottom;
  game::Point top;
  double width = 0;
};

// One storey of the level as an architect draws it.
struct FloorPlan {
  Area area;
  std::vector<game::Point> vertices;
  std::vector<std::uint32_t> triangles;  // of the floor, three vertices each
  Rooms rooms;
  std::vector<Flight> flights;
};

// The place where one walks from one storey to another.
struct Stairs {
  game::Point at;
  Storey lower = Storey::kHalls;
  Storey upper = Storey::kMain;
};

struct LevelPlan {
  std::array<FloorPlan, kStoreys> floors;  // by Storey
  std::vector<Stairs> stairs;

  [[nodiscard]] const FloorPlan& of(Storey storey) const { return floors[static_cast<std::size_t>(storey)]; }
  // Stairs of the halls are as high as the basement: only the place tells them apart.
  [[nodiscard]] Storey storey_at(const game::Point& at) const;
};

// Leaves out what cannot be walked to: tops of crates, roofs, streets behind the fence. A separate piece of floor stays
// when one of the landmarks (the player, items) is on it. The walls end at the doors.
[[nodiscard]] LevelPlan make_plan(const NavMesh& mesh, std::span<const game::Point> landmarks, std::span<const Piece> pieces, std::span<const game::Door> doors = {});

// Paints the floor of the plan: `photo` (brightness, as large as `map`, or empty) shows through, the floor is darker by its
// edges and where something stands on it. The picture is grey, its colour is given when it is drawn. Outside of the floor it is transparent.
void paint_floor(const FloorPlan& plan, std::span<const std::uint8_t> photo, FloorMap& map);

}  // namespace sos::radar
