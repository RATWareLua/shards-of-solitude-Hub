#include "ui/sight_view.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "radar/body_box.hh"
#include "radar/projection.hh"
#include "ui/map_view.hh"
#include "ui/thing_art.hh"
#include "util/contains.hh"

namespace sos::ui {
namespace {

// The sizes change in small steps, so that every letter is made only once.
constexpr int kSteps = 5;
constexpr float letters_at(int step) { return 17 + static_cast<float>(step); }
constexpr float sign_at(int step, bool wanted) { return 5 + 3 * static_cast<float>(step) / kSteps + (wanted ? 2.0F : 0.0F); }
constexpr float kPointerSign = 8;
constexpr float kStampAtEdge = 21;
constexpr float kStampOverHead = 17;

class Sight {
 public:
  Sight(const Context& ui, ImDrawList& draw, const game::SightFrame& frame)
      : ui_(ui), draw_(draw), frame_(frame), screen_(ImGui::GetIO().DisplaySize),
        project_(frame.camera, static_cast<double>(screen_.x) / std::max(static_cast<double>(screen_.y), 1.0)) {}

  void paint() {
    const game::SightSettings& chosen = ui_.preferences.sight;
    if (chosen.trail) {
      for (const radar::Way& way : ui_.ways) trail(way, tint_of_way(ui_, way));
    }
    if (chosen.items) items();
    if (chosen.ghost && frame_.ghost) ghost();
  }

 private:
  [[nodiscard]] float px(float units) const { return ui_.skin.px(units); }
  [[nodiscard]] ImVec2 pixel(const radar::Projected& at) const { return {(at.x + 1) / 2 * screen_.x, (at.y + 1) / 2 * screen_.y}; }

  void words(ImVec2 middle, float size, ImU32 tint, std::string_view line, float alpha) const {
    const ImVec2 box = ui_.skin.measure(Face::kBody, size, line);
    const ImVec2 at{middle.x - box.x / 2, middle.y - box.y / 2};
    const float off = std::max(px(1.4F), 1.0F);
    for (const ImVec2 shift : {ImVec2{off, off}, ImVec2{-off, off}, ImVec2{off, -off}, ImVec2{-off, -off}}) {
      ui_.skin.label(draw_, Face::kBody, size, {at.x + shift.x, at.y + shift.y}, faded(IM_COL32_BLACK, 0.55F * alpha), line);
    }
    ui_.skin.label(draw_, Face::kBody, size, at, faded(tint, alpha), line);
  }

  // Where something behind the edge of the screen is: a point on the edge.
  [[nodiscard]] ImVec2 on_edge(const radar::Projected& at, float inset) const {
    const float down = at.in_front() ? at.y : std::max(std::abs(at.y), 0.4F);  // what is behind is shown at the bottom
    const float longest = std::max({std::abs(at.x), std::abs(down), 0.001F});
    return {std::clamp((at.x / longest + 1) / 2 * screen_.x, inset, screen_.x - inset), std::clamp((down / longest + 1) / 2 * screen_.y, inset, screen_.y - inset)};
  }

  // One item on the screen.
  struct Mark {
    const game::Object* object = nullptr;
    double meters = 0;
    bool wanted = false;
    radar::Projected at;
    std::string line{};
    ImVec2 from{};  // of the name
    ImVec2 to{};
    float letters = 0;
    bool named = false;
  };

