#include <algorithm>
#include <array>
#include <thread>

#include "check.hh"
#include "util/png.hh"
#include "util/spsc_queue.hh"
#include "util/triple_buffer.hh"

using namespace sos::util;

namespace {

void a_png_is_whole() {
  constexpr std::array<std::uint8_t, 4> kPixel{1, 2, 3, 4};
  const auto file = encode_png(kPixel, 1, 1);
  // Made once by hand and checked with another program.
  CHECK(file.size() == 8 + 25 + 12 + 16 + 12);
  CHECK(encode_png(kPixel, 2, 1).empty() && encode_png({}, 0, 0).empty());
}

}  // namespace

void test_util() {
  a_png_is_whole();
  SpscQueue<int, 4> small;
  for (int i = 0; i < 4; ++i) CHECK(small.push(i));
  CHECK(!small.push(4));
  CHECK(small.pop() == 0);
  CHECK(small.push(4));

  constexpr int kCount = 200'000;
  SpscQueue<int, 64> queue;
  std::thread producer([&queue] {
    for (int i = 0; i < kCount;) i += queue.push(i) ? 1 : 0;
  });
  bool ordered = true;
  for (int expected = 0; expected < kCount;) {
    if (const auto item = queue.pop()) ordered &= *item == expected++;
  }
  producer.join();
  CHECK(ordered);

  struct Pair { int a = 0; int b = 0; };
  TripleBuffer<Pair> buffer;
  std::thread writer([&buffer] {
    for (int i = 1; i <= kCount; ++i) buffer.publish({i, i});
  });
  bool whole = true;
  int last = 0;
  while (last < kCount) {  // bound: the writer is sure to publish kCount
    const Pair& pair = buffer.latest();
    whole &= pair.a == pair.b && pair.a >= last;
    last = pair.a;
  }
  writer.join();
  CHECK(whole);
}
