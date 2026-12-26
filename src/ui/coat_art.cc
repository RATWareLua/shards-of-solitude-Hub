#include "ui/coat_art.hh"

#include <algorithm>
#include <cmath>

#include "game/coat_numbers.hh"
#include "ui/frame.hh"

namespace sos::ui {
namespace {

using art::Picture;

struct Views {
  Picture body;
  Picture form;
  float span;  // how much of a whole body it shows: the patterns are as large as in the game
};
constexpr Views views_of(Model model) {
  return model == Model::kMiyuki ? Views{Picture::kPortrait, Picture::kPortraitForm, 0.4F} : Views{Picture::kMedkit, Picture::kMedkitForm, 1};
}

ImU32 dimmed(ImU32 tint, float share) { return ornament::mixed(tint, IM_COL32_BLACK, share); }

struct Frame {
  ImVec2 from;
  ImVec2 to;
};

// The same shader draws the bodies in the game.
void draw_coat(const Skin& skin, ImDrawList& draw, const Views& views, const game::Coat& coat, ImU32 own, const Frame& at) {
  if (coat.material == game::Material::kNone) return;
  constexpr float kDisplay = 2.2F;
  const ImVec4 tint = ImGui::ColorConvertU32ToFloat4(color_of(coat, own));
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  skin.art().coat(draw, skin.coat_painter(), views.form,
                  {.from = {at.from.x, at.from.y},
                   .to = {at.to.x, at.to.y},
                   .color = {std::pow(tint.x, kDisplay), std::pow(tint.y, kDisplay), std::pow(tint.z, kDisplay)},
                   .strength = coat.strength,
                   .screen = {screen.x, screen.y},
                   .span = views.span,
                   .time = static_cast<float>(ImGui::GetTime()),
                   .material = static_cast<int>(coat.material)});
}

}  // namespace

ImU32 color_of(const game::Coat& coat, ImU32 own) {
  return coat.own_color ? own : IM_COL32(coat.color >> 16U & 0xFFU, coat.color >> 8U & 0xFFU, coat.color & 0xFFU, 255);
}

void draw_coats(const Skin& skin, ImDrawList& draw, Model model, const game::Coats& coats, ImU32 own, const HalfNames& names, ImVec2 from, ImVec2 to) {
  const Theme& now = skin.theme();
  const Views views = views_of(model);
  const art::Region& region = art::region_of(views.body);
  const float line = skin.px(44);  // the names under the halves
  const ImVec2 room{to.x - from.x, to.y - from.y - line};
  const float margin = model == Model::kMiyuki ? 1.0F : 0.98F;
  const float scale = std::min(room.x / static_cast<float>(region.width), room.y / static_cast<float>(region.height)) * margin;
  const ImVec2 half{static_cast<float>(region.width) * scale / 2, static_cast<float>(region.height) * scale / 2};
  const float middle = (from.x + to.x) / 2;
  const float low = to.y - line;
  // The portrait stands on the lower edge, an item hangs in the middle.
  const float center = model == Model::kMiyuki ? low - half.y : (from.y + low) / 2;
  const Frame at{{middle - half.x, center - half.y}, {middle + half.x, center + half.y}};

  draw.PushClipRect({middle, from.y}, {to.x, low}, true);
  draw.AddRectFilledMultiColor({middle, from.y}, {to.x, low}, dimmed(now.silk, 0.35F), dimmed(now.silk, 0.6F), dimmed(now.silk_low, 0.5F), dimmed(now.silk_low, 0.2F));
  ornament::glow(draw, {middle, center}, half.x * 1.25F, faded(now.light, 0.22F));
  // Most of the coats are a body of their own, and that of the game goes.
  const bool body = coats.visible.material == game::Material::kNone || game::lies_on_body(coats.visible.material);
  if (body) skin.art().draw(draw, views.body, at.from, at.to, IM_COL32_WHITE);
  if (body && model == Model::kMiyuki) {
    const art::Region& eyes = art::region_of(Picture::kPortraitEyes);
    const ImVec2 a{at.from.x + eyes.at.x * 2 * half.x, at.from.y + eyes.at.y * 2 * half.y};
    const ImVec2 b{a.x + eyes.size.x * 2 * half.x, a.y + eyes.size.y * 2 * half.y};
    skin.art().draw(draw, Picture::kPortraitEyes, a, b, faded(own, 0.55F));
  }
  draw_coat(skin, draw, views, coats.visible, own, at);
  draw.PopClipRect();

  draw.PushClipRect({from.x, from.y}, {middle, low}, true);
  skin.art().cover(draw, Picture::kBricks, {from.x, from.y}, {middle, low}, IM_COL32(176, 170, 166, 255));
  draw.AddRectFilled({from.x, from.y}, {middle, low}, faded(now.silk_low, 0.35F));
  draw_coat(skin, draw, views, coats.hidden, own, at);
  draw.PopClipRect();
  // The end of the wall.
  draw.AddRectFilledMultiColor({middle, from.y}, {middle + skin.px(16), low}, IM_COL32(0, 0, 0, 170), 0, 0, IM_COL32(0, 0, 0, 170));
  draw.AddLine({middle, from.y}, {middle, to.y}, faded(now.trim, 0.8F), skin.px(1.6F));

  draw.AddRectFilled({from.x, low}, to, faded(now.silk_low, 0.9F));
  draw.AddLine({from.x, low}, {to.x, low}, faded(now.trim, 0.6F), skin.px(1.2F));
  skin.centered(draw, Face::kBody, 22, {(from.x + middle) / 2, (low + to.y) / 2 - skin.px(1)}, now.text, names.hidden);
  skin.centered(draw, Face::kBody, 22, {(middle + to.x) / 2, (low + to.y) / 2 - skin.px(1)}, now.text, names.visible);
  draw.AddRect(from, to, faded(now.trim, 0.8F), 0, skin.px(1.6F));
}

}  // namespace sos::ui
