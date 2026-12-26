#include <algorithm>
#include <array>
#include <cmath>
#include <format>

#include "ui/context.hh"
#include "ui/frame.hh"
#include "ui/radar_view.hh"

namespace sos::ui {
namespace {

// The screen of the game with a place for the radar in every corner.
bool draw_corners(const Context& ui, float height) {
  constexpr std::array kCorners{Corner::kTopLeft, Corner::kTopRight, Corner::kBottomLeft, Corner::kBottomRight};
  const Skin& skin = ui.skin;
  RadarSettings& radar = ui.preferences.radar;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  skin.label(draw, Face::kBody, 24, {at.x + skin.px(14), at.y + skin.px(6)}, skin.tone(Tone::kText), ui.tr("radar.corner"));
  const float wide = height * 1.77F;
  const ImVec2 from{at.x + width - wide - skin.px(14), at.y};
  const ImVec2 to{from.x + wide, from.y + height};
  draw_still(skin, draw, art::Picture::kCorridor, from, to, 0.55F);
  const ImVec2 cell{wide * 0.3F, height * 0.42F};
  const float edge = skin.px(8);
  bool changed = false;
  for (std::size_t i = 0; i < kCorners.size(); ++i) {
    const bool right = i % 2 == 1;
    const bool low = i >= 2;
    const ImVec2 corner{right ? to.x - cell.x - edge : from.x + edge, low ? to.y - cell.y - edge : from.y + edge};
    ImGui::SetCursorScreenPos(corner);
    ImGui::PushID(static_cast<int>(i));
    const Touch touch = skin.touch("corner", cell);
    ImGui::PopID();
    const float lit = Skin::animate(touch.id + 1, radar.corner == kCorners[i] ? 1.0F : 0.0F, 8);
    const ImU32 fill = faded(ornament::mixed(skin.theme().silk_low, skin.theme().lining, lit), 0.55F + 0.35F * std::max(lit, touch.hover));
    const ImVec2 middle = touch.middle();
    if (radar.round) {
      draw.AddCircleFilled(middle, cell.y / 2, fill);
      draw.AddCircle(middle, cell.y / 2, faded(skin.theme().trim, 0.4F + 0.6F * std::max(lit, touch.hover)), 0, skin.px(1.6F));
    } else {
      draw.AddRectFilled({middle.x - cell.y / 2, touch.from.y}, {middle.x + cell.y / 2, touch.to.y}, fill);
      draw.AddRect({middle.x - cell.y / 2, touch.from.y}, {middle.x + cell.y / 2, touch.to.y}, faded(skin.theme().trim, 0.4F + 0.6F * std::max(lit, touch.hover)), 0, skin.px(1.6F));
    }
    if (lit > 0.01F) ornament::diamond(draw, middle, skin.px(7) * lit, skin.theme().trim);
    if (!touch.clicked) continue;
    radar.corner = kCorners[i];
    changed = true;
  }
  ImGui::SetCursorScreenPos({at.x, at.y});
  ImGui::Dummy({width, height});
  return changed;
}

}  // namespace

void draw_radar_page(const Context& ui) {
  const Skin& skin = ui.skin;
  const i18n::Translator& tr = ui.tr;
  RadarSettings& radar = ui.preferences.radar;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float left = room.size.x * 0.52F;
  bool changed = false;
  {
    const Card card(skin, 0, {}, {room.at, {left, room.size.y}});
    changed |= skin.toggle(tr("radar.on"), tr("radar.on_about"), radar.on);
    changed |= skin.toggle(tr("radar.ways"), tr("radar.ways_about"), radar.ways);
    changed |= skin.toggle(tr("radar.turns"), tr("radar.turns_about"), radar.turns);
    changed |= skin.toggle(tr("radar.round"), tr("radar.round_about"), radar.round);
    changed |= skin.toggle(tr("settings.goal"), tr("settings.goal_about"), ui.preferences.goal_hud);
    skin.space(4);
    changed |= skin.slider(tr("radar.size"), {}, radar.size, RadarSettings::kMinSize, RadarSettings::kMaxSize, 20, std::format("{:.0f}", radar.size));
    changed |= skin.slider(tr("radar.zoom"), {}, radar.zoom, RadarSettings::kMinZoom, RadarSettings::kMaxZoom, 0.1F, std::format("x{:.1f}", radar.zoom));
    changed |= skin.slider(tr("radar.opacity"), {}, radar.opacity, RadarSettings::kMinOpacity, 1, 0.05F, std::format("{:.0f}%", radar.opacity * 100));
    skin.space(4);
    changed |= draw_corners(ui, skin.px(136));
  }
  {
    // Just as large as it will be in the game.
    const Place place{{room.at.x + left + gap, room.at.y}, {room.size.x - left - gap, room.size.y}};
    const Card card(skin, 1, {}, place);
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    const float words = skin.px(56);
    const ImVec2 to{at.x + size.x, at.y + size.y - words};
    draw_still(skin, draw, art::Picture::kCorridor, at, to, 0.95F);
    const float side = std::min({skin.px(radar.size), size.x - skin.px(40), size.y - words - skin.px(40)});
    draw_radar(ui, draw, {(at.x + to.x - side) / 2, (at.y + to.y - side) / 2}, side);
    ImGui::SetCursorScreenPos({at.x, to.y + skin.px(8)});
    skin.text(tr("radar.filter_about"), Tone::kMuted);
  }
  if (changed) ui.save_preferences();
}

}  // namespace sos::ui
