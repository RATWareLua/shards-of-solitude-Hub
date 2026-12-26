#include "game/state_reader.hh"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <unordered_map>

#include "engine/layout.hh"
#include "engine/record.hh"
#include "engine/world.hh"
#include "platform/process_memory.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Record;

constexpr auto kScanPeriod = std::chrono::milliseconds(500);

Point location(Address actor) {
  const engine::Vector at = engine::location_of(actor);
  return {at.x, at.y, at.z};
}

// Something that is still there but has nothing more to give.
bool is_spent(Thing thing, const Record& object) {
  switch (thing) {
    case Thing::kLockedDoor: return object.boolean("DoorOpen?");
    case Thing::kPadlock: return object.boolean("IsPadlockUnlocked?");
    case Thing::kPicture: return object.boolean("Pressed?");
    case Thing::kPictureChest: return object.boolean("GotItem?");
    case Thing::kTrapForPlayer:
    case Thing::kGhostTrap: return object.boolean("TrapDeactivated?");
    case Thing::kMusicBox: return object.boolean("MusicUsed?");
    case Thing::kTrapForGhost: return object.boolean("TrapActive?");
    case Thing::kGenerator: return object.boolean("GeneratorOn?");
    // The game never takes a letter away. Its script opens it once and remembers that.
    case Thing::kNameLetter:
    case Thing::kDateLetter:
    case Thing::kPictureLetter:
    case Thing::kNote: return object.script_boolean("Temp_bool_Has_Been_Initd_Variable_1");
    default: return false;
  }
}

int detail_of(Thing thing, const Record& object) {
  if (thing == Thing::kLockedDoor) return key_of(object.address());
  if (thing == Thing::kPicture) return object.boolean("ThisPictureIsCorrect?") ? 1 : 0;
  // Both ways out of the first trial are good, and only one of the three in the second.
  if (thing == Thing::kFirstTrialExit) return 1;
  if (thing == Thing::kSecondTrialExit) return object.boolean("Correct?") ? 1 : 0;
  return 0;
}

// Every picture of the puzzle has a canvas of its own.
int canvas_of(Thing thing, const Record& object) {
  constexpr std::array<std::string_view, 5> kCanvases{"SM_PaintingsE_02", "SM_PaintingsA_02", "SM_PaintingsB_04", "SM_PaintingsB_05", "SM_PaintingsC_04"};
  if (thing != Thing::kPicture) return 0;
  const std::string mesh = engine::object_name(Record(object.object("SM_Painting")).object("StaticMesh"));
  const auto found = std::ranges::find(kCanvases, mesh);
  return found == kCanvases.end() ? 0 : static_cast<int>(found - kCanvases.begin()) + 1;
}

bool is_hidden(Address component) { return component == 0 || Record(component).boolean("bHiddenInGame"); }

// The game destroys what the player takes, but the object itself lives until the next cleaning of its memory.
bool is_missing(Thing thing, const Record& object) {
  if (object.boolean("bActorIsBeingDestroyed")) return true;
  if (thing == Thing::kLockedDoor && key_of(object.address()) == 0) return true;  // a door like any other
  // The pieces lie under every door with a glass. The game shows them when Miyuki breaks it, and from then on they hurt.
  if (thing == Thing::kBrokenGlass) return is_hidden(object.object("Glass_01"));
  // Miyuki may be unseen for a while, and the heart and the ways out of the trials never have a shape.
  const bool may_hide = thing == Thing::kGhost || thing == Thing::kClone || thing == Thing::kHeart ||
                        thing == Thing::kFirstTrialExit || thing == Thing::kSecondTrialExit;
  return !may_hide && object.boolean("bHidden");
}

// The name of the material in one slot of her model; empty: the slot has the material of the model itself.
std::string material_of(const Record& mesh, int slot) {
  constexpr int kCopies = 3;  // the game makes copies to let her fade in and out
  Address material = mesh.element("OverrideMaterials", slot);
  for (int i = 0; i < kCopies && material != 0 && engine::class_name(material) == "MaterialInstanceDynamic"; ++i) {
    material = Record(material).object("Parent");
  }
  return material == 0 ? std::string() : engine::object_name(material);
}

// The costumes of the wardrobe have their eyes in another slot than her usual model.
Eyes eyes_on(const Record& ghost) {
  constexpr int kSlots = 16;
  const Record mesh(ghost.object("Mesh"));
  for (int slot = 0; slot < kSlots; ++slot) {
    const std::string material = material_of(mesh, slot);
    if (material.starts_with("MI_Eye_")) return eyes_of(material);
  }
  return Eyes::kRed;  // the model itself has red ones
}

