#pragma once
#include <algorithm>
#include <cmath>

// As much of the shader language as coat_look.hlsli needs, so that its text can be run as C++ too.
namespace sos::shaders {

struct float3 {
  float x = 0;
  float y = 0;
  float z = 0;

  constexpr float3() = default;
  constexpr float3(float a, float b, float c) : x(a), y(b), z(c) {}
};

constexpr float3 operator+(float3 a, float3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr float3 operator-(float3 a, float3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr float3 operator*(float3 a, float b) { return {a.x * b, a.y * b, a.z * b}; }

using std::abs;
using std::cos;
using std::floor;
using std::max;
using std::min;
using std::pow;
using std::sin;
using std::sqrt;

inline float frac(float x) { return x - std::floor(x); }
inline float saturate(float x) { return std::clamp(x, 0.0F, 1.0F); }
constexpr float lerp(float a, float b, float share) { return a + (b - a) * share; }
constexpr float3 lerp(float3 a, float3 b, float share) { return a + (b - a) * share; }
inline float smoothstep(float from, float to, float x) {
  const float share = saturate((x - from) / (to - from));
  return share * share * (3 - 2 * share);
}
constexpr float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr float3 cross(float3 a, float3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float3 normalize(float3 a) { return a * (1 / std::sqrt(dot(a, a))); }

#include "shaders/coat_look.hlsli"

}  // namespace sos::shaders
