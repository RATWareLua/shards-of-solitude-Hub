#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include "ui/context.hh"
#include "ui/frame.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

// A corridor of the game with the marks that are switched on.
class Sample {
 public:
  Sample(const Context& ui, ImDrawList& draw, ImVec2 from, ImVec2 to) : ui_(ui), skin_(ui.skin), draw_(draw), from_(from), to_(to) {}

  void paint() const {
    draw_still(skin_, draw_, art::Picture::kCorridor, from_, to_, 0.95F);
    draw_.PushClipRect(from_, to_, true);
    const game::SightSettings& sight = ui_.preferences.sight;
    const float time = static_cast<float>(ImGui::GetTime());
    if (const float lit = shown("way", sight.trail); lit > 0.01F) trail(lit, time);
    if (const float lit = shown("items", sight.items); lit > 0.01F) {
      item({.thing = game::Thing::kCrowbar}, {0.60F, 0.52F}, 9, 0.8F * lit);
      item({.thing = game::Thing::kMedkit}, {0.29F, 0.66F}, 13, lit);
    }
    if (const float lit = shown("ghost", sight.ghost); lit > 0.01F) ghost(lit, time);
    draw_.PopClipRect();
  }

 private:
  [[nodiscard]] static float shown(const char* id, bool on) { return Skin::animate(ImGui::GetID(id), on ? 1.0F : 0.0F, 6); }
  [[nodiscard]] ImVec2 at(ImVec2 share) const { return {from_.x + (to_.x - from_.x) * share.x, from_.y + (to_.y - from_.y) * share.y}; }

  void words(ImVec2 middle, float size, ImU32 tint, std::string_view line, float lit) const {
    const ImVec2 box = skin_.measure(Face::kBody, size, line);
    const float off = std::max(skin_.px(1.4F), 1.0F);
    for (const ImVec2 shift : {ImVec2{off, off}, ImVec2{-off, off}, ImVec2{off, -off}, ImVec2{-off, -off}}) {
      skin_.label(draw_, Face::kBody, size, {middle.x - box.x / 2 + shift.x, middle.y - box.y / 2 + shift.y}, faded(IM_COL32_BLACK, 0.55F * lit), line);
    }
    skin_.label(draw_, Face::kBody, size, {middle.x - box.x / 2, middle.y - box.y / 2}, faded(tint, lit), line);
  }

  void item(const game::Object& object, ImVec2 share, float size, float lit) const {
    const ImVec2 middle = at(share);
    draw_sign(skin_, draw_, object, middle, skin_.px(size), lit);
    const double meters = std::floor(static_cast<double>(150 / size));
    words({middle.x, middle.y + skin_.px(size * 2 + 14)}, 21, IM_COL32(246, 242, 236, 255), std::string(ui_.tr(name_of(object))) + "  " + ui_.tr("common.meters", meters), lit);
  }

  // It lies on the floor: narrower and weaker the farther it is, and there is nothing of it right before the player.
  void trail(float lit, float time) const {
    constexpr int kParts = 26;
    constexpr int kArrows = 6;
    const ImU32 tint = tint_of(skin_, game::Thing::kCrowbar);
    const auto spot = [&](float way) {  // from the player to the crowbar
      const float far = 1 - 1 / (1 + way * 5);
      return ImVec2{0.44F + 0.19F * far * far, 1.02F - 0.56F * far};
    };
    const auto half = [&](float way) { return skin_.px(34) / (1 + way * 5); };
    const auto alpha = [&](float way) { return lit * std::clamp(way * 5 - 0.2F, 0.0F, 1.0F) * (1 - 0.5F * way); };
    for (int i = 0; i < kParts; ++i) {
      const float a = static_cast<float>(i) / kParts;
      const float b = static_cast<float>(i + 1) / kParts;
      const ImVec2 near = at(spot(a));
      const ImVec2 far = at(spot(b));
      const ImU32 own = faded(tint, 0.62F * alpha(a));
      const ImU32 next = faded(tint, 0.62F * alpha(b));
      // The ribbon and its soft edges.
      for (const auto& [left, right, left_seen, right_seen] : {std::array{-1.35F, -1.0F, 0.0F, 1.0F}, std::array{-1.0F, 1.0F, 1.0F, 1.0F}, std::array{1.0F, 1.35F, 1.0F, 0.0F}}) {
        ornament::quad(draw_, {ImVec2{near.x + half(a) * left, near.y}, ImVec2{near.x + half(a) * right, near.y}, ImVec2{far.x + half(b) * right, far.y}, ImVec2{far.x + half(b) * left, far.y}},
                       {faded(own, left_seen), faded(own, right_seen), faded(next, right_seen), faded(next, left_seen)});
      }
    }
    for (int i = 0; i < kArrows; ++i) {
      const float share = (static_cast<float>(i) + std::fmod(time * 0.35F, 1.0F)) / kArrows;
      const float way = share * share;
      const ImVec2 tip = at(spot(way + 0.02F + 0.03F * way));
      const ImVec2 back = at(spot(way));
      const float wide = half(way) * 0.62F;
      const ImVec2 mark[] = {{back.x - wide, back.y}, tip, {back.x + wide, back.y}};
      draw_.AddPolyline(mark, 3, faded(IM_COL32_WHITE, 0.85F * alpha(way)), std::max(half(way) * 0.16F, skin_.px(1.2F)));
    }
  }

  // Her arrow at the edge: she is somewhere behind the wall on the right.
  void ghost(float lit, float time) const {
    const Look& look = skin_.look();
    const ImU32 tint = tint_of(skin_, game::Thing::kGhost);
    const ImVec2 edge = at({0.88F, 0.42F});
    ornament::glow(draw_, edge, skin_.px(56 + 8 * std::sin(time * 3)), faded(tint, 0.55F * lit));
    skin_.stamp(draw_, edge, skin_.px(20), character_of(look.mood == Mood::kAbsent ? Mood::kCalm : look.mood));
    words({edge.x, edge.y + skin_.px(36)}, 21, tint, std::string(ui_.tr("thing.ghost")) + "  " + ui_.tr("common.meters", 12.0), lit);
  }

  const Context& ui_;
  const Skin& skin_;
  ImDrawList& draw_;
  ImVec2 from_;
  ImVec2 to_;
};

}  // namespace

void draw_marks_page(const Context& ui) {
  const Skin& skin = ui.skin;
  game::SightSettings& sight = ui.preferences.sight;
  const Place room = free_place();
  const float gap = skin.px(18);
  const float left = room.size.x * 0.44F;
  bool changed = false;
  {
    const Card card(skin, 0, {}, {room.at, {left, room.size.y}});
    changed |= skin.toggle(ui.tr("sight.ghost"), ui.tr("sight.ghost_about"), sight.ghost);
    changed |= skin.toggle(ui.tr("sight.items"), ui.tr("sight.items_about"), sight.items);
    changed |= skin.toggle(ui.tr("sight.way"), ui.tr("sight.way_about"), sight.trail);
    skin.space(6);
    changed |= skin.slider(ui.tr("sight.range"), ui.tr("sight.range_about"), sight.range, game::kMinRange, game::kMaxRange, 10, ui.tr("common.meters", static_cast<double>(sight.range)));
  }
  {
    const Card card(skin, 1, {}, {{room.at.x + left + gap, room.at.y}, {room.size.x - left - gap, room.size.y}});
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    Sample(ui, *ImGui::GetWindowDrawList(), at, {at.x + size.x, at.y + size.y}).paint();
    ImGui::Dummy(size);
  }
  if (changed) ui.save_preferences();
}

}  // namespace sos::ui
