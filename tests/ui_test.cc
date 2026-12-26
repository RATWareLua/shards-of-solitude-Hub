// Draws every page in every language without a screen: no crash, no ImGui error, and something is on it.
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <vector>

#include "check.hh"
#include "sample_view.hh"
#include "ui/mark_layer.hh"
#include "ui/thing_art.hh"
#include "ui/window.hh"

using namespace sos;

namespace {

int draw(ui::Window& window, const ui::View& view, bool menu_open, const game::SightFrame& sight = {}) {
  ImGui::NewFrame();
  window.draw(view, sight, menu_open);
  ImGui::Render();
  pretend_to_upload();
  return ImGui::GetDrawData()->TotalVtxCount;
}

// The circle from empty to full, the padlock shut and open, Miyuki with all of her eyes.
void every_state_draws(ui::Window& window, const ui::View& full) {
  window.open(ui::Page::kCircle);
  ui::View view = full;
  for (int offerings = 0; offerings <= 3; ++offerings) {
    view.state.ritual.carried = {offerings > 0, offerings > 1, offerings > 2};
    view.state.ritual.started = offerings >= 2;
    view.state.ritual.trapped = offerings == 3;
    view.state.padlock.open = offerings % 2 == 1;
    view.state.padlock.code = offerings * 3333;
    CHECK(draw(window, view, true) > 200);
  }
  view = full;
  for (const game::Eyes eyes : {game::Eyes::kPale, game::Eyes::kRed, game::Eyes::kCyan, game::Eyes::kPink, game::Eyes::kCrimson, game::Eyes::kEmber}) {
    view.state.ghost.eyes = eyes;
    view.state.ghost.demon = game::burn(eyes);
    CHECK(draw(window, view, true) > 200);
  }
}

// Every ending on every level: tasks that are open, wait and are done.
// Every page in the states a run goes through, not only in the one where everything is there.
void every_page_draws_in_every_state(const ui::View& full) {
  using Change = void (*)(game::State&);
  constexpr Change kChanges[] = {
      [](game::State& state) { state.ritual.ghost_near = false; },
      [](game::State& state) { state.ritual = {}; },
      [](game::State& state) { state.ritual.awake = state.ritual.name_solved = true, state.ritual.ghost_near = false; },
      [](game::State& state) { state.ritual.started = state.ritual.date_solved = true; },
      [](game::State& state) { state.ritual.trapped = state.ghost.in_trap = true, state.ritual.ghost_near = false; },
      [](game::State& state) { state.padlock = {}; },
      [](game::State& state) { state.padlock.open = true; },
      [](game::State& state) { state.exit = {}; },
      [](game::State& state) { state.exit.planks = 0; },
      [](game::State& state) { state.ghost = {}; },
      [](game::State& state) { state.ghost.demon = state.ghost.sees_player = true; },
      [](game::State& state) { state.player = {}; },
      [](game::State& state) { state.objects.clear(); },
      [](game::State& state) { for (game::Object& object : state.objects) object.spent = true; },
      [](game::State& state) { state.level = game::Level::kOther, state.map = "Unknown"; },
  };
  ui::Window window([](const ui::Command&) {}, [] {}, {.target = story::Ending::kNoEscape});
  for (const ui::PageInfo& page : ui::kPageList) {
    window.open(page.page);
    for (const Change change : kChanges) {
      ui::View view = full;
      change(view.state);
      CHECK(draw(window, view, true) > 200);
      (void)draw(window, view, true);
    }
  }
}

// Small and large screens, and the smallest and the largest menu on them.
void every_page_draws_on_every_screen(const ui::View& full) {
  ImVec2& screen = ImGui::GetIO().DisplaySize;
  const ImVec2 usual = screen;
  for (const ImVec2 size : {ImVec2{1280, 720}, ImVec2{1366, 768}, ImVec2{2560, 1440}, ImVec2{3440, 1440}}) {
    screen = size;
    for (const float scale : {ui::kMinScale, ui::kMaxScale}) {
      ui::Window window([](const ui::Command&) {}, [] {}, {.scale = scale, .target = story::Ending::kLiberation});
      for (const ui::PageInfo& page : ui::kPageList) {
        window.open(page.page);
        for (int i = 0; i < 6; ++i) CHECK(draw(window, full, true) > 200);
      }
    }
  }
  screen = usual;
}

// The cursor goes over all of every page: whatever is drawn only under it is drawn as well.
void pages_draw_under_the_cursor(const ui::View& full, std::span<const ui::PageInfo> pages) {
  constexpr float kStep = 60;
  ImGuiIO& io = ImGui::GetIO();
  ui::Window window([](const ui::Command&) {}, [] {}, {.target = story::Ending::kLiberation});
  for (const ui::PageInfo& page : pages) {
    window.open(page.page);
    for (int i = 0; i < 40; ++i) (void)draw(window, full, true);
    for (float y = 90; y < 1000; y += kStep) {
      for (float x = 130; x < 1800; x += kStep) {
        io.AddMousePosEvent(x, y);
        (void)draw(window, full, true);
      }
    }
  }
  io.AddMousePosEvent(-1, -1);
}

// Clicks all over a part of the page and collects what the hub is asked for.
std::vector<ui::Command> clicks(const ui::View& view, ui::Page page, ImGuiMouseButton button, ImVec2 from, ImVec2 to, ImVec2 step) {
  std::vector<ui::Command> commands;
  ImGuiIO& io = ImGui::GetIO();
  ui::Window window([&](ui::Command command) { commands.push_back(std::move(command)); }, [] {}, {.target = story::Ending::kLiberation});
  window.open(page);
  for (int i = 0; i < 60; ++i) (void)draw(window, view, true);
  for (float y = from.y; y < to.y; y += step.y) {
    for (float x = from.x; x < to.x; x += step.x) {
      io.AddMousePosEvent(x, y);
      for (const bool down : {true, false}) {
        io.AddMouseButtonEvent(button, down);
        (void)draw(window, view, true);
      }
    }
  }
  io.AddMousePosEvent(-1, -1);
  (void)draw(window, view, true);
  return commands;
}

void things_can_be_jumped_to(const ui::View& full) {
  using Kind = ui::Command::Kind;
  ui::View view = full;
  std::erase_if(view.state.objects, [](const game::Object& object) { return object.thing == game::Thing::kFirstTrialExit || object.thing == game::Thing::kSecondTrialExit; });
  const auto jumps = [&](const std::vector<ui::Command>& commands) {
    std::vector<std::uint64_t> ids;
    for (const ui::Command& command : commands) {
      if (command.kind != Kind::kJump) continue;
      const game::Object* object = view.state.find(command.object);
      CHECK(object != nullptr && story::can_jump_to(view.state, *object));
      if (std::ranges::find(ids, command.object) == ids.end()) ids.push_back(command.object);
    }
    return ids;
  };
  const auto tasks = [&] { return clicks(view, ui::Page::kTasks, ImGuiMouseButton_Left, {440, 170}, {1240, 1000}, {40, 20}); };
  const auto map = [&] { return clicks(view, ui::Page::kMap, ImGuiMouseButton_Right, {700, 420}, {1000, 720}, {20, 20}); };
  CHECK(jumps(tasks()).size() >= 2);
  CHECK(!jumps(map()).empty());
  CHECK(!jumps(clicks(view, ui::Page::kMap, ImGuiMouseButton_Left, {1700, 440}, {1745, 700}, {10, 8})).empty());  // the list of the goals, left of the scroll bar
  view.state.player.held = true;
  CHECK(jumps(tasks()).empty() && jumps(map()).empty());
  view.state.player.held = false;
  // The way back is there on every page, but only after a jump.
  const auto returns = [&](ui::Page page) {
    return std::ranges::count(clicks(view, page, ImGuiMouseButton_Left, {1500, 60}, {1830, 130}, {30, 14}), Kind::kJumpBack, &ui::Command::kind);
  };
  CHECK(returns(ui::Page::kTasks) == 0);
  view.way_back = game::Point{1200, 300, 90};
  CHECK(returns(ui::Page::kTasks) > 0 && returns(ui::Page::kMap) > 0);
}

void every_plan_draws(const ui::View& full) {
  for (const story::EndingInfo& ending : story::endings()) {
    ui::Window window([](const ui::Command&) {}, [] {}, {.target = ending.ending});
    for (const game::LevelInfo& level : game::kLevelList) {
      ui::View view = full;
      view.state.level = level.level;
      for (const ui::Page page : {ui::Page::kTasks, ui::Page::kEndings}) {
        window.open(page);
        for (int i = 0; i < 12; ++i) (void)draw(window, view, true);
        CHECK(draw(window, view, true) > 200);
      }
    }
  }
}

// The radar in every shape and corner; nothing of the round one is outside of its border.
void every_radar_draws(const ui::View& full) {
  constexpr int kUntilShown = 80;
  for (const ui::Corner corner : {ui::Corner::kTopLeft, ui::Corner::kTopRight, ui::Corner::kBottomLeft, ui::Corner::kBottomRight}) {
    for (const bool round : {false, true}) {
      ui::Preferences preferences{.goal_hud = false};
      preferences.sight = {.ghost = false, .items = false, .trail = false};
      preferences.radar = {.round = round, .turns = round, .corner = corner};
      ui::Window window([](const ui::Command&) {}, [] {}, preferences);
      for (int i = 0; i < kUntilShown; ++i) (void)draw(window, full, false);
      CHECK(draw(window, full, false) > 200);
      const bool left = corner == ui::Corner::kTopLeft || corner == ui::Corner::kBottomLeft;
      const bool top = corner == ui::Corner::kTopLeft || corner == ui::Corner::kTopRight;
      const ImVec2 middle{left ? 28.0F + 150 : 1920.0F - 28 - 150, top ? 28.0F + 150 : 1080.0F - 28 - 150};
      int outside = 0;
      int flat = 0;  // triangles that nobody can see
      int all = 0;
      const ImDrawList& list = *ImGui::GetBackgroundDrawList();
      for (const ImDrawCmd& command : list.CmdBuffer) {
        const auto place = [&](unsigned i) { return list.VtxBuffer[static_cast<int>(command.VtxOffset + list.IdxBuffer[static_cast<int>(command.IdxOffset + i)])].pos; };
        for (unsigned i = 0; i < command.ElemCount; ++i) outside += std::hypot(place(i).x - middle.x, place(i).y - middle.y) > 215 ? 1 : 0;
        for (unsigned i = 0; i + 2 < command.ElemCount; i += 3, ++all) {
          const ImVec2 a = place(i);
          const ImVec2 b = place(i + 1);
          const ImVec2 c = place(i + 2);
          flat += std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) < 1e-4F ? 1 : 0;
        }
      }
      CHECK(!round || outside == 0);
      CHECK(flat * 5 < all);
    }
  }
}

