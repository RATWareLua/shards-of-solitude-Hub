#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "i18n/text.hh"

namespace sos::game {

// Everything the hub shows on the map.
enum class Thing : std::uint8_t {
  kOfferingFirst, kOfferingSecond, kOfferingThird,
  kNameLetter, kDateLetter, kPictureLetter, kPicture, kPictureChest,
  kCircle, kExit, kExitKey, kCrowbar, kKeyA, kKeyB, kLockedDoor, kPadlock, kCode,
  kPistol, kBullets, kFlashlight, kPhone, kCandle, kMedkit, kHealth, kFakeHealth, kDrink, kTrapPart, kKnife, kDiary, kMusicBox,
  kGenerator, kLocker, kCalmCircle, kLaptop, kWardrobe, kNote,
  kTrapForPlayer, kTrapForGhost, kGhostTrap, kBrokenGlass,
  kGhost, kClone, kHeart,
  kFirstTrialExit, kSecondTrialExit,
};
inline constexpr std::size_t kThings = static_cast<std::size_t>(Thing::kSecondTrialExit) + 1;

enum class Group : std::uint8_t { kGoal, kSupply, kPlace, kDanger };
inline constexpr std::size_t kGroups = 4;

struct ThingInfo {
  Thing thing;
  std::string_view class_name;  // of the game
  i18n::Text name;
  Group group;
  bool shown;  // on the map until the player changes the filter
  std::uint32_t tint;  // its own colour everywhere in the hub: red, green, blue
};

inline constexpr std::array<ThingInfo, kThings> kThingList{{
    {Thing::kOfferingFirst, "BP_ItemFirst_C", "thing.offering_first", Group::kGoal, true, 0xFFCB5A},
    {Thing::kOfferingSecond, "BP_ItemSecond_C", "thing.offering_second", Group::kGoal, true, 0xFF9E45},
    {Thing::kOfferingThird, "BP_ItemLast_C", "thing.offering_third", Group::kGoal, true, 0xFF7462},
    {Thing::kNameLetter, "BP_NameLetter_C", "thing.name_letter", Group::kGoal, true, 0xFFF0C4},
    {Thing::kDateLetter, "BP_DateLetter_C", "thing.date_letter", Group::kGoal, true, 0xC9BEFF},
    {Thing::kPictureLetter, "BP_PictureLetter_C", "thing.picture_letter", Group::kGoal, true, 0xFFC4DE},
    {Thing::kPicture, "BP_Picture_C", "thing.picture", Group::kGoal, true, 0x7CF29A},
    {Thing::kPictureChest, "BP_PictureItem_C", "thing.picture_chest", Group::kGoal, true, 0xD69A5E},
    {Thing::kCircle, "BP_Pentagram_C", "thing.circle", Group::kGoal, true, 0xE8F58C},
    {Thing::kExit, "BP_DoorExitKey_C", "thing.exit", Group::kGoal, true, 0x5CF0D2},
    {Thing::kExitKey, "BP_ExitKey_C", "thing.exit_key", Group::kGoal, true, 0xFFE23D},
    {Thing::kCrowbar, "BP_Crowbar_C", "thing.crowbar", Group::kGoal, true, 0xF0604E},
    {Thing::kKeyA, "BP_1AKey_C", "thing.key_a", Group::kGoal, true, 0x5FB4FF},
    {Thing::kKeyB, "BP_2AKey_C", "thing.key_b", Group::kGoal, true, 0xFF78C4},
    {Thing::kLockedDoor, "BP_DoorOpenKey_C", "thing.locked_door", Group::kGoal, true, 0xA88CFF},
    {Thing::kPadlock, "BP_PadlockWithDoor_C", "thing.padlock", Group::kGoal, true, 0xC4CEDC},
    {Thing::kCode, "BP_Code_C", "thing.code", Group::kGoal, true, 0x8CFF6E},
    {Thing::kPistol, "BP_StunPistol_C", "thing.pistol", Group::kSupply, true, 0xFFF27A},
    {Thing::kBullets, "BP_StunBulletPickUp_C", "thing.bullets", Group::kSupply, true, 0xE6B866},
    {Thing::kFlashlight, "BP_FlashLightOnPistol_C", "thing.flashlight", Group::kSupply, false, 0xFFF8D2},
    {Thing::kPhone, "BP_Phone_C", "thing.phone", Group::kSupply, false, 0x78D8FF},
    {Thing::kCandle, "BP_Candle_C", "thing.candle", Group::kSupply, true, 0xFFB05A},
    {Thing::kMedkit, "BP_MedkitPick_C", "thing.medkit", Group::kSupply, true, 0xFF5A68},
    {Thing::kHealth, "BP_HealthPickUp_C", "thing.health", Group::kSupply, true, 0x52E884},
    {Thing::kFakeHealth, "BP_HealthPickUpFake_C", "thing.fake_health", Group::kDanger, true, 0xB4D23C},
    {Thing::kDrink, "BP_EnergyDrink_C", "thing.drink", Group::kSupply, false, 0x46D8E8},
    {Thing::kTrapPart, "BP_ItemForTrap_C", "thing.trap_part", Group::kSupply, false, 0xC2A884},
    {Thing::kKnife, "BP_KnifeToCounter_C", "thing.knife", Group::kSupply, false, 0xCFDBE8},
    {Thing::kDiary, "BP_ItemToProtect_C", "thing.diary", Group::kSupply, true, 0xC088FF},
    {Thing::kMusicBox, "BP_MusicForGhost_C", "thing.music_box", Group::kSupply, true, 0xFFA0DC},
    {Thing::kGenerator, "BP_GeneratorElectricity_C", "thing.generator", Group::kPlace, true, 0xFFC83C},
    {Thing::kLocker, "BP_LockerHide_C", "thing.locker", Group::kPlace, true, 0x6E9CE0},
    {Thing::kCalmCircle, "BP_CalmRitual_C", "thing.calm_circle", Group::kPlace, true, 0x70ECEC},
    {Thing::kLaptop, "BP_CCTVLaptop_C", "thing.laptop", Group::kPlace, false, 0x96CCAC},
    {Thing::kWardrobe, "BP_SkinsWardrobe_C", "thing.wardrobe", Group::kPlace, false, 0xE896BE},
    {Thing::kNote, "BP_PuzzleGuilt_C", "thing.note", Group::kPlace, false, 0xE0D6BA},
    {Thing::kTrapForPlayer, "BP_TrapForPlayer_C", "thing.trap_for_player", Group::kDanger, true, 0xFF4A3A},
    {Thing::kTrapForGhost, "BP_TrapForGhost_C", "thing.trap_for_ghost", Group::kPlace, false, 0x9A78F0},
    {Thing::kGhostTrap, "BP_MiyukiTrap_C", "thing.ghost_trap", Group::kDanger, true, 0xFF3C86},
    {Thing::kBrokenGlass, "BP_DoorOpenGlass_C", "thing.broken_glass", Group::kDanger, true, 0xFF7A1A},
    {Thing::kGhost, "Monster_NBC_C", "thing.ghost", Group::kDanger, true, 0xFFE0E6},
    {Thing::kClone, "Monster_NBC_FakeClone_C", "thing.clone", Group::kDanger, true, 0xFF4AC4},
    {Thing::kHeart, "BP_GhostHeart_C", "thing.heart", Group::kGoal, true, 0xE82846},
    {Thing::kFirstTrialExit, "BP_ExitFrom1stChall_C", "thing.first_trial_exit", Group::kGoal, true, 0x9FF7FF},
    {Thing::kSecondTrialExit, "BP_ExitFrom2stChall_C", "thing.second_trial_exit", Group::kGoal, true, 0xB7FFD0},
}};

[[nodiscard]] constexpr const ThingInfo& info_of(Thing thing) { return kThingList[static_cast<std::size_t>(thing)]; }

// The same things under another name: in the last fight Miyuki has a class of her own, and some cartridges never run out.
struct OtherName {
  std::string_view class_name;
  Thing thing;
};
inline constexpr std::array<OtherName, 2> kOtherNames{{
    {"Monster_NBC_FinalBoss_C", Thing::kGhost},
    {"BP_StunBulletPickUpInfinite_C", Thing::kBullets},
}};

[[nodiscard]] constexpr std::optional<Thing> thing_of(std::string_view class_name) {
  for (const ThingInfo& info : kThingList) {
    if (info.class_name == class_name) return info.thing;
  }
  for (const OtherName& other : kOtherNames) {
    if (other.class_name == class_name) return other.thing;
  }
  return std::nullopt;
}

namespace detail {
consteval bool in_order() {
  for (std::size_t i = 0; i < kThings; ++i) {
    if (kThingList[i].thing != static_cast<Thing>(i)) return false;
  }
  return true;
}
}  // namespace detail
static_assert(detail::in_order(), "kThingList follows the order of Thing");

}  // namespace sos::game
