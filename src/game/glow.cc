#include "game/glow.hh"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include "engine/call.hh"
#include "engine/record.hh"
#include "engine/world.hh"
#include "platform/coat_layer.hh"
#include "platform/log.hh"
#include "platform/process_memory.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Call;
using engine::Record;

// Materials of the engine that are in the files of the game, made for meshes with bones too. The game itself uses them for
// nothing, so the pipelines that come out of them belong to the coats.
constexpr std::string_view kFolder = "/InterchangeAssets/gltf/MaterialInstances/";
constexpr std::string_view kCoat = "MI_Unlit_Blend_DS";
constexpr std::string_view kMark = "MI_Unlit_Blend";
// What the settings of the material are used for: see numbers_of.
constexpr std::string_view kNumbers = "BaseColorFactor";
constexpr std::string_view kPicture = "BaseColorTexture";
// What their common root has to allow while the coats are on. All of it is off in the game.
constexpr std::array<std::string_view, 3> kAllowed{
    "bDisableDepthTest",       // the engine draws a mesh behind walls as well
    "bUsedWithClothing",       // without these two it draws clothes and a face that moves
    "bUsedWithMorphTargets"};  // in a material of its own
// The pass right after the solid things: it always has the full size of the picture.
constexpr std::string_view kPass = "TranslucencyPass";
constexpr std::uint8_t kEarlyPass = 0;
constexpr std::uint8_t kPassOfGame = 1;

// Both the picture and its depth: with the depth alone there would be a black hole.
void let_draw(Address mesh, bool picture, bool depth) {
  const Record record(mesh);
  if (record.boolean("bRenderInMainPass") != picture) Call(mesh, "SetRenderInMainPass").with("bValue", picture).run();
  if (record.boolean("bRenderInDepthPass") != depth) Call(mesh, "SetRenderInDepthPass").with("bValue", depth).run();
}

bool allow_coats(const Record& root, bool on) {
  bool done = root.set_byte(kPass, on ? kEarlyPass : kPassOfGame);
  for (const std::string_view flag : kAllowed) done = root.set_boolean(flag, on) && done;
  return done;
}

// TSoftObjectPtr of UE 5.6: a weak pointer, the path in two names and an empty string.
struct SoftReference {
  std::uint64_t weak = 0;
  engine::Name package;
  engine::Name asset;
  engine::ArrayView rest;
};
static_assert(sizeof(SoftReference) == 40);

Address load_material(std::string_view asset) {
  Call call = Call::on_library("KismetSystemLibrary", "LoadAsset_Blocking");
  const std::string package = std::string(kFolder) + std::string(asset);
  call.with("Asset", SoftReference{.package = engine::make_name(package), .asset = engine::make_name(asset), .rest = {}});
  return call.run() ? call.result<Address>() : 0;
}

bool alive(const engine::Handle& handle) { return handle.object != 0 && engine::is_alive(handle); }

// Decoys and what is used up stay as they are.
bool shines(const Object& object, const Wardrobe& worn) {
  return !object.spent && !is_decoy(object) && wears_coat(object.thing) && worn[static_cast<std::size_t>(object.thing)];
}

// In some actors not every mesh is the thing: there are a nightstand, a lamp or a candle around it, or a door over it.
bool is_part(Thing thing, std::string_view mesh) {
  switch (thing) {
    case Thing::kNameLetter:
    case Thing::kDateLetter:
    case Thing::kNote:
    case Thing::kPictureLetter:
    case Thing::kPicture:
    case Thing::kPictureChest: return mesh == "SM_Painting";
    case Thing::kBrokenGlass: return mesh.starts_with("Glass_");
    default: return true;
  }
}

Address shape_of(Address mesh) {
  const Record record(mesh);
  const Address fixed = record.object("StaticMesh");
  return fixed != 0 ? fixed : record.object("SkinnedAsset");
}

bool is_seen(const Record& mesh) { return mesh.boolean("bVisible") && !mesh.boolean("bHiddenInGame"); }

// Shapes that only mark a zone and are not a part of the thing.
bool is_helper(Address shape) {
  const std::string name = engine::object_name(shape);
  return shape == 0 || name == "Cube" || name == "Sphere" || name == "SM_Water";
}

}  // namespace

