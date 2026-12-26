// Draws the pages of the hub into .bmp files without the game and the graphics card.
// ui_preview <folder> <en|uk|de-CH> <pages_1|pages_2|pages_3|stairs|plans|doors|motion|moods_1|moods_2|coats_1|coats_2> [file with a level]
#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "console.hh"
#include "level_file.hh"
#include "radar/door_leaf.hh"
#include "shaders/coat_sampler.hh"
#include "ui/mark_layer.hh"
#include "ui/window.hh"

namespace {

using namespace sos;

constexpr int kWidth = 1920;
constexpr int kHeight = 1080;

struct Pixel {
  float r = 0;
  float g = 0;
  float b = 0;
};

struct Texture {
  const unsigned char* pixels = nullptr;
  int width = 0;
  int height = 0;
  int bytes = 4;  // of a pixel
};

class Canvas {
 public:
  Canvas() : pixels_(static_cast<std::size_t>(kWidth) * kHeight, Pixel{0.24F, 0.26F, 0.24F}) {}

  void draw(const ImDrawData& data) {
    for (const ImDrawList* list : data.CmdLists) {
      for (const ImDrawCmd& command : list->CmdBuffer) {
        if (command.UserCallback == mark_coat) {
          coat(*static_cast<const shaders::CoatQuad*>(command.UserCallbackData), command.ClipRect, *command.TexRef._TexData);
          continue;
        }
        for (unsigned i = 0; i + 2 < command.ElemCount; i += 3) {
          const ImDrawIdx* index = &list->IdxBuffer[static_cast<int>(command.IdxOffset + i)];
          const auto vertex = [&](int corner) { return list->VtxBuffer[static_cast<int>(command.VtxOffset + index[corner])]; };
          const ImTextureData* used = command.TexRef._TexData;
          triangle(vertex(0), vertex(1), vertex(2), command.ClipRect, used == nullptr ? Texture{} : Texture{used->Pixels, used->Width, used->Height, used->BytesPerPixel});
        }
      }
    }
  }

  // Never called: the canvas draws the sample of a coat where it finds this.
  static void mark_coat(const ImDrawList*, const ImDrawCmd*) {}

  // What the hub gives to the canvas of the game.
  void draw(std::span<const engine::CanvasCorner> corners, const Texture& letters) {
    const auto vertex = [](const engine::CanvasCorner& corner) {
      const auto screen = [](float light) { return std::pow(light, 1 / 2.2F); };
      return ImDrawVert{{static_cast<float>(corner.x), static_cast<float>(corner.y)}, {static_cast<float>(corner.u), static_cast<float>(corner.v)},
                        ImGui::ColorConvertFloat4ToU32({screen(corner.red), screen(corner.green), screen(corner.blue), corner.alpha})};
    };
    for (std::size_t i = 0; i + 2 < corners.size(); i += 3) triangle(vertex(corners[i]), vertex(corners[i + 1]), vertex(corners[i + 2]), {0, 0, kWidth, kHeight}, letters);
  }

  void save(const std::string& file) const {
    constexpr std::uint32_t kHeader = 54;
    constexpr std::uint32_t kBytes = static_cast<std::uint32_t>(kWidth) * kHeight * 4;
    const std::uint32_t head[] = {kHeader + kBytes, 0, kHeader, 40, static_cast<std::uint32_t>(kWidth), static_cast<std::uint32_t>(-kHeight), 1U | 32U << 16, 0, kBytes, 0, 0, 0, 0};
    std::ofstream output(file, std::ios::binary);
    output.write("BM", 2);
    output.write(reinterpret_cast<const char*>(head), sizeof(head));
    std::vector<unsigned char> bytes;
    const auto byte = [](float value) { return static_cast<unsigned char>(std::clamp(value, 0.0F, 1.0F) * 255); };
    for (const Pixel& pixel : pixels_) bytes.insert(bytes.end(), {byte(pixel.b), byte(pixel.g), byte(pixel.r), 255});
    output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }

