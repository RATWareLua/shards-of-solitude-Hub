#include "ui/map_view.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "radar/door_leaf.hh"
#include "ui/thing_art.hh"
#include "util/contains.hh"

namespace sos::ui {
namespace {

using radar::Storey;

constexpr double kDegree = std::numbers::pi / 180;
constexpr ImU32 kBrokenDoor = IM_COL32(158, 154, 150, 255);

float length(ImVec2 a, ImVec2 b) { return std::hypot(b.x - a.x, b.y - a.y); }
ImVec2 between(ImVec2 a, ImVec2 b, float share) { return {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share}; }
game::Point between(const game::Point& a, const game::Point& b, double share) {
  return {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share};
}

class Painter {
 public:
  Painter(const Context& ui, ImDrawList& draw, const MapFrame& frame, const MapStyle& style)
      : ui_(ui), draw_(draw), frame_(frame), style_(style), full_(style.full) {}

  std::uint64_t paint() {
    const Theme& now = ui_.skin.theme();
    draw_.AddRectFilled(frame_.from, frame_.to, faded(now.silk_low, style_.ground));
    const ImVec2 rim{px(style_.rim.x), px(style_.rim.y)};
    draw_.PushClipRect({std::ceil(frame_.from.x + rim.x), std::ceil(frame_.from.y + rim.y)}, {std::floor(frame_.to.x - rim.x), std::floor(frame_.to.y - rim.y)}, true);
    grid();
    for (std::size_t i = 0; i < radar::kStoreys; ++i) {
      if (static_cast<Storey>(i) != frame_.storey) floor(static_cast<Storey>(i), ornament::mixed(now.silk, now.text, 0.3F), 0.26F, 0);
    }
    if (const radar::LevelPlan* plan = ui_.view.plan.get(); plan != nullptr) {
      const radar::FloorPlan& own = plan->of(frame_.storey);
      floor(frame_.storey, IM_COL32_BLACK, 0.8F, px(full_ ? 7.0F : 4.0F));  // the slab casts a shadow
      floor(frame_.storey, floor_tint(), 1, 0);
      flights(own);
      rails(own);
      walls(own);
      doors();
      if (style_.ways) ways();
      for (const radar::Stairs& stairs : plan->stairs) passage(stairs);
      for (const Crossing& crossing : crossings_) badge(crossing.at, crossing.up, crossing.leaves ? crossing.to : frame_.storey, crossing.tint, beat(), crossing.leaves);
    } else if (style_.ways) {
      ways();
    }
    for (const game::Object& object : ui_.view.state.objects) {
      if (!is_goal(object)) plain(object);
    }
    for (const game::Object& object : ui_.view.state.objects) {
      if (is_goal(object)) goal(object);
    }
    player();
    draw_.PopClipRect();
    return hovered_;
  }

 private:
  [[nodiscard]] float px(float units) const { return ui_.skin.px(units); }
  [[nodiscard]] bool here(const game::Point& at) const { return ui_.storey_of(at) == frame_.storey; }
  [[nodiscard]] bool chosen(const game::Object& object) const { return util::contains(ui_.selection, object.id); }
  [[nodiscard]] bool is_goal(const game::Object& object) const { return chosen(object) || util::contains(ui_.wanted, object.id); }
  // The basement is cold and wet, the halls are deep, the main floor is the brightest.
  [[nodiscard]] ImU32 floor_tint() const {
    const Theme& now = ui_.skin.theme();
    const ImU32 stone = ornament::mixed(now.silk, now.text, 0.52F);
    switch (frame_.storey) {
      case Storey::kBasement: return ornament::mixed(stone, IM_COL32(56, 116, 150, 255), 0.5F);
      case Storey::kHalls: return ornament::mixed(stone, now.lining, 0.16F);
      case Storey::kMain: return stone;
    }
    return stone;
  }

  // Lines every ten metres of the level: the map is seen to move even where there is no floor.
  void grid() {
    constexpr double kCell = 1000;
    constexpr int kMaxLines = 200;
    const double reach = static_cast<double>(length(frame_.from, frame_.to) / 2 / frame_.scale);
    const ImU32 tint = faded(ui_.skin.theme().trim, 0.06F);
    const game::Point& middle = frame_.center;
    double x = std::ceil((middle.x - reach) / kCell) * kCell;
    double y = std::ceil((middle.y - reach) / kCell) * kCell;
    for (int i = 0; i < kMaxLines && x < middle.x + reach; ++i, x += kCell) {
      draw_.AddLine(frame_.to_screen({x, middle.y - reach, 0}), frame_.to_screen({x, middle.y + reach, 0}), tint, px(1));
    }
    for (int i = 0; i < kMaxLines && y < middle.y + reach; ++i, y += kCell) {
      draw_.AddLine(frame_.to_screen({middle.x - reach, y, 0}), frame_.to_screen({middle.x + reach, y, 0}), tint, px(1));
    }
  }

