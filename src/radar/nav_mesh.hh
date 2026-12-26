#pragma once
#include <array>
#include <cstddef>
#include <vector>

#include "game/state.hh"

namespace sos::radar {

// The walkable floor of a level as the engine keeps it for path finding: convex polygons joined by passages.
struct NavMesh {
  static constexpr std::size_t kMaxCorners = 6;

  struct Polygon {
    std::array<game::Point, kMaxCorners> corners{};
    int count = 0;
  };
  // The part of an edge through which one walks into another polygon. Edge i goes from corner i to the next one.
  struct Passage {
    int polygon = 0;
    int edge = 0;
    double from = 0;  // shares of the edge
    double to = 1;
    int target = 0;
  };

  std::vector<Polygon> polygons;
  std::vector<Passage> passages;
};

}  // namespace sos::radar
