#pragma once
#include <algorithm>
#include <ranges>

namespace sos::util {

// std::ranges::contains of C++23.
template <std::ranges::input_range Range, typename T>
[[nodiscard]] constexpr bool contains(const Range& range, const T& value) {
  return std::ranges::find(range, value) != std::ranges::end(range);
}

}  // namespace sos::util
