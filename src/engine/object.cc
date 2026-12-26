#include "engine/object.hh"

#include <algorithm>
#include <format>
#include <unordered_map>

#include "engine/layout.hh"
#include "platform/process_memory.hh"
#include "platform/unicode.hh"

namespace sos::engine {
namespace {

using platform::read_or;

constexpr int kMaxInheritance = 64;
constexpr int kMaxProperties = 1024;
constexpr int kMaxFunctions = 2048;
constexpr std::uint32_t kMaxObjects = 4'000'000;

struct Session {
  Address base = 0;
  std::unordered_map<std::uint32_t, std::string> names;
  std::unordered_map<std::string, Address> classes;
  std::unordered_map<Address, std::vector<Property>> properties;
  std::unordered_map<std::string, LibraryFunction> library;  // by "class.function"
};

// Touched by the game thread only, hence no locks.
Session& session() {
  static Session instance;
  return instance;
}

std::string load_name(std::uint32_t index) {
  const Address block =
      read_or<Address>(session().base + layout::kNamePoolRva + layout::kNameBlocks + (index >> 16) * 8ULL, 0);
  if (block == 0) return {};
  const Address entry = block + (index & 0xFFFFU) * 2ULL;
  const auto header = read_or<std::uint16_t>(entry, 0);
  const std::size_t length = header >> 6;
  if (length == 0) return {};
  if ((header & 1U) != 0) {
    std::wstring wide(length, L'\0');
    return platform::read_bytes(entry + 2, wide.data(), length * sizeof(wchar_t)) ? platform::to_utf8(wide)
                                                                                  : std::string{};
  }
  std::string narrow(length, '\0');
  return platform::read_bytes(entry + 2, narrow.data(), length) ? narrow : std::string{};
}

template <typename Visitor>
void for_each_object(Visitor&& visit) {
  const Address array = session().base + layout::kObjectArrayRva;
  const Address chunks = read_or<Address>(array, 0);
  const auto count = std::min(read_or<std::uint32_t>(array + layout::kObjectCount, 0), kMaxObjects);
  for (std::uint32_t first = 0; first < count; first += layout::kObjectsPerChunk) {
    const Address chunk_address = read_or<Address>(chunks + first / layout::kObjectsPerChunk * 8ULL, 0);
    const std::uint32_t in_chunk = std::min(layout::kObjectsPerChunk, count - first);
    for (std::uint32_t i = 0; i < in_chunk; ++i) {
      const auto object = read_or<Address>(chunk_address + i * layout::kObjectItemSize + layout::kObjectItemPointer, 0);
      if (object != 0 && !visit(object)) return;
    }
  }
}

// A cell of the object table, or 0 if the index is out of the table.
Address object_item(std::uint32_t index) {
  const Address array = session().base + layout::kObjectArrayRva;
  if (index >= read_or<std::uint32_t>(array + layout::kObjectCount, 0)) return 0;
  const Address chunk = read_or<Address>(read_or<Address>(array, 0) + index / layout::kObjectsPerChunk * 8ULL, 0);
  return chunk == 0 ? 0 : chunk + index % layout::kObjectsPerChunk * layout::kObjectItemSize;
}

bool inherits(Address type, Address wanted) {
  for (int depth = 0; type != 0 && depth < kMaxInheritance; ++depth) {
    if (type == wanted) return true;
    type = read_or<Address>(type + layout::kStructSuper, 0);
  }
  return false;
}

}  // namespace

std::string to_string(Name name) {
  auto& names = session().names;
  auto found = names.find(name.index);
  if (found == names.end()) found = names.emplace(name.index, load_name(name.index)).first;
  return name.number == 0 ? found->second : std::format("{}_{}", found->second, name.number - 1);
}

std::string object_name(Address object) {
  return object == 0 ? std::string{} : to_string(read_or<Name>(object + layout::kObjectName, {}));
}

Address class_of(Address object) { return read_or<Address>(object + layout::kObjectClass, 0); }
Address outer_of(Address object) { return read_or<Address>(object + layout::kObjectOuter, 0); }
Handle handle_of(Address object) { return {object, read_or<std::uint32_t>(object + layout::kObjectIndex, 0)}; }

bool is_alive(Handle handle) {
  return handle.object != 0 && read_or<Address>(object_item(handle.index) + layout::kObjectItemPointer, 0) == handle.object;
}

std::string class_name(Address object) { return object_name(class_of(object)); }

bool inherits_from(Address type, Address base) { return base != 0 && inherits(type, base); }

Address find_class(std::string_view name) {
  auto& classes = session().classes;
  const std::string key(name);
  if (const auto found = classes.find(key); found != classes.end() && object_name(found->second) == name) {
    return found->second;
  }
  Address result = 0;
  for_each_object([&](Address object) {
    const std::string meta = class_name(object);
    const bool is_type = meta == "Class" || meta == "ScriptStruct" || meta == "BlueprintGeneratedClass" ||
                         meta == "WidgetBlueprintGeneratedClass";
    if (is_type && object_name(object) == name) result = object;
    return result == 0;
  });
  if (result != 0) classes[key] = result;
  return result;
}

Address find_object(std::string_view type, std::string_view name) {
  Address result = 0;
  for_each_object([&](Address object) {
    if (object_name(object) == name && class_name(object) == type) result = object;
    return result == 0;
  });
  return result;
}

namespace {

Property describe_property(Address property) {
  const Address field_class = read_or<Address>(property + layout::kPropertyClass, 0);
  return {.name = to_string(read_or<Name>(property + layout::kPropertyName, {})),
          .type = to_string(read_or<Name>(field_class + layout::kFieldClassName, {})),
          .address = property,
          .offset = read_or<std::int32_t>(property + layout::kPropertyOffset, 0),
          .size = read_or<std::int32_t>(property + layout::kPropertyElementSize, 0)};
}

}  // namespace

const std::vector<Property>& properties_of(Address struct_type) {
  auto& cache = session().properties;
  if (const auto found = cache.find(struct_type); found != cache.end()) return found->second;
  std::vector<Property> result;
  Address type = struct_type;
  for (int depth = 0; type != 0 && depth < kMaxInheritance; ++depth) {
    Address property = read_or<Address>(type + layout::kStructProperties, 0);
    for (int i = 0; property != 0 && i < kMaxProperties; ++i) {
      result.push_back(describe_property(property));
      property = read_or<Address>(property + layout::kPropertyNext, 0);
    }
    type = read_or<Address>(type + layout::kStructSuper, 0);
  }
  return cache.emplace(struct_type, std::move(result)).first->second;
}

std::optional<Property> find_property(Address struct_type, std::string_view name) {
  const auto& all = properties_of(struct_type);
  const auto found = std::ranges::find(all, name, &Property::name);
  return found == all.end() ? std::nullopt : std::optional(*found);
}

Address find_function(Address class_type, std::string_view name) {
  Address type = class_type;
  for (int depth = 0; type != 0 && depth < kMaxInheritance; ++depth) {
    Address field = read_or<Address>(type + layout::kStructChildren, 0);
    for (int i = 0; field != 0 && i < kMaxFunctions; ++i) {
      if (object_name(field) == name) return field;
      field = read_or<Address>(field + layout::kFieldNext, 0);
    }
    type = read_or<Address>(type + layout::kStructSuper, 0);
  }
  return 0;
}

Address default_object(Address class_type) { return read_or<Address>(class_type + layout::kClassDefaultObject, 0); }

LibraryFunction find_library_function(std::string_view class_name, std::string_view function) {
  auto& library = session().library;
  std::string key;
  key.reserve(class_name.size() + function.size() + 1);
  key.append(class_name).append(1, '.').append(function);
  if (const auto found = library.find(key); found != library.end()) return found->second;
  const Address type = find_class(class_name);
  const LibraryFunction result{type == 0 ? 0 : default_object(type), type == 0 ? 0 : find_function(type, function)};
  if (result.object != 0 && result.function != 0) library.emplace(std::move(key), result);
  return result;
}

void process_event(Address object, Address function, void* parameters) {
  using ProcessEvent = void (*)(Address, Address, void*);
  reinterpret_cast<ProcessEvent>(session().base + layout::kProcessEventRva)(object, function, parameters);
}

i18n::Problem attach() {
  const auto module = platform::main_module();
  if (module.image_size != layout::kImageSize || module.timestamp != layout::kTimestamp) {
    return {"problem.build", std::format("{:#x}, {:#x}", module.image_size, module.timestamp)};
  }
  session() = {};
  session().base = module.base;
  if (to_string({0, 0}) != "None") return {"problem.names"};
  if (find_class("GameplayStatics") == 0) return {"problem.classes"};
  // With a wrong layout every field of the game would silently read as empty.
  constexpr struct {
    std::string_view name;
    std::string_view type;
    std::int32_t size;
  } kKnown[] = {{"bCanBeDamaged", "BoolProperty", 1}, {"CustomTimeDilation", "FloatProperty", 4}, {"Owner", "ObjectProperty", 8}};
  const Address actor = find_class("Actor");
  for (const auto& known : kKnown) {
    const auto property = find_property(actor, known.name);
    if (!property || property->type != known.type || property->size != known.size) {
      return {"problem.fields", std::format("{}: {}", known.name, property ? property->type : "-")};
    }
  }
  return {};
}

Address current_world() { return read_or<Address>(session().base + layout::kWorldRva, 0); }

Address persistent_level(Address world) {
  if (world == 0) return 0;
  const auto property = find_property(class_of(world), "PersistentLevel");
  return property ? read_or<Address>(world + static_cast<Address>(property->offset), 0) : 0;
}

std::vector<Address> actors_of(Address level) {
  constexpr std::int32_t kMaxActors = 100'000;
  constexpr std::uint32_t kDestroyed = 0x8000'0000U | 0x4000U | 0x8000U;  // mirrored garbage, begin destroy, finish destroy
  const auto view = level == 0 ? ArrayView{} : read_or<ArrayView>(level + layout::kLevelActors, {});
  if (view.data == 0 || view.count <= 0 || view.count > kMaxActors || view.capacity < view.count) return {};
  std::vector<Address> actors(static_cast<std::size_t>(view.count));
  if (!platform::read_bytes(view.data, actors.data(), actors.size() * sizeof(Address))) return {};
  std::erase_if(actors, [](Address actor) {
    return actor == 0 || (read_or<std::uint32_t>(actor + layout::kObjectFlags, kDestroyed) & kDestroyed) != 0;
  });
  return actors;
}

void forget_classes() {
  session().classes.clear();
  session().properties.clear();
}

}  // namespace sos::engine
