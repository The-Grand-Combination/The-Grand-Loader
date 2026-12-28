#include "features/multiplayer/oos_episode.h"

namespace cp::features {

OosEpisodes::Verdict OosEpisodes::step(const SyncDay& today) {
    // Only the first day after a load can lack the hashes. A machine that never has them is compared as it is.
    if (today.just_loaded && !skipped_) {
        *this = {};
        skipped_ = true;
        return {SyncResult::kNotCompared, false};
    }
    skipped_ = today.just_loaded;

    bool was_diverged = diverged_;
    diverged_ = today.state_differs || (today.draws_differ && today.state_compared == 0);
    if (diverged_) {
        return {today.draws_differ ? SyncResult::kDiverged : SyncResult::kSilentDivergence, !was_diverged};
    }
    if (!today.draws_differ) {
        return {SyncResult::kInSync, false};
    }
    int32_t since = today.day - recovered_day_;  // negative: another game
    bool announce = !recovered_ || since < 0 || since >= kRecoveredEveryDays;
    if (announce) {
        recovered_ = true;
        recovered_day_ = today.day;
    }
    return {SyncResult::kRecovered, announce};
}

}  // namespace cp::features
