#include <algorithm>
#include <optional>
#include <string>

#include "ui/context.hh"
#include "ui/frame.hh"
#include "ui/level_signs.hh"

namespace sos::ui {
namespace {

// A place of the game with words under it. `lit`: from 0 to 1, the chosen one.
struct Tile {
  Touch touch;
  float lit = 0;
  ImVec2 words;  // where the text under the picture begins
  float wrap = 0;
};
Tile draw_tile(const Context& ui, std::string_view id, art::Picture picture, const Place& place, float picture_height, bool chosen, bool possible) {
  const Skin& skin = ui.skin;
  const Theme& now = skin.theme();
  ImGui::SetCursorScreenPos(place.at);
  Tile tile{.touch = skin.touch(id, place.size)};
  const Touch& touch = tile.touch;
  tile.lit = Skin::animate(touch.id + 1, chosen ? 1.0F : 0.0F, 6);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImU32 top = ornament::mixed(ornament::mixed(now.silk, now.cloth, 0.5F + 0.25F * touch.hover), now.lining, 0.35F * tile.lit);
  draw.AddRectFilledMultiColor(touch.from, touch.to, faded(top, 0.95F), faded(top, 0.95F), faded(now.silk_low, 0.95F), faded(now.silk_low, 0.95F));
  const float edge = skin.px(9);
  const float light = possible ? 0.72F + 0.28F * std::max(tile.lit, touch.hover) : 0.12F + 0.3F * touch.hover;
  // The view slides a little when the cursor comes.
  draw_still(skin, draw, picture, {touch.from.x + edge, touch.from.y + edge}, {touch.to.x - edge, touch.from.y + edge + picture_height}, light, 0.5F * touch.hover);
  if (tile.lit > 0.01F) ornament::glow(draw, {touch.middle().x, touch.from.y + picture_height}, place.size.x * 0.5F, faded(now.light, 0.22F * tile.lit));
  draw_card_frame(skin, draw, touch.from, touch.to, std::max(tile.lit, 0.35F * touch.hover));
  tile.words = {touch.from.x + skin.px(28), touch.from.y + edge + picture_height + skin.px(8)};
  tile.wrap = touch.to.x - skin.px(28) - tile.words.x;
  return tile;
}

void draw_ending(const Context& ui, const story::EndingInfo& info, const Place& place) {
  const Skin& skin = ui.skin;
  const Theme& now = skin.theme();
  std::optional<story::Ending>& target = ui.preferences.target;
  const bool chosen = target == info.ending;
  const bool here = story::reachable_on(info.ending, ui.view.state.level);
  const float picture = place.size.x * 0.60F;
  const Tile tile = draw_tile(ui, info.id, still_of(info.ending), place, picture, chosen, here);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  // The two characters of the ending on a talisman that hangs over the picture.
  const Writing writing = writing_of(info.ending);
  const float tall = picture * 0.72F;
  const float wide = tall * 0.42F;
  const auto time = static_cast<float>(ImGui::GetTime());
  const ImVec2 strip{place.at.x + skin.px(24), place.at.y + skin.px(4)};
  skin.talisman(draw, strip, {strip.x + wide, strip.y + tall},
                {.character = writing.first, .second = writing.second, .awake = std::max(here ? 0.75F : 0.3F, tile.lit), .glow = tile.lit,
                 .angle = 0.03F * std::sin(time * 1.3F + place.at.x) * (1 + tile.touch.hover)});
  float y = tile.words.y;
  skin.label(draw, Face::kHeading, 35, {tile.words.x, y}, ornament::mixed(now.text, now.trim, tile.lit), ui.tr(info.name), tile.wrap);
  y += skin.measure(Face::kHeading, 35, ui.tr(info.name), tile.wrap).y;
  skin.label(draw, Face::kBody, 21, {tile.words.x, y}, faded(now.text, here || chosen ? 0.9F : 0.6F), ui.tr(info.condition), tile.wrap);
  const float signs = level_signs(ui, nullptr, {}, tile.wrap, info.ending);
  level_signs(ui, &draw, {tile.words.x, tile.touch.to.y - signs - skin.px(18)}, tile.wrap, info.ending);
  if (tile.lit > 0.01F) skin.stamp(draw, {tile.touch.to.x - skin.px(46), place.at.y + picture - skin.px(20)}, skin.px(26) * (1.4F - 0.4F * tile.lit), "了", tile.lit, 0.16F);
  if (!tile.touch.clicked) return;
  target = chosen ? std::nullopt : std::optional(info.ending);
  ui.save_preferences();
}

void draw_level(const Context& ui, const game::LevelInfo& info, const Place& place) {
  const Skin& skin = ui.skin;
  const bool now = ui.view.state.level == info.level;
  const float words = skin.px(68);
  const Tile tile = draw_tile(ui, info.map, still_of(info.level), place, place.size.y - words, now, true);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const float middle = tile.touch.to.y - words / 2 - skin.px(2);
  // Every level in its own colours.
  const Theme own = theme_of(info.level);
  const ImVec2 seal{place.at.x + skin.px(44), middle};
  draw.AddCircleFilled(seal, skin.px(20), own.paper, 32);
  draw.AddCircle(seal, skin.px(20), own.lining, 32, skin.px(2.4F));
  skin.centered(draw, Face::kBrush, 25, seal, own.seal, character_of(info.level));
  const ImVec2 box = skin.measure(Face::kHeading, 36, ui.tr(info.name));
  skin.label(draw, Face::kHeading, 36, {place.at.x + skin.px(76), middle - box.y / 2}, ornament::mixed(skin.theme().text, skin.theme().trim, std::max(tile.lit, tile.touch.hover)), ui.tr(info.name));
  if (now) {
    const std::string_view line = ui.tr("run.now");
    const ImVec2 size = skin.measure(Face::kBody, 20, line);
    skin.label(draw, Face::kBody, 20, {tile.touch.to.x - size.x - skin.px(24), middle - size.y / 2}, skin.tone(Tone::kStrong), line);
  }
  if (tile.touch.clicked) open_level(ui, info.level);
}

void draw_record(const Context& ui, const Place& place) {
  const game::Player& player = ui.view.state.player;
  const Card card(ui.skin, 1, ui.tr("run.record"), place, Surface::kPaper);
  if (!player.present) {
    ui.skin.text(ui.tr("cheats.no_player"), Tone::kMuted);
  } else {
    const auto rule = [&](i18n::Text name, bool broken) {
      ui.skin.fact(ui.tr(name), broken ? ui.tr("common.no") : ui.tr("common.yes"), broken ? Tone::kBad : Tone::kGood);
    };
    rule("run.no_trap_used", player.used_trap);
    rule("run.never_trapped", player.fell_into_trap);
    rule("run.no_music_box", player.used_music_box);
    rule("run.no_picture_failed", player.failed_picture);
  }
  ui.skin.space(6);
  const game::LevelInfo* current = game::find_level(ui.view.state.level);
  const float width = ImGui::GetContentRegionAvail().x;
  if (current != nullptr && current->playable && ui.skin.button(ui.tr("run.restart"), {width, 0}, ButtonLook::kPrimary)) open_level(ui, current->level);
  if (ui.skin.button(ui.tr("run.menu"), {width, 0})) open_level(ui, game::Level::kMenu);
}

// Four places in a row and two rows.
Place cell_of(const Context& ui, const Place& room, std::size_t index) {
  constexpr std::size_t kColumns = 4;
  const float gap = ui.skin.px(18);
  const ImVec2 size{(room.size.x - gap * (kColumns - 1)) / kColumns, (room.size.y - gap) / 2};
  return {{room.at.x + (size.x + gap) * static_cast<float>(index % kColumns), room.at.y + (size.y + gap) * static_cast<float>(index / kColumns)}, size};
}

}  // namespace

void draw_endings(const Context& ui) {
  const Place room = free_place();
  std::size_t index = 0;
  for (const story::EndingInfo& info : story::endings()) draw_ending(ui, info, cell_of(ui, room, index++));
  // The last place: how far the chosen one is.
  const Skin& skin = ui.skin;
  const Card card(skin, 1, ui.tr("plan.title"), cell_of(ui, room, index), Surface::kPaper);
  if (!ui.preferences.target) {
    skin.text(ui.tr("plan.no_target"));
    return;
  }
  if (ui.tasks.empty()) {
    skin.text(ui.tr("plan.other_level", ui.tr(story::info_of(*ui.preferences.target).name)));
    skin.section(ui.tr("plan.go"));
    level_buttons(ui, *ui.preferences.target);
    return;
  }
  const Progress progress = progress_of(ui.tasks);
  skin.fact(ui.tr("tasks.done"), ui.tr("tasks.progress", progress.done, progress.all), Tone::kStrong);
  skin.space(4);
  for (const story::Task& task : ui.tasks) {
    if (task.state == story::TaskState::kOpen && !task.optional) skin.text(ui.tr(task.text));
  }
  skin.space(6);
  if (skin.button(ui.tr("page.tasks"), {ImGui::GetContentRegionAvail().x, 0}, ButtonLook::kPrimary)) ui.page = Page::kTasks;
}

void draw_levels(const Context& ui) {
  const Place room = free_place();
  std::size_t index = 0;
  for (const game::LevelInfo& info : game::kLevelList) {
    if (info.playable) draw_level(ui, info, cell_of(ui, room, index++));
  }
  draw_record(ui, cell_of(ui, room, index));
}

}  // namespace sos::ui
