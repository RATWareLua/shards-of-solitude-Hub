#include "platform/keyboard.hh"

#include <windows.h>

namespace sos::platform {

FlightKeys flight_keys() noexcept {
  DWORD process = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &process);
  if (process != GetCurrentProcessId()) return {};
  const auto held = [](int key) { return GetAsyncKeyState(key) < 0 ? 1 : 0; };
  return {held('W') - held('S'), held('D') - held('A'), held(VK_SPACE) - held(VK_LCONTROL), held(VK_LSHIFT) != 0};
}

}  // namespace sos::platform
