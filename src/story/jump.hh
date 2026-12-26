#pragma once
#include "game/state.hh"

// Where the hub may put the player. Pure logic without Windows and the engine.
namespace sos::story {

// The game does not hold the player in a scene of its own right now.
[[nodiscard]] bool can_jump(const game::State& state);
// The same, and this object is a place for the player: neither Miyuki nor a trap, and not in another part of the level: the
// circle has to throw the player into a trial and let the player out itself.
[[nodiscard]] bool can_jump_to(const game::State& state, const game::Object& object);

}  // namespace sos::story
