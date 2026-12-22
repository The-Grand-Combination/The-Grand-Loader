#include "game/script_text.h"
#include "test.h"

using se::game::blocks_with_yes;
using se::game::script_words;

TEST(script_words_split) {
    std::vector<std::string> expected{"a", "=", "{", "b", "=", "1", "}"};
    CHECK(script_words("a={b = 1} # c = 2") == expected);
    CHECK(script_words("# only a comment").empty());
    CHECK(script_words("").empty());
}

TEST(blocks_with_yes_finds_direct_keys) {
    const char* text = "one = { key = yes }\n"
                       "two = { key = no }\n"
                       "three = { nested = { key = yes } }\n"
                       "four = { nested = { x = 1 } key = yes }\n"
                       "# five = { key = yes }\n";
    std::vector<std::string> expected{"one", "four"};
    CHECK(blocks_with_yes(text, "key") == expected);
}
