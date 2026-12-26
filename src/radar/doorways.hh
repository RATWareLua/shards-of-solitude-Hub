#pragma once
#include <cstdint>
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/nav_mesh.hh"

namespace sos::radar {

// Finds the locked doors on the way to things. The walkable floor goes on under a locked door, so the engine itself leads
// right through it.
class Doorways {
 public:
  explicit Doorways(const NavMesh& mesh);

  // For each goal the locked doors on the way with the fewest of them, the nearest to the player first. Things that lie
  // outside of the main floor are left out.
  [[nodiscard]] std::vector<game::Barrier> find(const game::Point& from, std::span<const game::Door> doors, std::span<const game::Object> goals) const;

 private:
  struct Gate {  // where one walks from one polygon into another
    game::Point middle;
    int from = 0;
    int to = 0;
  };

  [[nodiscard]] int polygon_at(const game::Point& at) const;

  std::vector<NavMesh::Polygon> polygons_;
  std::vector<bool> main_;  // is this polygon a part of the largest floor
  std::vector<Gate> gates_;
  std::vector<std::vector<int>> gates_of_;  // the ways out of a polygon
};

}  // namespace sos::radar
