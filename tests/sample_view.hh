#pragma once
#include <imgui.h>

#include <array>
#include <memory>
#include <vector>

#include "game/sight.hh"
#include "ui/view.hh"

// A level with everything the hub can show: for the tests and for the preview of the interface.
inline sos::ui::View full_view() {
  using namespace sos;
  ui::View view;
  view.attached = true;
  game::State& state = view.state;
  state.level = game::Level::kUltraHell;
  state.map = "Factory_UltraHell";
  state.player = {.present = true, .health = 60, .max_health = 100, .stamina = 90, .max_stamina = 200, .pistol = true};
  state.ritual = {.present = true, .name = game::SpiritName::kRemi, .date = game::SpiritDate::kJune23, .ghost_near = true};
  state.exit = {.present = true, .planks = 4, .hard = true};
  state.padlock = {.present = true, .code = 42};
  state.ghost = {.present = true, .at = {500, 500, 0}, .friendly = true};
  for (std::size_t i = 0; i < game::kThings; ++i) {
    const double step = static_cast<double>(i) * 120;
    state.objects.push_back({i + 1, static_cast<game::Thing>(i), {step, -step, i % 2 == 0 ? 60.0 : 700.0}, i % 5 == 4, i % 2 == 0 ? 1 : 0});
  }
  for (int canvas = 1; canvas <= 6; ++canvas) {  // the last one is not known to the hub
    const double step = canvas * 150;
    state.objects.push_back({game::kThings + static_cast<std::uint64_t>(canvas), game::Thing::kPicture, {-step, step, 700}, canvas == 3, canvas == 2 ? 1 : 0, canvas});
  }
  view.routes = {{1, {{0, 0, 60}, {400, 0, 60}, {400, 900, 700}}, true}, {2, {{0, 0, 60}, {-400, 0, 60}}, false}};
  radar::FloorMap floor{.area = {-1000, -1000, 1000, 1000}, .width = 2, .height = 2, .pixels = {1, 2, 3, 4}};
  view.floors = std::make_shared<const std::vector<radar::FloorMap>>(std::vector<radar::FloorMap>{floor, {}, floor});
  radar::LevelPlan plan;
  plan.floors[0] = {.area = floor.area, .vertices = {}, .triangles = {},
                    .rooms = {.outlines = {{{-900, -900, 0}, {900, -900, 0}, {900, 900, 0}, {-900, 900, 0}}},
                              .walls = {{{{-900, -900, 0}, {900, -900, 0}, {900, 900, 0}}, false}, {{{0, 0, 0}, {200, 0, 0}, {200, 200, 0}, {0, 200, 0}}, true}},
                              .solid = {{radar::PieceKind::kWall, {0, 900, 200}, 1, 0, 1800, 30, 50, 350}},
                              .windows = {{{{-900, -150, 0}, {-900, 150, 0}}, false}},
                              .rails = {{{{-900, -900, 0}, {-700, -900, 0}}, false}}},
                    .flights = {{{100, 100, 50}, {100, 700, 640}, 120}}};
  plan.floors[2] = plan.floors[0];
  plan.stairs = {{{200, 200, 300}, radar::Storey::kHalls, radar::Storey::kMain}};
  view.plan = std::make_shared<const radar::LevelPlan>(plan);
  using sos::game::Lock;
  state.doors = {{{300, 0, 50}, {300, 112, 50}, {300, 112, 50}, Lock::kKey, 901}, {{500, 0, 50}, {612, 0, 50}, {500, -112, 50}, Lock::kNone, 902},
                 {{-300, 0, 700}, {-188, 0, 700}, {-188, 0, 700}, Lock::kNone, 903}, {{-300, 300, 700}, {-188, 300, 700}, {-188, 300, 700}, Lock::kBroken, 904}};
  view.status = "status";
  view.status_number = 1;
  return view;
}

// What the player sees when Miyuki stands at `ghost`, with her arms a little away from the body.
inline sos::game::SightFrame sight_at(const sos::game::Camera& camera, const sos::game::Point& ghost) {
  using sos::game::Point;
  constexpr std::array<Point, sos::game::kBones> kStanding{{{0, 0, 92}, {0, 0, 128}, {0, 0, 146}, {2, 0, 160}, {0, -17, 140}, {0, -28, 116}, {4, -33, 92}, {0, 17, 140}, {0, 28, 116},
                                                            {4, 33, 92}, {0, -10, 88}, {0, -11, 48}, {4, -12, 8}, {0, 10, 88}, {0, 11, 48}, {4, 12, 8}, {2, 0, 180}}};
  sos::game::SightFrame frame{.present = true, .camera = camera, .player = camera.at, .ghost = true};
  for (std::size_t i = 0; i < kStanding.size(); ++i) frame.body[i] = {ghost.x + kStanding[i].x, ghost.y + kStanding[i].y, ghost.z + kStanding[i].z};
  return frame;
}

// In place of the graphics card: answers what ImGui asks to do with its textures.
inline void pretend_to_upload() {
  for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
    if (texture->Status == ImTextureStatus_WantDestroy) {
      texture->SetTexID(ImTextureID_Invalid);
      texture->SetStatus(ImTextureStatus_Destroyed);
    } else if (texture->Status != ImTextureStatus_Destroyed) {
      texture->SetTexID(1);
      texture->SetStatus(ImTextureStatus_OK);
    }
  }
}
