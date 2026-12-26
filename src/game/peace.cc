#include "game/peace.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <string_view>
#include <vector>

#include "engine/call.hh"
#include "engine/record.hh"
#include "engine/world.hh"
#include "platform/log.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Call;
using engine::Record;

// Everything in her Blueprint that starts anger, an attack or a death scene.
const std::vector<std::string_view>& hostile_events() {
  static const std::vector<std::string_view> events{
      "TurnToMadMode", "TurnToDemonMode", "DemonOneShotMode", "DemonHardMode", "+++MadnessInNormalMode", "ChangeMaterialToDemon",
      "KillPlayerScripted", "LockerPickUpLethal", "PickUpFromLocker_NotLethal", "HuntPlayerFromTrap", "DashManually",
      "PlayAttackAnimation", "StartDamage", "DamageLoop", "ThrowProjectile", "MTK_ApplyDamage", "MTK_GrantNewAbility",
      "PlayChaseMusic", "AskToDropCurrentKey", "OfferLastChance", "BadChoice",
      "LowHpKillAnimation01", "LowHpKillAnimation02", "LowHpKillAnimation03", "LowHpKillAnimation04", "LowHpKillAnimation05",
      "LowHpKillAnimation06",
      "OneShotDemonAnimation01", "OneShotDemonAnimation02", "OneShotDemonAnimation03", "OneShotDemonAnimation04",
      "OneShotDemonAnimation05", "OneShotDemonAnimation06",
      "LilithTryToTeleport", "Lilith_TeleportInChase", "Lilith_TeleportIfSeeingAfterDamage", "Lilith_TeleportInFrontScripted",
      "LilithOneShotAnimation01", "LilithOneShotAnimation02", "LilithOneShotAnimation03", "LilithOneShotAnimation04",
      "LilithOneShotAnimation05"};
  return events;
}

// What else around her has to keep still: one function of each class.
struct Trouble {
  std::string_view type;
  std::string_view function;
};
constexpr std::string_view kPullsSwitch = "BndEvt__BP_GeneratorLight_GhostInteractionCollision_K2Node_ComponentBoundEvent_2_ComponentBeginOverlapSignature__DelegateSignature";
constexpr std::array<Trouble, 6> kTroubles{{
    // Marks in her animations of running and searching: they shout at the player whatever her mood is.
    {"AN_VL_ChasingPlayerMad_C", "Received_Notify"},
    {"AN_VL_SearchingPlayerMad_C", "Received_Notify"},
    {"AN_VL_TurnToMad_C", "Received_Notify"},
    // It is not she who does this but the places she walks through.
    {"BP_GeneratorLight_C", kPullsSwitch},
    {"BP_GeneratorElectricity_C", kPullsSwitch},
    {"BP_MiyukiSetTrapTrigger_C", "BndEvt__BP_LockerHide_InteractCollision_K2Node_ComponentBoundEvent_0_ComponentBeginOverlapSignature__DelegateSignature"},
}};

double distance(const engine::Vector& a, const engine::Vector& b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// The zone around her hands that starts an attack on touch. The game turns it on again after every trap and stun.
void set_attack_zone(const Record& ghost, bool on) {
  constexpr std::uint8_t kOff = 0;
  constexpr std::uint8_t kQueryAndPhysics = 3;  // as her own script sets it
  Call(ghost.object("MTK_AttackBox"), "SetCollisionEnabled").with("NewType", on ? kQueryAndPhysics : kOff).run();
}

bool plays_scene(const Record& ghost) {
  Call animation(ghost.object("Mesh"), "GetAnimInstance");
  if (!animation.run()) return false;
  Call playing(animation.result<Address>(), "IsAnyMontagePlaying");
  return playing.run() && playing.result<bool>();
}

Address model_of(const Record& ghost) { return Record(ghost.object("Mesh")).object("SkinnedAsset"); }

Address brain_of(const Record& ghost) { return Record(ghost.object("Controller")).object("BrainComponent"); }

}  // namespace

void Peace::keep(Address world, Address ghost, Address player) {
  if (world == 0 || ghost == 0 || player == 0) return;
  // Scenes of the game move her themselves: the ritual, the last fight.
  const Record data(ghost);
  if (data.boolean("TrappedInRitual?")) return;
  if (ghost_.object != ghost || !engine::is_alive(ghost_)) {
    // A scene that has started must end by itself: cut in the middle, it would leave the player without control.
    if (data.boolean("OfferingLastChance") || data.boolean("KillingPlayer?")) return;
    begin(ghost);
  }
  calm(ghost);
  let_walk(ghost);
  follow(ghost, player);
}

void Peace::keep_clones(const std::vector<Address>& clones) {
  std::erase_if(clones_, [](const engine::Handle& clone) { return !engine::is_alive(clone); });
  for (const Address clone : clones) {
    const Record data(clone);
    set_attack_zone(data, false);
    if (std::ranges::find(clones_, clone, &engine::Handle::object) != clones_.end()) continue;
    const Address brain = brain_of(data);
    if (brain == 0 || !Call(brain, "StopLogic").with_text("Reason", "peace").run()) continue;  // it has only just appeared
    clones_.push_back(engine::handle_of(clone));
  }
}

