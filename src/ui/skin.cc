#include "ui/skin.hh"

#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <format>
#include <span>

#include "ui/fonts.hh"
#include "ui/frame.hh"

namespace sos::ui {
namespace {

constexpr float kBodySize = 24;
constexpr float kHintSize = 20;
constexpr float kLine = 1.2F;  // height of a line in sizes of its letters

std::string_view visible(std::string_view name) { return name.substr(0, name.find("##")); }

// The name of a control is its id too; everything after ### stays the same in every language.
bool hit(std::string_view name, ImVec2 size) {
  ImGui::PushID(name.data(), name.data() + name.size());
  const bool clicked = ImGui::InvisibleButton("hit", size);
  ImGui::PopID();
  return clicked;
}

void add_font(std::span<const std::uint32_t> data) {
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  // ImGui does not change the font data, but takes them without const.
  ImGui::GetIO().Fonts->AddFontFromMemoryTTF(const_cast<std::uint32_t*>(data.data()), static_cast<int>(data.size_bytes()),
                                             kBodySize, &config);
}

ImVec4 float4(ImU32 tint) { return ImGui::ColorConvertU32ToFloat4(tint); }

}  // namespace

void Skin::load_fonts() {
  add_font(body_font());
  add_font(heading_font());
  add_font(brush_font());
}

ImFont* Skin::font(Face face) { return ImGui::GetIO().Fonts->Fonts[static_cast<int>(face)]; }

void Skin::begin_frame(const Look& look, float scale, float page_age, float presence) {
  constexpr float kDesignHeight = 1080;
  look_ = look;
  page_age_ = page_age;
  presence_ = presence;
  art_.load();
  const float wanted = std::max(ImGui::GetIO().DisplaySize.y / kDesignHeight, 0.5F) * scale;
  if (std::abs(wanted - scale_) >= 0.001F) {
    scale_ = wanted;
    apply_style();
  }
  auto& c = ImGui::GetStyle().Colors;
  const Theme& now = look_.theme;
  c[ImGuiCol_Text] = float4(now.text);
  c[ImGuiCol_PopupBg] = float4(faded(now.silk_low, 0.96F));
  c[ImGuiCol_Border] = float4(faded(now.trim, 0.6F));
  c[ImGuiCol_ScrollbarGrab] = float4(faded(now.lining, 0.6F));
  c[ImGuiCol_ScrollbarGrabHovered] = float4(faded(now.lining, 0.85F));
  c[ImGuiCol_ScrollbarGrabActive] = float4(now.lining);
}

float Skin::arrival(int order) const {
  constexpr float kStep = 0.09F;
  constexpr float kTime = 0.55F;
  return presence_ * ornament::ease((page_age_ - kStep * static_cast<float>(order)) / kTime);
}

void Skin::apply_style() const {
  ImGuiStyle& style = ImGui::GetStyle();
  style = ImGuiStyle();
  ImGui::StyleColorsDark();
  style.WindowPadding = {18, 16};
  style.FramePadding = {12, 8};
  style.ItemSpacing = {12, 8};
  style.CellPadding = {10, 4};
  style.ScrollbarSize = 8;
  style.ScrollbarRounding = 4;
  style.PopupRounding = style.ChildRounding = 0;
  style.WindowBorderSize = style.ChildBorderSize = 0;
  style.ScaleAllSizes(scale_);
  style.MouseCursorScale = scale_;  // ScaleAllSizes drops the fraction, and below a scale of 1 the cursor vanished
  style.FontSizeBase = kBodySize;
  style.FontScaleMain = scale_;
  auto& c = style.Colors;
  c[ImGuiCol_WindowBg] = c[ImGuiCol_ChildBg] = {0, 0, 0, 0};
  c[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0.2F};
}

// Signal colours are light on silk and on dark paper, and dark on light paper.
ImU32 Skin::tone(Tone tone) const {
  const Theme& now = look_.theme;
  const bool paper = surface_ == Surface::kPaper;
  const ImU32 text = paper ? now.ink : now.text;
  const bool dark_text = (text & 0xFFU) + (text >> 8U & 0xFFU) + (text >> 16U & 0xFFU) < 384;
  switch (tone) {
    case Tone::kText: return text;
    case Tone::kMuted: return ornament::mixed(text, paper ? now.paper : now.silk, 0.34F);
    case Tone::kStrong: return paper ? now.seal : now.trim;
    case Tone::kGood: return dark_text ? IM_COL32(28, 92, 48, 255) : IM_COL32(146, 216, 164, 255);
    case Tone::kBad: return dark_text ? IM_COL32(168, 12, 20, 255) : IM_COL32(255, 108, 104, 255);
    case Tone::kWarn: return dark_text ? IM_COL32(140, 62, 0, 255) : IM_COL32(255, 186, 104, 255);
    case Tone::kPicked: return dark_text ? IM_COL32(24, 72, 140, 255) : IM_COL32(140, 190, 250, 255);
  }
  return text;
}

float Skin::animate(ImGuiID id, float target, float speed) {
  float& value = *ImGui::GetStateStorage()->GetFloatRef(id, target);
  value += (target - value) * (1 - std::exp(-std::min(ImGui::GetIO().DeltaTime, 0.05F) * speed));
  return value;
}

void Skin::label(ImDrawList& draw, Face face, float size, ImVec2 at, ImU32 tint, std::string_view line, float wrap) const {
  if (line.empty()) return;  // ImGui measures a line without an address by itself and crashes
  draw.AddText(font(face), px(size), at, tint, line.data(), line.data() + line.size(), wrap);
}

void Skin::centered(ImDrawList& draw, Face face, float size, ImVec2 middle, ImU32 tint, std::string_view line) const {
  const ImVec2 box = measure(face, size, line);
  label(draw, face, size, {middle.x - box.x / 2, middle.y - box.y / 2}, tint, line);
}

ImVec2 Skin::measure(Face face, float size, std::string_view line, float wrap) const {
  if (line.empty()) return {};
  return font(face)->CalcTextSizeA(px(size), FLT_MAX, wrap, line.data(), line.data() + line.size());
}

void Skin::prepare(Face face, float size, std::string_view line) const {
  ImFontBaked* const letters = font(face)->GetFontBaked(px(size));
  const char* const end = line.data() + line.size();
  for (const char* at = line.data(); at < end;) {  // bound: every step takes at least one byte
    unsigned int letter = 0;
    at += std::max(ImTextCharFromUtf8(&letter, at, end), 1);
    (void)letters->FindGlyph(static_cast<ImWchar>(letter));
  }
}

// Two red lines, the characters, and knots of ink under them, as on the strip on Miyuki's hat.
void Skin::talisman(ImDrawList& draw, ImVec2 from, ImVec2 to, const Talisman& strip) const {
  const Theme& now = look_.theme;
  const int first = draw.VtxBuffer.Size;
  const float width = to.x - from.x;
  const float height = to.y - from.y;
  const float center = (from.x + to.x) / 2;
  const ImU32 paper = ornament::mixed(ornament::mixed(now.paper, now.silk, 0.62F), now.paper, strip.awake);
  const ImU32 ink = ornament::mixed(faded(now.seal, 0.62F), now.seal, strip.awake);
  const float shift = width * 0.05F;
  art_.draw(draw, art::Picture::kPaper, {from.x + shift, from.y + shift}, {to.x + shift, to.y + shift}, IM_COL32(0, 0, 0, 90));
  art_.draw(draw, art::Picture::kPaper, from, to, paper);
  const float thin = std::max(width * 0.022F, 1.0F);
  for (const float x : {from.x + width * 0.15F, to.x - width * 0.15F}) {
    draw.AddLine({x, from.y + height * 0.03F}, {x, to.y - height * 0.03F}, ink, thin);
  }
  // The knots of the game go down to the end of the strip.
  const auto knots = [&](float top, ImU32 tint) {
    const art::Region& region = art::region_of(art::Picture::kKnots);
    const float wide = region.size.x * width;
    const float tall = wide * static_cast<float>(region.height) / static_cast<float>(region.width);
    const float share = std::min((to.y - height * 0.045F - top) / tall, 1.0F);
    if (share > 0.08F) art_.part(draw, art::Picture::kKnots, {center - wide / 2, top}, {center + wide / 2, top + tall * share}, {0, 0}, {1, share}, tint);
  };
  const bool two = !strip.second.empty();
  if (strip.order) {
    const ImU32 bright = ornament::mixed(ink, now.light, 0.45F * strip.glow);
    if (strip.glow > 0) ornament::glow(draw, {center, from.y + height * 0.4F}, width * 1.1F, faded(now.light, 0.5F * strip.glow));
    const auto written = [&](art::Picture picture) {
      const art::Region& region = art::region_of(picture);
      const ImVec2 at{from.x + region.at.x * width, from.y + region.at.y * height};
      art_.draw(draw, picture, at, {at.x + region.size.x * width, at.y + region.size.y * height}, bright);
    };
    written(art::Picture::kOrder);
    written(art::Picture::kKnots);
    const float size = width * 0.40F;
    centered(draw, Face::kBrush, size / scale_, {center, from.y + height * (two ? 0.60F : 0.67F)}, bright, strip.character);
    if (two) centered(draw, Face::kBrush, size / scale_, {center, from.y + height * 0.60F + size * 1.02F}, bright, strip.second);
    finish_talisman(draw, first, from, to, strip);
    return;
  }
  const float size = width * (two ? 0.56F : 0.64F);
  const float units = size / scale_;
  const float top = from.y + (two ? height * 0.17F : std::min(height * 0.27F, width * 0.62F));
  if (strip.glow > 0) {
    ornament::glow(draw, {center, top + size * (two ? 0.55F : 0.0F)}, width * 1.1F, faded(now.light, 0.5F * strip.glow));
  }
  const ImU32 bright = ornament::mixed(ink, now.light, 0.45F * strip.glow);
  centered(draw, Face::kBrush, units, {center, top}, bright, strip.character);
  float y = top + size * 0.62F;
  if (two) {
    centered(draw, Face::kBrush, units, {center, top + size * 1.02F}, bright, strip.second);
    y += size * 1.04F;
  }
  knots(y - size * 0.06F, bright);
  finish_talisman(draw, first, from, to, strip);
}

void Skin::finish_talisman(ImDrawList& draw, int first, ImVec2 from, ImVec2 to, const Talisman& strip) const {
  if (strip.burnt > 0.01F) {
    const float flicker = 0.75F + 0.25F * std::sin(static_cast<float>(ImGui::GetTime()) * 9);
    art_.draw(draw, art::Picture::kBurn, from, to, faded(look_.theme.light, strip.burnt * flicker));
  }
  ornament::fade_since(draw, first, strip.alpha);
  if (strip.angle != 0) ornament::turn_since(draw, first, {(from.x + to.x) / 2, from.y}, strip.angle);
}

void Skin::tag(ImDrawList& draw, ImVec2 from, ImVec2 to, float lit, float alpha) const {
  const Theme& now = look_.theme;
  const float shift = px(3);
  const float edge = std::min(px(16), (to.y - from.y) * 0.4F);
  art_.paper(draw, {from.x + shift, from.y + shift}, {to.x + shift, to.y + shift}, edge, true, IM_COL32(0, 0, 0, static_cast<int>(95 * alpha)));
  art_.paper(draw, from, to, edge, true, faded(ornament::mixed(ornament::mixed(now.paper, now.silk, 0.5F), now.paper, lit), alpha));
}

void Skin::stamp(ImDrawList& draw, ImVec2 center, float half, std::string_view character, float alpha, float angle) const {
  const Theme& now = look_.theme;
  const int first = draw.VtxBuffer.Size;
  // On dark paper the ink of the stamp is light: the character is cut out of it in the colour of the paper.
  // A small one gets two layers of ink: through its gaps the character would be lost.
  const int layers = half < px(30) ? 2 : 1;
  for (int i = 0; i < layers; ++i) {
    art_.draw(draw, art::Picture::kSeal, {center.x - half, center.y - half}, {center.x + half, center.y + half}, faded(now.seal, alpha));
  }
  const bool light_ink = (now.seal >> 8U & 0xFFU) > (now.paper >> 8U & 0xFFU);
  centered(draw, Face::kBrush, half * kStampLetter / scale_, center, faded(light_ink ? ornament::mixed(now.paper, now.silk_low, 0.45F) : now.paper, alpha), character);
  if (angle != 0) ornament::turn_since(draw, first, center, angle);
}

void Skin::brush_line(ImDrawList& draw, ImVec2 from, float width, float height, float drawn, ImU32 tint) const {
  const float share = std::clamp(drawn, 0.0F, 1.0F);
  if (share <= 0) return;
  art_.part(draw, art::Picture::kBrush, from, {from.x + width * share, from.y + height}, {0, 0}, {share, 1}, tint);
}

void Skin::section(std::string_view line) const {
  constexpr float kSize = 34;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const ImVec2 size = measure(Face::kHeading, kSize, line);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  label(draw, Face::kHeading, kSize, at, tone(Tone::kStrong), line);
  const float start = at.x + size.x + px(14);
  const float middle = at.y + size.y * 0.5F;
  if (start + px(60) < at.x + width) {
    const ImU32 thread = faded(tone(Tone::kStrong), 0.6F);
    ornament::diamond(draw, {start + px(4), middle}, px(4.5F), thread);
    draw_band(draw, {start + px(16), middle - px(6)}, {at.x + width - px(4), middle - px(6)}, px(12), motif_of(look_.level), thread, px(1.1F), 0.9F);
  }
  ImGui::Dummy({width, size.y});
}

void Skin::text(std::string_view line, Tone tint) const {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  label(*ImGui::GetWindowDrawList(), Face::kBody, kHintSize + 1, at, tone(tint), line, width);
  ImGui::Dummy({width, measure(Face::kBody, kHintSize + 1, line, width).y});
}

Touch Skin::touch(std::string_view id, ImVec2 size) const {
  Touch place;
  place.from = ImGui::GetCursorScreenPos();
  place.to = {place.from.x + size.x, place.from.y + size.y};
  place.clicked = hit(id, {std::max(size.x, 1.0F), std::max(size.y, 1.0F)});
  place.id = ImGui::GetItemID();
  place.hovered = ImGui::IsItemHovered();
  place.hover = animate(place.id, place.hovered ? 1.0F : 0.0F);
  return place;
}

Touch Skin::row(std::string_view id, float height) const { return touch(id, {ImGui::GetContentRegionAvail().x, height}); }

bool Skin::chapter(std::string_view name, std::string_view character, bool open, bool page) const {
  constexpr float kSize = 31;
  const Touch place = row(name, px(kChapterHeight));
  const Theme& now = look_.theme;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const float lit = animate(place.id + 1, open ? 1.0F : 0.0F, 8);
  const float middle = place.middle().y + px(2);
  const float slip = page ? lit : 0.0F;
  if (slip > 0.01F) tag(draw, {place.from.x + px(36), place.from.y + px(1)}, {place.from.x + px(36) + (place.to.x - place.from.x - px(36)) * slip, place.to.y}, 1, slip);
  stamp(draw, {place.from.x + px(20), middle}, px(14), character, 0.6F + 0.4F * std::max(lit, place.hover), -0.05F);
  const ImVec2 box = measure(Face::kHeading, kSize, visible(name));
  const ImU32 tint = ornament::mixed(ornament::mixed(now.text, now.trim, 0.45F), now.trim, std::max(lit, place.hover));
  label(draw, Face::kHeading, kSize, {place.from.x + px(44) + px(4) * slip, middle - box.y / 2 - px(1)}, ornament::mixed(tint, now.ink, slip), visible(name));
  const float from = place.from.x + px(56) + box.x;
  const float to = place.to.x - px(10);
  if (from < to && slip < 0.5F) {
    draw.AddRectFilledMultiColor({from, middle}, {to, middle + px(1.4F)}, faded(now.trim, 0.55F), faded(now.trim, 0), faded(now.trim, 0), faded(now.trim, 0.55F));
    ornament::diamond(draw, {from, middle + px(0.7F)}, px(3.4F), faded(now.trim, 0.8F));
  }
  return place.clicked;
}

// A slip of paper that comes out from behind the seam when its page is open.
bool Skin::leaf(std::string_view name, bool selected) const {
  constexpr float kSize = 23;
  const Touch place = row(name, px(kLeafHeight));
  const Theme& now = look_.theme;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const float open = animate(place.id + 1, selected ? 1.0F : 0.0F, 9);
  const float left = place.from.x + px(20);
  const float middle = place.middle().y;
  // The branch it hangs on.
  draw.AddLine({left, place.from.y}, {left, place.to.y}, faded(now.trim, 0.3F), px(1.2F));
  draw.AddLine({left, middle}, {left + px(16), middle}, faded(now.trim, 0.3F + 0.5F * std::max(open, place.hover)), px(1.2F));
  const float start = left + px(18);
  if (open > 0.01F) {
    tag(draw, {start - px(4), place.from.y + px(1.5F)}, {start + (place.to.x - start) * open, place.to.y - px(1.5F)}, 1, open);
  } else if (place.hover > 0.01F) {
    draw.AddRectFilledMultiColor({start, place.from.y + px(3)}, {place.to.x, place.to.y - px(3)}, faded(now.trim, 0.16F * place.hover), 0, 0, faded(now.trim, 0.16F * place.hover));
  }
  const ImVec2 box = measure(Face::kBody, kSize, visible(name));
  const float x = start + px(8) + px(6) * std::max(open, place.hover);
  label(draw, Face::kBody, kSize, {x, middle - box.y / 2 - px(1)}, ornament::mixed(faded(now.text, 0.78F + 0.22F * place.hover), now.ink, open), visible(name));
  if (open > 0.5F) ornament::diamond(draw, {place.to.x - px(18), middle}, px(5) * open, now.seal);
  return place.clicked;
}

bool Skin::button(std::string_view name, ImVec2 size, ButtonLook look) const {
  const Theme& now = look_.theme;
  const ImVec2 words = measure(Face::kBody, kBodySize, visible(name));
  if (size.x <= 0) size.x = words.x + px(52);
  if (size.y <= 0) size.y = px(46);
  const ImVec2 from = ImGui::GetCursorScreenPos();
  const bool clicked = hit(name, size);
  const float hover = animate(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.0F : 0.0F);
  const float chosen = animate(ImGui::GetItemID() + 1, look == ButtonLook::kPrimary ? 1.0F : 0.0F, 9);
  const float lift = px(2) * hover;
  const ImVec2 a{from.x, from.y - lift};
  const ImVec2 b{from.x + size.x, from.y + size.y - lift};
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  ImU32 tint = now.ink;
  if (surface_ == Surface::kPaper) {
    // A patch of silk on the paper.
    ornament::plate(draw, a, b, px(7), ornament::mixed(now.silk, now.lining, 0.15F * hover + 0.75F * chosen), faded(now.trim, 0.55F + 0.45F * hover), px(1.4F));
    tint = now.text;
  } else {
    tag(draw, a, b, 0.32F + 0.3F * hover + 0.68F * chosen);
    tint = faded(now.ink, 0.8F + 0.2F * std::max(hover, chosen));
  }
  const float wide = std::min(words.x + px(28), size.x - px(16));
  brush_line(draw, {(a.x + b.x - wide) / 2, b.y - px(15)}, wide, px(8), chosen, faded(surface_ == Surface::kPaper ? now.trim : now.seal, 0.85F));
  label(draw, Face::kBody, kBodySize, {(a.x + b.x - words.x) / 2, (a.y + b.y - words.y) / 2 - px(1.5F) * chosen}, tint, visible(name));
  return clicked;
}

ImVec2 Skin::slip_size(float size, std::string_view name) const {
  const ImVec2 words = measure(Face::kBody, size, name);
  return {words.x + px(size * 1.3F), words.y + px(2)};
}

bool Skin::slip(ImVec2 at, float size, std::string_view name) const {
  const ImVec2 before = ImGui::GetCursorScreenPos();
  ImGui::SetCursorScreenPos(at);
  const Touch place = touch("slip", slip_size(size, name));
  ImGui::SetCursorScreenPos(before);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  tag(draw, place.from, place.to, 0.35F + 0.65F * place.hover);
  centered(draw, Face::kBody, size, place.middle(), faded(look_.theme.ink, 0.8F + 0.2F * place.hover), name);
  return place.clicked;
}

float Skin::row_height(std::string_view hint, float width) const {
  const float text = hint.empty() ? 0 : measure(Face::kBody, kHintSize, hint, width).y;
  return px(8) + px(kBodySize * kLine) + text + px(10);
}

void Skin::named_row(ImDrawList& draw, const Touch& place, std::string_view name, std::string_view hint, float left, float right) const {
  const ImU32 warm = faded(tone(Tone::kStrong), 0.05F + 0.12F * place.hover);
  draw.AddRectFilledMultiColor(place.from, place.to, warm, faded(warm, 0), faded(warm, 0), warm);
  const float x = place.from.x + px(14) + left;
  label(draw, Face::kBody, kBodySize, {x, place.from.y + px(7)}, tone(Tone::kText), visible(name));
  if (hint.empty()) return;
  label(draw, Face::kBody, kHintSize, {x, place.from.y + px(8 + kBodySize * kLine)}, tone(Tone::kMuted), hint, place.to.x - x - right);
}

void Skin::rail(ImDrawList& draw, ImVec2 center, float on, float hover, float size) const {
  const Theme& now = look_.theme;
  const ImVec2 half{px(29) * size, px(14) * size};
  const ImVec2 from{center.x - half.x, center.y - half.y};
  const ImVec2 to{center.x + half.x, center.y + half.y};
  const ImU32 fill = ornament::mixed(ornament::mixed(now.silk_low, IM_COL32_BLACK, 0.35F), ornament::mixed(now.lining, now.light, 0.25F), on);
  draw.AddRectFilled(from, to, fill, half.y);
  draw.AddRect(from, to, ornament::mixed(faded(tone(Tone::kMuted), 0.6F + 0.4F * hover), now.trim, on), half.y, px(1.6F));
  const ImVec2 bead{std::lerp(from.x + half.y, to.x - half.y, on), center.y};
  if (on > 0.01F) ornament::glow(draw, bead, half.y * 2.2F, faded(now.light, 0.55F * on));
  const float radius = half.y * (0.66F + 0.06F * hover);
  draw.AddCircleFilled(bead, radius, ornament::mixed(tone(Tone::kMuted), IM_COL32(255, 248, 232, 255), on), 24);
  draw.AddCircle(bead, radius, faded(IM_COL32_BLACK, 0.35F), 24, px(1));
}

void Skin::check(ImDrawList& draw, ImVec2 center, float half, bool done, float lit) const {
  const Theme& now = look_.theme;
  const ImVec2 from{center.x - half, center.y - half};
  const ImVec2 to{center.x + half, center.y + half};
  const ImU32 good = tone(Tone::kGood);
  draw.AddRectFilled(from, to, done ? faded(good, 0.22F) : faded(now.silk_low, 0.8F), half * 0.3F);
  draw.AddRect(from, to, done ? faded(good, 0.75F) : ornament::mixed(faded(tone(Tone::kMuted), 0.7F), now.trim, lit), half * 0.3F, px(1.4F + 0.6F * lit));
  if (!done) return;
  const std::array<ImVec2, 3> tick{{{center.x - half * 0.52F, center.y + half * 0.02F}, {center.x - half * 0.12F, center.y + half * 0.45F}, {center.x + half * 0.58F, center.y - half * 0.48F}}};
  draw.AddPolyline(tick.data(), 3, good, px(2.6F));
}

bool Skin::toggle(std::string_view name, std::string_view hint, bool& value) const {
  const float right = px(88);
  const Touch place = row(name, std::max(row_height(hint, ImGui::GetContentRegionAvail().x - px(14) - right), px(56)));
  if (place.clicked) value = !value;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  named_row(draw, place, name, hint, 0, right);
  const float on = animate(ImGui::GetItemID() + 1, value ? 1.0F : 0.0F, 9);
  rail(draw, {place.to.x - px(42), (place.from.y + place.to.y) / 2}, on, place.hover);
  return place.clicked;
}

// An incense stick: it glows where the value is.
bool Skin::slider(std::string_view name, std::string_view hint, float& value, float lowest, float highest, float step,
                  const std::string& shown) const {
  const Theme& now = look_.theme;
  const float right = px(90);
  const float text = row_height(hint, ImGui::GetContentRegionAvail().x - px(14) - right);
  const Touch place = row(name, text + px(26));
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  named_row(draw, place, name, hint, 0, right);
  const float from = place.from.x + px(18);
  const float to = place.to.x - px(24);
  const float y = place.from.y + text + px(6);
  if (ImGui::IsItemActive()) {
    const float share = std::clamp((ImGui::GetIO().MousePos.x - from) / (to - from), 0.0F, 1.0F);
    value = std::clamp(std::round((lowest + share * (highest - lowest)) / step) * step, lowest, highest);
  }
  const float share = animate(ImGui::GetItemID() + 1, (value - lowest) / (highest - lowest), 22);
  const float at = from + (to - from) * share;
  constexpr int kMaxTicks = 64;
  const int ticks = std::min(static_cast<int>(std::lround((highest - lowest) / step)), kMaxTicks);
  for (int i = 0; i <= ticks; ++i) {
    const float x = from + (to - from) * static_cast<float>(i) / static_cast<float>(std::max(ticks, 1));
    draw.AddLine({x, y + px(6)}, {x, y + px(10)}, faded(tone(Tone::kMuted), 0.5F), px(1));
  }
  draw.AddLine({at, y}, {to, y}, faded(tone(Tone::kMuted), 0.4F), px(2));
  draw.AddRectFilledMultiColor({from, y - px(2.5F)}, {at, y + px(2.5F)}, now.lining, now.light, now.light, now.lining);
  ornament::glow(draw, {at, y}, px(26), faded(now.light, 0.5F + 0.25F * place.hover));
  draw.AddCircleFilled({at, y}, px(6) + px(1.5F) * place.hover, now.light);
  draw.AddCircleFilled({at, y}, px(3), IM_COL32(255, 246, 226, 255));
  // Smoke.
  constexpr int kPoints = 14;
  std::array<ImVec2, kPoints> smoke;
  const auto time = static_cast<float>(ImGui::GetTime());
  for (int i = 0; i < kPoints; ++i) {
    const float up = static_cast<float>(i) / (kPoints - 1);
    smoke[static_cast<std::size_t>(i)] = {at + px(7) * up * std::sin(up * 5 - time * 1.7F), y - px(6) - px(30) * up};
  }
  for (int i = 1; i < kPoints; ++i) {
    const auto index = static_cast<std::size_t>(i);
    draw.AddLine(smoke[index - 1], smoke[index], faded(tone(Tone::kText), 0.26F * (1 - static_cast<float>(i) / kPoints)), px(1.6F));
  }
  const ImVec2 size = measure(Face::kHeading, kBodySize + 10, shown);
  label(draw, Face::kHeading, kBodySize + 10, {place.to.x - px(18) - size.x, place.from.y + px(3)}, tone(Tone::kStrong), shown);
  return ImGui::IsItemDeactivated();
}

bool Skin::option(std::string_view name, std::string_view hint, std::string_view shown, bool active) const {
  const ImVec2 size = measure(Face::kBody, kBodySize, shown);
  const float right = size.x + px(58);
  const Touch place = row(name, row_height(hint, ImGui::GetContentRegionAvail().x - px(14) - right));
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  named_row(draw, place, name, hint, 0, right);
  const float middle = (place.from.y + place.to.y) / 2;
  const ImVec2 from{place.to.x - size.x - px(46), middle - px(20)};
  const ImVec2 to{place.to.x - px(12), middle + px(20)};
  const Theme& now = look_.theme;
  ornament::plate(draw, from, to, px(6), ornament::mixed(ornament::mixed(now.silk_low, now.cloth, 0.4F), now.lining, active ? 0.85F : 0.3F * place.hover), faded(now.trim, 0.5F + 0.5F * place.hover), px(1.5F));
  label(draw, Face::kBody, kBodySize, {(from.x + to.x - size.x) / 2, middle - size.y / 2}, now.text, shown);
  return place.clicked;
}

bool Skin::choice(std::string_view name, bool selected, ImVec2 size) const {
  constexpr float kSize = 22;
  const Theme& now = look_.theme;
  const Touch place = touch(name, size);
  const float lit = animate(place.id + 1, selected ? 1.0F : 0.0F, 9);
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImU32 rest = ornament::mixed(now.silk_low, now.cloth, 0.35F + 0.35F * place.hover);
  ornament::plate(draw, place.from, place.to, px(6), ornament::mixed(rest, ornament::mixed(now.lining, now.silk_low, 0.15F), lit),
                  faded(now.trim, 0.3F + 0.3F * place.hover + 0.4F * lit), px(1.3F + 0.9F * lit));
  // A long name is written a little smaller.
  const std::string_view shown = visible(name);
  const float own = std::min((size.x - px(14)) / std::max(measure(Face::kBody, kSize, shown).x, 1.0F), 1.0F) * kSize;
  centered(draw, Face::kBody, own, {place.middle().x, place.middle().y - px(1)}, ornament::mixed(tone(Tone::kMuted), now.text, std::max(lit, place.hover)), shown);
  return place.clicked;
}

KindClick Skin::kind(std::string_view name, std::string_view count, bool shown, bool picked) const {
  const Touch place = row(name, px(34));
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImU32 warm = faded(tone(Tone::kStrong), 0.13F * place.hover);
  draw.AddRectFilledMultiColor(place.from, place.to, warm, faded(warm, 0), faded(warm, 0), warm);
  const float middle = (place.from.y + place.to.y) / 2;
  const float alpha = animate(ImGui::GetItemID() + 1, shown ? 1.0F : 0.42F);
  const ImVec2 words = measure(Face::kBody, kBodySize - 1, name);
  label(draw, Face::kBody, kBodySize - 1, {place.from.x + px(kKindSign), middle - words.y / 2}, faded(tone(Tone::kText), alpha), name);
  const ImVec2 size = measure(Face::kBody, kBodySize - 1, count);
  label(draw, Face::kBody, kBodySize - 1, {place.to.x - px(44) - size.x, middle - size.y / 2}, faded(tone(Tone::kMuted), alpha), count);
  const bool over_ring = ImGui::GetIO().MousePos.x >= place.to.x - px(36);
  const float lit = animate(ImGui::GetItemID() + 2, picked ? 1.0F : 0.0F);
  const ImVec2 ring{place.to.x - px(18), middle};
  draw.AddCircle(ring, px(8), faded(tone(Tone::kPicked), std::max(lit, over_ring ? place.hover : 0.4F)), 0, px(1.8F));
  draw.AddCircleFilled(ring, px(4.5F) * lit, tone(Tone::kPicked));
  if (!place.clicked) return KindClick::kNone;
  return over_ring ? KindClick::kPick : KindClick::kShow;
}

void Skin::fact(std::string_view name, std::string_view value, Tone tint, float spare) const {
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x - spare;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 left = measure(Face::kBody, kBodySize, name);
  const ImVec2 right = measure(Face::kBody, kBodySize, value);
  label(draw, Face::kBody, kBodySize, at, tone(Tone::kMuted), name);
  label(draw, Face::kBody, kBodySize, {at.x + width - right.x, at.y}, tone(tint), value);
  const float end = at.x + width - right.x - px(8);
  constexpr int kMaxDots = 256;
  float x = at.x + left.x + px(10);
  for (int i = 0; i < kMaxDots && x < end; ++i, x += px(8)) {
    draw.AddRectFilled({x, at.y + px(19)}, {x + px(2), at.y + px(21)}, faded(tone(Tone::kMuted), 0.45F));
  }
  ImGui::Dummy({width, px(kBodySize * kLine)});
}

void Skin::large_fact(std::string_view name, std::string_view value, Tone tint) const {
  constexpr float kSize = 42;
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const float top = measure(Face::kBody, kHintSize, name, width).y;
  label(draw, Face::kBody, kHintSize, at, tone(Tone::kMuted), name, width);
  label(draw, Face::kHeading, kSize, {at.x, at.y + top - px(4)}, tone(tint), value, width);
  ImGui::Dummy({width, top + measure(Face::kHeading, kSize, value, width).y - px(4)});
}

// A stroke of a brush that runs dry.
void Skin::gauge(std::string_view name, double value, double limit, Tone tint) const {
  fact(name, std::format("{:.0f} / {:.0f}", value, limit), tint);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  const float wanted = limit > 0 ? static_cast<float>(std::clamp(value / limit, 0.0, 1.0)) : 0.0F;
  ImGui::PushID(name.data(), name.data() + name.size());
  const float share = animate(ImGui::GetID("share"), wanted, 6);
  ImGui::PopID();
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  brush_line(draw, {at.x, at.y - px(2)}, width, px(17), 1, faded(tone(Tone::kMuted), 0.22F));
  if (share > 0.01F) art_.draw(draw, art::Picture::kBrush, {at.x, at.y - px(2)}, {at.x + width * share, at.y + px(15)}, tone(tint));
  ImGui::Dummy({width, px(18)});
}

Card::Card(const Skin& skin, int order, std::string_view title, const Place& place, Surface surface) : skin_(skin), shown_(skin.arrival(order)) {
  const Theme& now = skin.theme();
  const bool paper = surface == Surface::kPaper;
  const ImVec2 clip_from = ImGui::GetWindowDrawList()->GetClipRectMin();
  const ImVec2 clip_to = ImGui::GetWindowDrawList()->GetClipRectMax();
  ImGui::SetCursorScreenPos({place.at.x, place.at.y + skin.px(26) * (1 - shown_)});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, paper ? ImVec2(skin.px(44), skin.px(26)) : ImVec2(skin.px(24), skin.px(18)));
  ImGui::PushID(order);
  ImGui::BeginChild("card", place.size, ImGuiChildFlags_AlwaysUseWindowPadding);
  ImGui::PopStyleVar();
  ImDrawList& draw = *ImGui::GetWindowDrawList();
  const ImVec2 from = ImGui::GetWindowPos();
  const ImVec2 to{from.x + place.size.x, from.y + place.size.y};
  // The window cuts its own drawing at the padding, the plate goes up to the edge.
  draw.PushClipRect({std::max(from.x, clip_from.x), std::max(from.y, clip_from.y)}, {std::min(to.x, clip_to.x), std::min(to.y, clip_to.y)});
  if (paper) {
    skin.art().paper(draw, from, to, skin.px(26), false, now.paper);
    for (const float x : {from.x + skin.px(24), to.x - skin.px(24)}) {
      draw.AddLine({x, from.y + skin.px(14)}, {x, to.y - skin.px(14)}, faded(now.seal, 0.75F), skin.px(2));
    }
  } else {
    const ImU32 top = faded(ornament::mixed(now.silk, now.cloth, 0.34F), 0.86F);
    const ImU32 low = faded(ornament::mixed(now.silk_low, now.silk, 0.45F), 0.86F);
    draw.AddRectFilledMultiColor(from, to, top, top, low, low);
    const int first = draw.VtxBuffer.Size;
    const float side = skin.px(110);
    const ImVec2 waves{std::max(from.x, to.x - side * 4), std::max(from.y, to.y - side * 1.2F)};
    skin.art().tiles(draw, art::Picture::kWaves, waves, to, side, now.trim);
    // The embroidery is gone towards the middle of the card.
    for (int i = first; i < draw.VtxBuffer.Size; ++i) {
      const ImVec2 at = draw.VtxBuffer[i].pos;
      const float share = std::clamp((at.x - waves.x) / std::max(to.x - waves.x, 1.0F), 0.0F, 1.0F) * std::clamp((at.y - waves.y) / std::max(to.y - waves.y, 1.0F), 0.0F, 1.0F);
      draw.VtxBuffer[i].col = faded(now.trim, 0.2F * share);
    }
    draw_card_frame(skin, draw, from, to);
  }
  draw.PopClipRect();
  skin.surface_ = surface;
  if (title.empty()) return;
  if (!paper) {
    skin.section(title);
    skin.space(2);
    return;
  }
  constexpr float kTitle = 44;
  const ImVec2 size = skin.measure(Face::kHeading, kTitle, title);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  skin.centered(draw, Face::kHeading, kTitle, {at.x + width / 2, at.y + size.y / 2}, now.seal, title);
  const float line = std::min(size.x + skin.px(60), width);
  skin.brush_line(draw, {at.x + (width - line) / 2, at.y + size.y - skin.px(6)}, line, skin.px(10), skin.arrival(order + 3), faded(now.seal, 0.8F));
  ImGui::Dummy({width, size.y + skin.px(12)});
}

Card::~Card() {
  skin_.surface_ = Surface::kSilk;
  ornament::fade_since(*ImGui::GetWindowDrawList(), 0, shown_);
  ImGui::EndChild();
  ImGui::PopID();
}

}  // namespace sos::ui
