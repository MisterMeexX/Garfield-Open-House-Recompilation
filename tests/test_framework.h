#pragma once

// Minimales Test-Gerüst ohne externe Abhängigkeiten.

#include <cmath>
#include <cstdio>
#include <vector>

namespace test {

struct Case {
    const char* name;
    void (*run)();
};

inline std::vector<Case>& cases() {
    static std::vector<Case> all;
    return all;
}

inline int& failures() {
    static int count = 0;
    return count;
}

struct Register {
    Register(const char* name, void (*run)()) { cases().push_back({name, run}); }
};

inline void check(bool ok, const char* expression, const char* file, int line) {
    if (!ok) {
        std::printf("  %s:%d: fehlgeschlagen: %s\n", file, line, expression);
        ++failures();
    }
}

}  // namespace test

#define TEST_CASE(name)                                             \
    static void name();                                             \
    static const ::test::Register register_##name(#name, &name);    \
    static void name()

#define CHECK(expression) ::test::check(static_cast<bool>(expression), #expression, __FILE__, __LINE__)

#define CHECK_NEAR(a, b) CHECK(std::abs((a) - (b)) < 0.01F)

#define CHECK_THROWS(expression, type)                                            \
    do {                                                                          \
        bool thrown = false;                                                      \
        try {                                                                     \
            (void)(expression);                                                   \
        } catch (const type&) {                                                   \
            thrown = true;                                                        \
        }                                                                         \
        ::test::check(thrown, "wirft " #type ": " #expression, __FILE__, __LINE__); \
    } while (false)
