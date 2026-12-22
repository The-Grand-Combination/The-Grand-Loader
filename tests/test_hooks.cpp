#include <cstring>

#include "tgl/support/log.h"
#include "tgl/support/memory.h"

#include "test.h"

namespace hooks = tgl::hooks;

namespace {

// A stand-in for the exe: CALL at +0x10 to +0x80.
unsigned char g_code[256];
constexpr uint32_t kSite = hooks::kListingBase + 0x10;
constexpr uint32_t kTarget = hooks::kListingBase + 0x80;

void reset() {
    std::memset(g_code, 0xCC, sizeof(g_code));
    hooks::set_exe_base(g_code);
    hooks::encode_rel32(0xE8, hooks::exe_va(kSite), hooks::exe_va(kTarget), g_code + 0x10);
}

}  // namespace

TEST(redirect_call_refuses_a_taken_site) {
    reset();
    uintptr_t site = hooks::exe_va(kSite);
    CHECK(hooks::redirect_call(site, hooks::exe_va(kTarget), 0x1000));
    CHECK(hooks::call_target(site) == 0x1000);
    CHECK(!hooks::redirect_call(site, hooks::exe_va(kTarget), 0x2000));
    CHECK(hooks::call_target(site) == 0x1000);
}

TEST(three_features_chain_on_one_call) {
    reset();
    uintptr_t previous[3] = {};
    CHECK(hooks::chain_call_logged("a", kSite, kTarget, 0x1000, previous[0]));
    CHECK(take_log().empty());
    CHECK(hooks::chain_call_logged("b", kSite, kTarget, 0x2000, previous[1]));
    CHECK(hooks::chain_call_logged("c", kSite, kTarget, 0x3000, previous[2]));
    CHECK(previous[0] == hooks::exe_va(kTarget) && previous[1] == 0x1000 && previous[2] == 0x2000);
    CHECK(hooks::call_target(hooks::exe_va(kSite)) == 0x3000);
}

TEST(jump_hook_checks_bytes) {
    reset();
    uintptr_t at = hooks::exe_va(hooks::kListingBase + 0x40);
    const unsigned char wrong[6] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
    CHECK(!hooks::jump_hook(at, wrong, sizeof(wrong), 0x1000));
    CHECK(g_code[0x40] == 0xCC);
    const unsigned char right[6] = {0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC};
    CHECK(hooks::jump_hook(at, right, sizeof(right), 0x1000));
    CHECK(g_code[0x40] == 0xE9 && g_code[0x45] == 0x90);
}

TEST(refused_features_are_summed_up) {
    tgl::log_off_summary();
    CHECK(take_log() == "startup: every feature the ini asks for is on\n");
    tgl::log_off("one: site %08X not recognised, off", 1u);
    tgl::log_off("one: another site, off");
    tgl::log_off("on: a prefix of the first, off");
    take_log();
    tgl::log_off_summary();
    CHECK(take_log() == "startup: WARNING: 2 feature(s) the ini asks for are OFF (reasons above): one, on\n");
    reset();
    std::memset(g_code, 0, sizeof(g_code));
    uintptr_t previous = 0;
    CHECK(!hooks::chain_call_logged("three", kSite, kTarget, 0x1000, previous));
    tgl::log_off_summary();
    CHECK(take_log().find("one, on, three") != std::string::npos);
}
