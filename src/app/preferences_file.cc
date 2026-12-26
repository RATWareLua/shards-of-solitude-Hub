#include "app/preferences_file.hh"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace sos::app {
namespace {

namespace fs = std::filesystem;

template <class Settings>
struct Flag {
  std::string_view name;
  bool Settings::* field;
};
constexpr Flag<ui::Preferences> kMenu[] = {
    {"routes", &ui::Preferences::routes},
    {"goal_hud", &ui::Preferences::goal_hud},
};
constexpr Flag<ui::RadarSettings> kRadar[] = {
    {"mini_map", &ui::RadarSettings::on},
    {"radar_round", &ui::RadarSettings::round},
    {"radar_turns", &ui::RadarSettings::turns},
    {"radar_ways", &ui::RadarSettings::ways},
};
constexpr Flag<game::CheatSettings> kCheats[] = {
    {"immortal", &game::CheatSettings::immortal},
    {"endless_stamina", &game::CheatSettings::endless_stamina},
    {"endless_ammo", &game::CheatSettings::endless_ammo},
    {"noclip", &game::CheatSettings::noclip},
    {"peaceful", &game::CheatSettings::peaceful},
};
constexpr Flag<game::SightSettings> kSight[] = {
    {"mark_ghost", &game::SightSettings::ghost},
    {"mark_items", &game::SightSettings::items},
    {"mark_way", &game::SightSettings::trail},
};
constexpr std::string_view kShow = "show.";  // show.thing.locker=0: on the map
constexpr std::string_view kWear = "wear.";  // wear.thing.medkit=1: it has a coat
using PerThing = std::array<bool, game::kThings>;

// coat.ghost.hidden=neon,own,FF4A6E,0.60
struct CoatName {
  std::string_view name;
  game::Coats game::SightSettings::* coats;
  game::Coat game::Coats::* side;
};
constexpr CoatName kCoats[] = {
    {"coat.ghost.hidden", &game::SightSettings::ghost_coats, &game::Coats::hidden},
    {"coat.ghost.visible", &game::SightSettings::ghost_coats, &game::Coats::visible},
    {"coat.items.hidden", &game::SightSettings::item_coats, &game::Coats::hidden},
    {"coat.items.visible", &game::SightSettings::item_coats, &game::Coats::visible},
};

template <class Settings, std::size_t Count>
void read_flag(const Flag<Settings> (&flags)[Count], Settings& settings, std::string_view name, std::string_view value) {
  for (const Flag<Settings>& flag : flags) {
    if (flag.name == name && (value == "0" || value == "1")) settings.*flag.field = value == "1";
  }
}

template <class Settings, std::size_t Count>
void add_flags(std::string& text, const Flag<Settings> (&flags)[Count], const Settings& settings) {
  for (const Flag<Settings>& flag : flags) text += std::format("{}={}\n", flag.name, settings.*flag.field ? 1 : 0);
}

void read_per_thing(PerThing& flags, std::string_view prefix, std::string_view name, std::string_view value) {
  if (!name.starts_with(prefix) || (value != "0" && value != "1")) return;
  name.remove_prefix(prefix.size());
  for (std::size_t i = 0; i < flags.size(); ++i) {
    if (game::kThingList[i].name.key() == name) flags[i] = value == "1";
  }
}

void add_per_thing(std::string& text, std::string_view prefix, const PerThing& flags) {
  for (std::size_t i = 0; i < flags.size(); ++i) text += std::format("{}{}={}\n", prefix, game::kThingList[i].name.key(), flags[i] ? 1 : 0);
}

void read_number(float& number, std::string_view value, float lowest, float highest) {
  float read = 0;
  const auto result = std::from_chars(value.data(), value.data() + value.size(), read);
  if (result.ec == std::errc{} && !std::isnan(read)) number = std::clamp(read, lowest, highest);
}

// The part before the next comma; `rest` begins after it.
std::string_view next_part(std::string_view& rest) {
  const auto comma = rest.find(',');
  const std::string_view part = rest.substr(0, comma);
  rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
  return part;
}

void read_coat(game::SightSettings& sight, std::string_view name, std::string_view value) {
  for (const CoatName& entry : kCoats) {
    if (entry.name != name) continue;
    game::Coat& coat = sight.*entry.coats.*entry.side;
    const std::string_view id = next_part(value);
    for (const game::MaterialInfo& info : game::kMaterialList) {
      if (info.id == id) coat.material = info.material;
    }
    coat.own_color = next_part(value) != "chosen";
    const std::string_view hex = next_part(value);
    std::uint32_t color = 0;
    if (const auto result = std::from_chars(hex.data(), hex.data() + hex.size(), color, 16); result.ec == std::errc{}) coat.color = color & 0xFFFFFFU;
    read_number(coat.strength, value, 0.0F, 1.0F);
  }
  // The versions before had one glow that was seen everywhere.
  if (value != "1") return;
  if (name == "glow_ghost") sight.ghost_coats.hidden.material = game::Material::kSolid;
  if (name == "glow_items") sight.item_coats.hidden.material = game::Material::kSolid;
}

void apply(ui::Preferences& preferences, std::string_view name, std::string_view value) {
  read_flag(kMenu, preferences, name, value);
  read_flag(kRadar, preferences.radar, name, value);
  read_flag(kCheats, preferences.cheats, name, value);
  read_flag(kSight, preferences.sight, name, value);
  read_per_thing(preferences.filter, kShow, name, value);
  read_per_thing(preferences.sight.worn, kWear, name, value);
  read_coat(preferences.sight, name, value);
  if (const story::EndingInfo* ending = story::find_ending(value); name == "target" && ending != nullptr) preferences.target = ending->ending;
  if (name == "language") preferences.language = i18n::language_with(value).value_or(preferences.language);
  if (const ui::MenuKey* key = ui::find_menu_key(value); name == "menu_key" && key != nullptr) preferences.menu_key = key->code;
  if (name == "scale") read_number(preferences.scale, value, ui::kMinScale, ui::kMaxScale);
  if (name == "mark_range") read_number(preferences.sight.range, value, game::kMinRange, game::kMaxRange);
  using ui::RadarSettings;
  if (name == "radar_size") read_number(preferences.radar.size, value, RadarSettings::kMinSize, RadarSettings::kMaxSize);
  if (name == "radar_zoom") read_number(preferences.radar.zoom, value, RadarSettings::kMinZoom, RadarSettings::kMaxZoom);
  if (name == "radar_opacity") read_number(preferences.radar.opacity, value, RadarSettings::kMinOpacity, 1.0F);
  if (name == "radar_corner" && value.size() == 1 && value[0] >= '0' && value[0] <= '3') preferences.radar.corner = static_cast<ui::Corner>(value[0] - '0');
  if (name == "speed") read_number(preferences.cheats.speed, value, game::kMinSpeed, game::kMaxSpeed);
}

}  // namespace

