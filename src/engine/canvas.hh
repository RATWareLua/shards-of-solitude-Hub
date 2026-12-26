#pragma once
#include <cstdint>
#include <span>

#include "engine/canvas_corner.hh"
#include "engine/object.hh"

namespace sos::engine {

// How a triangle joins what is on the canvas already; the numbers are those of the engine.
enum class Mixing : std::uint32_t {
  kOver = 2,
  kOnlyDarken = 10,  // the game never uses it: this is how the layer with the bodies is recognised (platform/coat_layer.hh)
};

// The canvas the game draws over its picture at the end of a frame (UCanvas). What is drawn on it belongs to that very frame,
// so it can neither run ahead of the picture nor stay behind. Game thread only.
class Canvas {
 public:
  // `object`: what FrameEnd gives. Not valid: it is not a canvas or not the known build of the game.
  explicit Canvas(Address object);

  [[nodiscard]] bool valid() const { return target_ != 0; }
  [[nodiscard]] int width() const { return width_; }
  [[nodiscard]] int height() const { return height_; }
  // Three corners make a triangle. The colours are multiplied with the texture.
  void draw(Address texture, std::span<const CanvasCorner> corners, Mixing mixing = Mixing::kOver) const;

 private:
  Address object_;
  Address target_ = 0;  // FCanvas
  int width_ = 0;
  int height_ = 0;
};

// The canvas right above the picture of the world. The canvas of FrameEnd lies above the widgets of the game, this one below
// them: a menu covers and blurs it together with the picture. The game opens both before it calls FrameEnd and never throws
// them away. 0: there is none.
[[nodiscard]] Address find_scene_canvas();

// A texture of the engine out of red, green, blue and alpha bytes. 0: it could not be made.
// Nobody but the caller knows it, so the engine throws it away at the next cleaning of its memory: see TextureKeeper.
[[nodiscard]] Address import_texture(Address world, std::span<const std::uint8_t> pixels, std::uint32_t width, std::uint32_t height);

// Holds a texture in a field of the canvas object that the game does not use there. The object lives as long as the game.
class TextureKeeper {
 public:
  void keep(Address canvas, Address texture);
  // 0: there is none.
  [[nodiscard]] Address texture() const;
  void release();

 private:
  Handle canvas_;
  Handle texture_;
  Address original_ = 0;
};

}  // namespace sos::engine
