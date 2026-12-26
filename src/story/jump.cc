#include "story/jump.hh"

#include "story/plan.hh"

namespace sos::story {

bool can_jump(const game::State& state) { return state.player.present && !state.player.dead && !state.player.held; }

bool can_jump_to(const game::State& state, const game::Object& object) {
  // The heart hangs in the air and flies on when it is hit: there is no place beside it.
  const bool is_of_use = object.thing != game::Thing::kHeart && game::info_of(object.thing).group != game::Group::kDanger;
  return can_jump(state) && is_of_use && !object.spent && trial_at(state, object.at) == trial_of(state);
}

}  // namespace sos::story
