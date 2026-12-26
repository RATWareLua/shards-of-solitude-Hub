#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "game/state.hh"

// What the hub shows over the game itself: marks on the screen and bodies that are seen through walls.
namespace sos::game {

inline constexpr float kMinRange = 10;  // metres
inline constexpr float kMaxRange = 150;

// What a body is covered with.
enum class Material : std::uint8_t { kNone, kSolid, kGlass, kMetal, kVelvet, kNeon, kHologram, kSmoke, kMesh };
inline constexpr std::size_t kMaterials = 9;

struct MaterialInfo {
  Material material;
  std::string_view id;  // for the settings file
  i18n::Text name;
  bool patterned;  // it is drawn with a picture that moves
};
inline constexpr std::array<MaterialInfo, kMaterials> kMaterialList{{
    {Material::kNone, "none", "material.none", false},
    {Material::kSolid, "solid", "material.solid", false},
    {Material::kGlass, "glass", "material.glass", false},
    {Material::kMetal, "metal", "material.metal", false},
    {Material::kVelvet, "velvet", "material.velvet", false},
    {Material::kNeon, "neon", "material.neon", false},
    {Material::kHologram, "hologram", "material.hologram", true},
    {Material::kSmoke, "smoke", "material.smoke", true},
    {Material::kMesh, "mesh", "material.mesh", false},
}};
[[nodiscard]] constexpr const MaterialInfo& info_of(Material material) { return kMaterialList[static_cast<std::size_t>(material)]; }

struct Coat {
  Material material = Material::kNone;
  bool own_color = true;           // Miyuki: of her eyes; an item: the one it has on the map
  std::uint32_t color = 0xFF4A6E;  // red, green, blue
  float strength = 0.6F;           // 0 to 1
  friend bool operator==(const Coat&, const Coat&) = default;
};

// The part of a body behind walls and the part in the open are covered separately.
struct Coats {
  Coat hidden;
  Coat visible;

  [[nodiscard]] bool any() const { return hidden.material != Material::kNone || visible.material != Material::kNone; }
  friend bool operator==(const Coats&, const Coats&) = default;
};

// Items that can wear a coat. The others are not to be covered: the digits of the code would not be read any more, and doors
// only close the view.
[[nodiscard]] constexpr bool wears_coat(Thing thing) {
  switch (thing) {
    case Thing::kGhost:
    case Thing::kClone:
    case Thing::kCircle:
    case Thing::kExit:
    case Thing::kLockedDoor:
    case Thing::kPadlock:
    case Thing::kFirstTrialExit:
    case Thing::kSecondTrialExit:
    case Thing::kCode: return false;
    default: return true;
  }
}
using Wardrobe = std::array<bool, kThings>;
// What is taken or stepped on wears one from the beginning, machines and furniture do not.
[[nodiscard]] constexpr Wardrobe default_wardrobe() {
  Wardrobe worn{};
  for (std::size_t i = 0; i < kThings; ++i) worn[i] = wears_coat(kThingList[i].thing) && kThingList[i].group != Group::kPlace;
  return worn;
}

struct SightSettings {
  bool ghost = true;  // marks on the screen
  bool items = true;
  bool trail = true;  // the way to the goals on the floor
  Coats ghost_coats{};
  Coats item_coats{};
  Wardrobe worn = default_wardrobe();  // which items are covered, by Thing
  float range = 60;  // metres, how far items are marked

  [[nodiscard]] bool marks() const { return ghost || items || trail; }
  friend bool operator==(const SightSettings&, const SightSettings&) = default;
};

struct Camera {
  Point at;
  double pitch = 0;  // degrees
  double yaw = 0;
  double roll = 0;
  double field = 90;  // of view, from the left edge to the right one
};

// The body of Miyuki as joints with a thickness; the last one is the top of her hat.
enum class Bone : std::uint8_t {
  kPelvis, kChest, kNeck, kHead, kShoulderLeft, kElbowLeft, kHandLeft, kShoulderRight, kElbowRight, kHandRight,
  kHipLeft, kKneeLeft, kFootLeft, kHipRight, kKneeRight, kFootRight, kHat,
};
inline constexpr std::size_t kBones = static_cast<std::size_t>(Bone::kHat) + 1;
struct BoneInfo {
  std::string_view name;  // in the model of the game
  Bone parent;
  double radius;  // units
};
inline constexpr std::array<BoneInfo, kBones> kBoneList{{
    {"pelvis", Bone::kPelvis, 20},      {"spine_04", Bone::kPelvis, 18},        {"neck_01", Bone::kChest, 9},           {"Head", Bone::kNeck, 17},
    {"upperarm_l", Bone::kChest, 11},   {"lowerarm_l", Bone::kShoulderLeft, 9}, {"hand_l", Bone::kElbowLeft, 11},       {"upperarm_r", Bone::kChest, 11},
    {"lowerarm_r", Bone::kShoulderRight, 9}, {"hand_r", Bone::kElbowRight, 11}, {"thigh_l", Bone::kPelvis, 15},         {"calf_l", Bone::kHipLeft, 11},
    {"foot_l", Bone::kKneeLeft, 12},    {"thigh_r", Bone::kPelvis, 15},         {"calf_r", Bone::kHipRight, 11},        {"foot_r", Bone::kKneeRight, 12},
    {"", Bone::kHead, 9},
}};

// What moves on the screen, as it was in one frame of the game.
struct SightFrame {
  bool present = false;
  Camera camera;
  Point player;
  bool ghost = false;
  std::array<Point, kBones> body{};  // of Miyuki, by Bone

  [[nodiscard]] const Point& bone(Bone bone) const { return body[static_cast<std::size_t>(bone)]; }
};

}  // namespace sos::game
