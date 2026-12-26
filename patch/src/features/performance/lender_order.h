#pragma once

#include <cstdint>

namespace cp::features {

// A country of the lender list with the money of its bank, read once.
struct Lender {
    int64_t money;
    uint32_t country;
    uint32_t padding; // always 0: the list is compared with memcmp
};

// Orders `lenders` by money, richest first, exactly as the exe's std::sort (MSVC 2010) does: equal amounts
// end in the same places too. False, with `lenders` in no useful order, for the rare input on which that
// sort gives up on quicksort for a heap sort; the caller then runs the original.
bool order_lenders(Lender* first, Lender* last);

} // namespace cp::features
