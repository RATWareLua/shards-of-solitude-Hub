#include "game/eyes.hh"

#include <algorithm>
#include <array>
#include <utility>

namespace sos::game {

Eyes eyes_of(std::string_view material) {
  constexpr std::array<std::pair<std::string_view, Eyes>, 5> kEyes{{{"MI_Eye_01", Eyes::kRed},
                                                                    {"MI_Eye_02", Eyes::kCyan},
                                                                    {"MI_Eye_06", Eyes::kPink},
                                                                    {"MI_Eye_07", Eyes::kCrimson},
                                                                    {"MI_Eye_08", Eyes::kEmber}}};
  const auto found = std::ranges::find(kEyes, material, &std::pair<std::string_view, Eyes>::first);
  return found == kEyes.end() ? Eyes::kPale : found->second;
}

Shade glow_of(Eyes eyes) {
  switch (eyes) {
    case Eyes::kPale: return {0.75F, 0.75F, 0.75F};
    case Eyes::kRed: return {1, 0.133F, 0.012F};
    case Eyes::kCyan: return {0, 0.956F, 1};
    case Eyes::kPink: return {1, 0, 0.564F};
    case Eyes::kCrimson: return {1, 0, 0.005F};
    case Eyes::kEmber: return {1, 0.03F, 0};
  }
  return {};
}

}  // namespace sos::game