 private:
  void coat(const shaders::CoatQuad& quad, const ImVec4& clip, const ImTextureData& sheet) {
    const Texture texture{sheet.Pixels, sheet.Width, sheet.Height, sheet.BytesPerPixel};
    shaders::CoatSampler sampler([&](float x, float y) {
      const ImVec4 texel = sample(texture, std::lerp(quad.part_from[0], quad.part_to[0], x), std::lerp(quad.part_from[1], quad.part_to[1], y));
      return shaders::coat_form_of(texel.x, texel.y, texel.z, texel.w);
    });
    for (int y = std::max(static_cast<int>(clip.y), 0); y < std::min(static_cast<int>(clip.w), kHeight); ++y) {
      for (int x = std::max(static_cast<int>(clip.x), 0); x < std::min(static_cast<int>(clip.z), kWidth); ++x) {
        const auto made = sampler.light(quad, static_cast<float>(x) + 0.5F, static_cast<float>(y) + 0.5F);
        Pixel& pixel = pixels_[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)];
        pixel = {made.light.x + pixel.r * (1 - made.cover), made.light.y + pixel.g * (1 - made.cover), made.light.z + pixel.b * (1 - made.cover)};
      }
    }
  }

  static ImVec4 sample(const Texture& texture, float u, float v) {
    if (texture.pixels == nullptr) return {1, 1, 1, 1};
    // Between the four nearest points, as the graphics card does it.
    const float x = std::clamp(u * static_cast<float>(texture.width) - 0.5F, 0.0F, static_cast<float>(texture.width - 1));
    const float y = std::clamp(v * static_cast<float>(texture.height) - 0.5F, 0.0F, static_cast<float>(texture.height - 1));
    const int left = static_cast<int>(x);
    const int top = static_cast<int>(y);
    const int right = std::min(left + 1, texture.width - 1);
    const int low = std::min(top + 1, texture.height - 1);
    const float sx = x - static_cast<float>(left);
    const float sy = y - static_cast<float>(top);
    const auto part = [&](int i) {
      const auto at = [&](int column, int row) { return static_cast<float>(texture.pixels[(column + row * texture.width) * texture.bytes + i]); };
      return (std::lerp(std::lerp(at(left, top), at(right, top), sx), std::lerp(at(left, low), at(right, low), sx), sy)) / 255;
    };
    return texture.bytes == 1 ? ImVec4{1, 1, 1, part(0)} : ImVec4{part(0), part(1), part(2), part(3)};
  }

  void triangle(const ImDrawVert& a, const ImDrawVert& b, const ImDrawVert& c, const ImVec4& clip, const Texture& texture) {
    const auto side = [](ImVec2 p, ImVec2 q, ImVec2 r) { return (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x); };
    const float area = side(a.pos, b.pos, c.pos);
    if (area == 0) return;
    const auto from = [](float value, float edge) { return std::max(static_cast<int>(std::floor(value)), std::max(static_cast<int>(edge), 0)); };
    const int x0 = from(std::min({a.pos.x, b.pos.x, c.pos.x}), clip.x);
    const int y0 = from(std::min({a.pos.y, b.pos.y, c.pos.y}), clip.y);
    const int x1 = std::min({static_cast<int>(std::ceil(std::max({a.pos.x, b.pos.x, c.pos.x}))), static_cast<int>(clip.z), kWidth});
    const int y1 = std::min({static_cast<int>(std::ceil(std::max({a.pos.y, b.pos.y, c.pos.y}))), static_cast<int>(clip.w), kHeight});
    const ImVec4 colors[] = {ImGui::ColorConvertU32ToFloat4(a.col), ImGui::ColorConvertU32ToFloat4(b.col), ImGui::ColorConvertU32ToFloat4(c.col)};
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        // A little off the middle: an edge between two triangles must not be drawn twice.
        const ImVec2 at{static_cast<float>(x) + 0.5013F, static_cast<float>(y) + 0.5027F};
        const float wa = side(b.pos, c.pos, at) / area;
        const float wb = side(c.pos, a.pos, at) / area;
        const float wc = 1 - wa - wb;
        if (wa < 0 || wb < 0 || wc < 0) continue;
        const ImVec4 texel = sample(texture, a.uv.x * wa + b.uv.x * wb + c.uv.x * wc, a.uv.y * wa + b.uv.y * wb + c.uv.y * wc);
        const auto mix = [&](float ImVec4::* part) { return colors[0].*part * wa + colors[1].*part * wb + colors[2].*part * wc; };
        const float alpha = mix(&ImVec4::w) * texel.w;
        Pixel& pixel = pixels_[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)];
        pixel.r += (mix(&ImVec4::x) * texel.x - pixel.r) * alpha;
        pixel.g += (mix(&ImVec4::y) * texel.y - pixel.g) * alpha;
        pixel.b += (mix(&ImVec4::z) * texel.z - pixel.b) * alpha;
      }
    }
  }

  std::vector<Pixel> pixels_;
};

