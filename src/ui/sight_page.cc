#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>

#include "ui/coat_art.hh"
#include "ui/context.hh"
#include "ui/frame.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

using game::Coat;

// All the materials by name; what they look like is shown on the picture beside them.
bool draw_materials(const Context& ui, Coat& coat) {
  constexpr std::size_t kInRow = 5;
  const Skin& skin = ui.skin;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float gap = skin.px(8);
  const ImVec2 size{(width - gap * (kInRow - 1)) / kInRow, skin.px(44)};
  bool changed = false;
  for (std::size_t i = 0; i < game::kMaterials; ++i) {
    const game::MaterialInfo& info = game::kMaterialList[i];
    ImGui::SetCursorScreenPos({at.x + (size.x + gap) * static_cast<float>(i % kInRow), at.y + (size.y + gap) * static_cast<float>(i / kInRow)});
    if (!skin.choice(ui.tr(info.name), coat.material == info.material, size) || coat.material == info.material) continue;
    coat.material = info.material;
    changed = true;
  }
  constexpr auto kRows = static_cast<float>((game::kMaterials + kInRow - 1) / kInRow);
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy({width, kRows * size.y + (kRows - 1) * gap});
  return changed;
}

ImU32 screen(std::uint32_t color) { return IM_COL32(color >> 16U & 0xFFU, color >> 8U & 0xFFU, color & 0xFFU, 255); }

// Its own colour, some ready ones, and a strip with all of them.
bool draw_colors(const Context& ui, Coat& coat, ImU32 own) {
  constexpr std::array<std::uint32_t, 12> kReady{0xFF4A6E, 0xFF2A1A, 0xFF8A2A, 0xFFD84A, 0x9BE84A, 0x3CE88C, 0x3CE8E0, 0x4AA8FF, 0x6A6AFF, 0xB46AFF, 0xFF6AD8, 0xF4F0EA};
  const Skin& skin = ui.skin;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float side = skin.px(34);
  bool changed = false;
  const auto swatch = [&](int id, ImVec2 from, float wide, ImU32 tint, bool chosen) {
    ImGui::SetCursorScreenPos(from);
    ImGui::PushID(id);
    const Touch touch = skin.touch("color", {wide, side});
    ImGui::PopID();
    const float lit = Skin::animate(touch.id + 1, chosen ? 1.0F : 0.0F, 9);
    const float small = skin.px(4) * (1 - std::max(lit, 0.6F * touch.hover));
    ornament::plate(draw, {touch.from.x + small, touch.from.y + small}, {touch.to.x - small, touch.to.y - small}, skin.px(6), tint,
                    faded(ornament::mixed(IM_COL32_BLACK, IM_COL32_WHITE, std::max(lit, touch.hover)), 0.5F + 0.5F * lit), skin.px(1.4F + 1.2F * lit));
    return touch.clicked;
  };
  const std::string_view name = ui.tr("sight.own_color");
  const float wide = skin.measure(Face::kBody, 22, name).x + skin.px(34);
  if (swatch(0, at, wide, own, coat.own_color)) {
    coat.own_color = true;
    changed = true;
  }
  const bool bright = (own & 0xFFU) + (own >> 8U & 0xFFU) + (own >> 16U & 0xFFU) > 330;
  skin.centered(draw, Face::kBody, 22, {at.x + wide / 2, at.y + side / 2 - skin.px(1)}, bright ? IM_COL32(24, 14, 12, 255) : IM_COL32_WHITE, name);
  const float start = at.x + wide + skin.px(14);
  const float step = (at.x + width - start) / static_cast<float>(kReady.size());
  for (std::size_t i = 0; i < kReady.size(); ++i) {
    const bool chosen = !coat.own_color && coat.color == kReady[i];
    if (!swatch(static_cast<int>(i) + 1, {start + step * static_cast<float>(i), at.y}, std::min(side, step - skin.px(4)), screen(kReady[i]), chosen)) continue;
    coat.own_color = false;
    coat.color = kReady[i];
    changed = true;
  }
  // The rainbow: the colour under the cursor while the button is held.
  constexpr int kParts = 24;
  const float top = at.y + side + skin.px(10);
  const float tall = skin.px(18);
  const auto hue = [](float share) { return ImGui::ColorConvertFloat4ToU32([share] {
      ImVec4 color{0, 0, 0, 1};
      ImGui::ColorConvertHSVtoRGB(share, 0.78F, 1, color.x, color.y, color.z);
      return color;
    }()); };
  ImGui::SetCursorScreenPos({at.x, top});
  const Touch strip = skin.touch("rainbow", {width, tall});
  for (int i = 0; i < kParts; ++i) {
    const float a = static_cast<float>(i) / kParts;
    const float b = static_cast<float>(i + 1) / kParts;
    draw.AddRectFilledMultiColor({at.x + width * a, top}, {at.x + width * b, top + tall}, hue(a), hue(b), hue(b), hue(a));
  }
  draw.AddRect({at.x, top}, {at.x + width, top + tall}, faded(skin.theme().trim, 0.5F + 0.5F * strip.hover), 0, skin.px(1.4F));
  if (ImGui::IsItemActive()) {
    const ImU32 tint = hue(std::clamp((ImGui::GetIO().MousePos.x - at.x) / width, 0.0F, 0.999F));
    coat.own_color = false;
    coat.color = (tint & 0xFFU) << 16U | (tint & 0xFF00U) | (tint >> 16U & 0xFFU);
  }
  changed |= ImGui::IsItemDeactivated();
  if (!coat.own_color) {
    const ImVec4 color = ImGui::ColorConvertU32ToFloat4(screen(coat.color));
    float h = 0;
    float s = 0;
    float v = 0;
    ImGui::ColorConvertRGBtoHSV(color.x, color.y, color.z, h, s, v);
    if (s > 0.1F) {
      const float x = at.x + width * h;
      draw.AddRectFilled({x - skin.px(4), top - skin.px(4)}, {x + skin.px(4), top + tall + skin.px(4)}, screen(coat.color), skin.px(2));
      draw.AddRect({x - skin.px(4), top - skin.px(4)}, {x + skin.px(4), top + tall + skin.px(4)}, IM_COL32_WHITE, 0, skin.px(1.6F));
    }
  }
  ImGui::SetCursorScreenPos(at);
  ImGui::Dummy({width, side + skin.px(12) + tall});
  return changed;
}

