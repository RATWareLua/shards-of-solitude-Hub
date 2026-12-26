#include "radar/ways.hh"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sos::radar {
namespace {

using game::Point;

constexpr double kBody = 90;  // the place of a person is so much over the floor

Point between(const Point& a, const Point& b, double share) { return {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share, a.z + (b.z - a.z) * share}; }
double distance(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// Equal steps from the goal to the player. Two routes to one goal have the same points as long as they go the same way.
std::vector<Point> stepped(const std::vector<Point>& route) {
  constexpr std::size_t kMost = 4000;
  std::vector<Point> result;
  if (route.empty()) return result;
  result.push_back(route.back());
  double left = Way::kStep;  // to the next point
  for (std::size_t i = route.size() - 1; i > 0; --i) {
    const Point& from = route[i];
    const Point& to = route[i - 1];
    const double length = distance(from, to);
    double done = 0;
    while (length - done >= left && result.size() < kMost) {
      done += left;
      result.push_back(between(from, to, done / length));
      left = Way::kStep;
    }
    left -= length - done;
  }
  return result;
}

struct Foot {
  double index = 0;
  double away = std::numeric_limits<double>::max();
};

// The place on the line that is the nearest one to the player, not far from the last one: the way may come close to itself.
Foot foot_on(const Way& way, const Point& player, double last) {
  constexpr double kWindow = 60;  // points
  const Point feet{player.x, player.y, player.z - kBody};
  const auto first = static_cast<std::size_t>(std::max(last - kWindow, 0.0));
  const auto end = std::min(static_cast<std::size_t>(last + kWindow) + 2, way.points.size());
  Foot best;
  for (std::size_t i = first; i + 1 < end; ++i) {
    const Point& a = way.points[i];
    const Point& b = way.points[i + 1];
    const double whole = (b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y);
    const double share = whole == 0 ? 0 : std::clamp(((feet.x - a.x) * (b.x - a.x) + (feet.y - a.y) * (b.y - a.y)) / whole, 0.0, 1.0);
    const Point near = between(a, b, share);
    // A jump and a step of the stairs are not a departure from the way.
    const double away = std::hypot(near.x - feet.x, near.y - feet.y, 0.5 * (near.z - feet.z));
    if (away < best.away) best = {static_cast<double>(i) + share, away};
  }
  return best;
}

// How many points from the goal on are the same.
std::size_t common(const std::vector<Point>& a, const std::vector<Point>& b) {
  constexpr double kApart = 14;
  constexpr double kStorey = 90;
  std::size_t count = 0;
  while (count < a.size() && count < b.size() && std::hypot(a[count].x - b[count].x, a[count].y - b[count].y) < kApart && std::abs(a[count].z - b[count].z) < kStorey) ++count;
  return count;
}

}  // namespace

float Way::seen_at(double index) const {
  constexpr double kNothing = 120;  // units before the player
  constexpr double kFull = 360;
  constexpr double kParting = 4;    // points on which it comes out from under the other line
  if (index > along || index > shared || index < static_cast<double>(begins)) return 0;
  const double share = std::clamp(((along - index) * kStep - kNothing) / (kFull - kNothing), 0.0, 1.0);
  const auto ahead = static_cast<float>(share * share * (3 - 2 * share));
  const auto apart = shared > along ? 1.0F : static_cast<float>(std::min((shared - index) / kParting, 1.0));
  return strength * ahead * apart * (index > static_cast<double>(branch) ? fresh : 1.0F);
}

float Way::open_at(double index) const {
  if (open.empty()) return 1;
  const double at = std::clamp(index / static_cast<double>(kLookEvery), 0.0, static_cast<double>(open.size() - 1));
  const auto first = static_cast<std::size_t>(at);
  const auto share = static_cast<float>(at - static_cast<double>(first));
  return open[first] + (open[std::min(first + 1, open.size() - 1)] - open[first]) * share;
}

void Ways::watch(const Projection& project, const Point& eyes, const Look& look, float time) {
  constexpr int kLooks = 12;           // per frame
  constexpr std::size_t kSteps = 600;  // places that need no look are passed over
  constexpr double kFarthest = 4500;
  constexpr double kOver = 12;         // the floor
  constexpr double kClose = 0.97;      // what is hit right at the point is the floor itself
  constexpr float kChange = 5;         // per second
  for (Way& way : ways_) way.open.resize(way.points.size() / Way::kLookEvery + 1, 1.0F);
  int looks = 0;
  for (std::size_t step = 0; step < kSteps && looks < kLooks && !ways_.empty(); ++step) {
    if (next_way_ >= ways_.size()) next_way_ = 0;
    Way& way = ways_[next_way_];
    const std::size_t index = next_look_ * Way::kLookEvery;
    if (index >= way.points.size()) {
      next_look_ = 0;
      ++next_way_;
      continue;
    }
    ++next_look_;
    const Point& floor = way.points[index];
    const Point at{floor.x, floor.y, floor.z + kOver};
    if (way.seen_at(static_cast<double>(index)) <= 0 || distance(eyes, at) > kFarthest || !project(at).on_screen()) continue;
    ++looks;
    const auto stop = look(eyes, at);
    way.hidden.resize(way.open.size(), false);
    way.hidden[next_look_ - 1] = stop && *stop < kClose;
  }
  for (Way& way : ways_) {
    way.hidden.resize(way.open.size(), false);
    for (std::size_t i = 0; i < way.open.size(); ++i) way.open[i] = std::clamp(way.open[i] + (way.hidden[i] ? -time : time) * kChange, 0.0F, 1.0F);
  }
}

// The way takes other points. What it had and has no more goes away softly by itself.
void Ways::lead(Way& way, std::vector<Point> points) {
  constexpr std::size_t kWorth = 3;
  const std::size_t same = common(way.points, points);
  const std::size_t start = same == 0 ? 0 : same - 1;
  Way old = way;
  way.points = std::move(points);
  way.along = static_cast<double>(way.points.size() - 1);
  if (way.points.size() > same + kWorth || old.points.size() > same + kWorth) {
    way.branch = way.fresh < 1 ? std::min(way.branch, start) : start;
    way.fresh = 0;
    old.begins = std::max(old.begins, start);
    old.leaving = true;
    if (old.along > static_cast<double>(start + kWorth)) ways_.push_back(std::move(old));  // `way` is not used after this
  }
}

// Ways to several goals begin together: there only the first of them is drawn, the others come out where they part.
void Ways::share() {
  constexpr double kSame = 26;
  constexpr int kApart = 3;  // points in a row
  constexpr std::size_t kReach = 3;
  for (std::size_t i = 0; i < ways_.size(); ++i) {
    Way& way = ways_[i];
    way.shared = std::numeric_limits<double>::max();
    if (way.leaving) continue;
    for (std::size_t k = 0; k < i; ++k) {
      const Way& other = ways_[k];
      if (other.leaving || other.strength < 1) continue;
      auto mine = static_cast<std::size_t>(way.along);
      auto its = static_cast<std::size_t>(other.along);
      std::size_t parting = mine;
      for (int apart = 0; mine > 0 && apart < kApart; --mine) {
        double least = std::numeric_limits<double>::max();
        const std::size_t from = its;
        for (std::size_t back = 0; back <= std::min(kReach, from); ++back) {
          if (const double away = distance(way.points[mine], other.points[from - back]); away < least) {
            least = away;
            its = from - back;
          }
        }
        apart = least < kSame ? 0 : apart + 1;
        if (apart == 0) parting = mine;
      }
      if (parting + kApart < static_cast<std::size_t>(way.along)) way.shared = std::min(way.shared, static_cast<double>(parting));
    }
  }
}

void Ways::advance(std::span<const Route> found, const Point& player, float time) {
  constexpr double kOff = 150;       // from the line: the player goes another way
  constexpr double kGoalMoved = 60;
  constexpr double kShorter = 250;   // a shortcut has opened
  constexpr float kChange = 4;       // per second
  constexpr double kGlide = 8;
  const double glide = 1 - std::exp(-kGlide * static_cast<double>(time));
  for (Way& way : ways_) {
    way.strength = std::clamp(way.strength - (way.leaving ? time * kChange : 0), 0.0F, 1.0F);
    way.fresh = std::min(way.fresh + time * kChange, 1.0F);
  }
  for (Way& way : ways_) {
    if (!way.leaving && std::ranges::find(found, way.object, &Route::object) == found.end()) way.leaving = true;
  }
  for (const Route& route : found) {
    std::vector<Point> points = stepped(route.points);
    if (points.size() < 2) continue;
    const auto held = std::ranges::find_if(ways_, [&](const Way& way) { return way.object == route.object && !way.leaving; });
    if (held == ways_.end()) {
      const auto last = static_cast<double>(points.size() - 1);
      ways_.push_back({.object = route.object, .points = std::move(points), .complete = route.complete, .strength = std::min(time * kChange, 1.0F), .along = last});
      continue;
    }
    held->strength = std::min(held->strength + time * kChange, 1.0F);
    held->complete = route.complete;
    const Foot foot = foot_on(*held, player, held->along);
    const bool left = foot.away > kOff;
    const bool moved = distance(points.front(), held->points.front()) > kGoalMoved;
    const bool shorter = static_cast<double>(points.size()) * Way::kStep + kShorter < foot.index * Way::kStep;
    if (left || moved || shorter) {
      lead(*held, std::move(points));
      continue;
    }
    held->along += (foot.index - held->along) * glide;
    // The real heights of the floor become known on the way.
    const std::size_t same = common(held->points, points);
    for (std::size_t i = 0; i < same; ++i) held->points[i].z += (points[i].z - held->points[i].z) * glide;
  }
  std::erase_if(ways_, [](const Way& way) { return way.strength <= 0; });
  share();
}

}  // namespace sos::radar
