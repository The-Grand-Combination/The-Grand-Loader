#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace cp::features {

// What this machine runs: entry name -> value. Names start with their kind:
//   "dll <path>"             hash of a plugin DLL
//   "file <path>"            hash of a script file next to a plugin
//   "set <path of dll>:<key>"  an ini setting every machine must share
//   "restart"                the game was left for the main menu since it started (checksum_drift)
//   "treaty"                 whether a ticked mod turns the treaty system on
// Names and values are printable ASCII, so the host's manifest can travel as one line of text and be shown.
// Needs no game: tests/ covers it.
using Manifest = std::map<std::string, std::string>;

void add_entry(Manifest& manifest, std::string_view name, std::string_view value);

// One comment line (`#...`) that carries the manifest; empty when it would be unreasonably long.
std::string encode_manifest(const Manifest& manifest);

// Where the line of encode_manifest starts in `text`, or npos.
size_t find_manifest(std::string_view text);

// The manifest of a line made by encode_manifest. The text comes from another machine: anything malformed is
// skipped, and what is kept is printable ASCII.
Manifest decode_manifest(std::string_view line);

// What differs, one readable line per entry, settings first: "treaty_infamy: host 1, you 0".
std::vector<std::string> manifest_differences(const Manifest& host, const Manifest& own);

}  // namespace cp::features
