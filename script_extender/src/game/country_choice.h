#pragma once

#include <cstdint>
#include <string>
#include <vector>

// A choice kept on a country as one country flag `<prefix><value>` (change_flag, change_country_name): the
// save holds it, `has_country_flag` tests it, and it is the same on every machine.

namespace se::game {

// set_country_flag: its token, its vtable (CSetCountryFlagEffect, 0x3C bytes) and the value it keeps. The
// template (effects.h) of an effect whose value is one text.
constexpr int kTokenSetCountryFlag = 0x40B;
constexpr uint32_t kSetCountryFlagVtable = 0x00E2AC88;
constexpr uint32_t kEffectName = 0x20;  // std::string

// The names of the country's set flags that start with `prefix`.
std::vector<std::string> flags_with_prefix(uintptr_t country, const char* prefix);

// Root of the country's flag tree: another one means another tree (a load), to be read again.
uintptr_t flags_root(uintptr_t country);

// Leaves `flag` as the only set flag with `prefix` of the country of `scope`; none when it is empty. Runs
// set_country_flag's and clr_country_flag's own Execute, so whatever watches those effects sees it. `arg`
// is the second argument of the calling effect's Execute.
void choose_flag(uintptr_t scope, int arg, const char* prefix, const std::string& flag);

// Sets or clears one flag of the country `index`, with the same effects' Execute.
void set_country_flag(int index, const std::string& flag, bool on);

// Makes a game std::string with `text` in the uninitialised 0x1C bytes at `out`; the game destroys it.
void construct_string(uintptr_t out, const std::string& text);

}  // namespace se::game
