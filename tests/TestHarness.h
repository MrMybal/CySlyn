// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

#include <cstdio>
#include <stdexcept>
#include <string>

namespace cyslyn::test {

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline int& checkCount() {
    static int count = 0;
    return count;
}

[[noreturn]] inline void fail(const char* file, int line, const std::string& what) {
    throw Failure(std::string(file) + ":" + std::to_string(line) + ": " + what);
}

inline void skip(const char* why) { std::printf("    [skip] %s\n", why); }

} // namespace cyslyn::test

#define CYSLYN_CHECK(cond)                                                                      \
    do {                                                                                        \
        ++::cyslyn::test::checkCount();                                                         \
        if (!(cond)) ::cyslyn::test::fail(__FILE__, __LINE__, "CHECK(" #cond ") failed");       \
    } while (0)

#define CYSLYN_CHECK_EQ(a, b)                                                                   \
    do {                                                                                        \
        ++::cyslyn::test::checkCount();                                                         \
        if (!((a) == (b))) ::cyslyn::test::fail(__FILE__, __LINE__, "CHECK_EQ(" #a ", " #b ") failed"); \
    } while (0)

#define CYSLYN_CHECK_OK(expr)                                                                   \
    do {                                                                                        \
        ++::cyslyn::test::checkCount();                                                         \
        const auto& cyslyn_status_ = (expr);                                                    \
        if (!cyslyn_status_.isOk())                                                             \
            ::cyslyn::test::fail(__FILE__, __LINE__, std::string("CHECK_OK(" #expr ") failed: ") + \
                                                         cyslyn_status_.status().message());    \
    } while (0)

#define CYSLYN_CHECK_STATUS(expr)                                                               \
    do {                                                                                        \
        ++::cyslyn::test::checkCount();                                                         \
        const ::cyslyn::Status cyslyn_status_ = (expr);                                         \
        if (!cyslyn_status_.isOk())                                                             \
            ::cyslyn::test::fail(__FILE__, __LINE__, std::string("CHECK_STATUS(" #expr ") failed: ") + \
                                                         cyslyn_status_.message());             \
    } while (0)