// Three planks have a flag of their own. The last one goes together with the ban on opening the door.
int planks_on(const Record& door) {
  if (door.boolean("CanOpen?")) return 0;
  int planks = 1;
  for (const std::string_view name : {"01Wood?", "02Wood?", "03Wood?"}) planks += door.boolean(name) ? 1 : 0;
  return planks;
}

// What the objects tell about one another.
void settle(State& state) {
  // Some levels mark the music box as used from the start, to take an achievement away. The boxes themselves do not lie.
  state.player.used_music_box = std::ranges::any_of(state.objects, [](const Object& object) { return object.thing == Thing::kMusicBox && object.spent; });
  const bool found = std::ranges::any_of(state.objects, [](const Object& object) { return object.thing == Thing::kPicture && object.detail == 1 && object.spent; });
  for (Object& object : state.objects) {
    if (found && (object.thing == Thing::kPicture || object.thing == Thing::kPictureLetter)) object.spent = true;
    if (state.padlock.open && object.thing == Thing::kCode) object.spent = true;
    if (state.ghost.calmed && object.thing == Thing::kCalmCircle) object.spent = true;
  }
}

}  // namespace

const State& StateReader::read() {
  const Address world = engine::current_world();
  const auto name = platform::read_or<engine::Name>(world + engine::layout::kObjectName, {});
  if (world != world_ || !(name == world_name_)) {
    world_ = world;
    world_name_ = name;
    change_level();
  }
  if (world_ == 0) return state_;
  if (std::chrono::steady_clock::now() - last_scan_ >= kScanPeriod) scan();
  read_player();
  read_story();
  read_ghost();
  read_objects();
  doors_.read(state_.doors);
  return state_;
}

void StateReader::change_level() {
  engine::forget_classes();
  state_ = {};
  actors_.clear();
  doors_.clear();
  player_ = 0;
  last_scan_ = {};
  state_.map = engine::object_name(world_);
  if (const LevelInfo* info = find_level(state_.map)) state_.level = info->level;
}

// The level has over ten thousand actors, almost all of them static meshes: the class decides at once.
void StateReader::scan() {
  last_scan_ = std::chrono::steady_clock::now();
  actors_.clear();
  doors_.clear();
  struct Kind {
    std::optional<Thing> thing;
    std::string name;
  };
  std::unordered_map<Address, Kind> known;
  for (const Address actor : engine::actors_of(engine::persistent_level(world_))) {
    const Address type = engine::class_of(actor);
    auto found = known.find(type);
    if (found == known.end()) {
      const std::string name = engine::object_name(type);
      found = known.emplace(type, Kind{thing_of(name), name}).first;
    }
    if (found->second.thing) actors_.push_back({engine::handle_of(actor), *found->second.thing});
    doors_.add(actor, found->second.name);
  }
}

Address StateReader::find(Thing thing) const {
  const auto found = std::ranges::find(actors_, thing, &Actor::thing);
  return found != actors_.end() && engine::is_alive(found->handle) ? found->handle.object : 0;
}

std::vector<Address> StateReader::clones() const {
  std::vector<Address> result;
  for (const Actor& actor : actors_) {
    if (actor.thing == Thing::kClone && engine::is_alive(actor.handle)) result.push_back(actor.handle.object);
  }
  return result;
}

void StateReader::read_player() {
  Player& player = state_.player;
  player = {};
  player_ = engine::player_character(world_);
  if (player_ == 0 || engine::class_name(player_) != "BP_FirstPersonCharacter_C") {
    player_ = 0;
    return;
  }
  const Record data(player_);
  player.present = true;
  player.at = location(player_);
  player.yaw = engine::yaw_of(player_);
  player.health = data.real("Health");
  player.max_health = data.real("Max Health");
  player.stamina = data.real("Stamina") + data.integer("Stamina");
  player.max_stamina = data.real("Max Stamina") + data.integer("Max Stamina");
  player.rounds = data.integer("CurrentMag");
  player.max_rounds = data.integer("MaxAmmoInCurrentMag");
  player.slabs = data.integer("SlabsCount");
  const auto flag = [&](std::string_view name) { return data.boolean(name); };
  player.dead = flag("IsDead?");
  player.held = flag("CantDoAnything?");
  player.hidden = flag("InLocker?");
  player.exit_key = flag("HaveExitKey?");
  player.crowbar = flag("HaveCrowbar?");
  player.key_a = flag("Have1AKey?");
  player.key_b = flag("Have2AKey?");
  player.pistol = flag("HaveStunPistol?");
  player.candle = flag("HaveCandle?");
  player.medkit = flag("HaveMedkit?");
  player.trap_part = flag("HaveItemForTrap?");
  player.drink = flag("HaveEnergyDrink?");
  player.diary = flag("HaveDiary?");
  player.phone = flag("HaveFlashlight?");
  player.flashlight = flag("FlashlightOnPistol?");
  player.staying = flag("StayWithMiyukiNormalEndActive");
  player.used_trap = flag("UsedTrap");
  player.fell_into_trap = flag("FellToTheTrap");
  player.failed_picture = flag("FailedToPicturePuzzle");
}

