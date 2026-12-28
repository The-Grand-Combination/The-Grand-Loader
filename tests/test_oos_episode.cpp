#include "features/multiplayer/oos_episode.h"
#include "test.h"

using cp::features::OosEpisodes;
using cp::features::SyncDay;
using cp::features::SyncResult;

namespace {

constexpr size_t kHashes = 7;

bool is(OosEpisodes::Verdict v, SyncResult result, bool announce) {
    return v.result == result && v.announce == announce;
}

}  // namespace

TEST(oos_divergence_is_announced_once) {
    OosEpisodes e;
    CHECK(is(e.step({1, false, false, kHashes, false}), SyncResult::kInSync, false));
    CHECK(is(e.step({2, true, false, kHashes, true}), SyncResult::kDiverged, true));
    CHECK(is(e.step({3, true, false, kHashes, true}), SyncResult::kDiverged, false));
    CHECK(is(e.step({4, false, false, kHashes, true}), SyncResult::kSilentDivergence, false));
    CHECK(is(e.step({5, false, false, kHashes, false}), SyncResult::kInSync, false));
    CHECK(is(e.step({6, false, false, kHashes, true}), SyncResult::kSilentDivergence, true));
}

TEST(oos_recoveries_are_announced_once_a_month) {
    OosEpisodes e;
    CHECK(is(e.step({100, true, false, kHashes, false}), SyncResult::kRecovered, true));
    CHECK(is(e.step({101, true, false, kHashes, false}), SyncResult::kRecovered, false));
    CHECK(is(e.step({130, true, false, kHashes, false}), SyncResult::kRecovered, true));
    CHECK(is(e.step({5, true, false, kHashes, false}), SyncResult::kRecovered, true));  // an earlier save
}

TEST(oos_first_day_after_a_load_is_not_compared) {
    OosEpisodes e;
    CHECK(is(e.step({1, true, false, kHashes, true}), SyncResult::kDiverged, true));
    CHECK(is(e.step({1, true, true, 0, false}), SyncResult::kNotCompared, false));
    CHECK(is(e.step({2, true, false, kHashes, true}), SyncResult::kDiverged, true));  // a new episode
}

TEST(oos_without_hashes_is_not_hidden) {
    OosEpisodes e;
    CHECK(is(e.step({1, true, true, 0, false}), SyncResult::kNotCompared, false));
    CHECK(is(e.step({2, true, true, 0, false}), SyncResult::kDiverged, true));
    CHECK(is(e.step({3, true, true, 0, false}), SyncResult::kDiverged, false));
    OosEpisodes host_without;
    CHECK(is(host_without.step({1, true, false, 0, false}), SyncResult::kDiverged, true));
}