bool draw_coat(const Context& ui, int order, i18n::Text title, Coat& coat, ImU32 own, const Place& place) {
  const Skin& skin = ui.skin;
  const Card card(skin, order, ui.tr(title), place);
  bool changed = draw_materials(ui, coat);
  skin.space(8);
  changed |= draw_colors(ui, coat, own);
  changed |= skin.slider(ui.tr("sight.strength"), {}, coat.strength, 0, 1, 0.05F, std::format("{:.0f}%", coat.strength * 100));
  return changed;
}

// The two coats on the left, and how they look together on the right. Returns the place that is left under the picture.
// `share`: how much of the height the picture takes.
Place draw_both(const Context& ui, Model model, game::Coats& coats, ImU32 own, i18n::Text about, float share, bool& changed) {
  const Skin& skin = ui.skin;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float left = room.size.x * 0.57F;
  const float tall = (room.size.y - gap) / 2;
  changed |= draw_coat(ui, 0, "sight.hidden", coats.hidden, own, {room.at, {left, tall}});
  changed |= draw_coat(ui, 1, "sight.visible", coats.visible, own, {{room.at.x, room.at.y + tall + gap}, {left, tall}});
  const float x = room.at.x + left + gap;
  const float right = room.size.x - left - gap;
  const float words = skin.px(62);
  const float high = (room.size.y - gap) * share;
  {
    const Card card(skin, 2, {}, {{x, room.at.y}, {right, high}});
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    draw_coats(skin, *ImGui::GetWindowDrawList(), model, coats, own, {ui.tr("sight.hidden"), ui.tr("sight.visible")}, at, {at.x + size.x, at.y + size.y - words});
    ImGui::SetCursorScreenPos({at.x, at.y + size.y - words + skin.px(10)});
    skin.text(ui.tr(about), Tone::kMuted);
  }
  return {{x, room.at.y + high + gap}, {right, room.size.y - high - gap}};
}

