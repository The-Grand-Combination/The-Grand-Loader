#include "game/text_fit.h"
#include "test.h"

using se::game::fit_text;
using se::game::FontWidths;
using se::game::parse_font_widths;

namespace {

// Every character 10 pixels wide.
const FontWidths kEven = parse_font_widths("", 10);

} // namespace

TEST(font_widths_from_fnt) {
    FontWidths widths = parse_font_widths("info face=\"x\" size=42\n"
                                          "char id=32   x=509   y=0     xadvance=6     page=0\r\n"
                                          "char id=65   x=1     y=0     xadvance=20    page=0\n"
                                          "char id=8364 x=1     y=0     xadvance=30    page=0",
                                          7);
    CHECK(widths[' '] == 6);
    CHECK(widths['A'] == 20);
    CHECK(widths['B'] == 7);
}

TEST(fit_text_keeps_what_fits) {
    CHECK(fit_text("", kEven, 100, 2).empty());
    CHECK(fit_text("aaaa bbbbb", kEven, 100, 1) == "aaaa bbbbb");
    CHECK(fit_text("aaaa bbbbbb ccc", kEven, 100, 2) == "aaaa bbbbbb ccc");
    CHECK(fit_text("aaaa\nbbbb\n", kEven, 100, 2) == "aaaa\nbbbb\n");
}

TEST(fit_text_cuts_at_a_word_with_room_for_the_dots) {
    CHECK(fit_text("aaaa bbbbbb", kEven, 100, 1) == "aaaa...");
    CHECK(fit_text("aa bbbb ccccc", kEven, 100, 1) == "aa bbbb...");
    CHECK(fit_text("aaa bbbbb ccccc", kEven, 100, 1) == "aaa...");
    CHECK(fit_text("aaaa\nbbbb\ncccc", kEven, 100, 2) == "aaaa\nbbbb...");
}

TEST(fit_text_cuts_a_word_wider_than_the_box) {
    CHECK(fit_text("aaaaaaaaaaaa", kEven, 100, 2) == "aaaaaaa...");
}

TEST(fit_text_colours_take_no_room) {
    CHECK(fit_text("\xA7Raaaaa\xA7! bbbb", kEven, 100, 1) == "\xA7Raaaaa\xA7! bbbb");
    CHECK(fit_text("\xA7Raaaa bbbbbb\xA7!", kEven, 100, 1) == "\xA7Raaaa...\xA7!");
}
