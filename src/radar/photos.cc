#include "radar/photos.hh"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <system_error>
#include <utility>

namespace sos::radar {
namespace {

constexpr std::size_t kTileBytes = static_cast<std::size_t>(kTilePixels) * kTilePixels;
constexpr std::uint32_t kMagic = 0x4D536F53;  // "SoSM"
constexpr std::uint32_t kFormat = 1;
constexpr std::uint32_t kMostTiles = 512;

struct Header {
  std::uint32_t magic = kMagic;
  std::uint32_t format = kFormat;
  std::uint32_t build = 0;
  std::uint32_t tiles = 0;
};

struct Entry {
  std::int32_t storey = 0;
  std::int32_t x = 0;
  std::int32_t y = 0;
};

template <typename T>
bool read(std::ifstream& file, T& value) {
  return static_cast<bool>(file.read(reinterpret_cast<char*>(&value), sizeof(T)));
}

template <typename T>
void write(std::ofstream& file, const T& value) {
  file.write(reinterpret_cast<const char*>(&value), sizeof(T));
}

}  // namespace

TilePlace place_of(Storey storey, const Tiles& tiles, int tile) {
  const game::Point middle = middle_of(tiles, tile);
  return {storey, static_cast<int>(std::floor(middle.x / kTileSide)), static_cast<int>(std::floor(middle.y / kTileSide))};
}

const Photos::Tile* Photos::find(const TilePlace& place) const {
  const auto found = tiles_.find(place);
  return found == tiles_.end() ? nullptr : &found->second;
}

void Photos::put(const TilePlace& place, Tile tile) {
  constexpr std::uint8_t kBlack = 3;
  if (tile.size() != kTileBytes || std::ranges::none_of(tile, [](std::uint8_t pixel) { return pixel > kBlack; })) return;
  tiles_.insert_or_assign(place, std::move(tile));
}

bool Photos::load(const std::filesystem::path& file, std::uint32_t build) {
  std::ifstream input(file, std::ios::binary);
  Header header;
  if (!input || !read(input, header) || header.magic != kMagic || header.format != kFormat || header.build != build || header.tiles > kMostTiles) return false;
  std::map<TilePlace, Tile> tiles;
  for (std::uint32_t i = 0; i < header.tiles; ++i) {
    Entry entry;
    Tile tile(kTileBytes);
    if (!read(input, entry) || entry.storey < 0 || entry.storey >= static_cast<std::int32_t>(kStoreys)) return false;
    if (!input.read(reinterpret_cast<char*>(tile.data()), static_cast<std::streamsize>(tile.size()))) return false;
    tiles.insert_or_assign({static_cast<Storey>(entry.storey), entry.x, entry.y}, std::move(tile));
  }
  tiles_ = std::move(tiles);
  return true;
}

bool Photos::save(const std::filesystem::path& file, std::uint32_t build) const {
  if (tiles_.empty() || tiles_.size() > kMostTiles) return false;
  std::error_code problem;
  std::filesystem::create_directories(file.parent_path(), problem);
  // Written aside first: a file that was cut off halfway must not take the place of a good one.
  std::filesystem::path part = file;
  part += ".part";
  {
    std::ofstream output(part, std::ios::binary | std::ios::trunc);
    write(output, Header{.build = build, .tiles = static_cast<std::uint32_t>(tiles_.size())});
    for (const auto& [place, tile] : tiles_) {
      write(output, Entry{static_cast<std::int32_t>(place.storey), place.x, place.y});
      output.write(reinterpret_cast<const char*>(tile.data()), static_cast<std::streamsize>(tile.size()));
    }
    output.flush();
    if (!output) return false;
  }
  std::filesystem::rename(part, file, problem);
  return !problem;
}

std::vector<FloorMap> paint_level(const LevelPlan& plan, const Photos& photos) {
  std::vector<FloorMap> floors;
  for (std::size_t storey = 0; storey < kStoreys; ++storey) {
    const Tiles tiles = tiles_over(plan.floors[storey].area);
    std::vector<std::uint8_t> photo(photos.size() == 0 ? 0 : static_cast<std::size_t>(tiles.count()) * kTileBytes);
    for (int tile = 0; !photo.empty() && tile < tiles.count(); ++tile) {
      if (const Photos::Tile* taken = photos.find(place_of(static_cast<Storey>(storey), tiles, tile)); taken != nullptr) put_tile(tiles, tile, *taken, photo);
    }
    FloorMap map{tiles.area, tiles.columns * kTilePixels, tiles.rows * kTilePixels, {}};
    paint_floor(plan.floors[storey], photo, map);
    floors.push_back(std::move(map));
  }
  return floors;
}

std::vector<Shot> missing_shots(const LevelPlan& plan, const std::vector<FloorMap>& floors, const Photos& photos) {
  std::vector<Shot> shots;
  for (std::size_t storey = 0; storey < std::min(kStoreys, floors.size()); ++storey) {
    const Tiles tiles = tiles_over(plan.floors[storey].area);
    for (int tile = 0; tile < tiles.count(); ++tile) {
      const TilePlace place = place_of(static_cast<Storey>(storey), tiles, tile);
      if (has_floor(floors[storey], tiles, tile) && photos.find(place) == nullptr) shots.push_back({place, middle_of(tiles, tile)});
    }
  }
  return shots;
}

}  // namespace sos::radar
