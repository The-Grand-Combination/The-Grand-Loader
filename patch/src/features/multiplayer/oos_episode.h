#pragma once

#include <cstddef>
#include <cstdint>

namespace cp::features {

enum class SyncResult {
    kInSync,
    kNotCompared,       // this machine has just loaded: it has no hashes of its own day yet
    kRecovered,         // the draws differ, the state matches
    kDiverged,          // the draws differ, and the state does too or could not be compared
    kSilentDivergence,  // only the state differs
};

// One day's comparison with the host.
struct SyncDay {
    int32_t day = 0;
    bool draws_differ = false;
    bool just_loaded = false;    // the host sent state hashes, this machine has none
    size_t state_compared = 0;   // state hashes both have
    bool state_differs = false;
};

// Sorts the daily comparisons into episodes, so that each one is announced once: a state that differs keeps
// differing, on every client, every day. Needs no game: tests/ covers it.
class OosEpisodes {
  public:
    struct Verdict {
        SyncResult result;
        bool announce;
    };
    Verdict step(const SyncDay& today);

  private:
    static constexpr int32_t kRecoveredEveryDays = 30;  // recoveries are told at most this often

    bool diverged_ = false;
    bool skipped_ = false;  // the last comparison was kNotCompared
    bool recovered_ = false;
    int32_t recovered_day_ = 0;
};

}  // namespace cp::features
