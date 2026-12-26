#include "game/nav_mesh_reader.hh"

#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_map>

#include "engine/layout.hh"
#include "platform/process_memory.hh"

namespace sos::game {
namespace {

using engine::Address;
using platform::read_or;
namespace layout = engine::layout;

// Structures of Detour as Unreal 5.6 builds it: coordinates are doubles.
struct Tile {
  std::uint32_t salt = 0;
  std::uint32_t free_links = 0;
  Address header = 0;
  Address polygons = 0;
  Address vertices = 0;
  Address links = 0;
  Address details = 0;
  std::uint8_t unused[0x50]{};
  Address extra_links = 0;  // added while the game runs
  std::int32_t extra_count = 0;
  std::int32_t extra_capacity = 0;
  std::uint8_t rest[0x18]{};
};
static_assert(sizeof(Tile) == layout::kDetourTileSize);

struct Polygon {
  std::uint32_t first_link = 0;
  std::uint16_t vertices[radar::NavMesh::kMaxCorners]{};
  std::uint16_t neighbours[radar::NavMesh::kMaxCorners]{};  // of the same tile, counted from 1; 0: a border
  std::uint16_t flags = 0;
  std::uint8_t count = 0;
  std::uint8_t area_and_type = 0;
};
static_assert(sizeof(Polygon) == 32);
constexpr std::uint16_t kOtherTile = 0x8000;

struct Link {
  std::uint64_t target = 0;
  std::uint32_t next = 0;
  std::uint8_t edge = 0;
  std::uint8_t side = 0;
  std::uint8_t from = 0;  // shares of the edge, 255 is all of it
  std::uint8_t to = 0;
};
static_assert(sizeof(Link) == 16);
constexpr std::uint8_t kSameTile = 0xFF;

struct Position {
  double x = 0;  // -X of the game
  double y = 0;  // Z of the game
  double z = 0;  // -Y of the game
};

template <typename T>
bool read_array(Address from, std::size_t count, std::vector<T>& to) {
  constexpr std::size_t kMaxBytes = 1U << 22;
  if (count * sizeof(T) > kMaxBytes) return false;
  to.resize(count);
  return count == 0 || platform::read_bytes(from, to.data(), count * sizeof(T));
}

struct TileData {
  std::vector<Polygon> polygons;
  std::vector<Position> vertices;
  std::vector<Link> links;
  int first = 0;  // the number of its first polygon in the whole mesh
};

bool read_tile(const Tile& tile, TileData& data) {
  // The arrays of a tile follow each other in one block of memory.
  if (tile.polygons <= tile.vertices || tile.links <= tile.polygons || tile.details < tile.links) return false;
  std::vector<Link> extra;
  const auto extra_count = static_cast<std::size_t>(std::max(tile.extra_count, 0));
  if (!read_array(tile.vertices, (tile.polygons - tile.vertices) / sizeof(Position), data.vertices) ||
      !read_array(tile.polygons, (tile.links - tile.polygons) / sizeof(Polygon), data.polygons) ||
      !read_array(tile.links, (tile.details - tile.links) / sizeof(Link), data.links) || !read_array(tile.extra_links, extra_count, extra)) {
    return false;
  }
  data.links.insert(data.links.end(), extra.begin(), extra.end());
  return true;
}

Address find_nav_mesh(Address world) {
  for (const Address actor : engine::actors_of(engine::persistent_level(world))) {
    if (engine::class_name(actor) == "RecastNavMesh") return actor;
  }
  return 0;
}

}  // namespace

std::optional<radar::NavMesh> read_nav_mesh(Address world) {
  const Address actor = find_nav_mesh(world);
  if (actor == 0) return std::nullopt;
  const auto core = read_or<Address>(actor + layout::kNavMeshCore, 0);
  if (core == 0 || read_or<Address>(core + layout::kNavMeshCoreOwner, 0) != actor) return std::nullopt;
  const auto mesh = read_or<Address>(core + layout::kNavMeshCoreDetour, 0);
  constexpr std::int32_t kMaxTiles = 1 << 14;
  const auto tile_count = read_or<std::int32_t>(mesh + layout::kDetourMaxTiles, 0);
  const auto bits = read_or<std::array<std::uint32_t, 3>>(mesh + layout::kDetourBits, {});
  if (mesh == 0 || tile_count <= 0 || tile_count > kMaxTiles || bits[0] + bits[1] + bits[2] != 64 || bits[1] == 0 || bits[2] == 0) return std::nullopt;
  std::vector<Tile> tiles;
  if (!read_array(read_or<Address>(mesh + layout::kDetourTiles, 0), static_cast<std::size_t>(tile_count), tiles)) return std::nullopt;

  std::unordered_map<std::uint64_t, TileData> loaded;
  int total = 0;
  for (std::size_t i = 0; i < tiles.size(); ++i) {
    if (tiles[i].header == 0) continue;
    TileData data;
    if (!read_tile(tiles[i], data)) return std::nullopt;
    data.first = total;
    total += static_cast<int>(data.polygons.size());
    loaded.emplace(i, std::move(data));
  }

  radar::NavMesh result;
  result.polygons.resize(static_cast<std::size_t>(total));
  for (const auto& [index, tile] : loaded) {
    for (std::size_t i = 0; i < tile.polygons.size(); ++i) {
      const Polygon& polygon = tile.polygons[i];
      const int number = tile.first + static_cast<int>(i);
      radar::NavMesh::Polygon& to = result.polygons[static_cast<std::size_t>(number)];
      if (polygon.count > radar::NavMesh::kMaxCorners) return std::nullopt;
      if (polygon.count < 3) continue;  // a jump link, not a floor
      to.count = polygon.count;
      for (std::size_t k = 0; k < polygon.count; ++k) {
        if (polygon.vertices[k] >= tile.vertices.size()) return std::nullopt;
        const Position& at = tile.vertices[polygon.vertices[k]];
        to.corners[k] = {-at.x, -at.z, at.y};
        const std::uint16_t neighbour = polygon.neighbours[k];
        if (neighbour != 0 && (neighbour & kOtherTile) == 0) {
          result.passages.push_back({.polygon = number, .edge = static_cast<int>(k), .target = tile.first + neighbour - 1});
        }
      }
      constexpr int kMaxLinks = 256;
      std::uint32_t next = polygon.first_link;
      for (int k = 0; k < kMaxLinks && next < tile.links.size(); ++k) {
        const Link& link = tile.links[next];
        next = link.next;
        const auto target = loaded.find((link.target >> bits[2]) & ((1ULL << bits[1]) - 1));
        const auto in_tile = static_cast<int>(link.target & ((1ULL << bits[2]) - 1));
        if (link.side == kSameTile || target == loaded.end() || in_tile >= static_cast<int>(target->second.polygons.size())) continue;
        result.passages.push_back({number, link.edge, link.from / 255.0, link.to / 255.0, target->second.first + in_tile});
      }
    }
  }
  return result;
}

}  // namespace sos::game
