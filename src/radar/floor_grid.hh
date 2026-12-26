#pragma once
#include <cstddef>
#include <optional>
#include <vector>

#include "game/state.hh"
#include "radar/floor_map.hh"

namespace sos::radar {

// The walkable floor of one storey in small squares: is there a floor at a place, how high is it, how far is the nearest one.
class FloorGrid {
 public:
  FloorGrid(const Area& area, double cell);

  void add(const game::Point& a, const game::Point& b, const game::Point& c);
  // After the last triangle.
  void measure();

  [[nodiscard]] bool has(const game::Point& at) const { return distance(at) <= 0; }
  // To the nearest floor, 0 on it. Outside of the grid it is very far.
  [[nodiscard]] double distance(const game::Point& at) const;
  [[nodiscard]] std::optional<double> height(const game::Point& at) const;

 private:
  [[nodiscard]] std::optional<std::size_t> index(const game::Point& at) const;

  Area area_;
  double cell_;
  int columns_;  // along Y
  int rows_;     // along X
  std::vector<float> heights_;
  std::vector<float> distances_;
};

// For every cell the distance to the nearest one that is 0, in cells. `far` where there is none.
void spread_distance(std::vector<float>& cells, int width, int height);

}  // namespace sos::radar
