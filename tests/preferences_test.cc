#include "app/preferences_file.hh"

#include <filesystem>
#include <fstream>

#include "check.hh"

namespace {

namespace fs = std::filesystem;
using sos::ui::Preferences;

fs::path file() { return fs::temp_directory_path() / "soshub_preferences_test.txt"; }

void settings_survive_a_restart() {
  Preferences saved;
  saved.language = sos::i18n::Language::kSwissGerman;
  saved.menu_key = 0x70;
  saved.scale = 1.25F;
  saved.target = sos::story::Ending::kLiberation;
  saved.routes = false;
  saved.radar = {.on = false, .round = true, .turns = true, .ways = false, .size = 420, .zoom = 1.5F, .opacity = 0.5F, .corner = sos::ui::Corner::kBottomLeft};
  saved.cheats = {.immortal = true, .endless_ammo = true, .peaceful = true, .speed = 2.5F};
  saved.sight = {.ghost = false, .items = false, .trail = false, .range = 90};
  using sos::game::Material;
  saved.sight.ghost_coats = {.hidden = {.material = Material::kNeon, .own_color = false, .color = 0x12AB34, .strength = 0.25F}, .visible = {.material = Material::kVelvet}};
  saved.sight.item_coats.hidden = {.material = Material::kSmoke, .color = 0x0000FF};
  saved.filter[static_cast<std::size_t>(sos::game::Thing::kLocker)] = false;
  saved.sight.worn[static_cast<std::size_t>(sos::game::Thing::kMedkit)] = false;
  saved.sight.worn[static_cast<std::size_t>(sos::game::Thing::kLocker)] = true;
  CHECK(sos::app::save_preferences(file(), saved));
  CHECK(sos::app::load_preferences(file()) == saved);
}

void broken_lines_change_nothing() {
  std::ofstream(file()) << "scale=nan\nspeed=99\nmark_range=1\nlanguage=xx\ntarget=none\nmenu_key=\nimmortal=2\nshow.thing.locker=x\nno sense\n=\n";
  Preferences expected;
  expected.cheats.speed = sos::game::kMaxSpeed;
  expected.sight.range = sos::game::kMinRange;
  CHECK(sos::app::load_preferences(file()) == expected);
}

void the_old_glow_becomes_a_coat() {
  std::ofstream(file()) << "glow_ghost=1\nglow_items=0\ncoat.items.visible=glass,chosen,zz,9\ncoat.ghost.visible=nothing\n";
  const auto sight = sos::app::load_preferences(file()).sight;
  using sos::game::Material;
  CHECK(sight.ghost_coats.hidden.material == Material::kSolid && sight.ghost_coats.visible.material == Material::kNone);
  CHECK(sight.item_coats.hidden.material == Material::kNone && sight.item_coats.visible.material == Material::kGlass);
  CHECK(!sight.item_coats.visible.own_color && sight.item_coats.visible.color == sos::game::Coat{}.color && sight.item_coats.visible.strength == 1);
}

void a_missing_file_gives_the_defaults() {
  fs::remove(file());
  CHECK(sos::app::load_preferences(file(), {.language = sos::i18n::Language::kUkrainian}).language == sos::i18n::Language::kUkrainian);
}

}  // namespace

void test_preferences() {
  settings_survive_a_restart();
  broken_lines_change_nothing();
  the_old_glow_becomes_a_coat();
  a_missing_file_gives_the_defaults();
}
