#include "radar/projection.hh"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sos::radar {
namespace {

double dot(const game::Point& a, const game::Point& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

}  // namespace

// Axes of FRotationMatrix: X forward, Y to the right, Z up.
Projection::Projection(const game::Camera& camera, double width_to_height) : from_(camera.at) {
  constexpr double kRadian = std::numbers::pi / 180;
  const double sp = std::sin(camera.pitch * kRadian);
  const double cp = std::cos(camera.pitch * kRadian);
  const double sy = std::sin(camera.yaw * kRadian);
  const double cy = std::cos(camera.yaw * kRadian);
  const double sr = std::sin(camera.roll * kRadian);
  const double cr = std::cos(camera.roll * kRadian);
  forward_ = {cp * cy, cp * sy, sp};
  right_ = {sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
  up_ = {-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
  wide_ = 1 / std::tan(std::clamp(camera.field, 5.0, 170.0) * kRadian / 2);
  high_ = wide_ * width_to_height;
}

Projected Projection::operator()(const game::Point& at) const {
  const game::Point way{at.x - from_.x, at.y - from_.y, at.z - from_.z};
  const double depth = dot(way, forward_);
  const double share = 1 / std::max(std::abs(depth), 1.0);
  return {static_cast<float>(dot(way, right_) * share * wide_), static_cast<float>(-dot(way, up_) * share * high_), depth};
}

}  // namespace sos::radar
