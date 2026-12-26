#pragma once

namespace sos::platform {

// Every direction is -1, 0 or 1.
struct FlightKeys {
  int forward = 0;  // W and S
  int right = 0;    // D and A
  int up = 0;       // Space and the left Ctrl
  bool fast = false;  // the left Shift
};
// Nothing is held while another window is in front.
[[nodiscard]] FlightKeys flight_keys() noexcept;

}  // namespace sos::platform