  void items() {
    constexpr std::size_t kMost = 48;
    std::vector<Mark> all;
    std::vector<Mark> outside;
    for (const game::Object& object : ui_.view.state.objects) {
      if (object.thing == game::Thing::kGhost || object.spent) continue;
      const bool chosen = util::contains(ui_.selection, object.id);
      const bool wanted = chosen || util::contains(ui_.wanted, object.id);
      const double meters = meters_between(frame_.camera.at, object.at);
      const bool shown = ui_.preferences.filter[static_cast<std::size_t>(object.thing)] && meters <= static_cast<double>(range_of(object.thing));
      if (!wanted && !shown) continue;
      const radar::Projected at = project_({object.at.x, object.at.y, object.at.z + 12});
      if (at.on_screen()) {
        all.push_back({.object = &object, .meters = meters, .wanted = wanted, .at = at});
      } else if (wanted) {
        outside.push_back({.object = &object, .meters = meters, .at = at});
      }
    }
    // First the goals, then the nearest: they get their names, the others only where there is room.
    std::ranges::sort(all, [](const Mark& a, const Mark& b) { return a.wanted != b.wanted ? a.wanted : a.meters < b.meters; });
    if (all.size() > kMost) all.resize(kMost);
    for (std::size_t i = 0; i < all.size(); ++i) place(all[i], std::span(all).first(i));
    for (std::size_t i = all.size(); i-- > 0;) item(all[i]);
    for (const Mark& mark : outside) pointer(*mark.object, mark.at, mark.meters);
  }

  // Places for traps are all over the level, and a mark at one helps only next to it.
  [[nodiscard]] float range_of(game::Thing thing) const {
    constexpr float kPlace = 12;
    return thing == game::Thing::kTrapForGhost ? std::min(ui_.preferences.sight.range, kPlace) : ui_.preferences.sight.range;
  }
  [[nodiscard]] static float nearness(const Mark& mark) { return 1 - std::clamp(static_cast<float>(mark.meters) / 45, 0.0F, 1.0F); }
  [[nodiscard]] static int step_of(const Mark& mark) { return static_cast<int>(std::lround(nearness(mark) * kSteps)); }
  [[nodiscard]] float size_of(const Mark& mark) const { return px(sign_at(step_of(mark), mark.wanted)); }

  void place(Mark& mark, std::span<const Mark> before) const {
    mark.letters = letters_at(step_of(mark));
    mark.line = std::string(ui_.tr(name_of(*mark.object))) + "  " + ui_.tr("common.meters", mark.meters);
    const ImVec2 box = ui_.skin.measure(Face::kBody, mark.letters, mark.line);
    const ImVec2 middle = pixel(mark.at);
    mark.from = {middle.x - box.x / 2, middle.y + size_of(mark) * (mark.wanted ? 3.0F : 2.0F)};
    mark.to = {mark.from.x + box.x, mark.from.y + box.y};
    mark.named = std::ranges::none_of(before, [&](const Mark& other) {
      return other.named && mark.from.x < other.to.x && other.from.x < mark.to.x && mark.from.y < other.to.y && other.from.y < mark.to.y;
    });
  }

  void item(const Mark& mark) {
    const float range = range_of(mark.object->thing);
    const float near = nearness(mark);
    const float edge = mark.wanted ? 1.0F : std::clamp((range - static_cast<float>(mark.meters)) / (range * 0.2F), 0.0F, 1.0F);
    const float alpha = mark.wanted ? 0.85F + 0.15F * near : (0.55F + 0.45F * near) * edge;
    const float size = size_of(mark);
    const ImVec2 middle = pixel(mark.at);
    const ImU32 bright = goal_tint();
    if (mark.wanted) {
      const float beat = 0.5F + 0.5F * std::sin(static_cast<float>(ImGui::GetTime()) * 4);
      draw_.AddCircle(middle, size * (2.5F + 0.4F * beat), faded(bright, 0.95F), 0, px(2));
    }
    sign(*mark.object, middle, size, mark.wanted, alpha);
    if (mark.named) words({(mark.from.x + mark.to.x) / 2, (mark.from.y + mark.to.y) / 2}, mark.letters, mark.wanted ? bright : IM_COL32(246, 242, 236, 255), mark.line, alpha);
  }

  // The borders of a dark menu would be lost in a dark room.
  [[nodiscard]] ImU32 goal_tint() const { return ornament::mixed(ui_.skin.theme().trim, IM_COL32(255, 236, 190, 255), 0.55F); }

  void sign(const game::Object& object, ImVec2 at, float size, bool wanted, float alpha) {
    draw_sign(ui_.skin, draw_, object, at, size * (wanted ? 1.2F : 1.0F), alpha);
  }

