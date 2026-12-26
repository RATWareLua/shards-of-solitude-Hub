#include "ui/radar_view.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

#include "ui/frame.hh"
#include "ui/map_view.hh"

namespace sos::ui {
namespace {

// Cuts triangles by a circle: ImGui itself knows only rectangles.
class RoundCut {
 public:
  RoundCut(ImVec2 center, float radius) : center_(center), radius_(radius) {}

  void copy(const ImDrawList& from, ImDrawList& to) const {
    for (const ImDrawCmd& command : from.CmdBuffer) {
      if (command.ElemCount == 0) continue;
      to.PushTexture(command.TexRef);
      for (unsigned i = 0; i + 2 < command.ElemCount; i += 3) {
        const ImDrawIdx* index = &from.IdxBuffer[static_cast<int>(command.IdxOffset + i)];
        const auto vertex = [&](int corner) { return from.VtxBuffer[static_cast<int>(command.VtxOffset + index[corner])]; };
        triangle({vertex(0), vertex(1), vertex(2)}, to);
      }
      to.PopTexture();
    }
  }

 private:
  static constexpr int kSides = 48;
  static constexpr std::size_t kMost = 3 + kSides;  // every cut adds at most one corner

  struct Polygon {
    std::array<ImDrawVert, kMost> corners;
    std::size_t count = 0;
    void add(const ImDrawVert& corner) {
      if (count < kMost) corners[count++] = corner;
    }
  };

  [[nodiscard]] bool inside(const ImDrawVert& corner) const { return std::hypot(corner.pos.x - center_.x, corner.pos.y - center_.y) <= radius_ * 0.997F; }

  void triangle(const std::array<ImDrawVert, 3>& corners, ImDrawList& to) const {
    Polygon shape;
    for (const ImDrawVert& corner : corners) shape.add(corner);
    if (!std::ranges::all_of(corners, [&](const ImDrawVert& corner) { return inside(corner); })) {
      const auto [left, right] = std::minmax({corners[0].pos.x, corners[1].pos.x, corners[2].pos.x});
      const auto [top, bottom] = std::minmax({corners[0].pos.y, corners[1].pos.y, corners[2].pos.y});
      if (left > center_.x + radius_ || right < center_.x - radius_ || top > center_.y + radius_ || bottom < center_.y - radius_) return;
      for (int side = 0; side < kSides && shape.count >= 3; ++side) shape = cut(shape, side);
    }
    if (shape.count < 3) return;
    const auto count = static_cast<int>(shape.count);
    to.PrimReserve((count - 2) * 3, count);
    const unsigned base = to._VtxCurrentIdx;
    for (int i = 2; i < count; ++i) {
      for (const int corner : {0, i - 1, i}) to.PrimWriteIdx(static_cast<ImDrawIdx>(base + static_cast<unsigned>(corner)));
    }
    for (const ImDrawVert& corner : std::span(shape.corners).first(shape.count)) to.PrimWriteVtx(corner.pos, corner.uv, corner.col);
  }

  // Leaves what is on the inner side of one side of the circle.
  [[nodiscard]] Polygon cut(const Polygon& shape, int side) const {
    const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(side) / kSides;
    const ImVec2 out{std::cos(angle), std::sin(angle)};
    const auto beyond = [&](const ImDrawVert& corner) { return (corner.pos.x - center_.x) * out.x + (corner.pos.y - center_.y) * out.y - radius_; };
    Polygon rest;
    for (std::size_t i = 0; i < shape.count; ++i) {
      const ImDrawVert& one = shape.corners[i];
      const ImDrawVert& two = shape.corners[(i + 1) % shape.count];
      const float a = beyond(one);
      const float b = beyond(two);
      if (a <= 0) rest.add(one);
      if ((a < 0 && b > 0) || (a > 0 && b < 0)) rest.add(between(one, two, a / (a - b)));
    }
    return rest;
  }

  static ImDrawVert between(const ImDrawVert& a, const ImDrawVert& b, float share) {
    const auto mix = [share](ImVec2 p, ImVec2 q) { return ImVec2{p.x + (q.x - p.x) * share, p.y + (q.y - p.y) * share}; };
    return {.pos = mix(a.pos, b.pos), .uv = mix(a.uv, b.uv), .col = ornament::mixed(a.col, b.col, share)};
  }

