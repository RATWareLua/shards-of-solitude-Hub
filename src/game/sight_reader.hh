#pragma once
#include "engine/object.hh"
#include "game/sight.hh"

namespace sos::game {

// Reads the camera, the player and Miyuki. Game thread only. Either of the two may be gone already.
[[nodiscard]] SightFrame read_sight(engine::Address world, engine::Handle player, engine::Handle ghost);

}  // namespace sos::game