void Peace::begin(Address ghost) {
  const Record data(ghost);
  ghost_ = engine::handle_of(ghost);
  before_ = {data.boolean("NormalMode"),         data.boolean("MadMode"),
             data.boolean("DemonMode"),          data.boolean("OneShotDemonMode"),
             data.boolean("OneShotAndDemonMode"), data.boolean("CanTransformInDemonMode?"),
             data.boolean("ShouldCountMaddness?"), data.boolean("AbleToAttack?"),
             data.boolean("ShouldChangeSkin?")};
  model_ = model_of(data);
  if (before_.one_shot_and_demon) {
    // On these levels the game dresses her as the demon half a second after the start, and peace comes sooner.
    silence_.undo();  // the level before may have left the event off
    Call(ghost, "ChangeMaterialToDemon").run();
  }
  data.set_boolean("ShouldChangeSkin?", false);  // else her way to become friendly gives her pale eyes
  const int silent = silence_.keep(engine::class_of(ghost), hostile_events());
  int still = 0;
  for (std::size_t i = 0; i < kTroubles.size(); ++i) still += around_[i].keep(engine::find_class(kTroubles[i].type), {kTroubles[i].function});
  Call(data.object("VoiceAudio"), "Stop").run();  // the line she is in the middle of
  Call(ghost, "StopChaseMusic").run();
  Call(ghost, "TurnNormalWithoutAnimations").run();  // her own way to become friendly: no knife, a calm step
  const bool stopped = Call(brain_of(data), "StopLogic").with_text("Reason", "peace").run();
  platform::log(std::format("peace: {} events of her and {} around her are off, the behaviour tree is {}", silent, still, stopped ? "stopped" : "NOT stopped"));
}

void Peace::calm(Address ghost) const {
  const Record data(ghost);
  data.set_boolean("NormalMode", true);
  for (const std::string_view flag : {"MadMode", "DemonMode", "OneShotDemonMode", "OneShotAndDemonMode", "AbleToAttack?",
                                      "CanTransformInDemonMode?", "ShouldCountMaddness?", "CanApplyDamage?", "IsAttacking",
                                      "KillingPlayer?", "ShouldChangeSkin?"}) {
    data.set_boolean(flag, false);
  }
  data.set_real("MadFloat", 0);
  set_attack_zone(data, false);
}

// A shot turns her movement off, and in the game only her anger turns it on again. That is silent, so the hub does it
// when the animation of pain is over. A trap and the music box let her go by themselves.
void Peace::let_walk(Address ghost) {
  constexpr std::uint8_t kNone = 0;
  constexpr std::uint8_t kWalking = 1;
  constexpr auto kPause = std::chrono::milliseconds(500);
  const Record data(ghost);
  const Record movement(data.object("CharacterMovement"));
  const bool held = data.boolean("Can'tRecoverMovement?") || data.boolean("ListeningMusic?") || data.boolean("GotInTrap?");
  if (held || movement.byte("MovementMode") != kNone || plays_scene(data)) {
    still_since_.reset();
    return;
  }
  const auto now = std::chrono::steady_clock::now();
  if (!still_since_) still_since_ = now;
  if (now - *still_since_ < kPause) return;
  still_since_.reset();
  Call(movement.address(), "SetMovementMode").with("NewMovementMode", kWalking).run();
  platform::log("peace: she walks again");
}

// She stays within a couple of steps, walks when the player is near and runs when the player gets away.
void Peace::follow(Address ghost, Address player) {
  constexpr double kNear = 260;
  constexpr double kFar = 700;
  constexpr float kStopAt = 170;
  constexpr double kWalk = 190;
  constexpr double kRun = 520;
  constexpr auto kOrderPeriod = std::chrono::milliseconds(400);
  const Record data(ghost);
  const double gap = distance(engine::location_of(ghost), engine::location_of(player));
  const Record movement(data.object("CharacterMovement"));
  movement.set_real("MaxWalkSpeed", gap > kFar ? kRun : kWalk);
  const auto now = std::chrono::steady_clock::now();
  if (gap <= kNear || now - last_order_ < kOrderPeriod) return;
  last_order_ = now;
  Call(data.object("Controller"), "MoveToActor")
      .with("Goal", player)
      .with("AcceptanceRadius", kStopAt)
      .with("bStopOnOverlap", true)
      .with("bUsePathfinding", true)
      .with("bCanStrafe", false)
      .with("bAllowPartialPath", true)
      .run();
}

void Peace::undo() {
  silence_.undo();
  for (engine::Silence& silence : around_) silence.undo();
  for (const engine::Handle& clone : clones_) {
    if (!engine::is_alive(clone)) continue;
    const Record data(clone.object);
    set_attack_zone(data, true);
    Call(brain_of(data), "RestartLogic").run();
  }
  clones_.clear();
  if (engine::is_alive(ghost_)) {
    const Address ghost = ghost_.object;
    const Record data(ghost);
    data.set_boolean("NormalMode", before_.normal);
    data.set_boolean("MadMode", before_.mad);
    data.set_boolean("DemonMode", before_.demon);
    data.set_boolean("OneShotDemonMode", before_.one_shot);
    data.set_boolean("OneShotAndDemonMode", before_.one_shot_and_demon);
    data.set_boolean("CanTransformInDemonMode?", before_.may_turn_demon);
    data.set_boolean("ShouldCountMaddness?", before_.counts_madness);
    data.set_boolean("AbleToAttack?", before_.attacks);
    // Clothes from the wardrobe turn this off themselves, and it must stay so.
    data.set_boolean("ShouldChangeSkin?", before_.changes_looks && model_of(data) == model_);
    set_attack_zone(data, true);
    Call(brain_of(data), "RestartLogic").run();
    // Her speed and looks belong to the mood, and only her own events set them.
    if (before_.one_shot_and_demon) {
      Call(ghost, "DemonOneShotMode").run();
    } else if (before_.demon) {
      Call(ghost, "DemonHardMode").run();
    }
    if (before_.mad) Call(ghost, "TurnToMadMode").run();
    platform::log("peace: over");
  }
  ghost_ = {};
}

}  // namespace sos::game
