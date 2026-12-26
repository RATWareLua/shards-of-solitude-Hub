#include <atomic>
#include <thread>

#include "ui/imgui_config.hh"

namespace {

std::atomic<std::thread::id> g_marks_thread;  // the one that draws the marks right now
ImGuiContext* g_menu = nullptr;
ImGuiContext* g_marks = nullptr;

}  // namespace

ImGuiContext*& imgui_context_of_this_thread() noexcept {
  return g_marks_thread.load(std::memory_order_relaxed) == std::this_thread::get_id() ? g_marks : g_menu;
}

namespace sos::ui {

MarksContext::MarksContext() noexcept { g_marks_thread.store(std::this_thread::get_id(), std::memory_order_relaxed); }
MarksContext::~MarksContext() { g_marks_thread.store(std::thread::id(), std::memory_order_relaxed); }

}  // namespace sos::ui
