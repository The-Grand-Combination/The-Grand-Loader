#include <string>

#include "features/interface/notice_popups/cut_text.h"
#include "test.h"

using cp::features::notice_popups::cut_text;

TEST(cut_text_ends_after_a_word) {
    CHECK(cut_text("one two three", 9) == "one two...");
    CHECK(cut_text("one two three", 7) == "one two...");
    CHECK(cut_text("one\ntwo", 5) == "one...");
}

TEST(cut_text_without_a_space) {
    CHECK(cut_text("abcdef", 3) == "abc...");
    CHECK(cut_text("abcdef", 0) == "...");
    CHECK(cut_text(" abc", 2) == "...");
}

TEST(cut_text_keeps_colour_codes_whole) {
    CHECK(cut_text("ab\xA7Ycd", 3) == "ab...");
    CHECK(cut_text("ab\xA7Ycd", 4) == "ab\xA7Y...");
}
