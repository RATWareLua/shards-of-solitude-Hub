#pragma once
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/building.hh"
#include "radar/floor_grid.hh"
#include "radar/floor_map.hh"
#include "radar/line.hh"

namespace sos::radar {

// A line of many parts.
struct Contour {
  std::vector<game::Point> points;
  bool closed = false;
};

// The rooms of one storey. Their shape comes from the floor and not from the pieces of the building: those overlap, stick
// out and leave gaps, and the floor ends exactly where one cannot go on. So every room is closed, and a wall has an opening
// only where one can walk through it.
struct Rooms {
  std::vector<std::vector<game::Point>> outlines;  // closed; a hole is an outline too
  std::vector<Contour> walls;                      // through the middle of the walls
  std::vector<Piece> solid;                        // between two walls that are close to each other
  std::vector<Contour> windows;
  std::vector<Contour> rails;                      // the floor ends over a deeper one
};

struct RoomParts {
  Area area;
  const FloorGrid& floor;
  std::span<const FloorGrid* const> below;  // the floors of the storeys under this one
  std::span<const Piece> walls;             // cut where there is a doorway
  std::span<const Piece> windows;           // also cut
  std::span<const Piece> things;            // what stands on the floor
  std::span<const Piece> whole_rooms;
  std::span<const Line> rails;
  std::span<const Line> openings;           // where the floor goes on to another storey
  std::span<const Line> doors;              // closed leaves, from the hinge to the other edge
};
[[nodiscard]] Rooms outline_rooms(const RoomParts& parts);

}  // namespace sos::radar