  void floor(Storey storey, ImU32 tint, float alpha, float down) {
    const auto index = static_cast<std::size_t>(storey);
    ImTextureData* const texture = ui_.floors.texture(index);
    if (texture == nullptr) return;
    const radar::Area& area = ui_.floors.map(index).area;
    const auto corner = [&](double x, double y) {
      const ImVec2 at = frame_.to_screen({x, y, 0});
      return ImVec2{at.x, at.y + down};
    };
    draw_.AddImageQuad(texture->GetTexRef(), corner(area.max_x, area.min_y), corner(area.max_x, area.max_y), corner(area.min_x, area.max_y),
                       corner(area.min_x, area.min_y), {0, 0}, {1, 0}, {1, 1}, {0, 1}, faded(tint, alpha));
  }

  [[nodiscard]] bool visible(ImVec2 a, ImVec2 b, float edge = 0) const {
    const float room = edge + px(24);
    return std::max(a.x, b.x) > frame_.from.x - room && std::min(a.x, b.x) < frame_.to.x + room && std::max(a.y, b.y) > frame_.from.y - room &&
           std::min(a.y, b.y) < frame_.to.y + room;
  }

  // A box of the level on the plan, a little larger or smaller than it is; `down`: moved on the screen.
  struct Box {
    std::array<ImVec2, 4> corners;
    bool seen = false;
  };
  [[nodiscard]] Box box(const radar::Piece& piece, float grow, float least, float down = 0) const {
    const ImVec2 middle = frame_.to_screen(piece.middle);
    const ImVec2 end = frame_.to_screen(piece.at(1, 0));
    const float half = length(middle, end);
    const ImVec2 along = half > 0.01F ? ImVec2{(end.x - middle.x) / half, (end.y - middle.y) / half} : ImVec2{1, 0};
    const ImVec2 across{-along.y, along.x};
    const float a = half + grow;
    const float b = std::max(static_cast<float>(piece.width) * frame_.scale / 2, least / 2) + grow;
    Box result;
    result.seen = visible(middle, middle, half + b);
    const auto corner = [&](float u, float v) { return ImVec2{middle.x + along.x * a * u + across.x * b * v, middle.y + along.y * a * u + across.y * b * v + down}; };
    result.corners = {corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1)};
    return result;
  }
  void fill(const Box& box, ImU32 tint) {
    if (box.seen) draw_.AddQuadFilled(box.corners[0], box.corners[1], box.corners[2], box.corners[3], tint);
  }

  // Walls stand on the floor: a soft shadow, a dark edge around all of them, and then the walls themselves without seams.
  void walls(const radar::FloorPlan& plan) {
    const Theme& now = ui_.skin.theme();
    const float thick = std::max(static_cast<float>(radar::kWallThick) * frame_.scale, px(full_ ? 3.2F : 2.4F));
    const float edge = px(full_ ? 1.6F : 1.1F);
    const ImU32 stone = ornament::mixed(ornament::mixed(now.trim, now.text, 0.45F), now.silk, 0.22F);
    const ImU32 dark = ornament::mixed(now.silk_low, IM_COL32_BLACK, 0.4F);
    if (full_) {
      for (const radar::Contour& wall : plan.rooms.walls) contour(wall, faded(IM_COL32_BLACK, 0.35F), thick + px(2), px(5));
    }
    for (const radar::Contour& wall : plan.rooms.walls) contour(wall, dark, thick + 2 * edge);
    for (const radar::Piece& solid : plan.rooms.solid) fill(box(solid, edge, 1), dark);
    for (const radar::Contour& wall : plan.rooms.walls) contour(wall, stone, thick);
    for (const radar::Piece& solid : plan.rooms.solid) fill(box(solid, 0.3F, 1), stone);
    for (const radar::Contour& window : plan.rooms.windows) {  // glass between two thin frames
      contour(window, dark, thick + 2 * edge);
      contour(window, IM_COL32(112, 178, 196, 255), thick);
      if (full_) contour(window, IM_COL32(220, 244, 250, 255), px(1.1F));
    }
  }

