#include <vector>

#include "test.h"
#include "util/frame_stack.h"

using cp::util::FrameStack;

TEST(frame_stack_keeps_the_outer_call) {
    FrameStack<std::vector<int>> frames;
    std::vector<int>& outer = frames.enter(1000);
    outer = {1, 2, 3};
    for (int nested = 0; nested < 100; ++nested) { // calls made from the outer one, one after another
        std::vector<int>& inner = frames.enter(900);
        CHECK(&inner != &outer);
        inner = {nested};
        CHECK(frames.depth() == 2);
    }
    frames.enter(800);
    CHECK(frames.depth() == 3);
    CHECK((outer == std::vector<int>{1, 2, 3}));
}

TEST(frame_stack_forgets_the_calls_that_returned) {
    FrameStack<int> frames;
    int& first = frames.enter(1000);
    frames.enter(900);
    CHECK(&frames.enter(1000) == &first); // asked again from the same place: the nested one is over
    CHECK(frames.depth() == 1);
    CHECK(&frames.enter(1100) == &first);
    CHECK(frames.depth() == 1);
}
