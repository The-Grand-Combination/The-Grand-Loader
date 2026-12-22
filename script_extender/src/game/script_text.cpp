#include "game/script_text.h"

#include <fstream>
#include <iterator>

namespace se::game {

std::string read_file(const std::wstring& path) {
    std::ifstream in(path, std::ios::binary);
    return in ? std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>())
              : std::string();
}

std::vector<std::string> script_words(const std::string& text) {
    std::vector<std::string> words;
    std::string word;
    bool comment = false;
    for (char c : text + "\n") {
        if (comment) {
            comment = c != '\n';
            continue;
        }
        bool separator = c == '#' || c == '=' || c == '{' || c == '}' || static_cast<unsigned char>(c) <= ' ';
        if (!separator) {
            word += c;
            continue;
        }
        if (!word.empty()) {
            words.push_back(word);
            word.clear();
        }
        comment = c == '#';
        if (c == '=' || c == '{' || c == '}') {
            words.push_back(std::string(1, c));
        }
    }
    return words;
}

std::vector<std::string> blocks_with_yes(const std::string& text, const std::string& key) {
    std::vector<std::string> names;
    std::vector<std::string> words = script_words(text);
    int depth = 0;
    std::string block;
    for (size_t i = 0; i < words.size(); ++i) {
        if (words[i] == "{") {
            if (depth == 0 && i >= 2 && words[i - 1] == "=") {
                block = words[i - 2];
            }
            ++depth;
        } else if (words[i] == "}") {
            depth = depth > 0 ? depth - 1 : 0;
        } else if (depth == 1 && words[i] == key && i + 2 < words.size() && words[i + 1] == "=" &&
                   words[i + 2] == "yes") {
            names.push_back(block);
        }
    }
    return names;
}

}  // namespace se::game
