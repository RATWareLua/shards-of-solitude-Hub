#pragma once
#include <imgui.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "engine/canvas_corner.hh"
#include "game/sight.hh"
#include "ui/context.hh"

namespace sos::ui {

// The marks over the game: Miyuki in a box, the items with their names, the way on the floor. They are drawn while the game
// makes its frame and come out as triangles for the canvas of that frame. Game thread only.
class MarkLayer {
 public:
  MarkLayer();
  ~MarkLayer();
  MarkLayer(const MarkLayer&) = delete;
  MarkLayer& operator=(const MarkLayer&) = delete;

  struct Scene {
    const View& view;
    const Preferences& preferences;
    const std::vector<std::uint64_t>& selection;
    const std::vector<std::uint64_t>& wanted;
    const game::SightFrame& sight;
    ImVec2 size;        // of the picture of the game, pixels
    float seconds = 0;  // since the last frame
    bool menu_open = false;
    radar::Look look;  // into the level; empty: everything counts as seen
  };
  // Three corners make a triangle. Valid until the next call.
  [[nodiscard]] std::span<const engine::CanvasCorner> draw(const Scene& scene);

  // The picture with the letters and signs from which all corners take their colours.
  struct Picture {
    std::span<const std::uint8_t> pixels;  // red, green, blue, alpha
    std::uint32_t width = 0;
    std::uint32_t height = 0;
  };
  // Once after every change of it. Empty: the last one is still good.
  [[nodiscard]] std::optional<Picture> new_picture();
  // The game has lost it: give it once more.
  void repeat_picture() { changed_ = true; }

 private:
  void take_corners(const ImDrawData& data);
  void settle_textures();

  ImGuiContext* own_ = nullptr;
  std::array<float, 256> light_{};  // of a byte of colour
  LookKeeper keeper_;
  Skin skin_;
  radar::Ways ways_;
  FloorPictures no_floors_;
  Preferences preferences_;
  std::vector<std::uint64_t> selection_;
  std::string map_;
  std::optional<i18n::Language> prepared_language_;
  float prepared_scale_ = 0;
  float shown_ = 0;  // from 0 to 1: they give way to the menu softly
  std::vector<engine::CanvasCorner> corners_;
  bool changed_ = false;
};

}  // namespace sos::ui
