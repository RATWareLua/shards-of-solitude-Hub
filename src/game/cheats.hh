#pragma once

namespace sos::game {

inline constexpr float kMinSpeed = 1.0F;
inline constexpr float kMaxSpeed = 4.0F;

struct CheatSettings {
  bool immortal = false;
  bool endless_stamina = false;
  bool endless_ammo = false;
  bool noclip = false;
  bool peaceful = false;  // Miyuki is always friendly and walks beside the player, but not in the last fight
  float speed = kMinSpeed;

  friend bool operator==(const CheatSettings&, const CheatSettings&) = default;
};

}  // namespace sos::game
