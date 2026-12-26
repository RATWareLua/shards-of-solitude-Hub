#pragma once
#include <cstdint>
#include <utility>

#include "shaders/coat_quad.hh"
#include "shaders/shader_math.hh"

// The sample of the coats without a graphics card: the text of the shader as C++.
namespace sos::shaders {

// `Form`: (float x, float y) -> CoatForm.
template <typename Form>
class CoatSampler {
 public:
  explicit CoatSampler(Form form) : form_(std::move(form)) {}

#include "shaders/coat_sample.hlsli"

  // A pixel of the screen.
  CoatLight light(const CoatQuad& quad, float x, float y) {
    const float width = quad.to[0] - quad.from[0];
    const float height = quad.to[1] - quad.from[1];
    const CoatSample s{quad.material, {quad.color[0], quad.color[1], quad.color[2]}, quad.strength, height / width, quad.span, 1 / width, quad.time};
    return coat_sample(s, (x - quad.from[0]) / width, (y - quad.from[1]) / height, frac(52.9829189F * frac(x * 0.06711056F + y * 0.00583715F)));
  }

 private:
  CoatForm coat_form(float x, float y) { return x > 0 && y > 0 && x < 1 && y < 1 ? form_(x, y) : CoatForm{{0, 0, 1}, 0, 0}; }

  Form form_;
};

}  // namespace sos::shaders