  void pointer(const game::Object& object, const radar::Projected& at, double meters) {
    const ImVec2 edge = on_edge(at, px(46));
    sign(object, edge, px(kPointerSign), true, 0.9F);
    draw_.AddCircle(edge, px(20), faded(goal_tint(), 0.8F), 0, px(1.6F));
    words({edge.x, edge.y + px(33)}, 19, goal_tint(), ui_.tr("common.meters", meters), 1);
  }

  void ghost() {
    const Look& look = ui_.skin.look();
    const ImU32 tint = tint_of(ui_.skin, game::Thing::kGhost);
    const game::Point& chest = frame_.bone(game::Bone::kChest);
    const double meters = meters_between(frame_.camera.at, chest);
    const std::string line = std::string(ui_.tr("thing.ghost")) + "  " + ui_.tr("common.meters", meters);
    const auto body = radar::box_around(frame_, project_);
    const bool seen = body && body->right > -1 && body->left < 1 && body->bottom > -1 && body->top < 1;
    if (!seen) {
      const radar::Projected at = project_(chest);
      const ImVec2 edge = on_edge(at, px(64));
      const float beat = 0.5F + 0.5F * std::sin(static_cast<float>(ImGui::GetTime()) * (3 + 6 * look.anger));
      ornament::glow(draw_, edge, px(58 + 12 * beat), faded(tint, 0.55F));
      ui_.skin.stamp(draw_, edge, px(kStampAtEdge), character_of(look.mood));
      words({edge.x, edge.y + px(36)}, 20, tint, line, 1);
      return;
    }
    // What is outside of the screen is of no use there: the corners stay in sight.
    const float inset = px(6);
    const auto inside = [&](float x, float y) { return ImVec2{std::clamp((x + 1) / 2 * screen_.x, inset, screen_.x - inset), std::clamp((y + 1) / 2 * screen_.y, inset, screen_.y - inset)}; };
    const struct {
      ImVec2 from;
      ImVec2 to;
    } box{inside(body->left, body->top), inside(body->right, body->bottom)};
    const float arm = std::min((box.to.x - box.from.x) * 0.28F, (box.to.y - box.from.y) * 0.2F);
    for (const float x : {0.0F, 1.0F}) {
      for (const float y : {0.0F, 1.0F}) {
        const ImVec2 corner{box.from.x + (box.to.x - box.from.x) * x, box.from.y + (box.to.y - box.from.y) * y};
        const ImVec2 mark[] = {{corner.x + arm * (1 - 2 * x), corner.y}, corner, {corner.x, corner.y + arm * (1 - 2 * y)}};
        draw_.AddPolyline(mark, 3, faded(IM_COL32_BLACK, 0.55F), px(4.6F));
        draw_.AddPolyline(mark, 3, tint, px(2));
      }
    }
    // Her name stays on the screen even when her head does not.
    const float middle = (box.from.x + box.to.x) / 2;
    const float y = std::max(box.from.y - px(26), px(44));
    ui_.skin.stamp(draw_, {middle, y - px(20)}, px(kStampOverHead), character_of(look.mood));
    words({middle, y + px(9)}, 20, tint, line, 1);
    if (look.gaze > 0.02F) words({middle, std::min(box.to.y + px(16), screen_.y - px(16))}, 19, IM_COL32(255, 108, 104, 255), ui_.tr("ghost.sees_you"), look.gaze);
  }

