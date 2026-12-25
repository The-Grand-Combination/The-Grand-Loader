#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "game/country_choice.h"
#include "game/effects.h"
#include "game/objects.h"

// A country-scope effect `<keyword> = <value>` that keeps the value as the country's only flag
// `<flag_prefix><value>` (country_choice.h), or none for `default`: change_flag, change_country_name.
// It is built as a set_country_flag effect (effects.h) with a vtable of ours: slot 9 the tooltip, slot 11
// Execute. It changes nothing but that flag, the same on every machine; what the choice shows is up to the
// feature, which reads the flag back.

namespace se::game {

struct ChoiceEffect {
    const char* keyword; // the ini key too, for the log
    const char* flag_prefix;
    // The value as it goes in the flag's name; empty when it is not a valid one
    std::string (*flag_value)(const std::string& value);
    const char* expected; // what a valid value is, for the log
    // Tooltip: its localisation keys, the placeholder of the second, and what a value is called there
    const char* default_text;
    const char* text;
    const char* placeholder;
    std::string (*title)(const std::string& value);
    // The choice of the country `index` changed, or with 0 that of every country (a load): read it again
    void (*forget)(int index);

    int token = 0;
    uintptr_t vtable[kEffectSlots + 1] = {};
};

// Registers the keyword before the script files are read. `effect` lives as long as the process. False when
// it cannot, logged.
bool install_choice_effect(ChoiceEffect& effect);

// Logs `what` once per run, under the keyword.
void report_once(const ChoiceEffect& effect, const std::string& what);

// What a feature read from the choices, by country index. Any thread, under lock().
template <class T> class ChoiceCache {
  public:
    std::unique_lock<std::mutex> lock() { return std::unique_lock<std::mutex>(mutex_); }

    // The value of `country`, read again after forget() or when its flag tree is another one (a load).
    template <class Read> const T& get(int index, uintptr_t country, Read read_choice) {
        if (static_cast<size_t>(index) >= entries_.size()) {
            entries_.resize(static_cast<size_t>(index) + 1);
        }
        Entry& entry = entries_[static_cast<size_t>(index)];
        uintptr_t root = flags_root(country);
        if (!entry.known || entry.root != root) {
            entry.value = read_choice(country);
            entry.root = root;
            entry.known = true;
        }
        return entry.value;
    }

    // Of one country, or with 0 of all.
    void forget(int index) {
        auto guard = lock();
        if (index == 0) {
            entries_.clear();
        } else if (static_cast<size_t>(index) < entries_.size()) {
            entries_[static_cast<size_t>(index)].known = false;
        }
    }

  private:
    struct Entry {
        bool known = false;
        uintptr_t root = 0;
        T value{};
    };
    std::mutex mutex_;
    std::vector<Entry> entries_;
};

} // namespace se::game
