#pragma once

// ImGui keeps its state in one global pointer. The hub draws on two threads: the menu when a picture goes to the screen, and
// the marks inside of the frame of the game. Each of them has a context of its own.
struct ImGuiContext;
[[nodiscard]] ImGuiContext*& imgui_context_of_this_thread() noexcept;
#define GImGui imgui_context_of_this_thread()

namespace sos::ui {

// While it lives, ImGui on this thread is the one of the marks. One at a time.
class MarksContext {
 public:
  MarksContext() noexcept;
  ~MarksContext();
  MarksContext(const MarksContext&) = delete;
  MarksContext& operator=(const MarksContext&) = delete;
};

}  // namespace sos::ui
