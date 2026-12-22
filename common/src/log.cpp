#include "tgl/support/log.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace tgl {

namespace {

constexpr size_t kLineSize = 2048;  // the config line of a plugin is over 1024; fine on a game-thread stack

const TGL_HostApi* g_host = nullptr;

// "key, key, ...": plain storage, since TGL_PluginInit runs under the loader lock (docs/CODING.md, 1).
char g_off[1024];
size_t g_off_length = 0;
int g_off_count = 0;

bool already_off(const char* key, size_t length) {
    for (const char* at = g_off; *at;) {
        size_t n = std::strcspn(at, ",");
        if (n == length && std::memcmp(at, key, length) == 0) {
            return true;
        }
        at += n;
        at += std::strspn(at, ", ");
    }
    return false;
}

void remember_off(const char* line) {
    size_t length = std::strcspn(line, ":");
    if (length == 0 || already_off(line, length)) {
        return;
    }
    ++g_off_count;
    const char* separator = g_off_length ? ", " : "";
    size_t needed = std::strlen(separator) + length;
    if (g_off_length + needed >= sizeof(g_off)) {
        return;  // still counted
    }
    std::memcpy(g_off + g_off_length, separator, std::strlen(separator));
    std::memcpy(g_off + g_off_length + std::strlen(separator), line, length);
    g_off_length += needed;
}

}  // namespace

void set_host(const TGL_HostApi* host) {
    g_host = host;
    std::memset(g_off, 0, sizeof(g_off));
    g_off_length = 0;
    g_off_count = 0;
}

const TGL_HostApi& host() { return *g_host; }

void logf(const char* fmt, ...) {
    char line[kLineSize];
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    if (n >= 0) {
        g_host->log(g_host, line);
    }
}

void log_off(const char* fmt, ...) {
    char line[kLineSize];
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    if (n >= 0) {
        g_host->log(g_host, line);
        remember_off(line);
    }
}

void log_off_summary() {
    if (g_off_count == 0) {
        logf("startup: every feature the ini asks for is on");
    } else {
        logf("startup: WARNING: %d feature(s) the ini asks for are OFF (reasons above): %s", g_off_count,
             g_off);
    }
}

}  // namespace tgl
