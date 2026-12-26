#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "game/state.hh"
#include "radar/path_grid.hh"
#include "radar/route.hh"
#include "util/background.hh"

namespace sos::radar {

// Knows the way to every goal at any moment. The game thread only asks and takes what is ready: the search itself goes on on
// another thread, and the ways to one goal are found once for the whole level.
class Navigator {
 public:
  struct Goal {
    std::uint64_t id = 0;
    game::Point at;
  };
  struct Query {
    std::shared_ptr<const PathGrid> grid;  // nullptr: the level is not read yet
    game::Point player;
    std::span<const Goal> goals;
    std::span<const game::Door> doors;
  };

  void clear();
  // true: the routes have changed.
  bool step(const Query& query, const Look& look);
  [[nodiscard]] const std::vector<Route>& routes() const { return routes_; }  // the shortest first

 private:
  // A goal and the cells from which one can reach it, the best first.
  struct Target {
    std::uint64_t id = 0;
    game::Point at;
    std::vector<int> cells;
  };
  struct Order {
    int start = PathGrid::kNone;
    std::vector<Target> targets;
    std::vector<game::Door> locked;
  };
  struct Field {
    int goal = PathGrid::kNone;
    PathField ways;
  };

  [[nodiscard]] const Target& target_for(const Goal& goal, const Look& look);
  void settle(const Look& look);
  [[nodiscard]] static bool same(const Order& a, const Order& b);
  // The other thread.
  void find(const Order& order);
  [[nodiscard]] const PathField* field_to(int goal, const Order& order);

  std::shared_ptr<const PathGrid> grid_;
  std::vector<Target> known_;
  Order last_;
  std::vector<Route> routes_;
  bool waiting_ = false;  // for the other thread
  bool again_ = false;    // the last order is not finished or the heights have changed

  // Belongs to the other thread while it is busy.
  std::vector<Field> fields_;
  std::vector<std::uint64_t> fields_locked_;  // the doors that were locked when they were made
  std::vector<float> heights_;                // of the real floor, by cell; not a number: nobody has looked yet
  std::vector<Route> made_;
  std::vector<int> unsettled_;  // cells of the ways without a real height, the nearest to the player first
  int new_fields_ = 0;
  bool unfinished_ = false;

  util::Background background_;
};

}  // namespace sos::radar
