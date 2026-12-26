#include "game/map_camera.hh"

#include <algorithm>
#include <array>
#include <format>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "engine/call.hh"
#include "engine/layout.hh"
#include "engine/record.hh"
#include "engine/world.hh"
#include "game/nav_mesh_reader.hh"
#include "platform/log.hh"
#include "platform/process_memory.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Call;
using engine::Record;
using engine::Transform;

constexpr int kSettleTicks = 25;  // the level streams its textures in after it opens
// Just under the ceiling of each storey: everything above the camera is not in the picture.
constexpr std::array<double, radar::kStoreys> kCameraHeight{250, 480, 900};
constexpr std::size_t kTileSize = static_cast<std::size_t>(radar::kTilePixels) * radar::kTilePixels;

Transform looking_down(double x, double y, double z) {
  constexpr double kHalf = 1 / std::numbers::sqrt2;
  Transform transform;
  transform.rotation[1] = kHalf;  // the pitch of -90 degrees: the top of the picture is +X, the right is +Y
  transform.rotation[3] = kHalf;
  transform.place[0] = x;
  transform.place[1] = y;
  transform.place[2] = z;
  return transform;
}

Address spawn_camera(Address world, const Transform& where) {
  const Address type = engine::find_class("SceneCapture2D");
  if (type == 0) return 0;
  Call begin = Call::on_library("GameplayStatics", "BeginDeferredActorSpawnFromClass");
  begin.with("WorldContextObject", world).with("ActorClass", type).with("SpawnTransform", where);
  begin.with("CollisionHandlingOverride", std::uint8_t{1});  // always spawn
  if (!begin.run()) return 0;
  const auto actor = begin.result<Address>();
  if (actor == 0) return 0;
  Call::on_library("GameplayStatics", "FinishSpawningActor").with("Actor", actor).with("SpawnTransform", where).run();
  return actor;
}

// FEngineShowFlagsSetting: a name and a switch.
struct ShowFlag {
  engine::ArrayView name;
  bool enabled = false;
};
static_assert(sizeof(ShowFlag) == 24);

// The photo needs the colours of the surfaces and nothing else: all the work on light and air is left out.
void leave_out_the_light(Address lens) {
  constexpr std::array kNeedless{std::wstring_view(L"DynamicShadows"), std::wstring_view(L"ContactShadows"), std::wstring_view(L"CapsuleShadows"),
                                 std::wstring_view(L"GlobalIllumination"), std::wstring_view(L"LumenGlobalIllumination"), std::wstring_view(L"LumenReflections"),
                                 std::wstring_view(L"AmbientOcclusion"), std::wstring_view(L"ScreenSpaceAO"), std::wstring_view(L"DistanceFieldAO"),
                                 std::wstring_view(L"ScreenSpaceReflections"), std::wstring_view(L"ReflectionEnvironment"), std::wstring_view(L"SkyLighting"),
                                 std::wstring_view(L"VolumetricFog"), std::wstring_view(L"Fog"), std::wstring_view(L"Atmosphere"), std::wstring_view(L"Cloud"),
                                 std::wstring_view(L"LightShafts"), std::wstring_view(L"Particles"), std::wstring_view(L"Translucency"),
                                 std::wstring_view(L"Bloom"), std::wstring_view(L"MotionBlur"), std::wstring_view(L"DepthOfField")};
  std::array<ShowFlag, kNeedless.size()> flags;
  for (std::size_t i = 0; i < flags.size(); ++i) {
    const auto length = static_cast<std::int32_t>(kNeedless[i].size() + 1);  // literals: the zero is behind the name
    flags[i].name = {reinterpret_cast<Address>(kNeedless[i].data()), length, length};
  }
  const auto count = static_cast<std::int32_t>(flags.size());
  Call(lens, "SetShowFlagSettings").with("InShowFlagSettings", engine::ArrayView{reinterpret_cast<Address>(flags.data()), count, count}).run();
}

// Whoever walks and whatever can be taken has its sign on the map and must not stay in the photo.
void leave_out(Address lens, Address actor) {
  if (actor != 0) Call(lens, "HideActorComponents").with("InActor", actor).with("bIncludeFromChildActors", true).run();
}

}  // namespace

