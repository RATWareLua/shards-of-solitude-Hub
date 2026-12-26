#include "radar/floor_grid.hh"

#include <algorithm>
#include <cmath>

namespace sos::radar {
namespace {

using game::Point;

constexpr float kNoFloor = -1e9F;
constexpr float kFar = 1e6F;

}  // namespace

void spread_distance(std::vector<float>& cells, int width, int height) {
  constexpr float kSide = 1.0F;
  constexpr float kCorner = 1.4142F;
  const auto at = [&](int x, int y) -> float& { return cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)]; };
  const auto take = [&](float& cell, int x, int y, float step) {
    if (x >= 0 && y >= 0 && x < width && y < height) cell = std::min(cell, at(x, y) + step);
  };
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float& cell = at(x, y);
      take(cell, x - 1, y, kSide);
      take(cell, x, y - 1, kSide);
      take(cell, x - 1, y - 1, kCorner);
      take(cell, x + 1, y - 1, kCorner);
    }
  }
  for (int y = height - 1; y >= 0; --y) {
    for (int x = width - 1; x >= 0; --x) {
      float& cell = at(x, y);
      take(cell, x + 1, y, kSide);
      take(cell, x, y + 1, kSide);
      take(cell, x + 1, y + 1, kCorner);
      take(cell, x - 1, y + 1, kCorner);
    }
  }
}

FloorGrid::FloorGrid(const Area& area, double cell)
    : area_(area), cell_(cell), columns_(std::max(static_cast<int>(area.width() / cell) + 1, 1)), rows_(std::max(static_cast<int>(area.height() / cell) + 1, 1)) {
  constexpr int kMost = 8192;
  columns_ = std::min(columns_, kMost);
  rows_ = std::min(rows_, kMost);
  heights_.assign(static_cast<std::size_t>(columns_) * static_cast<std::size_t>(rows_), kNoFloor);
}

void FloorGrid::add(const Point& a, const Point& b, const Point& c) {
  const double turn = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  if (std::abs(turn) < 1e-6) return;
  const auto row_of = [&](double x) { return static_cast<int>(std::floor((x - area_.min_x) / cell_)); };
  const auto column_of = [&](double y) { return static_cast<int>(std::floor((y - area_.min_y) / cell_)); };
  const int top = std::max(row_of(std::min({a.x, b.x, c.x})), 0);
  const int bottom = std::min(row_of(std::max({a.x, b.x, c.x})), rows_ - 1);
  const int left = std::max(column_of(std::min({a.y, b.y, c.y})), 0);
  const int right = std::min(column_of(std::max({a.y, b.y, c.y})), columns_ - 1);
  for (int row = top; row <= bottom; ++row) {
    for (int column = left; column <= right; ++column) {
      const double x = area_.min_x + (row + 0.5) * cell_;
      const double y = area_.min_y + (column + 0.5) * cell_;
      const double to_c = ((b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x)) / turn;
      const double to_b = ((x - a.x) * (c.y - a.y) - (y - a.y) * (c.x - a.x)) / turn;
      constexpr double kEdge = -1e-6;
      if (to_b < kEdge || to_c < kEdge || to_b + to_c > 1 - kEdge) continue;
      const auto height = static_cast<float>(a.z + (b.z - a.z) * to_b + (c.z - a.z) * to_c);
      float& cell = heights_[static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_) + static_cast<std::size_t>(column)];
      cell = std::max(cell, height);
    }
  }
}

void FloorGrid::measure() {
  distances_.resize(heights_.size());
  std::ranges::transform(heights_, distances_.begin(), [](float height) { return height == kNoFloor ? kFar : 0.0F; });
  spread_distance(distances_, columns_, rows_);
}

std::optional<std::size_t> FloorGrid::index(const Point& at) const {
  const double row = (at.x - area_.min_x) / cell_;
  const double column = (at.y - area_.min_y) / cell_;
  if (row < 0 || column < 0 || row >= rows_ || column >= columns_) return std::nullopt;
  return static_cast<std::size_t>(row) * static_cast<std::size_t>(columns_) + static_cast<std::size_t>(column);
}

double FloorGrid::distance(const Point& at) const {
  const auto cell = index(at);
  return cell && !distances_.empty() ? distances_[*cell] * cell_ : kFar;
}

std::optional<double> FloorGrid::height(const Point& at) const {
  const auto cell = index(at);
  if (!cell || heights_[*cell] == kNoFloor) return std::nullopt;
  return heights_[*cell];
}

}  // namespace sos::radar