constexpr int kUntilRest = 60;  // frames after which the animations have come to rest

struct Scene {
  ui::View view;
  game::SightFrame sight;
};

void run(ui::Window& window, const Scene& scene, bool menu_open, int frames) {
  for (int i = 0; i < frames; ++i) {
    ImGui::GetIO().DeltaTime = 0.05F;
    ImGui::NewFrame();
    window.draw(scene.view, scene.sight, menu_open);
    ImGui::Render();
    pretend_to_upload();
  }
}

void take(ui::Window& window, const Scene& scene, bool menu_open, const std::string& file, int frames = kUntilRest) {
  run(window, scene, menu_open, frames);
  Canvas canvas;
  canvas.draw(*ImGui::GetDrawData());
  canvas.save(file);
}

// The game with the marks in its picture, and the radar and the list over it.
void play(ui::Window& window, const ui::Preferences& preferences, const Scene& scene, const std::string& file) {
  ui::MarkLayer marks;
  std::span<const engine::CanvasCorner> corners;
  const std::vector<std::uint64_t> wanted;
  for (int i = 0; i < kUntilRest; ++i) {
    corners = marks.draw({.view = scene.view, .preferences = preferences, .selection = wanted, .wanted = wanted, .sight = scene.sight, .size = {kWidth, kHeight}, .seconds = 0.05F});
    ImGui::GetIO().DeltaTime = 0.05F;
    ImGui::NewFrame();
    window.draw(scene.view, scene.sight, false);
    ImGui::Render();
    pretend_to_upload();
  }
  Canvas canvas;
  if (const auto picture = marks.new_picture()) {
    std::printf("marks: %zu corners, a picture of %u x %u\n", corners.size(), picture->width, picture->height);
    canvas.draw(corners, {picture->pixels.data(), static_cast<int>(picture->width), static_cast<int>(picture->height)});
  }
  canvas.draw(*ImGui::GetDrawData());
  canvas.save(file);
}

// Puts the player to a place of the level, with the eyes along the longest way.
void stand(Scene& scene, const LevelFile& level, std::span<const radar::Navigator::Goal> goals, const game::Point& at) {
  constexpr std::size_t kAhead = 16;  // points of the way
  scene.view.state.player.at = at;
  scene.view.routes = level.routes_from(at, goals);
  double yaw = 8;
  if (!scene.view.routes.empty() && scene.view.routes.back().points.size() > kAhead) {
    const game::Point& there = scene.view.routes.back().points[kAhead];
    yaw = std::atan2(there.y - at.y, there.x - at.x) * 57.29578;
  }
  const double turn = (yaw + 12) / 57.29578;
  scene.sight = sight_at({.at = {at.x, at.y, at.z + 64}, .pitch = -14, .yaw = yaw, .field = 100}, {at.x + 420 * std::cos(turn), at.y + 420 * std::sin(turn), at.z - 90});
}

// The ways to a few things.
std::vector<radar::Navigator::Goal> goals_of(const ui::View& view) {
  std::vector<radar::Navigator::Goal> goals;
  for (const game::Object& object : view.state.objects) {
    if ((object.thing == game::Thing::kNameLetter || object.thing == game::Thing::kHealth || object.thing == game::Thing::kCrowbar) && goals.size() < 4) goals.push_back({object.id, object.at});
  }
  return goals;
}

// The sample, in a real level when there is a file with one.
Scene scene_from(const char* file) {
  Scene scene{full_view(), sight_at({.at = {0, 0, 160}, .yaw = 10, .field = 100}, {520, 60, 0})};
  if (file == nullptr) return scene;
  const LevelFile level(file);
  if (level.empty()) return scene;
  scene.view = level.view(scene.view);
  scene.view.barriers = level.barriers();
  stand(scene, level, goals_of(scene.view), scene.view.state.player.at);
  return scene;
}

using ui::Page;

ui::Preferences chosen(i18n::Language language, std::optional<story::Ending> target) {
  ui::Preferences preferences{.language = language, .target = target};
  preferences.sight.ghost_coats = {.hidden = {.material = game::Material::kHologram}, .visible = {.material = game::Material::kGlass, .own_color = false, .color = 0x3CE8E0}};
  preferences.sight.item_coats = {.hidden = {.material = game::Material::kNeon}, .visible = {.material = game::Material::kNone}};
  preferences.cheats.immortal = preferences.cheats.endless_ammo = true;
  return preferences;
}