  // The way lies on the floor as a ribbon, and arrows run along it to the goal. Its points are counted from the goal, so
  // nothing on it moves when the player does. Behind walls it is faint.
  void trail(const radar::Way& way, ImU32 tint) {
    constexpr double kHalf = 11;       // of the width of the ribbon
    constexpr double kEdge = 5;        // soft, on both sides
    constexpr double kOverFloor = 3;
    constexpr double kNearest = 40;    // to the eyes
    constexpr float kThinnest = 1.1F;  // half of the width far away
    const std::size_t count = way.points.size();
    if (count < 2) return;
    const std::size_t end = std::min(count, static_cast<std::size_t>(way.along) + 2);
    const std::size_t shown = std::max(way.begins, end - std::min(end, static_cast<std::size_t>(kFarthestTrail / radar::Way::kStep)));
    // Four points across the ribbon: a soft edge, the ribbon, a soft edge.
    struct Row {
      std::array<ImVec2, 4> at;
      float strength = 0;
    };
    const auto beside_screen = [this](const Row& a, const Row& b) {
      const std::array<ImVec2, 4> corners{a.at.front(), a.at.back(), b.at.front(), b.at.back()};
      const auto all = [&](auto&& outside) { return std::ranges::all_of(corners, outside); };
      return all([](ImVec2 at) { return at.x < 0; }) || all([](ImVec2 at) { return at.y < 0; }) || all([this](ImVec2 at) { return at.x > screen_.x; }) ||
             all([this](ImVec2 at) { return at.y > screen_.y; });
    };
    // Far away several steps together are as long as a few pixels.
    const auto is_drawn = [&](std::size_t i) {
      const double walked = (way.along - static_cast<double>(i)) * radar::Way::kStep;
      const std::size_t every = walked > 2400 ? 4 : walked > 1000 ? 2 : 1;
      return i % every == 0 || i == shown;
    };
    std::optional<Row> last;
    for (std::size_t i = end; i-- > shown;) {
      if (!is_drawn(i)) continue;
      const game::Point& at = way.points[i];
      const Heading ahead = heading(way, i);
      const double depth = project_({at.x, at.y, at.z + kOverFloor}).depth;
      if (depth < kNearest) {
        last.reset();
        continue;
      }
      const double pixel_size = 1 / std::max(static_cast<double>(project_.extent(1, depth).y * screen_.y / 2), 1e-6);
      const double half = std::max(kHalf, static_cast<double>(px(kThinnest)) * pixel_size);
      const double edge = std::max(kEdge, static_cast<double>(px(1)) * pixel_size);
      Row row;
      bool whole = true;
      for (std::size_t side = 0; side < row.at.size(); ++side) {
        const std::array<double, 4> across{-half - edge, -half, half, half + edge};
        const radar::Projected corner = project_({at.x - ahead.y * across[side], at.y + ahead.x * across[side], at.z + kOverFloor});
        whole &= corner.depth > kNearest / 2;
        row.at[side] = pixel(corner);
      }
      row.strength = strength_at(way, static_cast<double>(i));
      if (!whole) {
        last.reset();
        continue;
      }
      if (last && (last->strength > 0 || row.strength > 0) && !beside_screen(*last, row)) {
        for (std::size_t side = 0; side < 3; ++side) {
          const float left = side == 0 ? 0.0F : kRibbon;
          const float right = side == 2 ? 0.0F : kRibbon;
          ornament::quad(draw_, {last->at[side], last->at[side + 1], row.at[side + 1], row.at[side]},
               {faded(tint, left * last->strength), faded(tint, right * last->strength), faded(tint, right * row.strength), faded(tint, left * row.strength)});
        }
      }
      last = row;
    }
    arrows(way, tint, shown, end);
  }

  static constexpr double kFarthestTrail = 4500;
  static constexpr float kRibbon = 0.62F;  // how much of the floor it covers

  struct Heading {
    double x = 0;
    double y = 0;
  };
  // To the goal, on the floor. Over a few points: a single step is not smooth enough for the edges.
  static Heading heading(const radar::Way& way, std::size_t index) {
    const game::Point& a = way.points[std::min(index + 2, way.points.size() - 1)];
    const game::Point& b = way.points[index - std::min<std::size_t>(index, 2)];
    const double length = std::hypot(b.x - a.x, b.y - a.y);
    return length < 1 ? Heading{1, 0} : Heading{(b.x - a.x) / length, (b.y - a.y) / length};
  }

  [[nodiscard]] static float strength_at(const radar::Way& way, double index) {
    constexpr float kHidden = 0.3F;
    const double walked = (way.along - index) * radar::Way::kStep;
    const auto near = static_cast<float>(std::clamp((1 - walked / kFarthestTrail) * 3, 0.0, 1.0));
    return way.seen_at(index) * near * (kHidden + (1 - kHidden) * way.open_at(index)) * (way.complete ? 1.0F : 0.65F);
  }