void MapCamera::change_level() {
  background_.wait();
  work_ = {};  // the camera is gone together with its level
}

bool MapCamera::step(Address world, const State& state) {
  switch (work_.stage) {
    case Stage::kWait: {
      const LevelInfo* level = find_level(state.level);
      if (world != 0 && level != nullptr && level->playable && state.player.present && ++work_.ticks >= kSettleTicks) {
        work_.building.start(world);
        work_.stage = Stage::kRead;
      }
      return false;
    }
    case Stage::kRead:
      if (work_.building.step()) work_.stage = Stage::kPlan;
      return false;
    case Stage::kPlan: work_.stage = make_plan(world, state) ? Stage::kDraw : Stage::kDone; return false;
    case Stage::kDraw:
      if (background_.busy()) return false;
      publish();
      if (work_.drawing->shots.empty()) {
        platform::log("the map: all photos are from the last visit");
        work_.stage = Stage::kDone;
      } else if (set_up(world, state)) {
        work_.stage = Stage::kPhotograph;
      } else {
        platform::log("the map: the camera could not be set up");  // the plan alone is a map too
        work_.stage = Stage::kDone;
      }
      return true;
    case Stage::kPhotograph: photograph(world); return false;
    case Stage::kPaint:
      if (background_.busy()) return false;
      publish();
      work_.stage = Stage::kDone;
      platform::log(std::format("the map: {} photos, {} of them new", work_.drawing->photos.size(), work_.next));
      return true;
    case Stage::kDone: work_.drawing = nullptr; return false;
  }
  return false;
}

bool MapCamera::make_plan(Address world, const State& state) {
  auto mesh = read_nav_mesh(world);
  if (!mesh) {
    platform::log("the map: the navigation mesh could not be read");
    return false;
  }
  std::vector<Point> landmarks{state.player.at};
  for (const Object& object : state.objects) landmarks.push_back(object.at);
  work_.drawing = std::make_shared<Drawing>();
  work_.drawing->file = platform::data_directory() / "maps" / (state.map + ".photos");
  background_.start([drawing = work_.drawing, mesh = std::move(*mesh), landmarks = std::move(landmarks), pieces = work_.building.take(), doors = state.doors] {
    drawing->plan = std::make_shared<const radar::LevelPlan>(radar::make_plan(mesh, landmarks, pieces, doors));
    drawing->doorways = std::make_shared<const radar::Doorways>(mesh);
    drawing->grid = std::make_shared<const radar::PathGrid>(mesh);
    (void)drawing->photos.load(drawing->file, engine::layout::kTimestamp);  // none on the first visit
    drawing->floors = radar::paint_level(*drawing->plan, drawing->photos);
    drawing->shots = radar::missing_shots(*drawing->plan, drawing->floors, drawing->photos);
  });
  return true;
}

void MapCamera::publish() {
  work_.plan = work_.drawing->plan;
  work_.doorways = work_.drawing->doorways;
  work_.grid = work_.drawing->grid;
  work_.floors = std::make_shared<const std::vector<radar::FloorMap>>(std::move(work_.drawing->floors));
}

void MapCamera::photograph(Address world) {
  constexpr int kRest = 14;  // times as long as the photo itself: the game is held up less than a tenth of the time
  constexpr Clock::duration kShortest = std::chrono::milliseconds(200);
  constexpr Clock::duration kLongest = std::chrono::milliseconds(2000);
  const auto start = Clock::now();
  if (start < work_.rest_until) return;
  const std::vector<radar::Shot>& shots = work_.drawing->shots;
  const bool taken = work_.next < shots.size() && take(world, shots[work_.next]);
  if (taken) {
    const auto end = Clock::now();
    work_.rest_until = end + std::clamp((end - start) * kRest, kShortest, kLongest);
    if (++work_.next < shots.size()) return;
  } else {
    platform::log(std::format("the map: photo {} was not taken", work_.next));  // what there is gets painted
  }
  remove_camera();
  paint();
}

