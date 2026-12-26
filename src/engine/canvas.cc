#include "engine/canvas.hh"

#include <cstring>
#include <vector>

#include "engine/call.hh"
#include "engine/layout.hh"
#include "engine/record.hh"
#include "platform/process_memory.hh"
#include "util/png.hh"

namespace sos::engine {
namespace {

constexpr std::string_view kSpareField = "GradientTexture0";

// FCanvasTriangleItem of the engine.
struct TriangleItem {
  Address functions = 0;
  double x = 0;
  double y = 0;
  std::uint32_t depth = 0;
  std::uint32_t blend = 0;
  std::uint8_t frozen = 0;
  std::uint64_t batch = 0;
  float color[4]{1, 1, 1, 1};
  Address texture = 0;     // FTexture
  Address material = 0;
  Address parameters = 0;
  ArrayView triangles;     // FCanvasUVTri: three corners each; the canvas copies them
};
static_assert(sizeof(TriangleItem) == 0x68);
static_assert(offsetof(TriangleItem, blend) == 0x1C && offsetof(TriangleItem, color) == 0x30 && offsetof(TriangleItem, texture) == 0x40 &&
              offsetof(TriangleItem, triangles) == 0x58);

using DrawItem = void (*)(void* item, Address canvas);

// The function of the known build, checked through the table of the class.
DrawItem known_draw() {
  const Address base = platform::main_module().base;
  const Address found = platform::read_or<Address>(base + layout::kTriangleItemTableRva + layout::kTriangleItemDrawIndex * sizeof(Address), 0);
  return found == base + layout::kTriangleItemDrawRva ? reinterpret_cast<DrawItem>(found) : nullptr;
}

}  // namespace

Canvas::Canvas(Address object) : object_(object) {
  constexpr int kMostPixels = 16384;
  if (object == 0 || class_name(object) != "Canvas") return;
  const Record record(object);
  width_ = record.integer("SizeX");
  height_ = record.integer("SizeY");
  if (width_ <= 0 || height_ <= 0 || width_ > kMostPixels || height_ > kMostPixels) return;
  target_ = platform::read_or<Address>(object + layout::kCanvasTarget, 0);
}

void Canvas::draw(Address texture, std::span<const CanvasCorner> corners, Mixing mixing) const {
  static const DrawItem draw_item = known_draw();
  const Address resource = texture == 0 ? 0 : platform::read_or<Address>(texture + layout::kTextureResource, 0);
  const auto triangles = static_cast<std::int32_t>(corners.size() / 3);
  if (!valid() || draw_item == nullptr || resource == 0 || triangles == 0) return;
  TriangleItem item;
  item.functions = platform::main_module().base + layout::kTriangleItemTableRva;
  item.blend = static_cast<std::uint32_t>(mixing);
  item.texture = resource;
  item.triangles = {reinterpret_cast<Address>(corners.data()), triangles, triangles};
  draw_item(&item, target_);
}

Address find_scene_canvas() { return find_object("Canvas", "CanvasObject"); }

Address import_texture(Address world, std::span<const std::uint8_t> pixels, std::uint32_t width, std::uint32_t height) {
  const std::vector<std::uint8_t> file = util::encode_png(pixels, width, height);
  if (world == 0 || file.empty()) return 0;
  const auto size = static_cast<std::int32_t>(file.size());
  Call import = Call::on_library("KismetRenderingLibrary", "ImportBufferAsTexture2D");
  import.with("WorldContextObject", world).with("Buffer", ArrayView{reinterpret_cast<Address>(file.data()), size, size});
  return import.run() ? import.result<Address>() : 0;
}

void TextureKeeper::keep(Address canvas, Address texture) {
  Record record(canvas);
  if (canvas_.object != canvas) {
    release();
    canvas_ = handle_of(canvas);
    original_ = record.object(kSpareField);
  }
  texture_ = record.set_object(kSpareField, texture) ? handle_of(texture) : Handle{};
}

Address TextureKeeper::texture() const { return texture_.object != 0 && is_alive(texture_) ? texture_.object : 0; }

void TextureKeeper::release() {
  if (canvas_.object != 0 && is_alive(canvas_)) (void)Record(canvas_.object).set_object(kSpareField, original_);
  canvas_ = texture_ = {};
  original_ = 0;
}

}  // namespace sos::engine
