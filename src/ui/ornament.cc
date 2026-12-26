#include "ui/ornament.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace sos::ui::ornament {
namespace {

constexpr float kTurn = 2 * std::numbers::pi_v<float>;

float seconds() { return static_cast<float>(std::fmod(ImGui::GetTime(), 3600.0)); }
ImVec2 around(ImVec2 center, float radius, float angle) {
  return {center.x + std::sin(angle) * radius, center.y - std::cos(angle) * radius};
}
// The same number from 0 to 1 for the same seed.
float chance(int seed, int salt) {
  const float value = std::sin(static_cast<float>(seed) * 12.9898F + static_cast<float>(salt) * 78.233F) * 43758.547F;
  return value - std::floor(value);
}

// A part of a round light. `bend`: how strong it still is at which share of the radius.
void fan(ImDrawList& draw, ImVec2 center, float radius, float start, float turn, int parts, ImVec2 bend, ImU32 tint) {
  if ((tint & IM_COL32_A_MASK) == 0 || radius <= 0) return;
  const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
  const int points = parts + 1;
  draw.PrimReserve(parts * 9, 1 + 2 * points);
  const unsigned base = draw._VtxCurrentIdx;
  for (int i = 0; i < parts; ++i) {
    const int near = 1 + i;
    const int far = near + points;
    for (const int offset : {0, near, near + 1, near, far, far + 1, near, far + 1, near + 1}) {
      draw.PrimWriteIdx(static_cast<ImDrawIdx>(base + static_cast<unsigned>(offset)));
    }
  }
  draw.PrimWriteVtx(center, white, tint);
  for (const ImVec2 ring : {bend, ImVec2{1, 0}}) {
    for (int i = 0; i < points; ++i) {
      const float angle = start + turn * static_cast<float>(i) / static_cast<float>(parts);
      draw.PrimWriteVtx(around(center, radius * ring.x, angle), white, faded(tint, ring.y));
    }
  }
}

}  // namespace

ImU32 faded(ImU32 tint, float alpha) {
  const auto full = static_cast<float>(tint >> IM_COL32_A_SHIFT);
  const auto part = static_cast<ImU32>(full * std::clamp(alpha, 0.0F, 1.0F) + 0.5F);
  return (tint & ~IM_COL32_A_MASK) | part << IM_COL32_A_SHIFT;
}

ImU32 mixed(ImU32 a, ImU32 b, float share) {
  const ImVec4 from = ImGui::ColorConvertU32ToFloat4(a);
  const ImVec4 to = ImGui::ColorConvertU32ToFloat4(b);
  const float part = std::clamp(share, 0.0F, 1.0F);
  return ImGui::ColorConvertFloat4ToU32({from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part, from.z + (to.z - from.z) * part,
                                         from.w + (to.w - from.w) * part});
}

float ease(float share) {
  const float rest = 1 - std::clamp(share, 0.0F, 1.0F);
  return 1 - rest * rest * rest;
}

void fade_since(ImDrawList& draw, int first_vertex, float alpha) {
  if (alpha >= 1) return;
  for (int i = first_vertex; i < draw.VtxBuffer.Size; ++i) draw.VtxBuffer[i].col = faded(draw.VtxBuffer[i].col, alpha);
}

void fading_line(ImDrawList& draw, std::span<const ImVec2> points, ImU32 tint, float thickness, const std::function<float(int)>& seen) {
  const auto count = static_cast<int>(points.size());
  const int first = draw.VtxBuffer.Size;
  if (count < 2) return;
  draw.AddPolyline(points.data(), count, tint, thickness);
  const int each = (draw.VtxBuffer.Size - first) / count;  // ImGui gives every point the same number of corners
  for (int i = 0; i < count; ++i) {
    const float alpha = seen(i);
    for (int corner = 0; corner < each; ++corner) {
      ImU32& color = draw.VtxBuffer[first + i * each + corner].col;
      color = faded(color, alpha);
    }
  }
}

void quad(ImDrawList& draw, const std::array<ImVec2, 4>& at, const std::array<ImU32, 4>& tints) {
  const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
  draw.PrimReserve(6, 4);
  const auto first = static_cast<ImDrawIdx>(draw._VtxCurrentIdx);
  for (const int corner : {0, 1, 2, 0, 2, 3}) draw.PrimWriteIdx(static_cast<ImDrawIdx>(first + corner));
  for (std::size_t i = 0; i < at.size(); ++i) draw.PrimWriteVtx(at[i], white, tints[i]);
}

void glow(ImDrawList& draw, ImVec2 center, float radius, ImU32 tint) { fan(draw, center, radius, 0, kTurn, 36, {0.45F, 0.34F}, tint); }

void diamond(ImDrawList& draw, ImVec2 center, float half, ImU32 tint) {
  draw.AddQuadFilled({center.x, center.y - half}, {center.x + half, center.y}, {center.x, center.y + half}, {center.x - half, center.y}, tint);
}

