#include "ui/floor_pictures.hh"

#include <imgui_internal.h>

#include <cstring>
#include <utility>

namespace sos::ui {

namespace {

// ImGui keeps a list of the textures: a deleted one must not stay there.
void discard(ImTextureData* texture) {
  if (texture == nullptr) return;
  if (ImGui::GetCurrentContext() != nullptr) ImGui::UnregisterUserTexture(texture);
  IM_DELETE(texture);
}

}  // namespace

FloorPictures::~FloorPictures() {
  for (ImTextureData* texture : textures_) discard(texture);
  for (ImTextureData* texture : retired_) discard(texture);
}

void FloorPictures::use(const Floors& floors) {
  retire();
  if (floors == floors_) return;
  for (ImTextureData* texture : textures_) {
    if (texture == nullptr) continue;
    texture->WantDestroyNextFrame = true;
    retired_.push_back(texture);
  }
  textures_.clear();
  floors_ = floors;
  if (floors_ == nullptr) return;
  for (const radar::FloorMap& map : *floors_) {
    if (map.pixels.empty()) {
      textures_.push_back(nullptr);
      continue;
    }
    ImTextureData* const texture = IM_NEW(ImTextureData)();
    texture->Create(ImTextureFormat_RGBA32, map.width, map.height);
    std::memcpy(texture->GetPixels(), map.pixels.data(), map.pixels.size() * sizeof(std::uint32_t));
    texture->UseColors = true;
    texture->SetStatus(ImTextureStatus_WantCreate);
    ImGui::RegisterUserTexture(texture);
    textures_.push_back(texture);
  }
}

void FloorPictures::retire() {
  std::erase_if(retired_, [](ImTextureData* texture) {
    if (texture->Status != ImTextureStatus_Destroyed) return false;
    discard(texture);
    return true;
  });
}

}  // namespace sos::ui
