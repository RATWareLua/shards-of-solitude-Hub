#include "app/hub.hh"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <thread>
#include <utility>

#include "app/preferences_file.hh"
#include "engine/canvas.hh"
#include "engine/frame_end.hh"
#include "engine/object.hh"
#include "engine/world.hh"
#include "game/cheats_engine.hh"
#include "game/glow.hh"
#include "game/jumper.hh"
#include "game/map_camera.hh"
#include "game/sight_reader.hh"
#include "game/state_reader.hh"
#include "platform/game_window.hh"
#include "platform/keyboard.hh"
#include "platform/log.hh"
#include "platform/overlay.hh"
#include "platform/user_language.hh"
#include "radar/navigator.hh"
#include "story/jump.hh"
#include "story/plan.hh"
#include "ui/mark_layer.hh"
#include "ui/window.hh"
#include "util/spsc_queue.hh"
#include "util/triple_buffer.hh"

namespace sos::app {
namespace {

using Clock = std::chrono::steady_clock;
using i18n::Problem;
using i18n::Translator;
constexpr auto kTickPeriod = std::chrono::milliseconds(100);
constexpr auto kFramePeriod = std::chrono::milliseconds(0);  // flying through walls needs every frame

}  // namespace

struct Hub::Impl {
  // The game thread: reads and changes the game.
  Translator tr;
  game::StateReader reader;
  game::CheatsEngine cheats{reader};
  game::MapCamera camera;
  game::Glow glow;
  game::Jumper jumper;
  int known_trial = 0;
  radar::Navigator navigator;
  ui::Preferences preferences;
  std::vector<std::uint64_t> selection;
  std::vector<std::uint64_t> goals;  // where one can go for the chosen ending right now
  engine::FrameEnd frame_end;
  std::optional<engine::Address> scene_canvas;  // looked for once
  std::optional<ui::MarkLayer> marks;
  engine::TextureKeeper marks_picture;
  game::SightFrame sight;
  engine::Handle player;
  engine::Handle ghost;
  engine::Address known_world = 0;
  std::string known_map;
  Clock::time_point last_hook;
  Clock::time_point last_marks;
  Clock::time_point last_picture;
  Clock::time_point last_barriers;
  Clock::time_point last_read;
  Clock::time_point last_flight;
  double longest_read = 0;  // milliseconds of the longest read of the game: this is how long the hub held up its frame
  std::filesystem::path preferences_file = platform::data_directory() / "settings.txt";
  ui::View next;
  Problem attach_problem;

  // The bridge between the threads, without locks.
  util::TripleBuffer<ui::View> views;
  util::TripleBuffer<game::SightFrame> sights;
  util::SpscQueue<ui::Command, 16> commands;
  std::atomic<bool> every_frame = false;
  std::atomic<bool> close_requested = false;
  std::atomic<bool> closed = false;  // the cheats are off, the hub may be unloaded

  // The render thread: draws.
  std::optional<ui::Window> window;
  Clock::time_point last_tick;

  platform::GameWindow game_window;
  platform::Overlay overlay;

  void game_tick() {
    if (closed) return;
    if (close_requested) {
      overlay.close_menu();
      if (next.attached) {
        frame_end.stop();
        marks_picture.release();
        cheats.undo();
        glow.undo();
        camera.stop();
      }
      platform::log(std::format("the longest read of the game: {:.1f} ms", longest_read));
      closed = true;
      return;
    }
    if (!next.attached && !attach()) return;
    const auto now = Clock::now();
    if (cheats.needs_every_frame() && !platform::Overlay::is_menu_open()) {
      cheats.fly(platform::flight_keys(), std::chrono::duration<double>(now - last_flight).count());
    }
    last_flight = now;
    if (!frame_end.running()) end_of_frame(0);  // without the hook: the radar gets the camera of the frame before
    if (now - last_read < kTickPeriod) return;
    last_read = now;
    next.state = reader.read();
    player = engine::handle_of(reader.player());
    ghost = engine::handle_of(reader.ghost());
    watch_level();
    follow_frames(now);
    while (auto command = commands.pop()) execute(*command);  // bound: capacity of the queue
    next.way_back = jumper.way_back();
    cheats.step();
    glow.step(reader.world(), reader.ghost(), next.state, preferences.sight);
    if (camera.step(reader.world(), next.state)) {
      next.plan = camera.plan();
      next.floors = camera.floors();
    }
    find_barriers(now);
    goals = preferences.target ? story::wanted_objects(story::plan_for(*preferences.target, next.state, next.barriers), next.state) : std::vector<std::uint64_t>{};
    find_routes();
    every_frame = cheats.needs_every_frame() || (!frame_end.running() && follows());
    views.publish(next);
    longest_read = std::max(longest_read, std::chrono::duration<double, std::milli>(Clock::now() - now).count());
  }

  // The marks and the small map follow every frame. Nobody sees them behind the open menu.
  [[nodiscard]] bool follows() const { return (preferences.sight.marks() || preferences.radar.on) && !platform::Overlay::is_menu_open(); }

