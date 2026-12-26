#pragma once
#include <cstdint>
#include <span>

namespace sos::ui {

// Sofia Sans Condensed for text, Amatic SC for headings, Yuji Boku for the characters on the talismans. The first two have
// Ukrainian letters and umlauts.
[[nodiscard]] std::span<const std::uint32_t> body_font();
[[nodiscard]] std::span<const std::uint32_t> heading_font();
[[nodiscard]] std::span<const std::uint32_t> brush_font();

}  // namespace sos::ui
