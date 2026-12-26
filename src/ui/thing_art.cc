#include "ui/thing_art.hh"

#include <algorithm>
#include <cmath>

namespace sos::ui {

std::optional<art::Picture> picture_of(game::Thing thing) {
  using art::Picture;
  using game::Thing;
  switch (thing) {
    case Thing::kOfferingFirst: return Picture::kSlabFirst;
    case Thing::kOfferingSecond: return Picture::kSlabSecond;
    case Thing::kOfferingThird: return Picture::kSlabThird;
    case Thing::kNameLetter:
    case Thing::kDateLetter:
    case Thing::kNote: return Picture::kThingLetter;
    case Thing::kPictureLetter: return Picture::kThingPictureLetter;
    case Thing::kPicture: return Picture::kThingPicture;
    case Thing::kPictureChest: return Picture::kThingChest;
    case Thing::kCircle: return Picture::kCircle;
    case Thing::kExit:
    case Thing::kFirstTrialExit:
    case Thing::kSecondTrialExit: return Picture::kThingExit;
    case Thing::kExitKey: return Picture::kThingExitKey;
    case Thing::kCrowbar: return Picture::kThingCrowbar;
    case Thing::kKeyA: return Picture::kThingKeyA;
    case Thing::kKeyB: return Picture::kThingKeyB;
    case Thing::kLockedDoor: return Picture::kThingLockedDoor;
    case Thing::kPadlock: return Picture::kThingPadlock;
    case Thing::kPistol: return Picture::kThingPistol;
    case Thing::kBullets: return Picture::kThingBullets;
    case Thing::kFlashlight: return Picture::kThingFlashlight;
    case Thing::kPhone: return Picture::kThingPhone;
    case Thing::kCandle: return Picture::kThingCandle;
    case Thing::kMedkit: return Picture::kThingMedkit;
    case Thing::kHealth: return Picture::kThingHealth;
    case Thing::kFakeHealth: return Picture::kThingFakeHealth;
    case Thing::kDrink: return Picture::kThingDrink;
    case Thing::kTrapPart: return Picture::kThingTrapPart;
    case Thing::kKnife: return Picture::kThingKnife;
    case Thing::kDiary: return Picture::kThingDiary;
    case Thing::kMusicBox: return Picture::kThingMusicBox;
    case Thing::kGenerator: return Picture::kThingGenerator;
    case Thing::kLocker: return Picture::kThingLocker;
    case Thing::kCalmCircle: return Picture::kThingCalmCircle;
    case Thing::kLaptop: return Picture::kThingLaptop;
    case Thing::kWardrobe: return Picture::kThingWardrobe;
    case Thing::kTrapForPlayer: return Picture::kThingTrapForPlayer;
    case Thing::kTrapForGhost: return Picture::kThingTrapForGhost;
    case Thing::kGhostTrap: return Picture::kThingGhostTrap;
    case Thing::kBrokenGlass: return Picture::kThingBrokenGlass;
    case Thing::kCode:
    case Thing::kGhost:
    case Thing::kClone:
    case Thing::kHeart: return std::nullopt;
  }
  return std::nullopt;
}

void draw_thing(const Skin& skin, ImDrawList& draw, art::Picture picture, ImVec2 center, float half, float lit, float alpha) {
  const art::Region& region = art::region_of(picture);
  const auto wide = static_cast<float>(region.width);
  const auto tall = static_cast<float>(region.height);
  const float share = half / std::max(wide, tall);
  const ImVec2 from{center.x - wide * share, center.y - tall * share};
  const ImVec2 to{center.x + wide * share, center.y + tall * share};
  const ImU32 own = picture == art::Picture::kCircle ? IM_COL32(240, 245, 178, 255) : IM_COL32_WHITE;
  constexpr float kShadow = 0.3F;  // what is not there can still be recognised, a dark thing by the light behind it
  if (lit < 1) ornament::glow(draw, center, half * 1.25F, faded(skin.theme().text, 0.11F * (1 - lit) * alpha));
  skin.art().draw(draw, picture, from, to, faded(own, (kShadow + (1 - kShadow) * lit) * alpha));
}

namespace {

// Pictures on the coins of these groups are moved and scaled to fit the shape.
constexpr float kTriangleDrop = 0.16F;

void shape(ImDrawList& draw, game::Group group, ImVec2 at, float r, ImU32 tint, float line) {  // line 0: filled
  const auto polygon = [&](const ImVec2* points, int count) {
    if (line > 0) {
      draw.AddPolyline(points, count, tint, line, ImDrawFlags_Closed);
    } else {
      draw.AddConvexPolyFilled(points, count, tint);
    }
  };
  switch (group) {
    case game::Group::kGoal: {
      const float d = r * 1.3F;
      const ImVec2 diamond[] = {{at.x, at.y - d}, {at.x + d, at.y}, {at.x, at.y + d}, {at.x - d, at.y}};
      return polygon(diamond, 4);
    }
    case game::Group::kSupply:
      return line > 0 ? draw.AddCircle(at, r, tint, 32, line) : draw.AddCircleFilled(at, r, tint, 32);
    case game::Group::kPlace: {
      const float d = r * 0.92F;
      const ImVec2 from{at.x - d, at.y - d};
      const ImVec2 to{at.x + d, at.y + d};
      return line > 0 ? draw.AddRect(from, to, tint, r * 0.25F, line) : draw.AddRectFilled(from, to, tint, r * 0.25F);
    }
    case game::Group::kDanger: {
      const float d = r * 1.35F;
      const ImVec2 triangle[] = {{at.x, at.y - d}, {at.x + d, at.y + d * 0.75F}, {at.x - d, at.y + d * 0.75F}};
      return polygon(triangle, 3);
    }
  }
}

void tick(const Skin& skin, ImDrawList& draw, ImVec2 at, float half, ImU32 tint) {
  const ImVec2 line[] = {{at.x - half, at.y}, {at.x - half * 0.25F, at.y + half * 0.75F}, {at.x + half, at.y - half * 0.75F}};
  draw.AddPolyline(line, 3, tint, std::max(half * 0.42F, skin.px(1.4F)));
}

}  // namespace

std::optional<art::Picture> picture_of(const game::Object& object) {
  constexpr int kCanvases = 5;
  if (object.thing != game::Thing::kPicture || object.canvas < 1 || object.canvas > kCanvases) return picture_of(object.thing);
  return static_cast<art::Picture>(static_cast<int>(art::Picture::kCanvasFirst) + object.canvas - 1);
}

i18n::Text name_of(const game::Object& object) {
  switch (object.thing) {
    case game::Thing::kPicture: return game::is_decoy(object) ? i18n::Text("thing.wrong_picture") : i18n::Text("thing.right_picture");
    case game::Thing::kSecondTrialExit: return game::is_decoy(object) ? i18n::Text("thing.wrong_exit") : i18n::Text("thing.right_exit");
    default: return game::info_of(object.thing).name;
  }
}

ImU32 tint_of(const Skin& skin, game::Thing thing) {
  if (thing == game::Thing::kGhost) {  // pale while she is calm, else as her eyes burn
    const Look& look = skin.look();
    const ImU32 calm = ornament::mixed(IM_COL32(255, 224, 230, 255), IM_COL32(255, 110, 180, 255), look.love);
    return ornament::mixed(calm, look.eyes, look.fire * (1 - look.love));
  }
  const std::uint32_t tint = game::info_of(thing).tint;
  return IM_COL32(tint >> 16 & 0xFFU, tint >> 8 & 0xFFU, tint & 0xFFU, 255);
}

ImU32 tint_of(const Skin& skin, const game::Object& object) {
  if (object.spent) return IM_COL32(150, 146, 146, 255);
  if (game::is_decoy(object)) return IM_COL32(170, 124, 118, 255);
  return tint_of(skin, object.thing);
}

void draw_coin(const Skin& skin, ImDrawList& draw, art::Picture picture, game::Group group, ImVec2 center, float radius, ImU32 rim, float alpha) {
  const ImU32 ground = ornament::mixed(ornament::mixed(skin.theme().silk_low, skin.theme().cloth, 0.45F), rim, 0.3F);
  shape(draw, group, center, radius, faded(ground, 0.95F * alpha), 0);
  ornament::glow(draw, center, radius * 1.1F, faded(IM_COL32_WHITE, 0.34F * alpha));
  shape(draw, group, center, radius, faded(IM_COL32_BLACK, 0.75F * alpha), std::max(radius * 0.26F, skin.px(3.2F)));
  shape(draw, group, center, radius, faded(rim, alpha), std::max(radius * 0.13F, skin.px(1.7F)));
  const bool danger = group == game::Group::kDanger;
  draw_thing(skin, draw, picture, {center.x, center.y + (danger ? radius * kTriangleDrop : 0.0F)}, radius * (danger ? 0.7F : 0.8F), 1, alpha);
}

void draw_painting(const Skin& skin, ImDrawList& draw, const game::Object& object, ImVec2 at, float half, float alpha) {
  const auto picture = picture_of(object);
  if (!picture) return;
  const bool right = is_right_picture(object) && !object.spent;
  const ImU32 rim = tint_of(skin, object);
  const art::Region& region = art::region_of(*picture);
  const float tall = half * static_cast<float>(region.height) / static_cast<float>(region.width);
  const ImVec2 from{at.x - half, at.y - tall};
  const ImVec2 to{at.x + half, at.y + tall};
  const float line = std::max(half * 0.07F, skin.px(1.8F));
  if (right) {
    const float beat = 0.5F + 0.5F * std::sin(static_cast<float>(ImGui::GetTime()) * 2.4F);
    ornament::glow(draw, at, half * (1.7F + 0.2F * beat), faded(rim, 0.6F * alpha));
  }
  draw.AddRectFilled({from.x - line, from.y - line}, {to.x + line, to.y + line}, faded(IM_COL32_BLACK, 0.8F * alpha), line);
  skin.art().draw(draw, *picture, from, to, faded(right ? IM_COL32_WHITE : IM_COL32(168, 160, 160, 255), (right ? 1.0F : 0.75F) * alpha));
  draw.AddRect({from.x - line, from.y - line}, {to.x + line, to.y + line}, faded(rim, alpha), 0, line);
  if (!is_right_picture(object)) return;
  const float seal = std::clamp(half * 0.28F, skin.px(6), skin.px(20));
  const ImVec2 corner{to.x, from.y};
  draw.AddCircleFilled(corner, seal + skin.px(1.5F), faded(IM_COL32_BLACK, 0.8F * alpha), 24);
  draw.AddCircleFilled(corner, seal, faded(rim, alpha), 24);
  tick(skin, draw, corner, seal * 0.55F, faded(IM_COL32(12, 36, 20, 255), alpha));
}

void draw_line_sign(const Skin& skin, ImDrawList& draw, const game::Object& object, ImVec2 at, float alpha) {
  if (object.canvas != 0 && !object.spent) return draw_painting(skin, draw, object, at, skin.px(13), alpha);
  const bool goal = game::info_of(object.thing).group == game::Group::kGoal;
  draw_sign(skin, draw, object, at, skin.px(goal ? 6.0F : 7.0F), alpha);
}

namespace {

// Of the letters on signs, in the size of the sign.
constexpr float kCopyLetter = 2.1F * 1.45F;
constexpr float kCodeLetter = 1.75F * 1.15F;
constexpr std::string_view kCopyCharacter = "影";
constexpr std::string_view kCodeDigits = "0-9";

}  // namespace

void prepare_signs(const Skin& skin, float size) {
  skin.prepare(Face::kBrush, size * kCopyLetter / skin.px(1), kCopyCharacter);
  skin.prepare(Face::kHeading, size * kCodeLetter / skin.px(1), kCodeDigits);
}

void draw_sign(const Skin& skin, ImDrawList& draw, const game::Object& object, ImVec2 at, float size, float alpha) {
  using game::Thing;
  const ImU32 own = tint_of(skin, object);
  const ImU32 tint = faded(own, alpha);
  if (object.spent) {  // it has given all it had
    const float radius = std::max(size * 0.95F, skin.px(4));
    draw.AddCircleFilled(at, radius, faded(skin.theme().silk_low, 0.7F * alpha), 24);
    draw.AddCircle(at, radius, faded(own, 0.6F * alpha), 24, skin.px(1.1F));
    tick(skin, draw, at, radius * 0.5F, faded(own, 0.9F * alpha));
    return;
  }
  if (object.thing == Thing::kHeart) {
    const float half = size * (2 + 0.32F * std::sin(static_cast<float>(ImGui::GetTime()) * 5));
    ornament::heart(draw, at, half + skin.px(1.5F), faded(IM_COL32_WHITE, alpha));
    ornament::heart(draw, at, half, tint);
    return;
  }
  if (object.thing == Thing::kGhost || object.thing == Thing::kClone) {
    // Her mood in one character; the copy has none, it is a shadow.
    const float radius = size * 2.1F;
    ornament::glow(draw, at, radius * 2.4F, faded(tint, 0.55F));
    draw.AddCircleFilled(at, radius, faded(skin.theme().silk_low, alpha));
    draw.AddCircle(at, radius, tint, 0, skin.px(2));
    skin.centered(draw, Face::kBrush, size * kCopyLetter / skin.px(1), at, tint, object.thing == Thing::kClone ? kCopyCharacter : character_of(skin.look().mood));
    return;
  }
  const game::Group group = game::info_of(object.thing).group;
  const float radius = size * 1.75F;
  const auto picture = picture_of(object);
  if (radius < skin.px(9)) {  // too small for a picture
    shape(draw, group, at, size, tint, 0);
    shape(draw, group, at, size, faded(IM_COL32_BLACK, 0.85F * alpha), skin.px(1.5F));
    if (is_right_picture(object)) tick(skin, draw, at, size * 0.55F, faded(IM_COL32(12, 36, 20, 255), alpha));
  } else if (object.thing == Thing::kPicture && object.canvas != 0) {
    draw_painting(skin, draw, object, at, radius * (is_right_picture(object) ? 1.9F : 1.15F), alpha);
  } else if (picture) {
    draw_coin(skin, draw, *picture, group, at, radius, own, alpha);
  } else {  // the code: digits on a wall
    shape(draw, game::Group::kPlace, at, radius, faded(skin.theme().silk_low, 0.95F * alpha), 0);
    shape(draw, game::Group::kPlace, at, radius, tint, std::max(radius * 0.13F, skin.px(1.7F)));
    skin.centered(draw, Face::kHeading, size * kCodeLetter / skin.px(1), at, tint, kCodeDigits);
  }
}

}  // namespace sos::ui
