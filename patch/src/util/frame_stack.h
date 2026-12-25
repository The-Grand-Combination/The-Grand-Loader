#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>

// One T per function call of the game that is still running, for data a hook hands to such a call without
// ever being told that it returned. The call is known by its stack address: the stack grows down, so once
// something at or above that address asks again, the call is over. One thread only.

namespace cp::util {

template <class T> class FrameStack {
  public:
    // The T of the call at `stack`, which stays valid and untouched until that call returns. It holds what
    // an earlier call left in it, so its buffers are reused.
    T& enter(uintptr_t stack) {
        while (depth_ > 0 && entries_[depth_ - 1].stack <= stack) {
            --depth_;
        }
        if (depth_ == entries_.size()) {
            entries_.emplace_back(); // a deque: the entries in use do not move
        }
        Entry& entry = entries_[depth_++];
        entry.stack = stack;
        return entry.value;
    }

    size_t depth() const { return depth_; }

  private:
    struct Entry {
        uintptr_t stack = 0;
        T value{};
    };
    std::deque<Entry> entries_;
    size_t depth_ = 0;
};

} // namespace cp::util
