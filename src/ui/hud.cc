#include "ui/hud.hh"

#include <algorithm>
#include <format>
#include <string>

#include "ui/radar_view.hh"
#include "ui/thing_art.hh"

namespace sos::ui {
namespace {

constexpr float kNarrow = 300;  // units: the tasks are never narrower than that

// One open task on a dark strip: what to go for now, how far it is, and how much of the task is done.
class Strip {
 public:
  Strip(const Context& ui, const story::Task& task) : ui_(ui), task_(task) {
    for (const story::Part& part : task.parts) {
      if (!part.ready) continue;
      const game::Object* object = nearest_for(ui, part);
      const double meters = object != nullptr ? ui.meters_to(*object) : 0;
      if (next_ != nullptr && (object == nullptr || (goal_ != nullptr && meters >= meters_))) continue;
      next_ = &part;
      goal_ = object;
      meters_ = meters;
    }
    title_ = ui.tr(task.text);
    if (task.parts.size() > 1 && next_ != nullptr) {
      below_ = ui.tr(next_->text);
      if (next_->answer) below_.append(": ").append(ui.tr(*next_->answer));
    }
    if (goal_ != nullptr) right_ = ui.tr("common.meters", meters_);
  }

  // Returns the height; draws only when there is a list.
  float draw(ImDrawList* draw, ImVec2 from, float width) const {
    constexpr float kTitle = 22;
    constexpr float kSmall = 19;
    const Skin& skin = ui_.skin;
    const Theme& now = skin.theme();
    const float indent = skin.px(50);
    const float right = right_.empty() ? 0 : skin.measure(Face::kBody, kSmall, right_).x + skin.px(8);
    const float wrap = width - indent - skin.px(14);
    const ImVec2 title = skin.measure(Face::kBody, kTitle, title_, wrap - right);
    const float below = below_.empty() ? 0 : skin.measure(Face::kBody, kSmall, below_, wrap).y;
    const float height = std::max(title.y + below + skin.px(16), skin.px(46));
    if (draw == nullptr) return height;
    const ImVec2 to{from.x + width, from.y + height};
    draw->AddRectFilledMultiColor(from, to, faded(now.silk_low, 0.88F), faded(now.silk_low, 0.6F), faded(now.silk_low, 0.6F), faded(now.silk_low, 0.88F));
    draw->AddRectFilled(from, {from.x + skin.px(3), to.y}, now.lining);
    const ImVec2 coin{from.x + skin.px(27), from.y + height / 2};
    const auto thing = next_ != nullptr ? next_->thing : std::nullopt;
    const auto picture = goal_ != nullptr ? picture_of(*goal_) : thing ? picture_of(*thing) : std::nullopt;
    if (picture && thing) {
      draw_coin(skin, *draw, *picture, game::Group::kSupply, coin, skin.px(16), tint_of(skin, *thing), 1);
    } else {
      ornament::diamond(*draw, coin, skin.px(8), now.trim);
    }
    float y = from.y + (height - title.y - below) / 2;
    skin.label(*draw, Face::kBody, kTitle, {from.x + indent, y}, now.text, title_, wrap - right);
    if (!right_.empty()) skin.label(*draw, Face::kBody, kSmall, {from.x + width - right - skin.px(6), y + skin.px(2)}, now.trim, right_);
    y += title.y;
    if (!below_.empty()) skin.label(*draw, Face::kBody, kSmall, {from.x + indent, y}, skin.tone(Tone::kMuted), below_, wrap);
    return height;
  }

 private:
  const Context& ui_;
  const story::Task& task_;
  const story::Part* next_ = nullptr;
  const game::Object* goal_ = nullptr;
  double meters_ = 0;
  std::string title_;
  std::string below_;
  std::string right_;
};

}  // namespace

void draw_hud(const Context& ui, ImDrawList& draw, float alpha) {
  constexpr std::size_t kMost = 4;  // tasks
  const Skin& skin = ui.skin;
  const RadarSettings& radar = ui.preferences.radar;
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const int first = draw.VtxBuffer.Size;
  const float margin = skin.px(28);
  const float gap = skin.px(8);
  const bool left = radar.corner == Corner::kTopLeft || radar.corner == Corner::kBottomLeft;
  const bool top = radar.corner == Corner::kTopLeft || radar.corner == Corner::kTopRight;
  const float side = skin.px(radar.size);
  float y = top ? margin : screen.y - margin;
  if (radar.on) {
    draw_radar(ui, draw, {left ? margin : screen.x - margin - side, top ? y : y - side}, side);
    y += (side + skin.px(20)) * (top ? 1.0F : -1.0F);
  }
  if (ui.preferences.goal_hud) {
    const float width = std::max(radar.on ? side : 0.0F, skin.px(kNarrow));
    const float x = left ? margin : screen.x - margin - width;
    std::size_t shown = 0;
    for (const story::Task& task : ui.tasks) {
      if (task.state != story::TaskState::kOpen || task.optional || shown == kMost) continue;
      ++shown;
      const Strip strip(ui, task);
      const float height = strip.draw(nullptr, {}, width);
      if (!top) y -= height;
      strip.draw(&draw, {x, y}, width);
      y = top ? y + height + gap : y - gap;
    }
  }
  ornament::fade_since(draw, first, alpha);
}

}  // namespace sos::ui