// One third of the pages, so that three previews can work side by side.
void some_pages(const std::string& folder, i18n::Language language, const Scene& scene, std::size_t third) {
  constexpr std::array<const char*, ui::kPages> kNames{"tasks", "circle", "map", "radar", "ghost_sight", "item_sight", "marks", "cheats", "endings", "levels", "menu", "signs"};
  ui::Window window([](const ui::Command&) {}, [] {}, chosen(language, story::Ending::kLiberation));
  window.use_coat_painter(&Canvas::mark_coat);
  for (std::size_t i = third; i < ui::kPages; i += 3) {
    window.open(ui::kPageList[i].page);
    take(window, scene, true, folder + kNames[i] + ".bmp");
  }
  if (third == 0) {
    play(window, chosen(language, story::Ending::kLiberation), scene, folder + "hud.bmp");
    ui::Preferences round = chosen(language, story::Ending::kNoEscape);
    round.radar = {.round = true, .turns = true, .corner = ui::Corner::kBottomLeft};
    ui::Window other([](const ui::Command&) {}, [] {}, round);
    play(other, round, scene, folder + "hud_round.bmp");
  }
  // The other storeys: the player goes to something that lies there.
  if (third != 1 || scene.view.plan == nullptr) return;
  window.open(Page::kMap);
  for (const radar::Storey storey : {radar::Storey::kHalls, radar::Storey::kBasement}) {
    Scene there = scene;
    for (const game::Object& object : scene.view.state.objects) {
      if (scene.view.plan->storey_at(object.at) == storey) there.view.state.player.at = there.sight.player = object.at;
    }
    take(window, there, true, folder + (storey == radar::Storey::kHalls ? "map_halls" : "map_basement") + ".bmp");
  }
}

// The player before the places where a way takes stairs.
void stairs(const std::string& folder, i18n::Language language, Scene scene, const char* file) {
  const LevelFile level(file);
  const auto goals = goals_of(scene.view);
  const ui::Preferences preferences = chosen(language, story::Ending::kLiberation);
  int taken = 0;
  const std::vector<radar::Route> routes = scene.view.routes;
  for (const radar::Route& route : routes) {
    const auto& points = route.points;
    for (std::size_t i = 14; i + 8 < points.size() && taken < 3; ++i) {
      if (std::abs(points[i].z - points[i + 6].z) < 60) continue;
      stand(scene, level, std::ranges::find(goals, route.object, &radar::Navigator::Goal::id) == goals.end() ? goals : std::vector{*std::ranges::find(goals, route.object, &radar::Navigator::Goal::id)},
            {points[i - 12].x, points[i - 12].y, points[i - 12].z + 90});
      ui::Window window([](const ui::Command&) {}, [] {}, preferences);
      window.use_coat_painter(&Canvas::mark_coat);
      play(window, preferences, scene, folder + "stairs_" + std::to_string(taken++) + ".bmp");
      break;
    }
  }
}

// The map close to doors of every kind, with the cursor on them.
void doors(const std::string& folder, i18n::Language language, Scene scene) {
  constexpr ImVec2 kMiddle{896, 579};  // of the map on its page
  constexpr int kOfAKind = 2;
  ui::Window window([](const ui::Command&) {}, [] {}, chosen(language, {}));
  window.use_coat_painter(&Canvas::mark_coat);
  window.open(Page::kMap);
  run(window, scene, true, kUntilRest);
  ImGui::GetIO().AddMousePosEvent(kMiddle.x, kMiddle.y);
  run(window, scene, true, 2);
  ImGui::GetIO().AddMouseWheelEvent(0, 7);
  scene.view.routes.clear();
  std::array<int, 6> taken{};
  for (const game::Door& door : scene.view.state.doors) {
    const std::size_t kind = static_cast<std::size_t>(door.lock) * 2 + (radar::is_open(door) ? 1 : 0);
    if (taken[kind]++ >= kOfAKind) continue;
    // The player stands on the door while the map finds the place, and then is not in the way.
    scene.view.state.player.at = scene.sight.player = {(door.hinge.x + door.sill.x) / 2, (door.hinge.y + door.sill.y) / 2, door.hinge.z + 90};
    run(window, scene, true, 4);
    scene.view.state.player.present = scene.sight.present = false;
    take(window, scene, true, folder + "door_" + std::to_string(kind) + "_" + std::to_string(taken[kind]) + ".bmp", 6);
    scene.view.state.player.present = scene.sight.present = true;
  }
}