void plate(ImDrawList& draw, ImVec2 from, ImVec2 to, float cut, ImU32 fill, ImU32 edge, float thickness) {
  const std::array<ImVec2, 8> shape{{{from.x + cut, from.y}, {to.x - cut, from.y}, {to.x, from.y + cut}, {to.x, to.y - cut},
                                     {to.x - cut, to.y}, {from.x + cut, to.y}, {from.x, to.y - cut}, {from.x, from.y + cut}}};
  draw.AddConvexPolyFilled(shape.data(), static_cast<int>(shape.size()), fill);
  if (thickness > 0) draw.AddPolyline(shape.data(), static_cast<int>(shape.size()), edge, ImDrawFlags_Closed, thickness);
}

void shadow(ImDrawList& draw, ImVec2 from, ImVec2 to, float width, ImU32 tint) {
  const ImU32 none = faded(tint, 0);
  draw.AddRectFilledMultiColor({from.x, from.y - width}, {to.x, from.y}, none, none, tint, tint);
  draw.AddRectFilledMultiColor({from.x, to.y}, {to.x, to.y + width}, tint, tint, none, none);
  draw.AddRectFilledMultiColor({from.x - width, from.y}, {from.x, to.y}, none, tint, tint, none);
  draw.AddRectFilledMultiColor({to.x, from.y}, {to.x + width, to.y}, tint, none, none, tint);
  int quarter = 0;
  for (const ImVec2 corner : {ImVec2{to.x, from.y}, to, ImVec2{from.x, to.y}, from}) {
    fan(draw, corner, width, kTurn / 4 * static_cast<float>(quarter++), kTurn / 4, 10, {0.5F, 0.5F}, tint);
  }
}

void heart(ImDrawList& draw, ImVec2 center, float half, ImU32 tint) {
  constexpr int kPoints = 24;
  std::array<ImVec2, kPoints> edge;
  for (int i = 0; i < kPoints; ++i) {
    const float angle = kTurn * static_cast<float>(i) / kPoints;
    const float sine = std::sin(angle);
    const float y = 13 * std::cos(angle) - 5 * std::cos(2 * angle) - 2 * std::cos(3 * angle) - std::cos(4 * angle);
    edge[static_cast<std::size_t>(i)] = {center.x + half * sine * sine * sine, center.y - half * (y + 2) / 16};
  }
  draw.AddConcavePolyFilled(edge.data(), kPoints, tint);
}

void turn_since(ImDrawList& draw, int first_vertex, ImVec2 pivot, float angle) {
  const float cosine = std::cos(angle);
  const float sine = std::sin(angle);
  for (int i = first_vertex; i < draw.VtxBuffer.Size; ++i) {
    ImVec2& at = draw.VtxBuffer[i].pos;
    const ImVec2 arm{at.x - pivot.x, at.y - pivot.y};
    at = {pivot.x + arm.x * cosine - arm.y * sine, pivot.y + arm.x * sine + arm.y * cosine};
  }
}

void drift(ImDrawList& draw, ImVec2 from, ImVec2 to, float unit, const Drift& look) {
  constexpr int kCount = 52;
  const float time = seconds();
  for (int i = 0; i < kCount; ++i) {
    const float period = (11 + 13 * chance(i, 1)) / std::max(std::abs(look.speed), 0.1F);
    const float walked = time / period + chance(i, 2);
    const float share = walked - std::floor(walked);
    const float height = look.speed < 0 ? 1 - share : share;
    const float sway = std::sin(time * (0.25F + 0.3F * chance(i, 4)) + static_cast<float>(i)) * 34 * unit;
    const ImVec2 at{from.x + (to.x - from.x) * chance(i, 5) + sway, to.y - (to.y - from.y) * height};
    const float strength = look.alpha * std::sin(std::numbers::pi_v<float> * share) * (0.35F + 0.65F * chance(i, 6));
    const float size = (1.1F + 1.5F * chance(i, 7)) * unit;
    const float kind = chance(i, 8);
    glow(draw, at, size * 6, faded(look.glow, 0.35F * strength));
    if (kind < look.hearts) {
      heart(draw, at, size * 3.2F, faded(look.core, 0.8F * strength));
    } else if (kind < look.hearts + look.scraps) {
      const int first = draw.VtxBuffer.Size;
      draw.AddRectFilled({at.x - size * 1.6F, at.y - size * 3}, {at.x + size * 1.6F, at.y + size * 3}, faded(look.core, 0.55F * strength));
      turn_since(draw, first, at, time * (0.4F + chance(i, 9)) * (chance(i, 10) < 0.5F ? 1.0F : -1.0F) + static_cast<float>(i));
    } else {
      draw.AddCircleFilled(at, size, faded(look.core, strength), 8);
    }
  }
}

}  // namespace sos::ui::ornament
