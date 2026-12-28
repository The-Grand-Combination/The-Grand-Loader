#include "features/profilers/condition_report.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "features/profilers/condition_probes.h"
#include "game/world.h"
#include "log.h"

// The report of condition_profiler: one line per condition, grouped by block, the block with the most to
// gain first. It runs on the game thread between two hours, when no worker evaluates anything.

namespace cp::features::conditions {

namespace {

constexpr uint32_t kMinimumSamples = 16;  // fewer say little about an order
constexpr size_t kMaxBlocks = 5000;       // written; the rest is only counted
constexpr int32_t kDaysPerYear = 365;
constexpr int32_t kYearBase = 5000;
constexpr const char* kKindNames[kKinds] = {"decision", "event", "pop", "cb"};

struct Result {
    const Block* block = nullptr;
    std::vector<double> cost;    // ms per evaluation of each condition
    std::vector<uint8_t> order;  // suggested, by script position
    double ms_day = 0.0;
    double saving = 0.0;  // ms per day
};

double calls_per_day(const Block& b, double days) {
    return static_cast<double>(b.samples) * kSampleEvery / days;
}

struct Totals {
    double calls_day = 0.0, ms_day = 0.0, saving = 0.0;
    size_t blocks = 0;
};

Result evaluate(const Block& b, double cycles_ms, double days) {
    Result r;
    r.block = &b;
    const size_t count = b.conditions.size();
    r.cost.resize(count);
    std::vector<uint8_t> written(count);
    for (size_t i = 0; i < count; i++) {
        const Condition& c = b.conditions[i];
        r.cost[i] = c.timed ? static_cast<double>(c.cycles) / c.timed / cycles_ms : 0.0;
        written[i] = static_cast<uint8_t>(i);
    }
    // A condition never timed (always faulting out of turn) has no cost to compare: it stays where it is.
    uint64_t pinned = b.unsafe;
    for (size_t i = 0; i < count; i++) {
        pinned |= b.conditions[i].timed ? 0 : uint64_t{1} << i;
    }
    r.order = suggest_order(b.outcomes, r.cost, pinned);
    double calls_day = calls_per_day(b, days);
    double now = expected_cost(b.outcomes, r.cost, written);
    r.ms_day = now * calls_day;
    r.saving = (now - expected_cost(b.outcomes, r.cost, r.order)) * calls_day;
    return r;
}

void write_block(FILE* out, const Result& r, double days) {
    const Block& b = *r.block;
    const size_t count = b.conditions.size();
    const double samples = b.samples;
    std::vector<size_t> position(count);
    for (size_t i = 0; i < count; i++) {
        position[r.order[i]] = i + 1;
    }
    for (size_t i = 0; i < count; i++) {
        const Condition& c = b.conditions[i];
        std::fprintf(out,
                     "%.4f\t%.4f\t%.1f\t%s\t%s\t%s\t%s\t%.2f\t%u\t%zu\t%zu\t%s\t%.2f\t%.2f\t%.0f\t%s\t%s\t%d\n",
                     r.saving, r.ms_day, calls_per_day(b, days), kKindNames[static_cast<int>(b.kind)],
                     text(b.owner).c_str(), text(b.part).c_str(), b.any ? "first true" : "first false",
                     100.0 * b.passed / samples, b.samples, i + 1, position[i], text(c.source.text).c_str(),
                     100.0 * c.first / samples, 100.0 * c.decided / samples, r.cost[i] * 1e6,
                     (b.unsafe >> i) & 1 ? "keep after the ones before" : "", text(c.source.file).c_str(), c.source.line);
    }
}

}  // namespace

void write_report(int32_t first_day, int32_t last_day) {
    const double days = last_day - first_day;
    if (days <= 0) {
        return;
    }
    const double cycles_ms = cycles_per_ms();
    std::vector<Result> results;
    Totals totals[kKinds];
    for (const Block& b : blocks()) {
        if (b.samples < kMinimumSamples) {
            continue;
        }
        Result r = evaluate(b, cycles_ms, days);
        Totals& t = totals[static_cast<int>(b.kind)];
        t.blocks++;
        t.saving += r.saving;
        if (!b.parent) {  // the time of a nested block is inside its parent's
            t.ms_day += r.ms_day;
            t.calls_day += calls_per_day(b, days);
        }
        results.push_back(std::move(r));
    }
    std::sort(results.begin(), results.end(), [](const Result& a, const Result& b) {
        return a.saving != b.saving ? a.saving > b.saving : a.ms_day > b.ms_day;
    });

    const int year = first_day / kDaysPerYear - kYearBase;
    std::wstring path = std::wstring(host().game_dir) + L"\\performance_patch_conditions_" +
                        std::to_wstring(year) + L".tsv";
    FILE* out = nullptr;
    if (_wfopen_s(&out, path.c_str(), L"w") != 0 || !out) {
        logf("condition_profiler: cannot write performance_patch_conditions_%d.tsv", year);
        return;
    }
    char from[24], to[24];
    game::format_date(first_day, from, sizeof(from));
    game::format_date(last_day, to, sizeof(to));
    const size_t written = std::min(results.size(), kMaxBlocks);
    std::fprintf(out,
                 "# condition_profiler: %s to %s; %zu of %zu blocks with at least %u samples "
                 "(docs/profilers/condition-profiler.md)\n"
                 "saving_ms_day\tms_day\tcalls_day\tkind\towner\tblock\tstops_at\tpassed_%%\tsamples\t"
                 "position\tsuggested\tcondition\tstops_here_%%\twould_stop_%%\tns\tnote\tfile\tline\n",
                 from, to, written, results.size(), kMinimumSamples);
    for (size_t i = 0; i < written; i++) {
        write_block(out, results[i], days);
    }
    std::fclose(out);

    logf("condition_profiler: %s to %s -> performance_patch_conditions_%d.tsv", from, to, year);
    for (int k = 0; k < kKinds; k++) {
        const Totals& t = totals[k];
        logf("condition_profiler:   %-8s %6zu blocks, %.0f evaluations/day, %.2f ms/day of CPU, a better order "
             "saves up to %.2f",
             kKindNames[k], t.blocks, t.calls_day, t.ms_day, t.saving);
    }
}

}  // namespace cp::features::conditions
