#pragma once
#include <optional>

#include "game/sight.hh"
#include "radar/projection.hh"

namespace sos::radar {

// A part of the screen: from -1 to 1 in both directions, as in Projected.
struct ScreenBox {
  float left = 0;
  float top = 0;
  float right = 0;
  float bottom = 0;
};

// Around everything of Miyuki that is in front of the camera, wherever it looks. Empty: nothing of her is there.
[[nodiscard]] std::optional<ScreenBox> box_around(const game::SightFrame& frame, const Projection& project);

}  // namespace sos::radar
