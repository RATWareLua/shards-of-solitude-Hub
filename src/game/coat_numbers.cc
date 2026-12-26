#include "game/coat_numbers.hh"

#include <algorithm>
#include <cmath>

namespace sos::game {

Numbers numbers_of(const Coats& coats, std::uint32_t own) {
  const auto color = [own](const Coat& coat) { return static_cast<float>((coat.own_color ? own : coat.color) & 0xFFFFFFU); };  // 24 bits: a float keeps them all
  const auto kind = [](const Coat& coat) { return static_cast<float>(coat.material) + 0.5F * std::clamp(coat.strength, 0.0F, 1.0F); };
  return {color(coats.visible), kind(coats.visible), color(coats.hidden), kind(coats.hidden)};
}

bool lies_on_body(Material material) { return material == Material::kSolid; }

std::uint32_t color_of(const Shade& light) {
  constexpr float kDisplay = 2.2F;
  const auto part = [](float linear) { return static_cast<std::uint32_t>(std::lround(std::pow(std::clamp(linear, 0.0F, 1.0F), 1 / kDisplay) * 255)); };
  return part(light.r) << 16U | part(light.g) << 8U | part(light.b);
}

}  // namespace sos::game
