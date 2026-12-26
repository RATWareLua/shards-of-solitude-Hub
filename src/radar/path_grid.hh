#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/nav_mesh.hh"

namespace sos::radar {

// The walkable floor of a level in small squares, every storey with heights of its own. Ways over it keep to the middle of
// the passages, and every point of a way lies on the floor.
class PathGrid {
 public:
  static constexpr double kCell = 20;  // units
  static constexpr int kNone = -1;

  explicit PathGrid(const NavMesh& mesh);

  [[nodiscard]] std::size_t size() const { return cells_.size(); }
  [[nodiscard]] game::Point at(int cell) const;
  // The cell somebody stands on or near to.
  [[nodiscard]] int under(const game::Point& walker) const;
  // From where one could reach a thing that lies on the floor, on a table or on a shelf: the nearest cells in every direction,
  // the nearest first. The floor behind the wall is among them too.
  [[nodiscard]] std::vector<int> around(const game::Point& thing) const;
  // All cells of the floor under such a thing, not farther than so many squares.
  [[nodiscard]] std::vector<int> beside(const game::Point& thing, int rings) const;
  // Cells of one island are joined with each other.
  [[nodiscard]] bool joined(int a, int b) const { return cell(a).island == cell(b).island; }
  // The cell of the island of `from` that is the nearest one to a place.
  [[nodiscard]] int nearest(int from, const game::Point& to) const;
  // From the middle of a cell to the edge of the floor, units.
  [[nodiscard]] double clearance(int cell) const { return static_cast<double>(this->cell(cell).edge); }

 private:
  friend class PathField;
  static constexpr std::size_t kSides = 8;
  struct Cell {
    int x = 0;
    int y = 0;
    float z = 0;
    float edge = 0;   // to the edge of the floor
    float widest = 0;  // the same in the middle of this passage
    int island = 0;
    std::array<int, kSides> next{};  // the neighbours, kNone: the floor ends there
  };

  [[nodiscard]] const Cell& cell(int index) const { return cells_[static_cast<std::size_t>(index)]; }
  void lay(const NavMesh& mesh);
  void join();
  void measure();
  void widen();
  void number_islands();
  // The cell of a column whose height is the closest one, not farther than `reach`.
  [[nodiscard]] int find(int x, int y, double z, double reach) const;
  // On the floor in height, moved a little along the neighbours: `cell` is where the point was before.
  [[nodiscard]] int follow(int cell, const game::Point& to) const;
  // `exact`: heights of the real floor by cell, where they are known.
  [[nodiscard]] double height(int cell, const game::Point& at, std::span<const float> exact) const;

  std::vector<Cell> cells_;  // by x, y and z
};

// All ways to one goal at once: from every cell the next one on the way. A locked door is walked through only when there is
// no other way, and one that nothing opens even less.
class PathField {
 public:
  PathField(const PathGrid& grid, int goal, std::span<const game::Door> doors);

  struct Path {
    std::vector<game::Point> points;  // from the player to the goal in equal steps; empty: there is no way
    std::vector<int> cells;           // under them
    bool open = true;                 // no locked door on it
  };
  [[nodiscard]] Path from(const PathGrid& grid, int cell, double step, std::span<const float> exact = {}) const;
  // There is a way from this cell to the goal, and no locked door stands on it.
  [[nodiscard]] bool is_open_from(int cell) const;

 private:
  std::vector<int> next_;
  std::vector<bool> locked_;
  int goal_ = PathGrid::kNone;
};

}  // namespace sos::radar