  // The game thread, once per frame, before the picture of this frame is finished.
  void end_of_frame(engine::Address canvas) {
    if (closed || !next.attached) return;
    const auto now = Clock::now();
    const float seconds = std::chrono::duration<float>(now - last_marks).count();
    last_marks = now;
    if (engine::current_world() != known_world) return;
    // In every frame, a paused one too: while the coats are on, the game itself does not draw these bodies.
    if (!scene_canvas) {
      scene_canvas = engine::find_scene_canvas();
      if (*scene_canvas == 0) platform::log("ERROR: the canvas of the scene is not found, the coats cover the widgets of the game");
    }
    if (canvas != 0) glow.show(engine::Canvas(*scene_canvas == 0 ? canvas : *scene_canvas));
    if (!next.state.player.present) return;
    sight = game::read_sight(known_world, player, ghost);
    sights.publish(sight);
    if (canvas == 0 || engine::is_paused(known_world)) return;  // no marks behind a menu or a letter
    if (preferences.sight.marks()) draw_marks(engine::Canvas(canvas), canvas, seconds);
  }

  // Straight into the frame of the game: the marks and the picture under them cannot come apart.
  void draw_marks(const engine::Canvas& canvas, engine::Address object, float seconds) {
    if (!canvas.valid()) return;
    const auto corners = marks->draw({.view = next, .preferences = preferences, .selection = selection, .wanted = goals, .sight = sight,
                                      .size = {static_cast<float>(canvas.width()), static_cast<float>(canvas.height())}, .seconds = seconds,
                                      .menu_open = platform::Overlay::is_menu_open(), .look = look()});
    if (corners.empty()) return;
    if (marks_picture.texture() == 0) marks->repeat_picture();
    constexpr auto kRest = std::chrono::milliseconds(500);  // a new picture costs a few milliseconds
    if (last_marks - last_picture >= kRest) {
      if (const auto picture = marks->new_picture()) {
        last_picture = last_marks;
        marks_picture.keep(object, engine::import_texture(known_world, picture->pixels, picture->width, picture->height));
      }
    }
    canvas.draw(marks_picture.texture(), corners);
  }

  void follow_frames(Clock::time_point now) {
    constexpr auto kRest = std::chrono::seconds(4);
    if (!next.state.player.present || frame_end.running() || now - last_hook < kRest) return;
    last_hook = now;
    const bool started = frame_end.start(reader.world(), [this](engine::Address canvas) { end_of_frame(canvas); });
    platform::log(started ? "the marks are drawn inside of the frames of the game" : "ERROR: the frames of the game are not the known ones, there are no marks");
  }

  void watch_level() {
    if (const int trial = story::trial_of(next.state); trial != known_trial) {
      known_trial = trial;
      jumper.forget();
    }
    if (reader.world() == known_world && next.state.map == known_map) return;
    known_world = reader.world();
    known_map = next.state.map;
    camera.change_level();
    glow.change_level();
    jumper.forget();
    navigator.clear();
    selection.clear();
    goals.clear();
    next.routes.clear();
    next.plan = nullptr;
    next.floors = nullptr;
    next.barriers.clear();
    platform::log(std::format("the map: {}, objects: {}", known_map, next.state.objects.size()));
  }

  void find_barriers(Clock::time_point now) {
    constexpr auto kPeriod = std::chrono::milliseconds(700);
    const radar::Doorways* const doorways = camera.doorways();
    if (doorways == nullptr || !next.state.player.present || now - last_barriers < kPeriod) return;
    last_barriers = now;
    next.barriers = doorways->find(next.state.player.at, next.state.doors, next.state.objects);
  }

  [[nodiscard]] radar::Look look() const {
    return [this](const game::Point& from, const game::Point& to) {
      return engine::trace(known_world, {from.x, from.y, from.z}, {to.x, to.y, to.z}, reader.player());
    };
  }

  // The search itself does not hold up the game: only a few looks at the floor are done here.
  void find_routes() {
    const game::Player& self = next.state.player;
    std::vector<radar::Navigator::Goal> wanted;
    const auto want = [&](std::uint64_t id) {
      const game::Object* object = next.state.find(id);
      if (object != nullptr && !object->spent && std::ranges::find(wanted, id, &radar::Navigator::Goal::id) == wanted.end()) wanted.push_back({id, object->at});
    };
    if (preferences.routes && self.present) {
      std::ranges::for_each(selection, want);
      std::ranges::for_each(goals, want);
    }
    if (navigator.step({.grid = camera.grid(), .player = self.at, .goals = wanted, .doors = next.state.doors}, look())) next.routes = navigator.routes();
  }

  bool attach() {
    Problem problem = engine::attach();
    next.attached = !problem;
    if (!next.attached && problem == attach_problem) return false;
    next.status = i18n::describe(problem, tr);
    platform::log(next.attached ? "attached to the game" : "engine: " + i18n::describe(problem, Translator{}));
    attach_problem = std::move(problem);
    if (!next.attached) views.publish(next);
    return next.attached;
  }

