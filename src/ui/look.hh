#pragma once
#include <imgui.h>

#include <optional>
#include <string_view>

#include "game/state.hh"
#include "i18n/text.hh"
#include "story/endings.hh"

namespace sos::ui {

// The colours of the menu. They follow what Miyuki wears and how the factory is lit, which is different on every level.
struct Theme {
  ImU32 silk = 0;      // the sheet of the menu
  ImU32 silk_low = 0;  // its shade
  ImU32 lining = 0;    // piping, knots
  ImU32 trim = 0;      // thin borders, embroidery
  ImU32 text = 0;      // on silk
  ImU32 paper = 0;     // talismans
  ImU32 ink = 0;       // text on paper
  ImU32 seal = 0;      // stamps and brush writing on paper
  ImU32 light = 0;     // everything that glows; the colour of her eyes when they burn
  ImU32 cloth = 0;     // cards on the silk
};
[[nodiscard]] Theme theme_of(game::Level level);
[[nodiscard]] Theme mixed(const Theme& a, const Theme& b, float share);

enum class Mood { kAbsent, kCalm, kHunting, kFurious, kDemon, kSealed, kPeaceful };
[[nodiscard]] Mood mood_of(const game::State& state, bool peaceful);
[[nodiscard]] i18n::Text name_of(Mood mood);
[[nodiscard]] std::string_view character_of(Mood mood);
[[nodiscard]] std::string_view character_of(game::Level level);
// Two characters for a talisman: the ending the player goes for.
struct Writing {
  std::string_view first;
  std::string_view second;
};
[[nodiscard]] Writing writing_of(std::optional<story::Ending> ending);

// How the menu feels now. Every part of it changes slowly.
struct Look {
  Theme theme;
  game::Level level = game::Level::kOther;
  Mood mood = Mood::kAbsent;
  float anger = 0;   // 0: calm, 0.5: furious, 1: demon
  float love = 0;    // the peaceful mode
  float wound = 0;   // 0: the player is healthy, 1: almost dead
  float gaze = 0;    // she sees the player
  float fire = 0;    // her eyes burn
  ImU32 eyes = 0;    // the light of her eyes
};

class LookKeeper {
 public:
  void advance(const game::State& state, bool peaceful, float seconds);
  [[nodiscard]] const Look& look() const { return look_; }

 private:
  Look look_;
  Theme from_ = theme_of(game::Level::kOther);
  float change_ = 1;  // of the level, from 0 to 1
  bool fresh_ = true;
};

}  // namespace sos::ui
