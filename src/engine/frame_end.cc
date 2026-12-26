#include "engine/frame_end.hh"

#include <utility>

#include "engine/layout.hh"
#include "engine/record.hh"
#include "platform/code_hook.hh"
#include "platform/process_memory.hh"

namespace sos::engine {
namespace {

using PostRender = void (*)(void* viewport, void* canvas);

struct State {
  PostRender original = nullptr;
  std::function<void(Address canvas)> action;
};
// The replaced function gets no context. Touched by the game thread only.
State& state() {
  static State instance;
  return instance;
}

void replaced_post_render(void* viewport, void* canvas) {
  if (state().action) state().action(reinterpret_cast<Address>(canvas));
  state().original(viewport, canvas);
}

}  // namespace

bool FrameEnd::start(Address world, std::function<void(Address canvas)> action) {
  if (running()) return true;
  const Address game = Record(world).object("OwningGameInstance");
  const Address player = game == 0 ? 0 : Record(game).element("LocalPlayers", 0);
  const Address viewport = player == 0 ? 0 : Record(player).object("ViewportClient");
  const Address base = platform::main_module().base;
  if (viewport == 0 || platform::read_or<Address>(viewport, 0) != base + layout::kViewportTableRva) return false;
  auto* const cell = reinterpret_cast<void**>(base + layout::kViewportTableRva) + layout::kPostRenderIndex;
  auto* const known = reinterpret_cast<void*>(base + layout::kPostRenderRva);
  state() = {reinterpret_cast<PostRender>(known), std::move(action)};
  if (!platform::swap_pointer(cell, known, reinterpret_cast<void*>(&replaced_post_render))) return false;
  cell_ = cell;
  return true;
}

void FrameEnd::stop() {
  void** const cell = std::exchange(cell_, nullptr);
  if (cell == nullptr) return;
  (void)platform::swap_pointer(cell, reinterpret_cast<void*>(&replaced_post_render), reinterpret_cast<void*>(state().original));
  state().action = nullptr;
}

}  // namespace sos::engine
