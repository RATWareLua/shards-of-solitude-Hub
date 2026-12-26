#include <algorithm>
#include <array>
#include <format>
#include <iterator>
#include <vector>

#include "ui/context.hh"
#include "ui/frame.hh"
#include "ui/map_view.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

// Every language is called by its own name, so it can be found from any other.
bool language_choice(const Context& ui) {
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float width = (ImGui::GetContentRegionAvail().x - gap * (i18n::kLanguages - 1)) / i18n::kLanguages;
  i18n::Language& chosen = ui.preferences.language;
  bool changed = false;
  for (const i18n::LanguageInfo& info : i18n::kLanguageList) {
    if (&info != std::begin(i18n::kLanguageList)) ImGui::SameLine();
    if (!ui.skin.choice(i18n::Translator(info.language)("language.name"), chosen == info.language, {width, ui.skin.px(46)})) continue;
    chosen = info.language;
    changed = true;
  }
  return changed;
}

// The screen of the game in small, with the menu and the radar as large as they are going to be.
void draw_screen(const Context& ui, float scale) {
  constexpr ImVec2 kScreen{1920, 1080};
  constexpr ImVec2 kMenu{1740, 1010};
  constexpr float kEdge = 28;
  const Skin& skin = ui.skin;
  const Theme& now = skin.theme();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float unit = std::min(room.x / kScreen.x, (room.y - skin.px(8)) / kScreen.y);
  if (unit * kScreen.y < skin.px(60)) return;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 from{at.x + (room.x - kScreen.x * unit) / 2, at.y + skin.px(4)};
  const ImVec2 to{from.x + kScreen.x * unit, from.y + kScreen.y * unit};
  draw_still(skin, draw, art::Picture::kCorridor, from, to, 0.9F);
  draw.PushClipRect(from, to, true);
  const float size = scale * unit;
  const RadarSettings& radar = ui.preferences.radar;
  if (radar.on) {
    const bool right = radar.corner == Corner::kTopRight || radar.corner == Corner::kBottomRight;
    const bool lower = radar.corner == Corner::kBottomLeft || radar.corner == Corner::kBottomRight;
    const float side = radar.size * size;
    const ImVec2 corner{right ? to.x - kEdge * size - side : from.x + kEdge * size, lower ? to.y - kEdge * size - side : from.y + kEdge * size};
    draw.AddRectFilled(corner, {corner.x + side, corner.y + side}, faded(now.silk_low, 0.8F), radar.round ? side / 2 : 0);
    draw.AddRect(corner, {corner.x + side, corner.y + side}, faded(now.trim, 0.8F), radar.round ? side / 2 : 0, skin.px(1.2F));
  }
  const ImVec2 half{std::min(kMenu.x * scale, kScreen.x) * unit / 2, std::min(kMenu.y * scale, kScreen.y) * unit / 2};
  const ImVec2 middle{(from.x + to.x) / 2, (from.y + to.y) / 2};
  const ImVec2 a{middle.x - half.x, middle.y - half.y};
  const ImVec2 b{middle.x + half.x, middle.y + half.y};
  draw.AddRectFilled(a, b, faded(now.silk, 0.72F));
  draw_card_frame(skin, draw, a, b, 0.6F);
  const float seam = a.x + 348 * size;
  draw.AddLine({seam, a.y}, {seam, b.y}, now.lining, skin.px(3));
  skin.centered(draw, Face::kBrush, 260 * size / skin.px(1), {(seam + b.x) / 2, middle.y}, faded(now.trim, 0.7F), "令");
  draw.PopClipRect();
  ImGui::Dummy({room.x, kScreen.y * unit + skin.px(4)});
}

// The characters of her moods, and two signs of the map that stand for no thing.
void draw_moods(const Context& ui, const Place& place) {
  constexpr float kSize = 21;
  constexpr std::array kMoods{Mood::kCalm, Mood::kHunting, Mood::kFurious, Mood::kDemon, Mood::kSealed, Mood::kPeaceful};
  const Skin& skin = ui.skin;
  const Card card(skin, 0, ui.tr("thing.ghost"), place, Surface::kPaper);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  constexpr std::size_t kSigns = kMoods.size() + 2;
  const float step = width / static_cast<float>(kSigns);
  for (std::size_t i = 0; i < kSigns; ++i) {
    const ImVec2 middle{at.x + step * (static_cast<float>(i) + 0.5F), at.y + skin.px(26)};
    const bool up = i == kMoods.size();
    if (i < kMoods.size()) {
      skin.stamp(draw, middle, skin.px(23), character_of(kMoods[i]));
    } else {
      draw_step_sign(draw, middle, skin.px(14), up, skin.theme().seal);
    }
    const std::string_view name = i < kMoods.size() ? ui.tr(name_of(kMoods[i])) : up ? ui.tr("settings.above") : ui.tr("settings.below");
    skin.centered(draw, Face::kBody, kSize, {middle.x, at.y + skin.px(66)}, skin.theme().ink, name);
  }
}

