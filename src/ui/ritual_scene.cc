#include "ui/ritual_scene.hh"

#include <array>
#include <cmath>
#include <numbers>

namespace sos::ui {
namespace {

using art::Picture;

constexpr float kEdge = 100;  // of the picture of the circle, in units of the game
constexpr ImU32 kMagic = IM_COL32(240, 245, 178, 255);  // the colour of the circle in the game

enum class Stand { kSlab, kCandles };
struct Prop {
  Picture picture;
  Stand kind;
  int index;
  std::array<ImVec2, 4> wicks{};
};
// From the far side of the circle to the near one.
constexpr std::array<Prop, 8> kProps{{
    {Picture::kCandleName, Stand::kCandles, 0, {{{12.2F, -66.72F}, {5.67F, -59.99F}, {-0.44F, -63.37F}, {-3.53F, -55.25F}}}},
    {Picture::kSlabThird, Stand::kSlab, 2},
    {Picture::kCandleLeft, Stand::kCandles, 4, {{{-61.38F, -15.58F}, {-58.9F, -6.32F}, {-63.48F, -3.02F}, {-57.89F, 3.53F}}}},
    {Picture::kSlabSecond, Stand::kSlab, 1},
    {Picture::kCandleMiddle, Stand::kCandles, 3, {{{-27.82F, -12.16F}, {-22.81F, -4.08F}, {-25.46F, 0.35F}, {-18.38F, 4.91F}}}},
    {Picture::kCandleDate, Stand::kCandles, 1, {{{64.15F, -12.23F}, {67.95F, -3.46F}, {64.28F, 0.47F}, {70.72F, 6.08F}}}},
    {Picture::kSlabFirst, Stand::kSlab, 0},
    {Picture::kCandleLow, Stand::kCandles, 2, {{{-2.79F, 48.71F}, {5.44F, 51.29F}, {8.41F, 55.58F}, {15.33F, 54.33F}}}},
}};

class Scene {
 public:
  Scene(const Skin& skin, ImDrawList& draw, ImVec2 center, float half, float drawn)
      : skin_(skin), draw_(draw), center_(center), unit_(half / kEdge), drawn_(drawn), time_(static_cast<float>(ImGui::GetTime())) {}

  void paint(const game::Ritual& ritual) {
    ImGui::PushID("scene");
    const float awake = Skin::animate(ImGui::GetID("awake"), !ritual.present ? 0.22F : ritual.awake || ritual.trapped ? 0.92F : 0.5F, 2);
    const float power = Skin::animate(ImGui::GetID("power"), ritual.trapped ? 1.0F : ritual.started ? 0.45F : 0.0F, 2);
    circle(awake, power);
    for (const Prop& prop : kProps) {
      ImGui::PushID(prop.index + (prop.kind == Stand::kSlab ? 0 : 8));
      if (prop.kind == Stand::kSlab) {
        slab(prop.picture, Skin::animate(ImGui::GetID("lit"), ritual.offerings_placed() ? 1.0F : 0.0F, 2.5F));
      } else {
        // The game lights the first candles for the right name, the next ones for the date, and the rest when she is caught.
        const bool lit = ritual.present && (ritual.trapped || (prop.index == 0 && ritual.name_solved) || (prop.index == 1 && ritual.date_solved));
        candles(prop, Skin::animate(ImGui::GetID("lit"), lit ? 1.0F : 0.0F, 2.5F));
      }
      ImGui::PopID();
    }
    ImGui::PopID();
  }

 private:
  [[nodiscard]] ImVec2 point(float x, float y) const { return {center_.x + x * unit_, center_.y + y * unit_}; }

  void place(Picture picture, ImU32 tint, float lift = 0) {
    const art::Region& region = art::region_of(picture);
    skin_.art().draw(draw_, picture, point(region.at.x, region.at.y - lift), point(region.at.x + region.size.x, region.at.y + region.size.y - lift), tint);
  }

  void circle(float awake, float power) {
    const float pulse = 0.5F + 0.5F * std::sin(time_ * 1.6F);
    const int first = draw_.VtxBuffer.Size;
    ornament::glow(draw_, center_, kEdge * 1.12F * unit_, faded(kMagic, (0.06F + 0.05F * awake + (0.26F + 0.1F * pulse) * power) * drawn_));
    for (int i = first; i < draw_.VtxBuffer.Size; ++i) {
      float& y = draw_.VtxBuffer[i].pos.y;
      y = center_.y + (y - center_.y) * kSceneFlatness;
    }
    const float grown = 0.96F + 0.04F * drawn_;
    lines(grown, faded(kMagic, awake * (0.9F + 0.1F * pulse) * drawn_));
    if (power > 0.01F) lines(grown * (1.008F + 0.012F * pulse), faded(kMagic, 0.45F * power * drawn_));
  }

  void lines(float size, ImU32 tint) {
    const float half = kEdge * size;
    skin_.art().draw(draw_, Picture::kCircle, point(-half, -half * kSceneFlatness), point(half, half * kSceneFlatness), tint);
  }

  // The three slabs come down together when the player lays them; before that their places are empty, as in the game.
  void slab(Picture picture, float lit) {
    if (lit > 0) place(picture, faded(IM_COL32_WHITE, lit * drawn_), 14 * (1 - lit));
  }

