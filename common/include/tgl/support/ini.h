#pragma once

#include <climits>
#include <cstddef>
#include <fstream>
#include <string>
#include <string_view>

#include "tgl/support/log.h"

// The plugins' .ini files: `key = value` lines; blank lines, `[sections]` and lines starting with `;` or
// `#` are skipped. build_check hashes the settings of every plugin through the same functions, so what
// counts as a setting there is what a plugin reads.

namespace tgl::ini {

std::string_view trim(std::string_view s);

struct Line {
    std::string_view key;
    std::string_view value;  // trimmed, with any trailing comment
    bool has_value = false;  // false: no `=` in the line
};

// The setting on `raw`; false for a line without one (blank, comment, section).
bool parse_line(std::string_view raw, Line& out);

// A whole number, optionally followed by a `;` or `#` comment.
bool parse_int(std::string_view value, int& out);

// A text value: up to a `#` comment. `;` stays: it separates names in the list keys.
std::string_view parse_text(std::string_view value);

// What the value means, written one way: "1", " 1 ; note" and "01" are the same setting.
std::string canonical(std::string_view value);

// One key of a plugin's Config. `flag` keys take 0/1, `value` keys an integer (one outside min..max is
// clamped and logged), `text` keys a list of names. One of the three members is set.
template <class Config>
struct Key {
    const char* name;
    bool Config::*flag;
    int Config::*value;
    int min = INT_MIN;
    int max = INT_MAX;
    std::string Config::*text = nullptr;
};

template <class Config, size_t N>
void apply_line(std::string_view raw, const Key<Config> (&keys)[N], Config& config) {
    Line line;
    if (!parse_line(raw, line)) {
        return;
    }
    const Key<Config>* key = nullptr;
    for (const Key<Config>& k : keys) {
        if (line.has_value && line.key == k.name) {
            key = &k;
        }
    }
    if (!key) {
        logf("config: unknown key '%.*s' ignored", static_cast<int>(line.key.size()), line.key.data());
        return;
    }
    if (key->text) {
        config.*key->text = std::string(parse_text(line.value));
        return;
    }
    int value = 0;
    if (!parse_int(line.value, value)) {
        logf("config: %s = '%.*s' is not a number, default kept", key->name,
             static_cast<int>(line.value.size()), line.value.data());
        return;
    }
    if (key->flag) {
        config.*key->flag = value != 0;
        return;
    }
    int clamped = value < key->min ? key->min : value > key->max ? key->max : value;
    if (clamped != value) {
        logf("config: %s: %d out of range, clamped to %d", key->name, value, clamped);
    }
    config.*key->value = clamped;
}

template <class Config, size_t N>
void load(const std::wstring& file, const Key<Config> (&keys)[N], Config& config) {
    std::ifstream in(file);
    std::string raw;
    while (std::getline(in, raw)) {
        apply_line(raw, keys, config);
    }
}

// Every key and its value in one log line.
template <class Config, size_t N>
void log_config(const Key<Config> (&keys)[N], const Config& config) {
    std::string line = "config:";
    for (const Key<Config>& k : keys) {
        line += std::string(" ") + k.name + "=";
        line += k.text ? config.*k.text : std::to_string(k.flag ? (config.*k.flag ? 1 : 0) : config.*k.value);
    }
    logf("%s", line.c_str());
}

}  // namespace tgl::ini
