#pragma once
#include <stddef.h>
#include <stdint.h>

// Multi-touch edge tracker and event queue so fast taps and two-finger rollover
// survive display flush stalls without dropping keys.
namespace front_ui {

constexpr uint8_t kTouchMaxPoints = 5;
constexpr uint8_t kTouchQueueCapacity = 32;
constexpr uint32_t kTouchHoldTapMs = 300;
constexpr uint32_t kTouchHoldBridgeMs = 150;

struct TouchPoint {
  uint8_t id;
  uint16_t x;
  uint16_t y;
};

struct TouchEvent {
  bool pressed;
  uint16_t x;
  uint16_t y;
  uint32_t atMs;
};

class TouchTracker {
 public:
  void reset() {
    head_ = tail_ = count_ = 0;
    activeDown_ = false;
    activeId_ = -1;
    prevMask_ = 0;
    downSinceMs_ = 0;
    lastSeenMs_ = 0;
    pendingLift_ = false;
    liveX_ = liveY_ = 0;
    dropped_ = 0;
  }

  // Feed one fresh GT911 scan frame (0..5 active points).
  void feedFrame(const TouchPoint *points, uint8_t n, uint32_t nowMs, bool rollover) {
    if (n > kTouchMaxPoints) n = kTouchMaxPoints;
    uint32_t currMask = 0;
    int activeIdx = -1;
    int newestIdx = -1;

    for (uint8_t i = 0; i < n; ++i) {
      const uint8_t id = points[i].id;
      const uint32_t bit = id < 32 ? (1u << id) : 0u;
      currMask |= bit;
      if (activeDown_ && int16_t(id) == activeId_) activeIdx = i;
      if (bit && !(prevMask_ & bit) && newestIdx < 0) newestIdx = i;
    }

    if (rollover && newestIdx >= 0) {
      // A newly landed finger on the keyboard commits the previous touch immediately.
      if (activeDown_) {
        push({false, liveX_, liveY_, nowMs});
      }
      const TouchPoint &p = points[newestIdx];
      activeDown_ = true;
      activeId_ = p.id;
      liveX_ = p.x;
      liveY_ = p.y;
      downSinceMs_ = nowMs;
      lastSeenMs_ = nowMs;
      pendingLift_ = false;
      push({true, p.x, p.y, nowMs});
      prevMask_ = currMask;
      return;
    }

    if (activeDown_) {
      if (activeIdx >= 0) {
        liveX_ = points[activeIdx].x;
        liveY_ = points[activeIdx].y;
        lastSeenMs_ = nowMs;
        pendingLift_ = false;
      } else if (!rollover && n > 0) {
        // Non-keyboard pages preserve single-pointer continuity while any finger remains down.
        activeId_ = points[0].id;
        liveX_ = points[0].x;
        liveY_ = points[0].y;
        lastSeenMs_ = nowMs;
        pendingLift_ = false;
      } else {
        const bool wasHeld = uint32_t(lastSeenMs_ - downSinceMs_) >= kTouchHoldTapMs;
        if (wasHeld && uint32_t(nowMs - lastSeenMs_) < kTouchHoldBridgeMs) {
          pendingLift_ = true;
        } else {
          emitRelease(nowMs);
        }
      }
    } else if (n > 0) {
      const int pick = newestIdx >= 0 ? newestIdx : (rollover ? -1 : 0);
      if (pick >= 0) {
        const TouchPoint &p = points[pick];
        activeDown_ = true;
        activeId_ = p.id;
        liveX_ = p.x;
        liveY_ = p.y;
        downSinceMs_ = nowMs;
        lastSeenMs_ = nowMs;
        pendingLift_ = false;
        push({true, p.x, p.y, nowMs});
      }
    }

    prevMask_ = currMask;
  }

  // Advance held-lift bridging when GT911 stops raising frames after a lift.
  void serviceTimeout(uint32_t nowMs) {
    if (activeDown_ && pendingLift_ && uint32_t(nowMs - lastSeenMs_) >= kTouchHoldBridgeMs) {
      emitRelease(nowMs);
    }
  }

  bool pop(TouchEvent &out, bool &more) {
    if (count_ == 0) {
      more = false;
      return false;
    }
    out = queue_[tail_];
    tail_ = uint8_t((tail_ + 1) % kTouchQueueCapacity);
    --count_;
    more = count_ > 0;
    return true;
  }

  bool liveDown() const { return activeDown_; }
  uint16_t liveX() const { return liveX_; }
  uint16_t liveY() const { return liveY_; }
  bool bridged() const { return activeDown_ && pendingLift_; }
  uint8_t queued() const { return count_; }
  uint32_t dropped() const { return dropped_; }

 private:
  void emitRelease(uint32_t nowMs) {
    activeDown_ = false;
    activeId_ = -1;
    pendingLift_ = false;
    push({false, liveX_, liveY_, nowMs});
  }

  void push(const TouchEvent &ev) {
    if (count_ >= kTouchQueueCapacity) {
      tail_ = uint8_t((tail_ + 1) % kTouchQueueCapacity);
      --count_;
      ++dropped_;
    }
    queue_[head_] = ev;
    head_ = uint8_t((head_ + 1) % kTouchQueueCapacity);
    ++count_;
  }

  TouchEvent queue_[kTouchQueueCapacity] = {};
  uint8_t head_ = 0;
  uint8_t tail_ = 0;
  uint8_t count_ = 0;
  bool activeDown_ = false;
  int16_t activeId_ = -1;
  uint32_t prevMask_ = 0;
  uint32_t downSinceMs_ = 0;
  uint32_t lastSeenMs_ = 0;
  bool pendingLift_ = false;
  uint16_t liveX_ = 0;
  uint16_t liveY_ = 0;
  uint32_t dropped_ = 0;
};

}  // namespace front_ui
