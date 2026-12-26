#include "ui/frame.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace sos::ui {
namespace {

// One stitch of the embroidery: x goes along the border from 0 to 1, y from the outer edge at 0 to the inner one at 1.
struct Stitch {
  std::array<ImVec2, 9> points{};
  int count = 0;
  bool filled = false;
};

constexpr std::array kArrows{Stitch{{{{0.1F, 0.85F}, {0.5F, 0.15F}, {0.9F, 0.85F}}}, 3}, Stitch{{{{0.32F, 0.95F}, {0.5F, 0.62F}, {0.68F, 0.95F}}}, 3}};
constexpr std::array kTiles{Stitch{{{{0.08F, 0.08F}, {0.92F, 0.08F}, {0.92F, 0.92F}, {0.08F, 0.92F}, {0.08F, 0.08F}}}, 5},
                            Stitch{{{{0.5F, 0.26F}, {0.74F, 0.5F}, {0.5F, 0.74F}, {0.26F, 0.5F}}}, 4, true}};
constexpr std::array kKey{Stitch{{{{0, 0.94F}, {0.08F, 0.94F}, {0.08F, 0.06F}, {0.88F, 0.06F}, {0.88F, 0.72F}, {0.36F, 0.72F}, {0.36F, 0.4F}, {0.62F, 0.4F}}}, 8},
                          Stitch{{{{0.08F, 0.94F}, {1, 0.94F}}}, 2}};
constexpr std::array kScales{Stitch{{{{0, 0.95F}, {0.05F, 0.55F}, {0.2F, 0.22F}, {0.5F, 0.06F}, {0.8F, 0.22F}, {0.95F, 0.55F}, {1, 0.95F}}}, 7},
                             Stitch{{{{0.2F, 0.95F}, {0.25F, 0.68F}, {0.36F, 0.5F}, {0.5F, 0.44F}, {0.64F, 0.5F}, {0.75F, 0.68F}, {0.8F, 0.95F}}}, 7},
                             Stitch{{{{0.38F, 0.95F}, {0.5F, 0.74F}, {0.62F, 0.95F}}}, 3, true}};
constexpr std::array kFlames{Stitch{{{{0, 0.95F}, {0.14F, 0.6F}, {0.24F, 0.72F}, {0.46F, 0.04F}, {0.6F, 0.56F}, {0.76F, 0.34F}, {1, 0.95F}}}, 7},
                             Stitch{{{{0.32F, 0.95F}, {0.47F, 0.46F}, {0.64F, 0.95F}}}, 3, true}};
constexpr std::array kThorns{Stitch{{{{0.02F, 0.98F}, {0.26F, 0.02F}, {0.42F, 0.98F}}}, 3, true}, Stitch{{{{0.52F, 0.98F}, {0.7F, 0.46F}, {0.86F, 0.98F}}}, 3, true},
                             Stitch{{{{0, 0.98F}, {1, 0.98F}}}, 2}};
constexpr std::array kStitches{Stitch{{{{0.12F, 0.2F}, {0.48F, 0.8F}}}, 2}, Stitch{{{{0.48F, 0.2F}, {0.12F, 0.8F}}}, 2},
                               Stitch{{{{0.78F, 0.34F}, {0.88F, 0.5F}, {0.78F, 0.66F}, {0.68F, 0.5F}}}, 4, true}};
constexpr std::array kPulse{Stitch{{{{0, 0.6F}, {0.3F, 0.6F}, {0.38F, 0.4F}, {0.45F, 0.6F}, {0.53F, 0.04F}, {0.63F, 0.98F}, {0.7F, 0.6F}, {1, 0.6F}}}, 8}};

struct Pattern {
  std::span<const Stitch> stitches;
  float length;  // of one repetition by its depth
};
Pattern pattern_of(Motif motif) {
  switch (motif) {
    case Motif::kArrows: return {kArrows, 1.3F};
    case Motif::kTiles: return {kTiles, 1};
    case Motif::kKey: return {kKey, 1.35F};
    case Motif::kScales: return {kScales, 1.7F};
    case Motif::kFlames: return {kFlames, 1.45F};
    case Motif::kThorns: return {kThorns, 1.3F};
    case Motif::kStitches: return {kStitches, 1.9F};
    case Motif::kPulse: return {kPulse, 4.2F};
  }
  return {kKey, 1};
}

constexpr std::array<ImVec2, 4> kCorners{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};

// Two brackets, one in the other, that hold a corner; `inward`: where the middle of the frame is from there.
void bracket(ImDrawList& draw, ImVec2 corner, ImVec2 inward, float arm, float gap, ImU32 tint, float line) {
  const std::array<ImVec2, 3> outer{{{corner.x + inward.x * arm, corner.y}, corner, {corner.x, corner.y + inward.y * arm}}};
  draw.AddPolyline(outer.data(), 3, tint, line);
  const ImVec2 at{corner.x + inward.x * gap, corner.y + inward.y * gap};
  const float shorter = (arm - gap) * 0.55F;
  const std::array<ImVec2, 3> inner{{{at.x + inward.x * shorter, at.y}, at, {at.x, at.y + inward.y * shorter}}};
  draw.AddPolyline(inner.data(), 3, tint, line);
}

}  // namespace

