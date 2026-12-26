#pragma once
#include <imgui.h>

#include <array>
#include <functional>
#include <span>

// The ornaments of the menu, drawn from lines and light only: plates, hearts, floating sparks.
// `unit` is one unit of a screen 1080 high, in pixels.
namespace sos::ui::ornament {

[[nodiscard]] ImU32 faded(ImU32 tint, float alpha);
[[nodiscard]] ImU32 mixed(ImU32 a, ImU32 b, float share);
// From 0 to 1: a quick start and a soft end.
[[nodiscard]] float ease(float share);
// Makes everything the list has got since the given vertex more transparent.
void fade_since(ImDrawList& draw, int first_vertex, float alpha);
// `seen` from 0 to 1 for every point of the line.
void fading_line(ImDrawList& draw, std::span<const ImVec2> points, ImU32 tint, float thickness, const std::function<float(int)>& seen);

// Every corner has a colour of its own. Without soft edges: quads that touch each other show no seam.
void quad(ImDrawList& draw, const std::array<ImVec2, 4>& at, const std::array<ImU32, 4>& tints);

// A round light that is gone at its edge.
void glow(ImDrawList& draw, ImVec2 center, float radius, ImU32 tint);
void diamond(ImDrawList& draw, ImVec2 center, float half, ImU32 tint);
// A plate with cut corners.
void plate(ImDrawList& draw, ImVec2 from, ImVec2 to, float cut, ImU32 fill, ImU32 edge, float thickness);
void shadow(ImDrawList& draw, ImVec2 from, ImVec2 to, float width, ImU32 tint);

void heart(ImDrawList& draw, ImVec2 center, float half, ImU32 tint);
// Turns everything the list has got since the given vertex around a point.
void turn_since(ImDrawList& draw, int first_vertex, ImVec2 pivot, float angle);

// What floats in the air around the menu.
struct Drift {
  ImU32 glow = 0;
  ImU32 core = 0;
  float speed = 1;   // up; negative: down
  float hearts = 0;  // from 0 to 1: how many of the sparks are hearts
  float scraps = 0;  // from 0 to 1: how many of them are scraps of burnt paper
  float alpha = 1;
};
void drift(ImDrawList& draw, ImVec2 from, ImVec2 to, float unit, const Drift& look);

}  // namespace sos::ui::ornament
