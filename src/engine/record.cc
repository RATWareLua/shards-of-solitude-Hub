#include "engine/record.hh"

#include <cstring>
#include <string>

#include "engine/layout.hh"
#include "platform/process_memory.hh"

namespace sos::engine {
namespace {

using platform::read_or;

struct BitField {
  Address byte = 0;
  std::uint8_t mask = 0;
};

BitField bit_of(Address data, const std::optional<Property>& property) {
  if (!property || property->type != "BoolProperty") return {};
  const auto extra = read_or<std::uint32_t>(property->address + layout::kPropertyExtra, 0);
  return {data + static_cast<Address>(property->offset) + ((extra >> 8) & 0xFFU),
          static_cast<std::uint8_t>((extra >> 16) & 0xFFU)};
}

template <typename T>
bool store(Address address, const T& value) {
  if (address == 0) return false;
  std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(T));
  return true;
}

}  // namespace

std::optional<Property> Record::field(std::string_view name) const {
  return valid() ? find_property(type_, name) : std::nullopt;
}

Address Record::typed(std::string_view name, std::string_view type) const {
  const auto property = field(name);
  return property && property->type == type ? data_ + static_cast<Address>(property->offset) : 0;
}

int Record::integer(std::string_view name) const { return read_or<std::int32_t>(typed(name, "IntProperty"), 0); }

bool Record::boolean(std::string_view name) const {
  const BitField bit = bit_of(data_, field(name));
  return (read_or<std::uint8_t>(bit.byte, 0) & bit.mask) != 0;
}

double Record::real(std::string_view name) const {
  if (const Address wide = typed(name, "DoubleProperty"); wide != 0) return read_or<double>(wide, 0);
  return static_cast<double>(read_or<float>(typed(name, "FloatProperty"), 0));
}

std::optional<std::uint8_t> Record::byte(std::string_view name) const {
  const auto property = field(name);
  const bool fits = property && property->size == 1 && (property->type == "ByteProperty" || property->type == "EnumProperty");
  return fits ? platform::read<std::uint8_t>(data_ + static_cast<Address>(property->offset)) : std::nullopt;
}

Address Record::object(std::string_view name) const { return read_or<Address>(typed(name, "ObjectProperty"), 0); }

Address Record::element(std::string_view name, int index) const {
  const auto array = read_or<ArrayView>(typed(name, "ArrayProperty"), {});
  if (index < 0 || index >= array.count) return 0;
  return read_or<Address>(array.data + static_cast<Address>(index) * sizeof(Address), 0);
}

Vector Record::vector(std::string_view name) const {
  const auto property = field(name);
  if (!property || property->type != "StructProperty" || property->size != sizeof(Vector)) return {};
  return read_or<Vector>(data_ + static_cast<Address>(property->offset), {});
}

Bounds Record::bounds(std::string_view name) const {
  constexpr std::int32_t kWithRadius = sizeof(Bounds) + sizeof(double);
  const auto property = field(name);
  if (!property || property->type != "StructProperty" || property->size != kWithRadius) return {};
  return read_or<Bounds>(data_ + static_cast<Address>(property->offset), {});
}

bool Record::script_boolean(std::string_view variable) const {
  constexpr std::string_view kSuffix = "_C";
  std::string name = object_name(type_);
  if (!name.ends_with(kSuffix)) return false;
  name.resize(name.size() - kSuffix.size());
  const auto kept = field("UberGraphFrame");
  const Address script = find_function(type_, "ExecuteUbergraph_" + name);
  if (!kept || script == 0) return false;
  const auto frame = read_or<Address>(data_ + static_cast<Address>(kept->offset), 0);
  const BitField bit = frame == 0 ? BitField{} : bit_of(frame, find_property(script, variable));
  return (read_or<std::uint8_t>(bit.byte, 0) & bit.mask) != 0;
}

bool Record::set_integer(std::string_view name, int value) const {
  return store<std::int32_t>(typed(name, "IntProperty"), value);
}

bool Record::set_boolean(std::string_view name, bool value) const {
  const BitField bit = bit_of(data_, field(name));
  const auto rest = static_cast<std::uint8_t>(read_or<std::uint8_t>(bit.byte, 0) & ~bit.mask);
  return store<std::uint8_t>(bit.byte, value ? static_cast<std::uint8_t>(rest | bit.mask) : rest);
}

bool Record::set_real(std::string_view name, double value) const {
  if (const Address wide = typed(name, "DoubleProperty"); wide != 0) return store<double>(wide, value);
  return store<float>(typed(name, "FloatProperty"), static_cast<float>(value));
}

bool Record::set_object(std::string_view name, Address value) const {
  return store<Address>(typed(name, "ObjectProperty"), value);
}

bool Record::set_byte(std::string_view name, std::uint8_t value) const {
  const auto property = field(name);
  const bool fits = property && property->size == 1 && (property->type == "ByteProperty" || property->type == "EnumProperty");
  return fits && store<std::uint8_t>(data_ + static_cast<Address>(property->offset), value);
}

}  // namespace sos::engine