  void contour(const radar::Contour& line, ImU32 tint, float thickness, float down = 0) {
    points_.clear();
    ImVec2 low{1e9F, 1e9F};
    ImVec2 high{-1e9F, -1e9F};
    for (const game::Point& at : line.points) {
      const ImVec2 spot = frame_.to_screen(at);
      points_.push_back({spot.x, spot.y + down});
      low = {std::min(low.x, spot.x), std::min(low.y, spot.y)};
      high = {std::max(high.x, spot.x), std::max(high.y, spot.y)};
    }
    if (visible(low, high, thickness)) draw_.AddPolyline(points_.data(), static_cast<int>(points_.size()), tint, line.closed ? ImDrawFlags_Closed : ImDrawFlags_None, thickness);
  }

  // Here the floor ends over a deeper one.
  void rails(const radar::FloorPlan& plan) {
    const ImU32 tint = faded(ui_.skin.theme().text, 0.6F);
    for (const radar::Contour& rail : plan.rooms.rails) {
      contour(rail, faded(IM_COL32_BLACK, 0.7F), px(full_ ? 3.4F : 2.6F));
      contour(rail, tint, px(full_ ? 1.5F : 1.1F));
    }
  }

  // A flight of stairs as an architect draws it: the treads, brighter to the top, and an arrow that goes up.
  void flights(const radar::FloorPlan& plan) {
    constexpr float kTread = 32;  // units of the game
    constexpr int kMaxTreads = 80;
    const Theme& now = ui_.skin.theme();
    for (const radar::Flight& flight : plan.flights) {
      const ImVec2 low = frame_.to_screen(flight.bottom);
      const ImVec2 high = frame_.to_screen(flight.top);
      const float size = length(low, high);
      if (size < 1 || !visible(low, high)) continue;
      const ImVec2 along{(high.x - low.x) / size, (high.y - low.y) / size};
      const float half = std::max(static_cast<float>(flight.width) * frame_.scale / 2, px(3));
      const ImVec2 side{-along.y * half, along.x * half};
      const auto at = [&](float share, float across) {
        const ImVec2 middle = between(low, high, share);
        return ImVec2{middle.x + side.x * across, middle.y + side.y * across};
      };
      const ImU32 dark = ornament::mixed(now.silk_low, now.cloth, 0.4F);
      const ImU32 light = ornament::mixed(now.cloth, now.text, 0.45F);
      const int treads = std::clamp(static_cast<int>(size / std::max(kTread * frame_.scale, px(3))), 2, kMaxTreads);
      for (int i = 0; i < treads; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(treads);
        const float b = static_cast<float>(i + 1) / static_cast<float>(treads);
        draw_.AddQuadFilled(at(a, -1), at(b, -1), at(b, 1), at(a, 1), ornament::mixed(dark, light, b));
        draw_.AddLine(at(a, -1), at(a, 1), faded(IM_COL32_BLACK, 0.55F), px(1));
      }
      const std::array<ImVec2, 4> edge{at(0, -1), at(1, -1), at(1, 1), at(0, 1)};
      draw_.AddPolyline(edge.data(), 4, faded(now.text, 0.75F), ImDrawFlags_Closed, px(full_ ? 1.5F : 1.1F));
      if (size < px(20)) continue;
      const float head = std::min(half * 0.75F, px(9));
      const ImVec2 tip = at(0.9F, 0);
      const ImVec2 neck{tip.x - along.x * head * 1.3F, tip.y - along.y * head * 1.3F};
      const std::array<ImVec2, 3> arrow{ImVec2{neck.x + side.x / half * head, neck.y + side.y / half * head}, tip, ImVec2{neck.x - side.x / half * head, neck.y - side.y / half * head}};
      draw_.AddLine(at(0.12F, 0), tip, IM_COL32_WHITE, px(1.8F));
      draw_.AddPolyline(arrow.data(), 3, IM_COL32_WHITE, px(1.8F));
    }
  }

