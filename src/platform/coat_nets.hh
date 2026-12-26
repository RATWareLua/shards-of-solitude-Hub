#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

// The models of the game are so dense that their own triangles are smaller than a pixel. For the coat that shows a body as
// a mesh every such model has a net: a list of bigger triangles on the very same vertices, so it moves with the bones.
namespace sos::platform {

enum class CoatWearer : std::uint8_t { kGhost, kItem };

struct CoatNet {
  struct Range {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
  };
  std::uint32_t all_corners = 0;  // of the model; with the next two it says which part of which model is drawn
  std::uint32_t first = 0;
  std::uint32_t count = 0;
  CoatWearer wearer = CoatWearer::kItem;
  Range fine;  // for a body close to the player
  Range coarse;
};

struct PackedNets {
  std::span<const CoatNet> nets;
  std::span<const std::byte> packed;
  std::size_t corners = 0;
};
[[nodiscard]] PackedNets packed_nets();

struct CoatNets {
  std::span<const CoatNet> nets;
  std::vector<std::uint32_t> corners;  // numbers of vertices, three for every triangle
};
[[nodiscard]] CoatNets nets_of_game();

}  // namespace sos::platform