void things_have_pictures() {
  using game::Thing;
  for (const game::ThingInfo& info : game::kThingList) {
    const bool without = info.thing == Thing::kCode || info.thing == Thing::kGhost || info.thing == Thing::kClone || info.thing == Thing::kHeart;
    CHECK(ui::picture_of(info.thing).has_value() != without);
  }
  CHECK(ui::picture_of(game::Object{.thing = Thing::kPicture, .canvas = 1}) == ui::art::Picture::kCanvasFirst);
  CHECK(ui::picture_of(game::Object{.thing = Thing::kPicture, .canvas = 5}) == ui::art::Picture::kCanvasFifth);
  CHECK(ui::picture_of(game::Object{.thing = Thing::kPicture, .canvas = 6}) == ui::picture_of(Thing::kPicture));
  CHECK(ui::name_of({.thing = Thing::kPicture, .detail = 1}) != ui::name_of({.thing = Thing::kPicture}));
}

// Nobody has to guess which of two signs of a group is which.
void things_have_their_own_colours() {
  constexpr int kLeast = 24;
  for (const game::ThingInfo& one : game::kThingList) {
    for (const game::ThingInfo& other : game::kThingList) {
      if (one.thing >= other.thing || one.group != other.group) continue;
      int apart = 0;
      for (const int shift : {0, 8, 16}) apart += std::abs(static_cast<int>(one.tint >> shift & 0xFFU) - static_cast<int>(other.tint >> shift & 0xFFU));
      CHECK(apart >= kLeast);
    }
  }
}

