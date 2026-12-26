#include "radar/floor_map.hh"

#include <algorithm>
#include <cmath>

namespace sos::radar {

namespace {

double median(std::span<const game::Point> points, double game::Point::* axis) {
  std::vector<double> values;
  for (const game::Point& point : points) values.push_back(point.*axis);
  const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
  std::ranges::nth_element(values, middle);
  return *middle;
}

}  // namespace

Area area_around(std::span<const game::Point> points, double margin) {
  constexpr double kFactory = 12000;  // nothing of the factory is farther from its middle
  if (points.empty()) return {};
  const double x = median(points, &game::Point::x);
  const double y = median(points, &game::Point::y);
  Area area{x, y, x, y};
  for (const game::Point& point : points) {
    if (std::abs(point.x - x) > kFactory || std::abs(point.y - y) > kFactory) continue;
    area.min_x = std::min(area.min_x, point.x);
    area.min_y = std::min(area.min_y, point.y);
    area.max_x = std::max(area.max_x, point.x);
    area.max_y = std::max(area.max_y, point.y);
  }
  return {area.min_x - margin, area.min_y - margin, area.max_x + margin, area.max_y + margin};
}

Tiles tiles_over(const Area& area) {
  if (area.empty()) return {};
  const auto down = [](double at) { return std::floor(at / kTileSide) * kTileSide; };
  const auto up = [](double at) { return std::ceil(at / kTileSide) * kTileSide; };
  const Area whole{down(area.min_x), down(area.min_y), up(area.max_x), up(area.max_y)};
  const auto count = [](double length) { return static_cast<int>(std::lround(length / kTileSide)); };
  return {whole, count(whole.width()), count(whole.height())};
}

game::Point middle_of(const Tiles& tiles, int tile) {
  return {tiles.area.max_x - (tile / tiles.columns + 0.5) * kTileSide, tiles.area.min_y + (tile % tiles.columns + 0.5) * kTileSide, 0};
}

bool has_floor(const FloorMap& map, const Tiles& tiles, int tile) {
  constexpr auto kSide = static_cast<std::size_t>(kTilePixels);
  const auto width = static_cast<std::size_t>(map.width);
  const std::size_t start = static_cast<std::size_t>(tile / tiles.columns) * kSide * width + static_cast<std::size_t>(tile % tiles.columns) * kSide;
  if (tile >= tiles.count() || map.pixels.size() != static_cast<std::size_t>(tiles.count()) * kSide * kSide) return false;
  for (std::size_t row = 0; row < kSide; ++row) {
    const auto line = std::span(map.pixels).subspan(start + row * width, kSide);
    if (std::ranges::any_of(line, [](std::uint32_t pixel) { return pixel != 0; })) return true;
  }
  return false;
}

void put_tile(const Tiles& tiles, int tile, std::span<const std::uint8_t> pixels, std::span<std::uint8_t> picture) {
  constexpr auto kSide = static_cast<std::size_t>(kTilePixels);
  const std::size_t stride = static_cast<std::size_t>(tiles.columns) * kSide;
  const std::size_t start = static_cast<std::size_t>(tile / tiles.columns) * kSide * stride + static_cast<std::size_t>(tile % tiles.columns) * kSide;
  if (tile >= tiles.count() || pixels.size() != kSide * kSide || picture.size() != static_cast<std::size_t>(tiles.count()) * kSide * kSide) return;
  for (std::size_t row = 0; row < kSide; ++row) {
    std::ranges::copy(pixels.subspan(row * kSide, kSide), picture.begin() + static_cast<std::ptrdiff_t>(start + row * stride));
  }
}

std::uint8_t brightness_of(std::uint32_t color) {
  return static_cast<std::uint8_t>(((color & 0xFFU) * 29 + ((color >> 8) & 0xFFU) * 150 + ((color >> 16) & 0xFFU) * 77) >> 8);
}

}  // namespace sos::radar
