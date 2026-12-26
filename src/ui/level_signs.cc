#include "ui/level_signs.hh"

#include <algorithm>

namespace sos::ui {
namespace {

void draw_seal(const Skin& skin, ImDrawList& draw, ImVec2 center, float radius, game::Level level, float lit) {
  const Theme own = theme_of(level);
  if (lit > 0.01F) ornament::glow(draw, center, radius * 2.1F, faded(own.light, 0.5F * lit));
  draw.AddCircleFilled(center, radius, own.paper, 28);
  draw.AddCircle(center, radius, own.lining, 28, skin.px(2));
  skin.centered(draw, Face::kBrush, radius * 1.25F / skin.px(1), center, own.seal, character_of(level));
}

}  // namespace

void open_level(const Context& ui, game::Level level) { ui.send({.kind = Command::Kind::kOpenLevel, .level = level}); }

std::string level_names(const Context& ui, story::Ending ending) {
  std::string names;
  for (const game::Level level : story::info_of(ending).levels()) {
    const game::LevelInfo* const info = game::find_level(level);
    if (info == nullptr) continue;
    if (!names.empty()) names += ", ";
    names += ui.tr(info->name);
  }
  return names;
}

float level_signs(const Context& ui, ImDrawList* draw, ImVec2 at, float width, story::Ending ending) {
  constexpr float kSize = 19;
  const Skin& skin = ui.skin;
  const float line = skin.px(29);
  const float radius = skin.px(11.5F);
  const float gap = skin.px(13);
  const std::string_view lead = ui.tr("plan.levels");
  if (draw != nullptr) skin.label(*draw, Face::kBody, kSize, {at.x, at.y + (line - skin.measure(Face::kBody, kSize, lead).y) / 2}, skin.tone(Tone::kMuted), lead);
  float x = skin.measure(Face::kBody, kSize, lead).x + gap * 0.7F;
  float y = 0;
  for (const game::Level level : story::info_of(ending).levels()) {
    const game::LevelInfo* const info = game::find_level(level);
    if (info == nullptr) continue;
    const bool here = level == ui.view.state.level;
    const std::string_view name = ui.tr(info->name);
    const ImVec2 box = skin.measure(Face::kBody, kSize, name);
    const float wide = 2 * radius + skin.px(6) + box.x;
    if (x > 0 && x + wide > width) {
      x = 0;
      y += line;
    }
    if (draw != nullptr) {
      const float middle = at.y + y + line / 2;
      draw_seal(skin, *draw, {at.x + x + radius, middle}, radius, level, here ? 1.0F : 0.0F);
      skin.label(*draw, Face::kBody, kSize, {at.x + x + 2 * radius + skin.px(6), middle - box.y / 2}, here ? skin.tone(Tone::kStrong) : faded(skin.theme().text, 0.88F), name);
    }
    x += wide + gap;
  }
  return y + line;
}

void level_buttons(const Context& ui, story::Ending ending) {
  constexpr float kSize = 24;
  const Skin& skin = ui.skin;
  const float gap = skin.px(8);
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const std::vector<game::Level> levels = story::info_of(ending).levels();
  const auto columns = static_cast<std::size_t>(std::max(room.x / skin.px(210), 1.0F));
  const auto rows = static_cast<float>((levels.size() + columns - 1) / columns);
  // In a small card they are lower, so that all of them are seen.
  const float height = std::clamp(room.y / rows - gap, skin.px(34), skin.px(48));
  const ImVec2 size{(room.x - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns), height};
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {gap, gap});
  std::size_t index = 0;
  for (const game::Level level : levels) {
    const game::LevelInfo* const info = game::find_level(level);
    if (info == nullptr) continue;
    if (index++ % columns != 0) ImGui::SameLine(0, gap);
    const Touch place = skin.touch(info->map, size);
    const Theme& now = skin.theme();
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    ornament::plate(draw, place.from, place.to, skin.px(6), ornament::mixed(now.silk_low, now.cloth, 0.4F + 0.4F * place.hover), faded(now.trim, 0.45F + 0.45F * place.hover), skin.px(1.4F));
    const float radius = height / 3;
    draw_seal(skin, draw, {place.from.x + skin.px(10) + radius, place.middle().y}, radius, level, place.hover);
    const std::string_view name = ui.tr(info->name);
    const float left = skin.px(20) + 2 * radius;
    // A long name is written a little smaller.
    const float own = kSize * std::min((size.x - left - skin.px(8)) / std::max(skin.measure(Face::kBody, kSize, name).x, 1.0F), 1.0F);
    skin.label(draw, Face::kBody, own, {place.from.x + left, place.middle().y - skin.measure(Face::kBody, own, name).y / 2}, ornament::mixed(now.text, now.trim, place.hover), name);
    if (place.clicked) open_level(ui, level);
  }
  ImGui::PopStyleVar();
}

}  // namespace sos::ui