// What is taken or used leaves the list of goals.
void used_things_are_not_wanted() {
  game::State state;
  state.objects = {{.id = 1}, {.id = 2, .spent = true}};
  CHECK(state.offers(1) && !state.offers(2) && !state.offers(3));
}

// Miyuki and the items before the camera, behind it, on it, and with a broken camera: nothing is drawn at a place that is no number.
void marks_draw(const ui::View& view) {
  constexpr double kNothing = std::numeric_limits<double>::quiet_NaN();
  constexpr double kFarthest = 1e7;
  ImGuiContext* const own = ImGui::GetCurrentContext();
  ui::MarkLayer layer;
  ui::Preferences preferences;
  const std::vector<std::uint64_t> selection{2, 7};
  const std::vector<std::uint64_t> wanted{3};
  const auto corners = [&](const game::SightFrame& sight, bool menu_open = false) {
    return layer.draw({.view = view, .preferences = preferences, .selection = selection, .wanted = wanted, .sight = sight, .size = {1920, 1080}, .seconds = 0.05F, .menu_open = menu_open});
  };
  const game::SightFrame ahead = sight_at({.at = {0, 0, 160}}, {600, 0, 0});
  for (int i = 0; i < 10; ++i) CHECK(corners(ahead).size() % 3 == 0);
  CHECK(corners(ahead).size() > 900);
  CHECK(ImGui::GetCurrentContext() == own);  // the menu keeps its own
  const auto picture = layer.new_picture();
  CHECK(picture && picture->pixels.size() == static_cast<std::size_t>(picture->width) * picture->height * 4 && !layer.new_picture());
  for (const game::Camera& camera : {game::Camera{.at = {0, 0, 160}}, game::Camera{.at = {0, 0, 160}, .yaw = 180}, game::Camera{.at = {600, 0, 160}}, game::Camera{.at = {560, 0, 160}, .pitch = -70},
                                     game::Camera{.at = {0, 0, 160}, .field = 0}, game::Camera{.at = {kNothing, 0, 0}, .pitch = kNothing}}) {
    for (const engine::CanvasCorner& corner : corners(sight_at(camera, {600, 0, 0}))) {
      CHECK(std::abs(corner.x) < kFarthest && std::abs(corner.y) < kFarthest && corner.u >= 0 && corner.u <= 1 && corner.v >= 0 && corner.v <= 1);
      CHECK(corner.red >= 0 && corner.red <= 1 && corner.alpha >= 0 && corner.alpha <= 1);
    }
  }
  // All letters were made in the beginning: the game does not get the picture once more while the player walks about.
  for (int i = 0; i < 60; ++i) (void)corners(sight_at({.at = {i * 40.0, i * -35.0, 160}, .yaw = i * 25.0}, {600 - i * 90.0, i * 30.0, 0}));
  CHECK(!layer.new_picture());
  layer.repeat_picture();
  CHECK(layer.new_picture());
  for (int i = 0; i < 20; ++i) (void)corners(ahead, true);
  CHECK(corners(ahead, true).empty());  // the menu is open
  preferences.sight = {.ghost = false, .items = false, .trail = false};
  for (int i = 0; i < 20; ++i) CHECK(corners(ahead).empty());
}