  // As an architect draws them: the leaf where it is now and, when it is open, the arc it has gone along.
  void doors() {
    for (const game::Door& door : ui_.view.state.doors) {
      if (!here(door.hinge)) continue;
      const ImVec2 hinge = frame_.to_screen(door.hinge);
      const ImVec2 sill = frame_.to_screen(door.sill);
      const ImVec2 edge = frame_.to_screen(door.edge);
      if (!visible(hinge, hinge, length(hinge, sill))) continue;
      const bool broken = door.lock == game::Lock::kBroken;
      // Only a door that needs a key is red. Some levels have a red light, so the others do not take their colour from it.
      const ImU32 tint = door.lock == game::Lock::kKey ? IM_COL32(255, 72, 64, 255) : broken ? kBrokenDoor : IM_COL32(255, 244, 222, 255);
      if (radar::is_open(door)) swing(hinge, sill, edge, tint);
      draw_.AddLine(hinge, edge, faded(IM_COL32_BLACK, 0.8F), px(full_ ? 6.0F : 4.6F));
      draw_.AddLine(hinge, edge, tint, px(full_ ? 3.2F : 2.6F));
      draw_.AddCircleFilled(hinge, px(full_ ? 3.4F : 2.6F), IM_COL32_BLACK, 10);
      draw_.AddCircleFilled(hinge, px(full_ ? 2.2F : 1.7F), tint, 8);
      const ImVec2 middle = between(hinge, sill, 0.5F);
      if (broken) cross_out(middle, px(full_ ? 5.0F : 3.4F));
      if (door.lock != game::Lock::kKey) hover(door.id, middle);  // the others have a sign that tells more
    }
  }

  void swing(ImVec2 hinge, ImVec2 sill, ImVec2 edge, ImU32 tint) {
    constexpr int kSteps = 12;
    const float from = std::atan2(sill.y - hinge.y, sill.x - hinge.x);
    const float turn = std::remainder(std::atan2(edge.y - hinge.y, edge.x - hinge.x) - from, 2 * std::numbers::pi_v<float>);
    const float radius = length(hinge, sill);
    std::array<ImVec2, kSteps + 1> arc;
    for (int i = 0; i <= kSteps; ++i) {
      const float angle = from + turn * static_cast<float>(i) / kSteps;
      arc[static_cast<std::size_t>(i)] = {hinge.x + radius * std::cos(angle), hinge.y + radius * std::sin(angle)};
    }
    draw_.AddPolyline(arc.data(), kSteps + 1, faded(tint, 0.45F), px(1.2F));
  }

  // Nobody gets through here.
  void cross_out(ImVec2 at, float half) {
    const std::array<std::pair<ImU32, float>, 2> strokes{{{faded(IM_COL32_BLACK, 0.85F), px(4.2F)}, {kBrokenDoor, px(2)}}};
    for (const auto& [tint, thickness] : strokes) {
      draw_.AddLine({at.x - half, at.y - half}, {at.x + half, at.y + half}, tint, thickness);
      draw_.AddLine({at.x - half, at.y + half}, {at.x + half, at.y - half}, tint, thickness);
    }
  }

  // Where the stairs go from this storey.
  void passage(const radar::Stairs& stairs) {
    if (stairs.lower != frame_.storey && stairs.upper != frame_.storey) return;
    const bool up = stairs.lower == frame_.storey;
    const ImVec2 at = frame_.to_screen(stairs.at);
    // A way that takes these stairs has its own sign there.
    if (std::ranges::any_of(crossings_, [&](const Crossing& crossing) { return length(crossing.at, at) < px(40); })) return;
    badge(at, up, up ? stairs.upper : stairs.lower, ui_.skin.theme().text, 0, true);
  }

  static float beat() { return static_cast<float>(ImGui::GetTime() * 0.8 - std::floor(ImGui::GetTime() * 0.8)) + 0.01F; }

  void badge(ImVec2 at, bool up, Storey to, ImU32 tint, float beat, bool named) {
    constexpr float kSize = 18;
    if (!visible(at, at)) return;
    const Theme& now = ui_.skin.theme();
    const float radius = px(full_ ? 10.0F : 7.0F);
    if (beat > 0) draw_.AddCircle(at, radius * (1.35F + 0.4F * beat), faded(tint, 1 - 0.6F * beat), 0, px(2));
    draw_.AddCircleFilled(at, radius, faded(now.silk_low, 0.94F));
    draw_.AddCircle(at, radius, tint, 0, px(1.6F));
    draw_step_sign(draw_, at, radius * 0.52F, up, tint);
    if (!full_ || !named) return;
    const std::string_view name = ui_.tr(name_of(to));
    const ImVec2 box = ui_.skin.measure(Face::kBody, kSize, name);
    const ImVec2 from{at.x + radius + px(5), at.y - box.y / 2};
    draw_.AddRectFilled({from.x - px(4), from.y - px(1)}, {from.x + box.x + px(5), from.y + box.y + px(1)}, faded(now.silk_low, 0.8F), px(3));
    ui_.skin.label(draw_, Face::kBody, kSize, from, tint, name);
  }

