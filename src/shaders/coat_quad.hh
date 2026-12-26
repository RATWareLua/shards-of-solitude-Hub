#pragma once
#include <array>

// The sample of a coat in the menu, as the shader gets it (coat_sample_ps.hlsl, buffer Quad).
namespace sos::shaders {

struct CoatQuad {
  std::array<float, 2> from{};  // the whole picture on the screen, pixels
  std::array<float, 2> to{};
  std::array<float, 2> part_from{};  // its relief in the texture, shares
  std::array<float, 2> part_to{};
  std::array<float, 3> color{};  // linear
  float strength = 0;
  std::array<float, 2> screen{};  // the size
  float span = 1;                 // how much of a whole body is on the picture
  float time = 0;
  int material = 0;  // game::Material
};
inline constexpr unsigned kCoatQuadNumbers = 17;
static_assert(sizeof(CoatQuad) == kCoatQuadNumbers * sizeof(float));

}  // namespace sos::shaders
