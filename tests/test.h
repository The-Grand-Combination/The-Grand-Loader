#pragma once

#include <string>

// A test is a function registered by TEST; CHECK reports a false condition and goes on.
struct Test {
    Test(const char* name, void (*run)());
    const char* name;
    void (*run)();
    Test* next;
};

void check(bool ok, const char* what, const char* file, int line);

// Everything logged since the last call.
std::string take_log();

#define TEST(name)                      \
    static void name();                 \
    static Test name##_test(#name, &name); \
    static void name()
#define CHECK(condition) check((condition), #condition, __FILE__, __LINE__)