void every_page_draws() {
  const ui::View full = full_view();
  ui::View fight = full;
  fight.state.level = game::Level::kFinalFight;
  fight.floors = nullptr;
  for (const i18n::LanguageInfo& language : i18n::kLanguageList) {
    ui::Preferences preferences{.language = language.language, .target = story::Ending::kLiberation};
    preferences.sight.ghost_coats = {.hidden = {.material = game::Material::kHologram}, .visible = {.material = game::Material::kGlass, .own_color = false}};
    preferences.sight.item_coats = {.hidden = {.material = game::Material::kSmoke}, .visible = {.material = game::Material::kNeon}};
    ui::Window window([](const ui::Command&) {}, [] {}, preferences);
    for (const ui::PageInfo& page : ui::kPageList) {
      window.open(page.page);
      for (const ui::View& view : {ui::View{}, full, fight}) {
        CHECK(draw(window, view, true) > 200);
        (void)draw(window, view, true);
      }
    }
    CHECK(draw(window, full, false) > 200);  // the radar
    draw(window, ui::View{}, false);
    draw(window, ui::View{}, false);
    every_state_draws(window, full);
  }
  marks_draw(full);
  every_plan_draws(full);
  every_radar_draws(full);
}

// Every page belongs to one section, and the pages of a section follow each other.
void pages_are_in_order() {
  for (std::size_t i = 0; i < ui::kPages; ++i) CHECK(ui::kPageList[i].page == static_cast<ui::Page>(i));
  std::size_t next = 0;
  for (std::size_t section = 0; section < ui::kSectionList.size(); ++section) {
    CHECK(static_cast<std::size_t>(ui::kSectionList[section].first) == next);
    for (std::size_t i = 0; i < ui::kSectionList[section].count; ++i) CHECK(ui::section_of(static_cast<ui::Page>(next++)) == section);
  }
  CHECK(next == ui::kPages);
}

