#pragma once

#include <string>
#include <vector>

// Script files as text, without the game's parser. Nothing here needs the game: tests/ covers it.

namespace se::game {

// The whole file; empty when it cannot be read.
std::string read_file(const std::wstring& path);

// Its words: names, numbers, `=`, `{`, `}`; comments dropped.
std::vector<std::string> script_words(const std::string& text);

// The names of the top-level `name = { ... }` blocks with a direct `key = yes`, in file order.
std::vector<std::string> blocks_with_yes(const std::string& text, const std::string& key);

}  // namespace se::game
