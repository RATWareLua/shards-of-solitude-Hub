#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "i18n/problem.hh"

namespace sos::engine {

using Address = std::uintptr_t;

struct Name {
  std::uint32_t index = 0;
  std::uint32_t number = 0;
  friend bool operator==(const Name&, const Name&) = default;
};

struct ArrayView {
  Address data = 0;
  std::int32_t count = 0;
  std::int32_t capacity = 0;
};

// FVector of UE 5: doubles.
struct Vector {
  double x = 0;
  double y = 0;
  double z = 0;
};

struct Property {
  std::string name;
  std::string type;  // "IntProperty", "ArrayProperty", ...
  Address address = 0;
  std::int32_t offset = 0;
  std::int32_t size = 0;
};

// Everything below is called from the game thread: the garbage collector cannot run there in the middle of a read.
[[nodiscard]] std::string to_string(Name name);
[[nodiscard]] std::string object_name(Address object);
[[nodiscard]] std::string class_name(Address object);
[[nodiscard]] Address class_of(Address object);
[[nodiscard]] Address outer_of(Address object);
// A reference to an object that may be kept between ticks: checking it does not read the object.
struct Handle {
  Address object = 0;
  std::uint32_t index = 0;
};
[[nodiscard]] Handle handle_of(Address object);
[[nodiscard]] bool is_alive(Handle handle);

[[nodiscard]] bool inherits_from(Address type, Address base);
[[nodiscard]] Address find_class(std::string_view name);
// Looks through every object of the game: not for every frame. 0: there is none.
[[nodiscard]] Address find_object(std::string_view class_name, std::string_view name);

[[nodiscard]] const std::vector<Property>& properties_of(Address struct_type);
[[nodiscard]] std::optional<Property> find_property(Address struct_type, std::string_view name);

[[nodiscard]] Address find_function(Address class_type, std::string_view name);
[[nodiscard]] Address default_object(Address class_type);
// A function of a library of the engine and the object it is called on. Remembered: some are called many times in a frame.
struct LibraryFunction {
  Address object = 0;
  Address function = 0;
};
[[nodiscard]] LibraryFunction find_library_function(std::string_view class_name, std::string_view function);
void process_event(Address object, Address function, void* parameters);

// The world the game is in now; 0 while there is none.
[[nodiscard]] Address current_world();
[[nodiscard]] Address persistent_level(Address world);
// Actors of the level that are not being destroyed. The list has holes and thousands of static meshes.
[[nodiscard]] std::vector<Address> actors_of(Address level);

// Forgets everything remembered about classes: they are unloaded together with a level.
void forget_classes();

// Returns an empty problem on success, otherwise the reason why the hub cannot work.
[[nodiscard]] i18n::Problem attach();

}  // namespace sos::engine
