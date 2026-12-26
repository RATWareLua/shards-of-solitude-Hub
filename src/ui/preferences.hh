#pragma once
#include <array>
#include <cstdint>
#include <optional>

#include "game/cheats.hh"
#include "game/sight.hh"
#include "game/things.hh"
#include "i18n/language.hh"
#include "story/endings.hh"
#include "ui/menu_key.hh"

namespace sos::ui {

inline constexpr float kMinScale = 0.8F;
inline constexpr float kMaxScale = 1.4F;

// Which kinds of objects the map shows.
using Filter = std::array<bool, game::kThings>;
[[nodiscard]] constexpr Filter default_filter() {
  Filter filter{};
  for (std::size_t i = 0; i < filter.size(); ++i) filter[i] = game::kThingList[i].shown;
  return filter;
}

enum class Corner : std::uint8_t { kTopLeft, kTopRight, kBottomLeft, kBottomRight };

// The small map while the menu is closed.
struct RadarSettings {
  static constexpr float kMinSize = 200;  // units of the interface
  static constexpr float kMaxSize = 460;
  static constexpr float kMinZoom = 0.5F;
  static constexpr float kMaxZoom = 2.5F;
  static constexpr float kMinOpacity = 0.3F;

  bool on = true;
  bool round = false;
  bool turns = false;  // where the player looks is up
  bool ways = true;
  float size = 300;
  float zoom = 1;
  float opacity = 0.9F;
  Corner corner = Corner::kTopRight;
  friend bool operator==(const RadarSettings&, const RadarSettings&) = default;
};

struct Preferences {
  i18n::Language language = i18n::Language::kEnglish;
  int menu_key = kInsertKey;
  float scale = 1;
  std::optional<story::Ending> target;
  bool routes = true;  // ways to the wanted objects on the map
  bool goal_hud = true;  // open tasks while the menu is closed
  RadarSettings radar;
  Filter filter = default_filter();
  game::CheatSettings cheats;
  game::SightSettings sight;

  friend bool operator==(const Preferences&, const Preferences&) = default;
};

}  // namespace sos::ui
