#pragma once
#include <imgui.h>

#include <memory>
#include <vector>

#include "radar/floor_map.hh"

namespace sos::ui {

// Pictures of the floors as ImGui textures: the renderer uploads them itself. Render thread only.
class FloorPictures {
 public:
  using Floors = std::shared_ptr<const std::vector<radar::FloorMap>>;

  FloorPictures() = default;
  ~FloorPictures();
  FloorPictures(const FloorPictures&) = delete;
  FloorPictures& operator=(const FloorPictures&) = delete;

  // Every frame, before drawing.
  void use(const Floors& floors);
  // nullptr: there is no picture of this floor.
  [[nodiscard]] ImTextureData* texture(std::size_t floor) const { return floor < textures_.size() ? textures_[floor] : nullptr; }
  [[nodiscard]] const radar::FloorMap& map(std::size_t floor) const { return (*floors_)[floor]; }

 private:
  void retire();

  Floors floors_;
  std::vector<ImTextureData*> textures_;
  std::vector<ImTextureData*> retired_;  // wait until the graphics card is done with them
};

}  // namespace sos::ui
