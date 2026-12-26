#pragma once
#include <optional>
#include <vector>

#include "engine/object.hh"
#include "radar/nav_mesh.hh"

namespace sos::game {

// Copies the navigation mesh of the level out of the engine. Game thread only. Empty: there is none, or this build of the
// game keeps it in another way.
[[nodiscard]] std::optional<radar::NavMesh> read_nav_mesh(engine::Address world);

}  // namespace sos::game
