#pragma once
#include <functional>

#include "engine/object.hh"

namespace sos::engine {

// Runs `action` on the game thread at the end of every frame: the camera of this frame is final by then, and what is drawn on
// the canvas it gets goes over this very picture. One per process.
class FrameEnd {
 public:
  FrameEnd() = default;
  ~FrameEnd() { stop(); }
  FrameEnd(const FrameEnd&) = delete;
  FrameEnd& operator=(const FrameEnd&) = delete;

  // false: this window of the game is not the known one, and nothing was changed.
  bool start(Address world, std::function<void(Address canvas)> action);
  [[nodiscard]] bool running() const { return cell_ != nullptr; }
  // Game thread only: nobody is inside of the action then.
  void stop();

 private:
  void** cell_ = nullptr;
};

}  // namespace sos::engine