  void ways() {
    for (const radar::Way& way : ui_.ways) line(way, tint_of_way(ui_, way));
  }

  // A solid line on this storey and a broken one on the others. Dots run along it to the goal, and where it takes stairs
  // there is a sign with the storey it goes to. A line that ends before the goal is pale.
  void line(const radar::Way& way, ImU32 tint) {
    constexpr std::size_t kGap = 6;     // points between two dots
    constexpr double kPace = 9;         // points per second
    constexpr std::size_t kDash = 3;
    const std::size_t last = way.points.size();
    if (last < 2) return;
    const float thickness = px(full_ ? 3.2F : 2.4F);
    const float whole = way.complete ? 1.0F : 0.6F;
    const std::size_t end = std::min(last, static_cast<std::size_t>(way.along) + 2);  // the rest is behind the player
    // The points are counted from the goal, so the line stands still while the player walks along it.
    std::vector<Run> runs;
    for (std::size_t i = way.begins; i < end; ++i) {
      const Storey storey = ui_.storey_of(way.points[i]);
      const ImVec2 at = frame_.to_screen(way.points[i]);
      if (runs.empty() || runs.back().storey != storey) {
        if (!runs.empty()) {
          const Storey before = runs.back().storey;  // the player goes from `storey` to it
          if (way.seen_at(static_cast<double>(i)) > 0.5F && (before == frame_.storey || storey == frame_.storey)) cross({at, before > storey, storey == frame_.storey, before, tint});
          runs.back().points.push_back(at);
        }
        runs.push_back({storey, i, {}});
      }
      runs.back().points.push_back(at);
    }
    for (const Run& run : runs) {
      if (run.storey == frame_.storey) {
        const auto seen = [&](int point) { return whole * way.seen_at(static_cast<double>(run.first) + point); };
        ornament::fading_line(draw_, run.points, faded(IM_COL32_BLACK, 0.7F), thickness + px(3), seen);
        ornament::fading_line(draw_, run.points, faded(tint, 0.95F), thickness, seen);
        continue;
      }
      for (std::size_t i = 1; i < run.points.size(); ++i) {
        if ((run.first + i) / kDash % 2 == 0) draw_.AddLine(run.points[i - 1], run.points[i], faded(tint, 0.6F * whole * way.seen_at(static_cast<double>(run.first + i))), thickness * 0.7F);
      }
    }
    const double shift = std::fmod(ImGui::GetTime() * kPace, static_cast<double>(kGap));
    for (double at = static_cast<double>(kGap) - shift; at < static_cast<double>(end - 1); at += static_cast<double>(kGap)) {  // bound: the points of the way
      const auto index = static_cast<std::size_t>(at);
      if (ui_.storey_of(way.points[index]) != frame_.storey) continue;
      const ImVec2 spot = frame_.to_screen(between(way.points[index], way.points[index + 1], at - static_cast<double>(index)));
      if (visible(spot, spot)) draw_.AddCircleFilled(spot, thickness * 0.85F, faded(IM_COL32_WHITE, whole * way.seen_at(at)), 10);
    }
    if (way.complete) return;
    const ImVec2 stop = frame_.to_screen(way.points.front());
    const ImU32 warn = faded(IM_COL32(255, 186, 104, 255), way.strength);
    draw_.AddCircle(stop, px(7), warn, 0, px(2));
    draw_.AddLine({stop.x - px(4), stop.y - px(4)}, {stop.x + px(4), stop.y + px(4)}, warn, px(2));
    draw_.AddLine({stop.x - px(4), stop.y + px(4)}, {stop.x + px(4), stop.y - px(4)}, warn, px(2));
  }

  [[nodiscard]] bool shown(const game::Object& object) const { return ui_.preferences.filter[static_cast<std::size_t>(object.thing)]; }