// Every thing with the sign it has on the map and in the game.
void draw_things(const Context& ui, std::size_t group, int columns, const Place& place) {
  constexpr i18n::Text kGroupNames[game::kGroups] = {"group.goal", "group.supply", "group.place", "group.danger"};
  const Skin& skin = ui.skin;
  const Card card(skin, static_cast<int>(group) + 1, ui.tr(kGroupNames[group]), place);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const float width = ImGui::GetContentRegionAvail().x;
  const auto count = std::ranges::count(game::kThingList, static_cast<game::Group>(group), &game::ThingInfo::group);
  const int rows = static_cast<int>(count + columns - 1) / columns;
  const float row = std::min(skin.px(48), ImGui::GetContentRegionAvail().y / static_cast<float>(rows));
  const float column = width / static_cast<float>(columns);
  const ImVec2 start = ImGui::GetCursorScreenPos();
  int index = 0;
  for (const game::ThingInfo& info : game::kThingList) {
    if (static_cast<std::size_t>(info.group) != group) continue;
    const ImVec2 at{start.x + column * static_cast<float>(index / rows), start.y + row * static_cast<float>(index % rows)};
    ++index;
    draw_sign(skin, draw, {.thing = info.thing, .detail = 1}, {at.x + skin.px(24), at.y + row / 2}, skin.px(9), 1);
    const std::string_view name = ui.tr(info.name);
    // A long name is written a little smaller.
    const float size = 21 * std::min((column - skin.px(60)) / skin.measure(Face::kBody, 21, name).x, 1.0F);
    const ImVec2 box = skin.measure(Face::kBody, size, name);
    skin.label(draw, Face::kBody, size, {at.x + skin.px(54), at.y + (row - box.y) / 2}, skin.tone(Tone::kText), name);
  }
  ImGui::Dummy({width, row * static_cast<float>(rows)});
}

}  // namespace

void draw_menu_page(const Context& ui, bool& choosing_key, const std::function<void()>& unload) {
  const Skin& skin = ui.skin;
  const i18n::Translator& tr = ui.tr;
  Preferences& own = ui.preferences;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float high = skin.px(164);
  const float left = room.size.x * 0.6F;
  const float right = room.size.x - left - gap;
  const float x = room.at.x + left + gap;
  const float y = room.at.y + high + gap;
  const float low = room.size.y - high - gap;
  bool changed = false;
  {
    const Card card(skin, 0, tr("settings.language"), {room.at, {left, high}});
    changed |= language_choice(ui);
  }
  {
    const Card card(skin, 1, {}, {{x, room.at.y}, {right, high}});
    skin.space(20);
    if (skin.option(tr("settings.key"), choosing_key ? tr("settings.key_press") : tr("settings.key_about"), choosing_key ? "…" : menu_key_name(own.menu_key), choosing_key)) {
      choosing_key = !choosing_key;
    }
  }
  {
    const Card card(skin, 2, tr("settings.look"), {{room.at.x, y}, {left, low}});
    // The size changes when the slider is released: otherwise it would run away from the cursor.
    // A copy, not a reference: the storage moves its values when the slider adds its own.
    const ImGuiID scale_id = ImGui::GetID("scale");
    float scale = ImGui::GetStateStorage()->GetFloat(scale_id, own.scale);
    if (skin.slider(tr("settings.scale"), tr("settings.scale_about"), scale, kMinScale, kMaxScale, 0.05F, std::format("{:.0f}%", scale * 100))) {
      own.scale = scale;
      changed = true;
    }
    ImGui::GetStateStorage()->SetFloat(scale_id, scale);
    changed |= skin.toggle(tr("settings.goal"), tr("settings.goal_about"), own.goal_hud);
    draw_screen(ui, scale);
  }
  {
    const Card card(skin, 3, tr("settings.hub"), {{x, y}, {right, low}}, Surface::kPaper);
    skin.text(tr("settings.hub_about"));
    skin.space(10);
    if (skin.button(tr("settings.unload"), {ImGui::GetContentRegionAvail().x, 0})) unload();
  }
  if (changed) ui.save_preferences();
}

void draw_signs(const Context& ui) {
  const Skin& skin = ui.skin;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float high = skin.px(196);
  draw_moods(ui, {room.at, {room.size.x, high}});
  // The first group is the longest one: it stands in two columns.
  constexpr float kFirst = 2.1F;
  const float wide = (room.size.x - gap * (game::kGroups - 1)) / (game::kGroups - 1 + kFirst);
  float x = room.at.x;
  for (std::size_t group = 0; group < game::kGroups; ++group) {
    const float own = group == 0 ? wide * kFirst : wide;
    draw_things(ui, group, group == 0 ? 2 : 1, {{x, room.at.y + high + gap}, {own, room.size.y - high - gap}});
    x += own + gap;
  }
}

}  // namespace sos::ui
