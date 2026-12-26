#pragma once
#include <string_view>

namespace sos::platform {

// Every call of `target` goes to `detour` from now on; `original` calls what was there. Overlay::start turns the hooks
// on and Overlay::stop takes all of them off.
[[nodiscard]] bool hook_code(std::string_view name, void* target, void* detour, void** original);

template <typename Function>
[[nodiscard]] bool hook(std::string_view name, void* target, Function detour, Function& original) {
  return hook_code(name, target, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(&original));
}

// Changes one cell of a table of virtual functions, which is not writable. Returns false and changes nothing if the cell
// does not hold `expected`.
[[nodiscard]] bool swap_pointer(void** cell, void* expected, void* replacement);

}  // namespace sos::platform