Motif motif_of(game::Level level) {
  switch (level) {
    case game::Level::kOther:
    case game::Level::kMenu:
    case game::Level::kPrologue: return Motif::kArrows;
    case game::Level::kEasy: return Motif::kTiles;
    case game::Level::kNormal: return Motif::kKey;
    case game::Level::kHard: return Motif::kScales;
    case game::Level::kHell: return Motif::kFlames;
    case game::Level::kUltraHell: return Motif::kThorns;
    case game::Level::kSilent: return Motif::kStitches;
    case game::Level::kFinalFight: return Motif::kPulse;
  }
  return Motif::kKey;
}

void draw_band(ImDrawList& draw, ImVec2 from, ImVec2 to, float depth, Motif motif, ImU32 tint, float line, float fade) {
  constexpr int kMost = 200;
  const Pattern pattern = pattern_of(motif);
  const float length = std::hypot(to.x - from.x, to.y - from.y);
  const int count = std::min(static_cast<int>(std::lround(length / (depth * pattern.length))), kMost);
  if (count < 1) return;
  const ImVec2 along{(to.x - from.x) / length, (to.y - from.y) / length};
  const ImVec2 inward{-along.y, along.x};
  const float step = length / static_cast<float>(count);
  for (int i = 0; i < count; ++i) {
    const ImU32 own = faded(tint, 1 - fade * static_cast<float>(i) / static_cast<float>(count));
    for (const Stitch& stitch : pattern.stitches) {
      std::array<ImVec2, 9> points;
      for (int k = 0; k < stitch.count; ++k) {
        const ImVec2 local = stitch.points[static_cast<std::size_t>(k)];
        const float a = (static_cast<float>(i) + local.x) * step;
        points[static_cast<std::size_t>(k)] = {from.x + along.x * a + inward.x * local.y * depth, from.y + along.y * a + inward.y * local.y * depth};
      }
      if (stitch.filled) {
        draw.AddConvexPolyFilled(points.data(), stitch.count, own);
      } else {
        draw.AddPolyline(points.data(), stitch.count, own, line);
      }
    }
  }
}

void draw_tassel(const Skin& skin, ImDrawList& draw, ImVec2 at, float length, float sway) {
  constexpr int kThreads = 9;
  const Theme& now = skin.theme();
  const float px = skin.px(1);
  const int first = draw.VtxBuffer.Size;
  const float head = length * 0.42F;
  draw.AddLine(at, {at.x, at.y + head}, now.lining, 2.4F * px);
  ornament::diamond(draw, {at.x, at.y + head * 0.45F}, 6 * px, now.trim);
  ornament::diamond(draw, {at.x, at.y + head * 0.45F}, 3 * px, now.lining);
  for (int i = 0; i < kThreads; ++i) {
    const float share = 2 * static_cast<float>(i) / (kThreads - 1) - 1;
    draw.AddLine({at.x + 3.5F * px * share, at.y + head}, {at.x + 7 * px * share, at.y + length}, ornament::mixed(now.lining, now.silk_low, i % 2 == 0 ? 0.0F : 0.3F), 1.7F * px);
  }
  draw.AddRectFilled({at.x - 5 * px, at.y + head - 2 * px}, {at.x + 5 * px, at.y + head + 5 * px}, now.trim, 2 * px);
  ornament::turn_since(draw, first, at, sway);
}

