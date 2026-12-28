#include "features/profilers/condition_order.h"

#include <algorithm>

namespace cp::features::conditions {

namespace {

constexpr double kMinimumCost = 1e-6;  // a condition measured as free still needs a finite ratio

uint64_t bit(size_t index) { return uint64_t{1} << index; }

std::vector<uint8_t> script_order(size_t count) {
    std::vector<uint8_t> order(count);
    for (size_t i = 0; i < count; i++) {
        order[i] = static_cast<uint8_t>(i);
    }
    return order;
}

}  // namespace

void add_outcome(std::vector<Outcome>& outcomes, uint64_t decided, size_t limit, uint32_t random) {
    for (Outcome& o : outcomes) {
        if (o.decided == decided) {
            o.count++;
            return;
        }
    }
    if (outcomes.size() < limit) {
        outcomes.push_back({decided, 1});
        return;
    }
    for (size_t i = 0; i < outcomes.size(); i++) {
        Outcome& o = outcomes[(random + i) % outcomes.size()];
        if (o.count == 1) {
            o.decided = decided;
            return;
        }
    }
}

double expected_cost(const std::vector<Outcome>& outcomes, const std::vector<double>& cost,
                     const std::vector<uint8_t>& order) {
    double total = 0.0, samples = 0.0;
    for (const Outcome& o : outcomes) {
        double call = 0.0;
        for (uint8_t i : order) {
            call += cost[i];
            if (o.decided & bit(i)) {
                break;
            }
        }
        total += call * o.count;
        samples += o.count;
    }
    return samples > 0.0 ? total / samples : 0.0;
}

std::vector<uint8_t> suggest_order(const std::vector<Outcome>& outcomes, const std::vector<double>& cost,
                                   uint64_t pinned) {
    const size_t count = cost.size();
    std::vector<uint8_t> order;
    order.reserve(count);
    uint64_t taken = 0;
    while (order.size() < count) {
        size_t best = count;
        double best_ratio = 0.0;
        for (size_t i = 0; i < count; i++) {
            bool earlier_missing = (~taken & (bit(i) - 1)) != 0;
            if ((taken & bit(i)) || ((pinned & bit(i)) && earlier_missing)) {
                continue;
            }
            uint64_t decides = 0;
            for (const Outcome& o : outcomes) {
                if (!(o.decided & taken) && (o.decided & bit(i))) {
                    decides += o.count;
                }
            }
            double ratio = static_cast<double>(decides) / std::max(cost[i], kMinimumCost);
            if (ratio > best_ratio) {
                best_ratio = ratio;
                best = i;
            }
        }
        if (best == count) {  // nothing left decides: the rest as written
            for (size_t i = 0; i < count; i++) {
                if (!(taken & bit(i))) {
                    order.push_back(static_cast<uint8_t>(i));
                }
            }
            break;
        }
        order.push_back(static_cast<uint8_t>(best));
        taken |= bit(best);
    }
    std::vector<uint8_t> written = script_order(count);
    bool cheaper = expected_cost(outcomes, cost, order) < expected_cost(outcomes, cost, written);
    return cheaper ? order : written;
}

}  // namespace cp::features::conditions
