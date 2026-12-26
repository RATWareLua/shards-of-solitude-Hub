#pragma once
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/projection.hh"
#include "radar/route.hh"

namespace sos::radar {

// A route as it is drawn: the points lie on the floor at equal steps, the first one is the goal.
struct Way {
  static constexpr double kStep = 25;            // units between two points
  static constexpr std::size_t kLookEvery = 4;  // points

  std::uint64_t object = 0;
  std::vector<game::Point> points;
  bool complete = false;
  float strength = 0;      // from 0 to 1, it comes and goes softly
  double along = 0;        // where the player is on it: an index among the points
  std::size_t begins = 0;  // of the part that is drawn: the rest belongs to the way that has taken its place
  std::size_t branch = std::numeric_limits<std::size_t>::max();  // from here to the player it is new
  float fresh = 1;                                               // how far the new part has come
  double shared = std::numeric_limits<double>::max();  // from here to the player it lies on another line, which is drawn there
  bool leaving = false;
  // Of every kLookEvery-th point: does something stand between it and the eyes, and how much of that is shown already.
  std::vector<bool> hidden;
  std::vector<float> open;  // from 0, hidden, to 1

  // How much of it is seen at a place, from 0 to 1. Around the player there is nothing: the way fades in a little ahead.
  [[nodiscard]] float seen_at(double index) const;
  [[nodiscard]] float open_at(double index) const;
};

// Holds the lines still. The player walks along a line and it stays where it is, in the middle of the passages; only who
// really leaves it gets another one, and only the part that has changed comes and goes.
class Ways {
 public:
  void advance(std::span<const Route> found, const game::Point& player, float time);
  // Finds out which parts of the lines are behind walls: a few looks per frame, one part after the other.
  void watch(const Projection& project, const game::Point& eyes, const Look& look, float time);
  [[nodiscard]] const std::vector<Way>& all() const { return ways_; }
  void clear() { ways_.clear(); }

 private:
  void lead(Way& way, std::vector<game::Point> points);
  void share();

  std::vector<Way> ways_;
  // The next place to look at.
  std::size_t next_way_ = 0;
  std::size_t next_look_ = 0;
};

}  // namespace sos::radar
