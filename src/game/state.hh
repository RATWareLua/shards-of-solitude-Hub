#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game/eyes.hh"
#include "game/things.hh"
#include "i18n/problem.hh"

// What the hub knows about the game. Plain data: the game thread fills it, the interface only reads it.
namespace sos::game {

struct Point {
  double x = 0;
  double y = 0;
  double z = 0;
};

enum class Level { kOther, kMenu, kPrologue, kEasy, kNormal, kHard, kHell, kUltraHell, kSilent, kFinalFight };

struct LevelInfo {
  Level level;
  std::string_view map;  // name of the map in the game
  i18n::Text name;
  bool playable;  // a run with items and a ghost
};
inline constexpr std::array<LevelInfo, 9> kLevelList{{
    {Level::kMenu, "MainMenu", "level.menu", false},
    {Level::kPrologue, "Prologue", "level.prologue", false},
    {Level::kEasy, "Factory_Easy", "level.easy", true},
    {Level::kNormal, "Factory_Normal", "level.normal", true},
    {Level::kHard, "Factory_HardCorrect", "level.hard", true},
    {Level::kHell, "Factory_Hell", "level.hell", true},
    {Level::kUltraHell, "Factory_UltraHell", "level.ultra_hell", true},
    {Level::kSilent, "Factory_Silent", "level.silent", true},
    {Level::kFinalFight, "Factory_FinalFight", "level.final_fight", true},
}};
// nullptr: a cutscene or an unknown map.
[[nodiscard]] constexpr const LevelInfo* find_level(Level level) {
  for (const LevelInfo& info : kLevelList) {
    if (info.level == level) return &info;
  }
  return nullptr;
}
[[nodiscard]] constexpr const LevelInfo* find_level(std::string_view map) {
  for (const LevelInfo& info : kLevelList) {
    if (info.map == map) return &info;
  }
  return nullptr;
}

struct Object {
  std::uint64_t id = 0;  // the same while the object exists
  Thing thing = Thing::kGhost;
  Point at;
  bool spent = false;  // already used: an opened door, a sprung trap, a solved picture
  int detail = 0;      // the key a locked door needs: 1 or 2; the right picture and the right way out of a trial: 1
  int canvas = 0;      // what is painted on a picture: 1 to 5, 0: unknown
};
// The wrong pictures of the puzzle and the wrong doors of the second trial look like the right ones.
[[nodiscard]] constexpr bool is_decoy(const Object& object) {
  return (object.thing == Thing::kPicture || object.thing == Thing::kSecondTrialExit) && object.detail != 1;
}

// What keeps a door shut.
enum class Lock : std::uint8_t {
  kNone,
  kKey,     // a key or a code opens it
  kBroken,  // nothing opens it
};

struct Door {
  Point hinge;
  Point sill;  // the leaf ends here when the door is closed
  Point edge;  // and here it ends now
  Lock lock = Lock::kNone;
  std::uint64_t id = 0;  // of the same door among the objects
};

// Something lies behind a door that is still locked.
struct Barrier {
  std::uint64_t object = 0;
  std::uint64_t door = 0;
  friend bool operator==(const Barrier&, const Barrier&) = default;
};

struct Player {
  bool present = false;
  Point at;
  double yaw = 0;  // degrees, 0 looks along X
  double health = 0;
  double max_health = 0;
  double stamina = 0;
  double max_stamina = 0;
  int rounds = 0;
  int max_rounds = 0;
  int slabs = 0;  // offerings collected
  bool dead = false;
  bool held = false;  // the game plays a scene with the player: caught, embraced, an ending
  bool hidden = false;
  bool exit_key = false;
  bool crowbar = false;
  bool key_a = false;
  bool key_b = false;
  bool pistol = false;
  bool candle = false;
  bool medkit = false;
  bool trap_part = false;
  bool drink = false;
  bool diary = false;
  bool phone = false;       // its lamp is the light of the player
  bool flashlight = false;  // on the pistol
  bool staying = false;  // chose to stay with Miyuki
  // What achievements look at.
  bool used_trap = false;
  bool fell_into_trap = false;
  bool used_music_box = false;
  bool failed_picture = false;
};

enum class SpiritName { kUnknown, kIzanami, kRemi };
enum class SpiritDate { kUnknown, kApril8, kJune23, kDecember13 };

struct Ritual {
  bool present = false;
  SpiritName name = SpiritName::kUnknown;
  SpiritDate date = SpiritDate::kUnknown;
  bool awake = false;            // the letter with the name was read, the circle answers now
  bool name_solved = false;
  bool date_solved = false;
  std::array<bool, 3> carried{};  // the offerings the player has picked up; the circle takes all three at once
  bool ghost_near = false;       // the circle does not start while she is close
  bool started = false;          // the offerings lie in the circle, and it waits for her to step in
  bool trapped = false;
  bool banishes = false;         // this difficulty ends right in the circle
  bool questions_done = false;
  bool last_item = false;        // the thing from behind the pictures is taken
  bool can_offer = false;        // it can be offered now

  [[nodiscard]] int carried_count() const {
    int count = 0;
    for (const bool have : carried) count += have ? 1 : 0;
    return count;
  }
  [[nodiscard]] bool answered() const { return name_solved && date_solved; }
  [[nodiscard]] bool offerings_placed() const { return started || trapped; }
};

struct Exit {
  bool present = false;
  int planks = 0;     // still nailed over the door
  bool hard = false;  // the endings of the hard difficulties
  bool safe = false;  // she is locked in the circle
};

struct Padlock {
  bool present = false;
  int code = 0;
  bool open = false;
};

struct Ghost {
  bool present = false;
  Point at;
  bool friendly = false;
  bool furious = false;
  bool demon = false;
  bool sees_player = false;
  bool attacks = false;
  bool in_trap = false;
  bool calmed = false;  // the circle of calm holds her for a minute
  bool cloned = false;  // a copy of her walks around too: it hits, melts away, and she comes to its place
  Eyes eyes = Eyes::kPale;
};

struct Heart {
  bool present = false;
  double health = 0;
  int jumps = 0;  // how many of its five places it has already left
};

struct State {
  Level level = Level::kOther;
  std::string map;  // name of the map
  Player player;
  Ritual ritual;
  Exit exit;
  Padlock padlock;
  Ghost ghost;
  Heart heart;
  std::vector<Object> objects;
  std::vector<Door> doors;

  // Is it still there and still of use?
  [[nodiscard]] bool offers(std::uint64_t id) const {
    const Object* object = find(id);
    return object != nullptr && !object->spent;
  }
  [[nodiscard]] const Object* find(std::uint64_t id) const {
    for (const Object& object : objects) {
      if (object.id == id) return &object;
    }
    return nullptr;
  }
};

}  // namespace sos::game
