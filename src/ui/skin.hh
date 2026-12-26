#pragma once
#include <imgui.h>

#include <span>
#include <string>
#include <string_view>

#include "ui/art.hh"
#include "ui/look.hh"
#include "ui/ornament.hh"

namespace sos::ui {

using ornament::faded;

enum class Face { kBody, kHeading, kBrush };
enum class ButtonLook { kPlain, kPrimary };
enum class KindClick { kNone, kShow, kPick };
enum class Surface { kSilk, kPaper };
// What a colour means. The colour itself depends on what it lies on and on the theme.
enum class Tone { kText, kMuted, kStrong, kGood, kBad, kWarn, kPicked };

struct Place {
  ImVec2 at;
  ImVec2 size;
};

// A part of the page that answers the mouse.
struct Touch {
  ImVec2 from;
  ImVec2 to;
  ImGuiID id = 0;
  bool clicked = false;
  bool hovered = false;
  float hover = 0;  // from 0 to 1, slowly

  [[nodiscard]] ImVec2 middle() const { return {(from.x + to.x) / 2, (from.y + to.y) / 2}; }
};

// A strip of paper that hangs on its upper edge.
struct Talisman {
  std::string_view character;
  std::string_view second{};  // under the first one
  bool order = false;         // written as on her hat: the order on top and the characters below
  float awake = 1;            // from 0 to 1: a sleeping one is pale and its ink is dry
  float glow = 0;             // of the ink
  float burnt = 0;
  float angle = 0;
  float alpha = 1;
};

// How the menu looks: draws its own buttons, rows and gauges. Sizes are given for a screen 1080 high.
class Skin {
 public:
  static void load_fonts();
  // `page_age`: seconds since the page was opened, its cards arrive one after another.
  // `presence` goes from 1 to 0 while the page leaves.
  void begin_frame(const Look& look, float scale, float page_age, float presence);

  [[nodiscard]] const Look& look() const { return look_; }
  [[nodiscard]] const Theme& theme() const { return look_.theme; }
  [[nodiscard]] const art::Sheet& art() const { return art_; }
  // Who draws the sample of the coats: a shaders::CoatQuad comes with the command. Without one there is no sample.
  void use_coat_painter(ImDrawCallback painter) { coat_painter_ = painter; }
  [[nodiscard]] ImDrawCallback coat_painter() const { return coat_painter_; }
  // For marks over the game: before the first frame.
  void use_small_art(std::span<const art::SmallPicture> pictures) { art_.load_beside_letters(pictures); }
  [[nodiscard]] ImU32 tone(Tone tone) const;
  [[nodiscard]] float px(float units) const { return units * scale_; }
  // From 0 to 1: how far a card of the page has arrived.
  [[nodiscard]] float arrival(int order) const;
  // Smoothly leads a value to its target, a separate one for every id.
  [[nodiscard]] static float animate(ImGuiID id, float target, float speed = 12);

  // Drawing into a given place.
  void label(ImDrawList& draw, Face face, float size, ImVec2 at, ImU32 tint, std::string_view line, float wrap = 0) const;
  // The point is the middle of the line.
  void centered(ImDrawList& draw, Face face, float size, ImVec2 middle, ImU32 tint, std::string_view line) const;
  [[nodiscard]] ImVec2 measure(Face face, float size, std::string_view line, float wrap = 0) const;
  void talisman(ImDrawList& draw, ImVec2 from, ImVec2 to, const Talisman& strip) const;
  // A horizontal piece of paper, brighter when `lit` is 1.
  void tag(ImDrawList& draw, ImVec2 from, ImVec2 to, float lit, float alpha = 1) const;
  // A square stamp with a character.
  void stamp(ImDrawList& draw, ImVec2 center, float half, std::string_view character, float alpha = 1, float angle = 0) const;
  // Makes the letters of a line without drawing them.
  void prepare(Face face, float size, std::string_view line) const;
  void prepare_stamp(float half, std::string_view character) const { prepare(Face::kBrush, half * kStampLetter / scale_, character); }
  void brush_line(ImDrawList& draw, ImVec2 from, float width, float height, float drawn, ImU32 tint) const;

