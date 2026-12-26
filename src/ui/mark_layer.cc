#include "ui/mark_layer.hh"

#include <algorithm>
#include <cmath>

#include "ui/imgui_config.hh"
#include "ui/sight_view.hh"

namespace sos::ui {

MarkLayer::MarkLayer() {
  constexpr float kGamma = 2.2F;
  for (std::size_t i = 0; i < light_.size(); ++i) light_[i] = std::pow(static_cast<float>(i) / 255, kGamma);
  const MarksContext marks;
  own_ = ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
  // Large enough from the beginning: a texture that grows has to be given to the game once more.
  io.Fonts->TexMinWidth = 1024;
  io.Fonts->TexMinHeight = 512;
  io.Fonts->Flags |= ImFontAtlasFlags_NoMouseCursors;
  Skin::load_fonts();
  skin_.use_small_art(art::small_pictures());
}

MarkLayer::~MarkLayer() {
  const MarksContext marks;
  ImGui::DestroyContext(own_);
}

std::span<const engine::CanvasCorner> MarkLayer::draw(const Scene& scene) {
  constexpr float kChange = 0.3F;  // seconds
  constexpr float kLongest = 0.05F;
  corners_.clear();
  const float time = std::min(scene.seconds, kLongest);
  shown_ = std::clamp(shown_ + (scene.menu_open ? -time : time) / kChange, 0.0F, 1.0F);
  keeper_.advance(scene.view.state, scene.preferences.cheats.peaceful, time);
  if (scene.view.state.map != map_) {
    map_ = scene.view.state.map;
    ways_.clear();
  }
  if (shown_ <= 0 || !is_sound(scene.sight) || scene.size.x <= 0 || scene.size.y <= 0) return corners_;

  const MarksContext marks;
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = scene.size;
  io.DeltaTime = std::max(scene.seconds, 1e-4F);
  ImGui::NewFrame();
  preferences_ = scene.preferences;
  selection_ = scene.selection;
  skin_.begin_frame(keeper_.look(), preferences_.scale, 0, 1);
  const i18n::Translator tr(preferences_.language);
  if (prepared_language_ != preferences_.language || prepared_scale_ != skin_.px(1)) {
    prepared_language_ = preferences_.language;
    prepared_scale_ = skin_.px(1);
    prepare_sight(skin_, tr);
  }
  const Stand stand{true, scene.sight.player, scene.sight.camera.yaw};
  ways_.advance(scene.view.routes, stand.at, time);
  if (scene.look && preferences_.sight.trail) {
    ways_.watch(radar::Projection(scene.sight.camera, static_cast<double>(scene.size.x) / static_cast<double>(scene.size.y)), scene.sight.camera.at, scene.look, time);
  }
  const Send nobody = [](const Command&) {};
  const std::vector<story::Task> no_tasks;
  Page no_page = Page::kTasks;
  const Context ui{skin_, tr, scene.view, nobody, preferences_, selection_, no_tasks, scene.wanted, ways_.all(), stand, no_floors_, no_page};
  ImDrawList& list = *ImGui::GetBackgroundDrawList();
  draw_sight(ui, list, scene.sight);
  ornament::fade_since(list, 0, ornament::ease(shown_));
  ImGui::Render();
  take_corners(*ImGui::GetDrawData());
  settle_textures();
  return corners_;
}

// Everything lies in the texture of the letters, so the order of the triangles is the order of the drawing.
void MarkLayer::take_corners(const ImDrawData& data) {
  constexpr std::size_t kMost = 90'000;
  const ImTextureData* const letters = ImGui::GetIO().Fonts->TexData;
  for (const ImDrawList* list : data.CmdLists) {
    for (const ImDrawCmd& command : list->CmdBuffer) {
      if (command.TexRef._TexData != letters) continue;  // it has just grown: the rest comes with the next frame
      const ImDrawIdx* index = list->IdxBuffer.Data + command.IdxOffset;
      const ImDrawVert* vertices = list->VtxBuffer.Data + command.VtxOffset;
      for (unsigned i = 0; i + 2 < command.ElemCount && corners_.size() + 3 <= kMost; i += 3) {
        const std::array<const ImDrawVert*, 3> triangle{vertices + index[i], vertices + index[i + 1], vertices + index[i + 2]};
        if (((triangle[0]->col | triangle[1]->col | triangle[2]->col) & IM_COL32_A_MASK) == 0) continue;
        for (const ImDrawVert* vertex : triangle) {
          corners_.push_back({static_cast<double>(vertex->pos.x), static_cast<double>(vertex->pos.y), static_cast<double>(vertex->uv.x), static_cast<double>(vertex->uv.y),
                              light_[vertex->col >> IM_COL32_R_SHIFT & 0xFFU], light_[vertex->col >> IM_COL32_G_SHIFT & 0xFFU], light_[vertex->col >> IM_COL32_B_SHIFT & 0xFFU],
                              static_cast<float>(vertex->col >> IM_COL32_A_SHIFT) / 255});
        }
      }
    }
  }
}

// Answers what ImGui asks a renderer to do. The game gets the whole picture anew, there are no parts.
void MarkLayer::settle_textures() {
  for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
    if (texture->Status == ImTextureStatus_WantDestroy) {
      texture->SetTexID(ImTextureID_Invalid);
      texture->SetStatus(ImTextureStatus_Destroyed);
    } else if (texture->Status == ImTextureStatus_WantCreate || texture->Status == ImTextureStatus_WantUpdates) {
      changed_ = true;
      texture->SetTexID(1);
      texture->SetStatus(ImTextureStatus_OK);
    }
  }
}

std::optional<MarkLayer::Picture> MarkLayer::new_picture() {
  if (!changed_) return std::nullopt;
  const MarksContext marks;
  const ImTextureData* const letters = ImGui::GetIO().Fonts->TexData;
  if (letters == nullptr || letters->Pixels == nullptr || letters->Format != ImTextureFormat_RGBA32) return std::nullopt;
  changed_ = false;
  return Picture{{letters->Pixels, static_cast<std::size_t>(letters->GetSizeInBytes())}, static_cast<std::uint32_t>(letters->Width), static_cast<std::uint32_t>(letters->Height)};
}

}  // namespace sos::ui
