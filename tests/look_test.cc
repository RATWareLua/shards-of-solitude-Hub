#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string_view>
#include <vector>

#include "check.hh"
#include "ui/art.hh"
#include "ui/look.hh"

using namespace sos;
using namespace sos::ui;

namespace {

double light_of(ImU32 color) {
  const auto part = [&](unsigned shift) {
    const double value = static_cast<double>(color >> shift & 0xFFU) / 255;
    return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
  };
  return 0.2126 * part(IM_COL32_R_SHIFT) + 0.7152 * part(IM_COL32_G_SHIFT) + 0.0722 * part(IM_COL32_B_SHIFT);
}

// As the rules for readable pages count it: 1 is invisible, 21 is black on white.
double contrast(ImU32 a, ImU32 b) {
  const double one = light_of(a) + 0.05;
  const double two = light_of(b) + 0.05;
  return std::max(one, two) / std::min(one, two);
}

constexpr std::array kLevels{game::Level::kOther, game::Level::kMenu, game::Level::kPrologue, game::Level::kEasy, game::Level::kNormal,
                             game::Level::kHard, game::Level::kHell, game::Level::kUltraHell, game::Level::kSilent, game::Level::kFinalFight};

struct Feeling {
  Mood mood;
  bool peaceful;
  game::Ghost ghost;
};
constexpr std::array kFeelings{
    Feeling{Mood::kAbsent, false, {}},
    Feeling{Mood::kCalm, false, {.present = true, .friendly = true}},
    Feeling{Mood::kHunting, false, {.present = true}},
    Feeling{Mood::kFurious, false, {.present = true, .furious = true}},
    Feeling{Mood::kDemon, false, {.present = true, .furious = true, .demon = true}},
    Feeling{Mood::kSealed, true, {.present = true, .furious = true, .in_trap = true}},
    Feeling{Mood::kPeaceful, true, {.present = true, .furious = true}},
};

void everything_can_be_read_in_every_mood() {
  constexpr double kReadable = 4.5;
  constexpr int kFrames = 80;
  for (const game::Level level : kLevels) {
    for (const Feeling& feeling : kFeelings) {
      game::State state;
      state.level = level;
      state.ghost = feeling.ghost;
      LookKeeper keeper;
      game::State empty;
      empty.level = level;
      for (int i = 0; i < kFrames; ++i) keeper.advance(empty, false, 0.05F);  // the level itself changes behind a loading screen
      for (int i = 0; i < kFrames; ++i) {  // also on the way from one mood to the other
        keeper.advance(state, feeling.peaceful, 0.05F);
        const Theme& theme = keeper.look().theme;
        const bool readable = contrast(theme.text, theme.silk) >= kReadable && contrast(theme.ink, theme.paper) >= kReadable;
        CHECK(readable);
        if (!readable) {
          std::printf("  level %d mood %d: %.1f %.1f\n", static_cast<int>(level), static_cast<int>(feeling.mood), contrast(theme.text, theme.silk),
                      contrast(theme.ink, theme.paper));
          break;
        }
      }
      const bool last_fight = level == game::Level::kFinalFight && feeling.mood == Mood::kPeaceful;  // no peace there
      CHECK(keeper.look().mood == (last_fight ? Mood::kFurious : feeling.mood));
      CHECK(contrast(keeper.look().theme.seal, keeper.look().theme.paper) >= 2.5);
    }
  }
}

void the_menu_changes_slowly() {
  game::State state;
  state.level = game::Level::kNormal;
  LookKeeper keeper;
  for (int i = 0; i < 100; ++i) keeper.advance(state, false, 0.05F);
  const ImU32 before = keeper.look().theme.silk;
  CHECK(before == theme_of(game::Level::kNormal).silk);
  state.level = game::Level::kSilent;
  state.ghost = {.present = true, .furious = true, .demon = true};
  state.player = {.present = true, .health = 10, .max_health = 100};
  keeper.advance(state, false, 0.01F);
  CHECK(contrast(before, keeper.look().theme.silk) < 1.05);
  CHECK(keeper.look().anger < 0.1F && keeper.look().wound < 0.1F);
  for (int i = 0; i < 100; ++i) keeper.advance(state, false, 0.05F);
  CHECK(keeper.look().anger > 0.95F && keeper.look().wound > 0.75F);
}

void her_eyes_are_known_by_their_material() {
  CHECK(game::eyes_of("MI_Eye_02") == game::Eyes::kCyan && game::eyes_of("MI_Eye_08") == game::Eyes::kEmber);
  CHECK(game::eyes_of("MI_Eye_03") == game::Eyes::kPale && game::eyes_of("") == game::Eyes::kPale);
}

void the_light_follows_her_eyes() {
  const auto light_with = [](game::Eyes eyes, bool demon) {
    game::State state;
    state.level = game::Level::kSilent;
    state.ghost = {.present = true, .demon = demon, .eyes = eyes};
    LookKeeper keeper;
    for (int i = 0; i < 100; ++i) keeper.advance(state, false, 0.05F);
    return keeper.look().theme.light;
  };
  const auto red = [](ImU32 color) { return color & 0xFFU; };
  const auto blue = [](ImU32 color) { return color >> 16U & 0xFFU; };
  // In the dark a demon has cyan eyes, anywhere else red ones.
  CHECK(blue(light_with(game::Eyes::kCyan, true)) > 200 && red(light_with(game::Eyes::kCyan, true)) < 90);
  CHECK(red(light_with(game::Eyes::kCrimson, true)) > 200 && blue(light_with(game::Eyes::kCrimson, true)) < 90);
}

// The peaceful mode does not paint over the colours of the level.
void peace_keeps_the_colours_of_the_level() {
  for (const game::Level level : kLevels) {
    game::State state;
    state.level = level;
    state.ghost = {.present = true, .friendly = true};
    LookKeeper keeper;
    for (int i = 0; i < 100; ++i) keeper.advance(state, true, 0.05F);
    const Theme own = theme_of(level);
    const Theme& now = keeper.look().theme;
    CHECK(keeper.look().mood == (level == game::Level::kFinalFight ? Mood::kCalm : Mood::kPeaceful));
    CHECK(now.silk == own.silk && now.lining == own.lining && now.trim == own.trim && now.paper == own.paper && now.light == own.light);
  }
}

// No level has the purple menu nobody asked for: green the weakest, and blue not far behind red.
void no_level_is_purple() {
  for (const game::Level level : kLevels) {
    const Theme own = theme_of(level);
    for (const ImU32 color : {own.silk, own.silk_low, own.lining, own.paper, own.cloth, own.light}) {
      const int red = static_cast<int>(color & 0xFFU);
      const int green = static_cast<int>(color >> 8U & 0xFFU);
      const int blue = static_cast<int>(color >> 16U & 0xFFU);
      CHECK(!(red > green + 24 && blue > green + 24 && blue * 2 > red));
    }
  }
}

void every_ending_has_its_writing() {
  for (const story::EndingInfo& one : story::endings()) {
    CHECK(writing_of(one.ending).first != writing_of({}).first);
    for (const story::EndingInfo& other : story::endings()) {
      CHECK(one.ending == other.ending || writing_of(one.ending).first != writing_of(other.ending).first || writing_of(one.ending).second != writing_of(other.ending).second);
    }
  }
}

void pictures_are_unpacked() {
  const art::Packed packed = art::packed();
  std::vector<std::uint8_t> block(packed.bytes);
  std::memcpy(block.data(), packed.data.data(), packed.bytes);
  const std::size_t bytes = packed.unpacked();
  CHECK(art::unpack(block, bytes).size() == bytes);
  for (const art::Region& region : art::kRegions) {
    const bool grey = &region < &art::region_of(art::Picture::kPortraitForm);
    CHECK(region.width > 0 && region.height > 0 && region.x >= 0 && region.x + region.width <= packed.width);
    CHECK(region.y >= (grey ? 0 : packed.grey) && region.y + region.height <= packed.grey + (grey ? 0 : packed.colour + packed.stills));
  }
  // Damaged data ends in an empty answer, not in a crash.
  CHECK(art::unpack({}, bytes).empty());
  CHECK(art::unpack(std::span(block).first(block.size() / 2), bytes).empty());
  CHECK(art::unpack(block, bytes - 1).empty());
  // "abcd" six times and "xyz12", with every byte changed to every other value.
  constexpr std::array<std::uint8_t, 14> kSmall{0x4F, 'a', 'b', 'c', 'd', 0x04, 0x00, 0x01, 0x50, 'x', 'y', 'z', '1', '2'};
  constexpr std::string_view kText = "abcdabcdabcdabcdabcdabcdxyz12";
  const std::vector<std::uint8_t> small = art::unpack(kSmall, kText.size());
  CHECK(std::ranges::equal(small, kText, [](std::uint8_t a, char b) { return a == static_cast<std::uint8_t>(b); }));
  for (std::size_t at = 0; at < kSmall.size(); ++at) {
    for (int value = 0; value < 256; ++value) {
      auto broken = kSmall;
      broken[at] = static_cast<std::uint8_t>(value);
      const std::size_t got = art::unpack(broken, kText.size()).size();
      CHECK(got == 0 || got == kText.size());
    }
  }
  constexpr std::array<std::uint8_t, 7> kFarBack{0x10, 'a', 0x05, 0x00, 0x10, 'b', 0};  // copies from before the start
  CHECK(art::unpack(kFarBack, 6).empty());
}

}  // namespace

void test_look() {
  everything_can_be_read_in_every_mood();
  the_menu_changes_slowly();
  her_eyes_are_known_by_their_material();
  the_light_follows_her_eyes();
  peace_keeps_the_colours_of_the_level();
  no_level_is_purple();
  every_ending_has_its_writing();
  pictures_are_unpacked();
}
