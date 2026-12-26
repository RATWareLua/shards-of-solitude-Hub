#pragma once
#include "game/sight.hh"

namespace sos::radar {

struct Projected {
  float x = 0;  // from -1 at the left edge of the screen to 1 at the right one
  float y = 0;  // from -1 at the top to 1 at the bottom
  double depth = 0;  // units in front of the camera; not in front of it when this is not positive

  [[nodiscard]] bool in_front() const { return depth > 1; }
  [[nodiscard]] bool on_screen() const { return in_front() && x >= -1 && x <= 1 && y >= -1 && y <= 1; }
};

// The camera of a frame, ready to place many points on the screen.
class Projection {
 public:
  Projection(const game::Camera& camera, double width_to_height);
  // Behind the camera x and y still point to the side where the thing is.
  [[nodiscard]] Projected operator()(const game::Point& at) const;
  // How large something of this size is on the screen, in the units of Projected.
  struct Extent {
    float x = 0;
    float y = 0;
  };
  [[nodiscard]] Extent extent(double size, double depth) const { return {static_cast<float>(size / depth * wide_), static_cast<float>(size / depth * high_)}; }

 private:
  game::Point from_;
  game::Point forward_;
  game::Point right_;
  game::Point up_;
  double wide_;
  double high_;
};

}  // namespace sos::radar
