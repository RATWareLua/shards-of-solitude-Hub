#pragma once
#include <cstdint>

#include "game/eyes.hh"
#include "game/sight.hh"

// How the choice of the player gets to the shader that draws the bodies (src/shaders/coat_body_ps.hlsl).
namespace sos::game {

// Four numbers of a material, as the engine keeps them.
struct Numbers {
  float x = 0;
  float y = 0;
  float z = 0;
  float w = 0;
  friend bool operator==(const Numbers&, const Numbers&) = default;
};

// First the coat in the open, then the one behind walls: the colour, and the material with half of the strength after the
// point. `own` is the colour a coat takes when the player has chosen none.
[[nodiscard]] Numbers numbers_of(const Coats& coats, std::uint32_t own);
// Paint lies on the body of the game. All the others are a body of their own, and that of the game would stick out of them.
[[nodiscard]] bool lies_on_body(Material material);
// Light as a colour of the screen: red, green, blue.
[[nodiscard]] std::uint32_t color_of(const Shade& light);

}  // namespace sos::game