  void plain(const game::Object& object) {
    const ImVec2 at = frame_.to_screen(object.at);
    if (!shown(object) || !frame_.contains(at)) return;
    const bool near = here(object.at);
    const float alpha = (near ? 1.0F : 0.45F) * (object.spent ? 0.6F : 1.0F);
    const float size = this->size();
    draw_sign(ui_.skin, draw_, object, at, size, alpha);
    if (!near && !object.spent) other_storey(object, at, size, alpha);
    hover(object.id, at);
    if (full_ && is_right_picture(object) && !object.spent) name(object, at, size);
  }

  // Closer means larger, but a little: the signs must not cover the rooms.
  [[nodiscard]] float size() const {
    constexpr float kUsual = 0.09F;  // pixels per unit when the whole level is seen
    return px(full_ ? 6.6F : 4.5F) * (full_ ? std::clamp(std::sqrt(frame_.scale / px(kUsual)), 0.9F, 1.7F) : 1.0F);
  }

  void other_storey(const game::Object& object, ImVec2 at, float size, float alpha) {
    const bool up = ui_.storey_of(object.at) > frame_.storey;
    draw_step_sign(draw_, {at.x + size * 1.7F, at.y - size}, size * 0.7F, up, faded(ui_.skin.theme().text, std::min(alpha * 1.6F, 1.0F)));
  }

  // To the edge of the map when it is outside.
  [[nodiscard]] ImVec2 held(ImVec2 at) const {
    const float whole = size() * (full_ ? 3.4F : 2.2F);  // the sign with its ring
    const ImVec2 edge{px(style_.rim.x) + whole, px(style_.rim.y) + whole};
    if (!style_.round) return {std::clamp(at.x, frame_.from.x + edge.x, frame_.to.x - edge.x), std::clamp(at.y, frame_.from.y + edge.y, frame_.to.y - edge.y)};
    const ImVec2 middle = between(frame_.from, frame_.to, 0.5F);
    const float away = length(middle, at);
    const float most = (frame_.to.x - frame_.from.x) / 2 - edge.x;
    return away <= most ? at : between(middle, at, most / away);
  }

  // What the plan or the player wants stands out.
  void goal(const game::Object& object) {
    const ImVec2 place = frame_.to_screen(object.at);
    const ImVec2 at = held(place);
    const bool outside = length(place, at) > 0.5F;
    const float size = this->size() * 1.3F;
    const float beat = 0.5F + 0.5F * std::sin(static_cast<float>(ImGui::GetTime()) * 3);
    const ImU32 ring = chosen(object) ? ui_.skin.tone(Tone::kPicked) : ui_.skin.theme().trim;
    const float alpha = outside ? 0.7F : 1.0F;
    const float around = size * (full_ ? 1.1F : 0.2F);  // a picture needs more room than a plain sign
    draw_.AddCircleFilled(at, around + size * (1.7F + 0.5F * beat), faded(ring, 0.22F * alpha));
    draw_.AddCircle(at, around + size * (1.5F + 0.4F * beat), faded(ring, alpha), 0, px(2));
    draw_sign(ui_.skin, draw_, object, at, size, alpha);
    if (!here(object.at)) other_storey(object, at, size, 1);
    if (outside) return;
    hover(object.id, at);
    if (full_) name(object, at, size);
  }

  void name(const game::Object& object, ImVec2 at, float size) {
    constexpr float kSize = 20;
    const Theme& now = ui_.skin.theme();
    std::string line(ui_.tr(name_of(object)));
    if (!here(object.at)) line.append(" · ").append(ui_.tr(name_of(ui_.storey_of(object.at))));
    const ImVec2 box = ui_.skin.measure(Face::kBody, kSize, line);
    const ImVec2 from{at.x - box.x / 2, at.y + size * 3};
    ui_.skin.tag(draw_, {from.x - px(12), from.y - px(4)}, {from.x + box.x + px(12), from.y + box.y + px(4)}, 0.9F);
    ui_.skin.label(draw_, Face::kBody, kSize, from, now.ink, line);
  }

  void hover(std::uint64_t id, ImVec2 at) {
    if (!full_) return;
    const float distance = length(at, ImGui::GetIO().MousePos);
    if (distance > px(14) || distance >= nearest_) return;
    nearest_ = distance;
    hovered_ = id;
  }

