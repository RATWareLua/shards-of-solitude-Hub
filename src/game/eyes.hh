#pragma once
#include <cstdint>
#include <string_view>

// Miyuki's eyes show how she feels about the player: the game changes their material.
namespace sos::game {

enum class Eyes : std::uint8_t { kPale, kRed, kCyan, kPink, kCrimson, kEmber };

// By the name of the material. One nobody knows, for example of an outfit from the wardrobe, means the calm ones.
[[nodiscard]] Eyes eyes_of(std::string_view material);
// Calm eyes have no colour to share with anything around them.
[[nodiscard]] constexpr bool burn(Eyes eyes) { return eyes != Eyes::kPale; }

// Linear light, as in the materials of the game.
struct Shade {
  float r = 0;
  float g = 0;
  float b = 0;
};
[[nodiscard]] Shade glow_of(Eyes eyes);

}  // namespace sos::game
