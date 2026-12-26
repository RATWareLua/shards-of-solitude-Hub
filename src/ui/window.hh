#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "ui/context.hh"
#include "ui/floor_pictures.hh"
#include "ui/map_page.hh"

namespace sos::ui {

// The menu and what the hub shows over the game while the menu is closed. Render thread only.
class Window {
 public:
  Window(Send send, std::function<void()> unload, Preferences preferences)
      : send_(std::move(send)), unload_(std::move(unload)), preferences_(std::move(preferences)) {}

  static void setup();
  void open(Page page) { wanted_page_ = page; }
  void use_coat_painter(ImDrawCallback painter) { skin_.use_coat_painter(painter); }
  // `sight`: the newest frame of the game, for the radar.
  void draw(const View& view, const game::SightFrame& sight, bool menu_open);
  // A key was pressed in the open menu.
  void press(int key);
  // The key that opens and closes the menu; 0 while the menu waits for a new one.
  [[nodiscard]] int menu_key() const;

 private:
  void watch(const View& view);
  // Leads the opening of the menu and the change of pages.
  void advance(bool menu_open);
  void draw_menu(const Context& ui, bool menu_open);
  void draw_sidebar(const Context& ui, ImVec2 from, ImVec2 to);
  void draw_place(const Context& ui, ImVec2 from, ImVec2 to) const;
  void draw_ghost_line(const Context& ui, ImVec2 from, ImVec2 to) const;
  void draw_silk(ImDrawList& draw, ImVec2 from, ImVec2 to) const;
  void draw_seam(ImDrawList& draw, float x, float top, float bottom) const;
  void draw_header(const Context& ui) const;
  void draw_page(const Context& ui);
  void draw_game_hud(const Context& ui);
  void draw_status(const Context& ui);

  Send send_;
  std::function<void()> unload_;
  Preferences preferences_;
  LookKeeper keeper_;
  Skin skin_;
  MapPage map_page_;
  radar::Ways ways_;
  FloorPictures pictures_;
  std::vector<std::uint64_t> selection_;
  std::string map_;  // the level the selection belongs to
  Page page_ = Page::kTasks;
  Page wanted_page_ = Page::kTasks;  // the page on the screen leaves first
  float opening_ = 0;                 // 0: the menu is closed, 1: it is open
  float page_age_ = 0;                // seconds since the page came
  float leaving_ = 0;                 // from 0 to 1
  float hud_ = 0;                     // from 0 to 1: how far the radar has come up
  bool choosing_key_ = false;
  int status_number_ = 0;    // the last message shown
  float status_age_ = 1000;  // seconds since it appeared
};

}  // namespace sos::ui
