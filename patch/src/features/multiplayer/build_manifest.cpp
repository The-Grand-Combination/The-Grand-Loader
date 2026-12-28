#include "features/multiplayer/build_manifest.h"

namespace cp::features {

namespace {

constexpr std::string_view kStart = "\n#TGL1\t";
constexpr size_t kMaxText = 64 * 1024;
constexpr char kSeparator = '\t';

std::string clean(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c < 0x20 || c > 0x7E) {
            c = '?';
        }
    }
    return out;
}

bool starts_with(std::string_view s, std::string_view prefix) {
    return s.substr(0, prefix.size()) == prefix;
}

// The part of an entry name a player knows: the key of a setting, the file name of a path.
std::string short_name(const std::string& name) {
    return name.substr(name.find_last_of("\\: ") + 1);
}

const std::string* value_of(const Manifest& manifest, const std::string& name) {
    auto it = manifest.find(name);
    return it == manifest.end() ? nullptr : &it->second;
}

std::string describe(const std::string& name, const std::string* host, const std::string* own) {
    if (name == "restart") {
        return own ? "You left a game since you started Victoria 2: restart it"
                   : "The host left a game since it started Victoria 2: it must restart";
    }
    if (starts_with(name, "set ") || name == "treaty") {
        std::string label = name == "treaty" ? "treaty system" : short_name(name);
        return label + ": host " + (host ? *host : "not set") + ", you " + (own ? *own : "not set");
    }
    if (!own) {
        return short_name(name) + ": only the host has it";
    }
    if (!host) {
        return short_name(name) + ": the host does not have it";
    }
    return short_name(name) + (starts_with(name, "dll ") ? ": another version" : ": another content");
}

}  // namespace

void add_entry(Manifest& manifest, std::string_view name, std::string_view value) {
    std::string key = clean(name);
    for (char& c : key) {
        if (c == '=') {
            c = '?';
        }
    }
    manifest[key] = clean(value);
}

std::string encode_manifest(const Manifest& manifest) {
    std::string out(kStart);
    for (const auto& [name, value] : manifest) {
        out += name + "=" + value + kSeparator;
    }
    out += '\n';
    return out.size() <= kMaxText ? out : std::string();
}

size_t find_manifest(std::string_view text) { return text.find(kStart); }

Manifest decode_manifest(std::string_view line) {
    Manifest out;
    if (!starts_with(line, kStart) || line.size() > kMaxText) {
        return out;
    }
    line.remove_prefix(kStart.size());
    line = line.substr(0, line.find('\n'));
    while (!line.empty()) {
        size_t end = line.find(kSeparator);
        std::string_view entry = line.substr(0, end);
        line.remove_prefix(end == std::string_view::npos ? line.size() : end + 1);
        size_t equals = entry.find('=');
        if (equals != std::string_view::npos && equals != 0) {
            add_entry(out, entry.substr(0, equals), entry.substr(equals + 1));
        }
    }
    return out;
}

std::vector<std::string> manifest_differences(const Manifest& host, const Manifest& own) {
    Manifest names = host;
    names.insert(own.begin(), own.end());
    std::vector<std::string> settings;
    std::vector<std::string> files;
    for (const auto& entry : names) {
        const std::string& name = entry.first;
        const std::string* theirs = value_of(host, name);
        const std::string* ours = value_of(own, name);
        if (theirs && ours && *theirs == *ours) {
            continue;
        }
        bool file = starts_with(name, "dll ") || starts_with(name, "file ");
        (file ? files : settings).push_back(describe(name, theirs, ours));
    }
    settings.insert(settings.end(), files.begin(), files.end());
    return settings;
}

}  // namespace cp::features