void StateReader::read_story() {
  state_.ritual = {};
  if (const Record circle(find(Thing::kCircle)); circle.valid()) {
    Ritual& ritual = state_.ritual;
    ritual.present = true;
    ritual.name = circle.boolean("Izanami") ? SpiritName::kIzanami
                  : circle.boolean("Remi")  ? SpiritName::kRemi
                                            : SpiritName::kUnknown;
    ritual.date = circle.boolean("April 8")       ? SpiritDate::kApril8
                  : circle.boolean("June 23")     ? SpiritDate::kJune23
                  : circle.boolean("December 13") ? SpiritDate::kDecember13
                                                  : SpiritDate::kUnknown;
    ritual.awake = circle.boolean("CanActivate?");
    ritual.name_solved = circle.boolean("FirstSolved?");
    ritual.date_solved = circle.boolean("SecondSolved?");
    ritual.carried = {circle.boolean("OneItemHave?"), circle.boolean("SecondItemHave?"), circle.boolean("ThirdItemHave?")};
    ritual.ghost_near = circle.boolean("GhostAround?");
    ritual.started = circle.boolean("CanTrapGhost?");
    ritual.trapped = circle.boolean("Trapped?");
    ritual.banishes = circle.boolean("NormalEnding?");
    ritual.questions_done = circle.boolean("AllQuestions?");
    ritual.last_item = circle.boolean("CanOfferLastItem?");
    ritual.can_offer = ritual.last_item && circle.boolean("ShouldAsk?");
  }
  state_.exit = {};
  if (const Record door(find(Thing::kExit)); door.valid()) {
    state_.exit = {true, planks_on(door), door.boolean("HardDifficl?"), door.boolean("CanEscapeSafely?")};
  }
  state_.padlock = {};
  if (const Record padlock(find(Thing::kPadlock)); padlock.valid()) {
    state_.padlock = {true, padlock.integer("PadlockCode"), padlock.boolean("IsPadlockUnlocked?")};
  }
  state_.heart = {};
  if (const Record heart(find(Thing::kHeart)); heart.valid()) {
    int jumps = 0;
    for (const std::string_view name : {"FirstTP?", "SecondTP?", "ThirdTP?", "4TP?", "5TP?"}) jumps += heart.boolean(name) ? 1 : 0;
    state_.heart = {true, heart.real("Health"), jumps};
  }
}

void StateReader::read_ghost() {
  state_.ghost = {};
  const Record ghost(find(Thing::kGhost));
  if (!ghost.valid()) return;
  // In the last fight this flag is on from the beginning and only keeps the usual scripts away from her.
  const bool sealed = state_.level != Level::kFinalFight && ghost.boolean("TrappedInRitual?");
  state_.ghost = {.present = true,
                  .at = location(ghost.address()),
                  .friendly = ghost.boolean("NormalMode"),
                  .furious = ghost.boolean("MadMode"),
                  .demon = ghost.boolean("DemonMode") || ghost.boolean("OneShotDemonMode"),  // the second one kills with a touch
                  .sees_player = ghost.boolean("SeeingPlayer"),
                  .attacks = ghost.boolean("AbleToAttack?") || ghost.boolean("OneShotDemonMode"),
                  .in_trap = ghost.boolean("GotInTrap?") || sealed,
                  .calmed = ghost.boolean("Calmed?"),
                  .cloned = find(Thing::kClone) != 0,
                  .eyes = eyes_on(ghost)};
}

void StateReader::read_objects() {
  state_.objects.clear();
  for (const Actor& actor : actors_) {
    if (!engine::is_alive(actor.handle)) continue;
    const Address address = actor.handle.object;
    const Record record(address);
    if (is_missing(actor.thing, record)) continue;
    state_.objects.push_back({.id = address,
                              .thing = actor.thing,
                              .at = location(address),
                              .spent = is_spent(actor.thing, record),
                              .detail = detail_of(actor.thing, record),
                              .canvas = canvas_of(actor.thing, record)});
  }
  settle(state_);
}

}  // namespace sos::game