  void execute(const ui::Command& command) {
    using Kind = ui::Command::Kind;
    switch (command.kind) {
      case Kind::kPreferences:
        use(command.preferences);
        if (!save_preferences(preferences_file, preferences)) report(tr("problem.settings"));
        break;
      case Kind::kSelection: selection = command.selection; break;
      case Kind::kOpenLevel: open_level(command.level); break;
      case Kind::kJump: jump(command.object); break;
      case Kind::kJumpBack:
        if (story::can_jump(next.state) && jumper.jump_back({reader.world(), reader.player()}) == game::Jumper::Result::kDone) arrive(tr("jump.returned"));
        break;
    }
  }

  void jump(std::uint64_t id) {
    using Result = game::Jumper::Result;
    const game::Object* object = next.state.find(id);
    if (object == nullptr || !story::can_jump_to(next.state, *object)) return report(tr("jump.not_now"));
    if (camera.grid() == nullptr) return report(tr("jump.not_ready"));
    const std::string_view name = tr(game::info_of(object->thing).name);
    const Result result = jumper.jump({reader.world(), reader.player()}, next.state, *object, *camera.grid(), look());
    const engine::Vector at = engine::location_of(reader.player());
    platform::log(std::format("a jump to {} at {:.0f} {:.0f} {:.0f}: {}, the player is at {:.0f} {:.0f} {:.0f}", game::info_of(object->thing).class_name, object->at.x,
                              object->at.y, object->at.z, result == Result::kDone ? "done" : result == Result::kNoFloor ? "no floor" : "no room", at.x, at.y, at.z));
    if (result == Result::kDone) return arrive(tr("jump.done", name));
    report(tr("jump.no_place", name));
  }

  // The player wants to see the place, not the menu.
  void arrive(std::string_view line) {
    report(line);
    overlay.close_menu();
  }

  void open_level(game::Level level) {
    const game::LevelInfo* info = game::find_level(level);
    if (info == nullptr) return;
    platform::log(std::format("opening {}", info->map));
    report(tr("status.opening", tr(info->name)));
    engine::open_level(reader.world(), info->map);
  }

  void use(const ui::Preferences& chosen) {
    preferences = chosen;
    tr = Translator(preferences.language);
    cheats.set(preferences.cheats);
  }

  void report(std::string_view line) {
    next.status = line;
    ++next.status_number;
  }

  void request_tick() {
    const auto now = Clock::now();
    if (now - last_tick < (every_frame ? kFramePeriod : kTickPeriod)) return;
    last_tick = now;
    game_window.request_tick();
  }
};

Hub::Hub() : impl_(std::make_unique<Impl>()) {}
Hub::~Hub() = default;

bool Hub::start(std::function<void()> request_unload) {
  Impl& hub = *impl_;
  const ui::Preferences preferences = load_preferences(hub.preferences_file, {.language = platform::user_language()});
  hub.use(preferences);
  hub.marks.emplace();  // before the menu: the first use of ImGui must not happen on two threads at once
  hub.window.emplace([&hub](ui::Command command) { (void)hub.commands.push(std::move(command)); },
                     std::move(request_unload), preferences);
  hub.window->use_coat_painter(&platform::Overlay::paint_coat);
  if (!hub.game_window.attach([&hub] { hub.game_tick(); },
                              [&hub](unsigned message, unsigned long long w, long long l) {
                                return hub.overlay.handle_input(message, w, l);
                              })) {
    platform::log("ERROR: the window of the game was not found");
    return false;
  }
  const std::string problem = hub.overlay.start(
      hub.game_window.handle(), {.on_setup = [] { ui::Window::setup(); },
                                 .on_frame = [&hub] { hub.request_tick(); },
                                 .on_draw =
                                     [&hub] {
                                       hub.window->draw(hub.views.latest(), hub.sights.latest(), platform::Overlay::is_menu_open());
                                       platform::Overlay::set_menu_key(hub.window->menu_key());
                                     },
                                 .on_key = [&hub](int key) { hub.window->press(key); }});
  if (!problem.empty()) platform::log("ERROR: " + problem);
  return problem.empty();
}

// The cheats are taken off by the game thread: nobody else touches its objects. If the game hangs, wait a little
// and leave.
void Hub::stop() {
  constexpr int kMaxWaits = 100;
  impl_->close_requested = true;
  for (int i = 0; i < kMaxWaits && !impl_->closed; ++i) {
    impl_->game_window.request_tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  impl_->game_window.detach();
  // Frames with the bodies in coats are still on their way through the threads of the game.
  constexpr auto kLastFrames = std::chrono::milliseconds(200);
  std::this_thread::sleep_for(kLastFrames);
  impl_->overlay.stop();
  platform::log("the hub has stopped");
}

}  // namespace sos::app