// The map of the whole main floor, part by part.
void plans(const std::string& folder, i18n::Language language, Scene scene) {
  if (scene.view.plan == nullptr) return;
  const radar::Area& area = scene.view.plan->of(radar::Storey::kMain).area;
  scene.view.state.objects.clear();
  scene.view.routes.clear();
  ui::Window window([](const ui::Command&) {}, [] {}, chosen(language, {}));
  window.use_coat_painter(&Canvas::mark_coat);
  window.open(Page::kMap);
  for (int i = 0; i < 6; ++i) {
    scene.view.state.player.at = scene.sight.player = {area.min_x + area.height() * (0.25 + 0.5 * (i / 3)), area.min_y + area.width() * (0.17 + 0.33 * (i % 3)), 750};
    take(window, scene, true, folder + "plan_" + std::to_string(i) + ".bmp");
  }
}

// How the menu opens and turns its pages: a picture every few frames.
void motion(const std::string& folder, i18n::Language language, const Scene& scene) {
  constexpr int kShots = 8;
  ui::Window window([](const ui::Command&) {}, [] {}, {.language = language, .target = story::Ending::kLiberation});
  window.use_coat_painter(&Canvas::mark_coat);
  for (int i = 0; i < kShots; ++i) take(window, scene, true, folder + "opening_" + std::to_string(i) + ".bmp", 2);
  take(window, scene, true, folder + "open.bmp");
  window.open(Page::kEndings);
  for (int i = 0; i < kShots; ++i) take(window, scene, true, folder + "page_" + std::to_string(i) + ".bmp", 2);
  for (int i = 0; i < 3; ++i) take(window, scene, false, folder + "closing_" + std::to_string(i) + ".bmp", 2);
}

// The chosen ending belongs to other levels: where it can be played.
void wrong_level(const std::string& folder, i18n::Language language, Scene scene) {
  scene.view.state.level = game::Level::kNormal;
  ui::Window window([](const ui::Command&) {}, [] {}, {.language = language, .target = story::Ending::kLiberation});
  window.use_coat_painter(&Canvas::mark_coat);
  for (const auto& [page, name] : {std::pair{Page::kEndings, "endings"}, std::pair{Page::kTasks, "tasks"}, std::pair{Page::kMap, "map"}}) {
    window.open(page);
    take(window, scene, true, folder + "elsewhere_" + name + ".bmp");
  }
}

// After a jump to a thing: the way back is in the heading of every page.
void after_a_jump(const std::string& folder, i18n::Language language, Scene scene) {
  scene.view.way_back = game::Point{scene.view.state.player.at.x + 11000, scene.view.state.player.at.y, scene.view.state.player.at.z};
  ui::Window window([](const ui::Command&) {}, [] {}, chosen(language, story::Ending::kLiberation));
  window.use_coat_painter(&Canvas::mark_coat);
  for (const ui::PageInfo& page : ui::kPageList) {
    window.open(page.page);
    take(window, scene, true, folder + "jump_" + std::to_string(static_cast<int>(page.page)) + ".bmp");
  }
}

