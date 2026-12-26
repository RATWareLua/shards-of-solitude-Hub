#pragma once
#include <atomic>
#include <functional>
#include <thread>
#include <utility>

namespace sos::util {

// One job at a time on a thread of its own: long work must not hold up a frame of the game.
// What the job writes may be read once busy() is false.
class Background {
 public:
  Background() = default;
  ~Background() { wait(); }
  Background(const Background&) = delete;
  Background& operator=(const Background&) = delete;

  void start(std::function<void()> job) {
    wait();
    busy_.store(true, std::memory_order_relaxed);
    thread_ = std::thread([this, job = std::move(job)] {
      job();
      busy_.store(false, std::memory_order_release);
    });
  }
  [[nodiscard]] bool busy() const { return busy_.load(std::memory_order_acquire); }
  void wait() {
    if (thread_.joinable()) thread_.join();
  }

 private:
  std::atomic<bool> busy_ = false;
  std::thread thread_;
};

}  // namespace sos::util
