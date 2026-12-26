#pragma once
#include <imgui.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "shaders/coat_quad.hh"

// The pictures of the menu. The grey ones get their colour when they are drawn, the others have their own.
namespace sos::ui::art {

enum class Picture : std::uint8_t {
  // Grey: paper, stamps, embroidery.
  kPaper, kTorn, kBrush, kSeal, kRing, kWaves, kKnot, kBlood, kBurn,
  // The writing on the talisman of her hat; its place there is given in shares of the strip.
  kOrder, kKnots,
  // The ritual circle of the game.
  kCircle,
  // The eyes of the portrait, given in shares of it.
  kPortraitEyes,
  // In colour from here on. First the relief of the portrait of Miyuki and of the first aid kit of the game, for the coats: where the
  // surface looks (right, up) and the lines of its triangles.
  kPortraitForm, kMedkitForm,
  kPortrait, kMedkit,
  // What stands on the circle, in units of the game from its middle.
  kSlabFirst, kSlabSecond, kSlabThird, kCandleName, kCandleDate, kCandleLow, kCandleMiddle, kCandleLeft, kFlame,
  // The padlock as the player sees it in the game, in pixels of that picture; the digits have only their ink.
  kLockBody, kLockBar, kLockDigits,
  // The things of the game.
  kThingLetter, kThingPictureLetter, kThingPicture, kThingChest, kThingExit, kThingExitKey, kThingCrowbar,
  kThingKeyA, kThingKeyB, kThingLockedDoor, kThingPadlock, kThingPistol, kThingBullets, kThingFlashlight,
  kThingPhone, kThingCandle, kThingMedkit, kThingHealth, kThingFakeHealth, kThingDrink, kThingTrapPart, kThingKnife,
  kThingDiary, kThingMusicBox, kThingGenerator, kThingLocker, kThingCalmCircle, kThingLaptop, kThingWardrobe,
  kThingTrapForPlayer, kThingTrapForGhost, kThingGhostTrap, kThingBrokenGlass,
  // What is painted on the five pictures of the puzzle.
  kCanvasFirst, kCanvasSecond, kCanvasThird, kCanvasFourth, kCanvasFifth,
  // The pictures the game itself gives for its endings and levels: they are on its achievements.
  kEndingDespair, kEndingResignation, kEndingTogether, kEndingNoEscape, kEndingBelongToMe, kEndingReconciliation, kEndingLiberation,
  kLevelEasy, kLevelNormal, kLevelHard, kLevelHell, kLevelUltraHell, kLevelSilent, kLevelFinalFight, kLevelOther,
  // A wall of the factory, and a corridor of it from a loading screen.
  kBricks, kCorridor,
};
inline constexpr std::size_t kPictures = static_cast<std::size_t>(Picture::kCorridor) + 1;

struct Region {
  int x = 0;  // in the sheet of all pictures
  int y = 0;
  int width = 0;
  int height = 0;
  ImVec2 at;  // a part of a scene: its place there
  ImVec2 size;
};
extern const std::array<Region, kPictures> kRegions;
[[nodiscard]] inline const Region& region_of(Picture picture) { return kRegions[static_cast<std::size_t>(picture)]; }

struct Packed {
  std::span<const std::uint32_t> data;
  std::size_t bytes = 0;
  int width = 0;
  int grey = 0;    // rows with two bytes per pixel: shade and alpha
  int colour = 0;  // rows with four, below the grey ones
  int stills = 0;  // rows with a light for every pixel and two colours for every four of them

  [[nodiscard]] std::size_t unpacked() const {
    return static_cast<std::size_t>(width) * (static_cast<std::size_t>(grey) * 2 + static_cast<std::size_t>(colour) * 4 + static_cast<std::size_t>(stills) * 3 / 2);
  }
};
[[nodiscard]] Packed packed();
// One block of LZ4. Empty: the data is damaged.
[[nodiscard]] std::vector<std::uint8_t> unpack(std::span<const std::uint8_t> block, std::size_t size);

// Some pictures as small as marks over the game need them, with straight alpha.
struct SmallPicture {
  Picture picture = Picture::kPaper;
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;
};
[[nodiscard]] std::vector<SmallPicture> small_pictures();

// All pictures in one texture. Used by one thread only.
class Sheet {
 public:
  Sheet() = default;
  ~Sheet();
  Sheet(const Sheet&) = delete;
  Sheet& operator=(const Sheet&) = delete;

  void load();
  // Instead of load(): only these pictures, and they lie next to the letters. Everything is drawn with one texture then.
  void load_beside_letters(std::span<const SmallPicture> pictures);
  void draw(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, ImU32 tint) const;
  // Only a part of the picture, from 0 to 1 on both sides.
  void part(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, ImVec2 uv_from, ImVec2 uv_to, ImU32 tint) const;
  // The corners go clockwise from the upper left one; `part`: what of the picture they show, from 0 to 1.
  void quad(ImDrawList& list, Picture picture, const std::array<ImVec2, 4>& corners, ImU32 tint) const;
  // The rows of the picture from `from` to `to`, 0 and 1 are its edges; the colour changes from the upper corners to the lower ones.
  void rows(ImDrawList& list, Picture picture, const std::array<ImVec2, 4>& corners, float from, float to, ImU32 upper, ImU32 lower) const;
  void quad(ImDrawList& list, Picture picture, const std::array<ImVec2, 4>& corners, const std::array<ImVec2, 4>& part, ImU32 tint) const;
  // Paper of any size: its ragged edges keep their width. `lying`: the strip is turned on its side.
  void paper(ImDrawList& list, ImVec2 from, ImVec2 to, float edge, bool lying, ImU32 tint) const;
  // Fills a place with a picture that repeats itself. `side`: of one repetition.
  void tiles(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, float side, ImU32 tint) const;
  // Fills a place with the middle of a picture and keeps its proportions. `shift`: from -1 to 1, which part of what does not fit.
  void cover(ImDrawList& list, Picture picture, ImVec2 from, ImVec2 to, ImU32 tint, float shift = 0) const;
  // Lets the graphics card draw a coat over the relief; its place in the texture is filled in here.
  void coat(ImDrawList& list, ImDrawCallback painter, Picture form, shaders::CoatQuad quad) const;

 private:
  [[nodiscard]] bool has(Picture picture) const;
  [[nodiscard]] ImTextureRef texture() const;
  [[nodiscard]] ImVec2 uv(Picture picture, float u, float v) const;

  ImTextureData* texture_ = nullptr;
  std::array<int, kPictures> beside_{};  // ImFontAtlasRectId + 1 of the small ones
  bool small_ = false;
};

}  // namespace sos::ui::art
