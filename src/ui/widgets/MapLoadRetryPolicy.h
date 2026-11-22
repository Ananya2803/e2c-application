#pragma once

#include <algorithm>

namespace e2c::ui::widgets {

// Exponential backoff for reloading the map page after a failed load. Pure logic so it can be
// tested without WebEngine.
class MapLoadRetryPolicy {
public:
  static constexpr int kInitialDelayMs = 2000;
  static constexpr int kMaxDelayMs = 30000;

  // Delay before the next retry; each call doubles the following delay up to the cap.
  int nextDelayMs() {
    const int delay = delayMs_;
    delayMs_ = std::min(delayMs_ * 2, kMaxDelayMs);
    ++attempts_;
    return delay;
  }

  // A successful load starts the sequence over.
  void reset() {
    delayMs_ = kInitialDelayMs;
    attempts_ = 0;
  }

  int attempts() const {
    return attempts_;
  }

private:
  int delayMs_ = kInitialDelayMs;
  int attempts_ = 0;
};

} // namespace e2c::ui::widgets
