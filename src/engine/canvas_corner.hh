#pragma once

namespace sos::engine {

// A corner of a triangle as the canvas of the game takes it: three of them are one FCanvasUVTri.
struct CanvasCorner {
  double x = 0;  // pixels
  double y = 0;
  double u = 0;
  double v = 0;
  float red = 1;  // linear light
  float green = 1;
  float blue = 1;
  float alpha = 1;
};
static_assert(sizeof(CanvasCorner) == 48);

}  // namespace sos::engine
