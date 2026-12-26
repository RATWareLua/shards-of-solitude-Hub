#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>

#include "ui/context.hh"

namespace sos::ui {
namespace {

constexpr float kTitle = 34;
constexpr float kAbout = 21;
constexpr float kValues = 0.52F;  // where the live numbers of a row begin
constexpr float kSwitch = 118;    // units on the right of a row

// What a cheat does; `lit` goes from 0 to 1 when it is on.
void draw_words(const Context& ui, const Place& row, i18n::Text name, i18n::Text about, float lit, float hover) {
  const Skin& skin = ui.skin;
  const Theme& now = skin.theme();
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const float wrap = row.size.x * kValues - skin.px(50);
  const ImVec2 title = skin.measure(Face::kHeading, kTitle, ui.tr(name), wrap);
  const ImVec2 words = skin.measure(Face::kBody, kAbout, ui.tr(about), wrap);
  const float x = row.at.x + skin.px(22);
  const float y = row.at.y + (row.size.y - title.y - words.y) / 2;
  skin.label(draw, Face::kHeading, kTitle, {x, y}, ornament::mixed(now.text, now.trim, std::max(lit, 0.5F * hover)), ui.tr(name), wrap);
  skin.label(draw, Face::kBody, kAbout, {x, y + title.y}, skin.tone(Tone::kMuted), ui.tr(about), wrap);
}

// A row that is a switch as a whole. Returns true when it was changed.
bool draw_switch(const Context& ui, const Place& row, i18n::Text name, i18n::Text about, bool& value) {
  const Skin& skin = ui.skin;
  const Theme& now = skin.theme();
  ImGui::SetCursorScreenPos(row.at);
  const Touch touch = skin.touch(name.key(), row.size);
  if (touch.clicked) value = !value;
  const float lit = Skin::animate(touch.id + 1, value ? 1.0F : 0.0F, 8);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImU32 warm = faded(ornament::mixed(now.trim, now.lining, lit), 0.06F * touch.hover + 0.22F * lit);
  draw.AddRectFilledMultiColor(touch.from, touch.to, warm, faded(warm, 0), faded(warm, 0), warm);
  draw.AddRectFilled(touch.from, {touch.from.x + skin.px(4), touch.to.y}, faded(now.light, lit));
  draw_words(ui, row, name, about, lit, touch.hover);
  skin.rail(draw, {touch.to.x - skin.px(kSwitch / 2), touch.middle().y}, lit, touch.hover, 1.35F);
  return touch.clicked;
}

// What the cheat works on, as it is right now.
void draw_gauge(const Context& ui, const Place& row, i18n::Text name, double value, double limit, Tone tone) {
  const Skin& skin = ui.skin;
  const float height = skin.px(58);
  const float width = row.size.x * (1 - kValues) - skin.px(kSwitch + 24);
  ImGui::SetCursorScreenPos({row.at.x + row.size.x * kValues, row.at.y + (row.size.y - height) / 2});
  if (ImGui::BeginChild(name.key().data(), {width, height}, 0, ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoScrollbar)) skin.gauge(ui.tr(name), value, limit, tone);
  ImGui::EndChild();
}

void draw_line(const Context& ui, const Place& row, std::string_view line, Tone tone) {
  const Skin& skin = ui.skin;
  const ImVec2 box = skin.measure(Face::kBody, 23, line);
  skin.label(*ImGui::GetWindowDrawList(), Face::kBody, 23, {row.at.x + row.size.x * kValues, row.at.y + (row.size.y - box.y) / 2}, skin.tone(tone), line);
}

void draw_her_state(const Context& ui, const Place& row) {
  const game::Ghost& ghost = ui.view.state.ghost;
  if (!ghost.present) {
    draw_line(ui, row, ui.tr("cheats.no_ghost"), Tone::kMuted);
    return;
  }
  if (ui.preferences.cheats.peaceful && ui.view.state.level == game::Level::kFinalFight) {
    draw_line(ui, row, ui.tr("cheats.no_peace_here"), Tone::kBad);
    return;
  }
  const Mood mood = ui.skin.look().mood;
  const bool angry = mood == Mood::kDemon || mood == Mood::kFurious || mood == Mood::kHunting;
  std::string line = std::format("{}  ·  {}", ui.tr(name_of(mood)), ui.tr("common.meters", meters_between(ui.player.at, ghost.at)));
  if (ghost.sees_player) line.append("  ·  ").append(ui.tr("ghost.sees_you"));
  draw_line(ui, row, line, angry ? Tone::kBad : Tone::kGood);
}

}  // namespace

void draw_cheats(const Context& ui) {
  constexpr int kRows = 6;
  const Skin& skin = ui.skin;
  game::CheatSettings& cheats = ui.preferences.cheats;
  const game::Player& player = ui.view.state.player;
  const Card card(skin, 0, {}, free_place());
  const Place room = free_place();
  const float height = room.size.y / kRows;
  const auto row = [&](int index) { return Place{{room.at.x, room.at.y + height * static_cast<float>(index)}, {room.size.x, height - skin.px(6)}}; };
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImU32 thread = faded(skin.theme().trim, 0.35F);
  for (int i = 1; i < kRows; ++i) {
    const float y = room.at.y + height * static_cast<float>(i) - skin.px(3);
    draw.AddRectFilledMultiColor({room.at.x, y}, {room.at.x + room.size.x, y + skin.px(1.2F)}, thread, 0, 0, thread);
  }
  bool changed = false;
  changed |= draw_switch(ui, row(0), "cheats.immortal", "cheats.immortal_about", cheats.immortal);
  changed |= draw_switch(ui, row(1), "cheats.endless_stamina", "cheats.endless_stamina_about", cheats.endless_stamina);
  changed |= draw_switch(ui, row(2), "cheats.endless_ammo", "cheats.endless_ammo_about", cheats.endless_ammo);
  changed |= draw_switch(ui, row(3), "cheats.peaceful", "cheats.peaceful_about", cheats.peaceful);
  changed |= draw_switch(ui, row(4), "cheats.noclip", "cheats.noclip_about", cheats.noclip);
  if (player.present) {
    draw_gauge(ui, row(0), "cheats.health", player.health, player.max_health, Tone::kBad);
    draw_gauge(ui, row(1), "cheats.stamina", player.stamina, player.max_stamina, Tone::kGood);
    if (player.pistol) {
      draw_gauge(ui, row(2), "cheats.rounds", player.rounds, player.max_rounds, Tone::kStrong);
    } else {
      draw_line(ui, row(2), ui.tr("cheats.no_pistol"), Tone::kMuted);
    }
    draw_her_state(ui, row(3));
  } else {
    draw_line(ui, row(0), ui.tr("cheats.no_player"), Tone::kMuted);
  }
  const Place last = row(5);
  draw_words(ui, last, "cheats.speed", "cheats.speed_about", 0, 0);
  const float tall = skin.px(80);
  ImGui::SetCursorScreenPos({last.at.x + last.size.x * kValues - skin.px(18), last.at.y + (last.size.y - tall) / 2});
  if (ImGui::BeginChild("speed", {last.size.x * (1 - kValues) + skin.px(18), tall}, 0, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
    changed |= skin.slider("##speed", {}, cheats.speed, game::kMinSpeed, game::kMaxSpeed, 0.25F, std::format("x{:.2f}", cheats.speed));
  }
  ImGui::EndChild();
  if (changed) ui.save_preferences();
}

}  // namespace sos::ui
