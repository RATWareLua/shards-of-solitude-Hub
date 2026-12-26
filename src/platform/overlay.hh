#pragma once
#include <cstdint>
#include <functional>
#include <string>

struct ImDrawList;
struct ImDrawCmd;

namespace sos::platform {

// Draws ImGui over the frame of the game (Direct3D 12).
class Overlay {
 public:
  struct Callbacks {
    std::function<void()> on_setup;       // once after the ImGui context is created: fonts, style
    std::function<void()> on_frame;       // every frame, before drawing
    std::function<void()> on_draw;        // inside an ImGui frame
    std::function<void(int key)> on_key;  // a key was pressed in the open menu; before on_draw
  };

  Overlay() = default;
  ~Overlay() { stop(); }
  Overlay(const Overlay&) = delete;
  Overlay& operator=(const Overlay&) = delete;

  // An empty string is success, otherwise the reason of the failure.
  [[nodiscard]] std::string start(void* window, Callbacks callbacks);
  void stop();
  // Returns true if the menu has taken the input.
  bool handle_input(unsigned message, unsigned long long w, long long l);
  [[nodiscard]] static bool is_menu_open() noexcept;
  // The virtual key that opens and closes the menu; 0: none. For on_draw.
  static void set_menu_key(int key) noexcept;
  // For ImDrawList::AddCallback: draws a shaders::CoatQuad.
  static void paint_coat(const ImDrawList* list, const ImDrawCmd* command);
  // The game gets its mouse back. Game thread only.
  void close_menu();

 private:
  bool running_ = false;
};

}  // namespace sos::platform