  ImVec2 center_;
  float radius_;
};

// Rings with a mark for every direction; north is a red one.
void round_border(const Skin& skin, ImDrawList& draw, ImVec2 center, float radius, double up) {
  constexpr int kMarks = 24;
  const Theme& now = skin.theme();
  const float px = skin.px(1);
  draw.AddCircle(center, radius + 3 * px, faded(now.silk_low, 0.9F), 0, 13 * px);
  draw.AddCircle(center, radius - 3 * px, faded(now.trim, 0.6F), 0, 1.2F * px);
  draw.AddCircle(center, radius + 9 * px, now.lining, 0, 3.4F * px);
  for (int i = 0; i < kMarks; ++i) {
    const float angle = static_cast<float>((i * 360.0 / kMarks - up) * std::numbers::pi / 180);
    const ImVec2 way{std::sin(angle), -std::cos(angle)};
    const ImVec2 at{center.x + way.x * (radius + 3 * px), center.y + way.y * (radius + 3 * px)};
    if (i % (kMarks / 4) == 0) {
      ornament::diamond(draw, at, (i == 0 ? 8.0F : 5.5F) * px, now.silk_low);
      ornament::diamond(draw, at, (i == 0 ? 6.5F : 4.0F) * px, i == 0 ? IM_COL32(255, 92, 84, 255) : now.trim);
    } else {
      draw.AddLine({at.x - way.x * 3 * px, at.y - way.y * 3 * px}, {at.x + way.x * 3 * px, at.y + way.y * 3 * px}, faded(now.trim, 0.75F), 1.4F * px);
    }
  }
}

constexpr float kBand = 11;  // the ornament at the top and at the bottom of the square one

void square_border(const Skin& skin, ImDrawList& draw, ImVec2 from, ImVec2 to) {
  const Theme& now = skin.theme();
  const float px = skin.px(1);
  const float depth = kBand * px;
  const ImU32 cloth = faded(ornament::mixed(now.silk_low, now.lining, 0.16F), 0.92F);
  draw.AddRectFilled({from.x, from.y}, {to.x, from.y + depth + 3 * px}, cloth);
  draw.AddRectFilled({from.x, to.y - depth - 3 * px}, to, cloth);
  const Motif motif = motif_of(skin.look().level);
  draw_band(draw, {from.x + 12 * px, from.y + 3 * px}, {to.x - 12 * px, from.y + 3 * px}, depth, motif, faded(now.trim, 0.7F), px);
  draw_band(draw, {to.x - 12 * px, to.y - 3 * px}, {from.x + 12 * px, to.y - 3 * px}, depth, motif, faded(now.trim, 0.7F), px);
  draw_card_frame(skin, draw, from, to);
}

}  // namespace

void draw_radar(const Context& ui, ImDrawList& draw, ImVec2 from, float side) {
  constexpr float kUnits = 3600;  // how much of the level it shows
  constexpr float kLetters = 18;
  const Skin& skin = ui.skin;
  const RadarSettings& chosen = ui.preferences.radar;
  const int first = draw.VtxBuffer.Size;
  const ImVec2 to{from.x + side, from.y + side};
  const ImVec2 middle{from.x + side / 2, from.y + side / 2};
  MapFrame frame;
  frame.from = from;
  frame.to = to;
  frame.center = ui.player.at;
  frame.scale = side / kUnits * chosen.zoom;
  frame.up = chosen.turns ? ui.player.yaw : 0;
  frame.storey = ui.storey_of(ui.player.at);
  constexpr float kThread = 3;  // the inner line of the round frame is so far from its edge
  const ImVec2 rim = chosen.round ? ImVec2{kThread, kThread} : ImVec2{6, kBand + 3};
  const MapStyle style{.full = false, .round = chosen.round, .ways = chosen.ways, .ground = 0.84F, .rim = rim};
  if (chosen.round) {
    ornament::glow(draw, middle, side * 0.62F, faded(IM_COL32_BLACK, 0.6F));
    ImDrawList whole(ImGui::GetDrawListSharedData());
    whole._ResetForNewFrame();
    whole._SetPixelDensity(draw._InvFringeScale);  // without it lines have no thickness
    whole.PushTexture(ImGui::GetIO().Fonts->TexRef);
    whole.PushClipRectFullScreen();
    draw_map(ui, whole, frame, style);
    RoundCut(middle, side / 2 - skin.px(kThread)).copy(whole, draw);
    round_border(skin, draw, middle, side / 2, frame.up);
  } else {
    ornament::shadow(draw, from, to, skin.px(16), faded(IM_COL32_BLACK, 0.45F));
    draw_map(ui, draw, frame, style);
    square_border(skin, draw, from, to);
  }
  // The storey the player is on.
  const std::string_view storey = ui.tr(name_of(frame.storey));
  const ImVec2 box = skin.measure(Face::kBody, kLetters, storey);
  const float half = box.x / 2 + skin.px(14);
  const float y = to.y - box.y / 2 - skin.px(chosen.round ? 4.0F : 8.0F);
  skin.tag(draw, {middle.x - half, y - box.y / 2 - skin.px(3)}, {middle.x + half, y + box.y / 2 + skin.px(3)}, 0.95F);
  skin.centered(draw, Face::kBody, kLetters, {middle.x, y}, skin.theme().ink, storey);
  ornament::fade_since(draw, first, chosen.opacity);
}

}  // namespace sos::ui