  // An empty item: the caller draws it.
  [[nodiscard]] Touch touch(std::string_view id, ImVec2 size) const;

  // Items in the flow of the window.
  void section(std::string_view line) const;
  void text(std::string_view line, Tone tint = Tone::kText) const;
  void space(float units) const { ImGui::Dummy({0, px(units)}); }
  // The tree of pages: a heading with a stamp, and slips of paper under it.
  // `page`: the heading is a page itself and looks like a slip when it is open.
  bool chapter(std::string_view name, std::string_view character, bool open, bool page) const;
  bool leaf(std::string_view name, bool selected) const;
  bool button(std::string_view name, ImVec2 size = {}, ButtonLook look = ButtonLook::kPlain) const;
  // A small button for a row that somebody else draws: a slip of paper at the given place. The flow of the window does not
  // notice it. The id comes from ImGui::PushID.
  bool slip(ImVec2 at, float size, std::string_view name) const;
  [[nodiscard]] ImVec2 slip_size(float size, std::string_view name) const;
  bool toggle(std::string_view name, std::string_view hint, bool& value) const;
  // The switch itself: a bead on a rail, to the right and in light when it is on. `on` goes from 0 to 1.
  void rail(ImDrawList& draw, ImVec2 center, float on, float hover, float size = 1) const;
  // true: the slider was released and the value is final.
  bool slider(std::string_view name, std::string_view hint, float& value, float lowest, float highest, float step,
              const std::string& shown) const;
  // A row with a value on the right; a click is for changing it.
  bool option(std::string_view name, std::string_view hint, std::string_view shown, bool active) const;
  // A box that has a tick when the thing is done; `lit`: from 0 to 1, it can be done now.
  void check(ImDrawList& draw, ImVec2 center, float half, bool done, float lit) const;
  // One of several: the chosen one is filled.
  bool choice(std::string_view name, bool selected, ImVec2 size) const;
  // A kind of objects: a click on the name shows it on the map or hides it, a click on the ring picks all of them.
  // The first kKindSign units of the row are left free for its sign.
  KindClick kind(std::string_view name, std::string_view count, bool shown, bool picked) const;
  // A name and what it is: "Padlock code ..... 6024".
  // `spare`: how much of the row is left free on the right.
  void fact(std::string_view name, std::string_view value, Tone tint = Tone::kText, float spare = 0) const;
  // The same in two lines, large.
  void large_fact(std::string_view name, std::string_view value, Tone tint = Tone::kText) const;
  void gauge(std::string_view name, double value, double limit, Tone tint) const;

  static constexpr float kStampLetter = 1.48F;  // the character of a stamp, in halves of its side
  static constexpr float kKindSign = 34;
  static constexpr float kChapterHeight = 35;
  static constexpr float kLeafHeight = 34;

 private:
  friend class Card;
  [[nodiscard]] Touch row(std::string_view id, float height) const;
  void named_row(ImDrawList& draw, const Touch& place, std::string_view name, std::string_view hint, float left, float right) const;
  [[nodiscard]] float row_height(std::string_view hint, float width) const;
  // Fire, transparency and the swing of everything the list has got since the given vertex.
  void finish_talisman(ImDrawList& draw, int first, ImVec2 from, ImVec2 to, const Talisman& strip) const;
  void apply_style() const;
  [[nodiscard]] static ImFont* font(Face face);

  art::Sheet art_;
  Look look_;
  ImDrawCallback coat_painter_ = nullptr;
  float scale_ = 0;
  float page_age_ = 0;
  float presence_ = 1;
  mutable Surface surface_ = Surface::kSilk;  // what the items lie on; a card changes it while it lives
};

// A part of the page with a heading; what is drawn while it lives goes into it and scrolls in it.
class Card {
 public:
  Card(const Skin& skin, int order, std::string_view title, const Place& place, Surface surface = Surface::kSilk);
  ~Card();
  Card(const Card&) = delete;
  Card& operator=(const Card&) = delete;

 private:
  const Skin& skin_;
  float shown_;
};

}  // namespace sos::ui
