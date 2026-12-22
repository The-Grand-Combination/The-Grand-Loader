#include <cstdio>

#include "tgl/support/log.h"

#include "test.h"

namespace {

Test* g_tests = nullptr;
int g_failures = 0;
std::string g_log;

void log_line(const TGL_HostApi*, const char* message) {
    g_log += message;
    g_log += '\n';
}

}  // namespace

Test::Test(const char* test_name, void (*test)()) : name(test_name), run(test), next(g_tests) {
    g_tests = this;
}

void check(bool ok, const char* what, const char* file, int line) {
    if (!ok) {
        ++g_failures;
        std::printf("%s(%d): failed: %s\n", file, line, what);
    }
}

std::string take_log() {
    std::string out;
    out.swap(g_log);
    return out;
}

int main() {
    TGL_HostApi host{};
    host.log = &log_line;
    int count = 0;
    for (Test* t = g_tests; t; t = t->next, ++count) {
        tgl::set_host(&host);
        take_log();
        t->run();
    }
    std::printf("%d tests, %d failed checks\n", count, g_failures);
    return g_failures != 0;
}