// Every item that can wear a coat with its picture: a click puts the coat on or takes it off. The name of the one under the
// cursor stands below.
bool draw_wardrobe(const Context& ui, game::Wardrobe& worn) {
  constexpr std::size_t kInRow = 7;
  constexpr std::size_t kCount = static_cast<std::size_t>(std::ranges::count_if(game::kThingList, [](const game::ThingInfo& info) { return game::wears_coat(info.thing); }));
  constexpr std::size_t kRows = (kCount + kInRow - 1) / kInRow;
  const Skin& skin = ui.skin;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const ImVec2 room = ImGui::GetContentRegionAvail();
  const float gap = skin.px(6);
  const float foot = skin.px(44);
  const ImVec2 size{(room.x - gap * (kInRow - 1)) / kInRow, (room.y - foot - gap * static_cast<float>(kRows)) / static_cast<float>(kRows)};
  std::string_view named;
  bool changed = false;
  std::size_t place = 0;
  std::size_t on = 0;
  for (const game::ThingInfo& info : game::kThingList) {
    if (!game::wears_coat(info.thing)) continue;
    bool& wears = worn[static_cast<std::size_t>(info.thing)];
    ImGui::SetCursorScreenPos({at.x + (size.x + gap) * static_cast<float>(place % kInRow), at.y + (size.y + gap) * static_cast<float>(place / kInRow)});
    ++place;
    const Touch touch = skin.touch(info.name.key(), size);
    if (touch.clicked) {
      wears = !wears;
      changed = true;
    }
    if (touch.hovered) named = ui.tr(info.name);
    on += wears ? 1 : 0;
    const float lit = Skin::animate(touch.id + 1, wears ? 1.0F : 0.0F, 9);
    const ImU32 own = tint_of(skin, info.thing);
    const float cut = skin.px(5);
    const ImU32 ground = ornament::mixed(skin.theme().silk_low, own, 0.05F + 0.24F * lit);
    const ImU32 edge = ornament::mixed(skin.theme().trim, own, lit);
    ornament::plate(draw, touch.from, touch.to, cut, faded(ground, 0.55F + 0.35F * std::max(lit, touch.hover)), faded(edge, 0.22F + 0.78F * std::max(lit, 0.5F * touch.hover)), skin.px(1.2F + 0.6F * lit));
    const float half = std::min(size.x, size.y) * (0.4F + 0.03F * touch.hover);
    if (const auto picture = picture_of(info.thing)) {
      draw_thing(skin, draw, *picture, touch.middle(), half, 0.12F + 0.88F * lit);
    } else {
      ornament::heart(draw, touch.middle(), half * 0.8F, faded(own, 0.3F + 0.7F * lit));
    }
  }
  const float low = at.y + room.y - foot + skin.px(6);
  const std::string count = named.empty() ? ui.tr("sight.worn_count", on, kCount) : std::string(named);
  const ImVec2 words = skin.measure(Face::kBody, 22, count);
  const ImVec2 button{skin.px(112), foot - skin.px(6)};
  skin.label(draw, Face::kBody, 22, {at.x, low + (button.y - words.y) / 2}, skin.tone(named.empty() ? Tone::kMuted : Tone::kText), count);
  const auto put_all = [&](i18n::Text name, float x, bool value) {
    ImGui::SetCursorScreenPos({x, low});
    if (!skin.button(ui.tr(name), button)) return;
    for (const game::ThingInfo& info : game::kThingList) worn[static_cast<std::size_t>(info.thing)] = value && game::wears_coat(info.thing);
    changed = true;
  };
  put_all("sight.worn_none", at.x + room.x - button.x, false);
  put_all("sight.worn_all", at.x + room.x - 2 * button.x - gap, true);
  return changed;
}

}  // namespace

void draw_ghost_sight(const Context& ui) {
  bool changed = false;
  (void)draw_both(ui, Model::kMiyuki, ui.preferences.sight.ghost_coats, tint_of(ui.skin, game::Thing::kGhost), "sight.own_ghost_about", 1, changed);
  if (changed) ui.save_preferences();
}

void draw_item_sight(const Context& ui) {
  game::SightSettings& sight = ui.preferences.sight;
  bool changed = false;
  const Place rest = draw_both(ui, Model::kItem, sight.item_coats, tint_of(ui.skin, game::Thing::kOfferingFirst), "sight.own_item_about", 0.45F, changed);
  {
    const Card card(ui.skin, 3, ui.tr("sight.worn"), rest);
    changed |= draw_wardrobe(ui, sight.worn);
  }
  if (changed) ui.save_preferences();
}

}  // namespace sos::ui