// Nobody wants to see the same picture on every ending.
void endings_and_levels_have_their_own_pictures() {
  std::vector<ui::art::Picture> used;
  for (const story::EndingInfo& ending : story::endings()) used.push_back(ui::still_of(ending.ending));
  for (const game::LevelInfo& level : game::kLevelList) {
    if (level.playable) used.push_back(ui::still_of(level.level));
  }
  for (std::size_t i = 0; i < used.size(); ++i) {
    for (std::size_t k = i + 1; k < used.size(); ++k) CHECK(used[i] != used[k]);
  }
}

void with_a_screen(void (*run)()) {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.DisplaySize = {1920, 1080};
  io.DeltaTime = 0.016F;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  ui::Window::setup();
  // What ImGui would show in a red box over the game.
  ImGui::GetCurrentContext()->ErrorCallback = [](ImGuiContext*, void*, const char* message) {
    std::printf("ImGui: %s\n", message);
    CHECK(!"ImGui is content");
  };
  run();
  ImGui::DestroyContext();
}

}  // namespace

void test_ui() {
  with_a_screen([] {
    every_page_draws();
    things_have_pictures();
    things_have_their_own_colours();
    used_things_are_not_wanted();
    pages_are_in_order();
    endings_and_levels_have_their_own_pictures();
  });
}

void test_ui_states() {
  with_a_screen([] {
    const ui::View full = full_view();
    every_page_draws_in_every_state(full);
    every_page_draws_on_every_screen(full);
  });
}

void test_ui_jumps() {
  with_a_screen([] { things_can_be_jumped_to(full_view()); });
}

// The slowest one goes over the pages in two halves.
void test_ui_cursor() {
  with_a_screen([] { pages_draw_under_the_cursor(full_view(), std::span(ui::kPageList).first(ui::kPages / 2)); });
}

void test_ui_cursor_rest() {
  with_a_screen([] { pages_draw_under_the_cursor(full_view(), std::span(ui::kPageList).subspan(ui::kPages / 2)); });
}
