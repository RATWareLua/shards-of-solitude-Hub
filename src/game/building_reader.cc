#include "game/building_reader.hh"

#include <algorithm>
#include <optional>
#include <string>
#include <unordered_map>

#include "platform/process_memory.hh"

namespace sos::game {
namespace {

using engine::Address;
using engine::Vector;
using platform::read_or;

// Where a class keeps a field; a class without it is remembered as well. One look-up per class and not per actor.
class Offsets {
 public:
  explicit Offsets(std::string_view name) : name_(name) {}
  // The address of the field inside of the object, or 0.
  [[nodiscard]] Address of(Address object) {
    const Address type = engine::class_of(object);
    auto found = known_.find(type);
    if (found == known_.end()) {
      const auto property = engine::find_property(type, name_);
      found = known_.emplace(type, property ? property->offset : -1).first;
    }
    return found->second < 0 ? 0 : object + static_cast<Address>(found->second);
  }

 private:
  std::string_view name_;
  std::unordered_map<Address, std::int32_t> known_;
};

struct Mesh {
  std::string name;
  Vector origin;
  Vector extent;
};

Point point(const Vector& vector) { return {vector.x, vector.y, vector.z}; }

// Lives as long as one portion: classes and meshes may be unloaded between two ticks.
class PieceReader {
 public:
  std::optional<radar::Piece> read(Address actor) {
    const Address component = read_or<Address>(component_.of(actor), 0);
    if (component == 0 || read_or<Address>(parent_.of(component), 0) != 0) return std::nullopt;  // its place is told by another one
    const Address mesh = read_or<Address>(mesh_.of(component), 0);
    if (mesh == 0) return std::nullopt;
    const Mesh& shape = shape_of(mesh);
    struct Rotation {
      double pitch, yaw, roll;
    };
    const auto turn = read_or<Rotation>(rotation_.of(component), {});
    const radar::Piece piece = radar::piece_of(shape.name, {.at = point(read_or<Vector>(place_.of(component), {})),
                                                            .pitch = turn.pitch,
                                                            .yaw = turn.yaw,
                                                            .roll = turn.roll,
                                                            .scale = point(read_or<Vector>(scale_.of(component), {1, 1, 1})),
                                                            .origin = point(shape.origin),
                                                            .extent = point(shape.extent)});
    return piece.kind == radar::PieceKind::kOther ? std::nullopt : std::optional(piece);
  }

 private:
  const Mesh& shape_of(Address mesh) {
    const auto found = shapes_.find(mesh);
    if (found != shapes_.end()) return found->second;
    const Address bounds = bounds_.of(mesh);  // FBoxSphereBounds: the middle and half of the size
    return shapes_.emplace(mesh, Mesh{engine::object_name(mesh), read_or<Vector>(bounds, {}), read_or<Vector>(bounds + sizeof(Vector), {})}).first->second;
  }

  Offsets component_{"StaticMeshComponent"};
  Offsets parent_{"AttachParent"};
  Offsets mesh_{"StaticMesh"};
  Offsets place_{"RelativeLocation"};
  Offsets rotation_{"RelativeRotation"};
  Offsets scale_{"RelativeScale3D"};
  Offsets bounds_{"ExtendedBounds"};
  std::unordered_map<Address, Mesh> shapes_;
};

}  // namespace

void BuildingReader::start(Address world) {
  *this = {};
  for (const Address actor : engine::actors_of(engine::persistent_level(world))) actors_.push_back(engine::handle_of(actor));
}

bool BuildingReader::step() {
  constexpr std::size_t kPortion = 1500;
  const std::size_t end = std::min(next_ + kPortion, actors_.size());
  PieceReader reader;
  for (; next_ < end; ++next_) {
    if (!engine::is_alive(actors_[next_])) continue;
    if (const auto piece = reader.read(actors_[next_].object)) pieces_.push_back(*piece);
  }
  return next_ == actors_.size();
}

}  // namespace sos::game