  void candles(const Prop& prop, float lit) {
    const float shade = 0.5F + 0.5F * lit;
    const auto part = static_cast<int>(255 * shade);
    place(prop.picture, IM_COL32(part, part, part, static_cast<int>(255 * drawn_)));
    if (lit < 0.01F) return;
    for (std::size_t i = 0; i < prop.wicks.size(); ++i) {
      const float seed = static_cast<float>(prop.index) * 4 + static_cast<float>(i);
      const float flicker = 0.12F * std::sin(time_ * 9.1F + seed * 1.7F) + 0.08F * std::sin(time_ * 13.7F + seed * 2.9F);
      const float lean = 0.7F * std::sin(time_ * 2.3F + seed) + 0.4F * std::sin(time_ * 7.9F + seed * 3);
      const float tall = 9.5F * lit * (1 + flicker);
      const float half = 1.65F * (0.4F + 0.6F * lit);
      const ImVec2 wick = prop.wicks[i];
      ornament::glow(draw_, point(wick.x, wick.y - tall * 0.4F), 13 * unit_, faded(IM_COL32(255, 176, 84, 255), (0.34F + 0.5F * flicker) * lit * drawn_));
      skin_.art().quad(draw_, Picture::kFlame,
                       {point(wick.x - half + lean, wick.y - tall), point(wick.x + half + lean, wick.y - tall), point(wick.x + half, wick.y + 0.8F), point(wick.x - half, wick.y + 0.8F)},
                       faded(IM_COL32_WHITE, lit * drawn_));
    }
  }

  const Skin& skin_;
  ImDrawList& draw_;
  ImVec2 center_;
  float unit_;
  float drawn_;
  float time_;
};

constexpr int kWheels = 4;
constexpr int kDigits = 10;
// Places on the picture of the padlock.
constexpr std::array<float, kWheels> kWheelY{413.5F, 512.5F, 616.5F, 716.5F};
constexpr float kWheelX = 331;       // the side of a wheel that looks at the player
constexpr float kWheelRadius = 90;
constexpr float kWheelFrom = 238;    // what is seen of a wheel through its window
constexpr float kWheelTo = 397;
constexpr ImVec2 kDigit{31, 43};

float number_of(const game::Padlock& padlock, int wheel) {
  constexpr std::array<int, kWheels> kPlaces{1000, 100, 10, 1};
  const int digit = padlock.code / kPlaces[static_cast<std::size_t>(wheel)] % kDigits;
  return Skin::animate(ImGui::GetID(wheel), static_cast<float>(digit), 2.2F);
}

// The digits on a wheel with ten flat sides, `turn` is the number in front.
void draw_wheel(const Skin& skin, ImDrawList& draw, ImVec2 center, float unit, float turn) {
  constexpr float kSide = 2 * std::numbers::pi_v<float> / kDigits;
  const int front = static_cast<int>(std::lround(turn));
  for (int i = front - 2; i <= front + 2; ++i) {
    const float angle = (static_cast<float>(i) - turn) * kSide;
    const float share = std::cos(angle);
    if (share < 0.2F) continue;
    const int digit = ((i % kDigits) + kDigits) % kDigits;
    const float x = center.x + kWheelRadius * std::sin(angle) * unit;
    const ImVec2 half{kDigit.x * share * unit / 2, kDigit.y * unit / 2};
    skin.art().part(draw, Picture::kLockDigits, {x - half.x, center.y - half.y}, {x + half.x, center.y + half.y}, {static_cast<float>(digit) / kDigits, 0},
                    {static_cast<float>(digit + 1) / kDigits, 1}, IM_COL32(255, 255, 255, static_cast<int>(255 * (0.45F + 0.55F * share))));
  }
}

}  // namespace

void draw_ritual_scene(const Skin& skin, ImDrawList& draw, ImVec2 center, float half, const game::Ritual& ritual, float drawn) {
  Scene(skin, draw, center, half, drawn).paint(ritual);
}

void draw_padlock(const Skin& skin, ImDrawList& draw, ImVec2 center, float height, const game::Padlock& padlock) {
  constexpr float kRise = 44;  // of the shackle when the padlock is open
  const art::Region& body = art::region_of(Picture::kLockBody);
  const art::Region& bar = art::region_of(Picture::kLockBar);
  const float top = bar.at.y - kRise;
  const float bottom = body.at.y + body.size.y;
  const float unit = height / (bottom - top);
  const ImVec2 origin{center.x - (body.at.x + body.size.x / 2) * unit, center.y - (top + bottom) / 2 * unit};
  ImGui::PushID("padlock");
  const float open = Skin::animate(ImGui::GetID("open"), padlock.open ? 1.0F : 0.0F, 3);
  const auto place = [&](const art::Region& region, Picture picture, float lift, ImVec2 shift, ImU32 tint) {
    const ImVec2 from{origin.x + region.at.x * unit + shift.x, origin.y + (region.at.y - lift) * unit + shift.y};
    skin.art().draw(draw, picture, from, {from.x + region.size.x * unit, from.y + region.size.y * unit}, tint);
  };
  const ImVec2 shade{skin.px(7), skin.px(9)};
  place(bar, Picture::kLockBar, kRise * open, shade, IM_COL32(0, 0, 0, 90));
  place(body, Picture::kLockBody, 0, shade, IM_COL32(0, 0, 0, 90));
  place(bar, Picture::kLockBar, kRise * open, {}, IM_COL32_WHITE);
  place(body, Picture::kLockBody, 0, {}, IM_COL32_WHITE);
  draw.PushClipRect({origin.x + kWheelFrom * unit, center.y - height}, {origin.x + kWheelTo * unit, center.y + height}, true);
  for (int i = 0; i < kWheels; ++i) {
    draw_wheel(skin, draw, {origin.x + kWheelX * unit, origin.y + kWheelY[static_cast<std::size_t>(i)] * unit}, unit, number_of(padlock, i));
  }
  draw.PopClipRect();
  ImGui::PopID();
}

}  // namespace sos::ui