void MapCamera::paint() {
  work_.stage = Stage::kPaint;
  background_.start([drawing = work_.drawing] {
    drawing->floors = radar::paint_level(*drawing->plan, drawing->photos);
    if (!drawing->photos.save(drawing->file, engine::layout::kTimestamp)) platform::log("the map: the photos could not be saved");
  });
}

bool MapCamera::set_up(Address world, const State& state) {
  const Address camera = spawn_camera(world, looking_down(0, 0, kCameraHeight[0]));
  if (camera == 0) return false;
  work_.camera = engine::handle_of(camera);
  const Record lens(Record(camera).object("CaptureComponent2D"));
  constexpr std::uint8_t kOrthographic = 1;
  constexpr std::uint8_t kBaseColor = 7;  // colours without light: a dark level is readable as well
  const bool ready = lens.valid() && lens.set_byte("ProjectionType", kOrthographic) && lens.set_byte("CaptureSource", kBaseColor) &&
                     lens.set_real("OrthoWidth", radar::kTileSide) && lens.set_boolean("bCaptureEveryFrame", false) &&
                     lens.set_boolean("bCaptureOnMovement", false) && lens.set_boolean("bAutoCalculateOrthoPlanes", false) &&
                     lens.set_boolean("bUpdateOrthoPlanes", false) && lens.set_boolean("bVisible", true);
  if (!ready) {
    remove_camera();
    return false;
  }
  leave_out_the_light(lens.address());
  leave_out(lens.address(), engine::player_character(world));
  for (const Object& object : state.objects) {
    if (info_of(object.thing).group != Group::kPlace) leave_out(lens.address(), object.id);
  }
  return true;
}

// The texture lives only inside this call. The engine crashes when it captures into a texture whose resource is gone,
// and between two ticks its garbage collector may take the resource away.
bool MapCamera::take(Address world, const radar::Shot& shot) {
  if (!engine::is_alive(work_.camera)) return false;
  const Address camera = work_.camera.object;
  const Record lens(Record(camera).object("CaptureComponent2D"));
  constexpr std::uint8_t kRgba8 = 2;
  Call create = Call::on_library("KismetRenderingLibrary", "CreateRenderTarget2D");
  create.with("WorldContextObject", world).with("Width", std::int32_t{radar::kTilePixels}).with("Height", std::int32_t{radar::kTilePixels});
  create.with("Format", kRgba8);
  if (!lens.valid() || !create.run()) return false;
  const auto target = create.result<Address>();
  if (target == 0) return false;

  const double height = kCameraHeight[static_cast<std::size_t>(shot.place.storey)];
  Call(camera, "K2_SetActorLocation").with("NewLocation", engine::Vector{shot.middle.x, shot.middle.y, height}).with("bTeleport", true).run();
  Call read = Call::on_library("KismetRenderingLibrary", "ReadRenderTarget");
  read.with("WorldContextObject", world).with("TextureRenderTarget", target).with("OutSamples", pixels_);
  const bool taken = lens.set_object("TextureTarget", target) && Call(lens.address(), "CaptureScene").run() && read.run();
  if (taken) pixels_ = read.result<engine::ArrayView>("OutSamples");
  lens.set_object("TextureTarget", 0);
  Call::on_library("KismetRenderingLibrary", "ReleaseRenderTarget2D").with("TextureRenderTarget", target).run();

  std::vector<std::uint32_t> raw(kTileSize);
  if (!taken || pixels_.data == 0 || static_cast<std::size_t>(pixels_.count) != raw.size()) return false;
  if (!platform::read_bytes(pixels_.data, raw.data(), raw.size() * sizeof(std::uint32_t))) return false;
  radar::Photos::Tile tile(raw.size());
  std::ranges::transform(raw, tile.begin(), radar::brightness_of);
  work_.drawing->photos.put(shot.place, std::move(tile));
  return true;
}

void MapCamera::remove_camera() {
  if (engine::is_alive(work_.camera)) Call(work_.camera.object, "K2_DestroyActor").run();
  work_.camera = {};
}

void MapCamera::stop() {
  background_.wait();
  remove_camera();
}

}  // namespace sos::game