void Glow::step(Address world, Address ghost, const State& state, const SightSettings& settings) {
  if (world == 0 || (!settings.ghost_coats.any() && !settings.item_coats.any())) {
    if (!bodies_.empty()) undo();
    return;
  }
  if (!load_materials()) return;
  follow_layer(world);
  for (Body& body : bodies_) body.wanted = false;
  if (settings.ghost_coats.any()) {
    if (ghost != 0) cover_ghost(ghost, Thing::kGhost);
    for (const Object& object : state.objects) {
      if (object.thing == Thing::kClone) cover_ghost(object.id, Thing::kClone);
    }
  }
  if (settings.item_coats.any()) {
    for (const Object& object : state.objects) {
      if (shines(object, settings.worn)) cover_actor(object.id, object.thing);
    }
  }
  for (Body& body : bodies_) {
    if (!body.wanted) strip(body);
  }
  std::erase_if(bodies_, [](const Body& body) { return !body.wanted; });

  // The light of her eyes; a friendly one has none, whatever eyes she has.
  const Eyes eyes = state.ghost.friendly ? Eyes::kPale : state.ghost.eyes;
  constexpr std::uint32_t kPeaceful = 0xFFDCE6;
  const std::uint32_t ghost_light = burn(eyes) ? color_of(glow_of(eyes)) : kPeaceful;
  const auto glows = [](const Coats& coats) { return coats.visible.material == Material::kNeon || coats.hidden.material == Material::kNeon; };
  shines_ = glows(settings.ghost_coats) || glows(settings.item_coats);
  choose_shapes(state, settings);
  constexpr int kTwinsPerStep = 8;  // a level has a hundred items, and a new mesh costs time
  int twins_left = kTwinsPerStep;
  for (Body& body : bodies_) {
    if (!alive(body.twin) && twins_left-- <= 0) continue;
    const bool item = body.thing != Thing::kGhost && body.thing != Thing::kClone;
    const std::uint32_t own = item ? info_of(body.thing).tint : body.thing == Thing::kClone ? color_of(glow_of(Eyes::kPink)) : ghost_light;
    dress(world, body, item ? settings.item_coats : settings.ghost_coats, own);
  }
}

// As a mesh a body is drawn with bigger triangles, and from far away with the biggest ones.
void Glow::choose_shapes(const State& state, const SightSettings& settings) {
  constexpr double kFarFrom = 1200;
  constexpr double kNearFrom = 1000;  // the gap keeps the shape from flickering between the two
  double nearest = std::numeric_limits<double>::max();
  const auto measure = [&](const Point& at) { nearest = std::min(nearest, std::hypot(at.x - state.player.at.x, at.y - state.player.at.y, at.z - state.player.at.z)); };
  if (state.ghost.present) measure(state.ghost.at);
  for (const Object& object : state.objects) {
    if (object.thing == Thing::kClone) measure(object.at);
  }
  far_ = nearest > (far_ ? kNearFrom : kFarFrom);
  const auto meshes = [](const Coats& coats, bool distant) {
    return platform::MeshCoats{.open = coats.visible.material == Material::kMesh, .hidden = coats.hidden.material == Material::kMesh, .distant = distant};
  };
  platform::show_as_mesh(meshes(settings.ghost_coats, far_), meshes(settings.item_coats, false));
}

void Glow::show(const engine::Canvas& canvas) {
  if (bodies_.empty() || !alive(key_) || !canvas.valid()) return;
  shown_ = std::chrono::steady_clock::now();
  const auto corner = [&](double x, double y) {
    return engine::CanvasCorner{.x = x * canvas.width(), .y = y * canvas.height(), .u = x, .v = y, .red = shines_ ? 1.0F : 0.0F, .green = 0, .blue = 0, .alpha = 1};
  };
  const std::array corners{corner(0, 0), corner(1, 0), corner(1, 1), corner(0, 0), corner(1, 1), corner(0, 1)};
  canvas.draw(key_.object, corners, engine::Mixing::kOnlyDarken);
}

void Glow::undo() {
  for (Body& body : bodies_) strip(body);
  if (alive(root_)) allow_coats(Record(root_.object), false);
  change_level();
}

void Glow::change_level() {
  bodies_.clear();
  paints_ = {};
  coat_ = mark_ = root_ = key_ = {};
  missing_ = false;
}

bool Glow::load_materials() {
  if (missing_) return false;
  if (alive(coat_) && alive(mark_) && alive(root_)) return true;
  const Address coat = load_material(kCoat);
  const Address mark = load_material(kMark);
  const Address root = Record(coat).object("Parent");
  missing_ = coat == 0 || mark == 0 || root == 0 || engine::class_name(root) != "Material" || Record(mark).object("Parent") != root || !allow_coats(Record(root), true);
  platform::log(missing_ ? "ERROR: the coats: the game has no such materials" : "the coats: the materials are ready");
  if (missing_) return false;
  coat_ = engine::handle_of(coat);
  mark_ = engine::handle_of(mark);
  root_ = engine::handle_of(root);
  return true;
}

