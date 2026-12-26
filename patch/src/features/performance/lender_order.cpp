// std::sort of MSVC 2010 (FUN_0054C7E0 and the helpers named below), transcribed for (money, country) pairs.
// Countries with the same money, often 0, are common, and where they end depends on every step of the
// algorithm, so the standard library of our own compiler cannot be used.

#include "features/performance/lender_order.h"

#include <cstddef>
#include <utility>

namespace cp::features {

namespace {

constexpr ptrdiff_t kInsertionMax = 32;
constexpr ptrdiff_t kNinther = 40;

inline bool before(const Lender& a, const Lender& b) { return a.money > b.money; }

// FUN_00559B40
void median3(Lender* first, Lender* mid, Lender* last) {
    if (before(*mid, *first)) {
        std::swap(*mid, *first);
    }
    if (before(*last, *mid)) {
        std::swap(*last, *mid);
    }
    if (before(*mid, *first)) {
        std::swap(*mid, *first);
    }
}

// FUN_00558700; `last` is the last element
void median(Lender* first, Lender* mid, Lender* last) {
    if (kNinther < last - first) {
        ptrdiff_t step = (last - first + 1) / 8;
        median3(first, first + step, first + 2 * step);
        median3(mid - step, mid, mid + step);
        median3(last - 2 * step, last - step, last);
        median3(first + step, mid, last - step);
    } else {
        median3(first, mid, last);
    }
}

// FUN_005568E0: the range [result.first, result.second) holds the pivot and what equals it.
std::pair<Lender*, Lender*> partition(Lender* first, Lender* last) {
    Lender* mid = first + (last - first) / 2;
    median(first, mid, last - 1);
    Lender* pivot_first = mid;
    Lender* pivot_last = mid + 1;
    while (first < pivot_first && (pivot_first - 1)->money == pivot_first->money) {
        --pivot_first;
    }
    while (pivot_last < last && pivot_last->money == pivot_first->money) {
        ++pivot_last;
    }
    Lender* up = pivot_last;
    Lender* down = pivot_first;
    for (;;) {
        for (; up < last; ++up) {
            if (before(*pivot_first, *up)) {
                continue;
            }
            if (before(*up, *pivot_first)) {
                break;
            }
            std::swap(*pivot_last++, *up);
        }
        for (; first < down; --down) {
            if (before(*(down - 1), *pivot_first)) {
                continue;
            }
            if (before(*pivot_first, *(down - 1))) {
                break;
            }
            std::swap(*--pivot_first, *(down - 1));
        }
        if (down == first && up == last) {
            return {pivot_first, pivot_last};
        }
        if (down == first) {
            if (pivot_last != up) {
                std::swap(*pivot_first, *pivot_last);
            }
            ++pivot_last;
            std::swap(*pivot_first++, *up++);
        } else if (up == last) {
            if (--down != --pivot_first) {
                std::swap(*down, *pivot_first);
            }
            std::swap(*pivot_first, *--pivot_last);
        } else {
            std::swap(*up++, *--down);
        }
    }
}

// FUN_00558910. Insertion is stable, so moving one element at a time ends the same.
void insertion_sort(Lender* first, Lender* last) {
    if (first == last) {
        return;
    }
    for (Lender* next = first + 1; next != last; ++next) {
        Lender value = *next;
        Lender* hole = next;
        for (; hole != first && before(value, *(hole - 1)); --hole) {
            *hole = *(hole - 1);
        }
        *hole = value;
    }
}

// FUN_0054C7E0
bool sort(Lender* first, Lender* last, ptrdiff_t ideal) {
    while (last - first > kInsertionMax) {
        if (ideal <= 0) {
            return false;
        }
        auto [low, high] = partition(first, last);
        ideal /= 2;
        ideal += ideal / 2;
        if (low - first < last - high) {
            if (!sort(first, low, ideal)) {
                return false;
            }
            first = high;
        } else {
            if (!sort(high, last, ideal)) {
                return false;
            }
            last = low;
        }
    }
    insertion_sort(first, last);
    return true;
}

} // namespace

bool order_lenders(Lender* first, Lender* last) { return sort(first, last, last - first); }

} // namespace cp::features
