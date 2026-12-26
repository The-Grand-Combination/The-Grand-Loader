#include "features/immigration/gui_insert.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <vector>

namespace se::features::immigration {

namespace {

constexpr int kButtonWidth = 33; // the step between the header's buttons, in vanilla too

// A word, a quoted string (without its quotes), or one of `=`, `{`, `}`; text[begin, end).
struct Token {
    size_t begin;
    size_t end;
    std::string text;
    bool quoted = false;
    bool is(char c) const { return !quoted && text.size() == 1 && text[0] == c; }
};

// A `type = { ... }` block: text[begin, end).
struct Block {
    std::string type; // lower case
    std::string name; // of its own `name = `
    size_t begin = 0;
    size_t end = 0; // 0: never closed
    int parent = -1;
    int x = -1; // the tokens of its `position = { x = .. y = .. }`
    int y = -1;
};

struct Edit {
    size_t begin;
    size_t end;
    std::string text;
};

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::vector<Token> tokens_of(const std::string& text) {
    std::vector<Token> out;
    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];
        if (static_cast<unsigned char>(c) <= ' ') {
            ++i;
        } else if (c == '#') {
            i = std::min(text.find('\n', i), text.size());
        } else if (c == '"') {
            size_t close = std::min(text.find('"', i + 1), text.size());
            out.push_back({i, std::min(close + 1, text.size()), text.substr(i + 1, close - i - 1), true});
            i = close + 1;
        } else if (c == '=' || c == '{' || c == '}') {
            out.push_back({i, i + 1, std::string(1, c)});
            ++i;
        } else {
            size_t end = i;
            while (end < text.size() && static_cast<unsigned char>(text[end]) > ' ' &&
                   std::string("#\"={}").find(text[end]) == std::string::npos) {
                ++end;
            }
            out.push_back({i, end, text.substr(i, end - i)});
            i = end;
        }
    }
    return out;
}

struct Gui {
    explicit Gui(const std::string& text) : tokens(tokens_of(text)) {
        int open = -1;
        for (size_t i = 0; i < tokens.size(); ++i) {
            bool assigned = i >= 2 && tokens[i - 1].is('=');
            if (tokens[i].is('{')) {
                Block block;
                block.parent = open;
                block.begin = tokens[i].begin;
                if (assigned) {
                    block.type = lower(tokens[i - 2].text);
                    block.begin = tokens[i - 2].begin;
                }
                open = static_cast<int>(blocks.size());
                blocks.push_back(block);
            } else if (tokens[i].is('}')) {
                if (open >= 0) {
                    blocks[open].end = tokens[i].end;
                    open = blocks[open].parent;
                }
            } else if (assigned && open >= 0) {
                std::string key = lower(tokens[i - 2].text);
                Block& block = blocks[open];
                if (key == "name") {
                    block.name = tokens[i].text;
                } else if (block.type == "position" && block.parent >= 0 && (key == "x" || key == "y")) {
                    (key == "x" ? blocks[block.parent].x : blocks[block.parent].y) = static_cast<int>(i);
                }
            }
        }
    }

    // The first closed block with this name directly in block `parent` (-1: at the top); null when none.
    const Block* find(int parent, const char* name) const {
        for (const Block& block : blocks) {
            if (block.parent == parent && block.end && block.name == name) {
                return &block;
            }
        }
        return nullptr;
    }

    int index(const Block* block) const { return static_cast<int>(block - blocks.data()); }
    int number(int token) const { return std::atoi(tokens[token].text.c_str()); }
    Edit set(int token, int value) const {
        return {tokens[token].begin, tokens[token].end, std::to_string(value)};
    }

    std::vector<Token> tokens;
    std::vector<Block> blocks;
};

std::string apply(std::string text, std::vector<Edit> edits) {
    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin > b.begin; });
    for (const Edit& edit : edits) {
        text.replace(edit.begin, edit.end - edit.begin, edit.text);
    }
    return text;
}

} // namespace

std::string insert_window(const std::string& gui_text, const std::string& parts_text, std::string& why) {
    Gui gui(gui_text);
    Gui parts(parts_text);
    const Block* new_button = parts.find(-1, "direct_immigration");
    const Block* new_window = parts.find(-1, "direct_immigration_window");
    if (!new_button || !new_window || new_button->x < 0 || new_button->y < 0) {
        why = "interface/direct_immigration.txt lacks the button or the window";
        return {};
    }
    const Block* view = nullptr;
    for (const Block& block : gui.blocks) {
        if (block.type == "guitypes" && !view) {
            view = gui.find(gui.index(&block), "province_view");
        }
    }
    const Block* header = view ? gui.find(gui.index(view), "province_view_header") : nullptr;
    const Block* focus = header ? gui.find(gui.index(header), "national_focus") : nullptr;
    const Block* focus_window = view ? gui.find(gui.index(view), "national_focus_window") : nullptr;
    if (!focus || !focus_window || focus->x < 0 || focus->y < 0) {
        why = "no national_focus button in province_view_header or no national_focus_window";
        return {};
    }
    if (gui.find(gui.index(header), "direct_immigration")) {
        why = "the mod has the button itself";
        return {};
    }
    std::vector<Edit> edits;
    for (const char* name : {"state_modifiers", "slave_state_icon", "colony_button"}) {
        const Block* control = gui.find(gui.index(header), name);
        if (control && control->x >= 0) {
            edits.push_back(gui.set(control->x, gui.number(control->x) - kButtonWidth));
        }
    }
    std::string button = apply(parts_text, {parts.set(new_button->x, gui.number(focus->x) - kButtonWidth),
                                            parts.set(new_button->y, gui.number(focus->y))});
    const Gui placed(button);
    const Block* placed_button = placed.find(-1, "direct_immigration");
    button = button.substr(placed_button->begin, placed_button->end - placed_button->begin);
    std::string window = parts_text.substr(new_window->begin, new_window->end - new_window->begin);
    edits.push_back({focus->end, focus->end, "\n" + button + "\n"});
    edits.push_back({focus_window->end, focus_window->end, "\n" + window + "\n"});
    return apply(gui_text, edits);
}

} // namespace se::features::immigration