// The texture is made after the layer, and the paints hold it: nobody else in the game knows it.
void Glow::follow_layer(Address world) {
  const auto size = platform::coat_layer_wanted();
  if (size && !platform::make_coat_layer(*size)) return;
  if (!platform::has_coat_layer() || (!size && alive(key_))) return;
  constexpr platform::LayerSize kKey = platform::kLayerKey;
  const std::vector<std::uint8_t> white(static_cast<std::size_t>(kKey.width) * kKey.height * 4, 255);
  const Address made = engine::import_texture(world, white, kKey.width, kKey.height);
  key_ = made == 0 ? engine::Handle{} : engine::handle_of(made);
  for (Paint& paint : paints_) paint.has_key = false;
}

Address Glow::paint(Address world, Thing thing, const Numbers& numbers) {
  Paint& paint = paints_[static_cast<std::size_t>(thing)];
  if (!alive(paint.material)) {
    Call create = Call::on_library("KismetMaterialLibrary", "CreateDynamicMaterialInstance");
    create.with("WorldContextObject", world).with("Parent", coat_.object);
    const Address made = create.run() ? create.result<Address>() : 0;
    if (made == 0) return 0;
    paint = {.material = engine::handle_of(made), .numbers = {.x = -1}};
  }
  if (!paint.has_key && alive(key_)) {
    paint.has_key = Call(paint.material.object, "SetTextureParameterValue").with("ParameterName", engine::make_name(kPicture)).with("Value", key_.object).run();
  }
  if (paint.numbers != numbers && Call(paint.material.object, "SetVectorParameterValue").with("ParameterName", engine::make_name(kNumbers)).with("Value", numbers).run()) {
    paint.numbers = numbers;
  }
  return paint.material.object;
}

void Glow::cover(Address owner, Address mesh, Thing thing) {
  if (mesh == 0) return;
  // Our own twin is among the parts of the actor too. A twin of it would stay in the air when the game hides the thing.
  if (std::ranges::any_of(bodies_, [&](const Body& body) { return body.twin.object == mesh && alive(body.twin); })) return;
  const Record record(mesh);
  if (!is_seen(record)) return;
  const auto known = std::ranges::find_if(bodies_, [&](const Body& body) { return body.mesh.object == mesh; });
  if (known != bodies_.end() && alive(known->mesh)) {
    known->wanted = true;
    return;
  }
  if (known != bodies_.end()) bodies_.erase(known);
  bodies_.push_back({.mesh = engine::handle_of(mesh), .owner = owner, .thing = thing, .drawn = record.boolean("bRenderInMainPass"), .deep = record.boolean("bRenderInDepthPass"), .cloth = record.real("ClothBlendWeight"), .twin = {}});
}

// Her body and what she holds: a knife or a machete is an actor of its own on her mesh. The other shapes around her stay as they are.
void Glow::cover_ghost(Address ghost, Thing thing) {
  constexpr std::int32_t kMaxChildren = 32;
  const Address mesh = Record(ghost).object("Mesh");
  cover(ghost, mesh, thing);
  for (std::int32_t i = 0; mesh != 0 && i < kMaxChildren; ++i) {
    const Address child = Record(mesh).element("AttachChildren", i);
    if (child == 0) break;
    const Address owner = engine::outer_of(child);
    if (owner != ghost && owner != 0) cover_actor(owner, thing);
  }
}

void Glow::cover_actor(Address actor, Thing thing) {
  bool known = false;
  for (Body& body : bodies_) {
    if (body.owner != actor || !alive(body.mesh) || !is_seen(Record(body.mesh.object))) continue;
    known = body.wanted = true;
  }
  if (known) return;
  constexpr std::int32_t kMaxComponents = 64;
  const auto list = engine::find_property(engine::class_of(actor), "BlueprintCreatedComponents");
  if (!list) return;
  const auto view = platform::read_or<engine::ArrayView>(actor + static_cast<Address>(list->offset), {});
  static const Address type = engine::find_class("MeshComponent");
  for (std::int32_t i = 0; i < std::min(view.count, kMaxComponents); ++i) {
    const auto component = platform::read_or<Address>(view.data + static_cast<Address>(i) * sizeof(Address), 0);
    if (component == 0 || type == 0 || !engine::inherits_from(engine::class_of(component), type)) continue;
    if (!is_part(thing, engine::object_name(component))) continue;
    if (is_helper(shape_of(component))) continue;
    cover(actor, component, thing);
  }
}

