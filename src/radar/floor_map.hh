#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "game/state.hh"

// Geometry of the map: the level from above, north is +X of the game, east is +Y.
namespace sos::radar {

// A rectangle of the level, in units of the game (1 cm).
struct Area {
  double min_x = 0;
  double min_y = 0;
  double max_x = 0;
  double max_y = 0;

  [[nodiscard]] constexpr double width() const { return max_y - min_y; }   // of the picture
  [[nodiscard]] constexpr double height() const { return max_x - min_x; }  // of the picture
  [[nodiscard]] constexpr bool empty() const { return width() <= 0 || height() <= 0; }
  friend bool operator==(const Area&, const Area&) = default;
};

// A place in the picture: 0 to 1 from the left and from the top.
struct Spot {
  double u = 0;
  double v = 0;
};
[[nodiscard]] constexpr Spot spot_of(const Area& area, const game::Point& at) {
  return {(at.y - area.min_y) / area.width(), (area.max_x - at.x) / area.height()};
}

// The rectangle that holds the points with a margin. Empty without points. Points far from the rest are left out: the
// game keeps rooms for its scenes hundreds of metres away from the factory.
[[nodiscard]] Area area_around(std::span<const game::Point> points, double margin);

// One floor from above. Pixels are RGBA, row by row from the top; without a picture they are empty.
struct FloorMap {
  Area area;
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;
};

// The factory: two deep halls, a flooded basement between them, and the main floor over it all.
enum class Storey : std::uint8_t { kHalls, kBasement, kMain };
inline constexpr std::size_t kStoreys = 3;
inline constexpr double kBasementFrom = 230;
inline constexpr double kMainFrom = 480;
[[nodiscard]] constexpr Storey storey_of(const game::Point& at) {
  return at.z < kBasementFrom ? Storey::kHalls : at.z < kMainFrom ? Storey::kBasement : Storey::kMain;
}

// The engine hides whatever is far from the camera, so a floor is photographed in square tiles and put together.
struct Tiles {
  Area area;  // of all the tiles, along the lines of the grid
  int columns = 0;
  int rows = 0;

  [[nodiscard]] int count() const { return columns * rows; }
};
inline constexpr double kTileSide = 2000;  // units of the game
inline constexpr int kTilePixels = 256;
[[nodiscard]] Tiles tiles_over(const Area& area);
// The middle of a tile. They go row by row from the top left corner of the picture.
[[nodiscard]] game::Point middle_of(const Tiles& tiles, int tile);
// Is there anything painted in this tile of the picture?
[[nodiscard]] bool has_floor(const FloorMap& map, const Tiles& tiles, int tile);
// Copies the pixels of a tile to its place in the picture of the whole floor.
void put_tile(const Tiles& tiles, int tile, std::span<const std::uint8_t> pixels, std::span<std::uint8_t> picture);
// How bright a pixel of the engine is.
[[nodiscard]] std::uint8_t brightness_of(std::uint32_t color);

}  // namespace sos::radar
