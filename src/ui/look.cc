#include "ui/look.hh"

#include <algorithm>
#include <array>
#include <cmath>

#include "ui/ornament.hh"

namespace sos::ui {
namespace {

constexpr ImU32 rgb(unsigned hex) { return IM_COL32(hex >> 16U & 0xFFU, hex >> 8U & 0xFFU, hex & 0xFFU, 255); }

// Normal: black silk, red lining, gold trim and yellow paper, as her usual clothes.
constexpr Theme kUsual{.silk = rgb(0x1B1713), .silk_low = rgb(0x0C0A08), .lining = rgb(0xC4283A), .trim = rgb(0xE2B45A), .text = rgb(0xF7EEDF),
                       .paper = rgb(0xE8C872), .ink = rgb(0x3A1A12), .seal = rgb(0xC01824), .light = rgb(0xFF8A2A), .cloth = rgb(0x443827)};
// The road to the factory: a faded evening.
constexpr Theme kRoad{.silk = rgb(0x151C24), .silk_low = rgb(0x090D12), .lining = rgb(0xA8323E), .trim = rgb(0xC6C2AC), .text = rgb(0xEEF0F0),
                      .paper = rgb(0xE4DABF), .ink = rgb(0x2E2220), .seal = rgb(0xA3202C), .light = rgb(0xFF9A71), .cloth = rgb(0x2E3C4C)};
// Training: the green tiles of the factory and brass.
constexpr Theme kTiles{.silk = rgb(0x10231F), .silk_low = rgb(0x07120F), .lining = rgb(0xB4482E), .trim = rgb(0xCDB67A), .text = rgb(0xEAF2EA),
                       .paper = rgb(0xEADCA8), .ink = rgb(0x26281C), .seal = rgb(0xAE3A22), .light = rgb(0xFFB454), .cloth = rgb(0x24493F)};
// Hard: scarlet paper with white writing.
constexpr Theme kCrimson{.silk = rgb(0x210D0D), .silk_low = rgb(0x110505), .lining = rgb(0xC01A24), .trim = rgb(0xE8A06A), .text = rgb(0xFBEAE2),
                         .paper = rgb(0xA31C22), .ink = rgb(0xFFEBDA), .seal = rgb(0xFFF1E2), .light = rgb(0xFF3A2A), .cloth = rgb(0x4C2420)};
// Hell: paper that smoulders.
constexpr Theme kSmoulder{.silk = rgb(0x1E1108), .silk_low = rgb(0x0F0804), .lining = rgb(0xD84A12), .trim = rgb(0xF0963C), .text = rgb(0xFCEBD8),
                          .paper = rgb(0xCB9150), .ink = rgb(0x261004), .seal = rgb(0x9A2208), .light = rgb(0xFF7A1A), .cloth = rgb(0x4A2A14)};
// Ultra Hell: dark blood, the writing glows.
constexpr Theme kBlood{.silk = rgb(0x1A0605), .silk_low = rgb(0x0B0202), .lining = rgb(0x9A1A0C), .trim = rgb(0xC8643A), .text = rgb(0xF6DCD0),
                       .paper = rgb(0x5C1A16), .ink = rgb(0xF8CDB0), .seal = rgb(0xFF6A3A), .light = rgb(0xFF2A0C), .cloth = rgb(0x48100B)};
// Lights Out: white clothes and the cold light of the sticks.
constexpr Theme kPale{.silk = rgb(0x181C20), .silk_low = rgb(0x0B0D0F), .lining = rgb(0x9FA6A8), .trim = rgb(0xB8E8EE), .text = rgb(0xF2F6F8),
                      .paper = rgb(0xD8DAD8), .ink = rgb(0x222628), .seal = rgb(0x3F5054), .light = rgb(0xD6FAFF), .cloth = rgb(0x46545A)};
// The final fight: white paper and a red heart.
constexpr Theme kHeart{.silk = rgb(0x24070A), .silk_low = rgb(0x110203), .lining = rgb(0xE0122E), .trim = rgb(0xF2D8C0), .text = rgb(0xFFF0EC),
                       .paper = rgb(0xEFE4DA), .ink = rgb(0x2C0808), .seal = rgb(0xB00414), .light = rgb(0xFF1428), .cloth = rgb(0x4A1418)};

constexpr std::array<ImU32 Theme::*, 10> kColors{&Theme::silk, &Theme::silk_low, &Theme::lining, &Theme::trim, &Theme::text,
                                                 &Theme::paper, &Theme::ink, &Theme::seal, &Theme::light, &Theme::cloth};

// From the linear light of the game to the colours of a screen.
ImU32 screen(const game::Shade& shade) {
  const auto channel = [](float value) {
    const float curve = value <= 0.0031308F ? value * 12.92F : 1.055F * std::pow(value, 1 / 2.4F) - 0.055F;
    return static_cast<int>(std::clamp(curve, 0.0F, 1.0F) * 255 + 0.5F);
  };
  return IM_COL32(channel(shade.r), channel(shade.g), channel(shade.b), 255);
}

float approach(float value, float target, float speed, float seconds) { return value + (target - value) * (1 - std::exp(-seconds * speed)); }

}  // namespace

Theme theme_of(game::Level level) {
  switch (level) {
    case game::Level::kOther:
    case game::Level::kMenu:
    case game::Level::kPrologue: return kRoad;
    case game::Level::kEasy: return kTiles;
    case game::Level::kNormal: return kUsual;
    case game::Level::kHard: return kCrimson;
    case game::Level::kHell: return kSmoulder;
    case game::Level::kUltraHell: return kBlood;
    case game::Level::kSilent: return kPale;
    case game::Level::kFinalFight: return kHeart;
  }
  return kUsual;
}

Theme mixed(const Theme& a, const Theme& b, float share) {
  Theme result;
  for (const auto color : kColors) result.*color = ornament::mixed(a.*color, b.*color, share);
  return result;
}

Mood mood_of(const game::State& state, bool peaceful) {
  const game::Ghost& ghost = state.ghost;
  if (!ghost.present) return Mood::kAbsent;
  if (ghost.in_trap || state.ritual.trapped) return Mood::kSealed;
  if (peaceful && state.level != game::Level::kFinalFight) return Mood::kPeaceful;  // there the game moves her itself
  if (ghost.demon) return Mood::kDemon;
  if (ghost.furious) return Mood::kFurious;
  return ghost.friendly ? Mood::kCalm : Mood::kHunting;
}

i18n::Text name_of(Mood mood) {
  switch (mood) {
    case Mood::kAbsent: return "ghost.absent";
    case Mood::kCalm: return "ghost.friendly";
    case Mood::kHunting: return "ghost.hunting";
    case Mood::kFurious: return "ghost.furious";
    case Mood::kDemon: return "ghost.demon";
    case Mood::kSealed: return "ghost.in_trap";
    case Mood::kPeaceful: return "ghost.peaceful";
  }
  return "ghost.absent";
}

std::string_view character_of(Mood mood) {
  switch (mood) {
    case Mood::kAbsent: return "無";
    case Mood::kCalm: return "静";
    case Mood::kHunting: return "狩";
    case Mood::kFurious: return "怒";
    case Mood::kDemon: return "鬼";
    case Mood::kSealed: return "封";
    case Mood::kPeaceful: return "愛";
  }
  return "無";
}

std::string_view character_of(game::Level level) {
  switch (level) {
    case game::Level::kOther:
    case game::Level::kMenu:
    case game::Level::kPrologue: return "序";
    case game::Level::kEasy: return "習";
    case game::Level::kNormal: return "常";
    case game::Level::kHard: return "難";
    case game::Level::kHell: return "獄";
    case game::Level::kUltraHell: return "極";
    case game::Level::kSilent: return "暗";
    case game::Level::kFinalFight: return "心";
  }
  return "序";
}

Writing writing_of(std::optional<story::Ending> ending) {
  if (!ending) return {"勅", "令"};
  switch (*ending) {
    case story::Ending::kDespair: return {"絶", "望"};
    case story::Ending::kResignation: return {"諦", "観"};
    case story::Ending::kTogether: return {"永", "遠"};
    case story::Ending::kNoEscape: return {"封", "印"};
    case story::Ending::kBelongToMe: return {"執", "着"};
    case story::Ending::kReconciliation: return {"和", "解"};
    case story::Ending::kLiberation: return {"解", "放"};
  }
  return {"勅", "令"};
}

void LookKeeper::advance(const game::State& state, bool peaceful, float seconds) {
  constexpr float kLevelChange = 1.8F;
  constexpr float kHealthy = 0.6F;  // above this share of health there is no blood
  constexpr float kEyes = 1.6F;
  Look& look = look_;
  const game::Eyes eyes = state.ghost.present ? state.ghost.eyes : game::Eyes::kPale;
  if (fresh_) {  // the first colours are there at once
    look.level = state.level;
    look.eyes = screen(game::glow_of(eyes));
  }
  fresh_ = false;
  if (state.level != look.level) {
    from_ = mixed(from_, theme_of(look.level), change_);
    look.level = state.level;
    change_ = 0;
  }
  change_ = std::min(change_ + seconds / kLevelChange, 1.0F);
  look.mood = mood_of(state, peaceful);
  look.eyes = ornament::mixed(look.eyes, screen(game::glow_of(eyes)), std::max(1 - std::exp(-seconds * kEyes), 0.02F));
  const game::Player& player = state.player;
  const float health = player.present && player.max_health > 0 ? static_cast<float>(std::clamp(player.health / player.max_health, 0.0, 1.0)) : 1.0F;
  look.anger = approach(look.anger, look.mood == Mood::kDemon ? 1.0F : look.mood == Mood::kFurious ? 0.5F : 0.0F, 2.2F, seconds);
  look.love = approach(look.love, look.mood == Mood::kPeaceful ? 1.0F : 0.0F, 1.6F, seconds);
  look.wound = approach(look.wound, std::max(kHealthy - health, 0.0F) / kHealthy, 2, seconds);
  look.gaze = approach(look.gaze, state.ghost.present && state.ghost.sees_player ? 1.0F : 0.0F, 4, seconds);
  look.fire = approach(look.fire, state.ghost.present && game::burn(eyes) ? 1.0F : 0.0F, 2.5F, seconds);

  // The colours stay those of the level: peace does not touch them, and rage only reddens the silk.
  Theme theme = mixed(from_, theme_of(look.level), change_);
  const bool red = look.level == game::Level::kHard || look.level == game::Level::kUltraHell;
  Theme rage = red ? kBlood : kCrimson;  // red levels go to black instead
  rage.paper = theme.paper;  // writing must stay readable: the paper changes with its ink or not at all
  rage.ink = theme.ink;
  rage.seal = theme.seal;
  look.theme = mixed(theme, rage, 0.6F * look.anger);
  look.theme.light = ornament::mixed(look.theme.light, look.eyes, 0.85F * look.fire * (1 - look.love));
}

}  // namespace sos::ui