void draw_menu_frame(const Skin& skin, ImDrawList& draw, ImVec2 from, ImVec2 to) {
  const Theme& now = skin.theme();
  const float px = skin.px(1);
  const Motif motif = motif_of(skin.look().level);
  const auto inset = [&](float units) { return std::array{ImVec2{from.x + units * px, from.y + units * px}, ImVec2{to.x - units * px, to.y - units * px}}; };
  const auto line = [&](float units, ImU32 tint, float width) {
    const auto [a, b] = inset(units);
    draw.AddRect(a, b, tint, 0, width * px);
  };
  // A band of dark cloth with the embroidery between two cords.
  constexpr float kOuter = 9;
  constexpr float kInner = 27;
  const auto [a, b] = inset(kOuter);
  const auto [c, d] = inset(kInner);
  const ImU32 cloth = faded(ornament::mixed(now.silk_low, now.lining, 0.16F), 0.96F);
  draw.AddRectFilled(a, {b.x, c.y}, cloth);
  draw.AddRectFilled({a.x, d.y}, b, cloth);
  draw.AddRectFilled({a.x, c.y}, {c.x, d.y}, cloth);
  draw.AddRectFilled({d.x, c.y}, {b.x, d.y}, cloth);
  const float depth = (kInner - kOuter - 6) * px;
  const ImU32 thread = faded(now.trim, 0.62F);
  const float corner = 40 * px;  // the corners have plates of their own
  const float edge = (kOuter + 3) * px;
  draw_band(draw, {from.x + corner, from.y + edge}, {to.x - corner, from.y + edge}, depth, motif, thread, 1.3F * px);
  draw_band(draw, {to.x - edge, from.y + corner}, {to.x - edge, to.y - corner}, depth, motif, thread, 1.3F * px);
  draw_band(draw, {to.x - corner, to.y - edge}, {from.x + corner, to.y - edge}, depth, motif, thread, 1.3F * px);
  draw_band(draw, {from.x + edge, to.y - corner}, {from.x + edge, from.y + corner}, depth, motif, thread, 1.3F * px);
  line(3, now.lining, 6);
  line(1.6F, faded(ornament::mixed(now.lining, IM_COL32_WHITE, 0.45F), 0.5F), 1);
  line(kOuter, faded(now.trim, 0.8F), 1.3F);
  line(kInner, faded(now.trim, 0.8F), 1.3F);
  line(kInner + 4, faded(now.lining, 0.8F), 2);
  for (const ImVec2 place : kCorners) {
    const ImVec2 inward{1 - 2 * place.x, 1 - 2 * place.y};
    const ImVec2 at{from.x + (to.x - from.x) * place.x, from.y + (to.y - from.y) * place.y};
    const ImVec2 middle{at.x + inward.x * 19 * px, at.y + inward.y * 19 * px};
    const float half = 18 * px;
    draw.AddRectFilled({middle.x - half, middle.y - half}, {middle.x + half, middle.y + half}, ornament::mixed(now.lining, now.silk_low, 0.35F), 3 * px);
    draw.AddRect({middle.x - half, middle.y - half}, {middle.x + half, middle.y + half}, now.trim, 3 * px, 1.6F * px);
    draw.AddRect({middle.x - half + 4 * px, middle.y - half + 4 * px}, {middle.x + half - 4 * px, middle.y + half - 4 * px}, faded(now.trim, 0.45F), 2 * px, px);
    skin.centered(draw, Face::kBrush, 21, middle, now.trim, character_of(skin.look().level));
  }
}

void draw_card_frame(const Skin& skin, ImDrawList& draw, ImVec2 from, ImVec2 to, float lit) {
  const Theme& now = skin.theme();
  const float px = skin.px(1);
  const ImU32 cord = ornament::mixed(now.lining, now.trim, lit);
  draw.AddRect({from.x + 1.5F * px, from.y + 1.5F * px}, {to.x - 1.5F * px, to.y - 1.5F * px}, faded(cord, 0.9F), 0, 3 * px);
  draw.AddRect({from.x + 6 * px, from.y + 6 * px}, {to.x - 6 * px, to.y - 6 * px}, faded(now.trim, 0.28F + 0.4F * lit), 0, px);
  const float arm = std::min(26 * px, (to.y - from.y) * 0.25F);
  for (const ImVec2 place : kCorners) {
    const ImVec2 inward{1 - 2 * place.x, 1 - 2 * place.y};
    const ImVec2 at{from.x + (to.x - from.x) * place.x, from.y + (to.y - from.y) * place.y};
    bracket(draw, {at.x + inward.x * 10 * px, at.y + inward.y * 10 * px}, inward, arm, 5 * px, faded(now.trim, 0.7F + 0.3F * lit), 1.4F * px);
    ornament::diamond(draw, {at.x + inward.x * 1.5F * px, at.y + inward.y * 1.5F * px}, 5 * px, now.trim);
    ornament::diamond(draw, {at.x + inward.x * 1.5F * px, at.y + inward.y * 1.5F * px}, 2.4F * px, now.silk_low);
  }
}

void draw_still(const Skin& skin, ImDrawList& draw, art::Picture picture, ImVec2 from, ImVec2 to, float lit, float shift) {
  const Theme& now = skin.theme();
  const float px = skin.px(1);
  const auto shade = static_cast<int>(255 * (0.42F + 0.58F * lit));
  skin.art().cover(draw, picture, from, to, IM_COL32(shade, shade, shade, 255), shift);
  // The light of the level lies on it.
  draw.AddRectFilled(from, to, faded(now.lining, 0.10F));
  const float dark = std::min((to.y - from.y) * 0.45F, 90 * px);
  const ImU32 none = faded(now.silk_low, 0);
  const ImU32 deep = faded(now.silk_low, 0.9F);
  draw.AddRectFilledMultiColor({from.x, to.y - dark}, to, none, none, deep, deep);
  draw.AddRectFilledMultiColor(from, {to.x, from.y + dark * 0.5F}, faded(deep, 0.6F), faded(deep, 0.6F), none, none);
  draw.AddRectFilledMultiColor(from, {from.x + dark * 0.6F, to.y}, faded(deep, 0.6F), none, none, faded(deep, 0.6F));
  draw.AddRectFilledMultiColor({to.x - dark * 0.6F, from.y}, to, none, faded(deep, 0.6F), faded(deep, 0.6F), none);
  draw.AddRect(from, to, faded(now.trim, 0.5F + 0.5F * lit), 0, 1.4F * px);
}

}  // namespace sos::ui
