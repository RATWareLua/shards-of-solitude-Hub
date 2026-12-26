#pragma once
#include <optional>
#include <string_view>

#include "engine/object.hh"

namespace sos::engine {

// FBoxSphereBounds: the middle of a mesh and half of its size.
struct Bounds {
  Vector origin;
  Vector extent;
};

// Fields of an object by name. A field that is missing or has another type reads as an empty value.
class Record {
 public:
  Record() = default;
  explicit Record(Address object) : data_(object), type_(object == 0 ? 0 : class_of(object)) {}

  [[nodiscard]] bool valid() const noexcept { return data_ != 0 && type_ != 0; }
  [[nodiscard]] Address address() const noexcept { return data_; }

  [[nodiscard]] int integer(std::string_view field) const;
  [[nodiscard]] bool boolean(std::string_view field) const;
  [[nodiscard]] double real(std::string_view field) const;  // float or double
  [[nodiscard]] Address object(std::string_view field) const;
  [[nodiscard]] Address element(std::string_view field, int index) const;  // of an array of objects; 0: empty or too short
  [[nodiscard]] std::optional<std::uint8_t> byte(std::string_view field) const;  // an enumeration of one byte
  [[nodiscard]] Vector vector(std::string_view field) const;
  [[nodiscard]] Bounds bounds(std::string_view field) const;
  // A variable of the Blueprint of the object that its script keeps between two runs.
  [[nodiscard]] bool script_boolean(std::string_view variable) const;

  // Writing. false: no such field or it has another type, and nothing changed.
  bool set_integer(std::string_view field, int value) const;
  bool set_boolean(std::string_view field, bool value) const;
  bool set_real(std::string_view field, double value) const;
  bool set_object(std::string_view field, Address value) const;
  bool set_byte(std::string_view field, std::uint8_t value) const;  // an enumeration of one byte

 private:
  [[nodiscard]] std::optional<Property> field(std::string_view name) const;
  [[nodiscard]] Address typed(std::string_view name, std::string_view type) const;

  Address data_ = 0;
  Address type_ = 0;
};

}  // namespace sos::engine
