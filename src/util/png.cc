#include "util/png.hh"

#include <algorithm>
#include <array>
#include <string_view>

namespace sos::util {
namespace {

using Bytes = std::vector<std::uint8_t>;

void add_number(Bytes& out, std::uint32_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}

std::uint32_t check_sum(std::span<const std::uint8_t> bytes) {  // CRC-32
  constexpr std::array<std::uint32_t, 256> kTable = [] {
    constexpr std::uint32_t kPolynomial = 0xEDB88320U;
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t byte = 0; byte < table.size(); ++byte) {
      std::uint32_t sum = byte;
      for (int bit = 0; bit < 8; ++bit) sum = (sum >> 1) ^ ((sum & 1U) != 0 ? kPolynomial : 0U);
      table[byte] = sum;
    }
    return table;
  }();
  std::uint32_t sum = 0xFFFFFFFFU;
  for (const std::uint8_t byte : bytes) sum = (sum >> 8) ^ kTable[(sum ^ byte) & 0xFFU];
  return ~sum;
}

void add_chunk(Bytes& out, std::string_view name, const Bytes& data) {
  add_number(out, static_cast<std::uint32_t>(data.size()));
  const std::size_t start = out.size();
  out.insert(out.end(), name.begin(), name.end());
  out.insert(out.end(), data.begin(), data.end());
  add_number(out, check_sum(std::span(out).subspan(start)));
}

// The zlib format with blocks that are stored as they are.
Bytes stored(const Bytes& data) {
  constexpr std::size_t kMostInBlock = 65535;
  Bytes out{0x78, 0x01};
  for (std::size_t at = 0; at < data.size(); at += kMostInBlock) {
    const auto size = static_cast<std::uint32_t>(std::min(kMostInBlock, data.size() - at));
    const std::uint32_t inverse = ~size;
    out.push_back(at + size == data.size() ? 1 : 0);
    for (const std::uint32_t half : {size, size >> 8, inverse, inverse >> 8}) out.push_back(static_cast<std::uint8_t>(half));
    out.insert(out.end(), data.begin() + static_cast<std::ptrdiff_t>(at), data.begin() + static_cast<std::ptrdiff_t>(at + size));
  }
  constexpr std::uint32_t kPrime = 65521;  // Adler-32
  std::uint32_t a = 1;
  std::uint32_t b = 0;
  for (const std::uint8_t byte : data) {
    a = (a + byte) % kPrime;
    b = (b + a) % kPrime;
  }
  add_number(out, b << 16 | a);
  return out;
}

}  // namespace

Bytes encode_png(std::span<const std::uint8_t> pixels, std::uint32_t width, std::uint32_t height) {
  const std::size_t row = std::size_t{width} * 4;
  if (row == 0 || height == 0 || pixels.size() != row * height) return {};
  Bytes out{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  Bytes header;
  add_number(header, width);
  add_number(header, height);
  constexpr std::array<std::uint8_t, 5> kRgba8{8, 6, 0, 0, 0};
  header.insert(header.end(), kRgba8.begin(), kRgba8.end());
  Bytes lines;
  lines.reserve((row + 1) * height);
  for (std::size_t y = 0; y < height; ++y) {
    lines.push_back(0);  // no filter
    const auto line = pixels.subspan(y * row, row);
    lines.insert(lines.end(), line.begin(), line.end());
  }
  add_chunk(out, "IHDR", header);
  add_chunk(out, "IDAT", stored(lines));
  add_chunk(out, "IEND", {});
  return out;
}

}  // namespace sos::util
