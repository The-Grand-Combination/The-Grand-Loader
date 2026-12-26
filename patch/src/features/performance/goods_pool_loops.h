#pragma once

#include <cstdint>

namespace cp::features {

// Replacements of five of the game's loops over goods pools (see goods_pools.cpp). They keep the originals'
// register conventions, so C++ cannot call them directly:
//   goods_subtract      ESI = dst, stack src, RET 4, returns dst       dst -= src
//   goods_add           ESI = dst, stack src, RET 4, returns dst       dst += src
//   goods_add_scaled    stack dst, src, factor (int64), RET 16         dst += src * factor >> 15
//   goods_dot           ESI = out, stack a, b, RET 8, returns out      *out = sum of a * b >> 15
//   goods_clamp         EAX = limit, stack pool, RET 4, returns AL     pool = min(pool, limit); AL = changed
void goods_subtract();
void goods_add();
void goods_add_scaled();
void goods_dot();
void goods_clamp();

// What the loops read of the game. Both must be set before a loop runs.
extern const int* g_goods_count;    // g_goodsCount
extern uintptr_t g_goods_push_back; // FUN_00423920: EDI = vector<int64>, EAX = the value to append

} // namespace cp::features
