#include "engine/silence.hh"

#include <algorithm>
#include <cstring>

#include "engine/layout.hh"
#include "platform/process_memory.hh"

namespace sos::engine {
namespace {

constexpr std::array<std::uint8_t, 3> kEmptyFunction{0x04, 0x0B, 0x53};  // return, nothing, end of script

void write(Address address, const std::array<std::uint8_t, 3>& bytes) {
  std::memcpy(reinterpret_cast<void*>(address), bytes.data(), bytes.size());
}

}  // namespace

int Silence::keep(Address type, const std::vector<std::string_view>& functions) {
  if (type == 0) return 0;
  if (type_.object == type && is_alive(type_)) return static_cast<int>(patched_.size());
  undo();
  type_ = handle_of(type);
  for (const std::string_view name : functions) {
    const Address function = find_function(type, name);
    if (function == 0) continue;
    const auto script = platform::read_or<ArrayView>(function + layout::kFunctionScript, {});
    if (script.data == 0 || script.count < static_cast<std::int32_t>(kStub)) continue;
    const auto original = platform::read_or<std::array<std::uint8_t, kStub>>(script.data, kEmptyFunction);
    if (original == kEmptyFunction) continue;
    write(script.data, kEmptyFunction);
    patched_.push_back({handle_of(function), script.data, original});
  }
  return static_cast<int>(patched_.size());
}

void Silence::undo() {
  for (const Patched& patched : patched_) {
    if (!is_alive(patched.function)) continue;
    // The class may have been loaded anew at the same place: only our own stub is replaced.
    const auto script = platform::read_or<ArrayView>(patched.function.object + layout::kFunctionScript, {});
    const auto now = platform::read_or<std::array<std::uint8_t, kStub>>(patched.script, {});
    if (script.data == patched.script && now == kEmptyFunction) write(patched.script, patched.original);
  }
  patched_.clear();
  type_ = {};
}

}  // namespace sos::engine
