#include "radar/route.hh"

#include <cmath>

namespace sos::radar {

double length_of(const Route& route) {
  double length = 0;
  for (std::size_t i = 1; i < route.points.size(); ++i) {
    const game::Point& a = route.points[i - 1];
    const game::Point& b = route.points[i];
    length += std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
  }
  return length;
}

}  // namespace sos::radar
