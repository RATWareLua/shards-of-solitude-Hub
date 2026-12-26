#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace sos::util {

// A PNG file in memory out of red, green, blue and alpha bytes. Not compressed: it goes straight to the engine.
[[nodiscard]] std::vector<std::uint8_t> encode_png(std::span<const std::uint8_t> pixels, std::uint32_t width, std::uint32_t height);

}  // namespace sos::util