// The same menu on every level and in every mood.
void moods(const std::string& folder, i18n::Language language, Scene scene, bool second_half) {
  constexpr struct {
    const char* name;
    game::Level level;
    game::Ghost ghost;
    double health;
    bool peaceful;
    std::optional<story::Ending> target;
  } kMoods[] = {
      {"menu", game::Level::kMenu, {}, 100, false, {}},
      {"easy", game::Level::kEasy, {}, 100, false, story::Ending::kDespair},
      {"normal_calm", game::Level::kNormal, {.present = true, .friendly = true}, 100, false, story::Ending::kResignation},
      {"hard_demon", game::Level::kHard, {.present = true, .demon = true, .sees_player = true, .eyes = game::Eyes::kCrimson}, 80, false, story::Ending::kNoEscape},
      {"hell_furious", game::Level::kHell, {.present = true, .furious = true, .demon = true, .sees_player = true, .cloned = true, .eyes = game::Eyes::kEmber}, 40, false, story::Ending::kBelongToMe},
      {"ultra_demon", game::Level::kUltraHell, {.present = true, .furious = true, .demon = true, .eyes = game::Eyes::kCrimson}, 15, false, story::Ending::kLiberation},
      {"silent_hunting", game::Level::kSilent, {.present = true, .demon = true, .eyes = game::Eyes::kCyan}, 100, false, story::Ending::kReconciliation},
      {"hard_peaceful", game::Level::kHard, {.present = true, .friendly = true}, 100, true, story::Ending::kTogether},
      {"final", game::Level::kFinalFight, {.present = true, .furious = true, .eyes = game::Eyes::kRed}, 60, false, story::Ending::kLiberation},
      {"normal_sealed", game::Level::kNormal, {.present = true, .in_trap = true}, 100, false, story::Ending::kReconciliation},
  };
  constexpr std::size_t kHalf = std::size(kMoods) / 2;
  const game::Point at = scene.view.state.ghost.at;
  for (std::size_t i = second_half ? kHalf : 0; i < (second_half ? std::size(kMoods) : kHalf); ++i) {
    const auto& mood = kMoods[i];
    scene.view.state.level = mood.level;
    scene.view.state.ghost = mood.ghost;
    scene.view.state.ghost.at = at;
    scene.view.state.player.health = mood.health;
    if (mood.ghost.in_trap) {  // the end of the ritual
      scene.view.state.ritual.carried = {true, true, true};
      scene.view.state.ritual.name_solved = scene.view.state.ritual.date_solved = true;
      scene.view.state.ritual.awake = scene.view.state.ritual.started = scene.view.state.ritual.trapped = true;
      scene.view.state.padlock.open = true;
    }
    ui::Window window([](const ui::Command&) {}, [] {}, {.language = language, .target = mood.target, .cheats = {.peaceful = mood.peaceful}});
    window.use_coat_painter(&Canvas::mark_coat);
    constexpr std::array kShown{Page::kTasks, Page::kCircle, Page::kEndings, Page::kGhostSight, Page::kCheats};
    window.open(kShown[i % kShown.size()]);
    take(window, scene, true, folder + "mood_" + mood.name + ".bmp", 2 * kUntilRest);
  }
}

}  // namespace

// Every material on Miyuki and on the first aid kit. `half`: the first four or the last four.
void coats(const std::string& folder, i18n::Language language, const Scene& scene, bool half) {
  for (int i = half ? 5 : 1; i <= (half ? 8 : 4); ++i) {
    ui::Preferences preferences = chosen(language, {});
    const game::Coats all{.hidden = {.material = static_cast<game::Material>(i), .own_color = false, .color = 0x30C8FF}, .visible = {.material = static_cast<game::Material>(i), .own_color = false, .color = 0xFF5A3C}};
    preferences.sight.ghost_coats = preferences.sight.item_coats = all;
    ui::Window window([](const ui::Command&) {}, [] {}, preferences);
    window.use_coat_painter(&Canvas::mark_coat);
    window.open(Page::kGhostSight);
    take(window, scene, true, folder + "coat_" + std::to_string(i) + ".bmp");
    window.open(Page::kItemSight);
    take(window, scene, true, folder + "coat_kit_" + std::to_string(i) + ".bmp");
  }
}

int main(int argc, char** argv) {
  report_to_console();
  if (argc < 4) return 2;
  const std::string folder = std::string(argv[1]) + "/";
  const i18n::Language language = i18n::language_with(argv[2]).value_or(i18n::Language::kEnglish);
  const std::string_view what = argv[3];
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = {kWidth, kHeight};
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  ui::Window::setup();
  const Scene scene = scene_from(argc > 4 ? argv[4] : nullptr);
  for (const char third : {'1', '2', '3'}) {
    if (what == std::string("pages_") + third) some_pages(folder, language, scene, static_cast<std::size_t>(third - '1'));
  }
  if (what == "stairs" && argc > 4) stairs(folder, language, scene, argv[4]);
  if (what == "plans") plans(folder, language, scene);
  if (what == "doors") doors(folder, language, scene);
  if (what == "elsewhere") wrong_level(folder, language, scene);
  if (what == "jumps") after_a_jump(folder, language, scene);
  if (what == "motion") motion(folder, language, scene);
  if (what == "coats_1" || what == "coats_2") coats(folder, language, scene, what == "coats_2");
  if (what == "moods_1" || what == "moods_2") moods(folder, language, scene, what == "moods_2");
  ImGui::DestroyContext();
  return 0;
}