void Glow::dress(Address world, Body& body, const Coats& coats, std::uint32_t own) {
  const Address coat = paint(world, body.thing, numbers_of(coats, own));
  if (coat == 0) return;
  const Address mesh = body.mesh.object;
  // A costume from the wardrobe is another model on the same mesh.
  const Address shape = shape_of(mesh);
  if (alive(body.twin) && body.shape != shape) remove_twin(body);
  if (!alive(body.twin)) {
    const Address twin = make_twin(body, coat);
    if (twin == 0) {
      let_draw(mesh, body.drawn, body.deep);
      return;
    }
    body.twin = engine::handle_of(twin);
    body.shape = shape;
  }
  // The game may stop drawing its canvas, and the layer with it. Better the body of the game than none.
  constexpr auto kLate = std::chrono::milliseconds(500);
  const bool shown = std::chrono::steady_clock::now() - shown_ < kLate;
  const bool seen = !shown || lies_on_body(coats.visible.material) || coats.visible.material == Material::kNone;
  let_draw(mesh, body.drawn && seen, body.deep && seen);
  // The twin has no wind in its clothes, so for this time she has none either: otherwise they would stick out of the coat.
  Record(mesh).set_real("ClothBlendWeight", 0);
}

Address Glow::make_twin(const Body& body, Address paint) const {
  const Record mesh(body.mesh.object);
  const Address fixed = mesh.object("StaticMesh");
  const Address skinned = fixed != 0 ? 0 : mesh.object("SkinnedAsset");
  const Address type = engine::find_class(fixed != 0 ? "StaticMeshComponent" : "SkeletalMeshComponent");
  if (type == 0 || (fixed == 0 && skinned == 0)) return 0;
  Call add(body.owner, "AddComponentByClass");
  add.with("Class", type).with("bManualAttachment", false).with("RelativeTransform", engine::Transform{}).with("bDeferredFinish", true);
  const Address twin = add.run() ? add.result<Address>() : 0;
  if (twin == 0) return 0;
  // Nothing in the game may notice it: it touches nobody, throws no shadow and is in no picture but that of the player.
  Call(twin, "SetCollisionEnabled").with("NewType", std::uint8_t{0}).run();
  Call(twin, "SetCastShadow").with("NewCastShadow", false).run();
  const Record record(twin);
  record.set_boolean("bNeverDistanceCull", true);
  record.set_boolean("bHiddenInSceneCapture", true);
  record.set_boolean("bUseAttachParentBound", true);
  record.set_boolean("bDisableClothSimulation", true);
  record.set_real("ClothBlendWeight", 0);
  if (fixed != 0) {
    Call(twin, "SetStaticMesh").with("NewMesh", fixed).run();
  } else {
    Call(twin, "SetSkeletalMeshAsset").with("NewMesh", skinned).run();
  }
  Call count(twin, "GetNumMaterials");
  constexpr std::int32_t kMaxSlots = 32;
  const std::int32_t slots = count.run() ? std::min(count.result<std::int32_t>(), kMaxSlots) : 0;
  for (std::int32_t slot = 0; slot < slots; ++slot) Call(twin, "SetMaterial").with("ElementIndex", slot).with("Material", paint).run();
  Call(twin, "SetOverlayMaterial").with("NewOverlayMaterial", mark_.object).run();
  Call(body.owner, "FinishAddComponent").with("Component", twin).with("bManualAttachment", false).with("RelativeTransform", engine::Transform{}).run();
  constexpr std::uint8_t kSnapToTarget = 2;
  Call attach(twin, "K2_AttachToComponent");
  attach.with("Parent", body.mesh.object).with("LocationRule", kSnapToTarget).with("RotationRule", kSnapToTarget).with("ScaleRule", kSnapToTarget);
  attach.with("bWeldSimulatedBodies", false).run();
  if (skinned != 0) Call(twin, "SetLeaderPoseComponent").with("NewLeaderBoneComponent", body.mesh.object).run();  // she moves, it follows
  return twin;
}

void Glow::remove_twin(Body& body) {
  if (alive(body.twin)) Call(body.twin.object, "K2_DestroyComponent").with("Object", body.owner).run();
  body.twin = {};  // the engine keeps what is destroyed among its objects until the next cleaning of its memory
}

void Glow::strip(Body& body) {
  remove_twin(body);
  if (!alive(body.mesh)) return;
  const Address mesh = body.mesh.object;
  let_draw(mesh, body.drawn, body.deep);
  Record(mesh).set_real("ClothBlendWeight", body.cloth);
}

}  // namespace sos::game
