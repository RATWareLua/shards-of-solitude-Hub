#pragma once
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <vector>

#include "game/state.hh"
#include "radar/floor_map.hh"
#include "radar/floor_plan.hh"

namespace sos::radar {

// A square of the grid that covers every level: the same one on every visit, however large the map comes out.
struct TilePlace {
  Storey storey = Storey::kMain;
  int x = 0;
  int y = 0;
  friend auto operator<=>(const TilePlace&, const TilePlace&) = default;
};
[[nodiscard]] TilePlace place_of(Storey storey, const Tiles& tiles, int tile);

// Photos of a level from above. Taking one stops the game for a moment, so they are kept in a file for the next visit.
class Photos {
 public:
  using Tile = std::vector<std::uint8_t>;  // brightness, row by row

  [[nodiscard]] std::size_t size() const { return tiles_.size(); }
  [[nodiscard]] const Tile* find(const TilePlace& place) const;
  // A black one shows nothing and is not kept.
  void put(const TilePlace& place, Tile tile);

  // `build` tells one version of the game from another: its levels may differ. false: nothing was read or written.
  bool load(const std::filesystem::path& file, std::uint32_t build);
  [[nodiscard]] bool save(const std::filesystem::path& file, std::uint32_t build) const;

 private:
  std::map<TilePlace, Tile> tiles_;
};

// Pictures of all storeys, by Storey. The photos there are show through the plan.
[[nodiscard]] std::vector<FloorMap> paint_level(const LevelPlan& plan, const Photos& photos);

struct Shot {
  TilePlace place;
  game::Point middle;
};
// The tiles with a floor that have no photo yet.
[[nodiscard]] std::vector<Shot> missing_shots(const LevelPlan& plan, const std::vector<FloorMap>& floors, const Photos& photos);

}  // namespace sos::radar