  void player() {
    const Stand& player = ui_.player;
    if (!player.present) return;
    const ImVec2 at = frame_.to_screen(player.at);
    const auto angle = static_cast<float>((player.yaw - frame_.up) * kDegree);
    const ImVec2 ahead{std::sin(angle), -std::cos(angle)};
    const ImVec2 side{-ahead.y, ahead.x};
    const float size = px(full_ ? 13.0F : 9.0F);
    const auto point = [&](float forward, float right) {
      return ImVec2{at.x + (ahead.x * forward + side.x * right) * size, at.y + (ahead.y * forward + side.y * right) * size};
    };
    const float alpha = here(player.at) ? 1.0F : 0.5F;
    // What the player looks at: a fan of light that ends softly.
    const int first = draw_.VtxBuffer.Size;
    draw_.AddTriangleFilled(at, point(6.5F, -4), point(6.5F, 4), faded(IM_COL32_WHITE, 0.34F * alpha));
    for (int i = first; i < draw_.VtxBuffer.Size; ++i) {
      if (length(draw_.VtxBuffer[i].pos, at) > size * 2) draw_.VtxBuffer[i].col = faded(IM_COL32_WHITE, 0);
    }
    const ImVec2 left[] = {point(1.2F, 0), point(-0.8F, -0.8F), point(-0.35F, 0)};
    const ImVec2 right[] = {point(1.2F, 0), point(-0.35F, 0), point(-0.8F, 0.8F)};
    draw_.AddCircleFilled(at, size * 1.35F, faded(IM_COL32_BLACK, 0.55F * alpha));
    draw_.AddCircle(at, size * 1.35F, faded(IM_COL32_WHITE, 0.6F * alpha), 0, px(1.4F));
    draw_.AddConvexPolyFilled(left, 3, faded(IM_COL32_WHITE, alpha));
    draw_.AddConvexPolyFilled(right, 3, faded(IM_COL32_WHITE, alpha));
  }

  // A part of a way on one storey.
  struct Run {
    Storey storey;
    std::size_t first = 0;
    std::vector<ImVec2> points;
  };
  // Where a way takes stairs to this storey or away from it.
  struct Crossing {
    ImVec2 at;
    bool up = false;
    bool leaves = false;
    Storey to = Storey::kMain;
    ImU32 tint = 0;
  };
  void cross(const Crossing& crossing) {
    const bool known = std::ranges::any_of(crossings_, [&](const Crossing& other) { return length(crossing.at, other.at) < px(16); });
    if (!known) crossings_.push_back(crossing);
  }

  const Context& ui_;
  ImDrawList& draw_;
  const MapFrame& frame_;
  const MapStyle& style_;
  bool full_;
  std::vector<Crossing> crossings_;
  std::vector<ImVec2> points_;  // of the line that is being drawn
  std::uint64_t hovered_ = 0;
  float nearest_ = 1e9F;
};

}  // namespace

// North is +X of the game, east is +Y.
ImVec2 MapFrame::to_screen(const game::Point& at) const {
  const double north = at.x - center.x;
  const double east = at.y - center.y;
  const double cosine = std::cos(up * kDegree);
  const double sine = std::sin(up * kDegree);
  return {(from.x + to.x) / 2 + static_cast<float>(east * cosine - north * sine) * scale, (from.y + to.y) / 2 - static_cast<float>(north * cosine + east * sine) * scale};
}

game::Point MapFrame::to_level(ImVec2 at) const {
  const auto right = static_cast<double>((at.x - (from.x + to.x) / 2) / scale);
  const auto ahead = static_cast<double>(((from.y + to.y) / 2 - at.y) / scale);
  const double cosine = std::cos(up * kDegree);
  const double sine = std::sin(up * kDegree);
  return {center.x + ahead * cosine - right * sine, center.y + ahead * sine + right * cosine, center.z};
}

ImU32 tint_of_way(const Context& ui, const radar::Way& way) {
  const game::Object* goal = ui.view.state.find(way.object);
  return goal != nullptr ? tint_of(ui.skin, *goal) : ui.skin.theme().trim;
}

void draw_step_sign(ImDrawList& draw, ImVec2 center, float half, bool up, ImU32 tint) {
  const float way = up ? -half : half;
  const ImVec2 triangle[] = {{center.x - half, center.y - way * 0.7F}, {center.x + half, center.y - way * 0.7F}, {center.x, center.y + way}};
  draw.AddConvexPolyFilled(triangle, 3, tint);
}

std::uint64_t draw_map(const Context& ui, ImDrawList& draw, const MapFrame& frame, const MapStyle& style) { return Painter(ui, draw, frame, style).paint(); }

}  // namespace sos::ui