ui::Preferences load_preferences(const fs::path& file, const ui::Preferences& defaults) {
  constexpr int kMaxLines = 256;
  ui::Preferences preferences = defaults;
  std::ifstream input(file);
  std::string line;
  for (int i = 0; i < kMaxLines && std::getline(input, line); ++i) {
    const std::string_view view(line);
    if (const auto split = view.find('='); split != std::string_view::npos) {
      apply(preferences, view.substr(0, split), view.substr(split + 1));
    }
  }
  return preferences;
}

// Goes through a temporary file: a failure halfway does not spoil the previous settings.
bool save_preferences(const fs::path& file, const ui::Preferences& preferences) {
  std::string text = std::format("language={}\nmenu_key={}\nscale={:.2f}\nspeed={:.2f}\nmark_range={:.0f}\n", i18n::code_of(preferences.language),
                                 ui::menu_key_name(preferences.menu_key), preferences.scale, preferences.cheats.speed, preferences.sight.range);
  if (preferences.target) text += std::format("target={}\n", story::info_of(*preferences.target).id);
  add_flags(text, kMenu, preferences);
  add_flags(text, kRadar, preferences.radar);
  const ui::RadarSettings& radar = preferences.radar;
  text += std::format("radar_size={:.0f}\nradar_zoom={:.2f}\nradar_opacity={:.2f}\nradar_corner={}\n", radar.size, radar.zoom, radar.opacity, static_cast<int>(radar.corner));
  add_flags(text, kCheats, preferences.cheats);
  add_flags(text, kSight, preferences.sight);
  for (const CoatName& entry : kCoats) {
    const game::Coat& coat = preferences.sight.*entry.coats.*entry.side;
    text += std::format("{}={},{},{:06X},{:.2f}\n", entry.name, game::info_of(coat.material).id, coat.own_color ? "own" : "chosen", coat.color, coat.strength);
  }
  add_per_thing(text, kShow, preferences.filter);
  add_per_thing(text, kWear, preferences.sight.worn);

  fs::path temporary = file;
  temporary += ".tmp";
  std::ofstream output(temporary, std::ios::trunc);
  output << text;
  output.close();
  if (!output) return false;
  std::error_code error;
  fs::rename(temporary, file, error);
  return !error;
}

}  // namespace sos::app