  void arrows(const radar::Way& way, ImU32 tint, std::size_t shown, std::size_t end) {
    constexpr double kGap = 6;     // points between two arrows
    constexpr double kPace = 3.2;  // points per second
    constexpr double kOverFloor = 4;
    constexpr double kNearest = 40;
    constexpr double kLong = 9;
    constexpr double kWide = 9;
    constexpr double kThick = 6;
    const ImU32 bright = ornament::mixed(tint, IM_COL32_WHITE, 0.8F);
    const double shift = std::fmod(ImGui::GetTime() * kPace, kGap);
    for (double at = std::floor(static_cast<double>(shown) / kGap) * kGap + kGap - shift; at < static_cast<double>(end) - 1; at += kGap) {  // bound: the points of the way
      if (at < static_cast<double>(shown)) continue;
      const float strength = strength_at(way, at);
      if (strength <= 0.01F) continue;
      const auto index = static_cast<std::size_t>(at);
      const double share = at - static_cast<double>(index);
      const game::Point& a = way.points[index];
      const game::Point& b = way.points[index + 1];
      const Heading ahead = heading(way, index);
      const auto spot = [&](double forward, double across) {
        return project_({a.x + (b.x - a.x) * share + ahead.x * forward - ahead.y * across, a.y + (b.y - a.y) * share + ahead.y * forward + ahead.x * across,
                         a.z + (b.z - a.z) * share + kOverFloor});
      };
      const radar::Projected tip = spot(kLong, 0);
      if (tip.depth < kNearest || !tip.on_screen()) continue;
      const radar::Projected notch = spot(kLong - kThick, 0);
      for (const double side : {-1.0, 1.0}) {
        const radar::Projected wing = spot(-kLong / 2, side * kWide);
        const radar::Projected tail = spot(-kLong / 2 - kThick, side * kWide);
        if (wing.depth < kNearest / 2 || tail.depth < kNearest / 2 || notch.depth < kNearest / 2) continue;
        const ImU32 color = faded(bright, 0.92F * strength);
        ornament::quad(draw_, {pixel(tip), pixel(wing), pixel(tail), pixel(notch)}, {color, color, color, color});
      }
    }
  }

  const Context& ui_;
  ImDrawList& draw_;
  const game::SightFrame& frame_;
  ImVec2 screen_;
  radar::Projection project_;
};

}  // namespace

bool is_sound(const game::SightFrame& sight) {
  const auto finite = [](const game::Point& at) { return std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z); };
  const game::Camera& camera = sight.camera;
  return finite(camera.at) && finite(sight.player) && std::ranges::all_of(sight.body, finite) && std::isfinite(camera.pitch) && std::isfinite(camera.yaw) &&
         std::isfinite(camera.roll) && std::isfinite(camera.field);
}

void prepare_sight(const Skin& skin, const i18n::Translator& tr) {
  std::string all = tr("common.meters", 1234567890.0) + std::string(tr("ghost.sees_you")) + std::string(tr("thing.ghost"));
  for (const game::ThingInfo& info : game::kThingList) {
    for (const int detail : {0, 1}) all += tr(name_of({.thing = info.thing, .detail = detail}));
  }
  for (int step = 0; step <= kSteps; ++step) {
    skin.prepare(Face::kBody, letters_at(step), all);
    for (const bool wanted : {false, true}) prepare_signs(skin, skin.px(sign_at(step, wanted)) * (wanted ? 1.2F : 1.0F));
  }
  prepare_signs(skin, skin.px(kPointerSign) * 1.2F);
  for (const Mood mood : {Mood::kAbsent, Mood::kCalm, Mood::kHunting, Mood::kFurious, Mood::kDemon, Mood::kSealed, Mood::kPeaceful}) {
    for (const float half : {kStampAtEdge, kStampOverHead}) skin.prepare_stamp(skin.px(half), character_of(mood));
  }
}

void draw_sight(const Context& ui, ImDrawList& draw, const game::SightFrame& frame) {
  const game::SightSettings& chosen = ui.preferences.sight;
  if (frame.present && (chosen.items || chosen.ghost || chosen.trail)) Sight(ui, draw, frame).paint();
}

}  // namespace sos::ui
