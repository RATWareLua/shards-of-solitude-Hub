#include "platform/coat_nets.hh"

namespace sos::platform {

CoatNets nets_of_game() {
  constexpr std::uint32_t kMore = 0x80;
  const PackedNets all = packed_nets();
  CoatNets result{.nets = all.nets, .corners = {}};
  result.corners.reserve(all.corners);
  std::uint32_t corner = 0;
  std::uint32_t difference = 0;
  std::uint32_t shift = 0;
  for (const std::byte packed : all.packed) {
    if (result.corners.size() == all.corners) break;
    const auto bits = std::to_integer<std::uint32_t>(packed);
    difference |= (bits & ~kMore) << shift;
    shift += 7;
    if ((bits & kMore) != 0) continue;
    corner += (difference >> 1) ^ (0U - (difference & 1U));
    result.corners.push_back(corner);
    difference = shift = 0;
  }
  return result;
}

}  // namespace sos::platform
