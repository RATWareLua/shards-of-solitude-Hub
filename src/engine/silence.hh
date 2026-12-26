#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "engine/object.hh"

namespace sos::engine {

// Turns chosen Blueprint functions of a class into empty ones and back. A call of a silenced function returns at once,
// so what it would have started never happens.
class Silence {
 public:
  // Silences the functions that the class has; a repeated call with the same class changes nothing.
  // Returns how many functions are silent now.
  int keep(Address type, const std::vector<std::string_view>& functions);
  void undo();

 private:
  static constexpr std::size_t kStub = 3;
  struct Patched {
    Handle function;
    Address script = 0;
    std::array<std::uint8_t, kStub> original{};
  };

  Handle type_;
  std::vector<Patched> patched_;
};

}  // namespace sos::engine
